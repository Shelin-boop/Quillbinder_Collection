#!/usr/bin/env python3
"""Suite verlines: the version line of CMakeLists.txt and everything that reads it, offline.

Android 0.109.0: the Android line holds Android alone (Linux and Windows have code bases of their own since 2026-12-17).
CMakeLists.txt has one version line, APP_VERSION_ANDROID with APP_VERSION_LABEL_ANDROID, which the build takes as
APP_VERSION and APP_VERSION_LABEL; the scripts and workflows read the Android names; the Python tools' cmake_var()
follows the one step from APP_VERSION to APP_VERSION_ANDROID; the runtime line is found at any indentation.
(Until Android 0.108 this suite checked the three lines of Linux, Windows and Android.)

  python3 -I tests/version_lines_tests.py
"""
import importlib.util
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


cm = read("CMakeLists.txt")
line = lambda name: (re.search(r'^set\(%s\s+"([^"]*)"\)' % name, cm, re.M) or [None, None])[1]
andr, label = line("APP_VERSION_ANDROID"), line("APP_VERSION_LABEL_ANDROID")

# ---------------------------------------------------------------- the lines
check("one version line, 0.x.y, with its label", bool(andr and re.fullmatch(r"\d+\.\d+\.\d+", andr)) and label is not None
      and re.fullmatch(r"[a-z0-9]*", label or "") is not None, (andr, label))
# (Android 0.110.0; the user, 2026-12-22) after 0.109.2 rc4 no release candidates on any system: a version is a beta or a stable one (a
# stable one can also do without a word, as the names of 1.0.0 were planned), and the texts a reader sees say the same
check("the label is beta or stable, or empty for a normal release: no release candidates any more", label in ("beta", "stable", ""), label)
texts = {f: read(f) for f in ("README.md", "SECURITY.md", "CONTRIBUTING.md", ".github/ISSUE_TEMPLATE/bug-report.yml",
                              ".github/ISSUE_TEMPLATE/feature-request.yml", "docs/manual.md", "docs/quick-start.md")}
old = {f: re.findall(r"\brc\d+\b|release candidate", t) for f, t in texts.items()}
check("... README, the security and contribution pages, the forms and the guides name no release candidate", not any(old.values()),
      {f: o for f, o in old.items() if o})
said = {f: re.findall(r"\*{0,2}Quillbinder(?: for Android)? is (\w+) software", texts[f]) for f in ("README.md", "SECURITY.md")}
check("... and README and SECURITY.md say the label of this version", all(s == ([label] if label else []) for s in said.values()), said)
# 0.116.0: 0.114 and 0.115 handed out the text for the NAS with the server of 0.113, and README named 0.113 for sharing with a computer
xy = ".".join((andr or "").split(".")[:2])
asks = {f: re.findall(r"^\s*image:\s*ghcr\.io/shelin-boop/quillbinder-server:(\S+)", read(f), re.M) for f in ("nas-server/compose.yaml", "nas-server/compose-de.yaml")}
check("the two texts for the Docker app of a NAS ask for the server with this version's first two numbers", all(v == [xy] for v in asks.values()), asks)
check("... and README names them for sharing a project with a computer", "the same first two numbers (%s here)" % xy in texts["README.md"])
check("the release's text says \"a beta version\", not \"an\"", "This is a $LABEL Android version" in read(".github/workflows/release-android.yml"))
check("the build takes them as APP_VERSION and APP_VERSION_LABEL, before the shown version is made",
      'set(APP_VERSION "${APP_VERSION_ANDROID}")' in cm and 'set(APP_VERSION_LABEL "${APP_VERSION_LABEL_ANDROID}")' in cm
      and cm.index('set(APP_VERSION_LABEL "${APP_VERSION_LABEL_ANDROID}")') < cm.index("set(APP_VERSION_SHOWN"))
check("no line of another system", "APP_VERSION_WINDOWS" not in cm and "APP_VERSION_LABEL_WINDOWS" not in cm
      and len(re.findall(r'^\s*set\(APP_VERSION\s', cm, re.M)) == 1 and len(re.findall(r'^\s*set\(APP_VERSION_LABEL\s', cm, re.M)) == 1)
check("a configure for anything but Android stops (a check after project())",
      cm.index("project(${APP_ID}") < cm.index("if(NOT ANDROID)\n  message(FATAL_ERROR \"The Android line builds for Android only"))

# ---------------------------------------------------------------- the shell lines of the scripts and workflows
readers, wrong = [], []
for base in ("packaging", "tools", ".github/workflows", "addons"):
    for dirpath, _, files in os.walk(os.path.join(ROOT, base)):
        for f in files:
            if not f.endswith((".sh", ".yml", ".py")):
                continue
            rel = os.path.relpath(os.path.join(dirpath, f), ROOT)
            for m in re.finditer(r"s/\^set\((APP_VERSION\w*)", read(rel)):
                readers.append((rel, m.group(1)))
                if m.group(1) not in ("APP_VERSION_ANDROID", "APP_VERSION_LABEL_ANDROID"):
                    wrong.append((rel, m.group(1)))
check("every script and workflow that reads a version line with sed reads the Android names", readers and not wrong, wrong)
check("... among them android-ci.sh and release-android.yml",
      {"packaging/android/android-ci.sh", ".github/workflows/release-android.yml"} <= {r for r, _ in readers}, readers)


def sed(expr, text):
    r = subprocess.run(["sed", "-n", expr], input=text, capture_output=True, text=True)
    return r.stdout.strip().splitlines()


