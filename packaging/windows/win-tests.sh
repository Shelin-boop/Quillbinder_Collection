#!/usr/bin/env bash
# Test suites on the Windows runner (port, W3, 2026-11-08), built with MSVC and run with Qt's Windows
# platform, one at a time with a time limit. Runs in Git Bash (packaging/windows/win-ci.sh) after the build.
#
#   packaging/windows/win-tests.sh <build dir> <Qt dir> <program folder> <results dir>
#
# Prints the test runner's line per suite ("<name> rc=<n> pass=<n> fail=<n> time=<s>s ..."), each
# FAIL line with the suite's name, and at the end "tests: <n> suites, <m> failed". The suites'
# output goes to <results>/tests/<name>.txt.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$1
QT=$2
DIST=$(cd "$3" && pwd)
OUT=$4
mkdir -p "$OUT/tests"
# the suites for Windows; more join as they are made to work here
# Exercise the native binder drag on a fresh desktop before other UI suites
# can leave windows over its drop targets. Keep the same checks and inventory.
SUITES="qb_m6_tests qb_storyarc_tests qb_tests qb_ui_tests qb_fixes_tests qb_w2_tests qb_w3_tests qb_w4_tests qb_w4c_tests qb_v0602_tests qb_v0601_tests qb_v0650_tests qb_v0604_tests qb_v0700_tests qb_fuzz_tests qb_v0811_tests qb_v064_tests qb_v0611_tests qb_v0603_tests qb_v0812_tests qb_v0813_tests qb_v0900_tests qb_v0901_tests qb_v0902_tests qb_v0903_tests qb_v0904_tests qb_m7_tests qb_m8_tests qb_m9_tests qb_v018_tests qb_v0212_tests qb_v0402_tests qb_v0403_tests qb_v0605_tests qb_v0642_tests qb_v0910_tests qb_v0911_tests qb_v0913_tests qb_v0920_tests qb_m10_tests qb_v0930_tests qb_v0930b_tests qb_v0930c_tests qb_v0930d_tests qb_v0930e_tests qb_v0930f_tests qb_saveas_tests qb_notesplain_tests qb_mmoverview_tests qb_v0931_tests qb_v017_tests qb_v0940a_tests qb_v0940b_tests qb_v0940c_tests qb_v0940d_tests qb_v0940e_tests qb_v0950a_tests qb_v0950b_tests qb_v0950c_tests qb_v0950d_tests qb_v0950f_tests qb_v0950g_tests qb_v060_tests qb_v0990b_tests qb_v0990c_tests qb_v0990d_tests qb_v0990e_tests qb_v0990f_tests qb_v0990g_tests qb_v0990h_tests qb_v0990j_tests qb_v0990k_tests qb_v0990l_tests qb_v0990m_tests qb_v0990n_tests qb_v0990o_tests qb_v0100a_tests qb_v0100b_tests qb_v0100c_tests qb_v0100e_tests qb_v0100f_tests qb_v0100g_tests qb_v0100h_tests qb_v0100i_tests qb_v0100j_tests qb_v0100k_tests qb_v0100l_tests qb_v0100n_tests qb_v0100o_tests qb_v0100p_tests qb_v0100r_tests qb_v0100s_tests qb_v0100t_tests qb_v0100u_tests qb_v0100x_tests qb_mmfmt_tests qb_welcdark_tests qb_ls1_tests qb_ls2_tests qb_ls3_tests qb_ls4_tests qb_ls5_tests qb_ls6_tests qb_ls7_tests qb_ls8_tests qb_ls9_tests qb_ls10_tests qb_lsroute_tests qb_sticky_tests qb_wan1_tests qb_wan2_tests qb_wan3_tests qb_v0102a_tests qb_v0103a_tests qb_v0104a_tests qb_v0106w_tests qb_v0105a_tests qb_v0105b_tests qb_v0106a_tests qb_v0108a_tests qb_v0108b_tests qb_v0109a_tests qb_v0109b_tests qb_v1000a_tests qb_v1000b_tests qb_v1100a_tests qb_v1100t_tests qb_v1100z_tests qb_translator_tests qb_v0106c_tests qb_m12_tests qb_v021_tests qb_v0211_tests qb_v040_tests qb_v0401_tests qb_v050_tests qb_v0111r_tests qb_v1101l_tests qb_v0111q_tests qb_v0111b_tests qb_v0111f_tests qb_v0111i_tests qb_v0111n_tests qb_v0112n_tests qb_v0113k_tests qb_v0113u_tests qb_v0113c_tests qb_v0113d_tests qb_v0113s_tests qb_v0114c_tests qb_v0114s_tests qb_v0114r_tests qb_v0114o_tests qb_v0114f_tests qb_v0114b_tests qb_v0114e_tests qb_v0113n_tests qb_v0112p_tests qb_v0112h_tests qb_v0112r_tests qb_v0112b_tests qb_v0112g_tests qb_v0115w_tests qb_v0115b_tests qb_v0115k_tests qb_v0115a_tests qb_v0115t_tests qb_v0115j_tests qb_v0116s_tests qb_v0116r_tests qb_v0116w_tests qb_v0116g_tests qb_v0116t_tests qb_v0116e_tests"
# W4a (2026-11-11): suites written for Linux after W3, run to see where they stand on Windows; their failures are
# reported ("explore") but do not count for the result until they are made to work here and move up to SUITES
# (v0810 is left out: it needs the Linux fault shim, tests/faultshim.cpp, an LD_PRELOAD library)
# W4c (2026-11-12): v0650, v0604 and v0700 counted (their failures were Linux assumptions of the tests: /proc, a shell
# script, CRLF, the runner's own settings file, a file walk that hung on Windows' file order); fuzz, v0811, v064, v0611
# and v0603, which passed in every run since W4a, counted too. New suites written for Linux start here again.
# 0.90.4 (2026-11-13): the six suites of 0.81.2 to 0.90.3 and the new v0904 are counted above (the Scrivener format,
# the usability items, the theme list, backups and sync programs, the Windows requirements). The other Linux suites
# were tried once (run of f1934fe; the writer's choice: those that pass unchanged are counted, the rest stay Linux only
# and are listed). Passed unchanged and counted since: m7, m8, m9, v018, v0212, v0402, v0403, v0605, v0642.
# Not passing as they are, and why (nothing here was changed for them):
#   m6     paper sizes: the test expects A4, the runner's region gives US Letter
#   m10    the writing tools' packages are looked for under their Linux names (build/addons-dist/tool-*.qbpkg); the
#          test then ends with a crash of its own
#   m11    Media Playback as the Linux add-on (PipeWire, FFmpeg in the add-on, .so files)
#   m12    the importers' packages under their Linux names; ran into the 5 minute limit
#   m13    the menu audit: four menu places of add-ons that the run does not install; ran into the 5 minute limit
#   m14    printing into PDF files read with poppler's tools; ran into the 5 minute limit
#   v017   one mind map check (a board of its own for another document)
#   v019   not built: POSIX only (sys/resource.h; crash reports and signals as Linux has them)
#   v020   not built: POSIX only (sys/socket.h)
#   v021   the list of General's parts has "This Computer" on Windows
#   v0211  three checks that choose a font the runner does not have in that form
#   v040   the license list and the trash as Linux has them (.so names, the desktop's trash folder)
#   v0401  font designs separated through fontconfig (Linux's way; Windows lists each design as a family, see v0904)
#   v050   the split of the Linux media add-ons and the source list of Ubuntu's packages
#   v061   Speech Transcription as the Linux add-on (PulseAudio, Vulkan through Mesa, .so files)
#   v062   the first start's backup page (Windows has no standard backup folder) and a PDF read with poppler's tools
#   v0641  all 25 checks it reached passed; typing in the 1,000-row table ran into the 5 minute limit
#   v0810, audit1  not tried: they start child runs with the Linux fault library (tests/faultshim.cpp, LD_PRELOAD)
# Windows 0.100.0: not on Windows, and why:
#   secwatch, deps, verlines, addonentry, stshard, models5, models6, v0100q  Python checks of the repository's
#          tools, pins and workflow files, not of the program: the same files on every system, checked by Linux's full test
#   v0100d not built: the key store's wait on the session bus (KWallet, the Secret Service); Windows' Credential Manager
#          answers inside the program and has no such wait
# 0.91.0 (2026-11-13): v0910 (backups straight in the backup folder, the seven toolbars and the icon bar) passed its
# first run here (run of 1614366, 32 checks) and is counted above.
# 0.91.1 (2026-11-14): v0911 (toolbars rearranged freely) passed here (run of 447b9cd, 42 checks; its first run had one
# failure of the test itself: a settings file read as NativeFormat, which is the registry on Windows) and is counted above.
# Windows 0.91.3 (2026-11-15): v0913 (add-on keys and certificates, the official add-ons' tools) is counted from its
# first run here (one full run less; a failure fails the run all the same); it runs python3 and openssl as the release
# workflow does (python3 is given the runner's Python below).
# Windows 0.92.0 (2026-11-20): v0920 (the fixed mind map, the shown lock, the check for updates with its Windows
# hand-over to the setup program, the backups' names with an ID, checked copies) is counted from its first run here.
# v017 and m10 are looked at again ("explore": reported, not counted): v017's mind map check, because 0.92.0 changed
# the mind map, and m10's own crash, which was never examined (run of f7bb321: the suite used a writing tool that was
# not loaded, because it looked for the tools' packages under their Linux names; it takes the Windows packages now).
# v0913 leaves out its check of an Android package on Windows (its stand-in for readelf is a shell script).
# Windows 0.93.0: m10 counted (its 77 checks passed in every run since 2026-11-20); the suites of Linux 0.93.0 counted from
# their first run here, as v0913 and v0920 were: v0930 (its child runs with the fault library are Linux only: built
# without QB_FAULT_SHIM), v0930b to v0930f, saveas, notesplain, mmoverview. The Python suites of 0.93.0 (deps: the Linux
# dependency packs; verlines: the version lines in CMakeLists.txt; secwatch) check the repository's files and run on
# Linux only. v017 stays here until item 19 (the mind map's background shapes in the MSVC build) is settled.
# Windows 0.93.1: v0931 counted from its first run here (the generic font names, with checks of its own for Windows: to-do
# item 56; the bounded plain texts; System Information's new lines); the Python suite addonentry runs on Linux only.
# Windows 0.94.0: v017 counted again (to-do item 32: the inspector follows the binder's choice; fixed in shared code in
# 0.94.0); the suites of Linux 0.94.0 counted from their first run here: v0940a to v0940e (v0940b leaves out the
# AppImage's move and the application menu of the Linux desktop: Windows has neither).
# Windows 0.95.0: the suites of Linux 0.95.0 counted from their first run here: v0950a to v0950d, v0950f, v0950g (v0950b
# leaves out the AppImage's move and menu entry; v0950g stages and installs the nine dictionary add-ons here too).
# Windows 0.100.0 (first full run): the suites of 0.99.0 and 0.100.0, tried here once; those that pass, or pass after a
# Windows fix, move up to SUITES, the rest get their reason in the list above. After the second full run all of them are
# counted. Their checks that are Linux's own and have a Windows form here: v0990e (the key ring's POSIX modes: on Windows
# the data folder's access list; readelf and nm: dumpbin), v0990h (the engines' release v<version>-windows-<label> and
# <id>-windows.qbpkg; the Linux package recipes addons/<id>/stage.sh: Windows makes them with win-addons.sh), v0990d (the
# outside converter is a shell script: its Cancel check stays Unix's), v0990l (the upright window as tall as the
# screen allows), v0930e and v060 (the README's links of each system; CR LF in the checkout), ls3 and ls4 (links made with
# mklink: a symbolic link to a folder, or a junction, which Live Sync refuses as well).
# 1.0 (card L): lsx (Live Sync between two machines): on GitHub a Windows machine reaches no machine of another system. Windows 0.111.0: run
# by its name only (QB_WIN_SUITES), as two Windows programs; the program is kept in the results, so that it can be run against the same
# suite of the Linux line, one project between the two systems.
# Windows 0.104.0: the suites of Linux 0.102.0 to 0.104.0 tried here once ("explore": reported, not counted): v0102a (45 checks)
# and v0103a (57) passed their first run and are counted; v0104a is counted with its Windows forms (no AppImage, the settings
# file in data\settings, no cache outside the program folder, the program folder in Uninstall's plan)
# Windows 0.106.0 (item 301): every suite Linux runs and Windows did not count, tried here first ("explore") to see what each
# needs in its Windows form; each moves up to SUITES with that form
# (the first round's passes moved up to SUITES: v0105a, v0105b, v0106a, v0106c, m6, m12, v021, v0211, v040, v0401, v050)
# Windows 0.111.0: the suites of Linux 0.111.0 counted from their first run here: v0111r, v1101l, v0111q, v0111b, v0111f (with checks of
# Windows' own fonts), v0111i, and v0111n with the writer's side alone (the server for a NAS is a Linux program). lsr stays Linux only
# (its simulated network replaces functions of the Linux C library).
# Windows 0.112.0: v0112n (encrypted projects on a server) with the writer's side, and two parts of Windows' own: files that are open
# elsewhere, and which network adapters count as the home network.
# Windows 0.116.0: the suites of Linux 0.116.0 counted from their first run here: v0116s (the world of a series, with two parts of Windows'
# own: a book on a computer that is off, and files that another program holds open), v0116r (the revision pass), v0116w, v0116g, v0116t (who
# appears where, the plot grid, the story timeline), v0116e (the example project). v0116h needs the server for a NAS: Linux only.
EXPLORE="qb_v0106b_tests qb_m11_tests qb_m13_tests qb_m14_tests qb_v019_tests qb_v020_tests qb_v061_tests qb_v062_tests qb_v0641_tests qb_v0810_tests qb_audit1_tests"
# D2 (Windows 0.91.3): QB_WIN_SUITES (packaging/windows/win-ci.sh, from "[suites: ...]" in a commit message) runs only
# the suites it names, as the runner prints them (qb_tests, ui, v0913 ...); a name of no suite fails the run
if [ -n "${QB_WIN_SUITES:-}" ]; then
    keep=""
    keepx=""
    unknown=""
    for want in $QB_WIN_SUITES; do
        found=0
        for s in $SUITES $EXPLORE; do
            n=${s#qb_}; n=${n%_tests}; [ "$n" = "tests" ] && n=qb_tests
            if [ "$n" = "$want" ]; then
                found=1
                case " $EXPLORE " in *" $s "*) keepx="$keepx $s" ;; *) keep="$keep $s" ;; esac
            fi
        done
        [ "$want" = lsx ] && found=1 && keep="$keep qb_lsx_tests"
        [ $found -eq 1 ] || unknown="$unknown $want"
    done
    SUITES=$(echo $keep)
    EXPLORE=$(echo $keepx)
    echo "suites of this run: $SUITES $EXPLORE"
    if [ -n "$unknown" ]; then
        echo "tests: unknown suite names:$unknown"
        exit 1
    fi
