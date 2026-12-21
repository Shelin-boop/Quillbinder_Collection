#!/usr/bin/env bash
# Checks of the Windows program on the runner (port, W2, 2026-11-07): the program update loader,
# crash and freeze reports, sessions, the instance link of the writing tools, add-ons.
# Runs in Git Bash on the Windows runner (packaging/windows/win-ci.sh) with the packed program folder.
#
#   packaging/windows/win-check.sh <program folder> <add-on folder> <results dir>
#
# Prints one line per check ("check <name>: ok" or "check <name>: FAIL <why>") and at the end
# "checks: <n> ok, <m> failed". Uses the program's own data folder (W4b, the portable program: "data" beside
# quillbinder.exe; give it a copy of the program folder), which it empties first. Every start is offscreen and limited
# in time.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DIST=$(cd "$1" && pwd)
ADDONS=$(cd "$2" && pwd)
OUT=$(cd "$3" && pwd)
LOG="$OUT/checks.log"
: > "$LOG"
PY=$(command -v python3 || command -v python)
EXE="$DIST/quillbinder.exe"
DATA="$DIST/data"
REPORTS="$DATA/CrashReports"
SESSIONS="$DATA/sessions"
ok=0
failed=0
pass() { echo "check $1: ok" | tee -a "$LOG"; ok=$((ok + 1)); }
fail() { echo "check $1: FAIL $2" | tee -a "$LOG"; failed=$((failed + 1)); }
run() { # <seconds> <output file> <args...>: the program, offscreen, without dialogs
    local secs=$1 out=$2
    shift 2
    ( cd "$DIST" && QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout "$secs" "$EXE" "$@" > "$out" 2>&1 )
}
win() { cygpath -w "$1"; }

rm -rf "$DATA"
taskkill //F //IM quillbinder.exe > /dev/null 2>&1

# ---- the version
# (Windows 0.100.0, audit WINwintest-5) the program's manifest names UTF-8 as its code page (resources/app/quillbinder-utf8.manifest)
if command -v mt.exe > /dev/null; then
    MSYS_NO_PATHCONV=1 mt.exe -nologo "-inputresource:$(win "$EXE");#1" "-out:$(win "$OUT/c-manifest.xml")" > /dev/null 2>&1
    grep -qE '<activeCodePage[^>]*>UTF-8</activeCodePage>' "$OUT/c-manifest.xml" 2>/dev/null && pass utf8-code-page \
        || fail utf8-code-page "no activeCodePage UTF-8 in quillbinder.exe's manifest"
else
    fail utf8-code-page "mt.exe (Windows SDK) not found"
