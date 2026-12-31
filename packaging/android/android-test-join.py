#!/usr/bin/env python3
"""Joins what the tablets of one run of the Android tests left (android-system-test.yml, job "finish"; 2026-12-23).

  python3 -I packaging/android/android-test-join.py <folder> --tablets <n> [--versions <n>]

<folder> holds each tablet's summary, "<run>-<n>-st-summary.txt" (packaging/android/android-tests.sh, android-system-test.sh).
Prints one line each, for the run's record that tools/release-gate.py reads:

  failed=<n>          the suites or cases that did not pass, those that never ran, and the tablets that left nothing
  failedcases=<ids>   their names by commas: the failed ones, and those of the run's list ("list=" of a summary) that no tablet
                      came to; "missing-tablets:<n>" when they are not known by name (no tablet left the list, or the run had
                      several Android versions), and the whole run must be made again
  ran=<ids>           the suites or cases that came to an end
  slow=<ids>          the cases that kept every limit and missed a speed goal (a line "GOAL" of a summary); they are no failures
  ended=<n>           how many the tablets counted
  tablets=<n>         the tablets that left a summary
  known=yes|no        whether the run's list is known, so that every test that did not pass has its name here
"""
import argparse
import glob
import os
import re
import sys

SUITE = re.compile(r"^(\w+) rc=(\S+) pass=\d+ fail=(\d+) time=\S+ (.*)$")
CASE = re.compile(r"^(clean|SKIP|FAILED|HUNG|ENDED EARLY|LEFT)  ([A-Z]+-[A-Za-z0-9]+)(@\S+)?  ")

GOAL = re.compile(r"^GOAL  ([A-Z]+-[A-Za-z0-9]+)(@\S+)?  ")


def join(texts, tablets, versions=1):
    failed, ran, slow, ended, count, every = [], [], [], 0, 0, []
    for text in texts:
        bad = []
        for line in text.splitlines():
            m = SUITE.match(line)
            if m:
                ran.append(m[1])
                if m[2] != "0" or m[3] != "0" or not m[4].startswith("0 failure(s)"):
                    bad.append(m[1])
            m = CASE.match(line)
            if m:
                if m[1] != "LEFT":
                    ran.append(m[2])
                if m[1] not in ("clean", "SKIP"):
                    bad.append(m[2])
            m = GOAL.match(line)
            if m:
                slow.append(m[1])
            if line.startswith("list=") and not every:
                every = [i for i in line[5:].split(",") if i]
        end = re.findall(r"^ended=(\d+)$", text, re.M)
        ended += int(end[-1]) if end else 0
        said = re.findall(r"^failed=(\d+)$", text, re.M)
        # (a tablet whose summary stops before its end counts as one failure, whatever its lines say)
        count += max(int(said[-1]) if said else 1, len(dict.fromkeys(bad)))
        failed += bad
    lost = max(0, tablets - len(texts))
    count += lost
    known = every and versions == 1
    failed += [i for i in every if i not in ran] if known else []
    ran, failed = list(dict.fromkeys(ran)), list(dict.fromkeys(failed))
    count = max(count, len(failed), 0 if texts else 1)
    if known and not failed:   # every test of the list has its line, and each says that it passed
        count = 0
    if not known and lost:
        failed.append(f"missing-tablets:{lost}")
    return {"failed": count, "failedcases": ",".join(failed), "ran": ",".join(ran), "slow": ",".join(dict.fromkeys(slow)), "ended": ended, "tablets": len(texts),
            "known": "yes" if known else "no"}


def main(argv):
    ap = argparse.ArgumentParser(description="Joins the summaries of one run's tablets.")
    ap.add_argument("folder")
    ap.add_argument("--tablets", type=int, required=True)
    ap.add_argument("--versions", type=int, default=1)
    a = ap.parse_args(argv)
    texts = []
    for path in sorted(glob.glob(os.path.join(a.folder, "*-st-summary.txt"))):
        with open(path, encoding="utf-8", errors="replace") as fh:
            texts.append(fh.read())
    for key, value in join(texts, a.tablets, a.versions).items():
        print(f"{key}={value}")


if __name__ == "__main__":
    main(sys.argv[1:])
