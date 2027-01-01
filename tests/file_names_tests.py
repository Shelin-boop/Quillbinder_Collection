#!/usr/bin/env python3
"""Suite v0116u (0.116.0, the writer's wish): the names of a release's files, Quillbinder-<version>-<system>[-<what it is>].<extension>
(tools/file_names.py), and everything that makes, reads or names such a file: the scripts, the release workflow, the download page,
the release text, the update file, and the documents. An older program has to find its update under the new names, and the page has to
show the files of older releases beside the new ones. Offline.

  python3 -I tests/file_names_tests.py
"""
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {str(detail)[:1500]}"))
    FAILS += 0 if ok else 1


def read(rel, root=ROOT):
    with open(os.path.join(root, rel), encoding="utf-8") as fh:
        return fh.read()


def module(file):
    spec = importlib.util.spec_from_file_location(file.replace("-", "_")[:-3], os.path.join(ROOT, "tools", file))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


fn, dp = module("file_names.py"), module("download-page.py")
V = re.search(r'^set\(APP_VERSION "([^"]+)"\)', read("CMakeLists.txt"), re.M).group(1)
HOME = "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/"

NEW = {"Linux.AppImage": ("linux", "full"), "Windows.exe": ("windows", "full"), "Android.apk": ("android", "full"),
       "Linux-Translation-Server.AppImage": ("linux", "translation-server"), "Windows-Translation-Server.exe": ("windows", "translation-server"),
       "Linux-Sync-Server.tar.gz": ("linux", "sync-server"), "Linux-NAS-Server.tar.gz": ("linux", "nas-server")}
new = {k: "Quillbinder-%s-%s" % (V, k) for k in NEW}
# what the three releases of 0.115.0 and some before them carried
OLD = {"Quillbinder-0.115.0-full-beta-x86_64.AppImage": ("linux", "full"), "Quillbinder-0.115.0-full-beta-windows-x64-setup.exe": ("windows", "full"),
       "Quillbinder-0.115.0-beta-android-arm64.apk": ("android", "full"), "Quillbinder-Translation-Server-0.115.0-beta-x86_64.AppImage": ("linux", "translation-server"),
       "Quillbinder-Translation-Server-0.115.0-beta-windows-x64-setup.exe": ("windows", "translation-server"),
       "quillbinder-sync-server-0.115.0.tar.gz": ("linux", "sync-server"), "quillbinder-server-0.115.0-docker-image.tar.gz": ("linux", "nas-server"),
       "Quillbinder-0.107.0-beta-x86_64.AppImage": ("linux", "small"), "Quillbinder-0.90.4-windows-x64-setup.exe": ("windows", "small"),
       "Quillbinder-0.90.4-full-windows-x64.zip": ("windows", "full-zip"), "Quillbinder-0.90.4-windows-x64.zip": ("windows", "small-zip"),
       "Quillbinder-0.90.4-windows-x64-symbols.zip": ("windows", "symbols")}
NONE = ["SHA256SUMS.txt", "SHA256SUMS.txt.sig", "compose.yaml", "compose-de.yaml", "RELEASE_HANDOVER.md", "THIRD-PARTY-SOURCES.txt", "full-setup.sha256",
        "quillbinder-signing-public.pem", "media-all-formats.qbpkg", "Quillbinder-Translation-Server-0.115.0-beta-windows-x64-setup.exe.sha256",
        "Quillbinder-%s-Linux.exe" % V, "Quillbinder-%s-Linux-Other-Thing.tar.gz" % V, "Quillbinder-%s-Android-Sync-Server.tar.gz" % V]

# ---------------------------------------------------------------- the names themselves
check("every new name says version, system and what the file is", all(fn.kind(new[k]) == v for k, v in NEW.items()), {n: fn.kind(n) for n in new.values()})
check("the names of the releases up to 0.115 are still understood", all(fn.kind(n) == v for n, v in OLD.items()), {n: fn.kind(n) for n in OLD})
check("no other file is taken for one of them", all(fn.kind(n) == ("", "") for n in NONE), {n: fn.kind(n) for n in NONE if fn.kind(n) != ("", "")})
check("a release without a word, 1.0.0, has names of the same pattern", fn.kind("Quillbinder-1.0.0-Linux.AppImage") == ("linux", "full") and fn.kind("Quillbinder-1.0.0-Windows.exe") == ("windows", "full"))


