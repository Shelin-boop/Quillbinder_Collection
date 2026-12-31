#!/usr/bin/env bash
# win-setup.sh <version> <full program folder> <results dir>
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VER=$1
FULL=$(cd "$2" && pwd) || exit 1
OUT=$(cd "$3" && pwd) || exit 1
LABEL=$(sed -n 's/^set(APP_VERSION_LABEL_WINDOWS "\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
ok=0
failed=0
pass() { echo "check $1: ok"; ok=$((ok + 1)); }
fail() { echo "check $1: FAIL $2"; failed=$((failed + 1)); }
finish() {
    echo "checks: $ok ok, $failed failed"
    # the small output files in one archive (setup-run.log, this script's own output, stays beside it)
    ( cd "$OUT" && files=$(ls setup-*.log setup-*.txt 2>/dev/null | grep -v '^setup-run\.log$') && [ -n "$files" ] \
        && 7z a -tzip setup-files.zip $files > /dev/null && rm -f $files )
    [ $failed -eq 0 ]
    exit $?
}

# ---- Inno Setup's compiler: on the runner's image, else installed with Chocolatey
find_iscc() {
    local c
    for c in "$(command -v ISCC.exe 2>/dev/null)" "$(command -v iscc 2>/dev/null)" \
             "/c/Program Files (x86)/Inno Setup 6/ISCC.exe" "/c/Program Files/Inno Setup 6/ISCC.exe" \
             "/c/Program Files (x86)/Inno Setup 7/ISCC.exe" "/c/Program Files/Inno Setup 7/ISCC.exe"; do
        [ -n "$c" ] && [ -f "$c" ] && { echo "$c"; return 0; }
    done
    return 1
}
ISCC=$(find_iscc)
if [ -z "$ISCC" ]; then
    echo "setup: Inno Setup is not on this machine, installing it with Chocolatey"
    choco install innosetup -y --no-progress > "$OUT/setup-choco.log" 2>&1 || echo "setup: choco rc=$?"
    ISCC=$(find_iscc)
fi
if [ -z "$ISCC" ]; then
    echo "setup: no Inno Setup compiler (ISCC.exe) found"
    fail setup-compiler "ISCC.exe not found; $(tail -3 "$OUT/setup-choco.log" 2>/dev/null | tr '\r\n' '  ' | head -c 300)"
    finish
fi
echo "setup: compiler $ISCC ($(MSYS_NO_PATHCONV=1 "$ISCC" '/?' 2>&1 | tr -d '\r' | grep -m1 -i 'inno setup' | head -c 120))"

# the script with a byte order mark: without it the compiler reads the German texts in the machine's code page
WORK="$OUT/setup-work"
rm -rf "$WORK" && mkdir -p "$WORK"
ISS="$WORK/quillbinder-setup.iss"
if [ "$(head -c 3 "$ROOT/packaging/windows/quillbinder-setup.iss" | od -An -tx1 | tr -d ' \n')" = "efbbbf" ]; then
    cp "$ROOT/packaging/windows/quillbinder-setup.iss" "$ISS"
else
    { printf '\xef\xbb\xbf'; cat "$ROOT/packaging/windows/quillbinder-setup.iss"; } > "$ISS"
fi

compile() { # <program folder> <file name without .exe>
    MSYS_NO_PATHCONV=1 "$ISCC" /Q "/DAppVer=$VER" "/DAppLabel=$LABEL" "/DSourceDir=$(cygpath -w "$1")" \
        "/DOutDir=$(cygpath -w "$OUT")" "/DOutName=$2" "/DIconFile=$(cygpath -w "$ROOT/resources/app/quillbinder.ico")" \
        "$(cygpath -w "$ISS")" > "$OUT/setup-compile-$2.log" 2>&1
}
for id in ai-engine handwriting-engine voice-engine media-extra-formats transcription-model; do
    [ -s "$FULL/full-addons/$id-windows.qbpkg" ] || fail full "missing $id"
done
[ "$failed" -eq 0 ] || finish
FULL_EXE="Quillbinder-$VER-full-windows-x64-setup"
compile "$FULL" "$FULL_EXE"; rc=$?
size=$(du -k "$OUT/$FULL_EXE.exe" 2>/dev/null | cut -f1)
echo "setup: full rc=$rc ${size:-0} KiB"
if [ "$rc" -eq 0 ] && [ "${size:-0}" -gt 10000 ]; then
    pass "setup-full-built"
else
    fail "setup-full-built" "rc=$rc size=${size:-0} KiB: $(tr -d '\r' < "$OUT/setup-compile-$FULL_EXE.log" | grep -iE 'error|line' | head -5 | tr '\n' ' ' | head -c 500)"
fi
[ "$failed" -eq 0 ] || finish

# ---- what is on the machine before: the "Apps" entries, the Start menus, the desktops
snapshot() { # <file>
    {
        for key in 'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall' \
                   'HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall' \
                   'HKLM\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall' \
                   'HKCU\Software\Classes' 'HKCU\Software\Quillbinder' 'HKCU\Software\The Quillbinder project'; do
            MSYS_NO_PATHCONV=1 reg query "$key" /s /f Quillbinder 2>/dev/null | tr -d '\r' | grep -i 'quillbinder'
        done
        for dir in "$APPDATA/Microsoft/Windows/Start Menu" "$PROGRAMDATA/Microsoft/Windows/Start Menu" \
                   "$USERPROFILE/Desktop" "$PUBLIC/Desktop" "$LOCALAPPDATA/Quillbinder" "$APPDATA/Quillbinder" \
                   "$LOCALAPPDATA/Programs"; do
            [ -d "$dir" ] && find "$dir" -iname '*quillbinder*' 2>/dev/null
        done
    } | sort > "$1"
}
tree() { ( cd "$1" && find . -type f ! -path './data/*' | LC_ALL=C sort | while IFS= read -r f; do echo "$(sha256sum < "$f" | cut -d' ' -f1) $f"; done ); }
unpack() { # <setup exe> <folder> <log>: runs the setup without its pages, as the present user
    MSYS_NO_PATHCONV=1 timeout 600 "$1" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LANG=english "/DIR=$(cygpath -w "$2")" \
        "/LOG=$(cygpath -w "$3")"
}
snapshot "$WORK/before.txt"

# Compare the installed files with the full source folder.
T="$WORK/Unpacked Full äöü"
unpack "$OUT/$FULL_EXE.exe" "$T" "$OUT/setup-full-run.log"; rc=$?
if [ $rc -eq 0 ] && [ -f "$T/quillbinder.exe" ]; then pass setup-full-unpacks; else fail setup-full-unpacks "rc=$rc $(tail -5 "$OUT/setup-full-run.log" 2>/dev/null | tr '\r\n' '  ' | head -c 400)"; fi
tree "$FULL" > "$WORK/full-source.txt"
tree "$T" > "$WORK/full-setup.txt"
if [ -s "$WORK/full-source.txt" ] && cmp -s "$WORK/full-source.txt" "$WORK/full-setup.txt"; then
    pass setup-full-same-as-source
else
    fail setup-full-same-as-source "$(wc -l < "$WORK/full-source.txt") files in the source folder, $(wc -l < "$WORK/full-setup.txt") unpacked; first differences: $(diff "$WORK/full-source.txt" "$WORK/full-setup.txt" | grep '^[<>]' | head -6 | cut -c1,66- | tr '\n' ' ' | head -c 400)"
fi
unins=$(find "$T" -maxdepth 1 -iname 'unins*' | wc -l)
[ "$unins" -eq 0 ] && pass setup-no-uninstaller || fail setup-no-uninstaller "$unins file(s): $(find "$T" -maxdepth 1 -iname 'unins*' | head -3 | tr '\n' ' ')"

# ---- the unpacked program starts (its self-test, without a window), and keeps its data beside itself
( cd "$T" && QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout 180 ./quillbinder.exe --selftest > "$OUT/setup-selftest.txt" 2>&1 ); rc=$?
if [ $rc -eq 0 ] && grep -q 'selftest ok' "$OUT/setup-selftest.txt"; then pass setup-full-starts; else fail setup-full-starts "rc=$rc $(tr '\r\n' '  ' < "$OUT/setup-selftest.txt" | head -c 300)"; fi

# Check the actual full install. Comparing against the staging folder alone
# cannot detect the same missing component in both folders.
if python -I "$ROOT/tools/windows-full-setup.py" "$T" > "$OUT/setup-payload.txt" 2>&1; then
    pass setup-full-payload
else
    fail setup-full-payload "see setup-payload.txt"
fi
# Reinstall the full setup over user data and verify it restores a missing
# program file while retaining the settings and the optional packages.
mkdir -p "$T/data/settings"
echo "keep" > "$T/data/settings/full-setup-probe.txt"
rm -f "$T/LICENSE.txt"
if unpack "$OUT/$FULL_EXE.exe" "$T" "$OUT/setup-full-reinstall.log" \
    && grep -qx 'keep' "$T/data/settings/full-setup-probe.txt" \
    && tree "$T" > "$WORK/full-reinstalled.txt" && cmp -s "$WORK/full-source.txt" "$WORK/full-reinstalled.txt"; then
    pass setup-full-reinstall
else
    fail setup-full-reinstall "full setup did not restore the program or preserve data"
fi
if ( cd "$OUT" && sha256sum "$FULL_EXE.exe" > full-setup.sha256 ); then
    pass setup-full-digest
else
    fail setup-full-digest "could not hash full setup"
fi

# ---- a second run over the folder keeps what the writer has in "data"
mkdir -p "$T/data/settings" && echo "kept" > "$T/data/settings/setup-check-marker.txt"
unpack "$OUT/$FULL_EXE.exe" "$T" "$OUT/setup-full-run2.log"; rc=$?
if [ $rc -eq 0 ] && [ "$(cat "$T/data/settings/setup-check-marker.txt" 2>/dev/null)" = "kept" ] && [ -f "$T/quillbinder.exe" ]; then
    pass setup-keeps-data
else
    fail setup-keeps-data "rc=$rc marker: $(cat "$T/data/settings/setup-check-marker.txt" 2>/dev/null || echo gone)"
fi

# ---- Windows 0.92.0, the update run (/QBUPDATE=1; the program's check for updates starts the setup this way): no
# pages, over the program's folder, "data" kept, the new version started afterwards
running() { tasklist //FI "IMAGENAME eq quillbinder.exe" //NH 2> /dev/null | grep -qi '^quillbinder\.exe'; }
stop_program() {
    local i=0
    taskkill //F //IM quillbinder.exe > /dev/null 2>&1
    while running && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
}
wait_running() { # <seconds>
    local i=0
    while ! running && [ $i -lt "$1" ]; do sleep 1; i=$((i + 1)); done
    running
}
update_run() { # <setup exe> <folder> <log>; the program it starts stays invisible and looks for no updates
    QT_QPA_PLATFORM=offscreen QB_NO_UPDATE_CHECK=1 QB_NO_DIALOGS=1 MSYS_NO_PATHCONV=1 timeout 600 "$1" /SILENT /NOCANCEL /QBUPDATE=1 \
        "/DIR=$(cygpath -w "$2")" "/LOG=$(cygpath -w "$3")"
}
marker() { cat "$T/data/settings/setup-check-marker.txt" 2>/dev/null || echo gone; }
back() { [ -f "$T/LICENSE.txt" ] && echo yes || echo no; }
stop_program
rm -f "$T/LICENSE.txt"
update_run "$OUT/$FULL_EXE.exe" "$T" "$OUT/setup-update-run.log"; rc=$?
started=no; wait_running 30 && started=yes
stop_program
if [ $rc -eq 0 ] && [ "$(back)" = yes ] && [ "$(marker)" = "kept" ] && [ $started = yes ]; then
    pass setup-update-run
else
    fail setup-update-run "rc=$rc, missing file back: $(back), marker: $(marker), program started: $started; $(tail -4 "$OUT/setup-update-run.log" 2>/dev/null | tr '\r\n' '  ' | head -c 300)"
fi
# ... and while the program in the folder still runs, the update run waits for its end
( cd "$T" && QT_QPA_PLATFORM=offscreen QB_NO_UPDATE_CHECK=1 QB_NO_DIALOGS=1 ./quillbinder.exe --no-restore > "$OUT/setup-update-program.txt" 2>&1 & )
if wait_running 40; then
    sleep 3
    rm -f "$T/LICENSE.txt"
    update_run "$OUT/$FULL_EXE.exe" "$T" "$OUT/setup-update-wait.log" &
    upid=$!
    sleep 8
    waited=no
    [ "$(back)" = no ] && kill -0 $upid 2> /dev/null && waited=yes
    stop_program
    wait $upid; rc=$?
    started=no; wait_running 30 && started=yes
    stop_program
    if [ $waited = yes ] && [ $rc -eq 0 ] && [ "$(back)" = yes ] && [ "$(marker)" = "kept" ] && [ $started = yes ]; then
        pass setup-update-waits-for-the-program
    else
        fail setup-update-waits-for-the-program "waited: $waited, rc=$rc, missing file back: $(back), marker: $(marker), program started: $started; $(tail -4 "$OUT/setup-update-wait.log" 2>/dev/null | tr '\r\n' '  ' | head -c 300)"
    fi
else
    fail setup-update-waits-for-the-program "the program did not start for the check: $(tr '\r\n' '  ' < "$OUT/setup-update-program.txt" | head -c 300)"
fi
stop_program
# ---- a folder that cannot be written (as Program Files for a user without admin rights): refused, nothing unpacked
RO="$WORK/No Writing"
mkdir -p "$RO"
MSYS_NO_PATHCONV=1 icacls "$(cygpath -w "$RO")" /deny "*S-1-1-0:(OI)(CI)(WD,AD)" > "$OUT/setup-icacls.txt" 2>&1
unpack "$OUT/$FULL_EXE.exe" "$RO/Quillbinder" "$OUT/setup-readonly-run.log"; rc=$?
MSYS_NO_PATHCONV=1 icacls "$(cygpath -w "$RO")" /remove:d "*S-1-1-0" >> "$OUT/setup-icacls.txt" 2>&1
left=$(find "$RO" -type f 2>/dev/null | wc -l)
if [ $rc -ne 0 ] && [ "$left" -eq 0 ]; then
    pass setup-refuses-folder-without-rights
else
    fail setup-refuses-folder-without-rights "rc=$rc, $left file(s) unpacked; $(tail -4 "$OUT/setup-readonly-run.log" 2>/dev/null | tr '\r\n' '  ' | head -c 300)"
fi

# ---- nothing else changed on the machine: no "Apps" entry, no registry key, no Start menu or desktop entry
snapshot "$WORK/after.txt"
if cmp -s "$WORK/before.txt" "$WORK/after.txt"; then
    pass setup-nothing-outside
else
    fail setup-nothing-outside "$(diff "$WORK/before.txt" "$WORK/after.txt" | grep '^[<>]' | head -6 | tr '\n' ' ' | head -c 500)"
fi
# the setup asks for no admin rights: its manifest says "asInvoker" (a setup that needs them says "requireAdministrator")
# (Windows 0.100.0, audit WINwinpack-10) and the script it is made from asks for the lowest privileges
if grep -a -q 'asInvoker' "$OUT/$FULL_EXE.exe" && ! grep -a -q 'requireAdministrator' "$OUT/$FULL_EXE.exe" \
    && grep -qx 'PrivilegesRequired=lowest' <(tr -d '\r' < "$ROOT/packaging/windows/quillbinder-setup.iss") \
    && ! grep -q '^PrivilegesRequiredOverridesAllowed' <(tr -d '\r' < "$ROOT/packaging/windows/quillbinder-setup.iss"); then
    pass setup-no-admin-rights
else
    fail setup-no-admin-rights "the manifest: $(grep -a -o 'requestedExecutionLevel[^/]*' "$OUT/$FULL_EXE.exe" | head -2 | tr '\n' ' ')"
fi

rm -rf "$WORK"
finish