fi
# 2026-12-17 (the user: the suites spread over several GitHub machines): QB_WIN_SHARD="<i>/<n>" (windows.yml) keeps every
# n-th suite, from the i-th (0-based), so that n machines share them; every suite runs on exactly one of them
if [ -n "${QB_WIN_SHARD:-}" ]; then
    si=${QB_WIN_SHARD%/*}
    sn=${QB_WIN_SHARD#*/}
    keep=""
    keepx=""
    k=0
    for s in $SUITES; do [ $((k % sn)) -eq "$si" ] && keep="$keep $s"; k=$((k + 1)); done
    for s in $EXPLORE; do [ $((k % sn)) -eq "$si" ] && keepx="$keepx $s"; k=$((k + 1)); done
    SUITES=$(echo $keep)
    EXPLORE=$(echo $keepx)
    echo "shard $QB_WIN_SHARD: $SUITES $EXPLORE"
fi
# the restore of a sparse 2.3 GB file (v0810) and the 4.3 GB backup (v020): not on the runner's disk
export QB_SKIP_BIG_BACKUP=1

cmake --build "$BUILD" --target $SUITES $EXPLORE -- -k 0 > "$OUT/tests-build.log" 2>&1
brc=$?
grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK|FAILED:' "$OUT/tests-build.log" | sort -u > "$OUT/tests-errors.txt"
echo "tests build: rc=$brc, failed files $(grep -c '^FAILED:' "$OUT/tests-errors.txt")"

