#!/usr/bin/env bash
# Development/test build only, never a release or publication.
set -euo pipefail
cd "$(dirname "$0")/.."
remote=$(git remote get-url origin)
# (2026-12-21) the Windows line is back in the collection, branch windows/main
if [[ "$remote" != "https://github.com/Shelin-boop/Quillbinder_Collection" && "$remote" != "https://github.com/Shelin-boop/Quillbinder_Collection.git" && "$remote" != "git@github.com:Shelin-boop/Quillbinder_Collection.git" ]]; then
    echo "Refusing to build outside Quillbinder_Collection." >&2; exit 2
fi
out=${1:-results}
selection=${2:-${QB_SELECTED_SUITES:-}}
if [[ -e "$out/summary.txt" ]]; then
    echo "Choose a fresh results directory; refusing stale results." >&2; exit 2
fi
for command in cmake ninja cl.exe cygpath gh; do
    command -v "$command" >/dev/null || { echo "Missing command: $command" >&2; exit 2; }
done
: "${QT_ROOT_DIR:?Qt path required}" "${VCPKG_INSTALLATION_ROOT:?vcpkg path required}"
export VCPKG_TRIPLET=x64-windows-static-md
unset QB_WIN_ONLY QB_WIN_SHARD QB_WIN_SUITES QB_WIN_SWITCHES
export QB_WIN_STAGE=test
if [[ -n "$selection" ]]; then
    [[ "$selection" =~ ^[a-zA-Z0-9_,\ ]+$ ]] || { echo "Invalid suite names" >&2; exit 2; }
    export QB_WIN_SWITCHES="[suites: $selection]"
fi
if [[ -n "${QB_NATIVE_GPG:-}" ]]; then
    export PATH="$(cygpath -u "$QB_NATIVE_GPG"):$PATH"
fi
bash packaging/windows/win-ci.sh "$out"
# The inherited runner intentionally exits zero even when configure/build/tests fail.
# Validate its summary instead. A partial run never qualifies for release.
test -f "$out/summary.txt"
# Print only source basenames, locations and diagnostic IDs, without runner paths.
for report in "$out"/{errors,tests-errors,systemtest-errors}.txt; do
    if [[ -f "$report" ]]; then
        grep -Eo '[a-zA-Z0-9_.-]+\([0-9,]+\): (fatal )?error [A-Z]+[0-9]+|error LNK[0-9]+' "$report" | sort -u | head -40 || true
    fi
done
# (Windows 0.109.1) every failed check of the run first: the summary's end alone left out those of the earlier suites
tr -d '\r' < "$out/summary.txt" | grep -E 'FAIL' | cut -c1-400 | head -80 || true
tr -d '\r' < "$out/summary.txt" | tail -35
if [[ -n "$selection" ]]; then
    grep -q '^result: partial ok (' "$out/summary.txt"
    ! grep -Eq '^result: .*explore suites with failures:|: no pack:' "$out/summary.txt"
else
    grep -qx 'result: ok' "$out/summary.txt"
fi