# ---------------------------------------------------------------- who makes the files: the very lines of the scripts
def made(rel, var, **env):
    line = next(l.strip() for l in read(rel).splitlines() if re.match(r"\s*(local )?%s=" % var, l)).replace("local ", "")
    r = subprocess.run(["bash", "-c", "%s\n%s\nprintf %%s \"$%s\"" % ("\n".join("%s=%s" % kv for kv in env.items()), line, var)], capture_output=True, text=True)
    return os.path.basename(r.stdout)


names = {
    "the program": (made("packaging/linux/build-full-appimage.sh", "OUT", BUILD="b", APP_NAME="Quillbinder", VERSION=V, LABEL="beta"), "Linux.AppImage"),
    "the translation server": (made("translation-server/packaging/build-appimage.sh", "OUT", BUILD="b", VERSION=V, LABEL="beta"), "Linux-Translation-Server.AppImage"),
    "the sync server": (made("tools/sync-server-archive.sh", "name", version=V) + ".tar.gz", "Linux-Sync-Server.tar.gz"),
    "the server for a NAS": (made("nas-server/packaging/build-image.sh", "file", out="b", version=V), "Linux-NAS-Server.tar.gz"),
}
for what, (got, want) in names.items():
    check("%s is made as %s" % (what, new[want]), got == new[want], got)
for rel in ("nas-server/packaging/check-image.sh", "nas-server/packaging/publish-image.sh"):
    line = next(l for l in read(rel).splitlines() if l.startswith('version=$(basename "$file")'))
    r = subprocess.run(["bash", "-c", "file=/x/%s\n%s\necho \"[$version]\"" % (new["Linux-NAS-Server.tar.gz"], line)], capture_output=True, text=True)
    check("%s reads the version out of the name" % os.path.basename(rel), r.stdout.strip() == "[%s]" % V, r.stdout + r.stderr)

# ---------------------------------------------------------------- the release workflow, run on a folder with the files it meets
wf = read(".github/workflows/release.yml")
with tempfile.TemporaryDirectory() as tmp:
    small = "Quillbinder-%s-beta-x86_64.AppImage" % V
    for d in ("dist", "build-appimage", "assembled/dist", "release/dist", "build-nas-image", "nas-image"):
        os.makedirs(os.path.join(tmp, d))
    for p in ("dist/" + small, "build-appimage/" + new["Linux.AppImage"], "assembled/dist/" + small, "assembled/dist/" + new["Linux.AppImage"],
              "build-nas-image/" + new["Linux-NAS-Server.tar.gz"], "build-nas-image/compose.yaml", "build-nas-image/compose-de.yaml"):
        open(os.path.join(tmp, p), "w").close()

    def sh(text):
        r = subprocess.run(["bash", "-euc", text], capture_output=True, text=True, cwd=tmp)
        return r.stdout.strip() if r.returncode == 0 else "rc=%d %s" % (r.returncode, r.stderr)

    lines = [l.strip() for l in wf.splitlines()]
    check("release.yml: the first check takes the program alone", sh("echo " + re.search(r'ci-step\.sh e2e packaging/linux/e2e-appimage\.sh (".*?\)")', wf).group(1)) == "dist/" + small)
    sh(next(l for l in lines if l.startswith("cp build-appimage/") and l.endswith(" dist/") and "Linux" in l))
    check("... the second one the full version", sh("echo " + re.search(r'ci-step\.sh e2e-full packaging/linux/e2e-appimage\.sh (".*?\)")', wf).group(1)) == "dist/" + new["Linux.AppImage"], os.listdir(tmp + "/dist"))
    sh(next(l for l in lines if l.startswith("cp assembled/dist/")))
    check("... the release gets the full version and not the program alone", os.listdir(tmp + "/release/dist") == [new["Linux.AppImage"]], os.listdir(tmp + "/release/dist"))
    sh(next(l for l in lines if l.startswith("cp build-nas-image/")))
    image = new["Linux-NAS-Server.tar.gz"]
    check("... the server for a NAS is handed on with its two texts, checked, and put into the registry",
          sorted(os.listdir(tmp + "/nas-image")) == sorted([image, "compose.yaml", "compose-de.yaml"])
          and sh("echo " + re.search(r"check-image\.sh (nas-image/\S+)", wf).group(1)) == "nas-image/" + image and sh("echo " + re.search(r"publish-image\.sh (nas-image/\S+)", wf).group(1)) == "nas-image/" + image)
    there = re.search(r"grep -Eq -- ('\S+')", wf)
    done = lambda *files: there is not None and sh("printf '%%s\\n' %s | grep -Eq -- %s && echo yes || echo no" % (" ".join(files), there.group(1))) == "yes"
    check("... a release is complete when it has the full version, under either name", done("a.txt", new["Linux.AppImage"]) and done("Quillbinder-0.115.0-full-beta-x86_64.AppImage")
          and not done(small, new["Linux-Translation-Server.AppImage"], "SHA256SUMS.txt"))
    # the official add-ons are checked with the newest program: its file is looked up among those of its release
    pick = re.search(r"grep -E ('\^Quillbinder\S+')", read(".github/workflows/addon-release.yml"))
    found = lambda *files: sh("printf '%%s\\n' %s | grep -E %s | head -1" % (" ".join(files), pick.group(1))) if pick else None
    check("addon-release.yml finds the program among the files of a release, under either name", found(new["Linux-Translation-Server.AppImage"], new["Linux.AppImage"]) == new["Linux.AppImage"]
          and found("Quillbinder-0.115.0-full-beta-x86_64.AppImage", "Quillbinder-Translation-Server-0.115.0-beta-x86_64.AppImage") == "Quillbinder-0.115.0-full-beta-x86_64.AppImage")