# the fonts the Linux test runs see (DejaVu, Carlito, Caladea, FreeSerif, from Ubuntu 24.04's packages), installed
# for the whole runner: many checks name these families, and Windows would put another font in their place.
# QB_TEST_FONTS_ZIP names their archive (the workflows' job "test-fonts" makes it; since Windows 0.92.0 that is the
# only way: no archive is kept on a branch any more).
fonts="$OUT/test-fonts"
rm -rf "$fonts" && mkdir -p "$fonts"
have_fonts=0
if [ -n "${QB_TEST_FONTS_ZIP:-}" ]; then
    cp "$(cygpath -u "$QB_TEST_FONTS_ZIP")" "$fonts/f.zip" 2> /dev/null && have_fonts=1
fi
if [ $have_fonts -eq 1 ]; then
    ( cd "$fonts" && 7z x -y f.zip > /dev/null )
    cat > "$fonts/install.ps1" <<'PS'
param([string]$dir)
Add-Type -Name F -Namespace W -MemberDefinition '[DllImport("gdi32.dll", CharSet=CharSet.Unicode)] public static extern int AddFontResourceW(string f);'
$reg = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts'
$n = 0
Get-ChildItem -Path $dir -Filter *.ttf | ForEach-Object {
    $to = Join-Path $env:WINDIR ('Fonts\' + $_.Name)
    Copy-Item $_.FullName $to -Force
    $face = (New-Object -ComObject Shell.Application).NameSpace($_.DirectoryName).ParseName($_.Name).ExtendedProperty('System.Title')
    if (-not $face) { $face = $_.BaseName }
    New-ItemProperty -Path $reg -Name ($face + ' (TrueType)') -Value $_.Name -PropertyType String -Force | Out-Null
    [void][W.F]::AddFontResourceW($to)
    $n++
}
"fonts installed: $n"
PS
    powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$fonts/install.ps1")" "$(cygpath -w "$fonts/test-fonts")"
else
    echo "test fonts: not fetched (checks that name DejaVu, Carlito ... will see other fonts)"
fi
rm -rf "$fonts"

# the runner's screen is 1024 x 768, smaller than the windows of many checks (1400 x 950): an
# attempt at 1920 x 1080 (packaging/windows/win-screen.sh); the line says what the screen is afterwards
bash "$ROOT/packaging/windows/win-screen.sh"

# the dictionaries beside the test programs (the program finds them beside itself)
rm -rf "$BUILD/tests/dictionaries" && cp -r "$DIST/dictionaries" "$BUILD/tests/dictionaries"
export PATH="$(cygpath -u "$QT")/bin:$PATH"
export QB_TEST_DICTIONARIES="$(cygpath -w "$DIST/dictionaries")"
export QT_QPA_PLATFORM=windows
# Windows 0.91.3: the suites that run Python call it "python3" as on Linux; the runner's Python has only python.exe,
# so a copy named python3.exe goes beside it (a Windows program looks a name up with ".exe" only)
if ! python3 -c 'import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)' > /dev/null 2>&1; then
    pydir=$(python -c 'import os, sys; print(os.path.dirname(sys.executable))' 2> /dev/null | tr -d '\r')
    [ -n "$pydir" ] && pydir=$(cygpath -u "$pydir")
    if [ -n "$pydir" ] && [ -f "$pydir/python.exe" ]; then
        cp "$pydir/python.exe" "$pydir/python3.exe" && echo "python3: a copy of $pydir/python.exe"
    fi
fi
echo "python3 for the suites: $(python3 --version 2>&1 | tr -d '\r'); openssl: $(openssl version 2>&1 | tr -d '\r') ($(command -v openssl))"
# Windows 0.106.0 (item 301): poppler's PDF tools (pdftotext, pdfinfo, pdffonts, pdfimages, pdftoppm), which the PDF checks of
# m14, v062 and the compile checks read with on Linux: MSYS2's build on the runner's own MSYS2 (C:\msys64), at the end of the PATH
# so that nothing of MSYS2 comes before Qt or the program's libraries
# (the second round: Git for Windows brings Xpdf's pdftotext alone, so a check for pdftotext found it and left out poppler's other
# tools: pdfinfo is what is looked for; Git's pdftotext stays first in the PATH)
if ! command -v pdfinfo > /dev/null 2>&1 && [ -x /c/msys64/usr/bin/bash.exe ]; then
    /c/msys64/usr/bin/bash.exe -lc 'pacman -S --noconfirm --needed mingw-w64-ucrt-x86_64-poppler unzip' > "$OUT/poppler.log" 2>&1 \
        || echo "poppler: the install failed ($(tail -n 2 "$OUT/poppler.log" | tr -d '\r' | tr '\n' ' '))"
    [ -x /c/msys64/ucrt64/bin/pdfinfo.exe ] && export PATH="$PATH:/c/msys64/ucrt64/bin"
fi
# (and Info-ZIP's unzip, with which v062 reads the Word and e-book files as on Linux; MSYS2's, at the end of the PATH)
if ! command -v unzip > /dev/null 2>&1 && [ -x /c/msys64/usr/bin/unzip.exe ]; then
    mkdir -p "$OUT/msys-tools" && cp /c/msys64/usr/bin/unzip.exe "$OUT/msys-tools/" && cp /c/msys64/usr/bin/msys-*.dll "$OUT/msys-tools/" 2>/dev/null
    export PATH="$PATH:$OUT/msys-tools"
fi
echo "unzip for the suites: $(command -v unzip || echo none)"
for t in pdftotext pdfinfo pdfimages pdffonts pdftoppm; do echo "PDF tool $t: $(command -v $t || echo none) $($t -v 2>&1 | head -n 1 | tr -d '\r')"; done
# (Windows 0.106.0, item 301) whisper.cpp's empty test models for v061's model header checks: from whisper.cpp's sources of the
# version the builds use (win-whisper.sh's tag), as tools/get-whisper.sh keeps them on Linux
WTAG=$(sed -n 's/^COMMIT=//p' "$ROOT/packaging/windows/win-whisper.sh" | head -1)
mkdir -p "$OUT/whisper-test-models"
for m in tiny small medium; do
    [ -s "$OUT/whisper-test-models/for-tests-ggml-$m.bin" ] || curl -fsSL --retry 3 -o "$OUT/whisper-test-models/for-tests-ggml-$m.bin" \
        "https://raw.githubusercontent.com/ggml-org/whisper.cpp/$WTAG/models/for-tests-ggml-$m.bin" || rm -f "$OUT/whisper-test-models/for-tests-ggml-$m.bin"
done
[ -s "$OUT/whisper-test-models/for-tests-ggml-tiny.bin" ] && export QB_WHISPER_TEST_MODELS="$(cygpath -w "$OUT/whisper-test-models")"
echo "whisper.cpp's test models: $(ls "$OUT/whisper-test-models" | wc -l) ($WTAG)"
echo "PDF tools for the suites: $(command -v pdftotext || echo none) $(pdftotext -v 2>&1 | head -n 1 | tr -d '\r')"
# W4b: as the Linux runner does, no first start questions (the portable program's backup folder question is one)
export QB_SKIP_FIRST_START=1
# W4c (2026-11-12): the Windows add-on "Speech Transcription" of this run for qb_w4c_tests, and whisper.cpp's smallest
# model for its real recognition (ggml-tiny.bin, 77,691,713 bytes, SHA-256 checked; downloaded 2026-11-12 from
# whisper.cpp's model files on Hugging Face, cached by the workflow in .models)
export QB_TEST_ADDONS_DIR="$(cygpath -m "$OUT/addons")"   # v0650's scratch pad (W4c)
if [ -f "$OUT/addons/speech-transcription-windows.qbpkg" ]; then
    export QB_TEST_SPEECH_PACKAGE="$(cygpath -w "$OUT/addons/speech-transcription-windows.qbpkg")"
fi
TINY="$ROOT/.models/ggml-tiny.bin"
TINY_SHA=be07e048e1e599ad46341c8d2a135645097a538221678b7acdd1b1919c6e1b21
if ! echo "$TINY_SHA  $TINY" | sha256sum -c --quiet > /dev/null 2>&1; then
    mkdir -p "$ROOT/.models"
    curl -sSL --retry 3 -o "$TINY" https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-tiny.bin || true
fi
if echo "$TINY_SHA  $TINY" | sha256sum -c --quiet > /dev/null 2>&1; then
    export QB_SPEECH_MODEL_FILE="$(cygpath -w "$TINY")"
    echo "speech model for the tests: ggml-tiny.bin"
else
    echo "speech model for the tests: not fetched (the real recognition checks of w4c are not run)"
fi
# (2027-01-02) The complete run of 0.116.0 was ended by GitHub's limit of 330 minutes and left nothing, not even which suite stood still. So: a
# suite that stands still is photographed, says its last line and what windows are open, and ends with everything it started; a file that
# a suite filled without end is cut; and when the time is up, the suites that are left are named as not run, so that only they run again.
look_at_it() { # <suite> <name>, while it still stands: a picture of the screen, and the open windows into $WINDOWS
    timeout 60 powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms,System.Drawing; \$r = [System.Windows.Forms.SystemInformation]::VirtualScreen; \$b = New-Object System.Drawing.Bitmap \$r.Width, \$r.Height; \$g = [System.Drawing.Graphics]::FromImage(\$b); \$g.CopyFromScreen(\$r.Left, \$r.Top, 0, 0, \$b.Size); \$b.Save('$(cygpath -w "$OUT/tests")\\stood-still-$2.png')" > /dev/null 2>&1
    WINDOWS=$(timeout 60 powershell -NoProfile -Command "Get-Process | Where-Object { \$_.MainWindowTitle } | ForEach-Object { \$_.ProcessName + ': ' + \$_.MainWindowTitle }" 2> /dev/null | tr -d '\r' | paste -sd'|' | cut -c1-280)
}
BEGAN=$(date +%s)
MINUTES=${QB_WIN_TESTS_MINUTES:-215}
n=0
bad=0
xbad=0
for s in $SUITES $EXPLORE; do
    explore=0
    case " $EXPLORE " in *" $s "*) explore=1 ;; esac
    name=${s#qb_}
    name=${name%_tests}
    [ "$name" = "tests" ] && name=qb_tests
    exe="$BUILD/tests/$s.exe"
    n=$((n + 1))
    if [ ! -f "$exe" ]; then
        echo "$name rc=- not built$([ $explore -eq 1 ] && echo ' (explore)')"
        if [ $explore -eq 1 ]; then xbad=$((xbad + 1)); else bad=$((bad + 1)); fi
        continue
    fi
    if [ $(( $(date +%s) - BEGAN )) -gt $(( MINUTES * 60 )) ]; then
        echo "$name rc=- not run: the time was up$([ $explore -eq 1 ] && echo ' (explore)')"
        if [ $explore -eq 1 ]; then xbad=$((xbad + 1)); else bad=$((bad + 1)); fi
        continue
    fi
    shots="$OUT/tests/shots-$name"
    mkdir -p "$shots"
    # W4b: a data folder of its own for each suite (the portable program would use build\tests\data for all, and the
    # program it starts, build\data); the child processes get it too
    rm -rf "$BUILD/tests/data-$name"
    export QB_DATA_DIR="$(cygpath -m "$(cd "$BUILD/tests" && pwd)/data-$name")" # absolute: the suites run in build\tests
    unset QB_AI_ENGINE_LIB QB_LS_TRACE
    # (Windows 0.100.0) Live Sync's suites with several services in one process: the services' trace in the suite's text
    case "$name" in ls1|ls5|ls9|ls10|v0100u|v1101l|v0111q|v0111f|v0112n|v0113s) export QB_LS_TRACE=1 ;; esac
    # W4c: the speech add-on's suite in a data folder named with letters outside ASCII (as C:\Users\Jürgen\...)
    if [ "$name" = w4c ]; then
        rm -rf "$BUILD/tests/data-$name Prüfung Ä ß Проверка"
        export QB_DATA_DIR="$QB_DATA_DIR Prüfung Ä ß Проверка"   # (Windows 0.100.0: Cyrillic, outside code page 1252)
        # (Windows 0.100.0) recognition through the AI engine built with the program (qbai.dll and the engine pack's DLLs)
        # (absolute: the suite runs in build\tests; run 4 gave a relative path, which did not lead to the engine from there)
        [ -f "$BUILD/qbai/qbai.dll" ] && export QB_AI_ENGINE_LIB="$(cygpath -w "$(cd "$BUILD" && pwd)/qbai/qbai.dll")"
    fi
    start=$(date +%s)
    limit=600
    case "$name" in v0641|m13|v0113s) limit=900 ;; esac   # (the long ones: up to 515 s, 280 s and 190 s in 0.115.0)
    # W4a: an explore suite that hangs (v0700 in run 5) cost 5 minutes, not 15; Windows 0.106.0 (item 301): the explore suites get
    # the counted ones' 15 minutes (m12, m13, m14 and v0641 ran into the 5 minutes in the phase's first run)
    ( cd "$BUILD/tests" && exec timeout $((limit + 130)) "./$s.exe" "$(cygpath -w "$shots")" > "$OUT/tests/$name.txt" 2>&1 ) &
    pid=$!
    still=0
    while kill -0 $pid 2> /dev/null; do
        sleep 0.5
        if [ $(( $(date +%s) - start )) -ge $limit ]; then still=1; break; fi
    done
    if [ $still -eq 1 ]; then
        look_at_it "$s" "$name"
        taskkill //F //T //IM "$s.exe" > /dev/null 2>&1
        kill $pid 2> /dev/null
    fi
    wait $pid
    rc=$?
    if [ "$(wc -c < "$OUT/tests/$name.txt")" -gt 60000000 ]; then
        { head -c 20000000 "$OUT/tests/$name.txt"; printf '\n... (cut: %s bytes)\n' "$(wc -c < "$OUT/tests/$name.txt")"; tail -c 2000000 "$OUT/tests/$name.txt"; } > "$OUT/tests/cut.tmp"
        mv -f "$OUT/tests/cut.tmp" "$OUT/tests/$name.txt"
    fi
    if [ $still -eq 1 ]; then
        rc=124
        last=$(tail -c 2000 "$OUT/tests/$name.txt" | tr -d '\r' | grep -v '^ *$' | tail -n 1 | cut -c1-200)
        printf '\nFAIL  (it stood still and was ended after %s s; its last line: %s)\n      windows: %s\n' "$limit" "$last" "$WINDOWS" >> "$OUT/tests/$name.txt"
    fi
    t=$(( $(date +%s) - start ))
    # (Windows 0.100.0) a program that does not start at all (127: a DLL it needs is not found): name the missing DLLs
    if [ $rc -eq 127 ] && [ ! -s "$OUT/tests/$name.txt" ] && command -v dumpbin.exe > /dev/null; then
        for dll in $(dumpbin.exe -nologo -dependents "$(cygpath -w "$exe")" | tr -d '\r' | grep -iE '^ +[^ ]+\.dll$' | grep -viE '^ *api-ms-'); do
            [ -f "$BUILD/tests/$dll" ] || [ -f "$(cygpath -u "$QT")/bin/$dll" ] || [ -f "/c/Windows/System32/$dll" ] \
                || echo "missing DLL: $dll" >> "$OUT/tests/$name.txt"
        done
        # (Windows 0.100.0, run 3: no DLL was missing) Windows' own reason, and what Defender found lately
        # (run 4: cmd said nothing) the exit status in hex: C0000135 a DLL not found, C0000139 an entry point missing in a DLL,
        # C000007B a DLL of the wrong kind
        ( cd "$BUILD/tests" && timeout 120 powershell -NoProfile -Command "\$p = Start-Process -FilePath '.\\$s.exe' -ArgumentList '$(cygpath -w "$shots")' -NoNewWindow -PassThru -Wait; 'exit status: 0x{0:X8}' -f \$p.ExitCode" 2>&1 | head -5 | sed 's/^/start: /' ) >> "$OUT/tests/$name.txt"
        powershell -NoProfile -Command "Get-MpThreatDetection | Sort-Object InitialDetectionTime | Select-Object -Last 3 | ForEach-Object { \$_.InitialDetectionTime.ToString('s') + ' ' + (\$_.Resources -join ',') }" 2>&1 \
            | head -5 | sed 's/^/defender: /' >> "$OUT/tests/$name.txt"
        ls -la "$exe" | sed 's/^/file: /' >> "$OUT/tests/$name.txt"
    fi
    out=$(tr -d '\r' < "$OUT/tests/$name.txt")
    pass=$(grep -c '^PASS' <<< "$out")
    fail=$(grep -c '^FAIL' <<< "$out")
    last=$(grep -E '[0-9]+ failure\(s\)' <<< "$out" | tail -1)
    echo "$name rc=$rc pass=$pass fail=$fail time=${t}s ${last:-no end line}$([ $explore -eq 1 ] && echo ' (explore)')"
    # (Windows 0.110.0) with what the check says about it, the indented line after it: the full logs are in the artifact only
    awk '/^FAIL/ { if (f != "") print f; f = $0; next } f != "" { if (/^      /) f = f " [" substr($0, 7, 300) "]"; print f; f = "" } END { if (f != "") print f }' \
        <<< "$out" | head -40 | sed "s/^/  $name /"
    # (Windows 0.100.0, audit WINwintest-4) a suite counts as passed only with exit status 0, its end line "0 failure(s)" and
    # at least one check; ending early with status 0 is a failure too
    if [ $rc -ne 0 ] || ! grep -qE "(^|[^0-9])0 failure\\(s\\)" <<< "$last" || [ "$pass" -eq 0 ]; then
        [ $rc -eq 0 ] && echo "  $name: counted as failed (end line: ${last:-none}, checks passed: $pass)"
        if [ $explore -eq 1 ]; then xbad=$((xbad + 1)); else bad=$((bad + 1)); fi
    fi
    [ "$name" = lsx ] && cp "$exe" "$OUT/"   # (Windows 0.111.0: for the check with another system, see above)
    # screenshots stay small: only the first 30 of a suite
    ls "$shots" 2>/dev/null | tail -n +31 | while read -r f; do rm -f "$shots/$f"; done
done
( cd "$OUT/tests" && 7z a -tzip ../test-output.zip . > /dev/null ) && rm -rf "$OUT/tests"
echo "tests: $n suites, $bad failed (explore: $xbad of $(echo $EXPLORE | wc -w) with failures)"
# the build of an explore suite may fail without failing the run: only the counted suites' files decide
cbad=0
for s in $SUITES; do [ -f "$BUILD/tests/$s.exe" ] || cbad=1; done
[ $bad -eq 0 ] && [ $cbad -eq 0 ]
