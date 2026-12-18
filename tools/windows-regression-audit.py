"""Locate failed assertions without printing diagnostic text or paths from logs."""
import hashlib
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
sources = [(p.name, p.read_text(encoding="utf-8").splitlines())
           for p in Path("tests").glob("*.cpp")]
summary = (root / "tests-run.log").read_text(errors="replace", encoding="utf-8")
rows = re.findall(r"^([\w-]+) rc=([\d-]+)(.*)$", summary, re.M)
for suite, rc, row in rows:
    file = root / "tests" / (suite + ".txt")
    lines = file.read_text(errors="replace", encoding="utf-8").splitlines() if file.exists() else []
    failures = [(i, s[4:].strip()) for i, s in enumerate(lines, 1) if s.startswith("FAIL")]
    if rc == "0" and not failures and " 0 failure(s)" in row and "pass=0 " not in row:
        continue
    print("SUITE", suite, rc, len(failures), "explore" if "(explore)" in row else "required")
    for number, message in failures:
        # Match static test labels even if the diagnostic appends actual values.
        hits = []
        for name, source in sources:
            if suite not in name and suite != "qb_tests":
                continue
            for i, line in enumerate(source, 1):
                for label in re.findall(r'"([^"]{8,})"', line):
                    if label in message or (message and message in label):
                        hits.append((len(label), name, i))
        print("CHECK", suite, number, hashlib.sha256(message.encode()).hexdigest()[:12],
              sorted(hits, reverse=True)[:3])
print("TOTAL", len(rows))
if len(rows) != 138:
    sys.exit(1)
