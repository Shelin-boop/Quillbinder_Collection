#!/usr/bin/env python3
"""Suite addonentry (0.93.1): the official entry of Translation and Proofreading 1.3 and the add-on's own packaging.

  - to-do item 23: an entry may name the add-on's folder in its repository ("folder"; the project's own add-on lives in
    addons/translation-proofreading/source of Quillbinder's repository): tools/addon-entry.py runs the commands there,
    keys the cache by files there, archives only that folder, and refuses a folder outside the repository; the real
    entry describes 1.3 and its folder has what its commands use;
  - to-do item 52: the add-on's own make-package.py names Quillbinder's runtime (read from CMakeLists.txt), not an
    older one of its own;
  - to-do item 369, stage 3b (Android 0.109.0): the Android line's entries describe the Android build alone, at their
    top (no "windows" or "android" block, no Ubuntu packages or system libraries); --android changes nothing,
    --windows is refused; the add-on's make-package.py makes Android packages only.

Offline, Python only (a made-up repository in a temporary folder).

  python3 -I tests/addon_entry_tests.py
"""
import json
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(ROOT, "tools", "addon-entry.py")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def cmake(name, android=False):
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        text = f.read()
    if android:  # Android's line (inside if(ANDROID) up to Android 0.108, the only one since 0.109.0)
        m = re.search(r'^\s*set\(%s "(android-[^"]+)"\)' % re.escape(name), text, re.M)
    else:
        m = re.search(r'^set\(%s "([^"]+)"\)' % re.escape(name), text, re.M)
    return m.group(1) if m else ""


def tool(*args, cwd=None):
    r = subprocess.run([sys.executable, "-I", TOOL] + list(args), capture_output=True, text=True, cwd=cwd)
    return r.returncode, r.stdout + r.stderr


def git(repo, *args):
    return subprocess.run(["git", "-C", repo, "-c", "user.name=c", "-c", "user.email=c@c"] + list(args), check=True,
                          capture_output=True, text=True).stdout.strip()


