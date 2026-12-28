#!/usr/bin/env python3
"""Suite handover (0.108.0, item 367): tools/release-handover.py on a small history made here (releases, entries,
suites, pinned parts and a run log of its own, no network), the entry files of the repository, and the three release
workflows that run it (tools/handover-commit.sh). 2026-12-22: a fixed defect has the kind fixed and is listed under
1 Functionality, Fixed; the kind defect (Known defects) only with the state unfinished.

  python3 -I tests/release_handover_tests.py
"""
import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPT = os.path.join(ROOT, "tools", "release-handover.py")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {str(detail)[:1500]}"))
    if not ok:
        FAILS += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


spec = importlib.util.spec_from_file_location("release_handover", SCRIPT)
rh = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rh)

# ---------------------------------------------------------------- the rules on their own
for path, want in [("packaging/windows/win-ffmpeg.sh", True), ("src/ui/WinKeys.h", True), ("src/core/CrashGuardWin.cpp", True),
                   ("src/core/KeepAliveAndroid.cpp", True), ("src/third_party/qtkeychain/keychain_android.cpp", True),
                   ("resources/licenses-android/texts/a.txt", True), ("resources/app/quillbinder.rc", True),
                   ("tests/crashsafe/system-test-run-windows.txt", True), ("src/ui/Windows.cpp", False),
                   ("src/ui/MainWindowScript.cpp", False), ("src/ui/MindMapWindow.cpp", False), ("src/core/Backup.cpp", False)]:
    check("other_system(%s) is %s" % (path, want), rh.other_system(path) is want)
check("the program's files: src, addons, the manual; not tests, tools, workflows or the other systems' files",
      rh.program_file("src/core/Backup.cpp") and rh.program_file("addons/x/manifest.json") and rh.program_file("docs/manual.md")
      and not rh.program_file("tests/m8_tests.cpp") and not rh.program_file("tools/release-notes.py")
      and not rh.program_file(".github/workflows/release.yml") and not rh.program_file("packaging/windows/win.sh")
      and not rh.program_file("docs/dev-notes/ui.md"))
good = "kind: changed\nareas: ui, behavior\nfiles: src/a.cpp\nsuites: x\nstate: finished\n\nOne sentence. Two sentences.\n"
e, problems = rh.parse_entry(good)
check("an entry is read: kind, areas, files, suites, state and its text", not problems and e["kind"] == "changed"
      and e["areas"] == ["ui", "behavior"] and e["files"] == ["src/a.cpp"] and e["suites"] == ["x"]
      and e["text"] == "One sentence. Two sentences.", problems)
_, p4 = rh.parse_entry(good.replace("Two sentences.", "Two. Three. Four."))
_, pk = rh.parse_entry(good.replace("kind: changed", "kind: improved"))
_, pa = rh.parse_entry(good.replace("areas: ui, behavior", "areas: looks"))
_, ps = rh.parse_entry(good.replace("state: finished", "state: done"))
check("an entry with four sentences, another kind, an unknown area or state is refused, each with its reason",
      any("sentences" in p for p in p4) and any("kind" in p for p in pk) and any("areas" in p for p in pa)
      and any("state" in p for p in ps))
# 2026-12-22: the handovers of 0.109.0 rc10 and 0.109.2 rc10 listed fixes (kind defect, state finished) under Known defects
ef, pf = rh.parse_entry(good.replace("kind: changed", "kind: fixed"))
check("an entry of the kind fixed is read", not pf and ef["kind"] == "fixed", pf)
_, pd = rh.parse_entry(good.replace("kind: changed", "kind: defect"))
_, pdu = rh.parse_entry(good.replace("kind: changed", "kind: defect").replace("state: finished", "state: unfinished"))
check("a defect with the state finished is refused and the reason names the kind fixed; with the state unfinished it is read",
      any("fixed" in p and "defect" in p for p in pd) and not pdu, (pd, pdu))