# ---------------------------------------------------------------- the update file: older programs find the new files
with tempfile.TemporaryDirectory() as tmp:
    def feed(system, files, tag, previous=None):
        dist = tempfile.mkdtemp(dir=tmp)
        for f in files:
            with open(os.path.join(dist, f), "w") as fh:
                fh.write(f)
        out = os.path.join(dist, "feed.json")
        args = [sys.executable, "-I", os.path.join(ROOT, "tools", "update-feed.py"), "--system", system, "--dist", dist, "--tag", tag, "--repo", "Shelin-boop/Quillbinder_Collection", "--out", out]
        r = subprocess.run(args + (["--previous", previous] if previous else []), capture_output=True, text=True)
        return (json.load(open(out, encoding="utf-8")), out) if r.returncode == 0 else ({"systems": {}, "said": r.stderr}, None)

    lin, path = feed("linux-x86_64", [new[k] for k in NEW if k.startswith("Linux")] + ["SHA256SUMS.txt"], "v%s-beta" % V)
    prog = lin["systems"].get("linux-x86_64", {}).get("program", {})
    check("Linux: the update file offers the program under its new name, and none of the servers",
          prog.get("version") == V and prog.get("appimageFull", {}).get("url") == HOME + "v%s-beta/%s" % (V, new["Linux.AppImage"])
          and "appimage" not in prog and "Server" not in json.dumps(lin), lin)
    win, path = feed("windows-x64", [new["Windows.exe"], new["Windows-Translation-Server.exe"]], "v%s-windows-beta" % V, path)
    prog = win["systems"].get("windows-x64", {}).get("program", {})
    entry = prog.get("setupFull", {})
    check("Windows: the address leads to the new file, and the server is not offered", entry.get("url") == HOME + "v%s-windows-beta/%s" % (V, new["Windows.exe"]) and "setup" not in prog and "Server" not in json.dumps(win), win)
    # the rule of Windows 0.108 to 0.115 (src/core/UpdateCheck.cpp, offersFor): another name, and it says that there is no update
    name = entry.get("name", "")
    check("... and the name is one that Windows up to 0.115 takes", name.startswith("Quillbinder-%s-full-" % prog.get("version")) and name.endswith("-windows-x64-setup.exe"), entry)
    check("... with the size and the checksum of the new file", entry.get("size") == len(new["Windows.exe"]) and len(entry.get("sha256", "")) == 64, entry)
    andr, path = feed("android-arm64", [new["Android.apk"], new["Linux-Sync-Server.tar.gz"]], "v%s-android-beta" % V, path)
    prog = andr["systems"].get("android-arm64", {}).get("program", {})
    check("Android: the app under its new name; the lines of the other systems stay", prog.get("apk", {}).get("url") == HOME + "v%s-android-beta/%s" % (V, new["Android.apk"])
          and andr["systems"].get("linux-x86_64") == lin["systems"].get("linux-x86_64") and andr["systems"].get("windows-x64") == win["systems"].get("windows-x64"), andr)
    old, _p = feed("windows-x64", ["Quillbinder-%s-full-beta-windows-x64-setup.exe" % V], "v%s-windows-beta" % V)
    check("... a file with an old name keeps it", old["systems"].get("windows-x64", {}).get("program", {}).get("setupFull", {}).get("name") == "Quillbinder-%s-full-beta-windows-x64-setup.exe" % V, old)

    # ------------------------------------------------------------ the release text
    dist = tempfile.mkdtemp(dir=tmp)
    for k in NEW:
        open(os.path.join(dist, new[k]), "w").close()
    for f in ("compose.yaml", "compose-de.yaml"):
        open(os.path.join(dist, f), "w").close()
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "release-notes.py"), dist], capture_output=True, text=True)
    row = lambda k, text: "| %s | %s" % (new[k], text) in r.stdout
    check("the release text says of each file what it is", r.returncode == 0 and "1. Download **%s**" % new["Linux.AppImage"] in r.stdout and row("Linux.AppImage", "**The full version**")
          and row("Linux-Translation-Server.AppImage", "Quillbinder Translation Server") and row("Linux-NAS-Server.tar.gz", "Quillbinder Server as a file")
          and "1. Download **%s**" % new["Windows.exe"] in r.stdout and new["Android.apk"] in r.stdout, r.stdout[:3000] + r.stderr)

