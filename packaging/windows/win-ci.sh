#!/usr/bin/env bash
# Windows build on GitHub Actions (.github/workflows/windows.yml, port steps W1 and W2, 2026-11-07).
# W2: the writing tools, importers and Media Playback as Windows add-ons (packaging/windows/win-addons.sh), a
# program update package, the symbols file (.pdb), and the checks of packaging/windows/win-check.sh.
# W4a (2026-11-11): Qt 6.12.0, runtime win64-qt6.12-msvc-r1 (Windows 0.93.0: Qt 6.12.1, -r2). W4c (2026-11-12): whisper.cpp (packaging/windows/win-whisper.sh)
# and the add-on "Speech Transcription".
# Runs in Git Bash on the runner after Qt, MSVC's environment, vcpkg and sccache are set up.
# Never stops at the first failure: every step writes its result into results/, which the
# workflow puts on the pre-release "win-ci", where a Claude session can read it (the session
# cannot read the Actions API).
#
#   packaging/windows/win-ci.sh <results dir>
set -u
OUT=${1:-results}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SUM="$OUT/summary.txt"
: > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
# (Windows 0.106.0, item 300) the program's text font into <dir>: the four Noto Serif files, each checked by its SHA-256
qb_fonts() {
  # (the Windows checkout has CR LF line ends: the list without its CRs)
  ( cd packaging/windows/fonts && tr -d '\r' < fonts.sha256 | sha256sum -c --quiet - ) || return 1
  mkdir -p "$1" && cp packaging/windows/fonts/NotoSerif-*.ttf packaging/windows/fonts/OFL.txt "$1/"
}

# 0.91.1 (2026-11-14, the first public Windows files): QB_WIN_STAGE=release builds what a public release needs and
# stops before the checks and tests, which need the test switches: the program without test switches (so it
# refuses unsigned packages, as a released Linux program does), the program update, the add-ons and the update
# bundle, all unsigned yet, in <results>/stage. packaging/windows/win-release.sh goes on once they are signed
# (.github/workflows/release-windows.yml). Without the variable: the test build of a work branch, as before.
STAGE=${QB_WIN_STAGE:-test}
if [ "$STAGE" = release ]; then
  SWITCHES="-DQB_BUILD_TESTS=OFF -DQB_TEST_SWITCHES=OFF"
else
  # (Windows 0.100.0) with the system test's program (built on its own below; outside the default target on Windows)
  SWITCHES="-DQB_BUILD_TESTS=ON -DQB_TEST_SWITCHES=ON -DQB_SYSTEM_TEST_WINDOWS=ON"
fi

# Windows 0.91.3 (2026-11-15, working rules section 10, decision D2): while a Windows job is still fixing, the commit
# message of a push may choose what runs (the workflow hands it over in QB_WIN_SWITCHES):
#   [build-only]          build, pack and self-test; no checks, no tests (QB_WIN_ONLY=build does the same: the run on
#                         main after a Windows merge, which only fills the caches for the next branch)
#   [suites: v0913 w4]    the program checks and only these suites (named as the runner prints them); "setup" and
#                         "layout" in the list add those checks
# A switch counts only on a line of its own (the first run of win/0.91.3 became build-only because its message named
# the switch in a sentence). Without a switch everything runs, as before; the last run before a Windows pull request
# is merged runs everything.
SWITCHES_TEXT=$(printf '%s\n' "${QB_WIN_SWITCHES:-}" | tr -d '\r' | sed 's/^[[:space:]]*//; s/[[:space:]]*$//')
ONLY=${QB_WIN_ONLY:-}
grep -qxF '[build-only]' <<< "$SWITCHES_TEXT" && ONLY=build
PICK=""
line=$(grep -E '^\[suites:[^]]*\]$' <<< "$SWITCHES_TEXT" | head -1)
if [ -z "$ONLY" ] && [ -n "$line" ]; then
  PICK=$(echo "$line" | sed 's/^\[suites://; s/\]$//' | tr ',' ' ' | xargs)
  [ -n "$PICK" ] && ONLY=suites
fi
picked() { case " $PICK " in *" $1 "*) return 0 ;; *) return 1 ;; esac; }

ver=$(sed -n 's/^set(APP_VERSION_WINDOWS "\(.*\)")/\1/p' CMakeLists.txt)   # 0.93.0: Windows' own version line
say "run: ${ONLY:-full}${PICK:+ ($PICK)}"
say "commit: ${GITHUB_SHA:-local}"
say "version: $ver"
say "qt: ${QT_ROOT_DIR:-unknown}"
say "msvc: ${VCToolsVersion:-unknown}"
say "triplet: ${VCPKG_TRIPLET:-unknown}"

QT=$(cygpath -m "$QT_ROOT_DIR")
VCPKG=$(cygpath -m "$VCPKG_INSTALLATION_ROOT")

# the pins of the ready-made packs (Windows 0.93.0: packaging/windows/win-packs.txt, one list for windows.yml and
# release-windows.yml; QB_WIN_PACKS, when set, wins)
if [ -z "${QB_WIN_PACKS:-}" ] && [ -f packaging/windows/win-packs.txt ]; then
  export QB_WIN_PACKS="$(grep -v '^[[:space:]]*#' packaging/windows/win-packs.txt)"
