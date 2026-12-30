#!/usr/bin/env bash
# Check the staging folder and full installation before shipping.
set -u
MAIN=$(cd "$1" && pwd)
FULL=$(cd "$2" && pwd)
OUT=$(cd "$3" && pwd)
DATA="$MAIN/data"
ADDONS="$DATA/addons"
ok=0
failed=0
pass() { echo "check $1: ok"; ok=$((ok + 1)); }
fail() { echo "check $1: FAIL $2"; failed=$((failed + 1)); }
run() { # <folder> <seconds> <output file> <args...>
    local dir=$1 secs=$2 out=$3
    shift 3
    ( cd "$dir" && QT_QPA_PLATFORM=offscreen QB_NO_DIALOGS=1 timeout "$secs" ./quillbinder.exe "$@" > "$out" 2>&1 )
}
count_addons() { ls -d "$ADDONS"/*/ 2>/dev/null | wc -l; }
parts=$(ls "$MAIN/builtin-addons"/*.qbpkg 2>/dev/null | wc -l)
expected=$(( $(ls "$FULL/full-addons"/*.qbpkg | wc -l) + parts ))
[ "$parts" -ge 12 ] && pass main-parts || fail main-parts "$parts packages in builtin-addons"

# Require the exact Windows inventory in both staged trees. WAN uses a DLL.
for folder in "$MAIN" "$FULL"; do
    missing=0
    wanted=0
    while IFS= read -r part || [ -n "$part" ]; do
        case "$part" in ''|'#'*) continue ;; esac
        if [ "$part" = wan-sync ]; then
            [ -s "$folder/qbwan.dll" ] || missing=$((missing + 1))
        else
            wanted=$((wanted + 1))
            [ -s "$folder/builtin-addons/$part.qbpkg" ] || missing=$((missing + 1))
        fi
    done < <(tr -d '\r' < packaging/builtin-addons.txt)
    actual=$(find "$folder/builtin-addons" -maxdepth 1 -name '*.qbpkg' -type f | wc -l)
    label=main
    [ "$folder" = "$FULL" ] && label=full
    [ "$wanted" -gt 0 ] && [ "$missing" -eq 0 ] && [ "$actual" -eq "$wanted" ] \
        && pass "$label-inventory" || fail "$label-inventory" "$missing missing, $actual packages for $wanted entries"
done

# ---- main: dictionaries, nothing that is not needed, no add-ons
dics=$(ls "$MAIN/dictionaries"/*.dic 2>/dev/null | wc -l)
[ "$dics" -eq 5 ] && [ -f "$MAIN/dictionaries/licenses/README.txt" ] && pass main-dictionaries || fail main-dictionaries "$dics .dic files"
extra=$(ls "$MAIN" | grep -icE '^(vc_redist\.x64\.exe|dxcompiler\.dll|dxil\.dll)$')
[ "$extra" -eq 0 ] && pass main-no-extras || fail main-no-extras "$extra files left"
[ ! -d "$MAIN/full-addons" ] && pass main-no-addons || fail main-no-addons "full-addons in the main program"

# ---- the full version: its first start installs every add-on once, a second start nothing
rm -rf "$DATA"
DATA="$FULL/data"
ADDONS="$DATA/addons"
rm -rf "$DATA"
QB_TEST_CRASH=quit run "$FULL" 300 "$OUT/c-layout-full1.txt" --no-restore
rc=$?
marker=$(ls "$DATA"/full-addons-installed-* 2>/dev/null | wc -l)
[ $rc -eq 0 ] && [ "$(count_addons)" -eq "$expected" ] && [ "$marker" -eq 1 ] && pass full-first-start \
    || fail full-first-start "rc=$rc add-ons $(count_addons) of $expected, marker $marker; $(tr -d '\r' < "$OUT/c-layout-full1.txt" | head -c 300)"
rm -rf "$ADDONS/themes-extra"
QB_TEST_CRASH=quit run "$FULL" 120 "$OUT/c-layout-full2.txt" --no-restore
[ ! -d "$ADDONS/themes-extra" ] && pass full-once || fail full-once "the add-ons were installed again"
# (0.114.0) an engine that is gone, or a library of it that is cut off, comes back at the next start from full-addons\
rm -rf "$ADDONS/handwriting-engine"
printf 'cut' > "$ADDONS/ai-engine/engine/lib/qbai.dll"
QB_TEST_CRASH=quit run "$FULL" 300 "$OUT/c-layout-full3.txt" --no-restore
[ -f "$ADDONS/handwriting-engine/manifest.json" ] && [ "$(stat -c %s "$ADDONS/ai-engine/engine/lib/qbai.dll")" -gt 100000 ] && pass full-engines-back \
    || fail full-engines-back "$(tr -d '\r' < "$OUT/c-layout-full3.txt" | head -c 300)"

# ---- with "Extra Video and Audio Formats" installed, playback starts with Qt's FFmpeg
QB_TEST_CRASH=media run "$FULL" 120 "$OUT/c-layout-media.txt" --no-restore
grep -q '^media: started.*FFmpeg' "$OUT/c-layout-media.txt" && pass media-ffmpeg \
    || fail media-ffmpeg "$(tr '\r\n' '  ' < "$OUT/c-layout-media.txt" | head -c 400)"
# switched off in the Add-on Manager: the decoders of Windows again
printf '{"disabled":["media-extra-formats"]}' > "$ADDONS/state.json"
QB_TEST_CRASH=media run "$FULL" 120 "$OUT/c-layout-media-off.txt" --no-restore
grep -q '^media: started.*Media Foundation' "$OUT/c-layout-media-off.txt" && pass media-extra-off \
    || fail media-extra-off "$(tr '\r\n' '  ' < "$OUT/c-layout-media-off.txt" | head -c 400)"

rm -rf "$DATA" "$MAIN/data"
echo "checks: $ok ok, $failed failed"
[ $failed -eq 0 ]