res = rh.parse_results(["tests\tThe full test suite\t2026-01-06T10:00:00.1Z a rc=0 pass=3 fail=0 time=1s 0 failure(s)\n"
                        "2026-01-06T10:00:01.1Z b rc=1 pass=2 fail=1 time=1s 1 failure(s)\n"
                        "2026-01-06T10:00:02.1Z c skipped (QB_SKIP_SUITES)\n2026-01-06T10:00:03.1Z d not built (x)\n"
                        "once more: b\nb rc=0 pass=3 fail=0 time=1s 0 failure(s)\n"
                        "e rc=0 pass=1 fail=0 time=1s (no summary line)\n"])
check("results: passed, failed, skipped, not built (failed), a later run counts, no summary line fails",
      res["a"]["state"] == "passed" and res["b"]["state"] == "passed" and "run again" in res["b"]["note"]
      and res["c"]["state"] == "skipped" and res["d"]["state"] == "failed" and res["e"]["state"] == "failed", res)

# ---------------------------------------------------------------- a small history
tmp = tempfile.mkdtemp(prefix="qb-handover-")
repo = os.path.join(tmp, "repo")
os.makedirs(repo)


def git(*args):
    r = subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True,
                       env=dict(os.environ, GIT_AUTHOR_NAME="T", GIT_AUTHOR_EMAIL="t@example.org", GIT_COMMITTER_NAME="T",
                                GIT_COMMITTER_EMAIL="t@example.org", GIT_AUTHOR_DATE="2026-01-01T10:00:00Z",
                                GIT_COMMITTER_DATE="2026-01-01T10:00:00Z"))
    if r.returncode != 0:
        raise SystemExit("git %s: %s" % (args, r.stderr))
    return r.stdout.strip()


