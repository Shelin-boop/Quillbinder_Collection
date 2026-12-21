#!/usr/bin/env bash
# The public Windows files from a release build and its signed packages (0.91.1, 2026-11-14, the first public
# Windows files). Runs in Git Bash on GitHub's Windows machine (.github/workflows/release-windows.yml) after
# packaging/windows/win-ci.sh with QB_WIN_STAGE=release built the program and the job "sign-packages" signed the
# packages. It needs no compiler and no Qt: 7-Zip, Inno Setup (packaging/windows/win-setup.sh) and the program itself.
#
#   packaging/windows/win-release.sh <stage dir of win-ci.sh> <dir with the signed packages> <out dir>
#
# Only the full Windows installer goes to files/. Use this directory as
# update-feed.py --windows-full-only --system windows-x64 --dist. Keep legacy test packages, symbols and
# auxiliary downloads in internal/ for review. No upload is performed here.
# The build retains the existing checks of both setups and the signed bundle
# and checks them with the program as released (no test switches): the setup programs (win-setup.sh), the signed
# bundle goes in without --allow-unsigned, an unsigned package is refused, the full version installs its add-ons at
# its first start. Lines "check <name>: ok|FAIL <why>" and "checks: ..." in <out dir>/summary.txt; exit status 0
# only when everything passed.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
STAGE=$(cd "$1" && pwd)
SIGNED=$(cd "$2" && pwd)
mkdir -p "$3" || exit 1
# Refuse stale artifacts, including any earlier partial program update.
mkdir "$3/files" "$3/internal" || exit 1
OUT=$(cd "$3" && pwd)
FILES="$OUT/internal"
SUM="$OUT/summary.txt"
: > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
ok=0
failed=0
pass() { say "check $1: ok"; ok=$((ok + 1)); }
fail() { say "check $1: FAIL $2"; failed=$((failed + 1)); }

