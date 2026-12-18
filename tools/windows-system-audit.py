"""Reconcile native Windows shard artifacts. Emit only case IDs, codes and line numbers."""
from collections import Counter
from pathlib import Path
import json
import re
import runpy
import sys

planner = runpy.run_path(str(Path(__file__).with_name("system-test-shard.py")))
registry = Path("tests/crashsafe/cs_list.cpp")
pattern = r'\{QStringLiteral\("([A-Z]-[A-Z]*\d+e?)"\), QStringLiteral\(".*?"\), (\d+), (\d+),'
cases = [(cid, int(q), int(f)) for cid, q, f in re.findall(pattern, registry.read_text(encoding="utf-8"))]
expected = [c[0] for c in cases]
parts, loads = planner["split"](cases, "full", 12)
assert len(expected) == len(set(expected)) == registry.read_text(encoding="utf-8").count('{QStringLiteral("')
assert Counter(sum(parts, [])) == Counter(expected)
assert any("S-W14" in p and "U-17" in p and p.index("S-W14") < p.index("U-17") for p in parts)


def read(path):
    return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""


def classify(folder, cid):
    result = read(folder / "result.line")
    header = re.match(re.escape(cid) + r" rc=(\d+) verify=(\d+) pass=(\d+) fail=(\d+) ", result)
    issues = []
    if not header:
        issues.append("missing-result")
    else:
        rc, verify, passed, failed = map(int, header.groups())
        for stage, code in (("case", rc), ("verify", verify)):
            if code:
                issues.append(stage + ("-timeout" if code in (124, 137) else "-exit-") + str(code))
        if failed:
            issues.append("failed-" + str(failed))
    checks = 0
    for stage, end in (("case", cid), ("verify", "verify")):
        lines = read(folder / (stage + ".log")).splitlines()
        if lines.count("END " + end) != 1:
            issues.append(stage + "-incomplete")
        if "0 failure(s)" not in lines:
            issues.append(stage + "-no-clean-summary")
        for i, line in enumerate(lines, 1):
            if line.startswith("PASS"):
                checks += 1
            if re.match(r"^\s*(FAIL|SKIP|UNANSWERED)\b", line) or "is skipped)" in line:
                kind = "skip" if "is skipped)" in line else line.split()[0].lower()
                issues.append(f"{stage}-{kind}@{i}")
    if not checks:
        issues.append("no-checks")
    if not read(folder / "facts.json").strip():
        issues.append("missing-facts")
    return issues


def audit(root):
    selected, actual = [], []
    bad = False
    messages = set()
    technical = set()
    for i, plan in enumerate(parts):
        shard = root / f"windows-system-results-{i}"
        ids = read(shard / "results/selected.txt").splitlines()
        listing = planner["parse"](read(shard / "results/cases.txt"))
        output = shard / "system-results"
        found = [p.parent.name for p in output.glob("*/result.line")]
        selected.extend(ids)
        actual.extend(found)
        valid = listing == cases and ids == plan and Counter(found) == Counter(plan)
        print("SHARD", i, len(ids), len(found), "exact" if valid else "mismatch")
        bad |= not valid
        for cid in plan:
            folder = output / cid
            issues = classify(folder, cid)
            # U-06 in a single process can only see its own shard. Repeat its
            # collection over every shard without disclosing any dialog text.
            for line in read(folder / "case.log").splitlines():
                match = re.match(r"^\s*(?:NOTE\s*)?\([A-Za-z]+[^)]*: [^)]*\) (.+)$", line)
                if match:
                    msg = match[1].strip()
                    messages.add((cid, msg))
                    if re.search(r"::|\bQ[A-Z][a-z]+[A-Z]|errno|error code|0x[0-9a-f]{4,}|nullptr|SIG[A-Z]+", msg):
                        technical.add(cid)
            try:
                facts = json.loads(read(folder / "facts.json") or "{}")
                for key, value in facts.items():
                    if "message" in key or "question" in key:
                        messages.add((cid, str(value)[:300]))
            except (ValueError, AttributeError):
                issues.append("invalid-facts")
            print("CASE", i, cid, ",".join(issues) or "clean")
            bad |= bool(issues)
    for label, rows in (("selection", selected), ("results", actual)):
        counts = Counter(rows)
        print(label, "missing", sorted(set(expected) - set(rows)), "duplicates",
              [cid for cid in expected if counts[cid] > 1], "unknown", len(set(rows) - set(expected)))
        bad |= counts != Counter(expected)
    print("U-06 cross-shard messages", len(messages), "technical language review", sorted(technical))
    return int(bad)


if __name__ == "__main__":
    sys.exit(audit(Path(sys.argv[1])))