def put(rel, text):
    path = os.path.join(repo, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(text)


def drop(rel):
    os.remove(os.path.join(repo, rel))


def commit(msg):
    git("add", "-A")
    git("commit", "-q", "-m", msg)
    return git("rev-parse", "HEAD")


def entry(kind, areas, files, suites, state, text):
    return "kind: %s\nareas: %s\nfiles: %s\nsuites: %s\nstate: %s\n\n%s\n" % (kind, areas, files, suites, state, text)


RUNNER = """#!/bin/bash
run() { :; }
runx() { :; }
run qb_tests $B/tests/qb_tests
runx x $B/tests/qb_x_tests $B/tests/qb_x_tests "$OUT/shots-x"
for m in %s; do   # a loop of suites
    runx m$m $B/tests/qb_m${m}_tests $B/tests/qb_m${m}_tests "$OUT/shots-m$m"
done
%srun py python3 -I tests/py_tests.py
"""
CMAKE = """add_executable(qb_tests core_tests.cpp)
add_executable(qb_x_tests x_tests.cpp helper.h ${QB_RESOURCES_OBJECTS})
add_executable(qb_m1_tests m1_tests.cpp)
%s"""
SW = {"qt": {"name": "Qt", "version": "6.1", "pin": {"file": "CMakeLists.txt", "pattern": r'set\(QB_QT_VERSION "([0-9.]+)"\)'}},
      "components": [{"name": "Foo", "version": "1.0", "pin": {"file": "tools/get-foo.sh", "pattern": r"\nVERSION=([0-9.]+)"}},
                     {"name": "Foo (Windows)", "version": "1.0", "pin": {"file": "packaging/windows/win-foo.sh", "pattern": r"VERSION=([0-9.]+)"}},
                     {"name": "Bar", "version": "3.0", "pin": {"file": "tools/get-bar.sh", "pattern": r"VERSION=([0-9.]+)"}},
                     {"name": "Baz (in Qt)", "version": "2.0"}]}
LOCK = '[[package]]\nname = "%s"\nversion = "%s"\nsource = "registry"\n\n'

git("init", "-q", "-b", "main")
put("CMakeLists.txt", 'set(APP_VERSION "0.1.0")\nset(APP_VERSION_LABEL "rc1")\nset(QB_QT_VERSION "6.1")\n')
put("src/a.cpp", "a1\n")
put("src/d.cpp", "d1\n")
put("tests/CMakeLists.txt", CMAKE % "add_executable(qb_m2_tests m2_tests.cpp)\n")
for f in ("core_tests.cpp", "x_tests.cpp", "helper.h", "m1_tests.cpp", "m2_tests.cpp", "py_tests.py"):
    put("tests/" + f, f + "\n")
put("tools/run-all-tests.sh", RUNNER % ("1 2", ""))
put("tools/security-watch.json", json.dumps(SW))
put("tools/get-foo.sh", "#!/bin/sh\nVERSION=1.0\n")
put("tools/get-bar.sh", "#!/bin/sh\nVERSION=3.0\n")
put("packaging/windows/win-foo.sh", "VERSION=1.0\n")
put("engines/e/Cargo.lock", LOCK % ("serde", "1.0.0") + LOCK % ("old", "0.1.0"))
put("handover/README.md", "the format\n")
put("handover/old-entry.md", entry("added", "ui", "src/a.cpp", "x", "finished", "An entry of the release before."))
A = commit("The first release")
put("packaging/windows/win.ps1", "x\n")
B = commit("A file of the other system")
put("src/a.cpp", "a2\n")
put("handover/a-change.md", entry("changed", "ui", "src/a.cpp", "x", "finished", "The thing A does changed."))
commit("Change a")
put("src/b.cpp", "b\n")
put("src/b2.cpp", "b2\n")
put("handover/b-added.md", entry("added", "behavior, file-format", "src/b*", "m1", "finished", "B is new and is stored in the file."))
commit("Add b")
put("src/c.cpp", "c\n")
put("handover/c-unfinished.md", entry("added", "protocol", "src/c.cpp", "x", "unfinished", "C talks to the other side, not yet all of it."))
put("handover/known-bug.md", entry("defect", "behavior", "src/a.cpp", "", "unfinished", "A known fault of A remains."))
commit("Add c")
put("src/d.cpp", "d2\n")
put("handover/d-fixed.md", entry("fixed", "behavior", "src/a.cpp", "x", "finished", "A no longer drops its last line."))
commit("Change d")
put("packaging/windows/win-foo.sh", "VERSION=1.1\n")
put("packaging/windows/win.ps1", "y\n")
put("tools/get-foo.sh", "#!/bin/sh\nVERSION=1.1\n")
drop("tools/get-bar.sh")
sw = json.loads(json.dumps(SW))
sw["components"].append({"name": "New", "version": "0.5", "pin": {"file": "tools/get-new.sh", "pattern": r"VERSION=([0-9.]+)"}})
put("tools/security-watch.json", json.dumps(sw))
put("tools/get-new.sh", "VERSION=0.5\n")
put("engines/e/Cargo.lock", LOCK % ("serde", "1.0.1") + LOCK % ("fresh", "2.0.0"))
commit("Parts")
put("tests/x_tests.cpp", "x changed\n")
put("tests/y_tests.cpp", "y\n")
put("tests/fixture.txt", "f\n")
drop("tests/m2_tests.cpp")
put("tests/CMakeLists.txt", CMAKE % "add_executable(qb_y_tests y_tests.cpp)\n")
put("tools/run-all-tests.sh", RUNNER % ("1", "runx y $B/tests/qb_y_tests $B/tests/qb_y_tests\n"))
put("handover/broken.md", "kind: maybe\n\nNo.\n")
put("handover/README.md", "the format, again\n")
put("CMakeLists.txt", 'set(APP_VERSION "0.2.0")\nset(APP_VERSION_LABEL "rc2")\nset(QB_QT_VERSION "6.1")\n')
C = commit("Suites and the version")
count = git("rev-list", "--count", "%s..%s" % (A, C))

app = [{"name": "Q-0.2.0-rc2-x86_64.AppImage"}]
releases = [
    {"tag_name": "v0.2.0-rc2", "published_at": "2026-01-06T00:00:00Z", "assets": app, "commit": C},
    {"tag_name": "third-party-sources", "published_at": "2026-01-05T00:00:00Z", "assets": [{"name": "s.tar.xz"}], "commit": A},
    {"tag_name": "v0.2.0-untested", "published_at": "2026-01-04T00:00:00Z", "assets": app, "commit": C},
    {"tag_name": "v0.1.5-windows-experimental", "published_at": "2026-01-03T00:00:00Z", "assets": [{"name": "Q-setup.exe"}],
     "commit": B},
    {"tag_name": "v0.1.0-rc1", "published_at": "2026-01-02T00:00:00Z", "assets": [{"name": "Q-0.1.0-full-rc1-x86_64.AppImage"}],
     "commit": A},
    {"tag_name": "v0.1.1-rc1", "draft": True, "published_at": None, "assets": app, "commit": B},
]
with open(os.path.join(tmp, "releases.json"), "w") as fh:
    json.dump(releases, fh)
with open(os.path.join(tmp, "issues.json"), "w") as fh:
    json.dump([{"number": 12, "title": "Crash when   saving"}], fh)
with open(os.path.join(tmp, "run.log"), "w") as fh:
    fh.write("tests\tThe full test suite\t2026-01-06T10:00:00.0000000Z qb_tests rc=0 pass=10 fail=0 time=3s 0 failure(s)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:01.0000000Z x rc=0 pass=5 fail=0 time=1s 0 failure(s)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:02.0000000Z m1 rc=1 pass=3 fail=1 time=1s 1 failure(s)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:02.0000000Z     FAIL  something\n"
             "tests\tThe full test suite\t2026-01-06T10:00:03.0000000Z y rc=1 pass=2 fail=1 time=1s 1 failure(s)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:04.0000000Z py skipped (QB_SKIP_SUITES)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:05.0000000Z once more: m1 y\n"
             "tests\tThe full test suite\t2026-01-06T10:00:06.0000000Z y rc=0 pass=3 fail=0 time=1s 0 failure(s)\n"
             "tests\tThe full test suite\t2026-01-06T10:00:07.0000000Z m1 rc=1 pass=3 fail=1 time=1s 1 failure(s)\n")


def handover(tag, kind, *extra):
    out = os.path.join(tmp, "%s-%s.md" % (tag, kind))
    used = out + ".used"
    r = subprocess.run([sys.executable, "-I", SCRIPT, "--root", repo, "--tag", tag, "--commit", C, "--kind", kind, "--out", out,
                        "--used-entries", used, "--releases-json", os.path.join(tmp, "releases.json"),
                        "--issues-json", os.path.join(tmp, "issues.json"), *extra], capture_output=True, text=True)
    text = open(out, encoding="utf-8").read() if os.path.exists(out) else ""
    usedl = open(used).read().split() if os.path.exists(used) else []
    return r, text, usedl


def section(text, n):
    start = text.find(rh.HEADINGS[n - 1])
    end = text.find(rh.HEADINGS[n]) if n < len(rh.HEADINGS) else len(text)
    return text[start:end] if start >= 0 else ""


r, doc, used = handover("v0.2.0-rc2", "tested", "--results", os.path.join(tmp, "run.log"))
check("a tested release: the file is written", r.returncode == 0 and doc, r.stderr)
check("the headings are the same every time, in their order",
      [l for l in doc.splitlines() if l.startswith("## ")] == rh.HEADINGS
      and doc.startswith("# Quillbinder 0.2.0 rc2 (Linux)\n"), [l for l in doc.splitlines() if l.startswith("#")])
check("the header: version, tested, tag, full source commit with its date, the previous release with its full commit, commits",
      "| Version | 0.2.0 rc2 |" in doc and "| Release | tested |" in doc and "| Tag | v0.2.0-rc2 |" in doc
      and "| Source commit | %s, 2026-01-01 10:00 UTC |" % C in doc and "| Previous release | v0.1.0-rc1, %s |" % A in doc
      and "| Commits | %s |" % count in doc, doc[:900])
s1, s2, s3, s4, s5, s6, s7, s8 = (section(doc, n) for n in range(1, 9))
check("1: a-change is verified under Changed (its suite x passed)",
      "- **a-change** (verified): The thing A does changed." in s1.split("### Changed")[1].split("### Removed")[0], s1)
check("1: b-added is untested (its suite m1 failed), c-unfinished is unfinished though x passed, both under Added",
      "- **b-added** (untested)" in s1.split("### Added")[1].split("### Changed")[0]
      and "- **c-unfinished** (unfinished)" in s1.split("### Added")[1].split("### Changed")[0], s1)
check("1: only the entries of the range (not the one of the release before, not README.md), a defect not here",
      "old-entry" not in doc and "README" not in s1 and "known-bug" not in s1, s1)
check("1: the subsections Added, Changed, Fixed, Removed in this order; the fixed defect d-fixed is verified under Fixed",
      [l for l in s1.splitlines() if l.startswith("### ")] == ["### Added", "### Changed", "### Fixed", "### Removed"]
      and "- **d-fixed** (verified): A no longer drops its last line." in s1.split("### Fixed")[1].split("### Removed")[0], s1)
check("2: entries under their areas (UI, File formats, Protocols, Behavior)",
      "a-change" in s2.split("### UI")[1].split("### Behavior")[0] and "b-added" in s2.split("### File formats")[1]
      and "c-unfinished" in s2.split("### Protocols")[1] and "b-added" in s2.split("### Behavior")[1].split("### File formats")[0], s2)
check("3: versions read from the pinning files: changed, added, removed; the Windows part left out; Qt's own parts unchanged",
      "- Changed: Foo 1.0 -> 1.1 (tools/get-foo.sh)" in s3 and "- Added: New 0.5 (tools/get-new.sh)" in s3
      and "- Removed: Bar 3.0 (tools/get-bar.sh)" in s3 and "Windows" not in s3 and "Baz" not in s3 and "Qt" not in s3, s3)
check("3: the crates of each Cargo.lock: changed, added, removed",
      "- Changed: crate serde 1.0.0 -> 1.0.1 (engines/e/Cargo.lock)" in s3 and "- Added: crate fresh 2.0.0" in s3
      and "- Removed: crate old 0.1.0" in s3, s3)
check("4: suites by ID: y added, x changed, m2 removed (the loop), the loose test file named",
      "- Added: y\n" in s4 and "- Changed: x\n" in s4 and "- Removed: m2\n" in s4 and "`tests/fixture.txt`" in s4, s4)
check("5: each suite of this run: passed, failed, passed when run again, skipped",
      "| qb_tests | passed |" in s5 and "| x | passed |" in s5 and "| m1 | failed |" in s5
      and re.search(r"\| y \| passed \| [^|]*run again", s5) and "| py | skipped |" in s5, s5)
check("6: gaps: the entries not verified and the changed program file without an entry; nothing of the other system",
      "- Entry b-added: untested" in s6 and "- Entry c-unfinished: unfinished" in s6 and "a-change" not in s6
      and "- File without an entry: `src/d.cpp`" in s6 and "windows" not in s6 and "b2.cpp" not in s6, s6)
check("7: the open bug issue (number and title), the failed and skipped suites, the defect entry, the broken entry file",
      "- Issue #12: Crash when saving" in s7 and "- Suite m1: failed" in s7 and "- Suite py: skipped" in s7
      and "- **known-bug** (unfinished): A known fault of A remains." in s7 and "`handover/broken.md`" in s7, s7)
check("7: a fixed defect is not a known defect", "d-fixed" not in s7, s7)
check("8: the program file without an entry with its commit; the other system's files left out",
      re.search(r"- `src/d.cpp` \(changed\): [0-9a-f]{7,} Change d", s8) and "windows" not in s8 and "tests/" not in s8, s8)
check("the entries used are listed for the commit that takes them out (not README.md, not the older entry)",
      sorted(used) == ["handover/a-change.md", "handover/b-added.md", "handover/broken.md", "handover/c-unfinished.md",
                       "handover/d-fixed.md", "handover/known-bug.md"], used)

r, doc, _ = handover("v0.2.0-untested", "untested", "--start-test", "passed")
s1, s5, s7 = section(doc, 1), section(doc, 5), section(doc, 7)
check("an untested release: the start test and \"no suites run\"; every finished entry untested; the same range",
      r.returncode == 0 and "| Release | untested |" in doc and "- Start test: passed" in s5 and "- No suites run." in s5
      and "(verified)" not in doc and "- **c-unfinished** (unfinished)" in s1 and "- No suites run (untested release)." in s7
      and "| Previous release | v0.1.0-rc1, %s |" % A in doc, r.stderr + doc[:1500])
r, doc, _ = handover("v0.2.0-untested", "tested", "--results", os.path.join(tmp, "run.log"))
check("the tested release of the untested release's files (same commit): the same range again, now with its suite results",
      r.returncode == 0 and "| Previous release | v0.1.0-rc1, %s |" % A in doc and "| Commits | %s |" % count in doc
      and "- **a-change** (verified)" in doc, r.stderr + doc[:900])
with open(os.path.join(tmp, "releases.json"), "w") as fh:
    json.dump([releases[0]], fh)
r, doc, _ = handover("v0.2.0-rc2", "tested", "--results", os.path.join(tmp, "run.log"))
check("no earlier release: the range starts at the first commit",
      r.returncode == 0 and "| Previous release | none" in doc and "| Commits | %s |" % git("rev-list", "--count", C) in doc, doc[:900])

# ---------------------------------------------------------------- the repository
r = subprocess.run([sys.executable, "-I", SCRIPT, "--root", ROOT, "--check-entries"], capture_output=True, text=True)
check("the repository's entry files in handover/ are all valid", r.returncode == 0, r.stdout + r.stderr)
suites = set(rh.runner_suites(read("tools/run-all-tests.sh")))
named = set()
for name in os.listdir(os.path.join(ROOT, "handover")):
    if name.endswith(".md") and name != "README.md":
        e, _ = rh.parse_entry(read("handover/" + name))
        named |= set(e["suites"])
check("the suites the entries name are suites of tools/run-all-tests.sh", named <= suites, sorted(named - suites))
check("this suite is run by tools/run-all-tests.sh as \"handover\"", "handover" in suites
      and "run handover python3 -I tests/release_handover_tests.py" in read("tools/run-all-tests.sh"))
qrc_docs = set(re.findall(r">\.\./((?:docs|nas-server)/[^<]+)<", read("resources/resources.qrc")))
check("the documents the program carries count as its files", qrc_docs and all(rh.program_file(d) for d in qrc_docs),
      sorted(d for d in qrc_docs if not rh.program_file(d)))
wfs = {f: read(".github/workflows/" + f) for f in os.listdir(os.path.join(ROOT, ".github", "workflows")) if f.endswith(".yml")}
# 0.109.0 (item 403): no untested releases: untested-release.yml and publish-release.yml are gone, release.yml has no untested input
check("only release.yml runs the script, and no workflow makes an untested release",
      sorted(f for f, t in wfs.items() if "release-handover.py" in t) == ["release.yml"]
      and "untested-release.yml" not in wfs and "publish-release.yml" not in wfs
      and "untested" not in wfs["release.yml"].split("\njobs:", 1)[0].split("\non:", 1)[1]
      and "inputs.untested" not in wfs["release.yml"], [f for f in wfs if "untested" in f or f == "publish-release.yml"])
for f in ("release.yml",):
    t = wfs[f]
    job = t.split("\n  handover:\n", 1)[1] if "\n  handover:\n" in t else ""
    kind = "tested"
    check(f"{f}: the job handover runs after the release, with --kind {kind}, puts the file on the release and commits it to main",
          job and "needs.publish.result == 'success'" in job and f"--kind {kind}" in job
          and 'gh release upload "$TAG" RELEASE_HANDOVER.md --clobber' in job and "tools/handover-commit.sh RELEASE_HANDOVER.md" in job
          and "GH_TOKEN: ${{ github.token }}" in job and "contents: write" in job and "windows" not in job.lower()
          and "android" not in job.lower(), job[:400])
    sign = t.split("RELEASE_HANDOVER", 1)[0]
    check(f"{f}: the signed checksum list is made before and without RELEASE_HANDOVER.md",
          "SHA256SUMS" not in job and "RELEASE_HANDOVER" not in sign)
check("release.yml: its suite results go to the job handover (artifact suite-results, also when a suite failed)",
      "name: suite-results" in wfs["release.yml"] and "/tmp/tests.log" in wfs["release.yml"].split("name: suite-results")[1][:200])
hc = read("tools/handover-commit.sh")
check("tools/handover-commit.sh: the newest main, the used entries out, [skip ci], the workflow's token, a failure reported",
      "FETCH_HEAD" in hc and "git rm -q --ignore-unmatch" in hc and "[skip ci]" in hc and "x-access-token:${GH_TOKEN}" in hc
      and "::error" in hc and "HEAD:refs/heads/main" in hc)

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
