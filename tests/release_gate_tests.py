#!/usr/bin/env python3
"""Suite relgate (Android 0.109.1, items 386 and 403): tools/release-gate.py, the Android release's gate of the test runs, on a
small git history made here, and the workflows that write and read the runs' notes on their ci/ branches.

  python3 -I tests/release_gate_tests.py
"""
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPT = os.path.join(ROOT, "tools", "release-gate.py")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


spec = importlib.util.spec_from_file_location("release_gate", SCRIPT)
rg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rg)

# ---------------------------------------------------------------- a history: a, b (same tree as a), c (another tree)
tmp = tempfile.mkdtemp(prefix="qb-relgate-")
git = lambda *a: subprocess.run(["git", "-C", tmp, *a], capture_output=True, text=True, check=True).stdout.strip()
git("init", "-q")
git("config", "user.name", "t")
git("config", "user.email", "t@example.invalid")
with open(os.path.join(tmp, "f.txt"), "w") as fh:
    fh.write("one\n")
git("add", "f.txt")
git("commit", "-q", "-m", "a")
a = git("rev-parse", "HEAD")
git("commit", "-q", "--allow-empty", "-m", "b (the same source)")
b = git("rev-parse", "HEAD")
with open(os.path.join(tmp, "f.txt"), "w") as fh:
    fh.write("two\n")
git("commit", "-q", "-am", "c")
c = git("rev-parse", "HEAD")
git("checkout", "-q", b)

here = os.getcwd()
os.chdir(tmp)
head = rg.tree("HEAD", fetch=False)
tree_of = lambda sha: rg.tree(sha, fetch=False)
NEED = ["profile=full", "apis=36"]


def gate(full, reruns="", kind="system", needs=NEED):
    return rg.gate(full, reruns, kind, needs, head, tree_of)


full_ok = f"sha={a} status=done kind=system profile=full all=yes apis=36 ended=308 cases=success failed=0 failedcases= tablets=6 run=11"
ok, why = gate(full_ok)
check("a full run with no failure on a commit of the same source passes", ok and "run 11" in why, why)
ok, why = gate(full_ok.replace(a, c))
check("... on a commit of another source it does not", not ok and "not this commit's" in why, why)
for need, bad in (("all=yes", "all=no"), ("profile=full", "profile=quick"), ("apis=36", "apis=34"), ("status=done", "status=running"),
                  ("kind=system", "kind=suites")):
    ok, why = gate(full_ok.replace(need, bad))
    check(f"a full run without {need} does not pass", not ok and need in why, why)
ok, why = gate("")
check("no full run on record: not passed", not ok and "no full" in why, why)

full_two = (f"sha={a} status=done kind=system profile=full all=yes apis=36 ended=306 cases=failure failed=2 failedcases=S-F12,X-17 "
            "tablets=6 run=12")
ok, why = gate(full_two)
check("two failed cases and no run of them afterwards: not passed, the cases named", not ok and "S-F12 X-17" in why, why)
rerun_both = f"sha={b} status=done kind=system profile=full all=no apis=36 cases=S-F12,X-17 failed=0 run=13"
ok, why = gate(full_two, rerun_both)
check("both passed again alone, on a commit of the same source: passed (the user's rule of rc2)", ok and "run 13" in why, why)
ok, why = gate(full_two, f"sha={a} status=done kind=system profile=full all=no apis=36 cases=S-F12 failed=0 run=13\n"
                         f"sha={a} status=done kind=system profile=full all=no apis=36 cases=X-17 failed=0 run=14\n")
check("... also in two runs of one case each", ok and "13" in why and "14" in why, why)
ok, why = gate(full_two, f"sha={a} status=done kind=system profile=full all=no apis=36 cases=S-F12 failed=0 run=13")
check("one of the two not run again: not passed, that one named", not ok and "X-17" in why and "S-F12" not in why.split("case(s)")[1], why)
ok, why = gate(full_two, rerun_both.replace("failed=0", "failed=1"))
check("a run of the cases that failed again does not count", not ok, why)
ok, why = gate(full_two, rerun_both.replace(b, c))
check("a run of the cases on another source does not count", not ok, why)
ok, why = gate(full_two, rerun_both.replace("apis=36", "apis=34"))
check("a run of the cases on another Android version does not count", not ok, why)
ok, why = gate(full_two, rerun_both.replace("status=done", "status=running"))
check("a run of the cases that has not ended does not count", not ok, why)
ok, why = gate(full_two.replace("failedcases=S-F12,X-17", "failedcases="))
check("failures without names can not be made good by runs of named cases", not ok and "names no failed case" in why, why)
ok, why = gate(full_two.replace("failedcases=S-F12,X-17", "failedcases=S-F12,missing-tablets:1"), rerun_both)
check("a full run that lacks a tablet must run again", not ok and "lacks tablets" in why, why)

