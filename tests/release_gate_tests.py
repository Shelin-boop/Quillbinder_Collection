#!/usr/bin/env python3
"""The gate of the test runs (tools/release-gate.py, 2026-12-23), which says what still has to be tested before a release: a complete
run only when the software itself changed, otherwise the tests that failed or that were corrected since. On a small git history
made here; the records of the Windows runs (tools/windows-test-record.py, with a folder in place of GitHub); this line's list of
the files that are not the software (tests/test-only-files.txt); and the workflows that write and read the records. Offline.

  python3 -I tests/release_gate_tests.py     (tools/test_windows_gate.py runs it with the static checks)
"""
import importlib.util
import json
import os
import re
import shutil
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

# ================================================================ a small project with its history
tmp = tempfile.mkdtemp(prefix="qb-relgate-")
work = os.path.join(tmp, "work")
os.mkdir(work)


def git(*a):
    return subprocess.run(["git", "-C", work, *a], capture_output=True, text=True, check=True).stdout.strip()


def commit(message, **files):
    """The files written (keys: "/" as "__", "." as "_dot_"; None removes one), a commit; its id."""
    for key, text in files.items():
        path = os.path.join(work, key.replace("__", "/").replace("_dot_", "."))
        if text is None:
            os.remove(path)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as fh:
            fh.write(text)
    git("add", "-A")
    git("commit", "-q", "--allow-empty", "-m", message)
    return git("rev-parse", "HEAD")


LIST = """# a comment
tests/                own
tests/shared.txt      -
!tests/CMakeLists_not_here.txt
notes.md              v001 pysuite
tools/run-*.sh        -
!tools/run-build.sh
"""
TARGETS = """add_executable(qb_tests main_tests.cpp)
add_executable(qb_v001_tests v001_tests.cpp helper.cpp)
add_executable(qb_v002_tests
    v002_tests.cpp helper.cpp)
"""
CASES = """static const QList<Case> list = {
    {QStringLiteral("S-A01"), QStringLiteral("One, with a word like cases (true)"), 3, firstCase, true},
    {QStringLiteral("S-A02"), QStringLiteral("Two"), 3, secondCase, false},
    {QStringLiteral("S-B01e"), QStringLiteral("Three"), 3, thirdCase, false},
};
"""
FIRST = """// the cases of one file
static int common(int a)
{
    return a;
}

static void onlySecond()
{
    press(1);
}

void firstCase(Ctx &c)
{
    c.check(common(1) == 1);
}

void secondCase(Ctx &c)
{
    onlySecond();
    c.check(common(2) == 2);
}
"""
THIRD = """void thirdCase(Ctx &c)
{
    c.check(true);
}
"""
git("init", "-q", "-b", "work")
git("config", "user.name", "t")
git("config", "user.email", "t@example.invalid")
base = commit("a", src__app_dot_cpp="int main() {}\n", notes_dot_md="one\n", tools__run_dot_sh="x\n", tests__shared_dot_txt="1\n",
              tests__v001_tests_dot_cpp="1\n", tests__v002_tests_dot_cpp="1\n", tests__main_tests_dot_cpp="1\n", tests__helper_dot_cpp="1\n",
              tests__CMakeLists_dot_txt=TARGETS, tests__crashsafe__cs_list_dot_cpp=CASES, tests__crashsafe__cs_a_dot_cpp=FIRST,
              tests__crashsafe__cs_b_dot_cpp=THIRD, **{"tests__test-only-files_dot_txt": LIST, "tools__run-x_dot_sh": "x\n",
                                                        "tools__run-build_dot_sh": "x\n"})

here = os.getcwd()
os.chdir(work)
RAN = "ran=qb_tests,v001,v002,pysuite"
RANST = "ran=S-A01,S-A02,S-B01e"


def judge(full, reruns="", kind="suites", needs=(), running=""):
    return rg.judge(full, reruns, kind, list(needs), rg.Source(fetch=False), running=running)


def full(sha, failed="", run=11, kind="suites", ran=RAN):
    n = len([f for f in failed.split(",") if f])
    return f"sha={sha} status=done kind={kind} profile=full all=yes failed={n} failedcases={failed} {ran} run={run} branch=x"