# ---------------------------------------------------------------- item 23: the folder field
with tempfile.TemporaryDirectory() as tmp:
    repo = os.path.join(tmp, "repo")
    folder = "addons/sample/source"
    src = os.path.join(repo, folder)
    os.makedirs(os.path.join(src, "packaging"))
    with open(os.path.join(repo, "TOP-LEVEL.txt"), "w") as f:
        f.write("not part of the add-on\n")
    with open(os.path.join(src, "packaging", "deps.sh"), "w") as f:
        f.write("echo deps\n")
    with open(os.path.join(src, "README.md"), "w") as f:
        f.write("the add-on\n")
    subprocess.run(["git", "init", "-q", repo], check=True)
    git(repo, "add", "-A")
    git(repo, "commit", "-qm", "sample")
    commit = git(repo, "rev-parse", "HEAD")
    entry = {
        "format": 1, "id": "sample-addon", "name": "Sample Add-on", "version": "1.0", "repository": "someone/sample",
        "commit": commit, "folder": folder, "author": "Someone", "license": "MIT", "reviewed": "2026-11-24",
        "summary": "For the checks.",
        "build": {"cachePaths": ["deps/install"], "cacheKeyFiles": ["packaging/deps.sh"],
                  "setup": ["pwd > setup-ran.txt"], "steps": ["test -f README.md && echo steps > steps-ran.txt"],
                  "toolchainLibraries": [{"name": "A runtime of the toolchain", "source": "https://example.org/toolchain"}]},
    }
    path = os.path.join(tmp, "sample-addon.json")
    with open(path, "w") as f:
        json.dump(entry, f)

    rc, out = tool("check", path)
    check("addon-entry.py check: the entry with a folder is accepted and names it", rc == 0 and ("folder=%s" % folder) in out, out)
    check("... its release tag ends in -android (apart from the Linux and Windows releases of the same add-on)",
          "tag=sample-addon" not in out and "tag=addon-sample-addon-1.0-android" in out, out)
    rc2, out2 = tool("check", path, "--android")
    rc3, out3 = tool("check", path, "--windows")
    check("--android changes nothing (the workflow passes it); --windows is refused: the Android line has no Windows build",
          rc2 == 0 and out2 == out and rc3 == 2 and "no Windows build" in out3, out2 + out3)
    rc, out = tool("cache", path, repo)
    check("cache: the folders kept are inside the add-on's folder",
          rc == 0 and os.path.join(src, "deps/install") in out and os.path.join(repo, "deps/install") + "\n" not in out, out)
    rc, out = tool("run", path, "setup", repo)
    ran = open(os.path.join(src, "setup-ran.txt")).read().strip() if os.path.exists(os.path.join(src, "setup-ran.txt")) else ""
    check("run setup: the commands run in the add-on's folder", rc == 0 and os.path.realpath(ran) == os.path.realpath(src),
          "%s / %s" % (ran, out))
    rc, out = tool("run", path, "steps", repo)
    check("run steps: a path of the entry is a path inside the folder", rc == 0 and os.path.exists(os.path.join(src, "steps-ran.txt")), out)
    files = os.path.join(tmp, "files")
    rc, out = tool("sources", path, repo, files)
    names = []
    archive = os.path.join(files, "sample-addon-1.0-android-source.tar.gz")
    if os.path.exists(archive):
        with tarfile.open(archive) as t:
            names = t.getnames()
    check("sources: the archive holds the add-on's folder of the reviewed commit, nothing of the repository's top",
          rc == 0 and "sample-addon-1.0/README.md" in names and "sample-addon-1.0/packaging/deps.sh" in names
          and not any("TOP-LEVEL" in n or "addons/" in n for n in names), "%s %s" % (names, out))
    sources_txt = open(os.path.join(files, "SOURCES.txt")).read() if os.path.exists(os.path.join(files, "SOURCES.txt")) else ""
    check("sources: SOURCES.txt names the folder beside the commit, the toolchain's library and where Qt for Android comes from",
          ("its folder %s" % folder) in sources_txt and "A runtime of the toolchain" in sources_txt
          and "Quillbinder for Android brings Qt" in sources_txt, sources_txt[:600])
    refused = []
    for key, value in (("windows", {"commit": commit, "build": {"steps": ["true"]}}),
                       ("android", {"commit": commit, "build": {"steps": ["true"]}})):
        with open(path, "w") as f:
            json.dump(dict(entry, **{key: value}), f)
        rc, out = tool("check", path)
        refused.append(rc == 2 and ("\"%s\" block" % key) in out)
    for key, value in (("packages", ["libgomp1"]),
                       ("systemLibraries", [{"file": "lib/libgomp.so.1", "from": "/usr/lib/x86_64-linux-gnu/libgomp.so.1"}]),
                       ("redistributables", [{"file": "vcomp140.dll", "name": "A DLL"}])):
        with open(path, "w") as f:
            json.dump(dict(entry, build=dict(entry["build"], **{key: value})), f)
        rc, out = tool("check", path)
        refused.append(rc == 2)
    check("refused: an entry with a windows or android block, or a build with Ubuntu packages, system libraries or "
          "Microsoft's redistributables", refused == [True] * 5, str(refused))
    for bad in ("../outside", "/abs/path", "addons/../../x"):
        e2 = dict(entry, folder=bad)
        with open(path, "w") as f:
            json.dump(e2, f)
        rc, out = tool("check", path)
        check("a folder outside the repository is refused (%s)" % bad, rc != 0 and "folder" in out, out)
    e3 = dict(entry, build=dict(entry["build"], cacheKeyFiles=[]))
    del e3["folder"]
    with open(path, "w") as f:
        json.dump(e3, f)
    rc, out = tool("cache", path, repo)
    check("without a folder the repository's top is the add-on's folder (as before)",
          rc == 0 and os.path.join(repo, "deps/install") in out, out)