# ---------------------------------------------------------------- the download page: new and old releases side by side
olds = lambda system: [n for n, (s, w) in OLD.items() if "0.115.0" in n and s == system]
link = lambda tag, n: 'href="%s%s/%s"' % (HOME, tag, n)
T = "v%s-beta" % V
page = dp.page([new[k] for k in NEW if k.startswith("Linux")] + ["compose.yaml", "compose-de.yaml"], T, [(olds("windows"), "v0.115.0-windows-beta"), (olds("android") + ["quillbinder-sync-server-0.115.0.tar.gz"], "v0.115.0-android-beta"),
                                                                                                        (olds("linux") + ["compose.yaml", "compose-de.yaml"], "v0.115.0-beta")])
check("Linux is out, Windows and Android not yet: each system has its newest file",
      link(T, new["Linux.AppImage"]) in page and link("v0.115.0-windows-beta", "Quillbinder-0.115.0-full-beta-windows-x64-setup.exe") in page
      and link("v0.115.0-android-beta", "Quillbinder-0.115.0-beta-android-arm64.apk") in page and "0.115.0-full-beta-x86_64" not in page, page)
check("... the servers, too", link(T, new["Linux-NAS-Server.tar.gz"]) in page and link(T, new["Linux-Sync-Server.tar.gz"]) in page and link(T, new["Linux-Translation-Server.AppImage"]) in page
      and link("v0.115.0-windows-beta", "Quillbinder-Translation-Server-0.115.0-beta-windows-x64-setup.exe") in page and link(T, "compose.yaml") in page and "docker-image" not in page, page)
check("... the line that installs the sync server fits its archive", "tar xzf %s &amp;&amp; sudo ./%s/install-relay.sh" % (new["Linux-Sync-Server.tar.gz"], new["Linux-Sync-Server.tar.gz"][:-7]) in page)
page = dp.page([new["Windows.exe"], new["Windows-Translation-Server.exe"]], "v%s-windows-beta" % V, [([new[k] for k in NEW if k.startswith("Linux")], T), ([new["Android.apk"], new["Linux-Sync-Server.tar.gz"]], "v%s-android-beta" % V)])
check("all three are out: every new name has its button and nothing is listed twice or as \"the program alone\"",
      all(len(re.findall(re.escape("/%s\"" % n), page)) == 1 for n in new.values()) and "The program alone" not in page, page)
check("... and the Windows card speaks of a setup program, not of a zip file", "zip" not in page[page.find('data-system="windows"'):page.find('data-system="linux"')], page)

# ---------------------------------------------------------------- the documents name the files as a release has them
OLD_NAME = re.compile(r"full-(?:\{\{LABEL\}\}|beta|<label>)-|docker-image\.tar|quillbinder-sync-server-|Translation-Server-(?:\d|<)|&gt;-x86_64\.AppImage|windows-x64-setup")
docs = ["README.md", "docs/manual.md", "docs/quick-start.md", "docs/nas-guide.md", "docs/i18n/de/manual.md", "docs/i18n/de/quick-start.md", "docs/i18n/de/nas-guide.md", "packaging/server/README.md", "packaging/README.md"]
stale = {d: OLD_NAME.findall(read(d)) for d in docs if OLD_NAME.search(read(d))}
check("no document names a file in the old way", not stale, stale)
check("the manual and the guide name the files of the servers in both languages", all("Quillbinder-<version>-Linux-NAS-Server.tar.gz" in read(d) and "Quillbinder-<version>-Linux-Sync-Server.tar.gz" in read(d) for d in ("docs/manual.md", "docs/i18n/de/manual.md"))
      and "Quillbinder-<version>-Linux-NAS-Server.tar.gz" in read("docs/nas-guide.md") and "Quillbinder-<Version>-Linux-NAS-Server.tar.gz" in read("docs/i18n/de/nas-guide.md"))

print(f"\n{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