def some(sha, cases, failed="", run=12, kind="suites"):
    n = len([f for f in failed.split(",") if f])
    return f"sha={sha} status=done kind={kind} profile=full all=no failed={n} failedcases={failed} cases={cases} run={run} branch=x"


def back():
    git("reset", "-q", "--hard", base)


# ================================================================ a complete run and what changed since
print("== a complete run counts as long as the software is the same")
r = judge(full(base))
check("a complete run without a failure on this very commit: passed", r[0] == "passed" and r[1] == ["11"] and "run 11" in r[2], r)
commit("the same files again")
r = judge(full(base))
check("... on another commit of the same source too", r[0] == "passed", r)
for need, bad in (("all=yes", "all=no"), ("profile=full", "profile=quick"), ("status=done", "status=running"), ("kind=suites", "kind=system")):
    r = judge(full(base).replace(need, bad), needs=["profile=full"])
    check(f"a run without {need} is no complete one", r[0] == "all" and need in r[2], r)
r = judge("")
check("no complete run on record: everything has to run", r[0] == "all" and "no full" in r[2], r)
r = judge(full("0123456789abcdef0123456789abcdef01234567"))
check("a complete run of a commit that is not known: everything has to run", r[0] == "all" and "names no commit" in r[2], r)

back()
commit("the program", src__app_dot_cpp="int main() { return 1; }\n")
r = judge(full(base))
check("the software changed: everything has to run, the file named", r[0] == "all" and "src/app.cpp" in r[2], r)
r = judge(full(base), some(git("rev-parse", "HEAD"), "v001"))
check("... a run of some tests does not make up for it", r[0] == "all", r)
commit("the program as it was", src__app_dot_cpp="int main() {}\n")
r = judge(full(base))
check("the change taken back: the run counts again (the files are compared, not the commits)", r[0] == "passed", r)
for name, files in (("a file that no line of the list names", {"other_dot_txt": "x\n"}),
                    ("a file a line with ! takes out again", {"tools__run-build_dot_sh": "y\n"}),
                    ("a new file of the program", {"src__new_dot_cpp": "x\n"}),
                    ("a file of the program taken away", {"src__app_dot_cpp": None})):
    back()
    commit("x", **files)
    r = judge(full(base))
    check(f"{name} belongs to the software", r[0] == "all", r)

print("== a test case was wrong: only that test runs again")
back()
fixed = commit("a corrected test: v001", tests__v001_tests_dot_cpp="2\n")
r = judge(full(base, "v001"))
check("the failed suite was corrected: only that one is open", r[:2] == ("open", ["v001"]) and "software is unchanged" in r[2]
      and "corrected: v001" in r[2], r)
r = judge(full(base, "v001"), some(fixed, "v001"))
check("... it passed alone: the source is tested, the runs that vouch for it are named", r[0] == "passed" and r[1] == ["11", "12"]
      and "passed again alone" in r[2], r)