fi
run 60 "$OUT/c-version.txt" --version
grep -q "^Quillbinder " "$OUT/c-version.txt" && pass version || fail version "$(head -c 200 "$OUT/c-version.txt")"
ver=$(sed -n 's/^Quillbinder \([0-9.]*\).*/\1/p' "$OUT/c-version.txt" | tr -d '\r')
# (0.91.3: the Windows id only; Windows 0.109.1: the Windows line's CMakeLists.txt sets it without an indent, outside if(WIN32))
runtime=$(sed -n 's/^ *set(APP_RUNTIME "\(win64-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | head -1)
[ -n "$runtime" ] || fail runtime-id "CMakeLists.txt names no Windows runtime (set(APP_RUNTIME \"win64-...\"))"

# ---- a program update: the same program packed as a newer version, installed with --install
#      (which starts it once invisibly), then started through the loader
upd="$OUT/c-update"
rm -rf "$upd" && mkdir -p "$upd"
newer="${ver%.*}.$(( ${ver##*.} + 1 ))"
cp "$EXE" "$upd/quillbinder.exe"
# (Windows 0.104.0, item 174) with the WAN library beside the program, as win-ci.sh makes the program update
WAN=()
[ -f "$DIST/qbwan.dll" ] && WAN=(--file "$(win "$DIST/qbwan.dll")=qbwan.dll")
"$PY" "$ROOT/tools/make-package.py" core --binary "$(win "$upd/quillbinder.exe")" --version "$newer" --runtime "$runtime" \
    --name "Check update" "${WAN[@]}" "$(win "$upd/check-update.qbpkg")" > /dev/null
run 180 "$OUT/c-install.txt" --install "$(win "$upd/check-update.qbpkg")" --allow-unsigned
rc=$?
if [ $rc -eq 0 ] && grep -q "Program version $newer installed" "$OUT/c-install.txt"; then pass update-install
else fail update-install "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-install.txt" | head -c 400)"; fi
[ -f "$DATA/core/$newer/qt.conf" ] && pass update-qtconf || fail update-qtconf "no qt.conf beside the update"
if [ ${#WAN[@]} -gt 0 ]; then
    [ -f "$DATA/core/$newer/qbwan.dll" ] && pass update-qbwan || fail update-qbwan "no qbwan.dll beside the installed update (item 174)"
fi
( cd "$DIST" && QB_DEBUG_ENV=1 timeout 120 "$EXE" --versions > "$OUT/c-versions.txt" 2>&1 )
rc=$?
tr -d '\r' < "$OUT/c-versions.txt" > "$OUT/c-versions.clean"
if grep -q "overlay=\[1\]" "$OUT/c-versions.clean" && grep -q "QB_CORE_APPDIR=\[\]" "$OUT/c-versions.clean" \
   && grep -q "path-starts-with-program=\[0\]" "$OUT/c-versions.clean" && grep -q "^$newer.*(active)" "$OUT/c-versions.clean"; then
    pass update-loader
else
    fail update-loader "rc=$rc $(tr '\n' ' ' < "$OUT/c-versions.clean" | head -c 500)"
fi
QB_TEST_CRASH=quit run 180 "$OUT/c-update-window.txt" --no-restore
rc=$?
attempts=$("$PY" -c "import json,sys; print(json.load(open(sys.argv[1])).get('attempts', 0))" "$(win "$DATA/core/state.json")" 2>/dev/null)
if [ $rc -eq 0 ] && [ "$attempts" = "0" ]; then pass update-window
else fail update-window "rc=$rc attempts=$attempts $(tr '\r\n' '  ' < "$OUT/c-update-window.txt" | head -c 400)"; fi
# a damaged update is switched off and the built-in version runs
echo "damaged" >> "$DATA/core/$newer/quillbinder.exe"
( cd "$DIST" && QB_DEBUG_ENV=1 timeout 120 "$EXE" --versions > "$OUT/c-damaged.txt" 2>&1 )
if tr -d '\r' < "$OUT/c-damaged.txt" | grep -q "overlay=\[0\]"; then pass update-damaged
else fail update-damaged "$(tr '\r\n' '  ' < "$OUT/c-damaged.txt" | head -c 300)"; fi
rm -rf "$DATA/core"

# ---- crash reports
crash_check() { # <name> <QB_TEST_CRASH value> <expected Signal line part>
    local name=$1 kind=$2 expect=$3
    rm -rf "$REPORTS" "$SESSIONS"
    QB_TEST_CRASH=$kind run 120 "$OUT/c-$name.txt" --no-restore
    local rc=$?
    local rep
    rep=$(ls "$REPORTS"/crash-*.txt 2>/dev/null | head -1)
    if [ -z "$rep" ]; then fail "$name" "rc=$rc, no report; $(tr '\r\n' '  ' < "$OUT/c-$name.txt" | head -c 300)"; return; fi
    cp "$rep" "$OUT/report-$name.txt"
    local dmp=${rep%.txt}.dmp
    local why=""
    grep -q "^Signal: .*$expect" "$rep" || why="$why no '$expect';"
    grep -q "(the main thread)" "$rep" || why="$why not the main thread;"
    sed -n '/^== Backtrace/,/^== Program files/p' "$rep" | grep -q "quillbinder.exe+0x" || why="$why no program frame in the backtrace;"
    grep -q "check of the crash guard: $kind" "$rep" || why="$why recent action missing;"
    [ -s "$dmp" ] || why="$why no memory dump;"
    ls "$SESSIONS"/*.json > /dev/null 2>&1 || why="$why session marker gone;"
    [ -z "$why" ] && pass "$name" || fail "$name" "rc=$rc$why"
}
crash_check crash-access access EXCEPTION_ACCESS_VIOLATION
crash_check crash-abort abort SIGABRT

# ---- a freeze the program comes out of
rm -rf "$REPORTS"
QB_TEST_CRASH=freeze run 180 "$OUT/c-freeze.txt" --no-restore
rc=$?
rep=$(ls "$REPORTS"/freeze-*.txt 2>/dev/null | head -1)
if [ -n "$rep" ]; then
    cp "$rep" "$OUT/report-freeze.txt"
    why=""
    [ $rc -eq 0 ] || why="$why rc=$rc;"
    grep -q "^== Responded again after" "$rep" || why="$why no 'Responded again';"
    sed -n '/^== Where the main thread is/,/^== Program files/p' "$rep" | grep -q "+0x" || why="$why no frames;"
    [ -z "$why" ] && pass freeze || fail freeze "$why"
else
    fail freeze "rc=$rc, no report"
fi

# ---- sessions: the markers of the crashed sessions go at the next start; a normal end leaves none
QB_TEST_CRASH=access run 120 "$OUT/c-session-crash.txt" --no-restore
QB_TEST_CRASH=quit run 120 "$OUT/c-session.txt" --no-restore
rc=$?
left=$(ls "$SESSIONS"/*.json 2>/dev/null | wc -l)
[ $rc -eq 0 ] && [ "$left" -eq 0 ] && pass sessions || fail sessions "rc=$rc, markers left: $left"

# ---- add-ons: Windows packages install, a Linux package with libraries is refused
for pkg in "$ADDONS"/*-windows.qbpkg; do
    [ -f "$pkg" ] || continue
    n=$(basename "$pkg" .qbpkg)
    run 120 "$OUT/c-install-$n.txt" --install "$(win "$pkg")" --allow-unsigned
    rc=$?
    [ $rc -eq 0 ] && pass "install-$n" || fail "install-$n" "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-install-$n.txt" | head -c 300)"
done
lin="$OUT/c-linux-addon"
rm -rf "$lin" && mkdir -p "$lin/payload/plugins"
printf '{"id":"check-linux","name":"Check","version":"1.0"}' > "$lin/manifest.json"
echo "not a library" > "$lin/payload/plugins/libqb-check.so"
"$PY" "$ROOT/tools/make-package.py" addon "$(win "$lin")" "$(win "$lin/check-linux.qbpkg")" > /dev/null
run 60 "$OUT/c-install-linux.txt" --install "$(win "$lin/check-linux.qbpkg")"
rc=$?
[ $rc -ne 0 ] && grep -q "made for Linux" "$OUT/c-install-linux.txt" && pass refuse-linux-addon \
    || fail refuse-linux-addon "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-install-linux.txt" | head -c 300)"
# a writing tool's plugin (a DLL) is loaded: its command is known
run 60 "$OUT/c-tool.txt" --tool text-statistics.show
grep -q "needs the main window" "$OUT/c-tool.txt" && pass tool-plugin \
    || fail tool-plugin "$(tr '\r\n' '  ' < "$OUT/c-tool.txt" | head -c 300)"
# the media add-on starts (Qt Multimedia and Qt's Windows backend load)
QB_TEST_CRASH=media run 120 "$OUT/c-media.txt" --no-restore
grep -q "^media: started" "$OUT/c-media.txt" && pass media-start \
    || fail media-start "$(tr '\r\n' '  ' < "$OUT/c-media.txt" | head -c 400)"

# ---- the instance link (named pipes): a second scratch pad finds the first one
( cd "$DIST" && QB_DEBUG_LINK=1 QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout 120 "$EXE" --tool scratch-pad.show > "$OUT/c-pad1.txt" 2>&1 & )
sleep 10
markers=$(ls "$(cygpath -u "$TEMP")"/quillbinder/*.sock 2>/dev/null | wc -l)
( cd "$DIST" && QB_DEBUG_LINK=1 QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout 40 "$EXE" --tool scratch-pad.show > "$OUT/c-pad2.txt" 2>&1; echo $? > "$OUT/c-pad2.rc" ) &
pad2=$!
sleep 15   # (Windows 0.100.0) the processes while the second start should long have ended
during=$(tasklist //FO CSV //NH 2>/dev/null | grep -iE 'quill|qb|livesync|crash' | tr '\r\n' '  ')
# (run 5) the second start still there: the libraries it holds and the module each of its threads began in
cat > "$OUT/c-threads.ps1" <<'PS'
foreach ($p in Get-Process quillbinder -ErrorAction SilentlyContinue) {
    $mods = $p.Modules
    $where = foreach ($t in $p.Threads) {
        $a = [int64]$t.StartAddress
        $m = $mods | Where-Object { $a -ge [int64]$_.BaseAddress -and $a -lt ([int64]$_.BaseAddress + $_.ModuleMemorySize) } | Select-Object -First 1
        "{0}:{1}:{2}" -f $t.Id, $t.WaitReason, $(if ($m) { $m.ModuleName } else { '?' })
    }
    "pid $($p.Id) started $($p.StartTime.ToString('HH:mm:ss')): threads " + ($where -join ' ')
    "pid $($p.Id) modules: " + (($mods | ForEach-Object { $_.ModuleName }) -join ' ')
}
PS
powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$OUT/c-threads.ps1")" > "$OUT/c-threads.txt" 2>&1
wait $pad2
rc=$(cat "$OUT/c-pad2.rc" 2>/dev/null || echo 99)
# (Windows 0.100.0) what a failure needs: the markers and their pipe names, the pipes of the program, the processes
linkinfo() {
    for m in "$(cygpath -u "$TEMP")"/quillbinder/*.sock; do [ -f "$m" ] && printf '%s: %s; ' "$(basename "$m")" "$(tr -d '\r\n' < "$m")"; done
    powershell -NoProfile -Command "[System.IO.Directory]::GetFiles('\\\\.\\pipe\\') | Where-Object { \$_ -match 'quillbinder' }" 2>/dev/null | tr '\r\n' '  '
    tasklist //FO CSV //NH 2>/dev/null | grep -iE 'quill|qb|livesync|crash' | tr '\r\n' '  '
    printf 'pad1: %s pad2: %s' "$(tr '\r\n' '  ' < "$OUT/c-pad1.txt" | head -c 300)" "$(tr '\r\n' '  ' < "$OUT/c-pad2.txt" | head -c 300)"
}
[ "$rc" = 0 ] && [ "$markers" -ge 1 ] && pass instance-link || fail instance-link "rc=$rc markers=$markers $(linkinfo) after 15 s: $during; threads in c-threads.txt: $(head -c 1500 "$OUT/c-threads.txt" | tr '\r\n' '  ')"
taskkill //F //IM quillbinder.exe > /dev/null 2>&1

# ---- W4b, the portable program: its settings beside it, nothing in Windows' own folders or the registry
[ -f "$DATA/settings/Quillbinder/Quillbinder.ini" ] && pass portable-settings \
    || fail portable-settings "no settings file in $DATA/settings ($(ls "$DATA" 2>/dev/null | tr '\n' ' '))"
outside=""
for d in "$(cygpath -u "$LOCALAPPDATA")/Quillbinder" "$(cygpath -u "$APPDATA")/Quillbinder" \
         "$(cygpath -u "$APPDATA")/Microsoft/Windows/Start Menu/Programs/Quillbinder.lnk" \
         "$(cygpath -u "$USERPROFILE")/Desktop/Quillbinder.lnk" \
         "$(cygpath -u "$USERPROFILE")/Downloads/Quillbinder web pages" \
         $(ls -d "$(cygpath -u "$TEMP")"/quillbinder/run-* 2>/dev/null); do # 0.90.4: Downloads, and no folder of a run left in %TEMP%
    [ -e "$d" ] && outside="$outside $d ($(ls -A "$d" 2>/dev/null | head -5 | tr '\n' ' '))"
done
for key in 'HKCU\Software\Quillbinder' 'HKCU\Software\Classes\Quillbinder.Project' 'HKCU\Software\Classes\.qbx'; do
    MSYS_NO_PATHCONV=1 reg query "$key" > /dev/null 2>&1 && outside="$outside $key"
done
[ -z "$outside" ] && pass portable-nothing-outside || fail portable-nothing-outside "$outside"
# a program folder that cannot be written is refused, and nothing is written elsewhere instead
ro="$OUT/c-readonly/Quillbinder"
rm -rf "$OUT/c-readonly" && mkdir -p "$OUT/c-readonly" && cp -r "$DIST" "$ro" && rm -rf "$ro/data"
# (only "create files" and "create folders" denied: icacls' W also takes SYNCHRONIZE, and the folder could then not even be
# the working folder of a program, W4b run 1)
MSYS_NO_PATHCONV=1 icacls "$(win "$ro")" /deny "$USERNAME:(OI)(CI)(WD,AD)" > "$OUT/c-icacls.txt" 2>&1
( cd "$ro" && QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout 60 ./quillbinder.exe --no-restore > "$OUT/c-readonly.txt" 2>&1 )
rc=$?
MSYS_NO_PATHCONV=1 icacls "$(win "$ro")" /remove:d "$USERNAME" >> "$OUT/c-icacls.txt" 2>&1
# (Windows may let the empty folder "data" be made: nothing may be written into it)
if [ $rc -eq 2 ] && grep -q "cannot work there" "$OUT/c-readonly.txt" && [ -z "$(ls -A "$ro/data" 2>/dev/null)" ] \
   && [ ! -e "$(cygpath -u "$LOCALAPPDATA")/Quillbinder" ]; then
    pass portable-readonly-folder
else
    fail portable-readonly-folder "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-readonly.txt" | head -c 300) icacls: $(tr '\r\n' '  ' < "$OUT/c-icacls.txt" | head -c 200)"
fi
rm -rf "$OUT/c-readonly"

echo "checks: $ok ok, $failed failed" | tee -a "$LOG"
[ $failed -eq 0 ]
