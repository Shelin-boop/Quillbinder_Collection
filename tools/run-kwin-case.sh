#!/bin/bash
# rc8 (item 277): system test cases in KWin's virtual Wayland session (X-17). The program runs as a Wayland client of KWin; the
# case moves the pointer and presses the keys through KWin's fake input (tests/crashsafe/wl_fake_input.cpp), as a writer's mouse
# and keyboard reach the program. The harness itself stays off the screen.
#
#   tools/run-kwin-case.sh [ids]          (default X-17; the results as tools/run-crashsafe.sh writes them, in $QB_CS_OUT)
#
# Needs kwin_wayland (KWin 5.27 on Ubuntu 24.04, KWin 6 on 26.04), dbus-run-session and libwayland-client; a build with the
# test switches (QB_TEST_SWITCHES=ON). KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 lets the harness use KWin's fake input.
# QB_KWIN_WIDTH, QB_KWIN_HEIGHT, QB_KWIN_SCALE: the virtual screen (default 1920 x 1080 at scale 1; a 4K screen at 2: 3840 2160 2)
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
B=${QB_BUILD:-build}
BIN=$ROOT/$B/tests/qb_crashsafe_tests
OUT=${QB_CS_OUT:-$B/crashsafe-results}
[ -x "$BIN" ] || { echo "no $BIN: build first"; exit 2; }
KWIN=${QB_KWIN:-kwin_wayland}   # (a copy without its file capability where a sandbox refuses those)
command -v "$KWIN" > /dev/null || { echo "no kwin_wayland on this machine"; exit 2; }
command -v dbus-run-session > /dev/null || { echo "no dbus-run-session on this machine"; exit 2; }
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
PROG_COMMIT=${QB_CS_COMMIT:-$(git -C "$ROOT" rev-parse --short=12 HEAD 2>/dev/null || echo unknown)}
KWIN_VERSION=$("$KWIN" --version 2>/dev/null | head -1)
ids=("$@")
[ ${#ids[@]} -gt 0 ] || ids=(X-17)
for id in "${ids[@]}"; do
    d=$OUT/$id
    rm -rf "$d"
    mkdir -p "$d"
    h=$(mktemp -d /tmp/qbkw.XXXX)
    chmod 700 "$h"
    start=$(date +%s)
    # the session's one program: the harness, off the screen (its program child is told to use Wayland)
    cat > "$h/session.sh" << SESSION
#!/bin/sh
export QT_QPA_PLATFORM=offscreen
exec "$BIN" --case "$id" "$d" > "$d/case.log" 2>&1
SESSION
    chmod +x "$h/session.sh"
    HOME=$h XDG_RUNTIME_DIR=$h QB_CS_KWIN=1 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 QB_SKIP_FIRST_START=1 \
        QB_CS_PROFILE=${QB_CS_PROFILE:-quick} QB_CS_FIXTURES=${QB_CS_FIXTURES:-$OUT/fixtures} \
        timeout -k 30 "${QB_CS_KWIN_LIMIT:-600}" dbus-run-session -- "$KWIN" --virtual --width "${QB_KWIN_WIDTH:-1920}" --height "${QB_KWIN_HEIGHT:-1080}" \
        --scale "${QB_KWIN_SCALE:-1}" --no-lockscreen \
        --exit-with-session "$h/session.sh" > "$d/kwin.log" 2>&1
    rc=$?
    HOME=$h XDG_RUNTIME_DIR=$h QT_QPA_PLATFORM=offscreen timeout 600 "$BIN" --verify "$d" > "$d/verify.log" 2>&1
    vrc=$?
    state=""
    if [ $rc -eq 124 ] || [ $rc -eq 137 ]; then
        state="FROZEN (no end in time: G2)"
    elif ! grep -q "^END $id" "$d/case.log" 2>/dev/null; then
        state="CRASHED (no end line: G1)"
    fi
    grep -q "^SKIP" "$d/case.log" 2>/dev/null && state="skipped: $(grep -m1 '^SKIP' "$d/case.log" | cut -c7-)"
    pass=$(cat "$d/case.log" "$d/verify.log" 2>/dev/null | grep -c "^PASS")
    fail=$(cat "$d/case.log" "$d/verify.log" 2>/dev/null | grep -c "^FAIL")
    [ -n "$state" ] && [[ "$state" != skipped* ]] && fail=$((fail + 1))
    {
        echo "$id rc=$rc verify=$vrc pass=$pass fail=$fail time=$(( $(date +%s) - start ))s commit=$PROG_COMMIT kwin=\"$KWIN_VERSION\" $state"
        grep -h "^FAIL" "$d/case.log" "$d/verify.log" 2>/dev/null | head -8 | sed 's/^/    /'
    } > "$d/result.tmp"
    mv "$d/result.tmp" "$d/result.line"
    cat "$d/result.line"
    cat "$d/result.line" >> "$OUT/summary.txt"
    rm -rf "$h"
done