suites = f"sha={a} status=done kind=suites profile=full all=yes apis=36 ended=140 cases=failure failed=1 failedcases=v018 tablets=6 run=20"
ok, why = gate(suites, f"sha={a} status=done kind=suites profile=full all=no apis=36 cases=v018 failed=0 run=21", kind="suites")
check("the suites the same way: a full run and its failed suite passed alone", ok, why)
ok, why = gate(suites.replace("all=yes", "all=no").replace("failed=1", "failed=0"), "", kind="suites")
check("the suites: a run of some suites only is no full run (the gate before 0.109.1 did not ask)", not ok and "all=yes" in why, why)

# the command line, as release-android.yml calls it
with open("FULL", "w") as fh:
    fh.write(full_two + "\n")
with open("RERUNS", "w") as fh:
    fh.write(rerun_both + "\n")
r = subprocess.run([sys.executable, "-I", SCRIPT, "--full", "FULL", "--reruns", "RERUNS", "--kind", "system", "--need", "profile=full",
                    "--need", "apis=36", "--no-fetch"], capture_output=True, text=True)
check("the command: exit 0 and one line that says how it passed", r.returncode == 0 and "passed again alone" in r.stdout, r.stdout + r.stderr)
r = subprocess.run([sys.executable, "-I", SCRIPT, "--full", "FULL", "--kind", "system", "--need", "profile=full", "--no-fetch"],
                   capture_output=True, text=True)
check("the command: exit 1 and an ::error line without the runs of the cases", r.returncode == 1 and "::error title=Not tested::" in r.stdout,
      r.stdout + r.stderr)
os.chdir(here)

# ---------------------------------------------------------------- the workflows (item 386: no pre-release; 403: no untested input)
rel = read(".github/workflows/release-android.yml")
st = read(".github/workflows/android-system-test.yml")
ci = read(".github/workflows/android.yml")
sh = read("packaging/android/android-system-test.sh")
check("403: the release workflow has no \"untested\" input", not re.search(r"^\s+untested:", rel, re.M) and "inputs.untested" not in rel)
check("403: the release's gate is tools/release-gate.py for the suites and the system test, on Android 16",
      "release-gate.py --full gate/android-suites/FULL --reruns gate/android-suites/RERUNS --kind suites --need profile=full --need apis=36" in rel
      and "release-gate.py --full gate/android-st/FULL --reruns gate/android-st/RERUNS --kind system --need profile=full --need apis=36" in rel)
for name, text in (("release-android.yml", rel), ("android-system-test.yml", st), ("android.yml", ci), ("android-system-test.sh", sh)):
    pre = [m.group(0) for m in re.finditer(r"gh release (create|edit|upload|view|download|delete|delete-asset) (android-ci|android-st|android-suites|android-wan|wan-peer|\"\$REL[A-Z_]*\")", text)]
    check(f"386: {name} writes and reads no pre-release of the test runs", not pre, pre)
check("386: the test runs write their branches with tools/ci-branch.sh",
      "tools/ci-branch.sh reset android-ci" in ci and "tools/ci-branch.sh put android-ci" in ci and 'tools/ci-branch.sh reset "$REL' in st
      and 'tools/ci-branch.sh put "$REL' in st and "tools/ci-branch.sh put wan-peer" in sh)
check("386: a full run writes FULL, a run of named cases adds to RERUNS", "FULL" in st and "RERUNS" in st)
check("386: the APK (over GitHub's 100 MB for a file in git) is a file of the build's run, fetched by the release by its run number",
      "name: android-apk" in ci and 'gh run download "$run"' in rel and "-n android-apk" in rel)
check("386: the tablets' summaries are read from the branch, not from release assets", "releases/assets" not in st and "st-summary.txt" in st)
cb = read("tools/ci-branch.sh")
check("386: ci-branch.sh leaves out a file over 95 MB (GitHub refuses a push with one over 100 MB) and says so",
      "95" in cb and "too large" in cb)
# (item 291: v018 failed once on a tablet and its log was gone with the next run's pre-release) a failed suite keeps its own
# Android log and its screenshots in st-logs.tar.gz, which the tablet's job puts on the branch
at = read("packaging/android/android-tests.sh")
loop = at.split('for attempt in 1 2; do', 1)[-1]
check("291: Android's log is emptied before each suite starts, so a failed suite's log is its own",
      loop.find('"$ADB" logcat -c') != -1 and loop.find('"$ADB" logcat -c') < loop.find("qb_start_app"))
tail = at.split('if [ "$rc" != 0 ] || [ "$fail" != 0 ]', 1)[-1].split("\ndone", 1)[0]
check("291: a failed suite keeps Android's log of its run and its screenshots beside its own log",
      'failed="$failed $s"' in tail and '"$ADB" logcat -d' in tail and '"$OUT/st-logs/$s-logcat.txt"' in tail
      and '"$ADB" pull "$DEV/results/shots-$s" "$OUT/st-logs/$s-shots"' in tail, tail)
check("291: the tablet's files (st-logs.tar.gz among them) go onto the run's branch",
      'tar -C "$OUT" -czf "$OUT/st-logs.tar.gz" st-logs' in at
      and 'tools/ci-branch.sh put "$REL" out/*' in st and 'tools/ci-branch.sh put "$REL_RUN" $(find results' in st)

print(f"\n{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
