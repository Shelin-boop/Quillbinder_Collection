"""Locate failed assertions without printing diagnostic text or paths from logs."""
import hashlib
import runpy
from collections import Counter
from pathlib import Path
import re
import sys
import zipfile

root = Path(sys.argv[1])
sources = [(p.name, p.read_text(encoding="utf-8").splitlines())
           for p in Path("tests").glob("*.cpp")]
summary = (root / "tests-run.log").read_text(errors="replace", encoding="utf-8")
rows = re.findall(r"^([\w-]+) rc=([\d-]+)(.*)$", summary, re.M)
archive = zipfile.ZipFile(root / "test-output.zip")
checked = 0
pass_total = skip_total = 0
missing = []
unclean = []
required_checks = {
    "m6": ("dragging with the mouse from the binder to the header bar loads the document",),
    "v020": ("dragging Brookmere onto the folder in the list moves it there",),
    "v0100f": ("total RAM agrees with Windows physical page counts",),
    "v0102a": ("locked handwriting files are retained",),
    "v0990e": ("decrypts what Quillbinder encrypted to GnuPG's key", "Quillbinder decrypts GnuPG's file to GnuPG's own key"),
    "v0990k": ("a v4 Curve25519 key made by gpg is taken as my key", "an RSA key is refused with a sentence"),
}
for suite, rc, row in rows:
    if suite + ".txt" not in archive.namelist():
        print("MISSING suite log", suite, "rc", rc)
        missing.append(suite)
        continue
    lines = archive.read(suite + ".txt").decode("utf-8", "replace").splitlines()
    if suite in {"m6", "v020"}:
        for line in lines:
            if line.strip() == "Drag native input failed":
                print("DRAG", suite, "native input failed")
            match = re.search(r"Drag preconditions: active/source/target/scale((?: (?:true|false)){4})\s*$", line)
            if match:
                print("DRAG", suite, "active/source/target/scale", match[1].strip())
    passed = [line for line in lines if line.startswith("PASS")]
    pass_total += len(passed)
    skips = sum(line.lstrip().startswith("SKIP") or "SKIPPED" in line for line in lines)
    skip_total += skips
    if skips:
        print("SKIP_MARKERS", suite, skips)
    declared = re.search(r"\bpass=(\d+)\b", row)
    failures = [(i, s[4:].strip()) for i, s in enumerate(lines, 1) if s.startswith("FAIL")]
    summaries = [m[1] for line in lines for m in re.finditer(r"(\d+) failure\(s\)", line)]
    if (archive.namelist().count(suite + ".txt") != 1 or not declared
            or int(declared[1]) != len(passed) or not passed or summaries[-1:] != [str(len(failures))]):
        print("Invalid or incomplete archive evidence", suite)
        unclean.append(suite)
    if suite in required_checks:
        if (any(line.lstrip().startswith("SKIP") for line in lines)
                or any(sum(label in line for line in passed) != 1 for label in required_checks[suite])):
            unclean.append(suite)
            print("Missing, skipped or duplicate Windows checks", suite)
        else:
            print("Verified Windows checks", suite, len(required_checks[suite]))
    if suite == "v0108b":
        for line in lines:
            timing = re.search(r"COMBINED docs=150 words=134250 cold_ms=[0-9]+ warm_ms=[0-9]+", line)
            if timing:
                print(timing.group())
    count = re.search(r"fail=(\d+)", row)
    if not count or int(count[1]) != len(failures):
        sys.exit("Failure count mismatch in " + suite)
    checked += len(failures)
    if rc == "0" and not failures and " 0 failure(s)" in row and "pass=0 " not in row:
        continue
    if suite not in unclean:
        unclean.append(suite)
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
        if not hits:
            words = set(re.findall(r"[a-z]{4,}", message.lower()))
            for name, source in sources:
                if suite not in name:
                    continue
                for i, line in enumerate(source, 1):
                    score = len(words.intersection(re.findall(r"[a-z]{4,}", line.lower())))
                    if score:
                        hits.append((score, name, i))
        print("CHECK", suite, number, hashlib.sha256(message.encode()).hexdigest()[:12],
              sorted(hits, reverse=True)[:3])
print("TOTAL", len(rows), checked)
print("ARCHIVED_PASS", pass_total, "SKIP_MARKERS", skip_total)
inventory = runpy.run_path(str(Path(__file__).with_name("windows-readiness.py")))["suites"]()
targets = inventory["required"] + inventory["exploratory"]
known = {t if t == "qb_tests" else t.removeprefix("qb_").removesuffix("_tests") for t in targets}
selection = sys.argv[2] if len(sys.argv) > 2 else ""
expected = [s for s in selection.replace(",", " ").split() if s not in {"layout", "setup"}] if selection else sorted(known)
if len(known) != len(targets) or not set(expected) <= known or len(set(expected)) != len(expected):
    sys.exit("Invalid or duplicate suite selection")
if Counter(suite for suite, _, _ in rows) != Counter(expected):
    sys.exit("Regression suite inventory mismatch")
if missing:
    sys.exit("Missing suite evidence: " + ", ".join(missing))
if unclean:
    sys.exit("Unclean regression suites: " + ", ".join(unclean))
