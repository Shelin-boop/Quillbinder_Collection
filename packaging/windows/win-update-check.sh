#!/usr/bin/env bash
# The update from a published Windows version (Windows 0.106.0): the program of an older release, unpacked from its zip as a writer
# unpacks it, takes the newer release's update bundle with --install (checked against the release key, as the program's own
# update is), then runs as the newer version through its update loader. Runs in Git Bash on a GitHub Windows machine
# (.github/workflows/windows-update-check.yml); Linux's counterpart is packaging/linux/e2e-appimage.sh.
#
#   packaging/windows/win-update-check.sh <older program zip> <newer update bundle> <newer version> <results dir>
#
# One line per check ("check <name>: ok" or "check <name>: FAIL <why>"), at the end "checks: <n> ok, <m> failed"; the exit
# status is 1 when a check failed.
set -u
# (absolute paths: the program runs in its own folder; a relative package path was not found there, the first run of this check)
ZIP=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
PKG=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
NEW=$3
mkdir -p "$4"
OUT=$(cd "$4" && pwd)
ok=0
failed=0
pass() { echo "check $1: ok"; ok=$((ok + 1)); }
fail() { echo "check $1: FAIL $2"; failed=$((failed + 1)); }
win() { cygpath -w "$1"; }
oneline() { tr -d '\r' < "$1" | tr '\n' ' ' | head -c 500; }

W="$OUT/older"
rm -rf "$W" && mkdir -p "$W"
7z x -y -o"$(win "$W")" "$(win "$ZIP")" > "$OUT/unzip.txt" 2>&1 || { fail unzip "$(oneline "$OUT/unzip.txt")"; echo "checks: $ok ok, $failed failed"; exit 1; }
EXE=$(find "$W" -iname quillbinder.exe | head -1)
[ -n "$EXE" ] || { fail unzip "no quillbinder.exe in $(basename "$ZIP")"; echo "checks: $ok ok, $failed failed"; exit 1; }
DIST=$(dirname "$EXE")
run() { # <seconds> <output file> <args...>: the program without a screen
    local secs=$1 out=$2
    shift 2
    ( cd "$DIST" && QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout "$secs" "$EXE" "$@" > "$out" 2>&1 )
}

# the older version, as published
run 60 "$OUT/older-version.txt" --version
old=$(tr -d '\r' < "$OUT/older-version.txt" | sed -n 's/^Quillbinder \([0-9.]*\).*/\1/p' | head -1)
if [ -n "$old" ] && [ "$old" != "$NEW" ]; then pass "older-version ($old)"; else fail older-version "$(oneline "$OUT/older-version.txt")"; fi

# the newer release's update bundle, installed by the older program (its own check of the release key's signature)
run 600 "$OUT/install.txt" --install "$(win "$PKG")"
rc=$?
if [ $rc -eq 0 ] && tr -d '\r' < "$OUT/install.txt" | grep -q "Program version $NEW installed"; then pass install
else fail install "rc=$rc $(oneline "$OUT/install.txt")"; fi
addons=$(tr -d '\r' < "$OUT/install.txt" | grep -ci "installed")
echo "  (the install's lines that say installed: $addons)"

# the update loader starts the newer version
( cd "$DIST" && QB_DEBUG_ENV=1 timeout 120 "$EXE" --versions > "$OUT/versions.txt" 2>&1 )
rc=$?
tr -d '\r' < "$OUT/versions.txt" > "$OUT/versions.clean"
if [ $rc -eq 0 ] && grep -q "overlay=\[1\]" "$OUT/versions.clean" && grep -q "^$NEW.*(active)" "$OUT/versions.clean"; then pass loader
else fail loader "rc=$rc $(oneline "$OUT/versions.clean")"; fi
run 60 "$OUT/newer-version.txt" --version
grep -q "^Quillbinder $NEW" <(tr -d '\r' < "$OUT/newer-version.txt") && pass "newer-version ($NEW)" || fail newer-version "$(oneline "$OUT/newer-version.txt")"

# the installed update's folder: the program, qt.conf and the WAN library beside it (item 174)
core=""
for d in "$DIST/data/core/$NEW" "${LOCALAPPDATA:-}/Quillbinder/core/$NEW" "${APPDATA:-}/Quillbinder/core/$NEW"; do
    [ -n "$d" ] && [ -f "$d/quillbinder.exe" ] && { core=$d; break; }
done
if [ -n "$core" ]; then
    pass "update-folder ($core)"
    [ -f "$core/qt.conf" ] && pass qt-conf || fail qt-conf "no qt.conf in $core"
    [ -f "$core/qbwan.dll" ] && pass qbwan || fail qbwan "no qbwan.dll in $core"
else
    fail update-folder "no core/$NEW with quillbinder.exe under the program's data folder, LOCALAPPDATA or APPDATA"
fi

# the updated program starts and keeps running (a window without a screen; 30 s, then it is ended)
( cd "$DIST" && QT_QPA_PLATFORM=offscreen timeout 30 "$EXE" --no-restore > "$OUT/start.txt" 2>&1 )
rc=$?
if [ $rc -eq 124 ]; then pass start; else fail start "rc=$rc (124 = still running after 30 s) $(oneline "$OUT/start.txt")"; fi
taskkill //F //IM quillbinder.exe > /dev/null 2>&1
reports=$(find "$DIST/data" "${LOCALAPPDATA:-/nonexistent}/Quillbinder" -path '*CrashReports*' -name 'crash-*.txt' 2>/dev/null | head -3)
[ -z "$reports" ] && pass no-crash-report || fail no-crash-report "$reports"

echo "checks: $ok ok, $failed failed"
[ $failed -eq 0 ]