ver=$(tr -d '\r\n' < "$STAGE/version.txt")
# (Windows 0.104.0, item 175) Windows' own label line, not Linux's; an empty label (1.0.0) gives names without one
label=$(sed -n 's/^set(APP_VERSION_LABEL_WINDOWS "\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
name=${QB_WIN_NAME-$label}
sfx=${name:+-$name}
say "version: $ver, name: ${name:-(none)}"

WORK="$PWD/release-work"
rm -rf "$WORK" && mkdir -p "$WORK/main" "$WORK/full" "$WORK/build-names"
( cd "$WORK/main" && 7z x -y "$STAGE/program-folder.zip" > /dev/null )
MAIN="$WORK/main/Quillbinder"
[ -f "$MAIN/quillbinder.exe" ] || { say "result: no program folder in $STAGE/program-folder.zip"; exit 1; }
[ ! -e "$MAIN/data" ] && [ ! -e "$MAIN/full-addons" ] && pass main-clean || fail main-clean "data or full-addons in the program folder"
# (audit WINwinpack-4) the English and German dictionaries are in the program folder
[ "$(ls "$MAIN/dictionaries"/*.dic 2>/dev/null | wc -l)" -eq 5 ] && [ -f "$MAIN/dictionaries/licenses/README.txt" ] && pass main-dictionaries \
    || fail main-dictionaries "$(ls "$MAIN/dictionaries"/*.dic 2>/dev/null | wc -l) .dic files"
# (Windows 0.106.0, item 300) the program's text font, Noto Serif, with its license, in fonts\ of the program folder
[ "$(ls "$MAIN/fonts"/NotoSerif-*.ttf 2>/dev/null | wc -l)" -eq 4 ] && [ -f "$MAIN/fonts/OFL.txt" ] && pass main-fonts \
    || fail main-fonts "$(ls "$MAIN/fonts"/NotoSerif-*.ttf 2>/dev/null | wc -l) Noto Serif files"

# ---- the signed packages: every one of the build, none unsigned
bundle="$SIGNED/quillbinder-$ver-windows-update.qbpkg"
# (Windows 0.100.0) the program's parts (packaging/builtin-addons.txt) are in builtin-addons\ of the program folder and inside
# the program update; they are no files of their own, and the full version has only the extra formats and the engines
is_part() { local id; id=$(basename "$1" .qbpkg); id=${id%-windows}; grep -qxF "$id" <(tr -d '\r' < "$ROOT/packaging/builtin-addons.txt"); }
singles=$(for p in $(ls "$SIGNED"/*.qbpkg | grep -v -e '/media-all-formats' -e '/core\.qbpkg$' -e '-windows-update\.qbpkg$'); do is_part "$p" || echo "$p"; done)
fullset=$(for p in $singles; do case "$(basename "$p")" in dictionary-*|transcription-model*) continue ;; esac; echo "$p"; done)
parts=$(ls "$MAIN/builtin-addons"/*.qbpkg 2>/dev/null | wc -l)
[ "$parts" -ge 12 ] && [ -f "$MAIN/builtin-addons/translation-proofreading.qbpkg" ] && pass main-parts \
    || fail main-parts "$parts packages in builtin-addons"
nbuilt=$(ls "$STAGE/packages" | grep -c '\.qbpkg$')
nsigned=$(ls "$SIGNED" | grep -c '\.qbpkg$')
nfull=$(echo $fullset | wc -w)
# (Windows 0.95.0) the update bundle carries every add-on but the spelling dictionaries (packaging/windows/win-ci.sh)
nbundle=$(echo $singles | tr ' ' '\n' | grep -vc '/dictionary-')
[ "$nbuilt" -eq "$nsigned" ] && [ -f "$bundle" ] && [ "$nfull" -ge 4 ] && pass signed-all \
    || fail signed-all "built $nbuilt, signed $nsigned, for the full version $nfull"

if ! python -I "$ROOT/tools/windows-verify-packages.py" "$STAGE/packages" "$SIGNED" >> "$SUM" 2>&1; then
    fail package-verification "signed packages do not match the build or trust anchor"
    exit 1
fi
pass package-verification

# ---- the full version: the program with every signed add-on beside it
cp -r "$MAIN" "$WORK/full/"
FULL="$WORK/full/Quillbinder"
mkdir -p "$FULL/full-addons" && cp $fullset "$FULL/full-addons/"

# ---- zips and setup programs under the build's names (win-setup.sh makes and checks the setup programs)
( cd "$WORK/main" && 7z a -tzip -mx=7 "$WORK/build-names/Quillbinder-$ver-windows-x64.zip" Quillbinder > /dev/null )
( cd "$WORK/full" && 7z a -tzip -mx=7 "$WORK/build-names/Quillbinder-$ver-full-windows-x64.zip" Quillbinder > /dev/null )
bash "$ROOT/packaging/windows/win-setup.sh" "$ver" "$MAIN" "$FULL" "$WORK/build-names" > "$OUT/setup-run.log" 2>&1
src=$?
grep -E '^setup: ' "$OUT/setup-run.log" >> "$SUM"
grep -E '^check ' "$OUT/setup-run.log" | grep -v ': ok$' >> "$SUM"
say "$(grep -E '^checks: ' "$OUT/setup-run.log" | sed 's/^checks:/setup checks:/' || echo 'setup checks: did not finish')"
[ $src -eq 0 ] && pass setup-programs || fail setup-programs "win-setup.sh ended with $src (setup-run.log)"
rm -rf "$MAIN/data" "$FULL/data"

# ---- checks with the program as released (on copies: the portable program keeps its data beside itself)
run() { # <folder> <seconds> <output file> <args...>
    local dir=$1 secs=$2 out=$3
    shift 3
    ( cd "$dir" && QT_QPA_PLATFORM=offscreen timeout "$secs" ./quillbinder.exe "$@" > "$out" 2>&1 )
}
count_addons() { ls -d "$1/data/addons"/*/ 2>/dev/null | wc -l; }
C="$WORK/check"
rm -rf "$C" && mkdir -p "$C/main" "$C/full" && cp -r "$MAIN" "$C/main/" && cp -r "$FULL" "$C/full/"
CM="$C/main/Quillbinder"
CF="$C/full/Quillbinder"

run "$CM" 180 "$OUT/c-selftest.txt" --selftest
rc=$?
[ $rc -eq 0 ] && grep -q 'selftest ok' "$OUT/c-selftest.txt" && pass selftest \
    || fail selftest "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-selftest.txt" | head -c 300)"
run "$CM" 60 "$OUT/c-version.txt" --version
grep -q "$ver" "$OUT/c-version.txt" && pass version || fail version "$(tr '\r\n' '  ' < "$OUT/c-version.txt" | head -c 200)"

# an unsigned package (as the build made it) is refused: nothing is installed
rm -rf "$CM/data"
unsigned=$(for p in $(ls "$STAGE/packages"/*.qbpkg | grep -v -e '/media-all-formats' -e '/core\.qbpkg$' -e '-windows-update\.qbpkg$'); do is_part "$p" || echo "$p"; done | head -1)
run "$CM" 180 "$OUT/c-unsigned.txt" --install "$(cygpath -w "$unsigned")"
rc=$?
# (Windows 0.100.0, audit WINwintest-7) refused for the right reason: a package was tried and the program says it is not signed
# (trial release: an install from the command line does not install the program's own parts first; they come at the first
# start of the window) nothing at all, or only the program's parts
na=$(count_addons "$CM")
[ -n "$unsigned" ] && [ $rc -ne 0 ] && { [ "$na" -eq 0 ] || [ "$na" -eq "$parts" ]; } && grep -qi 'not signed' "$OUT/c-unsigned.txt" && pass unsigned-refused \
    || fail unsigned-refused "rc=$rc add-ons $(count_addons "$CM"); $(tr '\r\n' '  ' < "$OUT/c-unsigned.txt" | head -c 300)"

# the signed bundle goes in without --allow-unsigned: every add-on, and no program update of the same version
rm -rf "$CM/data"
run "$CM" 300 "$OUT/c-bundle.txt" --install "$(cygpath -w "$bundle")"
rc=$?
na=$(count_addons "$CM")
[ $rc -eq 0 ] && { [ "$na" -eq "$nbundle" ] || [ "$na" -eq $((nbundle + parts)) ]; } && pass signed-bundle \
    || fail signed-bundle "rc=$rc add-ons $(count_addons "$CM") of $nbundle; $(tr '\r\n' '  ' < "$OUT/c-bundle.txt" | head -c 400)"
run "$CM" 180 "$OUT/c-selftest2.txt" --selftest
rc=$?
[ $rc -eq 0 ] && grep -q 'selftest ok' "$OUT/c-selftest2.txt" && pass selftest-with-addons \
    || fail selftest-with-addons "rc=$rc $(tr '\r\n' '  ' < "$OUT/c-selftest2.txt" | head -c 300)"

# the full version: its first start installs every add-on (a released program has no switch that ends it, so it is
# stopped after a while; the add-ons are installed before the window is made)
rm -rf "$CF/data"
run "$CF" 90 "$OUT/c-full.txt" --no-restore
rc=$?
marker=$(ls "$CF/data"/full-addons-installed-* 2>/dev/null | wc -l)
[ "$(count_addons "$CF")" -eq $((nfull + parts)) ] && [ "$marker" -eq 1 ] && pass full-first-start \
    || fail full-first-start "rc=$rc add-ons $(count_addons "$CF") of $nfull, marker $marker; $(tr '\r\n' '  ' < "$OUT/c-full.txt" | head -c 300)"
taskkill //F //IM quillbinder.exe > /dev/null 2>&1
rm -rf "$C"

# ---- internal test and support artifacts
cp "$WORK/build-names/Quillbinder-$ver-windows-x64.zip" "$FILES/Quillbinder-$ver$sfx-windows-x64.zip"
cp "$WORK/build-names/Quillbinder-$ver-full-windows-x64.zip" "$FILES/Quillbinder-$ver-full$sfx-windows-x64.zip"
cp "$WORK/build-names/Quillbinder-$ver-windows-x64-setup.exe" "$FILES/Quillbinder-$ver$sfx-windows-x64-setup.exe"
cp "$WORK/build-names/Quillbinder-$ver-full-windows-x64-setup.exe" "$FILES/Quillbinder-$ver-full$sfx-windows-x64-setup.exe"
cp "$bundle" "$FILES/quillbinder-$ver$sfx-windows-update.qbpkg"
cp "$STAGE/Quillbinder-$ver-windows-x64-symbols.zip" "$FILES/Quillbinder-$ver$sfx-windows-x64-symbols.zip"
for p in "$SIGNED"/media-all-formats*.qbpkg; do
    [ -f "$p" ] || continue
    b=$(basename "$p")
    case "$b" in *windows*) cp "$p" "$FILES/$b" ;; *) cp "$p" "$FILES/${b%.qbpkg}-windows.qbpkg" ;; esac
done
# Windows 0.92.0: the program update alone and every add-on as a package of its own (the names all end with
# "-windows", also for add-ons without libraries, so that no name of the Linux release comes twice)
cp "$SIGNED/core.qbpkg" "$FILES/quillbinder-$ver$sfx-windows-program.qbpkg"
for p in $singles; do
    b=$(basename "$p")
    # (Windows 0.100.0) a dictionary keeps its name: the program downloads dictionary-<code>.qbpkg on every system (ai::engineAsset)
    case "$b" in *-windows.qbpkg|dictionary-*) cp "$p" "$FILES/$b" ;; *) cp "$p" "$FILES/${b%.qbpkg}-windows.qbpkg" ;; esac
done
n=$(ls "$FILES" | wc -l)
small=$(find "$FILES" -type f -iname 'quillbinder-*' -size -100k | tr '\n' ' ')
nsingles=$(echo $singles | wc -w)
[ "$n" -ge $((7 + nsingles)) ] && [ -z "$small" ] && [ -f "$FILES/ai-engine-windows.qbpkg" ] && [ -f "$FILES/voice-engine-windows.qbpkg" ] \
    && [ -f "$FILES/handwriting-engine-windows.qbpkg" ] && [ "$(ls "$FILES" | grep -c '^dictionary-[a-z]*\.qbpkg$')" -eq 9 ] && pass files \
    || fail files "$n files (expected at least $((7 + nsingles))); small: $small; engines: $(ls "$FILES" | grep -c 'engine-windows'); dictionaries: $(ls "$FILES" | grep -c '^dictionary-')"
( cd "$FILES" && ls -l ) >> "$SUM"
# Keep the signed package checks above. Stage exactly the installer tested by
# win-setup.sh, only once every check has passed. No feed or signing key here.
if [ "$failed" -eq 0 ]; then
    installer="Quillbinder-$ver-full$sfx-windows-x64-setup.exe"
    source="$WORK/build-names/Quillbinder-$ver-full-windows-x64-setup.exe"
    if cp "$source" "$OUT/files/$installer" && cmp -s "$source" "$OUT/files/$installer" \
        && ( cd "$OUT/files" && sha256sum "$installer" > "$OUT/full-setup.sha256" ); then
        pass full-installer-only
    else
        fail full-installer-only "could not stage the verified full setup"
    fi
fi
say "checks: $ok ok, $failed failed"
if [ $failed -eq 0 ]; then say "result: ok"; else say "result: checks failed"; fi
[ $failed -eq 0 ]
