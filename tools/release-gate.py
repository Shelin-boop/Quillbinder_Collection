#!/usr/bin/env python3
"""The gate of the test runs: which tests must (still) run before this source may be released?

The rule (the user, 2026-12-23): a complete test run is needed only when the software itself changed. When a test case was wrong
and the software was not, the test case is corrected and only that test runs again; the run before it keeps counting for
everything else. The same holds for a test that failed once and passes when it runs again alone (the user, 2026-12-21).

The test workflows write one line per finished run on a branch "ci/<name>" (tools/ci-branch.sh record): a run of every test into
FULL, a run of named tests into RERUNS, the newest line last:

    sha=<commit> status=done kind=suites|system profile=full all=yes|no failed=<n> failedcases=<ids> cases=<ids> ran=<ids> run=<id>

(failedcases: with those that never ended; "missing-...:<n>" there: a machine left nothing and its tests are not known by name, so
that everything must run again; cases: what a run of named tests ran; ran: what a complete one ran.)

This source passes when the newest complete run of the same software passed, but for
  - the tests it names as failed (failedcases), or that never ran because a machine was lost, and
  - the tests that were corrected or added since (their own file, or their own function in a file of several cases),
and each of those passed in a run of named tests of the same software, with the test as it is now; a failed one in a run that is
newer than the complete one, or with the test corrected since.
"The same software" means: every file that differs between the two commits is on the list tests/test-only-files.txt. The list of
the tested commit counts as well as today's, so that a longer list never vouches for a change made together with it.

    tools/release-gate.py --kind suites|system --full <FULL> [--reruns <RERUNS>] [--need key=value]...
                          [--before <file> --version <x.y.z>] [--plan [--running "<sha> ..."] | --runs] [--notes <file>]
    tools/release-gate.py --same-software <sha>

Without --plan: exit code 0 and one line that says how it passed; 1 and "::error title=Not tested::..." when it did not.
--plan prints what still has to run ("all", "none", or the tests' names) and the reason on the error output; --running names the
commits of complete runs that are still going, which then count as passed (what they find is still asked for at the end).
--runs prints the ids of the runs that vouch for this source, the complete one first (exit code 1 when it did not pass).
--same-software: 0 when this source and the commit <sha> hold the same software, 1 (and the files) when not.
--before (the system test; the user, 2026-12-31): the file packaging/android/system-test-before-release.txt says for one version, and for
no other, which cases have to run before its release when the complete system test runs after it. It counts only when the complete run
does not vouch for this source already. Every case of the file has to have passed in a run of named tests of the same software, with the
test as it is now, and so have, whether the file names them or not,
  - the cases whose own text changed, or that are new, since the newest complete run of any version, and
  - the cases that failed on this software in any run, a complete one that found faults included.
--notes adds one paragraph in plain words to a file, for the release's page: what ran before the release, and what did not.
--need adds what a run's line must hold (profile=full, apis=36). The commits are compared in the git repository of the current
folder; each is fetched from origin first unless --no-fetch is given.
"""
import argparse
import fnmatch
import os
import re
import subprocess
import sys

LIST = "tests/test-only-files.txt"
CASE_LIST = "tests/crashsafe/cs_list.cpp"
CASE_FOLDER = "tests/crashsafe/"
BEFORE = "packaging/android/system-test-before-release.txt"
SUITE_TARGETS = "tests/CMakeLists.txt"


def notes(text):
    """{key: value} of a line of notes "key=value key=value ..." (a value ends at the next space)."""
    out = {}
    for word in (text or "").split():
        if "=" in word:
            k, v = word.split("=", 1)
            out.setdefault(k, v)
    return out


def names(value):
    return [n for n in (value or "").split(",") if n]


def parse_list(text):
    """[(pattern, what runs again)] of tests/test-only-files.txt; the second part is a list of words ([] for "-")."""
    out = []
    for line in text.splitlines():
        f = line.split("#", 1)[0].split()
        if f:
            out.append((f[0], [w for w in f[1:] if w != "-"]))
    return out


