#!/usr/bin/env python3
"""Suite verlines (0.93.0; since 0.108.0 the Linux line alone): the version line of CMakeLists.txt (APP_VERSION and
APP_VERSION_LABEL) and everything that reads it, offline: the line, the shell lines of the scripts and workflows, and a dry
run of a normal release (1.0.0, no label) with the very lines of the files. Since 2026-12-17 Linux, Windows and Android
are code bases of their own (main, windows/main, android/main): this line has no Windows or Android version lines.

  python3 -I tests/version_lines_tests.py
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(rel, root=ROOT):
    with open(os.path.join(root, rel), encoding="utf-8") as fh:
        return fh.read()


def run(args, cwd=None):
    return subprocess.run(args, capture_output=True, text=True, cwd=cwd)


cm = read("CMakeLists.txt")
line = lambda name, text=cm: (re.search(r'^set\(%s\s+"([^"]*)"\)' % name, text, re.M) or [None, None])[1]
lin, lab = line("APP_VERSION"), line("APP_VERSION_LABEL")

# ---- CMakeLists.txt
check("one line, 0.x.y", bool(lin and re.fullmatch(r"\d+\.\d+\.\d+", lin)), lin)
check("a label line (may be empty)", lab is not None, lab)
check("no Windows or Android version or label line, no override by system",
      not re.search(r"APP_VERSION(_LABEL)?_(WINDOWS|ANDROID)", cm) and "if(WIN32)" not in cm and "if(ANDROID" not in cm)


# ---- the shell lines of the scripts and workflows
def sed_of(rel):
    """The sed expressions that read a version line in a file: [(expression, name)]."""
    return re.findall(r"sed -n '(s/\^set\((APP_VERSION[A-Z_]*) [^']*)'", read(rel))


def sed_value(expr):
    r = run(["sed", "-n", expr, os.path.join(ROOT, "CMakeLists.txt")])
    return r.stdout.strip()


for rel in ("packaging/linux/build-appimage.sh", "packaging/linux/build-update.sh", "packaging/linux/build-full-appimage.sh",
            "tools/publish-release.sh", ".github/workflows/release.yml"):
    found = [(e, n) for e, n in sed_of(rel) if n == "APP_VERSION"]
    check("%s reads APP_VERSION" % rel, len(found) >= 1 and all(sed_value(e) == lin for e, n in found), found)

# ---- 0.99.0: a dry run of the first normal release: version 1.0.0 and an empty label on every line (no release is made)
def sed_lines(rel, names, root=ROOT):
    """The shell lines of a script that read the given variables of CMakeLists.txt (VERSION=$(sed ...))."""
    return [l for l in read(rel, root).splitlines() if re.match(r"(%s)=\$\(sed -n " % "|".join(names), l.strip())]


dry = tempfile.mkdtemp(prefix="qbdry.")
try:
    dcopy = os.path.join(dry, "repo")
    for d in ("tools", "docs", os.path.join("packaging", "update-feed"), os.path.join("packaging", "linux"), ".github"):
        shutil.copytree(os.path.join(ROOT, d), os.path.join(dcopy, d), ignore=shutil.ignore_patterns("dev-notes", "*.png", "__pycache__", "licenses", "*.desktop"))
    shutil.copy(os.path.join(ROOT, "packaging", "builtin-addons.txt"), os.path.join(dcopy, "packaging", "builtin-addons.txt"))
    dtext = cm
    dtext = re.sub(r'^set\(APP_VERSION "[^"]*"\)', 'set(APP_VERSION "1.0.0")', dtext, flags=re.M)
    dtext = re.sub(r'^set\(APP_VERSION_LABEL "[^"]*"\)', 'set(APP_VERSION_LABEL "")', dtext, flags=re.M)
    with open(os.path.join(dcopy, "CMakeLists.txt"), "w", encoding="utf-8") as fh:
        fh.write(dtext)
    with open(os.path.join(dcopy, "docs", "CHANGES.md"), "w", encoding="utf-8") as fh:
        fh.write("# Changes\n\n## 1.0.0 (2026-12-31)\n\n- **The first normal release.** Text.\n")
    dc = os.path.join(dcopy, "CMakeLists.txt")

    def bash(script, **env):
        return run(["bash", "-c", script], cwd=dcopy)

    # the tag (release.yml) and the title and tag check (publish-release.sh), with the very lines of the files
    wf = read(".github/workflows/release.yml")
    tag_line = next(l.strip() for l in wf.splitlines() if l.strip().startswith('if [ "$GITHUB_REF_TYPE" = tag ]; then TAG='))
    ver_lines = [l.strip() for l in wf.splitlines() if re.match(r"\s*(VERSION|LABEL)=\$\(sed -n 's/\^set\(APP_VERSION(_LABEL)? ", l)]
    r = bash("%s\n%s\necho \"[$TAG]\"" % ("\n".join(ver_lines).replace("CMakeLists.txt", dc), tag_line))
    check("empty label, version 1.0.0: release.yml makes the tag v1.0.0 (no dash)", "[v1.0.0]" in r.stdout, r.stdout + r.stderr)
    pub = [l.strip() for l in sed_lines("tools/publish-release.sh", ("VERSION", "LABEL", "NAME"))]
    title = next(l.strip() for l in read("tools/publish-release.sh").splitlines() if l.startswith("TITLE="))
    r = bash("ROOT=%s\n%s\n%s\necho \"[$TITLE]\"" % (dcopy, "\n".join(pub).replace("$ROOT/CMakeLists.txt", dc), title))
    check("... publish-release.sh: the title is \"Quillbinder 1.0.0\"", "[Quillbinder 1.0.0]" in r.stdout, r.stdout + r.stderr)
    # file names of the AppImage, the full AppImage and the update package, with the very lines of the scripts
    def names(rel, wanted):
        lines = sed_lines(rel, ("APP_ID", "APP_NAME", "VERSION", "LABEL"))
        out = [l for l in read(rel).splitlines() if re.match(r"(%s)=" % "|".join(wanted), l)]
        src = "ROOT=%s BUILD=B\n" % dcopy + "\n".join(l.replace("$ROOT/CMakeLists.txt", dc) for l in lines + out)
        return bash(src + "\n" + "\n".join('echo "[$%s]"' % w for w in wanted)).stdout
    one = names("packaging/linux/build-appimage.sh", ("OUT",))
    check("... build-appimage.sh: Quillbinder-1.0.0-x86_64.AppImage", "[B/Quillbinder-1.0.0-x86_64.AppImage]" in one, one)
    full = names("packaging/linux/build-full-appimage.sh", ("IN", "OUT"))
    check("... build-full-appimage.sh: Quillbinder-1.0.0-x86_64.AppImage in, Quillbinder-1.0.0-Linux.AppImage out",
          "[B/Quillbinder-1.0.0-x86_64.AppImage]" in full and "[B/Quillbinder-1.0.0-Linux.AppImage]" in full, full)
    upd = [l for l in read("packaging/linux/build-update.sh").splitlines() if '-update.qbpkg"' in l]
    r = bash("APP_ID=quillbinder VERSION=1.0.0 OUT=O\necho %s" % upd[0].strip().rstrip("\\").strip().replace('"$OUT/$APP_ID-$VERSION-update.qbpkg"', '"$OUT/$APP_ID-$VERSION-update.qbpkg"'))
    check("... build-update.sh: quillbinder-1.0.0-update.qbpkg", "O/quillbinder-1.0.0-update.qbpkg" in r.stdout and "--" not in r.stdout, r.stdout + r.stderr)
    # the shown version: the label part of CMakeLists.txt, run by cmake
    a, b = dtext.index('set(APP_VERSION_LABEL "'), dtext.index("# Identifies the set of libraries")
    for label_value, want in (("", "1.0.0"), ("beta", "1.0.0 beta")):
        script = os.path.join(dry, "shown.cmake")
        seg = dtext[a:b].replace('set(APP_VERSION_LABEL "")', 'set(APP_VERSION_LABEL "%s")' % label_value, 1)
        with open(script, "w", encoding="utf-8") as fh:
            fh.write('set(APP_VERSION "1.0.0")\n' + seg + 'message("[${APP_VERSION_SHOWN}]")\n')
        r = run(["cmake", "-P", script])
        check("... the shown version of CMakeLists.txt with the label %r: %r" % (label_value, want), "[%s]" % want in r.stderr, r.stderr)
    # the release text, the update file and the download page take the names
    dd = os.path.join(dry, "dist")
    os.makedirs(dd)
    files = ["Quillbinder-1.0.0-x86_64.AppImage", "Quillbinder-1.0.0-Linux.AppImage", "quillbinder-1.0.0-update.qbpkg", "SHA256SUMS.txt"]
    for f in files:
        open(os.path.join(dd, f), "wb").write(b"x")
    r = run([sys.executable, "-I", os.path.join(dcopy, "tools", "release-notes.py"), dd])
    check("... release-notes.py: no label in the headline, no \"version\" warning, the files named",
          r.returncode == 0 and r.stdout.startswith("**Quillbinder 1.0.0**") and "This is a" not in r.stdout and "| Quillbinder-1.0.0-Linux.AppImage |" in r.stdout
          and "## What is new in 1.0.0" in r.stdout, r.stdout[:400] + r.stderr[-300:])
    # 0.116.0: the placeholder of the documents stood in the release text of 0.114.0 and 0.115.0 and in the window of the check for updates
    changes = os.path.join(dcopy, "docs", "CHANGES.md")
    with open(changes, encoding="utf-8") as fh:
        text = fh.read()
    with open(changes, "w", encoding="utf-8") as fh:
        fh.write(text.replace("## 1.0.0", "## 1.0.0\n\n- **Closing {{APP}} asks nothing any more.** {{APP}} saves at once.", 1))
    r = run([sys.executable, "-I", os.path.join(dcopy, "tools", "release-notes.py"), dd])
    short = run([sys.executable, "-I", os.path.join(dcopy, "tools", "release-notes.py"), "--whats-new"])
    check("... release-notes.py fills in the program's name, in the text on GitHub and in the short lines",
          "- **Closing Quillbinder asks nothing any more.** Quillbinder saves at once." in r.stdout and "{{" not in r.stdout
          and "Closing Quillbinder asks nothing any more" in short.stdout and "{{" not in short.stdout, r.stdout[-600:] + short.stdout[:300] + r.stderr[-300:])
    out = os.path.join(dry, "feed.json")
    r = run([sys.executable, "-I", os.path.join(dcopy, "tools", "update-feed.py"), "--dist", dd, "--tag", "v1.0.0", "--repo", "a/b", "--out", out])
    prog = json.load(open(out, encoding="utf-8"))["systems"]["linux-x86_64"]["program"] if r.returncode == 0 else {}
    check("... update-feed.py: version 1.0.0, label \"\", the AppImage and its full version in the release v1.0.0",
          prog.get("version") == "1.0.0" and prog.get("label") == "" and prog.get("appimage", {}).get("url", "").endswith("/releases/download/v1.0.0/Quillbinder-1.0.0-x86_64.AppImage")
          and prog.get("appimageFull", {}).get("url", "").endswith("/v1.0.0/Quillbinder-1.0.0-Linux.AppImage"), r.stderr[-300:] + str(prog)[:300])
    check("... and update-feed.py in the lines that the check for updates shows", "Closing Quillbinder asks nothing any more." in prog.get("whatsNew", []) and "{{" not in str(prog), str(prog)[:400])
    names_dir = os.path.join(dry, "names")
    os.makedirs(names_dir)
    for f in files[:3]:
        open(os.path.join(names_dir, f), "wb").write(b"")
    site = os.path.join(dry, "site")
    r = run([sys.executable, "-I", os.path.join(dcopy, "tools", "download-page.py"), names_dir, "v1.0.0", site])
    html = read("index.html", site) if r.returncode == 0 else ""
    # (0.103.1, item 218: the page's title has no version; the file names say it)
    check("... download-page.py: the page takes tag v1.0.0 and the names, shows the 1.0.0 files, no \"test version\" sentence",
          r.returncode == 0 and "releases/download/v1.0.0/Quillbinder-1.0.0-Linux.AppImage" in html and "<h1>Quillbinder</h1>" in html
          and "test version" not in html and "This is a" not in html, r.stderr[-300:])
finally:
    shutil.rmtree(dry, ignore_errors=True)

# the download page reads the number of every tag a release can have (the system's word and the label after it)
import importlib.util
spec = importlib.util.spec_from_file_location("download_page", os.path.join(ROOT, "tools", "download-page.py"))
dp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dp)
tags = {"v1.0.0": [1, 0, 0], "v1.0.0-windows": [1, 0, 0], "v1.0.0-android": [1, 0, 0], "v0.99.0-beta": [0, 99, 0],
        "v0.99.0-windows-experimental": [0, 99, 0], "v0.99.0-android-experimental": [0, 99, 0]}
check("download-page.py reads the number of v1.0.0, v1.0.0-windows, v1.0.0-android and the three 0.99.0 tags", all(dp.tag_version(t) == v for t, v in tags.items()),
      {t: dp.tag_version(t) for t in tags})
check("... and 1.0.0 is newer than 0.99.0 and 0.99.1 on every system, whatever the label",
      dp.tag_version("v1.0.0-windows") > dp.tag_version("v0.99.1-windows-experimental") and dp.tag_version("v1.0.0") > dp.tag_version("v0.99.0-beta")
      and dp.shown_of("v1.0.0") == "1.0.0" and dp.shown_of("v0.99.0-windows-experimental") == "0.99.0 windows experimental")

# 0.113.0: the check for updates shows the bold beginnings of the version's points in docs/CHANGES.md, and nothing around them: each has to be a sentence of its own ("The token.", "While the locks are closed,.")
section = re.search(r"^## (?=\d).*?$(.*?)(?=^## |\Z)", read("docs/CHANGES.md"), re.M | re.S)
starts = re.findall(r"^- \*\*(.+?)\*\*", section.group(1), re.M) if section else []
check("the points of the newest version in docs/CHANGES.md begin with whole sentences", bool(starts) and all(len(t.split()) >= 4 and re.search(r"[^.][.!?]$", t) for t in starts),
      [t for t in starts if len(t.split()) < 4 or not re.search(r"[^.][.!?]$", t)])

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
