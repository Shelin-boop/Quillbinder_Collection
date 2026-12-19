#!/usr/bin/env bash
# 0.81.0 (audit of 0.80.0, S-11): a second look at the code that keeps the writer's work safe, by a tool other than
# the one that wrote it and other than the test suites: cppcheck (static analysis) over saving, the save journal,
# the document store, snapshots, backups and the ZIP code, sync safety, program updates, add-ons and signatures.
# Fails on any finding of the kinds error, warning, portability or performance that is not listed, with its reason,
# in tools/code-check-suppressions.txt. The release workflow runs it (job "code-check"); nothing is published
# before it passes.
#   tools/code-check.sh            check
#   QB_CODE_CHECK_ALL=1 ...        also the style findings (to read, they do not fail the check)
set -euo pipefail
cd "$(dirname "$0")/.."
command -v cppcheck >/dev/null || { echo "code-check: cppcheck is not installed (apt-get install cppcheck)" >&2; exit 2; }
files=(
  src/core/SafeSave.h src/core/SaveBatch.cpp src/core/Project.cpp src/core/DocumentStore.cpp
  src/core/Snapshots.cpp src/core/Backup.cpp src/core/Zip.cpp src/core/SyncSafety.cpp src/core/PathSafety.cpp
  src/core/Addons.cpp src/core/Launcher.cpp src/core/Signing.cpp src/core/UpdateCheck.cpp
  src/core/crypto/ProjectCrypto.cpp src/core/crypto/Vault.cpp src/core/WinDll.h
)
for f in "${files[@]}"; do
  [[ -f "$f" ]] || { echo "Missing analysis input: $f" >&2; exit 2; }
done
enable="warning,portability,performance"
[ -n "${QB_CODE_CHECK_ALL:-}" ] && enable="$enable,style"
# Check production paths, including native Windows filesystem behavior. A broken
# analyzer invocation must fail the job just like an unsuppressed finding.
cppcheck --quiet --check-level=exhaustive --std=c++17 --language=c++ --enable="$enable" --inline-suppr \
  --suppressions-list=tools/code-check-suppressions.txt --error-exitcode=1 \
  -I src --platform=win64 -D_WIN32 -D_WIN64 -DQ_OS_WIN -UQ_OS_LINUX -UQ_OS_UNIX -UQB_TEST_SWITCHES \
  --library=qt --suppress=missingIncludeSystem --suppress=unknownMacro \
  --template='{file}:{line}: {severity} ({id}): {message}' "${files[@]}"
echo "code-check: ${#files[@]} files, no findings"