fi

# ---- the engines' and the encryption's packs (Windows 0.100.0): crypto (RNP, Botan; QB_CRYPTO_DIR), aiengine (ggml with
# Vulkan, whisper.cpp, qwentts.cpp, Sonic; QB_AI_ENGINE_DIR; it also has whisper.cpp's test recording, so QB_WHISPER_DIR
# points to it: the old processor-only whisper.cpp of win-whisper.sh is no longer used), onnxruntime (QB_ONNXRUNTIME_DIR)
# and espeak (QB_ESPEAK_DIR). They are built and published only by .github/workflows/windows-packs.yml; a pack that
# win-packs.txt does not pin is missing here, and a run without all four cannot say "result: ok".
MISSING_PACKS=""
getpack() { # <name> <variable>
    local d="$PWD/.pack-$1"
    rm -rf "$d"
    if bash packaging/windows/win-deps-pack.sh get "$1" "$d" > "$OUT/$1-pack.log" 2>&1; then
        export "$2=$(cygpath -m "$d")"
        say "$1: $(head -1 "$d/version.txt" 2> /dev/null | cut -c1-160) (pack)"
    else
        say "$1: no pack: $(tail -1 "$OUT/$1-pack.log") (pin it in packaging/windows/win-packs.txt; windows-packs.yml builds it)"
        MISSING_PACKS="$MISSING_PACKS $1"
    fi
}
getpack crypto QB_CRYPTO_DIR
getpack aiengine QB_AI_ENGINE_DIR
getpack onnxruntime QB_ONNXRUNTIME_DIR
getpack espeak QB_ESPEAK_DIR
[ -n "${QB_AI_ENGINE_DIR:-}" ] && export QB_WHISPER_DIR="$QB_AI_ENGINE_DIR"

# ---- FFmpeg 9.1 for the add-on "Extra Video and Audio Formats" (Windows 0.93.0: built by the project, in place of the
# FFmpeg 9.0.2 that Qt 6.12.1 brings; packaging/windows/win-ffmpeg.sh), from its pack as whisper.cpp
FFW="$PWD/.ffmpeg"
pack=""
if [ -n "${QB_WIN_PACKS:-}" ]; then
  rm -rf "$FFW.pack"
  if bash packaging/windows/win-deps-pack.sh get ffmpeg "$FFW.pack" > "$OUT/ffmpeg-pack.log" 2>&1; then
    rm -rf "$FFW" && mv "$FFW.pack" "$FFW" && pack=" (pack)"
  fi
  rm -rf "$FFW.pack"
fi
bash packaging/windows/win-ffmpeg.sh "$FFW" > "$OUT/ffmpeg.log" 2>&1
rc=$?
# (Windows 0.100.0, audit WINwinflow-5) a pack is published only by windows-packs.yml, never by a build run
[ $rc -eq 0 ] || tail -30 "$OUT/ffmpeg.log" | sed 's/^/  ffmpeg: /' >> "$SUM"
say "ffmpeg: rc=$rc, $(cut -d' ' -f1 "$FFW/version.txt" 2>/dev/null), $(ls "$FFW/bin" 2>/dev/null | grep -iE '\.dll$' | tr '\n' ' ')($(mins))$pack"
[ $rc -eq 0 ] && export QB_FFMPEG_WIN_DIR="$(cygpath -m "$FFW")"

# ---- the engine libraries of the add-on "Translation and Proofreading" (Windows 0.92.0: one of the project's own
# add-ons, as on Linux since 0.92.0): oneDNN, CTranslate2 and SentencePiece, built with MSVC by the add-on's own script
# into .translator-deps, which the workflow keeps in a cache under that script's hash. packaging/windows/win-addons.sh
# builds the add-on against them (QB_TRANSLATOR_DEPS); without them the add-on is left out (a release build then fails).
TPDEPS="$PWD/.translator-deps"
if [ -f "$TPDEPS/install/lib/ctranslate2.lib" ] && [ -f "$TPDEPS/install/lib/sentencepiece.lib" ]; then
  rc=0
  how="from the cache"
else
  rm -rf "$TPDEPS"
  TP_DEPS="$TPDEPS" bash addons/translation-proofreading/source/packaging/build-deps-windows.sh > "$OUT/translator-deps.log" 2>&1
  rc=$?
  how="built"
  # the build folders are not needed again (the sources stay: the add-on's package takes the license texts from them)
  rm -rf "$TPDEPS/b-onednn" "$TPDEPS/b-ct2" "$TPDEPS/b-spm"
  tail -c 400000 "$OUT/translator-deps.log" > "$OUT/translator-deps.log.tmp" && mv "$OUT/translator-deps.log.tmp" "$OUT/translator-deps.log"