# ---------------------------------------------------------------- the test data's download tries three times
with tempfile.TemporaryDirectory() as tmp:
    bindir = os.path.join(tmp, "bin")
    os.makedirs(bindir)
    count = os.path.join(tmp, "count")
    with open(os.path.join(bindir, "gh"), "w") as f:
        f.write("#!/bin/sh\nn=$(cat %s 2>/dev/null || echo 0); n=$((n+1)); echo $n > %s\n[ $n -ge 3 ]\n" % (count, count))
    os.chmod(os.path.join(bindir, "gh"), 0o755)
    entry = {"format": 1, "id": "sample-addon", "name": "Sample Add-on", "version": "1.0", "repository": "someone/sample",
             "commit": "0" * 40, "author": "Someone", "license": "MIT", "reviewed": "2026-11-24", "summary": "For the checks.",
             "build": {"steps": ["true"], "testData": {"variable": "TD", "downloads": [{"release": "data-1"}]}}}
    path = os.path.join(tmp, "sample-addon.json")
    with open(path, "w") as f:
        json.dump(entry, f)
    env = dict(os.environ, PATH=bindir + os.pathsep + os.environ.get("PATH", ""))
    r = subprocess.run([sys.executable, "-I", TOOL, "fetch-testdata", path, os.path.join(tmp, "data")], capture_output=True,
                       text=True, env=env)
    check("fetch-testdata: a download cut off twice is tried again and then succeeds",
          r.returncode == 0 and open(count).read().strip() == "3", r.stdout + r.stderr)
    os.remove(count)
    with open(os.path.join(bindir, "gh"), "w") as f:
        f.write("#!/bin/sh\nexit 1\n")
    r = subprocess.run([sys.executable, "-I", TOOL, "fetch-testdata", path, os.path.join(tmp, "data")], capture_output=True,
                       text=True, env=env)
    check("fetch-testdata: after three failed tries it stops with a message", r.returncode != 0 and "three tries" in r.stdout + r.stderr,
          r.stdout + r.stderr)

# ---------------------------------------------------------------- the release text names the program the package needs
with tempfile.TemporaryDirectory() as tmp:
    entry = {"format": 1, "id": "sample-addon", "name": "Sample Add-on", "version": "1.0", "repository": "someone/sample",
             "commit": "0" * 40, "author": "Someone", "license": "MIT", "reviewed": "2026-11-24", "summary": "For the checks.",
             "build": {"steps": ["true"]}}
    path = os.path.join(tmp, "sample-addon.json")
    with open(path, "w") as f:
        json.dump(entry, f)
    for min_app, want in (("0.93.0", "Quillbinder for Android 0.93.0 or later"), ("0.80.0", "Quillbinder for Android 0.91.3 or later")):
        files = os.path.join(tmp, "files-%s" % min_app)
        os.makedirs(files)
        pkg = os.path.join(files, "sample-addon.qbpkg")
        with zipfile.ZipFile(pkg, "w") as z:
            z.writestr("manifest.json", json.dumps({"id": "sample-addon", "version": "1.0", "minApp": min_app}))
        out = os.path.join(tmp, "notes.md")
        rc, msg = tool("notes", path, pkg, files, out)
        notes = open(out).read() if os.path.exists(out) else ""
        check("the release text of a package with minApp %s says \"%s\", for Android alone" % (min_app, want),
              rc == 0 and want in notes and "Sample Add-on 1.0 for Android" in notes and "Linux" not in notes
              and "Windows" not in notes, msg + notes[:600])

# ---------------------------------------------------------------- item 23 (1.6 since 0.99.0): the real entry describes the manifest's version
real_path = os.path.join(ROOT, "official-addons", "translation-proofreading.json")
real = json.load(open(real_path, encoding="utf-8"))
tp = os.path.join(ROOT, real.get("folder", "-"))
manifest = json.load(open(os.path.join(ROOT, "addons", "translation-proofreading", "source", "packaging", "manifest.json"), encoding="utf-8"))
check("the official entry describes the version the add-on's manifest has (%s), or the last published one" % manifest["version"],
      manifest["version"] == "2.4" and real["version"] in ("1.5", "1.6", "2.0", "2.1", "2.2", "2.3", "2.4"),   # the entry follows the release (its commit is set after the merge)
      "%s / %s" % (real["version"], manifest["version"]))
