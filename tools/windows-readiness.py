#!/usr/bin/env python3
"""Read-only source comparison and static Windows test/resource inventory."""
import argparse
import collections
import json
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = "https://github.com/Shelin-boop/Quillbinder_Collection.git"
IMPORT_BASE = "18216578f092a197d4f65c881e2d075d1a483730"
SHA = re.compile(r"[0-9a-f]{40}\Z")
EXCLUDED = (".claude/", ".github/workflows/", "docs/dev-notes/",
            "packaging/linux/", "packaging/android/", "src/android/",
            "tests/android/", "resources/licenses-android/")
OWNED = {"CLAUDE.md", "PROJECT.md", "README.md", "SECURITY.md",
         "CONTRIBUTING.md", "CMakeLists.txt", "docs/building.md",
         "packaging/README.md", "QUALITY_AND_TESTING.md",
         "FUNCTIONAL_ACCEPTANCE.md", "MIGRATION.md"}
EXCLUDED_FILES = {"tools/publish-release.sh", "tools/test-release.sh",
                  "tools/run-all-tests.sh", "tools/run-system-test.sh",
                  "tools/run-two-computers.sh", "tools/run-kwin-case.sh",
                  "tools/keep-update-feed.sh", "tools/download-page.py"}

def git(path, *args):
    return subprocess.check_output(["git", "-C", str(path), *args])

def tree(path, revision):
    entries = {}
    for entry in git(path, "ls-tree", "-r", "-z", revision).split(b"\0"):
        if not entry:
            continue
        meta, name = entry.split(b"\t", 1)
        mode, kind, oid = meta.decode("ascii").split()
        entries[name.decode("utf-8")] = (mode, kind, oid)
    return entries

def classify(old, new, windows):
    result = []
    for path in sorted(old.keys() | new.keys()):
        before, after, local = old.get(path), new.get(path), windows.get(path)
        if before == after:
            continue
        change = "add" if before is None else "delete" if after is None else "modify"
        if path in EXCLUDED_FILES or path.startswith(EXCLUDED):
            category = "excluded-platform-or-legacy"
        elif path in OWNED or path.startswith("migration/"):
            category = "windows-owned-manual-review"
        elif local == after:
            category = "already-matches"
        elif local == before:
            category = "candidate-for-port-review"
        else:
            category = "diverged-manual-review"
        result.append(dict(path=path, change=change, category=category))
    return result

def compare(base, target):
    if not SHA.fullmatch(base) or not SHA.fullmatch(target):
        raise ValueError("Both upstream revisions must be full lowercase commit SHAs.")
    with tempfile.TemporaryDirectory(prefix="qb-linux-reference-") as tmp:
        git(tmp, "init", "--bare", "--quiet")
        for rev in dict.fromkeys((base, target)):
            git(tmp, "fetch", "--quiet", "--depth=1", "--no-tags", UPSTREAM, rev)
            if git(tmp, "rev-parse", "FETCH_HEAD").decode().strip() != rev:
                raise RuntimeError("Reference SHA mismatch")
        return classify(tree(tmp, base), tree(tmp, target), tree(ROOT, "HEAD"))

def suites():
    cmake = (ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
    runner = (ROOT / "packaging/windows/win-tests.sh").read_text(encoding="utf-8")
    declared = set(re.findall(r"^\s*add_executable\(\s*(qb_\w*tests)\b", cmake, re.M))
    groups = {}
    for name in ("SUITES", "EXPLORE"):
        matches = re.findall(r'^' + name + r'="([^"]*)"', runner, re.M)
        if len(matches) != 1:
            raise ValueError("Expected one static " + name + " assignment")
        groups[name] = matches[0].split()
    listed = groups["SUITES"] + groups["EXPLORE"]
    return dict(declared=sorted(declared), required=groups["SUITES"],
                exploratory=groups["EXPLORE"], unlisted=sorted(declared-set(listed)),
                unknown=sorted(set(listed)-declared),
                duplicates=sorted(k for k,v in collections.Counter(listed).items() if v>1))

def resources():
    missing = []
    count = 0
    for name in ("resources/resources-windows.qrc", "translations/translations.qrc"):
        qrc = ROOT / name
        for node in ET.parse(qrc).iter("file"):
            count += 1
            if not node.text:
                missing.append(name + ": empty file reference")
                continue
            path = (qrc.parent / node.text).resolve()
            if not path.is_relative_to(ROOT) or not path.is_file():
                missing.append(name + ": " + node.text)
    return dict(references=count, missing=missing)

def selftest():
    a, b = ("100644", "blob", "a"), ("100644", "blob", "b")
    old = {"src/x":a,"src/y":a,"src/z":a,"src/deleted":a,"CMakeLists.txt":a,
           "packaging/linux/x":a}
    new = {"src/x":b,"src/y":b,"src/z":b,"CMakeLists.txt":b,
           "packaging/linux/x":b,"src/new":b}
    local = {"src/x":a,"src/y":b,"src/z":("100644","blob","c"),"src/deleted":a,
             "CMakeLists.txt":a}
    actual = {r["path"]:(r["change"],r["category"]) for r in classify(old,new,local)}
    expected = {"src/x":("modify","candidate-for-port-review"),
                "src/y":("modify","already-matches"),
                "src/z":("modify","diverged-manual-review"),
                "src/deleted":("delete","candidate-for-port-review"),
                "src/new":("add","candidate-for-port-review"),
                "CMakeLists.txt":("modify","windows-owned-manual-review"),
                "packaging/linux/x":("modify","excluded-platform-or-legacy")}
    if actual != expected:
        raise AssertionError(actual)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--linux-sha", help="Exact Linux target revision; read-only fetch")
    parser.add_argument("--base", default=IMPORT_BASE, help="Last reviewed Linux revision")
    parser.add_argument("--output", type=Path, help="Optional JSON report path")
    args = parser.parse_args()
    selftest()
    s, r = suites(), resources()
    report = dict(windows_commit=git(ROOT,"rev-parse","HEAD").decode().strip(),
                  static_selftest="passed", suite_inventory=s, resources=r,
                  disclaimer="Static inventory only; no application functionality or test coverage is proven.")
    if args.linux_sha:
        delta = compare(args.base,args.linux_sha)
        report["linux_comparison"] = dict(base=args.base,target=args.linux_sha,
            categories=dict(collections.Counter(x["category"] for x in delta)), changes=delta)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n", encoding="utf-8")
    print(f"Declared test executables: {len(s['declared'])}; regular: {len(s['required'])}; exploratory: {len(s['exploratory'])}")
    print("Unlisted (review applicability):", ", ".join(s["unlisted"]))
    print(f"Resource references checked: {r['references']}; missing: {len(r['missing'])}")
    if args.linux_sha:
        print("Linux delta:", report["linux_comparison"]["categories"])
    if s["unknown"] or s["duplicates"] or r["missing"]:
        print(json.dumps({"unknown":s["unknown"],"duplicates":s["duplicates"],"missing":r["missing"]}))
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