fi
say "translator libraries: rc=$rc, $how, $(ls "$TPDEPS/install/lib" 2>/dev/null | grep -c '\.lib$') libraries ($(mins))"
[ $rc -eq 0 ] && export QB_TRANSLATOR_DEPS="$TPDEPS"
# ---- 1.0 (item 164): libqbwan, the WAN library of Live Sync over the internet (engines/qbwan, Rust over iroh 1.x;
# tools/build-qbwan.sh with MSVC's linker), and the test relay of the suite wan1; the workflow keeps the crates and the compiled
# files in a cache under the hash of Cargo.lock. qbwan.dll goes beside the program (the zip, the setup, the update).
QB_QBWAN_TESTRELAY=1 bash tools/build-qbwan.sh windows build/qbwan > "$OUT/qbwan.log" 2>&1
rc=$?
say "qbwan: rc=$rc, $(grep -E '^(library|licenses|version):' "$OUT/qbwan.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
[ $rc -eq 0 ] || { tail -30 "$OUT/qbwan.log" | sed 's/^/  qbwan: /' >> "$SUM"; MISSING_PACKS="$MISSING_PACKS qbwan"; }
# ---- Windows 0.104.0 (item 199): libqbvoice, the engine of Read Aloud's small voices (engines/qbvoice, Rust over ptts;
# tools/build-qbvoice.sh with MSVC's linker), twice: qbvoice.dll (SSE4.2) and qbvoice-avx2.dll (AVX2); the workflows keep its
# crates and compiled files in a cache under the hash of Cargo.lock. packaging/windows/win-addons.sh packs it as "voice-engine"
# (QB_QBVOICE_DIR); the real-model checks take it from build/qbvoice.
bash tools/build-qbvoice.sh windows build/qbvoice > "$OUT/qbvoice.log" 2>&1
rc=$?
say "qbvoice: rc=$rc, $(grep -E '^(library|licenses|version):' "$OUT/qbvoice.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
if [ $rc -eq 0 ]; then
  export QB_QBVOICE_DIR="$(cygpath -m "$PWD/build/qbvoice")"
else
  tail -30 "$OUT/qbvoice.log" | sed 's/^/  qbvoice: /' >> "$SUM"; MISSING_PACKS="$MISSING_PACKS qbvoice"
fi
# ---- configure
# (Windows 0.100.0) the compiler cache only where the workflow set it up (the release workflow uses none)
LAUNCHER=""
command -v sccache > /dev/null && LAUNCHER=sccache
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe \
  ${LAUNCHER:+-DCMAKE_CXX_COMPILER_LAUNCHER=$LAUNCHER} \
  -DCMAKE_PREFIX_PATH="$QT" \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET="$VCPKG_TRIPLET" \
  $SWITCHES -DQB_BUILD_TOOLS=ON -DQB_BUILD_TOOL_PLUGINS=ON \
  -DQB_BUILD_IMPORTER_PLUGINS=ON -DQB_BUILD_MEDIA_PLUGIN=ON -DQB_BUILD_EXAMPLE_PLUGIN=ON \
  > "$OUT/configure.log" 2>&1
rc=$?
say "configure: rc=$rc, stage $STAGE ($(mins))"
grep -iE 'hunspell|error|warning' "$OUT/configure.log" | head -20 >> "$SUM"
if [ $rc -ne 0 ]; then
  tail -40 "$OUT/configure.log" > "$OUT/errors.txt"
  say "result: configure failed"
  exit 0
fi

# (Windows 0.100.0) the suites look for ONNX Runtime and espeak-ng's data where the Linux build keeps them
if [ -n "${QB_ONNXRUNTIME_DIR:-}" ] && [ -f "$QB_ONNXRUNTIME_DIR/bin/onnxruntime.dll" ]; then
  mkdir -p build/onnxruntime/lib && cp "$QB_ONNXRUNTIME_DIR/bin/onnxruntime.dll" build/onnxruntime/lib/
fi
if [ -n "${QB_ESPEAK_DIR:-}" ] && [ -d "$QB_ESPEAK_DIR/data-min" ]; then
  mkdir -p build/espeak-ng && rm -rf build/espeak-ng/data-min && cp -r "$QB_ESPEAK_DIR/data-min" build/espeak-ng/
