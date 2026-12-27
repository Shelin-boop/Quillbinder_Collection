#!/usr/bin/env python3
"""The release gate's reading of a full Windows system test (Windows 0.109.1, 2026-12-21).

The system test workflow (.github/workflows/windows-system-test.yml) stays red while a case says SKIP: the cases that need
something a GitHub runner does not have (another computer, a coordinated internet peer, the real models online, Linux's
released AppImage) skip there and count as failed (packaging/windows/win-run-crashsafe.sh). Linux's runner
(tools/run-crashsafe.sh) does not count a skip as a failure. This reads the campaign accounting of the workflow's job
"reconcile" (tools/windows-system-audit.py, artifact windows-campaign-accounting) and passes a run in which

  - every shard ran exactly its planned cases, and the selection and the results have no missing, duplicate or unknown case;
  - every case is clean, except the cases named in EXTERNAL, and each of those only skipped, with no other finding
    ("failed-1,case-skip@<line>": no FAIL, no timeout, no verification finding).

Any other finding, or a skip of any other case, fails the run. S-F11 and S-F13 can run on one Windows runner in a
development build that is started by hand with "two_windows", or whose commit message starts with [windows-coop] (its step
"Exercise Co-Op and takeover on one Windows runner"); the release gate does not require that run.

  tools/windows-system-verdict.py <campaign.txt>     prints the verdict; exit status 0 when the run passes
"""
import re
import sys

SHARDS = 12
EXTERNAL = {
    "S-F11": "Co-Op on two computers (on one runner in the development build)",
    "S-F12": "Live Sync over the internet with a coordinated peer",
    "S-F13": "takeover and reunion on two computers (on one runner in the development build)",
    "S-F14": "Live Sync online with the real parts",
    "S-F15": "Linux's released AppImage",
}
SKIP_ONLY = re.compile(r"^failed-1,case-skip@\d+$")


def accepted(cid, issues):
    """Whether a case's findings (tools/windows-system-audit.py) let the run pass: none, or the skip of a case in EXTERNAL."""
    return issues == "clean" or bool(cid in EXTERNAL and SKIP_ONLY.match(issues))


def verdict(text):
    """(passed, lines): lines say what was found."""
    problems, skipped, shards, cases, clean = [], [], set(), 0, 0
    totals = {}
    for raw in text.splitlines():
        parts = raw.split()
        if not parts:
            continue
        if parts[0] == "SHARD":
            if len(parts) != 5 or parts[4] != "exact":
                problems.append("shard not exact: " + raw.strip())
            else:
                shards.add(int(parts[1]))
        elif parts[0] == "CASE":
            if len(parts) != 4:
                problems.append("unreadable case line: " + raw.strip())
                continue
            cases += 1
            cid, issues = parts[2], parts[3]
            if issues == "clean":
                clean += 1
                continue
            if accepted(cid, issues):
                skipped.append(cid)
            else:
                problems.append("%s: %s" % (cid, issues))
        elif parts[0] in ("selection", "results"):
            m = re.match(r"^(selection|results) missing \[\] duplicates \[\] unknown 0$", raw.strip())
            totals[parts[0]] = bool(m)
            if not m:
                problems.append("%s incomplete: %s" % (parts[0], raw.strip()))
    if shards != set(range(SHARDS)):
        problems.append("shards with an exact plan: %s of %d" % (len(shards), SHARDS))
    for label in ("selection", "results"):
        if label not in totals:
            problems.append("no %s line" % label)
    if not cases:
        problems.append("no cases")
    lines = ["cases: %d, clean: %d, skipped outside the runner's reach: %d" % (cases, clean, len(skipped))]
    lines += ["skipped %s (%s)" % (cid, EXTERNAL[cid]) for cid in sorted(skipped)]
    lines += ["problem: " + p for p in problems]
    return not problems, lines


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__.strip().splitlines()[-1].strip())
    with open(argv[1], encoding="utf-8", errors="replace") as f:
        passed, lines = verdict(f.read())
    print("\n".join(lines))
    print("verdict: " + ("passed" if passed else "not passed"))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