r = judge(full(base, "v001"), some(fixed, "v001", run=10))
check("... also when the complete run, started later on the old commit, ended last", r[0] == "passed", r)
r = judge(full(base, "v001"), some(fixed, "v001", failed="v001"))
check("... it failed again: still open", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v001"), some(fixed, "v001") + "\n" + some(fixed, "v001", failed="v001", run=13))
check("... the newest of its runs decides", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v001"), some(base, "v001"))
check("a run from before the correction does not count for the corrected test", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v001,v002"), some(fixed, "v001"))
check("another failed suite stays open beside it", r[:2] == ("open", ["v002"]), r)
r = judge(full(base))
check("a suite that had passed and was changed since runs again, too", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v002", run=9) + "\n" + full(fixed))
check("the newest complete run of the same software counts, not an older one", r[:2] == ("passed", ["11"]), r)
back()
r = judge(full(base, "v001"), some(base, "v001"))
check("a test that failed once and passed alone on the same source: passed", r[0] == "passed", r)
r = judge(full(base, "v001"), some(base, "v001", run=10))
check("... a pass from before the complete run does not undo its failure", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v001,v002"), some(base, "v001") + "\n" + some(base, "v002", run=13))
check("... also in two runs of one test each", r[0] == "passed" and r[1] == ["11", "12", "13"], r)

print("== what belongs to which test")
back()
commit("x", tests__helper_dot_cpp="2\n")
r = judge(full(base))
check("a file of several suites: no complete run for it; it is named for the next one", r[0] == "passed" and "tests/helper.cpp" in r[2], r)
back()
commit("x", notes_dot_md="two\n")
r = judge(full(base))
check("a note that suites check: those suites run again", r[:2] == ("open", ["v001", "pysuite"]), r)
r = judge(full(base, ran="ran=qb_tests,v001,v002"))
check("... also one the runner's targets do not name", "pysuite" in r[1], r)
r = judge(full(base, kind="system", ran=RANST), kind="system")
check("... for the system test it is nothing", r[0] == "passed", r)
back()
commit("x", **{"tests__shared_dot_txt": "2\n", "tools__run-x_dot_sh": "y\n"})
r = judge(full(base))
check("files that no test checks (\"-\"): nothing runs", r[0] == "passed", r)
back()
new = commit("x", tests__CMakeLists_dot_txt=TARGETS + "add_executable(qb_v003_tests v003_tests.cpp)\n", tests__v003_tests_dot_cpp="1\n")
r = judge(full(base))
check("a new suite runs, the others do not", r[:2] == ("open", ["v003"]), r)
r = judge(full(base, ran="ran=v001"))
check("... a suite this system leaves out is not asked for, a new one is", r[1] == ["v003"], r)
back()
commit("x", tests__v002_tests_dot_cpp="2\n")
r = judge(full(base, ran="ran=qb_tests,v001"))
check("a changed suite that the complete run did not have (left out on this system) is not asked for", r[0] == "passed", r)

print("== the system test: by case")
back()
one = commit("a corrected test: S-A02", tests__crashsafe__cs_a_dot_cpp=FIRST.replace("common(2) == 2", "common(2) == 3"))
st = lambda f="", s="": judge(full(base, f, kind="system", ran=RANST), s, kind="system", needs=["profile=full"])
r = st()
check("a corrected case: only that case, not its file's others", r[:2] == ("open", ["S-A02"]), r)
r = judge(full(base))
check("... and no suite for it", r[0] == "passed", r)
r = st("S-A02", some(one, "S-A02", kind="system"))
check("... it passed alone: the source is tested", r[0] == "passed", r)
r = st("S-A02", some(one, "S-A02", kind="system").replace("profile=full", "profile=quick"))
check("... a run in another profile does not count", r[:2] == ("open", ["S-A02"]), r)
back()
commit("x", tests__crashsafe__cs_a_dot_cpp=FIRST.replace("press(1)", "press(2)"))
r = st()
check("a helper that one case alone uses is that case's", r[:2] == ("open", ["S-A02"]), r)
back()
commit("x", tests__crashsafe__cs_a_dot_cpp=FIRST.replace("return a;", "return a + 0;"))
r = st()
check("a helper of several cases: named for the next complete run", r[0] == "passed" and "cs_a.cpp" in r[2], r)
back()
commit("x", tests__crashsafe__cs_a_dot_cpp=FIRST.replace("// the cases of one file", "// the cases of this file"))
r = st()
check("a comment outside of the cases: nothing", r[0] == "passed" and "cs_a.cpp" not in r[2], r)
back()
commit("x", tests__crashsafe__cs_list_dot_cpp=CASES.replace('"Three"), 3', '"Three"), 5'))
r = st()
check("a case's line of the list: that case", r[:2] == ("open", ["S-B01e"]), r)
back()
commit("x", tests__crashsafe__cs_b_dot_cpp=THIRD + "\nvoid fourthCase(Ctx &c)\n{\n    c.check(true);\n}\n",
       tests__crashsafe__cs_list_dot_cpp=CASES.replace("};", '    {QStringLiteral("S-C01"), QStringLiteral("Four"), 3, fourthCase, false},\n};'))
r = st()
check("a new case: only that one", r[:2] == ("open", ["S-C01"]), r)

print("== no way around it")
back()
commit("x", src__app_dot_cpp="int main() { return 2; }\n", **{"tests__test-only-files_dot_txt": LIST + "src/   -\n"})
r = judge(full(base))
check("a file put on the list together with its change stays software (the tested commit's list counts, too)", r[0] == "all" and "src/app.cpp" in r[2], r)
back()
r = judge(full(base, "v001").replace("failedcases=v001", "failedcases="))
check("failures without names: everything has to run", r[0] == "all" and "does not name" in r[2], r)
r = judge(full(base, "v001,missing-machines:1"), some(base, "v001"))
check("a run that lacks a machine whose tests are not known by name must run again", r[0] == "all" and "missing-machines:1" in r[2], r)
r = judge(full(base, "v001"), some(base, "v001").replace("failed=0", "failed=1"))
check("a rerun with a failure that it does not name does not count", r[:2] == ("open", ["v001"]), r)
r = judge(full(base, "v001"), some(base, "v001").replace("status=done", "status=running"))
check("a rerun that has not ended does not count", r[:2] == ("open", ["v001"]), r)
other = commit("the program", src__app_dot_cpp="int main() { return 3; }\n")
back()
r = judge(full(base, "v001"), some(other, "v001"))
check("a rerun on other software does not count", r[:2] == ("open", ["v001"]), r)

print("== a complete run that is still going")
commit("a corrected test: v002", tests__v002_tests_dot_cpp="3\n")
r = judge("", running=base)
check("the plan: the corrected suite only, beside the run that is still going", r[:2] == ("open", ["v002"]), r)
r = judge(full(other), running=other + " " + base)
check("... a run of other software that is still going counts for nothing", r[:2] == ("open", ["v002"]), r)

print("== the command line")
back()
fixed = commit("a corrected test: v001", tests__v001_tests_dot_cpp="2\n")
for name, text in (("FULL", full(base, "v001,v002") + "\n"), ("RERUNS", some(base, "v002") + "\n" + some(fixed, "v001", run=13) + "\n"), ("NONE", "")):
    with open(os.path.join(tmp, name), "w") as fh:
        fh.write(text)


def command(*a):
    return subprocess.run([sys.executable, "-I", SCRIPT, "--no-fetch", *a], capture_output=True, text=True)


F, R, N = (os.path.join(tmp, n) for n in ("FULL", "RERUNS", "NONE"))
r = command("--kind", "suites", "--full", F, "--reruns", R)
check("passed: exit 0 and one line that says how", r.returncode == 0 and "passed again alone" in r.stdout and r.stdout.count("\n") == 1, r.stdout + r.stderr)
r = command("--kind", "suites", "--full", F, "--reruns", R, "--runs")
check("--runs: the runs that vouch for the source, the complete one first", r.returncode == 0 and r.stdout.split() == ["11", "13", "12"], r.stdout + r.stderr)
r = command("--kind", "suites", "--full", F)
check("not passed: exit 1 and an ::error line with the open tests", r.returncode == 1 and "::error title=Not tested::" in r.stdout
      and "v001 v002" in r.stdout, r.stdout + r.stderr)
r = command("--kind", "suites", "--full", F, "--plan")
check("--plan: the open tests on the output, the reason beside it", r.returncode == 0 and r.stdout == "v001 v002\n" and "unchanged" in r.stderr, r.stdout + r.stderr)
r = command("--kind", "suites", "--full", F, "--reruns", R, "--plan")
check("--plan: \"none\" when nothing is open", r.stdout == "none\n", r.stdout + r.stderr)
r = command("--kind", "suites", "--full", N, "--plan")
check("--plan: \"all\" without a complete run", r.returncode == 0 and r.stdout == "all\n", r.stdout + r.stderr)
r = command("--kind", "suites", "--full", os.path.join(tmp, "not-there"), "--reruns", os.path.join(tmp, "not-there"), "--plan")
check("--plan: also when there is no record at all", r.returncode == 0 and r.stdout == "all\n", r.stdout + r.stderr)
r = command("--same-software", base)
check("--same-software: exit 0 for a commit that differs in tests only", r.returncode == 0, r.stdout + r.stderr)
r = command("--same-software", other)
check("--same-software: exit 1 and the files for one that differs in the program", r.returncode == 1 and "src/app.cpp" in r.stdout, r.stdout + r.stderr)

# ================================================================ the records of the Windows runs
print("== the record of a development build (tools/windows-test-record.py)")
spec = importlib.util.spec_from_file_location("test_record", os.path.join(ROOT, "tools", "windows-test-record.py"))
tr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tr)
GOOD = [("Set up job", "success"), (tr.BUILD_STEP, "success"), ("Exercise Windows native printing", "success"), ("Later", "skipped")]
REDS = [(n, "failure" if n == tr.BUILD_STEP else c) for n, c in GOOD]
every = tr.runner_suites()


def summary(bad=(), names=every, result="ok", left=()):
    lines = ["run: full", "ffmpeg: rc=0, 9.1", "build: rc=0, error lines 0", "selftest: rc=0, output: selftest ok"]
    lines += [f"{n} rc={int(n in bad)} pass=5 fail={int(n in bad)} time=3s {int(n in bad)} failure(s)" for n in names if n not in left]
    return "\n".join(lines + ["tests: 3 suites, 0 failed (explore: 0 of 0 with failures)", "result: " + result, "time: 9 min"]) + "\n"


ran, bad = tr.suites(summary(), [], GOOD)
check("a complete run: every suite, the checks and the steps ran", set(ran) == set(every) | {"program", "layout", "setup", "steps"} and not bad, bad)
ran, bad = tr.suites(summary({"v040"}, result="built, checks failed (program 0, layout 0, setup 0, tests 1)"), [], REDS)
check("... a suite that failed, by name", bad == ["v040"], bad)
ran, bad = tr.suites(summary(result="built, checks failed (program 1, layout 0, setup 2, tests 0)"), [], REDS)
check("... the program's checks and the setup's", bad == ["program", "setup"], bad)
ran, bad = tr.suites(summary({"v0106b"}, result="checks passed, explore suites with failures: 1 (not a run before a merge)"), [], REDS)
check("... an explore suite as any other", bad == ["v0106b"], bad)
ran, bad = tr.suites(summary(left={"m8", "v050"}, result="built, checks failed (program 0, layout 0, setup 0, tests 143)"), [], REDS)
check("... suites the run never came to", sorted(bad) == ["m8", "v050"] and "m8" not in ran, bad)
ran, bad = tr.suites(summary() + "v040 rc=- not built\n", [], REDS)
check("... one that was not built", bad == ["v040"], bad)
ran, bad = tr.suites(summary(), [], [(n, "failure" if "printing" in n else c) for n, c in GOOD])
check("... another step of the build that failed", bad == ["steps"], bad)
ran, bad = tr.suites(summary(), [], REDS)
check("... a failure without a name counts, too", bad == ["steps"], bad)
for text in ("", summary(result="build failed"), summary(result="incomplete build, missing packs: crypto parts:"), summary(result="built, selftest failed")):
    ran, bad = tr.suites(text, [], REDS)
    check(f"... without a finished build it has to run again ({text[-60:].splitlines()[:1]})", (ran, bad) == ([], ["missing-build:1"]), bad)
ran, bad = tr.suites(summary(names=["v040", "mmfmt"], result="partial ok (only: v040 mmfmt; not a run before a merge)"), ["v040", "steps"], GOOD)
check("a run of named suites: what ran, with the program's checks and the steps", ran == ["v040", "mmfmt", "program", "steps"] and not bad, (ran, bad))
ran, bad = tr.suites(summary(names=["mmfmt"], result="partial ok (only: v040 mmfmt; not a run before a merge)"), ["v040"], GOOD)
check("... a named one that did not run", bad == ["v040"], bad)
env = {"GITHUB_SHA": "a" * 40, "GITHUB_RUN_ID": "77"}
check("the line of a complete run", tr.record("suites", True, ["a1", "b1"], ["b1"], env)
      == f"sha={'a' * 40} status=done kind=suites all=yes failed=1 failedcases=b1 ran=a1,b1 run=77")
check("... and of named suites", tr.record("suites", False, ["a1"], [], env)
      == f"sha={'a' * 40} status=done kind=suites all=no failed=0 failedcases= cases=a1 run=77")

print("== the record of a system test")
from pathlib import Path  # noqa: E402

tidy = Path(tmp) / "campaign.txt"
SHARDS = "".join(f"SHARD {i} 26 26 exact\n" for i in range(12))
ENDS = "selection missing [] duplicates [] unknown 0\nresults missing [] duplicates [] unknown 0\n"
STEPS = [(tr.CASE_STEPS[0], "failure"), (tr.OFFLINE_STEP, "success"), (tr.OFFLINE_STEP, "skipped"), (tr.CASE_STEPS[1], "failure")]


def campaign(text, steps=STEPS, selection=()):
    tidy.write_text(text, encoding="utf-8")
    return tr.system(tidy, list(selection), steps)


ran, bad = campaign(SHARDS + "CASE 0 C-01 clean\nCASE 1 S-F12 failed-1,case-skip@2\n" + ENDS)
check("the skips outside a runner's reach are no failures", (ran, bad) == (["C-01", "S-F12", "offline"], []), (ran, bad))
ran, bad = campaign(SHARDS + "CASE 0 C-01 failed-1,case-FAIL@2\nCASE 1 C-02 failed-1,case-skip@2\nCASE 2 C-03 clean\n" + ENDS)
check("... any other finding is, by the case's name", bad == ["C-01", "C-02"], bad)
ran, bad = campaign(SHARDS.replace("SHARD 1 26 26 exact", "SHARD 1 0 0 mismatch") + "CASE 0 C-01 clean\nCASE 1 C-02 missing-result,no-checks\n"
                    + ENDS.replace("missing []", "missing ['C-02']"))
check("a lost machine: its cases by name", (ran, bad) == (["C-01", "offline"], ["C-02"]), (ran, bad))
ran, bad = campaign(SHARDS.replace("SHARD 1 26 26 exact", "SHARD 1 26 26 mismatch") + "CASE 0 C-01 clean\n" + ENDS)
check("an accounting that does not add up has to run again", bad == ["missing-accounting:1"], bad)
ran, bad = campaign("")
check("... and one that is missing", bad == ["missing-accounting:1"], bad)
clean = SHARDS + "CASE 0 C-01 clean\n" + ENDS
ran, bad = campaign(clean, [(n, "failure" if n == tr.OFFLINE_STEP and c == "success" else c) for n, c in STEPS])
check("the cases without a network failed", bad == ["offline"], bad)
ran, bad = campaign(clean, STEPS + [("Static readiness check", "failure")])
check("... or any other step", bad == ["offline"], bad)
ran, bad = campaign(clean, [(n, c) for n, c in STEPS if n != tr.OFFLINE_STEP])
check("... or they never ran", bad == ["offline"] and "offline" not in ran, bad)


def result(cid, good=True, skip=False):
    d = Path(tmp) / "evidence" / "windows-system-results-cases" / "system-results" / cid
    d.mkdir(parents=True, exist_ok=True)
    (d / "result.line").write_text(f"{cid} rc=0 verify=0 pass=3 fail={int(not good or skip)} time=4s\n")
    word = "SKIP  x\n" if skip else "PASS  x\n" + ("" if good else "FAIL  y\n")
    (d / "case.log").write_text(word + ("PASS  z\n" if skip else "") + f"{'0' if good or skip else '1'} failure(s)\nEND {cid}\n")
    (d / "verify.log").write_text("PASS  v\n0 failure(s)\nEND verify\n")
    (d / "facts.json").write_text("{}")


here = os.getcwd()
os.chdir(ROOT)   # (tools/windows-system-audit.py reads the list of the cases from there)
result("C-01")
result("C-02", good=False)
result("S-F12", skip=True)
ran, bad = tr.system(Path(tmp) / "evidence", ["C-01", "C-02", "S-F12", "C-03"], [(tr.CASE_STEPS[0], "failure")])
check("named cases: what ran and what failed, one that never ran, the skip outside a runner's reach",
      (ran, bad) == (["C-01", "C-02", "S-F12"], ["C-02", "C-03"]), (ran, bad))
ran, bad = tr.system(Path(tmp) / "evidence", ["C-01", "offline"], [(tr.OFFLINE_STEP, "success")])
check("... with the cases without a network", "offline" in ran and "offline" not in bad, (ran, bad))
os.chdir(here)

print("== the records of the earlier runs, from GitHub (a stand-in)")
answers = {}


def stand_in(path, binary=False):
    return answers[path]


def zipped(text):
    import io
    import zipfile
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("record.txt", text)
    return out.getvalue()


def artifact(n, sha, created, text, **more):
    run = dict(id=n, head_sha=sha, repository_id=1, head_repository_id=1)
    run.update(more.pop("run", {}))
    answers[f"repos/o/r/actions/artifacts/{n}/zip"] = zipped(text)
    return dict(dict(id=n, expired=False, created_at=created, workflow_run=run), **more)


a, b = "a" * 40, "b" * 40
answers["repos/o/r/actions/artifacts?name=windows-suites-record&per_page=100"] = {"artifacts": [
    artifact(3, b, "2026-12-03", f"sha={b} all=no run=3\n"), artifact(2, a, "2026-12-02", f"sha={a} all=yes run=2\n"),
    artifact(1, a, "2026-12-01", f"sha={a} all=yes run=1\n"), artifact(4, a, "2026-12-04", f"sha={b} all=yes run=4\n"),
    artifact(5, a, "2026-12-05", f"sha={a} all=yes run=9\n"), artifact(6, a, "2026-12-06", f"sha={a} all=yes run=6\n", run=dict(head_repository_id=2)),
    artifact(7, a, "2026-12-07", f"sha={a} all=yes run=7\n", expired=True), artifact(8, a, "2026-12-08", f"sha={a} all=yes run=8\nsha={b} all=yes run=8\n")]}
answers["repos/o/r/actions/workflows/windows-dev.yml/runs?per_page=50"] = {"workflow_runs": [
    dict(id=n, status=s, head_sha=h, display_title=t) for n, s, h, t in (
        (20, "in_progress", "1" * 40, "this run"), (21, "queued", "2" * 40, "A fix"), (22, "completed", "3" * 40, "A fix"),
        (23, "in_progress", "4" * 40, "Windows development build: only v040"), (24, "in_progress", "5" * 40, "[windows-coop] one run"),
        (25, "in_progress", "6" * 40, "[system-test] everything"), (26, "in_progress", "2" * 40, "A fix"))]}
tr.gh = stand_in
err, sys.stderr = sys.stderr, open(os.devnull, "w")
tr.fetch("suites", Path(tmp) / "records", "o/r", "20")
sys.stderr.close()
sys.stderr = err
found = {n: (Path(tmp) / "records" / n).read_text() for n in ("FULL", "RERUNS", "GOING")}
check("complete runs and named ones, the newest last; none of another repository, none that does not fit its run",
      found["FULL"] == f"sha={a} all=yes run=1\nsha={a} all=yes run=2\n" and found["RERUNS"] == f"sha={b} all=no run=3\n", found)
check("the runs that are still going: not this one, none that names what it runs", found["GOING"].split() == ["2" * 40, "6" * 40], found["GOING"])

# ================================================================ this line's list and its workflows
print("== this line's list (tests/test-only-files.txt)")
rules = rg.parse_list(read("tests/test-only-files.txt"))
exact = [(p, again) for p, again in rules if not p.startswith("!") and not p.endswith("/") and "*" not in p]
gone = [p for p, _ in exact if not os.path.exists(os.path.join(ROOT, p))]
check("every file it names is there", not gone, gone)
software = ("CMakeLists.txt", "src/main.cpp", "docs/manual.md", "docs/i18n/de/manual.md", "resources/x.svg", "translations/quillbinder_de.ts",
            "addons/x/y.cpp", "engines/x.rs", "packaging/windows/win-ci.sh", "packaging/windows/win-setup.sh", "packaging/windows/win-release.sh",
            "packaging/windows/win-packs.txt", "packaging/windows/quillbinder-setup.iss", "tools/windows-full-setup.py",
            "tools/windows-production-check.sh", "tools/windows-verify-packages.py", "tools/make-package.py", "THIRD-PARTY.md", "LICENSE")
wrong = [f for f in software if rg.rule_of(f, rules) is not None]
check("the program, its help, its setup and what builds them are not on it", not wrong, wrong)
known = every + ["own", "steps", "program", "layout"]
unknown = sorted({w for _, again in rules for w in again if w not in known})
check("every name in it is a suite of packaging/windows/win-tests.sh or a check beside them", len(every) > 100 and not unknown, unknown)
texts = {}
for target, sources in re.findall(r"add_executable\(\s*(qb_\w*tests)\b([^)]*)\)", read("tests/CMakeLists.txt")):
    if rg.suite_name(target) in every:
        texts[rg.suite_name(target)] = "".join(read("tests/" + f) for f in sources.split() if os.path.isfile(os.path.join(ROOT, "tests", f)))
wrong = []
for path, again in exact:
    if not path.startswith("tests/"):
        reads = re.compile(r'(?:\b(?:kSource|kRoot|src) *[+,] *(?:QStringLiteral|QLatin1String)?\(?|\bread(?:Text)?\()"/?%s"' % re.escape(path))
        wrong += [f"{path}: {s}" for s, text in texts.items() if reads.search(text) and s not in again]
check("a suite that reads a listed file is on that file's line", len(texts) == len(every) and not wrong, wrong)
built = [f for f in ("CMakeLists.txt", "packaging/windows/win-ci.sh", "packaging/windows/win-setup.sh", "packaging/windows/win-release.sh",
                     "packaging/windows/win-addons.sh", "tools/windows-production-check.sh") if os.path.exists(os.path.join(ROOT, f))]
checks = ("packaging/windows/win-tests.sh", "packaging/windows/win-check.sh", "packaging/windows/win-check-layout.sh", "tools/run-crashsafe.sh", "tools/real-model-checks.sh")
wrong = [f"{p} in {f}" for f in built for p, _ in exact if p not in checks and re.search(r"(?<![\w/])%s(?![\w/])" % re.escape(p), re.sub(r"(?m)(^| )#.*", "", read(f)))]
check("no listed file is used by the build of the program", not wrong, wrong)

print("== the workflows")
dev, st, rel = (read(".github/workflows/" + f) for f in ("windows-dev.yml", "windows-system-test.yml", "release-windows.yml"))
for name, text, kind, job in (("windows-dev.yml", dev, "suites", "development build"), ("windows-system-test.yml", st, "system", "system test")):
    plan = text.split("\n  plan:\n", 1)[1].split("\n  test-fonts:\n", 1)[0]
    head = text.split("\njobs:\n", 1)[0]
    check(f"{name}: the plan asks the gate what still has to run", f"windows-test-record.py fetch {kind} records" in plan
          and f"release-gate.py --kind {kind} --full records/FULL --reruns records/RERUNS" in plan and "--plan --running" in plan)
    check("... its title says when only some run (tools/windows-test-record.py reads it)", f"'Windows {job}: only {{0}}'" in head)
    check("... no run is ended because a test was corrected", "\nconcurrency:" not in head and text.count("cancel-in-progress") == 1)
    check("... a run leaves its record, one that was ended none", f"name: windows-{kind}-record" in text
          and "!cancelled() && (needs.build.result == 'success' || needs.build.result == 'failure')" in text)
    check("... and nothing of it may write", not re.search(r":\s*write\b", text))
check("a new complete run of the suites ends the older one of its branch, runs of named ones have a group of their own",
      "needs.plan.outputs.complete != 'yes' && format('-{0}', github.run_id)" in dev)
check("the names of the steps are the ones the record looks for", f"- name: {tr.BUILD_STEP}\n" in dev
      and all(f"- name: {n}\n" in st for n in tr.CASE_STEPS + (tr.OFFLINE_STEP,)))
check("the release asks the gate for both, and nothing else vouches for its source",
      "for kind in suites system; do" in rel and 'release-gate.py --kind "$kind" --full "records/$kind/FULL"' in rel
      and "status=success" not in rel and "^{tree}" not in rel)

shutil.rmtree(tmp, ignore_errors=True)
print(f"\n{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