fi
# ---- build (-k 0: go on after errors, so one run shows all of them)
cmake --build build -- -k 0 > "$OUT/build.log" 2>&1
rc=$?
grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK|: error:|FAILED:' "$OUT/build.log" | sort -u > "$OUT/errors.txt"
say "build: rc=$rc, error lines $(grep -c 'error' "$OUT/errors.txt"), failed files $(grep -c '^FAILED:' "$OUT/errors.txt") ($(mins))"
grep -c ': warning C' "$OUT/build.log" | sed 's/^/compiler warnings: /' >> "$SUM"
# ---- the system test's program (Windows 0.100.0): built on its own, so that its faults do not stop the rest; the stage
# "systemtest" (windows-system-test.yml) needs it and ends here
if [ "$STAGE" != release ] && [ $rc -eq 0 ]; then
  # (Windows 0.100.0) with the four suites of the real-model checks (tools/real-model-checks.sh, the system test's job
  # "real-models"), which the stage "systemtest" builds for nothing else
  tgts="qb_crashsafe_tests"
  # (Windows 0.106.0) and v0105b (251, 276 with real writers' lines) and v0106c (221, 275: every voice), which the script runs too
  [ "$STAGE" = systemtest ] && tgts="$tgts qb_v0100i_tests qb_v0100s_tests qb_v0100c_tests qb_v0990m_tests qb_v0105b_tests qb_v0106c_tests"
  cmake --build build --target $tgts -- -k 0 > "$OUT/systemtest-build.log" 2>&1
  strc=$?
  grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK|FAILED:' "$OUT/systemtest-build.log" | sort -u > "$OUT/systemtest-errors.txt"
  say "system test program: rc=$strc, error lines $(grep -c 'error' "$OUT/systemtest-errors.txt") ($(mins))"
  if [ "$STAGE" = systemtest ]; then
    # (Windows 0.100.0) the spelling dictionaries beside the programs the system test starts (the program in build\ and the
    # test program in build\tests\: each looks in its own folder), as the release has them beside quillbinder.exe
    bash packaging/windows/win-dictionaries.sh build/tests > "$OUT/dictionaries.log" 2>&1 && cp -r build/tests/dictionaries build/ \
      && say "system test dictionaries: $(ls build/tests/dictionaries | grep -c '\.dic$')" || say "system test dictionaries: failed"
    # (Windows 0.106.0, item 300) the program's text font beside the program the system test starts, as the release has it
    qb_fonts build/fonts && say "system test fonts: $(ls build/fonts | grep -c '\.ttf$')" || say "system test fonts: failed"
    # (Windows 0.106.0, item 304) S-A08: the Translation Helper's own plug-in and the stand-in of its engine (tests/crashsafe/tp-standin)
    # in build\tp-st, as tools/run-crashsafe.sh builds them on Linux
    if [ $strc -eq 0 ]; then
      { cmake -S tests/crashsafe/tp-standin -B build/tp-st -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe \
          -DCMAKE_PREFIX_PATH="$QT" && cmake --build build/tp-st --target qb-translation-proofreading qb-tp-standin; } > "$OUT/tp-st.log" 2>&1
      tprc=$?
      say "system test: the Translation Helper's stand-in: rc=$tprc $(ls build/tp-st/engine build/tp-st/addon/plugins 2>/dev/null | grep -c '\.dll$') dll(s)"
      [ $tprc -eq 0 ] || grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK|FAILED:' "$OUT/tp-st.log" | head -10 >> "$OUT/systemtest-errors.txt"
    fi
    # (Windows 0.100.0) the add-ons in build\addons-dist under Linux's names (<id>.qbpkg), as tools/run-crashsafe.sh makes
    # them: Speech Transcription for the cases that need it ([S]), the rest for the add-on cases; the engine packages stay
    # out (the cases take the engines from the packs beside the build)
    # (an absolute folder: the templates are made from inside the build folder)
    if [ $strc -eq 0 ]; then
      bash packaging/windows/win-addons.sh build "$QT" "$(pwd)/build/addons-win" > "$OUT/addons.log" 2>&1
      arc=$?
      mkdir -p build/addons-dist
      for f in build/addons-win/*.qbpkg; do
        [ -f "$f" ] || continue
        n=$(basename "$f"); n=${n%-windows.qbpkg}; n=${n%.qbpkg}
        case "$n" in ai-engine|voice-engine|handwriting-engine) continue ;; esac
        cp "$f" "build/addons-dist/$n.qbpkg"
      done
      rm -rf build/addons-win
      say "system test add-ons: rc=$arc, $(ls build/addons-dist | grep -c '\.qbpkg$') packages, speech: $([ -f build/addons-dist/speech-transcription.qbpkg ] && echo yes || echo no)"
      [ $arc -eq 0 ] || tail -n 8 "$OUT/addons.log" | sed 's/^/  addons.log: /' >> "$SUM"
    fi
    if [ $strc -eq 0 ] && [ -f build/tests/qb_crashsafe_tests.exe ] && [ -f build/quillbinder.exe ]; then
      say "result: built for the system test"
    else
      say "result: the system test program was not built"
    fi
    say "time: $(mins)"
    exit 0
  fi
fi
sccache --show-stats > "$OUT/sccache.txt" 2>&1
if [ $rc -ne 0 ] || [ ! -f build/quillbinder.exe ]; then
  say "result: build failed"
  exit 0
fi

# ---- the program with Qt's libraries and the C++ runtime (a folder to unzip anywhere)
DIST="dist/Quillbinder"
rm -rf dist && mkdir -p "$DIST"
cp build/quillbinder.exe "$DIST/"
"$QT/bin/windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw \
  "$DIST/quillbinder.exe" > "$OUT/deploy.log" 2>&1
say "deploy: rc=$? ($(mins))"
# W4a: the platform without a window, which windeployqt of Qt 6.12 leaves out: the program's own self-test (run before
# a program update is put in place, and by the checks below) starts with it; without it Qt stops with a message box
# that nobody closes (run 5 of W4a: every start timed out)
mkdir -p "$DIST/platforms" && cp "$QT/plugins/platforms/qoffscreen.dll" "$DIST/platforms/"
say "platform plugins: $(ls "$DIST/platforms" | tr '\n' ' ')"
crt=$(cygpath -u "${VCToolsRedistDir:-}" 2>/dev/null)
for d in "$crt"/x64/Microsoft.VC*.CRT; do
  [ -d "$d" ] && cp "$d"/*.dll "$DIST/"
done
cp LICENSE "$DIST/LICENSE.txt"
# 1.0 (item 164): the WAN library beside the program, with the license list of its crates (cargo-about)
if [ -f build/qbwan/lib/qbwan.dll ]; then
  cp build/qbwan/lib/qbwan.dll "$DIST/"
  mkdir -p "$DIST/licenses" && cp build/qbwan/licenses/THIRD-PARTY-qbwan.txt "$DIST/licenses/"
fi
# Windows 0.106.0 (item 300): the program's text font, Noto Serif (packaging/windows/fonts, checked by its SHA-256), in
# fonts\ beside the program; ui/FontInstall.cpp loads it for the program alone
qb_fonts "$DIST/fonts" && say "fonts: $(ls "$DIST/fonts" | grep -c '\.ttf$') ($(ls "$DIST/fonts" | tr '\n' ' '))" \
  || { say "fonts: FAILED (checksums)"; MISSING_PACKS="$MISSING_PACKS fonts"; }
# W3: the exporter plugins that the AppImage carries in usr/lib/quillbinder/plugins (Markdown)
mkdir -p "$DIST/plugins" && cp build/plugins/*.dll "$DIST/plugins/" 2>/dev/null
# W3: what a Widgets program does not need (the C++ runtime DLLs are beside the program already;
# the DirectX shader compiler is for Direct3D 12 shaders, which Qt Widgets does not compile)
rm -f "$DIST/vc_redist.x64.exe" "$DIST/dxcompiler.dll" "$DIST/dxil.dll"
# W4a (Qt 6.12, Qt Image Formats installed for WebP): the image plugins the AppImage carries (gif, ico, jpeg, pdf,
# svg, webp); TIFF, ICNS, TGA and WBMP stay out, as on Linux (and out of the license list)
rm -f "$DIST"/imageformats/q{tiff,icns,tga,wbmp}.dll
say "image plugins: $(ls "$DIST/imageformats" 2>/dev/null | tr '\n' ' ')"
say "styles: $(ls "$DIST/styles" 2>/dev/null | tr '\n' ' ')"
say "icu or other unicode dlls: $(ls "$DIST" | grep -iE '^icu' | tr '\n' ' ')"
# W3: spelling dictionaries (English and German, LibreOffice's), checked against their SHA-256 sums
bash packaging/windows/win-dictionaries.sh "$DIST" > "$OUT/dictionaries.log" 2>&1
drc=$?
ndic=$(ls "$DIST/dictionaries" 2>/dev/null | grep -c '\.dic$')
say "dictionaries: rc=$drc $ndic languages"
# (audit WINwinpack-4) without the five English and German dictionaries no run can say "result: ok"
[ $drc -eq 0 ] && [ "$ndic" -eq 5 ] || MISSING_PACKS="$MISSING_PACKS dictionaries"
ls "$DIST" > "$OUT/files.txt"
say "files: $(find "$DIST" -type f | wc -l), $(du -sm "$DIST" | cut -f1) MiB"

# ---- self-test: starts invisibly (offscreen), builds the window, checks the page view, ends
( cd "$DIST" && QT_QPA_PLATFORM=offscreen timeout 120 ./quillbinder.exe --selftest > "$OUT/selftest.txt" 2>&1 )
rc=$?
say "selftest: rc=$rc, output: $(tr -d '\r' < "$OUT/selftest.txt" | grep -m1 'selftest' || echo none)"

selftest_ok=0
[ $rc -eq 0 ] && grep -q 'selftest ok' "$OUT/selftest.txt" && selftest_ok=1
# W4b: the program is portable: its start made the folder "data" beside it (settings ...); the downloads carry none
rm -rf "$DIST/data"

ZIP="$OUT/Quillbinder-$ver-windows-x64.zip"
( cd dist && 7z a -tzip -mx=7 "$ZIP" Quillbinder > /dev/null )
say "zip: $(du -k "$ZIP" | cut -f1) KiB"

# ---- the symbols file (.pdb): turns the offsets of crash reports into function names (W2)
if [ -f build/quillbinder.pdb ]; then
  ( cd build && 7z a -tzip -mx=7 "$OUT/Quillbinder-$ver-windows-x64-symbols.zip" quillbinder.pdb > /dev/null )
  say "symbols: $(du -k "$OUT/Quillbinder-$ver-windows-x64-symbols.zip" | cut -f1) KiB"
else
  say "symbols: no quillbinder.pdb"
fi

# ---- [build-only] (D2) and the run on main: the build and the self-test are all (everything was compiled above,
# the test suites included, so the compiler cache holds all of it)
if [ "$ONLY" = build ] && [ "$STAGE" != release ]; then
  if [ $selftest_ok -eq 1 ]; then say "result: built (build-only run: no checks, no tests)"; else say "result: built, selftest failed (build-only run)"; fi
  say "time: $(mins)"
  exit 0
fi

PY=$(command -v python3 || command -v python)

# ---- what Qt brings for audio and video (decides the media add-on's backends)
say "qt multimedia plugins: $(ls "$QT/plugins/multimedia" 2>/dev/null | tr '\n' ' ')"
say "qt ffmpeg libraries: $(ls "$QT/bin" 2>/dev/null | grep -iE '^(av|sw)[a-z]*-?[0-9]*\.dll$' | tr '\n' ' ')"
say "plugin dlls: $(ls build/tool-plugins build/tool-plugins/media build/tool-plugins/speech 2>/dev/null | grep -i '\.dll$' | tr '\n' ' ')"

# ---- add-ons for Windows (W2)
mkdir -p "$OUT/addons"
bash packaging/windows/win-addons.sh build "$QT" "$OUT/addons" > "$OUT/addons.log" 2>&1
addon_rc=$?
[ "$addon_rc" -eq 0 ] || MISSING_PACKS="$MISSING_PACKS addon-build"
# A full Windows installation must include all three engines, even when a staging recipe skipped one.
for engine in ai-engine handwriting-engine voice-engine; do
    [ -s "$OUT/addons/$engine-windows.qbpkg" ] || MISSING_PACKS="$MISSING_PACKS $engine"
done
say "addons: rc=$addon_rc $(ls "$OUT/addons" | grep -c '\.qbpkg$') packages ($(mins))"
grep -E '^translation-proofreading: ' "$OUT/addons.log" >> "$SUM"

# ---- the program's own parts (Windows 0.100.0, item 145; packaging/builtin-addons.txt): the former official add-ons are
# built in, as on Linux. Their packages go into builtin-addons\ beside the program (the zip and the setup; the program installs
# them once per version at its start, core/Addons.cpp builtinFolders) and into the program update (make-package.py core
# --builtin); they are no release files of their own, and the bundle and the full version leave them out.
PARTS_DIR="$DIST/builtin-addons"
rm -rf "$PARTS_DIR" && mkdir -p "$PARTS_DIR"
BUILTIN_ARGS=()
MISSING_PARTS=""
is_part() { # <package file>: 0 when it is one of the program's parts
    local id
    id=$(basename "$1" .qbpkg); id=${id%-windows}
    grep -qxF "$id" <(tr -d '\r' < packaging/builtin-addons.txt)
}
while read -r id; do
    # (1.0, item 164) wan-sync is a part on Linux only: here qbwan.dll is beside the program
    case "$id" in ''|'#'*|wan-sync) continue ;; esac
    pkg=""
    for c in "$OUT/addons/$id-windows.qbpkg" "$OUT/addons/$id.qbpkg"; do [ -f "$c" ] && { pkg=$c; break; }; done
    if [ -n "$pkg" ]; then
        # (audit WINwinpack-1) a part is stored as <id>.qbpkg: the program takes a part only under that name (core/Addons.cpp)
        cp "$pkg" "$PARTS_DIR/$id.qbpkg"
        BUILTIN_ARGS+=(--builtin "$(cygpath -w "$PARTS_DIR/$id.qbpkg")")
    else
        MISSING_PARTS="$MISSING_PARTS $id"
    fi
done < <(tr -d '\r' < packaging/builtin-addons.txt)
say "program parts: $(ls "$PARTS_DIR" | grep -c '\.qbpkg$') of $(grep -cvE '^(#|$|wan-sync$)' packaging/builtin-addons.txt)${MISSING_PARTS:+, missing:$MISSING_PARTS}"
# the main zip again, now with the parts
rm -f "$ZIP" && ( cd dist && 7z a -tzip -mx=7 "$ZIP" Quillbinder > /dev/null )
say "zip with the parts: $(du -k "$ZIP" | cut -f1) KiB"

# ---- a program update package of this build (W2; Windows 0.100.0: with the program's parts)
# (0.91.3: the Windows id only; since Android A0 a second indented APP_RUNTIME line, Android's, follows it)
runtime=$(sed -n 's/^  set(APP_RUNTIME "\(win64-[^"]*\)")/\1/p' CMakeLists.txt | head -1)
# (Windows 0.104.0, item 174) the WAN library and its crates' licenses beside the program in the update too: an installed update
# runs from data\core\<version>, and core/WanEngine.cpp loads qbwan.dll from beside the running program
CORE_FILES=()
if [ -f "$DIST/qbwan.dll" ]; then
  CORE_FILES+=(--file "$(cygpath -w "$PWD/$DIST/qbwan.dll")=qbwan.dll")
  [ -f "$DIST/licenses/THIRD-PARTY-qbwan.txt" ] && CORE_FILES+=(--file "$(cygpath -w "$PWD/$DIST/licenses/THIRD-PARTY-qbwan.txt")=licenses/THIRD-PARTY-qbwan.txt")
else
  MISSING_PACKS="$MISSING_PACKS qbwan-in-update"
fi
# (Windows 0.106.0, item 300) the text font too: an installed update runs from data\core\<version>, and the font is looked for
# beside the running program
for f in "$DIST"/fonts/*; do
  [ -f "$f" ] && CORE_FILES+=(--file "$(cygpath -w "$PWD/$f")=fonts/$(basename "$f")")
done
"$PY" tools/make-package.py core --binary "$(cygpath -w "$PWD/build/quillbinder.exe")" --version "$ver" \
  --runtime "$runtime" --name "Quillbinder program update (Windows)" --description "Program update to version $ver." \
  --plugins "$(cygpath -w "$PWD/$DIST/plugins")" "${BUILTIN_ARGS[@]}" "${CORE_FILES[@]}" "$(cygpath -w "$OUT/core.qbpkg")" > "$OUT/core-package.log" 2>&1
say "program update: runtime $runtime, $(du -k "$OUT/core.qbpkg" 2>/dev/null | cut -f1) KiB, qbwan.dll in it: $("$PY" -I -c 'import sys, zipfile; print(sum(n.endswith("qbwan.dll") for n in zipfile.ZipFile(sys.argv[1]).namelist()))' "$(cygpath -w "$OUT/core.qbpkg")" 2>/dev/null)"
# the add-ons that stay files of their own: everything but the parts and the media-all-formats package
others() { for p in "$OUT"/addons/*.qbpkg; do case "$p" in *media-all-formats*) continue ;; esac; is_part "$p" || echo "$p"; done; }
# the full version's extra add-ons (as the full AppImage): the extra formats and the engines, no dictionaries, no
# Transcription Model (an official add-on of its own)
fullset() { for p in $singles; do case "$(basename "$p")" in dictionary-*|transcription-model*) continue ;; esac; echo "$p"; done; }

# the program update and every add-on in one bundle (needs $singles)
# (Windows 0.95.0) the nine spelling dictionaries stay out of the bundle: a writer installs the one of their language
# (they are in the full version and in the release, each on its own), and the bundle would more than double
make_bundle() {
  "$PY" tools/make-package.py bundle --id quillbinder-update --name "Quillbinder $ver for Windows, with all add-ons" \
    --version "$ver" --description "The program update to $ver and every add-on in one package (the spelling dictionaries come on their own). Parts that are already there in the same version are left out." \
    --whats-new "Program update and all add-ons" \
    $(for p in "$OUT/core.qbpkg" $singles; do case "$p" in */dictionary-*) continue ;; esac; cygpath -w "$p"; done) "$(cygpath -w "$OUT/quillbinder-$ver-windows-update.qbpkg")" > /dev/null
}

