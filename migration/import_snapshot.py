#!/usr/bin/env python3
"""One-time, read-only upstream snapshot import. Python 3.12+, Git."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import xml.etree.ElementTree as ET

SOURCE = "https://github.com/Shelin-boop/Quillbinder_Collection.git"
TARGET = "https://github.com/Shelin-boop/Quillbinder_Windows"
SHA = "18216578f092a197d4f65c881e2d075d1a483730"
ROOT = Path(__file__).resolve().parents[1]
SKIP_DIRS = (
    ".claude/", ".github/workflows/", "docs/dev-notes/",
    "packaging/linux/", "packaging/android/", "src/android/",
    "tests/android/", "resources/licenses-android/",
)
SKIP_FILES = {
    "CLAUDE.md", "tools/publish-release.sh", "tools/test-release.sh",
    "tools/run-all-tests.sh", "tools/run-system-test.sh",
    "tools/run-two-computers.sh", "tools/run-kwin-case.sh",
    "tools/keep-update-feed.sh", "tools/download-page.py",
}
BOOTSTRAP_FILES = {
    "LICENSE", "README.md", "CLAUDE.md", "MIGRATION.md",
    "migration/import_snapshot.py", ".github/workflows/bootstrap-import.yml",
}

def git(*args, cwd=ROOT):
    return subprocess.check_output(["git", *args], cwd=cwd)

def read(path):
    return path.read_text(encoding="utf-8")

def write(path, value):
    path.write_bytes(value.encode("utf-8"))

def excluded(path):
    return path in SKIP_FILES or any(path.startswith(p) for p in SKIP_DIRS)

def main():
    if Path(os.fsdecode(git("rev-parse", "--show-toplevel").strip())).resolve() != ROOT:
        raise SystemExit("Run from the dedicated Windows repository only.")
    remote = git("remote", "get-url", "origin").decode().strip()
    if remote.removesuffix(".git") not in (TARGET, "git@github.com:Shelin-boop/Quillbinder_Windows"):
        raise SystemExit("Refusing to import into any repository other than Quillbinder_Windows.")
    if git("status", "--porcelain"):
        raise SystemExit("Working tree must be clean.")
    existing = set(git("ls-files", "-z").decode().rstrip("\0").split("\0"))
    if existing - BOOTSTRAP_FILES:
        raise SystemExit("Repository already contains non-bootstrap files. No changes made.")
    with tempfile.TemporaryDirectory(prefix="qb-windows-import-") as tmp:
        tmp = Path(tmp)
        upstream = tmp / "upstream"
        upstream.mkdir()
        git("init", "--quiet", cwd=upstream)
        git("fetch", "--quiet", "--depth=1", SOURCE, SHA, cwd=upstream)
        if git("rev-parse", "FETCH_HEAD", cwd=upstream).decode().strip() != SHA:
            raise SystemExit("Source SHA mismatch.")
        entries = git("ls-tree", "-r", "-z", SHA, cwd=upstream).split(b"\0")
        entries = [e for e in entries if e]
        if len(entries) != 4197 or any(not e.startswith((b"100644 blob ", b"100755 blob ")) for e in entries):
            raise SystemExit("Unexpected upstream tree or nonregular files.")
        archive = tmp / "snapshot.tar"
        with archive.open("wb") as stream:
            subprocess.run(["git", "archive", "--format=tar", SHA], cwd=upstream, stdout=stream, check=True)
        stage = tmp / "stage"
        stage.mkdir()
        with tarfile.open(archive, "r") as tar:
            tar.extractall(stage, filter="data")
        selected = []
        for e in entries:
            rawpath = e.split(b"\t", 1)[1]
            rel = rawpath.decode("utf-8")
            if excluded(rel):
                continue
            p = stage / rel
            if not p.is_file() or p.is_symlink():
                raise SystemExit("Missing or nonregular archive path: " + rel)
            if p.stat().st_size < 200 and p.read_bytes().startswith(b"version https://git-lfs.github.com/spec/v1"):
                raise SystemExit("Unresolved LFS object: " + rel)
            selected.append(rel)
        # Keep the application and its ABI unchanged, but make accidental non-Windows
        # configuration impossible. Linux desktop-install metadata is not needed.
        cmake = stage / "CMakeLists.txt"
        c = read(cmake)
        project = "project(${APP_ID} VERSION ${APP_VERSION} LANGUAGES C CXX)"
        if c.count(project) != 1:
            raise SystemExit("Unexpected CMake project declaration.")
        c = c.replace(project, project + '\nif(NOT WIN32 OR ANDROID)\n  message(FATAL_ERROR "Quillbinder_Windows is a Windows-only development repository")\nendif()', 1)
        c = re.sub(r"^install\(FILES packaging/linux/.*\n", "", c, flags=re.M)
        c = re.sub(r"^install\(FILES resources/app/.*share/icons/hicolor/.*\n", "", c, flags=re.M)
        write(cmake, c)
        # Retain public release/source links where they really refer to upstream.
        readme = stage / "README.md"
        t = read(readme).replace("# Quillbinder\n", "# Quillbinder for Windows\n", 1)
        t = t.replace("- **Runs on** Linux, Windows 11, and Android tablets.", "- **Runs on** Windows 11, 64-bit.")
        a, b = t.index("## Download"), t.index("## What it can do")
        t = t[:a] + ("## Development status\n\nIndependent Windows development repository, imported from Quillbinder Collection 0.108.0 RC9. "
            "This snapshot is not a verified Windows release. Existing public releases remain at "
            "[Quillbinder Collection](https://github.com/Shelin-boop/Quillbinder_Collection/releases). "
            "Keep backups. See [migration notes](MIGRATION.md) for known limitations.\n\n") + t[b:]
        t = t.replace("https://github.com/Shelin-boop/Quillbinder_Collection/issues", TARGET + "/issues")
        t = t.replace("https://github.com/Shelin-boop/Quillbinder_Collection/discussions", TARGET + "/discussions")
        write(readme, t)
        for name in ("SECURITY.md", "CONTRIBUTING.md"):
            p = stage / name
            t = read(p).replace("https://github.com/Shelin-boop/Quillbinder_Collection/security/advisories/new", TARGET + "/security/advisories/new")
            t = t.replace("https://github.com/Shelin-boop/Quillbinder_Collection/issues", TARGET + "/issues")
            t = t.replace("https://github.com/Shelin-boop/Quillbinder_Collection/discussions", TARGET + "/discussions")
            t = t.replace("the system (Linux, Windows or Android)", "the Windows version")
            t = t.replace("It is rc1 software, the first release candidate for 1.0.0,", "It is prerelease software,")
            write(p, t)
        building = stage / "docs/building.md"
        t = read(building)
        a, b = t.index("## Build on Windows"), t.index("\n## Tests", t.index("## Build on Windows"))
        t = t[a:b].replace("## Build on Windows (Windows 0.106.0)", "# Build on Windows")
        t = t.replace("The Windows files are built by GitHub on its Windows Server 2025 machines (", "The upstream Windows build used Windows Server 2025 machines (")
        t += "\nThe referenced upstream workflows are intentionally not installed here. Do not copy or run them as-is. Use the existing Windows scripts as reference, and establish a short Windows-only build before enabling CI. The scripts have not yet been validated in this repository.\n"
        write(building, t)
        write(stage / "packaging/README.md", "# Windows packaging\n\nWindows build and packaging scripts are in windows/. Shared add-on manifests, public signature verification key and the optional Live Sync relay remain. The upstream release automation was not imported. See ../MIGRATION.md.\n")
        # Validate resources before touching the destination. Do not execute upstream code.
        for rel in ("resources/resources-windows.qrc", "translations/translations.qrc"):
            qrc = stage / rel
            for node in ET.parse(qrc).iter("file"):
                item = (qrc.parent / node.text).resolve()
                if not item.is_relative_to(stage.resolve()) or not item.is_file() or excluded(item.relative_to(stage.resolve()).as_posix()):
                    raise SystemExit("Missing resource: " + str(item))
        for rel in selected:
            dest = ROOT / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(stage / rel, dest)
    print(f"Imported {len(selected)} tracked files from {SHA}. Review, commit and push only to the Windows origin.")

if __name__ == "__main__":
    main()
