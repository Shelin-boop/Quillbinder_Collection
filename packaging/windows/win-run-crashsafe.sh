#!/usr/bin/env bash
# The system test's cases on Windows (Windows 0.100.0): the counterpart of tools/run-crashsafe.sh for
# .github/workflows/windows-system-test.yml, in Git Bash. What differs: no Xvfb (the runner's own desktop, one case at a
# time), and each case gets a fresh data folder of its own through the program's QB_DATA_DIR (Linux gives each case a
# HOME of its own); the program is <build>/quillbinder.exe (QB_CS_PROGRAM) with Qt on the PATH.
#
#   packaging/windows/win-run-crashsafe.sh <build dir> <results dir> [case ids or groups ...]
#
# QB_CS_PROFILE (quick, full, smoke), QB_CS_BUDGET_MIN (minutes for this call), as tools/run-crashsafe.sh; a case with a
# result.line is not run again. Prints one line per case ("<id> rc=.. verify=.. pass=.. fail=.. time=..s <state>") and
# its FAIL lines, and at the end "system test done: ..." or "... left".
set -u
B=$(cd "$1" && pwd)
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
shift 2
BIN="$B/tests/qb_crashsafe_tests.exe"
[ -f "$BIN" ] || { echo "no $BIN (build with -DQB_SYSTEM_TEST_WINDOWS=ON)"; exit 2; }
export QB_CS_PROFILE=${QB_CS_PROFILE:-quick}
export QB_SKIP_FIRST_START=1 QB_NO_UPDATE_CHECK=1
# (Windows 0.106.0) a program without a console sends Qt's messages to the debugger: into the logs instead, as on Linux
export QT_FORCE_STDERR_LOGGING=1
export QB_CS_PROGRAM="$(cygpath -w "$B/quillbinder.exe")"
export QB_CS_FIXTURES="$(cygpath -w "$OUT/fixtures")"
# (Windows 0.100.0) the screen as the suites have it: 1920 x 1080 instead of the runner's 1024 x 768, so that the cases'
# windows (1400 x 950 and more) fit as on Linux's screens
bash "$(dirname "$0")/win-screen.sh"
BUDGET=$(( ${QB_CS_BUDGET_MIN:-100} * 60 ))
CALL_START=$(date +%s)
mapfile -t ALL < <("$BIN" --list | tr -d '\r')
SELECTED=()
for line in "${ALL[@]}"; do
    id=${line%% *}
    if [ $# -eq 0 ]; then SELECTED+=("$line"); continue; fi
    for want in "$@"; do
        if [ "$id" = "$want" ] || [[ "$id" == "$want"[0-9]* ]]; then SELECTED+=("$line"); break; fi
    done
done
[ ${#SELECTED[@]} -gt 0 ] || { echo "no case matches: $*"; exit 2; }
if [ ! -f "$OUT/fixtures/done" ]; then
    rm -rf "$OUT/fixtures" && mkdir -p "$OUT/fixtures"
    h=$(mktemp -d)
    start=$(date +%s)
    QB_DATA_DIR="$(cygpath -w "$h/data")" timeout 1800 "$BIN" --fixtures "$QB_CS_FIXTURES" > "$OUT/fixtures.log" 2>&1 \
        && touch "$OUT/fixtures/done"
    echo "fixtures rc=$? time=$(( $(date +%s) - start ))s"
    rm -rf "$h"
    [ -f "$OUT/fixtures/done" ] || { tail -5 "$OUT/fixtures.log" | tr -d '\r'; exit 1; }
fi
run_case() { # <list line> <limit in seconds>
    local line=$1 limit=$2 id quick full needs title d h start rc vrc state pass fail
    read -r id quick full needs title <<< "$line"
    d="$OUT/$id"
    rm -rf "$d" && mkdir -p "$d"
    h=$(mktemp -d)
    start=$(date +%s)
    QB_DATA_DIR="$(cygpath -w "$h/data")" timeout -k 30 "$limit" "$BIN" --case "$id" "$(cygpath -w "$d")" > "$d/case.log" 2>&1
    rc=$?
    taskkill //F //IM quillbinder.exe > /dev/null 2>&1   # (a program a case left behind)
    QB_DATA_DIR="$(cygpath -w "$h/data")" QT_QPA_PLATFORM=offscreen timeout 600 "$BIN" --verify "$(cygpath -w "$d")" > "$d/verify.log" 2>&1
    vrc=$?
    sed -i 's/\r$//' "$d/case.log" "$d/verify.log"
    state=""
    if [ $rc -eq 124 ] || [ $rc -eq 137 ]; then
        state="FROZEN (no end within ${limit}s: G2)"
    elif ! grep -q "^END $id" "$d/case.log"; then
        state="CRASHED (no end line: G1)"
    fi
    grep -q "^SKIP" "$d/case.log" && state="skipped: $(grep -m1 '^SKIP' "$d/case.log" | cut -c7-)"
    pass=$(cat "$d/case.log" "$d/verify.log" | grep -c "^PASS")
    fail=$(cat "$d/case.log" "$d/verify.log" | grep -c "^FAIL")
    [ -n "$state" ] && [[ "$state" != skipped* ]] && fail=$((fail + 1))
    {
        echo "$id rc=$rc verify=$vrc pass=$pass fail=$fail time=$(( $(date +%s) - start ))s $state"
        grep -h "^FAIL" "$d/case.log" "$d/verify.log" | head -8 | sed 's/^/    /'
        grep -h "^UNANSWERED" "$d/case.log" | head -4 | sed 's/^/    /' | cut -c1-220
        if [ -n "$(ls -A "$h/data/CrashReports" 2>/dev/null)" ]; then
            mkdir -p "$d/reports" && cp "$h/data/CrashReports/"* "$d/reports/" 2>/dev/null
            ls "$d/reports" | sed "s|^|    report: |"
        fi
    } > "$d/result.tmp"
    mv "$d/result.tmp" "$d/result.line"
    cat "$d/result.line" | tee -a "$OUT/summary.txt"
    rm -rf "$h"
}
TODO=()
for line in "${SELECTED[@]}"; do [ -f "$OUT/${line%% *}/result.line" ] || TODO+=("$line"); done
echo "system test (Windows), profile $QB_CS_PROFILE: ${#SELECTED[@]} case(s), ${#TODO[@]} to run; budget $((BUDGET / 60)) min"
started=0
for line in "${TODO[@]}"; do
    read -r id quick full needs title <<< "$line"
    est=$quick
    [ "$QB_CS_PROFILE" = full ] && est=$full
    [ "$QB_CS_PROFILE" = smoke ] && est=$(( quick / 2 + 30 ))
    limit=$(( est * 3 )); [ $limit -lt 300 ] && limit=300
    # (Windows 0.106.0, as tools/run-crashsafe.sh since rc8) a call for one case that waits for another computer (S-F12) sets its own limit
    [ -n "${QB_CS_LIMIT_SEC:-}" ] && limit=$QB_CS_LIMIT_SEC
    elapsed=$(( $(date +%s) - CALL_START ))
    [ $started -gt 0 ] && [ $(( elapsed + est * 3 / 2 + 120 )) -gt $BUDGET ] && break
    cap=$(( BUDGET + 600 - elapsed )); [ $limit -gt $cap ] && limit=$cap
    run_case "$line" "$limit"
    started=$((started + 1))
done
left=0; cases_failed=0; total_fail=0
for line in "${SELECTED[@]}"; do
    f="$OUT/${line%% *}/result.line"
    if [ ! -f "$f" ]; then left=$((left + 1)); continue; fi
    n=$(head -1 "$f" | sed -n 's/.* fail=\([0-9]*\).*/\1/p')
    total_fail=$((total_fail + ${n:-0})); [ "${n:-0}" -gt 0 ] && cases_failed=$((cases_failed + 1))
done
skipped=$(for line in "${SELECTED[@]}"; do head -1 "$OUT/${line%% *}/result.line" 2>/dev/null; done | grep -c ' skipped: ')
if [ $left -gt 0 ]; then
    echo "system test: $(( ${#SELECTED[@]} - left )) of ${#SELECTED[@]} case(s) done, $left left; $cases_failed with failures"
    exit 3
fi
echo "system test done: ${#SELECTED[@]} case(s), $cases_failed with failures ($total_fail failure(s)), $skipped skipped"
[ $cases_failed -eq 0 ]