# ---- the release stage ends here: everything the signing job and packaging/windows/win-release.sh need, in <results>/stage
if [ "$STAGE" = release ]; then
  singles=$(others)
  make_bundle
  mkdir -p "$OUT/stage/packages"
  cp "$OUT/core.qbpkg" "$OUT"/addons/*.qbpkg "$OUT/quillbinder-$ver-windows-update.qbpkg" "$OUT/stage/packages/"
  ( cd dist && 7z a -tzip -mx=3 "$OUT/stage/program-folder.zip" Quillbinder > /dev/null )
  cp "$OUT/Quillbinder-$ver-windows-x64-symbols.zip" "$OUT/stage/" 2>/dev/null
  echo "$ver" > "$OUT/stage/version.txt"
  npk=$(ls "$OUT/stage/packages" | grep -c '\.qbpkg$')
  say "stage: $npk packages, program folder $(du -k "$OUT/stage/program-folder.zip" | cut -f1) KiB"
  # (0.92.0: with the translator, which a release never leaves out)
  tp=0
  [ -f "$OUT/stage/packages/translation-proofreading-windows.qbpkg" ] && tp=1
  [ -f "$PARTS_DIR/translation-proofreading.qbpkg" ] && tp=1   # (Windows 0.100.0: a part of the program)
  if [ $selftest_ok -eq 1 ] && [ "$npk" -ge 13 ] && [ $tp -eq 1 ] && [ -z "$MISSING_PACKS" ] && [ -z "$MISSING_PARTS" ] && [ -f "$OUT/stage/Quillbinder-$ver-windows-x64-symbols.zip" ]; then
    say "result: ok"
  else
    say "result: release build incomplete (selftest $selftest_ok, packages $npk, translator $tp)"
  fi
  say "time: $(mins)"
  exit 0
fi

# ---- checks of W2: update loader, crash and freeze reports, sessions, add-ons, instance link
# (W4b: on a copy, since the portable program keeps its data beside itself)
rm -rf check-program && mkdir -p check-program && cp -r "$DIST" check-program/
bash packaging/windows/win-check.sh check-program/Quillbinder "$OUT/addons" "$OUT" > "$OUT/checks-run.log" 2>&1
crc=$?
rm -rf check-program
grep -E '^check ' "$OUT/checks-run.log" | grep -v ': ok$' >> "$SUM"
say "$(grep -E '^checks: ' "$OUT/checks-run.log" || echo 'checks: did not finish')"
# ---- the three downloads (W3), as on Linux:
#  main:   Quillbinder-<v>-windows-x64.zip (made above: the program, Qt, dictionaries; no add-ons)
#  update: quillbinder-<v>-windows-update.qbpkg, the program update and every add-on in one bundle
#  full:   Quillbinder-<v>-full-windows-x64.zip, the program with every add-on in full-addons\, which
#          it installs at its first start
singles=$(others)
make_bundle
say "update bundle: $(echo $singles | tr " " "\n" | grep -vc "/dictionary-") add-ons, $(du -k "$OUT/quillbinder-$ver-windows-update.qbpkg" 2>/dev/null | cut -f1) KiB"
rm -rf full && mkdir -p full && cp -r "$DIST" full/ && mkdir -p full/Quillbinder/full-addons && cp $(fullset) full/Quillbinder/full-addons/
( cd full && 7z a -tzip -mx=7 "$OUT/Quillbinder-$ver-full-windows-x64.zip" Quillbinder > /dev/null )
say "full: $(du -k "$OUT/Quillbinder-$ver-full-windows-x64.zip" | cut -f1) KiB"

# ---- the setup programs (W4d, 0.90.4): the main and the full folder as a setup .exe each, made with Inno Setup. A
# setup only unpacks into a folder the writer picks: no admin rights, no uninstaller, no registry entry (the checks of
# packaging/windows/win-setup.sh)
# (a [suites: ...] run (D2) makes them only when "setup" is in its list)
src=0
if [ "$ONLY" != suites ] || picked setup; then
bash packaging/windows/win-setup.sh "$ver" "$DIST" full/Quillbinder "$OUT" > "$OUT/setup-run.log" 2>&1
src=$?
grep -E '^setup: ' "$OUT/setup-run.log" >> "$SUM"
grep -E '^check ' "$OUT/setup-run.log" | grep -v ': ok$' >> "$SUM"
say "$(grep -E '^checks: ' "$OUT/setup-run.log" | sed 's/^checks:/setup checks:/' || echo 'setup checks: did not finish')"
else
  say "setup checks: not in this run"
fi
lrc=0
if [ "$ONLY" != suites ] || picked layout; then
rm -rf check-main && mkdir -p check-main && cp -r "$DIST" check-main/
export QB_BUNDLE_N=$(echo $singles | tr ' ' '\n' | grep -vc '/dictionary-')
bash packaging/windows/win-check-layout.sh check-main/Quillbinder full/Quillbinder "$OUT/quillbinder-$ver-windows-update.qbpkg" "$OUT" > "$OUT/layout-run.log" 2>&1
lrc=$?
rm -rf check-main
grep -E '^check ' "$OUT/layout-run.log" | grep -v ': ok$' >> "$SUM"
say "$(grep -E '^checks: ' "$OUT/layout-run.log" | sed 's/^checks:/layout checks:/' || echo 'layout checks: did not finish')"
else
  say "layout checks: not in this run"
fi

# ---- tests on the runner (W3): suites built with MSVC, Qt's Windows platform
if [ "$ONLY" = suites ]; then
  export QB_WIN_SUITES=$(for s in $PICK; do case "$s" in setup|layout) ;; *) echo "$s" ;; esac; done | xargs)
fi
bash packaging/windows/win-tests.sh build "$QT" "$DIST" "$OUT" > "$OUT/tests-run.log" 2>&1
trc=$?
grep -E ' rc=| FAIL' "$OUT/tests-run.log" >> "$SUM"
say "$(grep -E '^tests: ' "$OUT/tests-run.log" || echo 'tests: did not finish')"

# the add-ons go up beside the other results
mv "$OUT"/addons/*.qbpkg "$OUT/" 2>/dev/null
rm -rf "$OUT/addons" "$OUT/c-update" "$OUT/c-linux-addon" "$OUT/core.qbpkg" full

# Windows 0.93.0 (item 32): an explore suite's failure does not fail the result, but the result line says so
xfail=$(sed -n 's/^tests: .*(explore: \([0-9]*\) of .*/\1/p' "$OUT/tests-run.log" | tail -1)
xnote=""
[ -n "$xfail" ] && [ "$xfail" != 0 ] && xnote=", explore suites with failures: $xfail"
if [ -n "$MISSING_PACKS$MISSING_PARTS" ]; then
  say "result: incomplete build, missing packs:$MISSING_PACKS parts:$MISSING_PARTS"
elif [ $selftest_ok -eq 1 ] && [ $crc -eq 0 ] && [ $lrc -eq 0 ] && [ $src -eq 0 ] && [ $trc -eq 0 ] && [ "$ONLY" = suites ]; then
  say "result: partial ok (only: $PICK; not a run before a merge$xnote)"
elif [ $selftest_ok -eq 1 ] && [ $crc -eq 0 ] && [ $lrc -eq 0 ] && [ $src -eq 0 ] && [ $trc -eq 0 ] && [ -n "$xnote" ]; then
  # (Windows 0.100.0, audit WINwinpack-5) a run before a merge or a release has no explore suite left with failures
  say "result: checks passed, explore suites with failures: $xfail (not a run before a merge)"
elif [ $selftest_ok -eq 1 ] && [ $crc -eq 0 ] && [ $lrc -eq 0 ] && [ $src -eq 0 ] && [ $trc -eq 0 ]; then
  say "result: ok"
elif [ $selftest_ok -eq 1 ]; then
  say "result: built, checks failed (program $crc, layout $lrc, setup $src, tests $trc)"
else
  say "result: built, selftest failed"
fi
say "time: $(mins)"
exit 0
