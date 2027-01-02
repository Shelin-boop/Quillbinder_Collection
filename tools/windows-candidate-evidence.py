"""Reconcile a development build with its archive. Never run or publish its binaries."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import zipfile


def audit(results, commit, installer_only=False):
    summary = (results / "summary.txt").read_text(encoding="utf-8", errors="replace").splitlines()
    if not re.fullmatch(r"[a-f0-9]{40}", commit) or summary.count("commit: " + commit) != 1:
        raise ValueError("Wrong source revision")
    (full,) = results.glob("Quillbinder-*-full-windows-x64-setup.exe")
    with full.open("rb") as binary:
        digest = hashlib.file_digest(binary, "sha256").hexdigest()
    print("FULL SETUP", digest, full.stat().st_size, "bytes")
    # GNU sha256sum uses a space for text mode and an asterisk for binary mode on Windows.
    records = (results / "full-setup.sha256").read_text(encoding="utf-8").splitlines()
    if records not in ([f"{digest}  {full.name}"], [f"{digest} *{full.name}"]):
        raise ValueError("Installer does not match the setup test")
    setup = (results / "setup-run.log").read_text(encoding="utf-8", errors="replace").splitlines()
    for key in ("full-built", "full-same-as-source", "full-payload", "full-starts", "full-reinstall",
                "full-digest", "update-run", "update-waits-for-the-program", "no-admin-rights",
                "keeps-data", "refuses-folder-without-rights", "nothing-outside"):
        if setup.count(f"check setup-{key}: ok") != 1:
            raise ValueError("Missing or failed setup check " + key)
    if not any(re.fullmatch(r"checks: [1-9]\d* ok, 0 failed", line) for line in setup):
        raise ValueError("Setup checks did not pass")
    # Apply release naming to the verified development bytes in a disposable
    # directory. The simulated URL is a fixture and no signing service is used.
    tool = Path(__file__).with_name("update-feed.py")
    with tempfile.TemporaryDirectory() as tmp:
        dist = Path(tmp) / "dist"
        dist.mkdir()
        output = Path(tmp) / "preview.json"
        feed = runpy.run_path(str(tool))
        named = dist / f"Quillbinder-{feed['cmake_var']('APP_VERSION_WINDOWS')}-Windows.exe"   # (0.116.0: tools/file_names.py)
        shutil.copyfile(full, named)
        subprocess.run([sys.executable, "-I", str(tool), "--dist", str(dist), "--out", str(output),
                        "--tag", "test", "--repo", "test/fixture", "--system", "windows-x64",
                        "--windows-full-only"], check=True)
        program = json.loads(output.read_text(encoding="utf-8"))["systems"]["windows-x64"]["program"]
        item = program["setupFull"]
        if ("setup" in program or "update" in program or item["sha256"] != digest
                or item["size"] != full.stat().st_size or item["name"] != feed["file_names"].name_for_old_programs(named.name)
                or not item["url"].endswith("/" + named.name)):
            raise ValueError("Unexpected update offer")
        print("Verified single full-file offer", program["version"], program["label"], program["runtime"])
    if installer_only:
        return
    with zipfile.ZipFile(results / "test-output.zip") as archive:
        for name in ("v0109a", "v0108b", "v0106b", "fixes", "m8", "storyarc", "v0100c", "v0990n", "v0950f", "v0920"):
            lines = archive.read(name + ".txt").splitlines()
            passed = sum(s.startswith(b"PASS") for s in lines)
            failed = sum(s.startswith(b"FAIL") for s in lines)
            skipped = sum(s.startswith(b"SKIP") for s in lines)
            print("SUITE", name, "pass", passed, "fail", failed, "skip markers", skipped)
            prefix = f"{name} rc=0 pass={passed} fail=0 "
            if not passed or failed or sum(s.startswith(prefix) for s in summary) != 1:
                raise ValueError("Failed or missing suite " + name)
    if not any(s == "result: ok" or s.startswith("result: partial ok (") for s in summary):
        raise ValueError("Incomplete development build")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("commit")
    parser.add_argument("--installer-only", action="store_true")
    args = parser.parse_args()
    audit(args.results, args.commit, args.installer_only)