check("the official entry names the add-on's folder in this repository", real.get("folder") == "addons/translation-proofreading/source"
      and os.path.isdir(tp), real.get("folder", ""))
for flag in ([], ["--android"]):
    rc, out = tool("check", real_path, *flag)
    check("addon-entry.py accepts the real entry%s" % (" (--android)" if flag else ""),
          rc == 0 and ("version=%s" % real["version"]) in out and "folder=addons/translation-proofreading/source" in out
          and ("tag=addon-translation-proofreading-%s-android" % real["version"]) in out, out)
missing = []
b = real.get("build", {})
for p in b.get("cacheKeyFiles", []):
    if not os.path.isfile(os.path.join(tp, p)):
        missing.append(p)
for c in b.get("setup", []) + b.get("steps", []):
    for word in re.findall(r"(?:packaging|tools|tests)/[A-Za-z0-9_.-]+\.(?:sh|py)", c):
        if not os.path.isfile(os.path.join(tp, word)):
            missing.append(word)
check("every script the entry's commands and cache keys name is in the add-on's folder", not missing, ", ".join(missing))
check("the entries describe the Android build alone: one full commit id, no other system's block, the NDK's toolchain named",
      all(k not in real for k in ("windows", "android")) and re.match(r"^[0-9a-f]{40}$", real["commit"]) is not None
      and "ANDROID_NDK_ROOT" in " ".join(b.get("setup", []) + b.get("steps", [])) and b.get("toolchainLibraries"),
      json.dumps(real)[:600])
other = []
for name in sorted(os.listdir(os.path.join(ROOT, "official-addons"))):
    if name.endswith(".json"):
        e = json.load(open(os.path.join(ROOT, "official-addons", name), encoding="utf-8"))
        rc, out = tool("check", os.path.join(ROOT, "official-addons", name))
        if rc != 0 or "windows" in e or "android" in e or "-android" not in out:
            other.append("%s: %s" % (name, out.strip()[-200:]))
check("every official entry of this line is an Android entry that the tool accepts", not other, "; ".join(other))

# ---------------------------------------------------------------- item 52: the add-on's own packaging names the runtime
mp = os.path.join(ROOT, "addons", "translation-proofreading", "source", "packaging", "make-package.py")
want_since, want_android = cmake("APP_RUNTIME_SINCE"), cmake("APP_RUNTIME", True)
with tempfile.TemporaryDirectory() as tmp:
    for platform in ("", "android-arm64", "android-x86_64"):
        stage = os.path.join(tmp, "stage" + platform)
        os.makedirs(os.path.join(stage, "payload", "lib"))
        m = {"id": "translation-proofreading", "name": "T", "version": "1.3", "description": "d", "author": "a",
             "minApp": "0.80.0", "whatsNew": ["x"]}
        if platform:
            m["platform"] = platform
        with open(os.path.join(stage, "manifest.json"), "w") as f:
            json.dump(m, f)
        with open(os.path.join(stage, "payload", "lib", "libengine.so"), "wb") as f:
            f.write(b"\x7fELF")
        out = os.path.join(tmp, "out%s.qbpkg" % platform)
        r = subprocess.run([sys.executable, "-I", mp, stage, out], capture_output=True, text=True)
        got = {}
        if r.returncode == 0:
            with zipfile.ZipFile(out) as z:
                got = json.loads(z.read("manifest.json"))
        if platform:
            check("make-package.py: an Android package (%s) names Quillbinder for Android's runtime (%s), not an older one"
                  % (platform, want_android),
                  got.get("runtime") == want_android and want_android.startswith("android-") and want_android.endswith("-r2"),
                  "%s %s" % (got.get("runtime"), r.stderr))
            check("make-package.py: and needs the first version of that runtime (%s)" % want_since,
                  got.get("minApp") == want_since, "%s" % got.get("minApp"))
        else:
            check("make-package.py: a package with libraries for no Android platform is refused (Linux's are made in its line)",
                  r.returncode != 0 and not os.path.exists(out) and "android" in r.stderr + r.stdout, r.stderr + r.stdout)

print("%d failure(s)" % FAILS)
sys.exit(1 if FAILS else 0)