check("their sed finds the number and the label", sed(r's/^set(APP_VERSION_ANDROID *"\(.*\)")/\1/p', cm) == [andr]
      and sed(r's/^set(APP_VERSION_LABEL_ANDROID *"\(.*\)")/\1/p', cm) == [label])
runtime = sed(r's/^ *set(APP_RUNTIME "\(android-[^"]*\)")/\1/p', cm)
check("the runtime line (android-...) is found by the Android scripts' sed", len(runtime) == 1 and runtime[0].startswith("android-qt6."),
      runtime)
bad = []
for rel in ("packaging/android/android-media.sh", "packaging/android/android-engines.sh", "packaging/android/android-speech.sh",
            "packaging/android/android-translator.sh", ".github/workflows/release-android.yml"):
    if "s/^ *set(APP_RUNTIME" not in read(rel):
        bad.append(rel)
check("... in the scripts that name the runtime of a package", not bad, bad)

# ---------------------------------------------------------------- the Python tools
values = {}
for tool in ("update-feed", "download-page", "make-package", "addon-entry"):   # (Android 0.109.0: no release-notes.py)
    spec = importlib.util.spec_from_file_location(tool.replace("-", "_"), os.path.join(ROOT, "tools", tool + ".py"))
    mod = importlib.util.module_from_spec(spec)
    argv, sys.argv = sys.argv, [tool]
    try:
        spec.loader.exec_module(mod)
    except SystemExit:
        pass
    finally:
        sys.argv = argv
    values[tool] = (mod.cmake_var("APP_VERSION"), mod.cmake_var("APP_VERSION_LABEL"), mod.cmake_var("APP_RUNTIME"))
check("the Python tools read APP_VERSION, APP_VERSION_LABEL and APP_RUNTIME as the Android line's values",
      all(v == (andr, label, runtime[0] if runtime else None) for v in values.values()), values)

# ---------------------------------------------------------------- the update file of an APK-only release
# (Android 0.109.0, items 354, 355 and 404) the release publishes the APK alone, which carries the engines: Android's block names the
# APK and no engine package, not even one the file before named (an older release's); other add-ons of the block stay
import json, subprocess, tempfile
with tempfile.TemporaryDirectory() as tmp:
    dist = os.path.join(tmp, "dist")
    os.mkdir(dist)
    name = "Quillbinder-%s-Android.apk" % andr
    with open(os.path.join(dist, name), "wb") as f:
        f.write(b"apk")
    old = lambda i: {"id": i, "name": i, "version": "1.0", "minApp": "", "runtime": "x", "security": [], "whatsNew": [],
                     "file": {"url": "https://example.invalid/old/%s-android-arm64.qbpkg" % i, "size": 1, "sha256": "0" * 64}}
    prev = os.path.join(tmp, "previous.json")
    with open(prev, "w") as f:
        json.dump({"format": 1, "date": "2026-12-01T00:00:00Z", "systems": {
            "android-arm64": {"addons": [old("ai-engine"), old("handwriting-engine"), old("voice-engine"), old("other-addon"),
                                         old("dictionary-es")]},
            "linux-x86_64": {"addons": [dict(old("dictionary-fr"), runtime=""), dict(old("template-linux"), runtime="")]}}}, f)
    out = os.path.join(tmp, "updates-1.json")
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "update-feed.py"), "--dist", dist, "--tag", "v-test",
                        "--repo", "o/r", "--out", out, "--system", "android-arm64", "--runtime", runtime[0] if runtime else "",
                        "--previous", prev, "--label", label], capture_output=True, text=True, cwd=ROOT)
    block = (json.load(open(out))["systems"]["android-arm64"] if r.returncode == 0 and os.path.isfile(out) else {})
    ids = [a.get("id") for a in block.get("addons") or []]
    check("an APK-only release: Android's block names the APK and no engine package, other add-ons stay",
          r.returncode == 0 and str(((block.get("program") or {}).get("apk") or {}).get("url", "")).endswith("/" + name)
          and not any(str(i).endswith("-engine") for i in ids) and "other-addon" in ids, (r.returncode, r.stderr[-300:], ids))
    # (0.113.0) "what's new" in the update window are the bold beginnings of this version's points in docs/CHANGES.md: each has
    # to say something by itself (0.112.0 had "The token." and "While the locks are closed,." there)
    news = (block.get("program") or {}).get("whatsNew") or []
    with open(os.path.join(ROOT, "docs", "CHANGES.md"), encoding="utf-8") as f:
        section = re.search(r"^## %s\b.*?$(.*?)(?=^## |\Z)" % re.escape(andr), f.read(), re.M | re.S)
    starts = re.findall(r"^- \*\*(.+?)\*\*", section.group(1), re.M) if section else []
    halves = [s for s in starts if len(s.split()) < 4 or not s.endswith(".") or s.endswith("...")]
    check("what is new in the update file: every line is a whole sentence", len(news) >= 1 and not halves, (news, halves))
    # (Android 0.109.0, item 369; the release of 2026-12-21 stopped at it) English and German are inside the APK: no dictionary
    # add-on in Android's block, neither one the Android block before named nor one of Linux's; Linux's other add-ons stay
    check("... and no dictionary add-on, neither Android's earlier one nor Linux's; Linux's template stays",
          r.returncode == 0 and not any(str(i).startswith("dictionary-") for i in ids) and "template-linux" in ids, ids)

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