def rule_of(path, rules):
    """What runs again when a test's file changes (a list), or None when the file belongs to the software. The last fitting
    line counts; a line "!pattern" takes files out again."""
    found = None
    for pattern, again in rules:
        out = pattern.startswith("!")
        p = pattern[1:] if out else pattern
        if path.startswith(p) if p.endswith("/") else fnmatch.fnmatchcase(path, p):
            found = None if out else again
    return found


def suite_name(target):
    """The runner's name of a test program: qb_v0403_tests is v0403, qb_tests stays qb_tests."""
    return "qb_tests" if target == "qb_tests" else re.sub(r"^qb_(\w+)_tests$", r"\1", target)


def parse_before(text):
    """packaging/android/system-test-before-release.txt -> (the version it is for, [(its cases, what of the version they test)])."""
    version, groups = "", []
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if line.startswith("version:"):
            version = line[len("version:"):].strip()
        elif line:
            cases, _, why = line.partition("|")
            groups.append((cases.split(), why.strip()))
    return version, groups


class Source:
    """The commits, in the git repository of the current folder."""

    def __init__(self, fetch=True):
        self.fetch = fetch
        self.ids = {}

    def git(self, *args):
        r = subprocess.run(["git", *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
        return r.stdout if r.returncode == 0 else None

    def commit(self, sha):
        """The commit's full id, "" when it is not known."""
        if sha not in self.ids:
            known = ""
            if sha == "HEAD" or re.fullmatch(r"[0-9a-f]{7,40}", sha or ""):
                if self.fetch and sha != "HEAD":
                    self.git("fetch", "-q", "--depth=1", "origin", sha)
                known = (self.git("rev-parse", "--verify", "-q", sha + "^{commit}") or "").strip()
            self.ids[sha] = known
        return self.ids[sha]

    def show(self, sha, path):
        return self.git("show", f"{sha}:{path}") or ""

    def files(self, old, new):
        return [f for f in (self.git("diff", "--name-only", "--no-renames", "-z", old, new) or "").split("\0") if f]

    def lines(self, old, new, path):
        """[(line number in the new file, the changed text)]; a removed line stands at the line it was in front of."""
        out, at = [], 0
        for line in (self.git("diff", "-U0", "--no-renames", old, new, "--", path) or "").splitlines():
            m = re.match(r"@@ -\S+ \+(\d+)(?:,(\d+))? @@", line)
            if m:
                at = int(m.group(1)) + (1 if m.group(2) == "0" else 0)
            elif at and line.startswith("+"):
                out.append((at, line[1:]))
                at += 1
            elif at and line.startswith("-"):
                out.append((at, line[1:]))
        return out

    # ---- the software
    def software_changes(self, old, new):
        """The changed files that belong to the software; None when a commit is not known."""
        a, b = self.commit(old), self.commit(new)
        if not a or not b:
            return None
        if a == b:
            return []
        now = self.show(b, LIST)
        then = self.show(a, LIST)
        lists = [parse_list(t) for t in (now, then) if t] or [[]]
        return [f for f in self.files(a, b) if any(rule_of(f, rules) is None for rules in lists)]

    # ---- the tests that changed
    def corrected(self, old, new, kind, ran):
        """(the tests whose own text changed between the commits, the shared test files that changed)"""
        a, b = self.commit(old), self.commit(new)
        if a == b:
            return [], []
        rules = parse_list(self.show(b, LIST))
        tests, shared = [], []
        for path in self.files(a, b):
            again = rule_of(path, rules)
            if not again:
                continue
            found, common = [], False
            if again != ["own"]:
                found = again if kind == "suites" else []
            elif path.startswith(CASE_FOLDER):
                if kind == "system":
                    found, common = self.changed_cases(a, b, path)
            elif kind == "suites":
                found, common = self.changed_suites(a, b, path)
            if common:
                shared.append(path)
            # a test this system never runs (it was there, and the complete run did not run it) is not asked for
            tests += [t for t in found if not (ran and t not in ran and self.existed(a, t, kind))]
        return list(dict.fromkeys(tests)), shared

    def existed(self, sha, test, kind):
        if kind == "system":
            return test in self.case_functions(sha)
        target = "qb_tests" if test == "qb_tests" else f"qb_{test}_tests"
        return re.search(r"\b%s\b" % re.escape(target), self.show(sha, SUITE_TARGETS)) is not None

    def changed_suites(self, a, b, path):
        """(the suite a test file belongs to, whether it is a file of several suites, or of none that is known)"""
        text = self.show(b, SUITE_TARGETS)
        if path == SUITE_TARGETS:
            there = set(re.findall(r"add_executable\(\s*(qb_\w*tests)\b", text))
            changed = re.findall(r"\bqb_\w*tests\b", "\n".join(t for _, t in self.lines(a, b, path)))
            return [suite_name(t) for t in dict.fromkeys(changed) if t in there], False
        name = path[len("tests/"):] if path.startswith("tests/") else path
        users = []
        for target, sources in re.findall(r"add_executable\(\s*(qb_\w*tests)\b([^)]*)\)", text):
            if name in sources.split():
                users.append(suite_name(target))
        users = list(dict.fromkeys(users))
        return (users, False) if len(users) == 1 else ([], True)

    def case_functions(self, sha):
        """{case id: its function} of the system test's list."""
        found = re.findall(r'\{QStringLiteral\("([A-Z]+-[A-Za-z0-9]+)"\).*, (\w+), (?:true|false)\}', self.show(sha, CASE_LIST))
        return dict(found)

    def all_cases(self, sha):
        """{case id: its title} of the whole system test, with the ones the list makes by itself: every menu with a finger, a pen and a
        mouse (withHands), as many parts of each as kParts says."""
        text = self.show(sha, CASE_LIST)
        cases = dict(re.findall(r'^\s*\{QStringLiteral\("([A-Z]+-[A-Za-z0-9]+)"\), QStringLiteral\("((?:[^"\\]|\\.)*)"\)', text, re.M))
        parts = re.search(r"\bkParts = (\d+);", text)
        for tool, title in re.findall(r"\{QLatin1Char\('([A-Z])'\), QStringLiteral\(\"([^\"]*)\"\)\}", text) if parts else []:
            for n in range(1, int(parts.group(1)) + 1):
                cases[f"A-{tool}{n:02d}"] = f"{title}, part {n} of {parts.group(1)}"
        return {i: title.replace('\\"', '"') for i, title in cases.items()}

    def changed_cases(self, a, b, path):
        """(the cases whose own text changed, whether text of several cases changed too). A case's own text: its line of the list,
        its function, and a helper of the same file that no other case uses."""
        listed = self.case_functions(b)
        starts = set(listed.values())
        changed = self.lines(a, b, path)
        if path == CASE_LIST:
            ids = re.findall(r'\{QStringLiteral\("([A-Z]+-[A-Za-z0-9]+)"\)', "\n".join(t for _, t in changed))
            return [i for i in dict.fromkeys(ids) if i in listed], False
        # the functions of the file: a head at the left edge, the closing brace at the left edge -> [first line, last, name, text]
        functions, head = [], None
        for n, line in enumerate(self.show(b, path).splitlines(), 1):
            if head:
                head[3] += "\n" + line
            elif re.match(r"[A-Za-z_]", line) and "(" in line and not line.rstrip().endswith(";"):
                head = [n, n, re.search(r"(\w+)\s*\(", line + " _(").group(1), line]
            if head and (line.startswith("}") or (head[0] == n and line.rstrip().endswith("}"))):
                head[1] = n
                functions.append(head)
                head = None
        # the functions with a changed line ("": a line outside of every function; empty lines and comments do not count)
        hit = set()
        for n, text in changed:
            if re.sub(r"//.*", "", text).strip():
                hit |= {f[2] for f in functions if f[0] <= n <= f[1]} or {""}
        own, common = set(), "" in hit
        for name in hit - {""}:
            users = {name}
            while True:   # up from a helper to the cases that use it
                helpers = users - starts
                more = {f[2] for f in functions if f[2] not in users
                        and any(re.search(r"\b%s\s*\(" % re.escape(h), f[3]) for h in helpers)}
                if not more:
                    break
                users |= more
            if len(users & starts) == 1:
                own |= users & starts
            else:
                common = True
        return [i for i, function in listed.items() if function in own], common


def lacking(n, kind, needs, extra=()):
    """What a run's line does not hold of what it must hold; None when it holds everything."""
    return next((need for need in ["status=done", "kind=" + kind, *extra, *needs] if n.get(need.split("=", 1)[0]) != need.split("=", 1)[1]), None)


def named(n):
    """The failed tests of a run by name; none when one of them is not known by its name."""
    failed = names(n.get("failedcases")) if n["failed"] != "0" else []
    return [] if any(f.startswith("missing-") for f in failed) else failed


def later(a, b):   # by the runs' numbers, which grow; a run without a number counts as later
    x, y = a.get("run", ""), b.get("run", "")
    return not (x.isdigit() and y.isdigit()) or int(x) > int(y)


def passes(reruns_text, needed, full, kind, needs, src, head):
    """{test: the run of named tests it passed in, "" when its newest run failed} of the needed tests, on the same software and with the
    test as it is now. full: the complete run (its notes) whose failures are asked for, or None."""
    good = {}
    for line in reruns_text.splitlines():
        r = notes(line)
        if not r or lacking(r, kind, needs) or not r.get("failed", "").isdigit():
            continue
        bad = named(r)
        if r["failed"] != "0" and not bad:
            continue
        mine = set(names(r.get("cases"))) & set(needed)
        if not mine or src.software_changes(r.get("sha", ""), head) != []:
            continue
        since, _ = src.corrected(r["sha"], head, kind, set())
        if full and not later(r, full):   # a pass from before the complete run does not undo a failure in it, unless the test was another
            mine -= set(named(full)) - set(src.corrected(full["sha"], r["sha"], kind, set())[0])
        for t in mine:
            if t in bad:
                good[t] = ""
            elif t not in since:
                good[t] = r.get("run", "?")
    return good


def judge(full_text, reruns_text, kind, needs, src, head="HEAD", running=""):
    """-> (state, names, the sentence): "passed" with the runs that vouch for the source, "open" with the tests that still have to
    run, or "all" with none."""
    why, full = "", None
    lines = [line for line in full_text.splitlines() if line.strip()]
    for sha in running.split():
        lines.append(" ".join(["sha=" + sha, "status=done", "kind=" + kind, "all=yes", "failed=0", "run=still-going"] + needs))
    for line in reversed(lines):
        n = notes(line)
        run, reason = n.get("run", "?"), ""
        missing = lacking(n, kind, needs, ["all=yes"])
        software = None if missing else src.software_changes(n.get("sha", ""), head)
        if missing:
            reason = f'the full {kind} run {run} lacks "{missing}": {line.strip()}'
        elif software is None:
            reason = f"the full {kind} run {run} names no commit that is known here ({n.get('sha', 'none')})"
        elif software:
            more = f" and {len(software) - 5} more" if len(software) > 5 else ""
            reason = f"the software changed since the full {kind} run {run} of {n['sha'][:12]}: {', '.join(software[:5])}{more}"
        elif not n.get("failed", "").isdigit():
            reason = f"the full {kind} run {run} names no number of failures"
        elif n["failed"] != "0" and not named(n):
            reason = f"the full {kind} run {run} had failures that it does not name, it must run again ({n.get('failedcases') or 'none named'})"
        if not reason:
            full = n
            break
        why = why or reason
    if full is None:
        return "all", [], why or f"no full {kind} run is on record (FULL)"

    corrected, shared = src.corrected(full["sha"], head, kind, set(names(full.get("ran"))))
    needed = list(dict.fromkeys(named(full) + corrected))
    good = passes(reruns_text, needed, full, kind, needs, src, head)
    left = [t for t in needed if not good.get(t)]
    run, sha = full.get("run", "?").replace("still-going", "that is still going"), full["sha"][:12]
    if left:
        fixed = [t for t in left if t in corrected]
        return "open", left, (f"since the full {kind} run {run} of {sha} the software is unchanged; still to run alone: {' '.join(left)}"
                              + (f" (corrected: {' '.join(fixed)})" if fixed else ""))
    text = f"the full {kind} run {run} passed on {sha} (the same software)"
    if needed:
        text += (f" except {' '.join(needed)}, which passed again alone, as they are now, on the same software (run "
                 + ", ".join(dict.fromkeys(good[t] for t in needed)) + ")")
    if shared:
        text += f"; changed test files of several tests, for the next full run: {', '.join(shared)}"
    return "passed", [run] + [good[t] for t in needed], text


def judge_before(before_text, version, full_text, reruns_text, needs, src, head="HEAD"):
    """The system test when the complete one runs after the release (--before) -> (state, names, the sentence, the cases that passed):
    "passed" and "open" as judge() says them; "no" when the file does not speak for this version or this software."""
    kind = "system"
    meant, groups = parse_before(before_text)
    if not version or meant != version:
        return "no", [], f"{BEFORE} is for version {meant or '(none)'}, this is {version or '(no version given)'}: the complete system test has to run", []
    every = src.all_cases(src.commit(head))
    wanted = list(dict.fromkeys(c for cases, _ in groups for c in cases))
    unknown = [c for c in wanted if c not in every]
    if unknown or not wanted:
        return "no", [], f"{BEFORE} names {'cases that are not there: ' + ' '.join(unknown) if unknown else 'no case'}", []
    # a complete run of this very software that found faults is not passed over: what it names has to pass
    fulls = [n for n in map(notes, full_text.splitlines()) if n and not lacking(n, kind, needs, ["all=yes"])]
    here = next((n for n in reversed(fulls) if src.software_changes(n.get("sha", ""), head) == []), None)
    if here and here.get("failed") != "0" and not named(here):
        return "no", [], f"the full system run {here.get('run', '?')} of this software had failures that it does not name: it must run again", []
    failed = named(here) if here else []
    for r in map(notes, reruns_text.splitlines()):
        if r and not lacking(r, kind, needs) and r.get("failed", "0") != "0" and src.software_changes(r.get("sha", ""), head) == []:
            failed += named(r)
    # what is new in the test itself belongs to the changes of this version
    last = next((n for n in reversed(fulls) if src.commit(n.get("sha", ""))), None)
    changed = src.corrected(last["sha"], head, kind, set(names(last.get("ran"))))[0] if last else []
    needed = list(dict.fromkeys(wanted + [c for c in failed + changed if c in every]))
    good = passes(reruns_text, needed, here, kind, needs, src, head)
    left = [c for c in needed if not good.get(c)]
    if left:
        more = [c for c in left if c not in wanted]
        return "open", left, (f"before the release of {version} still to run: {' '.join(left)}"
                              + (f" (not in the file, but changed or failed: {' '.join(more)})" if more else "")), []
    runs = list(dict.fromkeys(good[c] for c in needed))
    return "passed", runs, (f"SHORTER SYSTEM TEST for {version}: {len(needed)} of {len(every)} cases ran on this software and passed (run "
                            f"{', '.join(runs)}); {len(every) - len(needed)} did not run; the complete system test has to run after the release"), needed


def missed_goals(reruns_text, full_text, runs):
    """The cases of the runs that vouch for the source which kept every limit and missed a speed goal ("slow=" of a run's line)."""
    lines = [notes(line) for line in (full_text + "\n" + reruns_text).splitlines()]
    return list(dict.fromkeys(c for n in lines if n and n.get("run") in runs for c in names(n.get("slow"))))


def tested_text(kind, count, every, ran, slow):
    """The paragraph for the release's page (--notes): what ran before the release, and what did not."""
    out = []
    if kind == "suites":
        out.append(f"- **Test groups:** all {count} ran on emulated Android 16 tablets and passed.")
    elif len(ran) == len(every):
        out.append(f"- **System test:** complete, all {len(every)} cases ran on emulated Android 16 tablets and passed.")
    else:
        rest = [c for c in every if c not in ran]
        out.append(f"- **System test, a shorter one before this release:** {len(ran)} of {len(every)} cases ran on emulated Android 16 tablets and passed, "
                   f"those that test what this version changed. **{len(rest)} cases did not run on this version before it was published.** The complete "
                   "system test runs after the release; a fault that it finds is repaired in the next version.")
        for title, cases in ((f"The {len(ran)} cases that ran", [c for c in every if c in ran]), (f"The {len(rest)} cases that did not run", rest)):
            hands = [c for c in cases if re.fullmatch(r"A-[TPX]\d\d", c)]
            out += ["", f"  <details><summary>{title}</summary>", ""]
            out += [f"  - {c}: {every[c]}" for c in cases if c not in hands]
            if hands:
                out.append(f"  - {', '.join(hands)}: every menu and what it opens, with a finger (T), a pen (P), and a mouse (X); each number is one part of 24")
            out += ["", "  </details>"]
    if slow:
        out.append(f"- **Speed:** every limit was kept; a speed goal was missed in {', '.join(slow)}.")
    return "\n".join(out) + "\n"


def read(path):
    if not path or not os.path.isfile(path):
        return ""
    with open(path, encoding="utf-8") as fh:
        return fh.read()


def main(argv):
    ap = argparse.ArgumentParser(description="The gate of the test runs: a full run only when the software changed.")
    ap.add_argument("--full", default="")
    ap.add_argument("--reruns", default="")
    ap.add_argument("--kind", choices=("suites", "system"))
    ap.add_argument("--need", action="append", default=[])
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--running", default="")
    ap.add_argument("--before", default="", metavar="FILE")
    ap.add_argument("--version", default="")
    ap.add_argument("--notes", default="", metavar="FILE")
    ap.add_argument("--runs", action="store_true")
    ap.add_argument("--same-software", default="", metavar="SHA")
    ap.add_argument("--no-fetch", action="store_true")
    a = ap.parse_args(argv)
    src = Source(fetch=not a.no_fetch)
    if a.same_software:
        changed = src.software_changes(a.same_software, "HEAD")
        if changed == []:
            print(f"{a.same_software} holds the same software as this source")
            return 0
        print("not the same software: " + (", ".join(changed[:10]) if changed else f"{a.same_software} is not known here"))
        return 1
    if not a.kind or not a.full:
        ap.error("--kind and --full are needed")
    if any("=" not in n for n in a.need):
        ap.error("--need takes key=value")
    if a.before and a.kind != "system":
        ap.error("--before is for the system test")
    full, reruns = read(a.full), read(a.reruns)
    state, found, why = judge(full, reruns, a.kind, a.need, src, running=a.running if a.plan else "")
    ran = None   # the cases that ran, when they were not all
    if a.before and state != "passed":
        shorter = judge_before(read(a.before), a.version, full, reruns, a.need, src)
        if shorter[0] == "no":
            why += "; " + shorter[2]
        else:
            state, found, why, ran = shorter
    if a.plan:
        print(why, file=sys.stderr)
        print({"passed": "none", "all": "all"}.get(state) or " ".join(found))
        return 0
    if state == "passed":
        if a.notes:
            every = src.all_cases(src.commit("HEAD")) if a.kind == "system" else {}
            count = next((len(names(n.get("ran"))) for n in map(notes, full.splitlines()) if n and n.get("run") == found[0]), 0)
            with open(a.notes, "a", encoding="utf-8") as fh:
                fh.write(tested_text(a.kind, count, every, list(every) if ran is None else ran, missed_goals(reruns, full, found)))
        print("\n".join(dict.fromkeys(found)) if a.runs else why)
        return 0
    print("::error title=Not tested::" + why)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
