#!/usr/bin/env python3
"""Suite relgate (Android 0.109.1, items 386 and 403; 2026-12-23): tools/release-gate.py, which says what still has to be tested
before a release: a complete run only when the software itself changed, otherwise the tests that failed or that were corrected
since. On a small git history made here; the records of the runs on their ci/ branches (tools/ci-branch.sh, with a folder in
place of GitHub); this line's list of the files that are not the software (tests/test-only-files.txt); and the workflows that
write and read the records. Offline.

  python3 -I tests/release_gate_tests.py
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

# ================================================================ the shorter system test before a release (the user, 2026-12-31)
print("== a shorter system test before the release of one version (--before)")
HANDS = """static std::vector<Case> withHands(std::vector<Case> list)
{
    constexpr int kParts = 2;
    const struct { QChar id; QString title; } tools[] = {
        {QLatin1Char('T'), QStringLiteral("Every menu, with a finger")},
        {QLatin1Char('X'), QStringLiteral("Every menu, with a mouse")},
    };
}
"""
BEFORE = "# why\nversion: 1.2.0\nS-A01 A-T02 | the bar  # a note\n"
back()
tested = commit("the version before", tests__crashsafe__cs_list_dot_cpp=HANDS + CASES)
RANALL = "ran=S-A01,S-A02,S-B01e,A-T01,A-T02,A-X01,A-X02"
new = commit("the next version", src__app_dot_cpp="int main() { return 5; }\n")
old_full = full(tested, kind="system", ran=RANALL, run=20)
src = rg.Source(fetch=False)
check("every case of the system test is known, the ones the list makes by itself too, each with its title",
      src.all_cases(new) == {"S-A01": "One, with a word like cases (true)", "S-A02": "Two", "S-B01e": "Three", "A-T01": "Every menu, with a finger, part 1 of 2",
                             "A-T02": "Every menu, with a finger, part 2 of 2", "A-X01": "Every menu, with a mouse, part 1 of 2", "A-X02": "Every menu, with a mouse, part 2 of 2"},
      src.all_cases(new))


def before(reruns="", fulls=old_full, text=BEFORE, version="1.2.0"):
    return rg.judge_before(text, version, fulls, reruns, ["profile=full"], rg.Source(fetch=False))


sys_run = lambda sha, cases, failed="", run=21: some(sha, cases, failed, run, kind="system")
r = before()
check("nothing ran on this version yet: the file's cases are open, no other", r[:2] == ("open", ["S-A01", "A-T02"]), r)
r = before(sys_run(new, "S-A01,A-T02"))
check("they passed on this software: the release may go, the sentence says how much did not run", r[0] == "passed" and r[1] == ["21"] and r[3] == ["S-A01", "A-T02"]
      and "2 of 7 cases ran" in r[2] and "5 did not run" in r[2] and "SHORTER" in r[2], r)
r = before(sys_run(new, "S-A01") + "\n" + sys_run(new, "A-T02", run=22))
check("... also in two runs", r[0] == "passed" and r[1] == ["21", "22"], r)
r = before(sys_run(tested, "S-A01,A-T02"))
check("... not when they passed on the software before", r[:2] == ("open", ["S-A01", "A-T02"]), r)
r = before(sys_run(new, "S-A01,A-T02").replace("profile=full", "profile=quick"))
check("... nor in another profile", r[:2] == ("open", ["S-A01", "A-T02"]), r)
r = before(sys_run(new, "S-A01,A-T02", failed="A-T02"))
check("one failed: it stays open", r[:2] == ("open", ["A-T02"]), r)
r = before(sys_run(new, "S-A01,A-T02", failed="A-T02") + "\n" + sys_run(new, "A-T02", run=22))
check("... until it passes again alone", r[0] == "passed", r)
r = before(sys_run(new, "S-A01,A-T02") + "\n" + sys_run(new, "S-A02", failed="S-A02", run=22))
check("a case that failed on this software counts, though the file does not name it", r[:2] == ("open", ["S-A02"]) and "not in the file" in r[2], r)
r = before(sys_run(new, "S-A01,A-T02"), fulls=old_full + "\n" + full(new, "S-B01e", kind="system", ran=RANALL, run=23))
check("a complete run of this software that found a fault is not passed over", r[:2] == ("open", ["S-B01e"]), r)
r = before(sys_run(new, "S-A01,A-T02"), fulls=old_full + "\n" + full(new, "missing-tablets:1", kind="system", ran=RANALL, run=23))
check("... one with failures that it cannot name closes this way", r[0] == "no" and "must run again" in r[2], r)
r = before(sys_run(new, "S-A01,A-T02"), version="1.3.0")
check("the file counts for its own version alone", r[0] == "no" and "is for version 1.2.0, this is 1.3.0" in r[2], r)
check("... without a version, or without a file, there is no shorter test", before(version="")[0] == "no" and before(text="")[0] == "no" and before(text="version: 1.2.0\n")[0] == "no")
r = before(text=BEFORE + "S-X99 | x\n")
check("a case that is not there is named, and nothing is let through", r[0] == "no" and "S-X99" in r[2], r)
fixed = commit("a case changed with the version", tests__crashsafe__cs_a_dot_cpp=FIRST.replace("common(2) == 2", "common(2) == 3"))
r = before(sys_run(fixed, "S-A01,A-T02"))
check("a case that is new or was changed since the last complete run belongs to it by itself", r[:2] == ("open", ["S-A02"]), r)
r = before(sys_run(new, "S-A02") + "\n" + sys_run(fixed, "S-A01,A-T02", run=22))
check("... and has to pass as it is now", r[:2] == ("open", ["S-A02"]), r)
r = before(sys_run(fixed, "S-A01,A-T02,S-A02", run=22))
check("... then the release may go", r[0] == "passed" and len(r[3]) == 3, r)
commit("the file", **{"packaging__android__system-test-before-release_dot_txt": BEFORE, "tests__test-only-files_dot_txt": LIST + "packaging/android/system-test-before-release.txt -\n"})
ready = git("rev-parse", "HEAD")
for name, text in (("BFULL", old_full + "\n"), ("BRERUNS", sys_run(ready, "S-A01,A-T02,S-A02", run=22).replace(" run=", " slow=S-A01 run=") + "\n"),
                   ("BWHOLE", old_full + "\n" + full(ready, kind="system", ran=RANALL, run=24) + "\n")):
    with open(os.path.join(tmp, name), "w") as fh:
        fh.write(text)
BF, BR, BW, NOTE = (os.path.join(tmp, n) for n in ("BFULL", "BRERUNS", "BWHOLE", "note.md"))
way = ("--before", rg.BEFORE, "--version", "1.2.0")
r = command("--kind", "system", "--full", BF, "--reruns", N, "--plan", *way)
check("the command line: --plan says which cases the release waits for", r.returncode == 0 and r.stdout == "S-A01 A-T02 S-A02\n", r.stdout + r.stderr)
r = command("--kind", "system", "--full", BF, "--reruns", BR)
check("... without --before the release waits for the complete test", r.returncode == 1 and "the software changed" in r.stdout, r.stdout + r.stderr)
r = command("--kind", "system", "--full", BF, "--reruns", N, *way)
check("... with it, for the cases that did not run", r.returncode == 1 and "::error title=Not tested::" in r.stdout and "S-A01 A-T02 S-A02" in r.stdout, r.stdout + r.stderr)
r = command("--kind", "system", "--full", BF, "--reruns", BR, "--notes", NOTE, *way)
said = open(NOTE).read() if os.path.exists(NOTE) else ""
check("... passed: the note for the release's page names what ran, what did not, and a speed goal that was missed", r.returncode == 0 and "3 of 7 cases ran" in said
      and "**4 cases did not run on this version before it was published.**" in said and "The 3 cases that ran" in said and "- S-A02: Two" in said
      and "The 4 cases that did not run" in said and "- S-B01e: Three" in said and "A-T01, A-X01, A-X02:" in said and "goal was missed in S-A01" in said, r.stdout + r.stderr + said)
r = command("--kind", "system", "--full", BW, "--reruns", N, "--notes", NOTE + "2", *way)
said = open(NOTE + "2").read() if os.path.exists(NOTE + "2") else ""
check("... after the complete test the note says so, with the same command", r.returncode == 0 and "complete, all 7 cases" in said and "did not run" not in said, r.stdout + r.stderr + said)
r = command("--kind", "suites", "--full", F, "--reruns", R, *way)
check("... for the suites there is no shorter way", r.returncode == 2, r.stdout + r.stderr)
back()

# ================================================================ the records on the branches (tools/ci-branch.sh)
print("== the records on the ci/ branches")
os.chdir(here)
bare = os.path.join(tmp, "github.git")
subprocess.run(["git", "init", "-q", "--bare", bare], check=True)
env = dict(os.environ, GH_REPO="someone/something", GH_TOKEN="T", GIT_CONFIG_COUNT="2",
           GIT_CONFIG_KEY_0=f"url.file://{bare}.insteadOf", GIT_CONFIG_VALUE_0="https://x-access-token:T@github.com/someone/something.git",
           GIT_CONFIG_KEY_1=f"url.file://{bare}.insteadOf", GIT_CONFIG_VALUE_1="https://github.com/someone/something.git")


def ci(*a, extra=None):
    return subprocess.run(["bash", os.path.join(ROOT, "tools", "ci-branch.sh"), *a], capture_output=True, text=True, env=dict(env, **(extra or {})))


def on(name, file):
    r = subprocess.run(["git", "-C", bare, "show", f"refs/heads/ci/{name}:{file}"], capture_output=True, text=True)
    return r.stdout if r.returncode == 0 else None


logs = []
for n in range(1, 13):
    logs.append(os.path.join(tmp, f"{n}-tests.log"))
    with open(logs[-1], "w") as fh:
        fh.write(f"v001 rc=0 pass={n} fail=0 time=1s 0 failure(s)\n")
r = ci("record", "some-suites", full(base, run=1), logs[0])
check("record makes the branch; a complete run goes into FULL, its log beside it", r.returncode == 0 and on("some-suites", "FULL") == full(base, run=1) + "\n"
      and on("some-suites", "1-tests.log") and on("some-suites", "RERUNS") is None, r.stdout + r.stderr)
r = ci("record", "some-suites", some(base, "v001", run=2), logs[1])
check("a run of some tests goes into RERUNS", r.returncode == 0 and on("some-suites", "RERUNS") == some(base, "v001", run=2) + "\n"
      and len(on("some-suites", "FULL").splitlines()) == 1, r.stdout + r.stderr)
r = ci("reset", "some-suites", "sha=x status=running")
check("reset (a new run begins) keeps both records", r.returncode == 0 and on("some-suites", "FULL") == full(base, run=1) + "\n"
      and on("some-suites", "RERUNS") and on("some-suites", "NOTES") == "sha=x status=running\n" and on("some-suites", "1-tests.log") is None, r.stdout + r.stderr)
bad = [r.stderr for r in (ci("record", "some-suites", full(base, run=n), logs[n - 1]) for n in range(3, 13)) if r.returncode]
lines = on("some-suites", "FULL").splitlines()
check("FULL keeps the last ten complete runs, newest last", not bad and len(lines) == 10 and "run=12 " in lines[-1] and "run=3 " in lines[0], (bad, lines))
bad = ci("record", "some-suites", full(base, run=13), logs[0])
check("the log of a run that no line names any more goes", on("some-suites", "3-tests.log") is None and on("some-suites", "4-tests.log"), bad.stderr)
got = os.path.join(tmp, "got")
r = ci("get", "some-suites", "FULL", got)
check("get brings the record for the gate", r.returncode == 0 and os.path.isfile(os.path.join(got, "FULL")), r.stderr)
r = ci("get", "not-there", "FULL", got + "2")
check("... and nothing, without an error, when there is no such branch", r.returncode == 0 and not os.listdir(got + "2"), r.stderr)
if shutil.which("jq"):
    # the runs as GitHub's interface gives them, and a stand-in for gh that answers with them
    runs = [(1, "a" * 40, "x", "in_progress", "The program"), (2, "b" * 40, "x/y", "queued", "Suites"),
            (3, "c" * 40, "x", "queued", "The build: only v001"), (4, "d" * 40, "x", "completed", "The program"),
            (5, "e" * 40, "main", "in_progress", "The build of main: only the build"), (7, "9" * 40, "x", "in_progress", "This run"),
            (8, "8" * 40, "x", "queued", "The program, later")]
    with open(os.path.join(tmp, "runs.json"), "w") as fh:
        json.dump({"workflow_runs": [dict(id=i, head_sha=s, head_branch=b, status=t, display_title=d) for i, s, b, t, d in runs]}, fh)
    os.mkdir(os.path.join(tmp, "bin"))
    with open(os.path.join(tmp, "bin", "gh"), "w") as fh:
        fh.write(f'#!/bin/bash\nif [[ "$*" == *" POST "* ]]; then echo "$*" >> {tmp}/posted; exit 0; fi\n'
                 f'while [ "$1" != --jq ]; do shift; done\nexec jq -r "$2" {tmp}/runs.json\n')
    os.chmod(os.path.join(tmp, "bin", "gh"), 0o755)
    stand_in = {"PATH": os.path.join(tmp, "bin") + os.pathsep + os.environ["PATH"], "GITHUB_RUN_ID": "7"}
    r = ci("going", "x.yml", extra=stand_in)
    check("going: the runs that have not ended, not this one, none whose title names what it runs",
          r.returncode == 0 and r.stdout.split() == ["8" * 40, "a" * 40, "b" * 40], r.stdout + r.stderr)
    r = ci("going", "x.yml", "Suites", extra=stand_in)
    check("... with a title, only the runs of that title", r.returncode == 0 and r.stdout.split() == ["b" * 40], r.stdout + r.stderr)

    def ended(*a):
        r = ci("replace", "x.yml", *a, extra=stand_in)
        there = os.path.join(tmp, "posted")
        text = open(there).read() if os.path.exists(there) else ""
        if text:
            os.remove(there)
        return r.returncode, re.findall(r"runs/(\d+)/cancel", text)

    check("replace: ends the older ones of its branch, never a later one or a run of named tests", ended("x") == (0, ["1"]), "")
    check("... or of every branch, by their title", ended("", "Suites") == (0, ["2"]) and ended("z") == (0, []), "")
else:
    print("(no jq here: the check of \"going\" is left out)")

# ================================================================ this line's list and its workflows
print("== this line's list (tests/test-only-files.txt)")
rules = rg.parse_list(read("tests/test-only-files.txt"))
exact = [(p, again) for p, again in rules if not p.startswith("!") and not p.endswith("/") and "*" not in p]
gone = [p for p, _ in exact if not os.path.exists(os.path.join(ROOT, p)) and p != "RELEASE_HANDOVER.md"]
check("every file it names is there", not gone, gone)
software = ("CMakeLists.txt", "src/main.cpp", "src/android/MobileTouch.cpp", "docs/manual.md", "resources/x.svg", "translations/quillbinder_de.ts",
            "addons/x/y.cpp", "engines/x.rs", "plugins/x.cpp", "tools/x.sh", ".github/workflows/android.yml", "packaging/android/android-ci.sh",
            "packaging/android/package/AndroidManifest.xml", "packaging/android/android-deps-pack.sh", "packaging/android/release-key.txt")
wrong = [f for f in software if rg.rule_of(f, rules) is not None]
check("the program, its help, its APK and what builds it are not on it", not wrong, wrong)
suites = re.search(r'^SUITES="([^"]*)"', read("packaging/android/android-tests.sh"), re.M).group(1).split()
unknown = sorted({w for _, again in rules for w in again if w not in suites + ["own"]})
check("every suite it names is one of the tablets'", len(suites) > 100 and not unknown, unknown)
# a suite that reads a listed file of the source by its name must be on that file's line, or its change would go unchecked
texts = {}
for target, sources in re.findall(r"add_executable\(\s*(qb_\w*tests)\b([^)]*)\)", read("tests/CMakeLists.txt")):
    if rg.suite_name(target) in suites:
        texts[rg.suite_name(target)] = "".join(read("tests/" + f) for f in sources.split() if os.path.isfile(os.path.join(ROOT, "tests", f)))
wrong = []
for path, again in exact:
    if not path.startswith("tests/"):
        reads = re.compile(r'(?:\b(?:kSource|kRoot) *[+,] *(?:QStringLiteral|QLatin1String)?\(?|\bread(?:Text)?\()"/?%s"' % re.escape(path))
        wrong += [f"{path}: {s}" for s, text in texts.items() if reads.search(text) and s not in again]
check("a suite that reads a listed file is on that file's line", len(texts) == len(suites) and not wrong, wrong)
listed = dict(re.findall(r'\{QStringLiteral\("([A-Z]+-[A-Za-z0-9]+)"\).*, (\w+), (?:true|false)\}', read(rg.CASE_LIST)))
ids = re.findall(r'^\s*\{QStringLiteral\("([A-Z]+-[A-Za-z0-9]+)"\)', read(rg.CASE_LIST), re.M)
folder = os.path.join(ROOT, rg.CASE_FOLDER)
harness = "".join(read(rg.CASE_FOLDER + f) for f in sorted(os.listdir(folder)) if f.endswith(".cpp"))
lost = [i for i in ids if i not in listed or not re.search(r"^\w[^\n;]*\b%s\s*\([^;{]*\n?\{" % listed[i], harness, re.M)]
check("the system test's list: the function of every case is found", len(ids) > 200 and not lost, lost[:10])

with open(os.path.join(ROOT, rg.CASE_LIST), encoding="utf-8") as fh:
    rg_src = rg.Source(fetch=False)
    rg_src.show = lambda sha, path, text=fh.read(): text
known = rg_src.all_cases("the working tree")
hands = [c for c in known if re.fullmatch(r"A-[TPX]\d\d", c)]
check("the shorter test knows every case of the list, 24 parts each with a finger, a pen, and a mouse among them",
      len(hands) == 72 and set(ids) <= set(known) and len(known) == len(ids) + 72 and all(known.values()), (len(hands), len(ids), len(known)))
version, groups = rg.parse_before(read(rg.BEFORE))
wrong = [c for cases, _ in groups for c in cases if c not in known]
check("the file of the shorter test names cases that are there, and for each group what it tests", not wrong and all(cases and why for cases, why in groups), wrong or groups)

print("== what the tablets left, joined (packaging/android/android-test-join.py)")
spec = importlib.util.spec_from_file_location("test_join", os.path.join(ROOT, "packaging", "android", "android-test-join.py"))
tj = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tj)
SUITES_0 = ("commit: x\nlist=m8,v018,v019,wan1\nemulator: booted=1 (1 min)\nm8 rc=0 pass=48 fail=0 time=64s 0 failure(s) \n"
            "v019 rc=0 pass=9 fail=0 time=4s 0 failure(s) \nsuites: 2 run, 0 failed: none\nfailed=0\nended=2\nresult: done\n")
SUITES_1 = ("commit: x\nlist=m8,v018,v019,wan1\nv018 rc=0 pass=48 fail=1 time=64s 1 failure(s) \n    FAIL a thing\n"
            "wan1 rc=124 pass=3 fail=0 time=600s (no summary line) (stopped after 600 s)\nsuites: 2 run, 2 failed: v018 wan1\nfailed=2\nended=2\nresult: done\n")
j = tj.join([SUITES_0, SUITES_1], 2)
check("the suites: what failed and what ran, by name", (j["failed"], j["failedcases"], j["ran"], j["ended"]) == (2, "v018,wan1", "m8,v019,v018,wan1", 4), j)
j = tj.join([SUITES_0], 2)
check("a lost tablet: its suites by name, from the list of another one", (j["failed"], j["failedcases"]) == (2, "v018,wan1"), j)
j = tj.join([SUITES_0.replace("list=m8,v018,v019,wan1\n", "")], 2)
check("... without the list the run counts as incomplete", (j["failed"], j["failedcases"], j["known"]) == (1, "missing-tablets:1", "no"), j)
j = tj.join([SUITES_0], 2, versions=2)
check("... with several Android versions, too", j["failedcases"] == "missing-tablets:1", j)
j = tj.join([], 2)
check("no tablet left anything", (j["failed"], j["failedcases"]) == (2, "missing-tablets:2"), j)
CASES_0 = ("list=S-A01,S-A02,S-B01,A-T01\nclean  S-A01  One  (passed 79; 9 s)\nclean  S-A01@second  One  (passed 7; 9 s)\n"
           "SKIP  S-A02  Two  (no such thing on a tablet)\ncases failed: none\nfailed=0\nended=2\nresult: done\n")
CASES_1 = ("list=S-A01,S-A02,S-B01,A-T01\nHUNG  S-B01@late  Three  (stopped after 900 s; passed 3, failed 0 so far; last line: x)\n"
           "LEFT  A-T01  Four  (the run's time was over)\ncases failed: S-B01 A-T01\nfailed=2\nended=1\nresult: done\n")
j = tj.join([CASES_0, CASES_1], 2)
check("the cases: a sub-run counts as its case, one left out on purpose is not open, one that never ran is",
      (j["failed"], j["failedcases"], j["ran"]) == (2, "S-B01,A-T01", "S-A01,S-A02,S-B01"), j)
j = tj.join([CASES_0, "list=S-A01,S-A02,S-B01,A-T01\nclean  S-B01  Three  (passed 7; 9 s)\n"], 2)
check("a tablet that ended in the middle: the case it was at", (j["failed"], j["failedcases"]) == (1, "A-T01"), j)
j = tj.join([CASES_0, "list=S-A01,S-A02,S-B01,A-T01\nclean  S-B01  Three  (passed 7; 9 s)\nclean  A-T01  Four  (passed 7; 9 s)\n"], 2)
check("... after its last case: every case has passed", (j["failed"], j["failedcases"], j["known"]) == (0, "", "yes"), j)
j = tj.join([CASES_0.replace("clean  S-A01@second", "GOAL  S-A01  words within 0.5 s 0.56 s\nclean  S-A01@second"), CASES_1], 2)
check("a speed goal that was missed is named and is no failure", (j["slow"], j["failedcases"]) == ("S-A01", "S-B01,A-T01"), j)
sts, tss = read("packaging/android/android-system-test.sh"), read("packaging/android/android-tests.sh")
r = subprocess.run(["bash", "-c", "SUITES='a b\nc'; ONLY=''; say() { echo \"$*\"; }\n" + re.search(r'^say "list=.*$', tss, re.M).group(0)], capture_output=True, text=True)
check("android-tests.sh writes the run's list", r.stdout == "list=a,b,c\n", r.stdout + r.stderr)
with tempfile.TemporaryDirectory() as out:
    with open(os.path.join(out, "st-list-run.txt"), "w") as fh:
        fh.write("C-01 60 60 - One\nC-02 60 60 - Two\nC-021 60 60 - Three\n")
    say = re.search(r'^say "list=.*$', sts, re.M).group(0)
    r = subprocess.run(["bash", "-c", f"OUT={out}; say() {{ echo \"$*\"; }}\nONLY=''; {say}\nONLY='C-02 C-01'; {say}"], capture_output=True, text=True)
check("android-system-test.sh writes it, too, only the named cases when some are named", r.stdout == "list=C-01,C-02,C-021\nlist=C-01,C-02\n", r.stdout + r.stderr)

print("== the workflows")
# ---------------------------------------------------------------- the workflows (item 386: no pre-release; 403: no untested input)
rel = read(".github/workflows/release-android.yml")
st = read(".github/workflows/android-system-test.yml")
ci = read(".github/workflows/android.yml")
sh = read("packaging/android/android-system-test.sh")
check("403: the release workflow has no \"untested\" input", not re.search(r"^\s+untested:", rel, re.M) and "inputs.untested" not in rel)
check("403: the release's gate is tools/release-gate.py for the suites and the system test, on Android 16",
      "release-gate.py --full gate/android-suites/FULL --reruns gate/android-suites/RERUNS --kind suites --need profile=full --need apis=36" in rel
      and "release-gate.py --full gate/android-st/FULL --reruns gate/android-st/RERUNS --kind system --need profile=full --need apis=36" in rel)
check("the release takes a shorter system test only through the gate and this version's file, and its page says what ran",
      '--before packaging/android/system-test-before-release.txt --version "$VERSION" --notes gate/tested.md' in rel and rel.count("--before ") == 1
      and "tested: ${{ steps.v.outputs.tested }}" in rel and "TESTED: ${{ needs.version.outputs.tested }}" in rel and 'printf \'%s\\n\' "$TESTED"' in rel)
check("... the test workflow runs those cases with \"release\", for the system test alone, and never the complete test in their place",
      '[ "$cases" = release ] || going=' in st and '"release\\" is for the system test' in st and 'if [ "$asked" = release ] && [ "$cases" = all ]; then' in st
      and "slow=$slow" in st)
for name, text in (("release-android.yml", rel), ("android-system-test.yml", st), ("android.yml", ci), ("android-system-test.sh", sh)):
    pre = [m.group(0) for m in re.finditer(r"gh release (create|edit|upload|view|download|delete|delete-asset) (android-ci|android-st|android-suites|android-wan|wan-peer|\"\$REL[A-Z_]*\")", text)]
    check(f"386: {name} writes and reads no pre-release of the test runs", not pre, pre)
check("386: the test runs write their branches with tools/ci-branch.sh",
      "tools/ci-branch.sh reset android-ci" in ci and "tools/ci-branch.sh put android-ci" in ci and 'tools/ci-branch.sh reset "$REL' in st
      and 'tools/ci-branch.sh put "$REL' in st and "tools/ci-branch.sh put wan-peer" in sh)
plan = st.split("\n  plan:\n", 1)[1].split("\n  build:\n", 1)[0]
check("the test workflow asks the gate what to run, for the release's Android version, and hands only that on",
      "--need profile=full --need apis=36" in plan and "--plan --running" in plan
      and st.count("          CASES: ${{ needs.plan.outputs.cases }}\n") == 3 and st.count("CASES: ${{ inputs.cases }}") == 1)
check("... nothing ends a run that is still going, but a new complete run the older ones of its kind",
      "cancel-in-progress" not in st and st.count("ci-branch.sh replace") == 1
      and 'all) cases=; tools/ci-branch.sh replace android-system-test.yml "" "$title" ;;' in plan)
name = re.search(r'\nrun-name: "(.*)"\n', st).group(1)
check("... the run's title says its kind, and the named tests when some are (tools/ci-branch.sh going)",
      name.startswith("Android system test (${{") and "inputs.cases != 'open' && inputs.cases != 'all' && format(': only {0}', inputs.cases)" in name
      and 'title="Android system test ($KIND)"' in plan, name)
check("... and it records how it ended", 'tools/ci-branch.sh record "$REL" "$record"' in st and "android-test-join.py sums" in st)
check("the release takes the APK of the fast build when only tests or notes changed since",
      'python3 -I tools/release-gate.py --same-software "$tested"' in rel and "^{tree}" not in rel)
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

# (Android 0.112.0) tablet 4 of the run 52349505139 got no Android (its download broke off, one try): 26 suites never ran and the job was
# green. Both scripts try three times, look whether the image is whole, and a tablet that runs nothing ends with 1
for name, text in (("android-tests.sh", at), ("android-system-test.sh", read("packaging/android/android-system-test.sh"))):
    fetch = text.split("for try in 1 2 3; do", 1)[-1].split("\ndone", 1)[0]
    check(f"{name}: the tablet's system image is fetched up to three times, until it is whole",
          '"$SDKM" --install' in fetch and "/*.img" in fetch and "&& break" in fetch and text.count('"$SDKM" --install') == 1, fetch)
    ends = re.findall(r'say "result: (no APK|no sdkmanager|the virtual device|the emulator did not start)[^\n]*?exit (\d)', text)
    check(f"{name}: a tablet that cannot run anything ends with 1, so its job is red", len(ends) == 4 and all(e[1] == "1" for e in ends), ends)

# (Android 0.110.0) A-R03 was "clean" while Qwen3 translated nothing: its second half ran as a sub-run whose answer nobody looked at. A
# sub-run's answer is looked at, but for those that are ended on purpose (their file is read then); a new start is asked of the script
unread = []
for f in sorted(os.listdir(os.path.join(ROOT, "tests", "crashsafe"))):
    if f.endswith(".cpp") and f.startswith("cs_"):
        unread += [f"{f}: {name}" for name in re.findall(r'^[ \t]*subCase\(QStringLiteral\("([^"]+)"', read("tests/crashsafe/" + f), re.M)]
check("the system test looks at the answer of every sub-run that is not ended on purpose",
      all(re.search(r": (kill:.*|load|compile)$", u) for u in unread)
      and [u for u in unread if not u.endswith(":%1") and "kill:" not in u] == ["cs_new099.cpp: load", "cs_new099.cpp: compile"], unread)
asked = "".join(read("tests/crashsafe/" + f) for f in ("cs_android.cpp", "cs_android2.cpp", "cs_new0100c.cpp"))
script = read("packaging/android/android-system-test.sh")
check("a case's next start is asked of the tablet's script, which counts it as a case of its own",
      sorted(re.findall(r'nextStart\(QStringLiteral\("([^"]+)"\)', asked)) == ["java", "loaded", "loaded", "restart", "second"]
      and '/subcases.txt"' in read("tests/crashsafe/cs_sys_common.cpp") and "QB_ST_KEEP_DATA=1" in read("tests/crashsafe/cs_sys_common.cpp")
      and '"$e" = QB_ST_KEEP_DATA=1 ] && keep=1' in script and '"${sub[0]}" "$keep"' in script)

shutil.rmtree(tmp, ignore_errors=True)
print(f"\n{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
