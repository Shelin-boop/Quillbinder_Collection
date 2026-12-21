#!/usr/bin/env python3
"""The gate of the Android release (Android 0.109.1, items 386 and 403): did the suites, or the system test, pass on the
source of this commit?

The test workflow (.github/workflows/android-system-test.yml) keeps its raw output on a branch "ci/<name>" (tools/ci-branch.sh):
android-suites for the suites, android-st for the system test. A run of every suite or case writes the file FULL there (its
notes: "sha=... status=done kind=... profile=... all=yes apis=... failed=<n> failedcases=<ids, by commas> run=..."); a run of
named cases afterwards keeps that file and adds one line to RERUNS ("sha=... status=done kind=... cases=<ids> failed=<n> ...").
There are no untested releases (item 403: the release workflow's "untested" input is gone), and a full run is not repeated for a
few cases that failed (the user, 2026-12-21, for Android 0.109.0 rc2: "only the failing cases, no full reruns"): the gate passes
when the full run passed, or when each case it names as failed passed afterwards in a run of named cases, on a commit with the
same source tree (a merge of the tested branch has it). A run whose tablets did not all report (missing-tablets) or that names no
failed case can not be made good that way.

    tools/release-gate.py --full <FULL> [--reruns <RERUNS>] --kind suites|system [--need key=value]... [--no-fetch]

--need adds what the full run's notes must hold besides status=done, kind=<kind> and all=yes (profile=full, apis=36); a run of
named cases must hold them too. The commits are compared by their trees in the git repository of the current folder (the
release's checkout); each tested commit is fetched from origin first unless --no-fetch is given.
Exit code 0: passed (one line says how); 1: not passed (a line "::error title=Not tested::..." says why); 2: wrong use.
"""
import argparse
import os
import subprocess
import sys


def notes(text):
    """{key: value} of a line of notes "key=value key=value ..." (a value ends at the next space)."""
    out = {}
    for word in (text or "").split():
        if "=" in word:
            k, v = word.split("=", 1)
            out.setdefault(k, v)
    return out


def tree(sha, fetch=True):
    """The tree of a commit ("" when it is not known)."""
    if sha != "HEAD" and (not sha or not all(c in "0123456789abcdef" for c in sha)):
        return ""
    if fetch and sha != "HEAD":
        subprocess.run(["git", "fetch", "-q", "--depth=1", "origin", sha], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    r = subprocess.run(["git", "rev-parse", "--verify", "-q", sha + "^{tree}"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def read(path):
    if not path or not os.path.isfile(path):
        return ""
    with open(path, encoding="utf-8") as fh:
        return fh.read()


def gate(full_text, reruns_text, kind, needs, head_tree, tree_of):
    """(passed, the sentence) for the files' texts; tree_of(sha) gives a commit's tree."""
    full = notes(full_text.strip().splitlines()[0] if full_text.strip() else "")
    if not full:
        return False, "no full %s run is on record (FULL)" % kind
    for need in ["status=done", "kind=" + kind, "all=yes"] + needs:
        k, v = need.split("=", 1)
        if full.get(k) != v:
            return False, "the full %s run (run %s) lacks \"%s\": %s" % (kind, full.get("run", "?"), need, full_text.strip())
    if not head_tree or tree_of(full.get("sha", "")) != head_tree:
        return False, "the full %s run tested %s, whose source is not this commit's" % (kind, full.get("sha", "no commit"))
    try:
        failed = int(full.get("failed", ""))
    except ValueError:
        return False, "the full %s run names no number of failures" % kind
    if failed == 0:
        return True, "the full %s run %s passed on %s (the same source)" % (kind, full.get("run", "?"), full.get("sha"))
    cases = [c for c in full.get("failedcases", "").split(",") if c]
    if not cases:
        return False, "the full %s run had %d failure(s) and names no failed case to run again" % (kind, failed)
    if any(c.startswith("missing-tablets") for c in cases):
        return False, "the full %s run lacks tablets (%s): it must run again" % (kind, ",".join(cases))
    covered, runs = set(), []
    for line in reruns_text.splitlines():
        r = notes(line)
        if not r or r.get("status") != "done" or r.get("kind") != kind or r.get("failed") != "0":
            continue
        if any(r.get(n.split("=", 1)[0]) != n.split("=", 1)[1] for n in needs):
            continue
        if tree_of(r.get("sha", "")) != head_tree:
            continue
        mine = [c for c in r.get("cases", "").split(",") if c]
        if set(mine) & set(cases):
            covered.update(mine)
            runs.append(r.get("run", "?"))
    missing = [c for c in cases if c not in covered]
    if missing:
        return False, ("the full %s run's failed case(s) %s did not pass again alone on this source (run them with the input "
                       "\"cases\")" % (kind, " ".join(missing)))
    return True, ("the full %s run %s passed on %s except %s, which passed again alone on the same source (run %s)"
                  % (kind, full.get("run", "?"), full.get("sha"), " ".join(cases), ", ".join(runs)))


def main(argv):
    ap = argparse.ArgumentParser(description="The Android release's gate of the test runs (items 386 and 403).")
    ap.add_argument("--full", required=True)
    ap.add_argument("--reruns", default="")
    ap.add_argument("--kind", required=True, choices=("suites", "system"))
    ap.add_argument("--need", action="append", default=[])
    ap.add_argument("--no-fetch", action="store_true")
    a = ap.parse_args(argv)
    if any("=" not in n for n in a.need):
        ap.error("--need takes key=value")
    head = tree("HEAD", fetch=False)
    ok, why = gate(read(a.full), read(a.reruns), a.kind, a.need, head, lambda sha: tree(sha, fetch=not a.no_fetch))
    if ok:
        print(why)
        return 0
    print("::error title=Not tested::" + why)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
