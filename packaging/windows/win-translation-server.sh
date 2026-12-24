#!/usr/bin/env bash
# Quillbinder Translation Server for Windows (translation-server/): builds it, tests it and makes its setup program. Apart from
# Quillbinder's own build (win-ci.sh), so that neither waits for the other.
#
#   packaging/windows/win-translation-server.sh <results dir>
#
# Runs in Git Bash on GitHub's Windows machine inside MSVC's environment, with Qt and vcpkg as win-ci.sh has them
# (.github/workflows/windows-translation-server.yml and release-windows.yml).
# QB_TS_REAL=yes: also translates with the real model (3 GB, about 8 GB of memory).
# The checks install the setup program, open Windows Firewall for it and remove everything again: for a machine that is thrown away.
# Result: <results>/Quillbinder-Translation-Server-<version>[-<label>]-windows-x64-setup.exe, translation-server.sha256 (its SHA-256),
# summary.txt with the lines "check <name>: ok|FAIL <why>", "checks: ...", "result: ok|...", pictures of the window in shots/.
# Exit status 0 only when everything passed.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
mkdir -p "$1" || exit 1
OUT=$(cd "$1" && pwd)
SUM="$OUT/summary.txt"
: > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
ok=0
failed=0
pass() { say "check $1: ok"; ok=$((ok + 1)); }
fail() { say "check $1: FAIL $2"; failed=$((failed + 1)); }
finish() {
    say "checks: $ok ok, $failed failed"
    if [ "$failed" -eq 0 ] && [ "$ok" -gt 0 ]; then
        say "result: ok"
        exit 0
    fi
    say "result: checks failed"
    exit 1
}
# check <name> <why not> <command ...>: the command says whether it is so
check() {
    local name=$1 why=$2
    shift 2
    if "$@"; then pass "$name"; else fail "$name" "$why"; fi
}
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
value() { sed -n "s/^set($1 \"\(.*\)\")/\1/p" CMakeLists.txt | tr -d '\r'; }
line() { tr -d '\r' | tr '\n' ' ' | head -c "${1:-400}"; }
ID=quillbinder-translation-server
NAME="Quillbinder Translation Server"
VER=$(value APP_VERSION_WINDOWS)
LABEL=$(value APP_VERSION_LABEL_WINDOWS)
SETUP="Quillbinder-Translation-Server-$VER${LABEL:+-$LABEL}-windows-x64-setup"
say "version: $VER $LABEL, commit ${GITHUB_SHA:-local}"
QT=$(cygpath -m "$QT_ROOT_DIR")
VCPKG=$(cygpath -m "$VCPKG_INSTALLATION_ROOT")

# ---- the pinned packs (win-ci.sh has the same): the encryption, and the AI engine with its Vulkan module
QB_WIN_PACKS="$(grep -v '^[[:space:]]*#' packaging/windows/win-packs.txt)"
export QB_WIN_PACKS
for pack in crypto:QB_CRYPTO_DIR aiengine:QB_AI_ENGINE_DIR; do
    d="$PWD/.pack-ts-${pack%%:*}"
    if [ -e "$d" ] || bash packaging/windows/win-deps-pack.sh get "${pack%%:*}" "$d" > "$OUT/${pack%%:*}-pack.log" 2>&1; then
        export "${pack##*:}=$(cygpath -m "$d")"
    else
        fail "pack-${pack%%:*}" "$(tail -1 "$OUT/${pack%%:*}-pack.log")"
    fi
done
[ "$failed" -eq 0 ] || finish

# ---- the build: <folder> <tests ON|OFF> <targets>
build() {
    local dir=$1 tests=$2 launcher="" rc
    shift 2
    command -v sccache > /dev/null && launcher=sccache
    cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe \
        ${launcher:+-DCMAKE_CXX_COMPILER_LAUNCHER=$launcher} -DCMAKE_PREFIX_PATH="$QT" \
        -DCMAKE_TOOLCHAIN_FILE="$VCPKG/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET="$VCPKG_TRIPLET" \
        -DQB_BUILD_TESTS="$tests" -DQB_TEST_SWITCHES="$tests" > "$OUT/$dir-configure.log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        fail "$dir-configure" "rc=$rc: $(grep -iE 'error' -A4 "$OUT/$dir-configure.log" | head -8 | line 600)"
        return 1
    fi
    cmake --build "$dir" --target "$@" -- -k 0 > "$OUT/$dir.log" 2>&1
    rc=$?
    grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK' "$OUT/$dir.log" | sort -u | head -40 >> "$SUM"
    if [ $rc -ne 0 ]; then
        fail "$dir" "rc=$rc"
        return 1
    fi
    pass "$dir"
    say "$dir: $(mins)"
}

build build-ts-tests ON qb_ls1_tests qb_v1100t_tests || { tail -40 "$OUT/build-ts-tests.log"; finish; }
export PATH="$(cygpath -u "$QT_ROOT_DIR")/bin:$PATH"
B=build-ts-tests
V="$(find $B -name qb_v1100t_tests.exe | head -1)"
L="$(find $B -name qb_ls1_tests.exe | head -1)"
for r in 1 2 3; do
    for n in 1 2 3 4; do
        timeout 400 "$V" "$(cygpath -w "$OUT")" > "$OUT/v$r$n.txt" 2>&1 &
        timeout 400 "$L" "$(cygpath -w "$OUT")" > "$OUT/l$r$n.txt" 2>&1 &
    done
    wait
done
for f in "$OUT"/v??.txt "$OUT"/l??.txt; do
    echo "=== $(basename "$f") $(grep -c '^PASS' "$f") passed"
    tr -d '\r' < "$f" | grep -A1 -E '^FAIL|failure|^SKIP|this address'
    [ "$(tr -d '\r' < "$f" | tail -1)" = "0 failure(s)" ] && pass "$(basename "$f")" || fail "$(basename "$f")" "see above"
done
finish
