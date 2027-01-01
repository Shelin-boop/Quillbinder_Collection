#!/usr/bin/env bash
# Android build on GitHub Actions (.github/workflows/android.yml; port step A0, the trial build, 2026-11-14).
# Builds the program for one Android ABI with The Qt Company's Qt for Android, packs it with Qt's libraries into
# an APK signed with the key for trial builds (packaging/android/android-trial-key.sh), and looks at the APK.
# As packaging/windows/win-ci.sh does: never stops at the first failure; every step writes its result into the
# results folder, which the workflow puts on the branch "ci/android-ci" (Android 0.109.1, item 386: until then the pre-release
# "android-ci"), where a Claude session can read it with git; the APK is a file of the workflow's run.
#
#   packaging/android/android-ci.sh <results dir> [abi: arm64-v8a (default) | x86_64]
#
# Needs: QT_ANDROID_BASE (the folder with Qt's version folder: <base>/<version>/android_arm64_v8a, .../gcc_64),
# ANDROID_SDK_ROOT, ANDROID_NDK_ROOT, JAVA_HOME (JDK 21), ninja; optional sccache, QB_ANDROID_BUILD (build number).
#
# The public APK (2026-11-16, .github/workflows/release-android.yml): QB_ANDROID_RELEASE=1
# builds it with the permanent app id io.github.shelin_boop.quillbinder.app, the version name QB_ANDROID_VERSION_NAME
# and the file name Quillbinder-<version>-Android.apk (tools/file_names.py; for the emulator -android-x86_64), and leaves it unsigned: the
# workflow's job "sign-apk" signs it with the project's Android key (the key for trial builds is never used for it).
# QB_ANDROID_PACKS_PUBLISH=0: a Hunspell or OpenSSL built here is not published as a pack (the release workflow).
set -u
OUT=${1:-results}
ABI=${2:-arm64-v8a}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SUM="$OUT/summary.txt"
: > "$SUM"
: > "$OUT/errors.txt"
say() { echo "$*" | tee -a "$SUM"; }
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }

ver=$(sed -n 's/^set(APP_VERSION_ANDROID "\(.*\)")/\1/p' CMakeLists.txt)   # 0.93.0: Android's own version line
RELEASE=${QB_ANDROID_RELEASE:-0}
if [ "$RELEASE" = 1 ]; then
  APPID=io.github.shelin_boop.quillbinder.app
else
  APPID=io.github.shelin_boop.quillbinder.trial
fi
qtver=$(sed -n 's/^set(QB_QT_VERSION *"\(.*\)")/\1/p' CMakeLists.txt)
build=${QB_ANDROID_BUILD:-0}
build=$(( build % 1000 ))
case "$ABI" in
  arm64-v8a) qtarch=android_arm64_v8a; short=arm64 ;;
  x86_64)    qtarch=android_x86_64;    short=x86_64 ;;
  *) say "result: unknown ABI $ABI"; exit 0 ;;
esac
QT_TARGET="${QT_ANDROID_BASE:?}/$qtver/$qtarch"
QT_HOST="$QT_ANDROID_BASE/$qtver/gcc_64"
SDK=${ANDROID_SDK_ROOT:?}
NDK=${ANDROID_NDK_ROOT:?}
# the SDK build tools Qt's documentation names (the workflow's QB_BUILD_TOOLS), else the newest there
BT="$SDK/build-tools/${QB_BUILD_TOOLS:-none}"
[ -d "$BT" ] || BT=$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -1)

say "commit: ${GITHUB_SHA:-local}"
say "version: $ver, build $build, abi $ABI"
say "qt: $qtver ($QT_TARGET)"
say "ndk: $(sed -n 's/^Pkg.Revision *= *//p' "$NDK/source.properties" 2>/dev/null)"
say "build tools: $(basename "${BT:-none}")"
say "jdk: $("${JAVA_HOME:-/usr}/bin/java" -version 2>&1 | head -1)"
say "cmake: $(cmake --version | head -1), ninja $(ninja --version 2>/dev/null)"

LAUNCH=""
if command -v sccache > /dev/null 2>&1; then
  LAUNCH="-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache"
fi

# (Android 0.100.0, audit ANDROIDFLOW-7) a pack built here is published by a later step of the workflow, the only one
# with the token: this script runs third-party build code and gets none ($OUT/packs-to-publish.txt: "<name> <folder>")
: > "$OUT/packs-to-publish.txt"
# ---- Hunspell for this ABI (cached by the workflow); without it the program is built without spell checking
# (D1, 0.91.3: from its ready-made pack when android.yml pins one for this recipe; else built and its pack published)
HUN="$PWD/.hunspell/$ABI"
if bash packaging/android/android-deps-pack.sh get "hunspell-$ABI" "$NDK" "$HUN" > "$OUT/hunspell-pack.log" 2>&1; then
  rc=0
else
  bash packaging/android/android-hunspell.sh "$NDK" "$ABI" "$HUN" > "$OUT/hunspell.log" 2>&1
  rc=$?
  if [ $rc -eq 0 ]; then
    if [ "${QB_ANDROID_PACKS_PUBLISH:-1}" != 0 ]; then
      echo "hunspell-$ABI $HUN" >> "$OUT/packs-to-publish.txt"; echo "the pack is published by the workflow" >> "$OUT/hunspell-pack.log"
    fi
  fi
fi
say "hunspell pack: $(grep -E '^(from the pack|no pack|pin:|pack there|publish failed|the pack)' "$OUT/hunspell-pack.log" | tr '\n' ' ')"
say "hunspell: rc=$rc, $(cat "$HUN/version.txt" 2>/dev/null), source sha256 $(cat "$HUN/source.sha256" 2>/dev/null) ($(mins))"
HUNARGS=""
if [ $rc -eq 0 ] && [ -f "$HUN/lib/libhunspell-1.7.a" ]; then
  HUNARGS="-DQB_HUNSPELL_INCLUDE=$HUN/include -DQB_HUNSPELL_LIB=$HUN/lib/libhunspell-1.7.a"
else
  tail -15 "$OUT/hunspell.log" >> "$SUM"
fi

# ---- OpenSSL for this ABI (cached by the workflow): Qt's only way to https on Android (File > Import > Web Page).
# Without it the program is built all the same, and the import of a web page tells that it cannot connect.
SSL="$PWD/.openssl/$ABI"
if bash packaging/android/android-deps-pack.sh get "openssl-$ABI" "$NDK" "$SSL" > "$OUT/openssl-pack.log" 2>&1; then
  rc=0
else
  bash packaging/android/android-openssl.sh "$NDK" "$ABI" "$SSL" > "$OUT/openssl.log" 2>&1
  rc=$?
  if [ $rc -eq 0 ]; then
    if [ "${QB_ANDROID_PACKS_PUBLISH:-1}" != 0 ]; then
      echo "openssl-$ABI $SSL" >> "$OUT/packs-to-publish.txt"; echo "the pack is published by the workflow" >> "$OUT/openssl-pack.log"
    fi
  fi
fi
say "openssl pack: $(grep -E '^(from the pack|no pack|pin:|pack there|publish failed|the pack)' "$OUT/openssl-pack.log" | tr '\n' ' ')"
say "openssl: rc=$rc, $(cat "$SSL/version.txt" 2>/dev/null), source sha256 $(cat "$SSL/source.sha256" 2>/dev/null) ($(mins))"
SSLARGS=""
if [ $rc -eq 0 ] && [ -f "$SSL/lib/libssl_3.so" ]; then
  SSLARGS="-DQB_ANDROID_OPENSSL=$SSL"
else
  tail -15 "$OUT/openssl.log" >> "$SUM"
fi

# ---- FFmpeg 9.1 for this ABI (Android 0.100.0, to-do item 120): the project's own build in place of the FFmpeg 9.0.2
# that Qt Multimedia for Android brings; put into the APK after Gradle made it (below). Without it Qt's stays.
FF="$PWD/.ffmpeg/$ABI"
if bash packaging/android/android-deps-pack.sh get "ffmpeg-$ABI" "$NDK" "$FF" > "$OUT/ffmpeg-pack.log" 2>&1; then
  rc=0
else
  bash packaging/android/android-ffmpeg.sh "$NDK" "$ABI" "$FF" > "$OUT/ffmpeg.log" 2>&1
  rc=$?
  if [ $rc -eq 0 ] && [ "${QB_ANDROID_PACKS_PUBLISH:-1}" != 0 ]; then
    echo "ffmpeg-$ABI $FF" >> "$OUT/packs-to-publish.txt"; echo "the pack is published by the workflow" >> "$OUT/ffmpeg-pack.log"
  fi
fi
say "ffmpeg pack: $(grep -E '^(from the pack|no pack|pin:|pack there|publish failed|the pack)' "$OUT/ffmpeg-pack.log" | tr '\n' ' ')"
say "ffmpeg: rc=$rc, $(cut -d' ' -f1,2 "$FF/version.txt" 2>/dev/null), source sha256 $(cat "$FF/source.sha256" 2>/dev/null) ($(mins))"
[ $rc -eq 0 ] || { tail -15 "$OUT/ffmpeg.log" >> "$SUM"; rm -rf "$FF"; }

# ---- the encryption libraries for this ABI (Android 0.100.0): RNP with Botan, json-c, bzip2, zlib, static, at Linux's
# pins (packaging/android/android-crypto.sh); with them the program gets the built-in encryption and Live Sync (Botan's
# TLS 1.3), as on Linux and Windows. From its pack when one is pinned; else built (about 15 minutes) and its pack published.
CRY="$PWD/.crypto/$ABI"
if bash packaging/android/android-deps-pack.sh get "crypto-$ABI" "$NDK" "$CRY" > "$OUT/crypto-pack.log" 2>&1; then
  rc=0
else
  bash packaging/android/android-crypto.sh "$NDK" "$ABI" "$CRY" > "$OUT/crypto.log" 2>&1
  rc=$?
  if [ $rc -eq 0 ] && [ "${QB_ANDROID_PACKS_PUBLISH:-1}" != 0 ]; then
    echo "crypto-$ABI $CRY" >> "$OUT/packs-to-publish.txt"; echo "the pack is published by the workflow" >> "$OUT/crypto-pack.log"
  fi
fi
say "crypto pack: $(grep -E '^(from the pack|no pack|pin:|pack there|publish failed|the pack)' "$OUT/crypto-pack.log" | tr '\n' ' ')"
say "crypto: rc=$rc, $(cut -c1-60 "$CRY/version.txt" 2>/dev/null) ($(mins))"
CRYARGS=""
if [ $rc -eq 0 ] && [ -f "$CRY/lib/librnp.a" ]; then
  CRYARGS="-DQB_CRYPTO_DIR=$CRY"
else
  tail -15 "$OUT/crypto.log" >> "$SUM"
fi

# ---- the AI engine's libraries for this ABI (Android 0.100.0): ggml, whisper.cpp, llama.cpp, qwentts.cpp, Sonic at Linux's pins
# (packaging/android/android-ai-engine.sh); libqbai is built against them with the program, and
# packaging/android/android-engines.sh packs the engine package (Android 0.109.0: put into the APK, assets/full-addons). From its pack, else built.
AIE="$PWD/.aiengine/$ABI"
if bash packaging/android/android-deps-pack.sh get "aiengine-$ABI" "$NDK" "$AIE" > "$OUT/aiengine-pack.log" 2>&1; then
  rc=0
else
  bash packaging/android/android-ai-engine.sh "$NDK" "$ABI" "$AIE" > "$OUT/aiengine.log" 2>&1
  rc=$?
  if [ $rc -eq 0 ] && [ "${QB_ANDROID_PACKS_PUBLISH:-1}" != 0 ]; then
    echo "aiengine-$ABI $AIE" >> "$OUT/packs-to-publish.txt"; echo "the pack is published by the workflow" >> "$OUT/aiengine-pack.log"
  fi
fi
say "aiengine pack: $(grep -E '^(from the pack|no pack|pin:|pack there|publish failed|the pack)' "$OUT/aiengine-pack.log" | tr '\n' ' ')"
say "aiengine: rc=$rc, $(cat "$AIE/cpu.txt" 2>/dev/null), $(ls "$AIE/lib" 2>/dev/null | tr '\n' ' ') ($(mins))"
if [ $rc -eq 0 ] && [ -f "$AIE/lib/libggml.so" ]; then
  export QB_AI_ENGINE_DIR="$AIE"
else
  { echo "---- aiengine.log (end)"; tail -40 "$OUT/aiengine.log"; } >> "$OUT/errors.txt"
fi

# ---- ONNX Runtime of the AAR (the handwriting engine) for this ABI (Android 0.100.0): quick, so no pack: the AAR is pinned by
# its SHA-256 in tools/get-onnxruntime.sh
bash packaging/android/android-onnxruntime.sh "$ABI" "$PWD/.onnxruntime/$ABI" > "$OUT/onnxruntime.log" 2>&1
rc=$?
say "onnxruntime: rc=$rc, $(tail -1 "$OUT/onnxruntime.log" | cut -c1-120)"
[ $rc -eq 0 ] && export QB_ANDROID_ONNX_DIR="$PWD/.onnxruntime/$ABI"
# ---- Android 0.106.0 (item 199): libqbvoice, the engine of Read Aloud's small voices (engines/qbvoice, Rust), built with cargo-ndk
# (tools/build-qbvoice.sh android) in place of 0.100.0's Kokoro and espeak-ng; android-engines.sh packs it as "voice-engine"
ANDROID_NDK_ROOT="$NDK" bash tools/build-qbvoice.sh android "$ABI" "$PWD/.qbvoice/$ABI" > "$OUT/qbvoice.log" 2>&1
rc=$?
say "qbvoice: rc=$rc, $(grep -E '^(library|version):' "$OUT/qbvoice.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
if [ $rc -eq 0 ]; then
  export QB_QBVOICE_DIR="$PWD/.qbvoice/$ABI"
else
  { echo "---- qbvoice.log (end)"; tail -30 "$OUT/qbvoice.log"; } >> "$OUT/errors.txt"
fi

# ---- the spelling dictionaries (English and German, the ones of the Windows program: LibreOffice's, at a fixed tag
# and checked against their sums) become assets of the APK; the program copies them into its data folder
ASSETS="$PWD/.apk-assets"
rm -rf "$ASSETS"
mkdir -p "$ASSETS"
bash packaging/android/android-dictionaries.sh "$ASSETS" > "$OUT/dictionaries.log" 2>&1
rc=$?
# (the note beside the license texts is written for the Windows program)
[ -f "$ASSETS/dictionaries/licenses/README.txt" ] && sed -i -e '1s/.*/Spelling dictionaries of Quillbinder for Android/' -e '2s/.*/================================================/' "$ASSETS/dictionaries/licenses/README.txt"
say "dictionaries: rc=$rc, $(ls "$ASSETS/dictionaries" 2>/dev/null | grep -c '\.dic$') languages, $(du -sk "$ASSETS" | cut -f1) KB ($(mins))"
[ $rc -ne 0 ] && tail -8 "$OUT/dictionaries.log" >> "$SUM"

# ---- Translation Helper (Android 0.92.0; a part of the program since Android 0.100.0, as on Linux and Windows): the
# APK carries its package in assets/builtin-addons as translation-proofreading.qbpkg, installed at the first start of
# a version with the other parts (core/Addons.cpp, builtinFolders). The release workflow hands over the package its
# job sign-translator signed (QB_ANDROID_FULL_ADDONS); a trial build makes it here (unsigned).
mkdir -p "$ASSETS/builtin-addons"
if [ -n "${QB_ANDROID_FULL_ADDONS:-}" ]; then
  cp "$QB_ANDROID_FULL_ADDONS"/translation-proofreading-android-$short.qbpkg "$ASSETS/builtin-addons/translation-proofreading.qbpkg" 2>/dev/null
  rc=$?
  say "translator: rc=$rc, the package of the release ($(ls "$ASSETS/builtin-addons" | tr '\n' ' '))"
else
  bash packaging/android/android-translator.sh "$ABI" "$OUT/addons" > "$OUT/translator.log" 2>&1
  rc=$?
  [ $rc -eq 0 ] && cp "$OUT/addons/translation-proofreading-android-$short.qbpkg" "$ASSETS/builtin-addons/translation-proofreading.qbpkg"
  say "translator: rc=$rc, $(grep '^package:' "$OUT/translator.log" | sed 's|.*/||') ($(grep -c 'FAIL' "$OUT/translator.log") FAIL lines) ($(mins))"
  [ $rc -ne 0 ] && { echo "---- translator.log (end)"; tail -30 "$OUT/translator.log"; } >> "$OUT/errors.txt"
fi

# (Android 0.109.0, item 369: English and German only; the nine other languages' dictionary add-ons are gone, English and
# German are the APK's assets)
mkdir -p "$OUT/addons"

# ---- the program's parts without libraries (Android 0.100.0, item 145 on Android): the compile format, the
# scriptwriting pack, the memoir template and the extra themes, the same packages as on Linux and Windows (no platform),
# in assets/builtin-addons beside Translation Helper. (The writing tools and the importers are libraries inside the APK.)
# The release workflow hands over the signed ones (QB_ANDROID_PARTS); a trial build makes them here (unsigned).
pmade=""
for id in format-paperback-a5 scriptwriting-pack template-memoir themes-extra; do
  if [ -n "${QB_ANDROID_PARTS:-}" ]; then
    cp "$QB_ANDROID_PARTS/$id.qbpkg" "$ASSETS/builtin-addons/" 2>/dev/null && pmade="$pmade $id"
    continue
  fi
  st="$OUT/stage/$id"
  rm -rf "$st"; mkdir -p "$st"; cp addons/$id/manifest.json "$st/"; cp -r addons/$id/payload "$st/"
  python3 -I tools/make-package.py addon "$st" "$ASSETS/builtin-addons/$id.qbpkg" >> "$OUT/parts.log" 2>&1 && pmade="$pmade $id"
done
# ---- "Transcription Model" (0.114.0: a part of the program, with the engines in assets/full-addons). Its library is one of the APK's
# writing tools; the package has its data folder, which is there as long as the part is switched on, so it is the same file on every tablet
mkdir -p "$ASSETS/full-addons"
python3 -I tools/make-package.py addon addons/transcription-model "$ASSETS/full-addons/transcription-model.qbpkg" >> "$OUT/parts.log" 2>&1 \
  && pmade="$pmade transcription-model"
say "parts in the APK: $(ls "$ASSETS/builtin-addons" | tr '\n' ' ') (data parts:$pmade)"

# ---- 1.0 (item 164): libqbwan, the WAN library of Live Sync over the internet (engines/qbwan, Rust over iroh 1.x), built
# with cargo-ndk (tools/build-qbwan.sh) into .qbwan/<abi>, from where the build puts it into the APK (CMakeLists.txt); the
# license list of its crates goes into the APK's assets beside it
ANDROID_NDK_ROOT="$NDK" bash tools/build-qbwan.sh android "$ABI" "$PWD/.qbwan/$ABI" > "$OUT/qbwan.log" 2>&1
rc=$?
say "qbwan: rc=$rc, $(grep -E '^(library|version):' "$OUT/qbwan.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
if [ $rc -eq 0 ]; then
  mkdir -p "$ASSETS/licenses" && cp "$PWD/.qbwan/$ABI/licenses/THIRD-PARTY-qbwan.txt" "$ASSETS/licenses/"
else
  { echo "---- qbwan.log (end)"; tail -30 "$OUT/qbwan.log"; } >> "$OUT/errors.txt"
fi
# ---- configure: the program, and what the Linux program gets as add-on packages or beside it: the writing tools
# (Name Generator, Scratch Pad, Text Statistics), the Word 97-2003 importer and the Markdown exporter go into the
# APK as libraries. No tests, no developer tools. The APK is signed with the key for trial builds.
# Memory pages of 16 KB (Android 15 and later may use them): the NDK's switch and the linker's option itself, so
# that the program's library is aligned for them as Qt's libraries are.
SIGNARGS="-DQT_ANDROID_SIGN_APK=OFF"
VNAMEARGS=()
if [ "$RELEASE" = 1 ]; then
  [ -n "${QB_ANDROID_VERSION_NAME:-}" ] && VNAMEARGS=("-DQB_ANDROID_VERSION_NAME=$QB_ANDROID_VERSION_NAME")
else
  . packaging/android/android-trial-key.sh
  SIGNARGS="-DQT_ANDROID_SIGN_APK=ON"
fi
B="build-android-$ABI"
cmake -S . -B "$B" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$QT_TARGET/lib/cmake/Qt6/qt.toolchain.cmake" \
  -DQT_HOST_PATH="$QT_HOST" \
  -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" \
  $SIGNARGS -DQB_ANDROID_PACKAGE="$APPID" "${VNAMEARGS[@]}" \
  -DQT_ANDROID_SDK_BUILD_TOOLS_REVISION="$(basename "$BT")" \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
  -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 -DCMAKE_MODULE_LINKER_FLAGS=-Wl,-z,max-page-size=16384 \
  -DQB_ANDROID_BUILD="$build" \
  $LAUNCH $HUNARGS $SSLARGS $CRYARGS \
  -DQB_ANDROID_ASSETS="$ASSETS" \
  -DQB_BUILD_TESTS=OFF -DQB_TEST_SWITCHES=OFF -DQB_BUILD_TOOLS=OFF -DQB_BUILD_TOOL_PLUGINS=ON \
  -DQB_BUILD_IMPORTER_PLUGINS=ON -DQB_BUILD_MEDIA_PLUGIN=ON -DQB_BUILD_EXAMPLE_PLUGIN=ON \
  > "$OUT/configure.log" 2>&1
rc=$?
say "configure: rc=$rc ($(mins))"
grep -iE 'hunspell|CMake (Error|Warning)|error:' "$OUT/configure.log" | head -20 >> "$SUM"
if [ $rc -ne 0 ]; then
  tail -60 "$OUT/configure.log" > "$OUT/errors.txt"
  say "result: configure failed"
  exit 0
fi

# ---- build the program (-k 0: go on after errors, so one run shows all of them)
cmake --build "$B" --target quillbinder -- -k 0 > "$OUT/build.log" 2>&1
rc=$?
grep -E ': (fatal )?error: |^ld(\.lld)?: error|: undefined (reference|symbol)|^FAILED:|ninja: (error|build stopped)' "$OUT/build.log" \
  | sort -u > "$OUT/errors.txt"
lib=$(find "$B" -maxdepth 1 -name "libquillbinder_$ABI.so" | head -1)
say "build: rc=$rc, error lines $(grep -c 'error' "$OUT/errors.txt"), failed files $(grep -c '^FAILED:' "$OUT/errors.txt"), compiler warnings $(grep -c ': warning: ' "$OUT/build.log") ($(mins))"
command -v sccache > /dev/null 2>&1 && sccache --show-stats > "$OUT/sccache.txt" 2>&1
if [ $rc -ne 0 ] || [ -z "$lib" ]; then
  # the first error of each failed file with a few lines around it, for reading without the whole log
  grep -nE -m 60 -A4 ': (fatal )?error: ' "$OUT/build.log" | cut -c1-400 > "$OUT/errors-context.txt"
  say "result: build failed"
  exit 0
fi
say "program library: $(basename "$lib") $(stat -c %s "$lib") bytes"

# ---- the engine packages (Android 0.100.0): libqbai built against the packs (Android 0.106.0: libqbvoice from above in place of
# libqbkokoro), and packed by packaging/android/android-engines.sh into results/addons. Android 0.109.0 (items 354 and 355): the APK
# is the full version, so they go inside it, into assets/full-addons under the names the program looks for (addons::bundledPackage),
# installed at the first start of a version (mobile::installFullAddons) and put back from there when one is missing or damaged; the
# APK's signature covers them, and the release has no engine files of its own
# ---- Speech Transcription (Android 0.100.0): a part of the program, as on Linux and Windows; its tool and its engine
# (Qt Multimedia's microphone; the recognition runs in the AI engine) as a package of their own in assets/builtin-addons.
# The APK carries Qt Multimedia (CMakeLists.txt). The library needs the APK's runtime, so it is built here, unsigned in
# a trial build; the release workflow signs the APK's parts before it builds the APK (QB_ANDROID_PARTS).
if [ -z "${QB_ANDROID_PARTS:-}" ] && cmake --build "$B" --target qb-speech qb-speech-impl > "$OUT/speech-build.log" 2>&1; then
  # (into the APK's package folder: the assets were copied there when the program was configured)
  bash packaging/android/android-speech.sh "$B" "$ABI" "$B/android-package/assets/builtin-addons" "${QB_AI_ENGINE_DIR:-}" > "$OUT/speech.log" 2>&1
  say "speech transcription: rc=$?, $(tail -1 "$OUT/speech.log" | cut -c1-150)"
elif [ -z "${QB_ANDROID_PARTS:-}" ]; then
  say "speech transcription: not built ($(grep -m1 -E 'error|unknown target' "$OUT/speech-build.log" | cut -c1-150))"
fi
# ---- Media Playback (Android 0.100.0, item 120): the part's plug-in and player; Qt Multimedia and FFmpeg are in the APK
if [ -z "${QB_ANDROID_PARTS:-}" ] && cmake --build "$B" --target qb-media qb-media-impl > "$OUT/media-build.log" 2>&1; then
  bash packaging/android/android-media.sh "$B" "$ABI" "$B/android-package/assets/builtin-addons" > "$OUT/media.log" 2>&1
  say "media playback: rc=$?, $(tail -1 "$OUT/media.log" | cut -c1-150)"
elif [ -z "${QB_ANDROID_PARTS:-}" ]; then
  say "media playback: not built ($(grep -m1 -E 'error|unknown target' "$OUT/media-build.log" | cut -c1-150))"
fi
if [ -n "${QB_AI_ENGINE_DIR:-}" ]; then
  targets="qbai"
  cmake --build "$B" --target $targets > "$OUT/engines-build.log" 2>&1
  erc=$?
  [ $erc -ne 0 ] && { echo "---- engines-build.log (errors)"; grep -E -m 30 -A3 ': (fatal )?error: |error:' "$OUT/engines-build.log"; } >> "$OUT/errors.txt"
  bash packaging/android/android-engines.sh "$B" "$ABI" "$OUT/addons" "$QB_AI_ENGINE_DIR" "${QB_ANDROID_ONNX_DIR:-}" "${QB_QBVOICE_DIR:-}" > "$OUT/engines.log" 2>&1
  prc=$?
  say "engines: build rc=$erc ($targets), packages rc=$prc: $(grep '^engine packages:' "$OUT/engines.log" | cut -d: -f2) ($(mins))"
  grep -E 'FAIL|left out' "$OUT/engines.log" | head -10 >> "$SUM"
  mkdir -p "$B/android-package/assets/full-addons"
  for e in ai-engine handwriting-engine voice-engine; do
    [ -f "$OUT/addons/$e-android-$short.qbpkg" ] && cp "$OUT/addons/$e-android-$short.qbpkg" "$B/android-package/assets/full-addons/"
  done
  say "engines in the APK: $(ls "$B/android-package/assets/full-addons" 2>/dev/null | tr '\n' ' ')"
fi

# ---- the APK (Qt's androiddeployqt and Gradle; Gradle and the Android build plugins are downloaded here)
cmake --build "$B" --target quillbinder_make_apk > "$OUT/apk.log" 2>&1
rc=$?
apk="$B/android-build/quillbinder.apk"
# (unsigned, the public APK: where Gradle leaves it when androiddeployqt did not copy it)
[ -f "$apk" ] || apk=$(find "$B/android-build/build/outputs/apk" -name '*.apk' 2>/dev/null | sort | head -1)
say "apk: rc=$rc ($(mins))"
if [ $rc -ne 0 ] || [ ! -f "$apk" ]; then
  { grep -nE -B2 -A12 'FAILURE:|What went wrong|error:|Error:|Exception|Cannot|not found|failed' "$OUT/apk.log" | cut -c1-400 | head -150
    echo "---- the end of apk.log"; tail -40 "$OUT/apk.log"; } > "$OUT/errors.txt"
  ls -R "$B/android-build/build/outputs" > "$OUT/apk-outputs.txt" 2>&1
  say "result: apk failed"
  exit 0
fi
# ---- (Android 0.100.0, to-do item 120) the project's FFmpeg in place of Qt's: the five libraries replaced in the APK
# (stored, as Android maps them from the APK), the APK aligned to 16 KB again and a trial build signed again (the
# release workflow aligns and signs the public one)
FFREP=0
if [ -f "$FF/lib/libavcodec.so" ]; then
  fdir=$(mktemp -d)
  mkdir -p "$fdir/lib/$ABI"
  for l in libavcodec.so libavformat.so libavutil.so libswresample.so libswscale.so; do
    if unzip -l "$apk" "lib/$ABI/$l" > /dev/null 2>&1; then cp "$FF/lib/$l" "$fdir/lib/$ABI/"; FFREP=$((FFREP + 1)); fi
  done
  apkabs="$(cd "$(dirname "$apk")" && pwd)/$(basename "$apk")"
  frc=0
  (cd "$fdir" && zip -0 -q "$apkabs" lib/"$ABI"/*.so) && "$BT/zipalign" -f -P 16 4 "$apkabs" "$apkabs.aligned" \
    && mv "$apkabs.aligned" "$apkabs" || frc=$?
  if [ $frc -eq 0 ] && [ "$RELEASE" != 1 ]; then
    "$BT/apksigner" sign --ks "$QT_ANDROID_KEYSTORE_PATH" --ks-key-alias "$QT_ANDROID_KEYSTORE_ALIAS" \
      --ks-pass "pass:$QT_ANDROID_KEYSTORE_STORE_PASS" --key-pass "pass:$QT_ANDROID_KEYSTORE_KEY_PASS" "$apkabs" > "$OUT/ffmpeg-sign.log" 2>&1 || frc=$?
  fi
  say "ffmpeg into the APK: $FFREP of Qt's five libraries replaced, rc=$frc"
  rm -rf "$fdir"
else
  say "ffmpeg into the APK: no build of the project's (Qt's FFmpeg stays)"
fi
# for the license list: what Qt's build names as its parts, and the Java libraries Gradle put into the APK
ls "$QT_TARGET/sbom" > "$OUT/qt-sbom-files.txt" 2>&1
grep -hE '^(PackageName|PackageVersion|PackageLicenseConcluded|PackageLicenseDeclared|PackageDownloadLocation):' "$QT_TARGET"/sbom/*.spdx 2>/dev/null \
  | cut -c1-200 > "$OUT/qt-sbom.txt"
( cd "$B/android-build" && ./gradlew -q dependencies --configuration releaseRuntimeClasspath ) > "$OUT/gradle-dependencies.txt" 2>&1
name="Quillbinder-$ver-trial$build-android-$short.apk"
# (Android 0.100.0, to-do item 127) the label of the release workflow, else Android's label in CMakeLists.txt; none (1.0.0):
# and since 0.116.0 the file's name is without it, too: Quillbinder-<version>-Android.apk
vlabel=${QB_ANDROID_LABEL-$(sed -n 's/^set(APP_VERSION_LABEL_ANDROID *"\(.*\)")/\1/p' CMakeLists.txt)}
[ "$RELEASE" = 1 ] && name="Quillbinder-$ver-Android.apk"
[ "$RELEASE" = 1 ] && [ "$short" != arm64 ] && name="Quillbinder-$ver-android-$short.apk"   # (never released)
cp "$apk" "$OUT/$name"
say "apk file: $name $(stat -c %s "$OUT/$name") bytes, sha256 $(sha256sum "$OUT/$name" | cut -d' ' -f1)"

# ---- look at the APK: what Android will read from it, the signature, the libraries' alignment
fails=0
ok()  { say "  ok: $*"; }
bad() { say "  FAIL: $*"; fails=$((fails + 1)); }
"$BT/aapt2" dump badging "$OUT/$name" > "$OUT/apk-badging.txt" 2>&1
unzip -l "$OUT/$name" > "$OUT/apk-files.txt" 2>&1
say "checks:"
pkg=$(sed -n "s/^package: name='\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt")
code=$(sed -n "s/^package: .*versionCode='\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt")
vname=$(sed -n "s/^package: .*versionName='\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt")
minsdk=$(sed -n "s/^\(sdkVersion\|minSdkVersion\):'\([^']*\)'.*/\2/p" "$OUT/apk-badging.txt" | head -1)
target=$(sed -n "s/^targetSdkVersion:'\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt")
label=$(sed -n "s/^application-label:'\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt")
abis=$(sed -n "s/^native-code: //p" "$OUT/apk-badging.txt")
perms=$(sed -n "s/^uses-permission: name='\([^']*\)'.*/\1/p" "$OUT/apk-badging.txt" | tr '\n' ' ')
say "  package $pkg, version code $code, version name '$vname', label '$label', min SDK $minsdk, target SDK $target, native code $abis"
say "  permissions: ${perms:-none}"
if [ "$RELEASE" = 1 ]; then
  [ "$pkg" = "$APPID" ] && ok "the public app's permanent id ($pkg)" || bad "app id: $pkg, expected $APPID"
  [ -z "${QB_ANDROID_VERSION_NAME:-}" ] || [ "$vname" = "$QB_ANDROID_VERSION_NAME" ] && ok "version name '$vname'" \
    || bad "version name '$vname', expected '$QB_ANDROID_VERSION_NAME'"
else
  [ "$pkg" = "$APPID" ] && ok "the trial build's own app id" || bad "app id: $pkg"
fi
IFS=. read -r vmaj vmin vpat <<< "$ver"
want=$(( vmaj * 100000000 + vmin * 100000 + vpat * 1000 + build ))
[ "$code" = "$want" ] && ok "version code $code" || bad "version code $code, expected $want"
[ "$minsdk" = 28 ] && [ "$target" = 36 ] && ok "Android 9 (API 28) and later, built for API 36" || bad "min SDK $minsdk, target SDK $target"
# (0.111.0) a trial build stands beside the released app: a name of its own under the icon
wantlabel=Quillbinder; [ "$RELEASE" = 1 ] || wantlabel="Quillbinder Test"
[ "$label" = "$wantlabel" ] && ok "the app's name is $wantlabel" || bad "the app's name: $label, expected $wantlabel"
echo "$abis" | grep -q "'$ABI'" && [ "$(echo "$abis" | wc -w)" = 1 ] && ok "libraries for $ABI only" || bad "native code: $abis"
# The permissions: the access to the tablet's shared folders (projects and backups in Documents/Quillbinder) and
# nothing else; the one androidx adds for the app's own use (its name starts with the app's id) does not count.
# 1.0 (card N4): the camera, for the QR code of a Live Sync invitation (asked for at the first scan; not required).
other=$(echo "$perms" | tr ' ' '\n' | grep -v "^$pkg\." | grep -v '^$' | sort -u | tr '\n' ' ')
wantp="android.permission.CAMERA android.permission.CHANGE_WIFI_MULTICAST_STATE android.permission.FOREGROUND_SERVICE android.permission.FOREGROUND_SERVICE_DATA_SYNC android.permission.FOREGROUND_SERVICE_MICROPHONE android.permission.INTERNET android.permission.MANAGE_EXTERNAL_STORAGE android.permission.POST_NOTIFICATIONS android.permission.READ_EXTERNAL_STORAGE android.permission.RECORD_AUDIO android.permission.WRITE_EXTERNAL_STORAGE "
[ "$other" = "$wantp" ] && ok "the app asks only for the shared folders (all files; Android 9 and 10: storage), the internet and Live Sync's discovery, (Android 0.100.0) the microphone with its foreground service and notification, and (1.0) the camera for an invitation's QR code" \
  || bad "permissions asked for: $other"
# 0.109.0 (item 395): Android copies none of the app's files to the cloud backup, so the Quillbinder wallet (a PIN of 8 characters)
# never leaves the tablet in a backup where it could be tried with every PIN
"$BT/aapt2" dump xmltree --file AndroidManifest.xml "$OUT/$name" > "$OUT/apk-manifest.txt" 2>&1
grep -q 'android:allowBackup([^)]*)=false' "$OUT/apk-manifest.txt" \
  && ok "the app's files (the wallet among them) are kept out of Android's cloud backup" || bad "android:allowBackup is not false"
grep -q "maxSdkVersion='29'" "$OUT/apk-badging.txt" && ok "the storage permission is asked for on Android 9 and 10 only" \
  || bad "the storage permission has no upper Android version"
grep -q "lib/$ABI/libquillbinder_$ABI.so" "$OUT/apk-files.txt" && ok "the program's library is in the APK" || bad "the program's library is missing"
for l in Core Gui Widgets Svg Xml PrintSupport Pdf PdfWidgets Network; do
  grep -q "lib/$ABI/libQt6${l}_$ABI.so" "$OUT/apk-files.txt" || bad "Qt library missing in the APK: Qt6$l"
done
grep -q "lib/$ABI/libplugins_platforms_qtforandroid_$ABI.so" "$OUT/apk-files.txt" && ok "Qt's libraries and its Android platform plugin are in the APK" \
  || bad "Qt's Android platform plugin is missing"
# what the Linux program gets as add-ons: the plug-ins as libraries, the dictionaries as assets
missing=""
for l in libmarkdown-exporter libqb-name-generator libqb-scratch-pad libqb-sticky-notes libqb-story-arc libqb-text-statistics libqb-transcription-model libqb-import-word97 libqb-import-web; do
  grep -q "lib/$ABI/$l.so" "$OUT/apk-files.txt" || missing="$missing $l"
done
[ -z "$missing" ] && ok "the writing tools (the Story Arc Analyzer among them), the two importers (Word 97-2003, web pages) and the Markdown exporter are in the APK" \
  || bad "plug-ins missing in the APK:$missing"
# 1.0 (item 164): the WAN library and its crates' licenses
grep -q "lib/$ABI/libqbwan.so" "$OUT/apk-files.txt" && grep -q "assets/licenses/THIRD-PARTY-qbwan.txt" "$OUT/apk-files.txt" \
  && ok "libqbwan (Live Sync over the internet) and its crates' licenses are in the APK" || bad "libqbwan or its licenses are missing in the APK"
grep -q "lib/$ABI/libssl_3.so" "$OUT/apk-files.txt" && grep -q "lib/$ABI/libcrypto_3.so" "$OUT/apk-files.txt" \
  && ok "OpenSSL's two libraries are in the APK (https for the import of web pages)" || bad "OpenSSL's libraries are missing in the APK"
missing=""
for l in en_US en_GB de_DE de_AT de_CH; do
  grep -q "assets/dictionaries/$l.dic" "$OUT/apk-files.txt" && grep -q "assets/dictionaries/$l.aff" "$OUT/apk-files.txt" || missing="$missing $l"
done
[ -z "$missing" ] && ok "the spelling dictionaries are in the APK (English and German)" || bad "dictionaries missing in the APK:$missing"
# (Android 0.100.0, to-do item 120) the project's FFmpeg 9.1, not Qt's, in the APK
if [ -f "$FF/lib/libavcodec.so" ]; then
  fok=0
  for l in libavcodec.so libavformat.so libavutil.so libswresample.so libswscale.so; do
    [ "$(unzip -p "$OUT/$name" "lib/$ABI/$l" 2>/dev/null | sha256sum | cut -d' ' -f1)" = "$(sha256sum "$FF/lib/$l" | cut -d' ' -f1)" ] && fok=$((fok + 1))
  done
  [ $fok = 5 ] && ok "the project's FFmpeg $(cut -d' ' -f1 "$FF/version.txt") in the APK (five libraries)" || bad "the APK's FFmpeg: only $fok of five libraries are the project's"
fi
# (Android 0.106.0) the Name Generator's lists (the tool is a library of the APK; its data in assets/tool-data, root CMakeLists.txt)
nl=$(grep -c 'assets/tool-data/names/.*\.json$' "$OUT/apk-files.txt")
[ "$nl" -ge 62 ] && grep -q 'assets/tool-data/names/LICENSE-Faker.txt' "$OUT/apk-files.txt" \
  && ok "the Name Generator's $nl lists and their licence are in the APK (assets/tool-data/names)" || bad "the Name Generator's lists: $nl in the APK"
# (Android 0.100.0) the program's parts: Translation Helper and the four parts without libraries, in assets/builtin-addons
for id in translation-proofreading speech-transcription media-playback format-paperback-a5 scriptwriting-pack template-memoir themes-extra; do
  grep -q "assets/builtin-addons/$id.qbpkg" "$OUT/apk-files.txt" \
    && ok "the part $id is in the APK (assets/builtin-addons)" || bad "the part $id is missing in the APK"
done
# (Android 0.109.0, items 354 and 355) the full version: the three engine packages are inside the APK, under the program's names
if [ -n "${QB_AI_ENGINE_DIR:-}" ]; then
  for e in ai-engine handwriting-engine voice-engine; do
    grep -q "assets/full-addons/$e-android-$short.qbpkg" "$OUT/apk-files.txt" \
      && ok "the engine $e is in the APK (assets/full-addons)" || bad "the engine $e is missing in the APK"
  done
fi
grep -q "assets/full-addons/transcription-model.qbpkg" "$OUT/apk-files.txt" \
  && ok "the part transcription-model is in the APK (assets/full-addons)" || bad "the part transcription-model is missing in the APK"
# (Android 0.109.0, item 369) English and German only: no dictionary add-on is made
ls "$OUT/addons"/dictionary-*.qbpkg > /dev/null 2>&1 && bad "a dictionary add-on was made (the app has English and German only)" \
  || ok "no dictionary add-ons (English and German are inside the APK)"
if [ "$RELEASE" = 1 ]; then
  # unsigned here: the job "sign-apk" of the release workflow aligns and signs it with the project's Android key and
  # checks the result (signer, schemes, 16 KB borders)
  "$BT/apksigner" verify "$OUT/$name" > "$OUT/apk-signature.txt" 2>&1 && bad "the APK is signed already (it should be unsigned here)" \
    || ok "unsigned, for the job sign-apk"
else
"$BT/apksigner" verify --print-certs "$OUT/$name" > "$OUT/apk-signature.txt" 2>&1
rc=$?
cert=$(sed -n 's/^Signer #1 certificate SHA-256 digest: //p' "$OUT/apk-signature.txt")
KT=keytool
[ -x "${JAVA_HOME:-}/bin/keytool" ] && KT="$JAVA_HOME/bin/keytool"
keycert=$("$KT" -list -keystore "$QT_ANDROID_KEYSTORE_PATH" -storepass "$QT_ANDROID_KEYSTORE_STORE_PASS" 2>/dev/null \
  | sed -n 's/^Certificate fingerprint (SHA-256): //p' | tr -d ':' | tr 'A-F' 'a-f')
[ $rc -eq 0 ] && [ -n "$cert" ] && [ "$cert" = "$keycert" ] && ok "signed with the key for trial builds ($cert)" \
  || bad "signature: rc=$rc, certificate '$cert', the key's '$keycert'"
fi
# Android 15 and later may run with 16 KB memory pages: uncompressed libraries must sit at 16 KB borders in the APK
# (the unsigned public APK is aligned in the job sign-apk, before it is signed)
"$BT/zipalign" -c -P 16 -v 4 "$OUT/$name" > "$OUT/apk-zipalign.txt" 2>&1
rc=$?
if [ $rc -eq 0 ]; then ok "zipalign: 16 KB borders"
elif [ "$RELEASE" = 1 ]; then say "  note: not at 16 KB borders yet (aligned in the job sign-apk)"
else bad "zipalign -c -P 16: rc=$rc ($(tail -1 "$OUT/apk-zipalign.txt"))"; fi
# ... and the libraries' own segments must be aligned to 16 KB
READELF="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
mkdir -p "$OUT/tmp-libs"
unzip -q -o "$OUT/$name" "lib/$ABI/*.so" -d "$OUT/tmp-libs" 2> /dev/null
small=""
nlibs=0
# (audit ANDROIDFLOW-11) no library read, or a library without a LOAD segment, is a failure; every alignment below 16 KB
# (0x4000) counts, not only 0x1000
for so in "$OUT/tmp-libs/lib/$ABI"/*.so; do
  [ -f "$so" ] || continue
  nlibs=$((nlibs + 1))
  a=$("$READELF" -lW "$so" 2>/dev/null | awk '$1 == "LOAD" { print $NF }' | sort -u | tr '\n' ' ')
  echo "$(basename "$so") $(stat -c %s "$so") LOAD-align: $a" >> "$OUT/apk-libs.txt"
  [ -n "$a" ] || { small="$small $(basename "$so")(no LOAD)"; continue; }
  for x in $a; do [ $((x)) -lt $((0x4000)) ] && { small="$small $(basename "$so")($x)"; break; }; done
done
rm -rf "$OUT/tmp-libs"
if [ $nlibs -eq 0 ]; then bad "no library of lib/$ABI could be read from the APK"
elif [ -z "$small" ]; then ok "every library's segments are aligned to 16 KB or more ($nlibs libraries)"
else bad "libraries with segments under 16 KB:$small"; fi

# (audit ANDROIDPKG-3, -6) a public APK never goes out without what the program is built to carry: the encryption
# (RNP and Botan), the spell checking, OpenSSL, the AI engine's packages and the project's own FFmpeg 9.1; a trial build
# notes the gaps above and goes on
if [ "$RELEASE" = 1 ]; then
  grep -q 'Encryption: RNP and Botan' "$OUT/configure.log" && ok "release: the built-in encryption is inside (RNP and Botan)" \
    || bad "release: the program was configured without the encryption (crypto: see crypto.log)"
  [ -n "$HUNARGS" ] && ok "release: spell checking (Hunspell) is inside" || bad "release: the program was built without Hunspell"
  [ -n "$SSLARGS" ] && ok "release: OpenSSL is inside" || bad "release: the program was built without OpenSSL"
  for e in ai-engine handwriting-engine voice-engine; do
    [ -f "$OUT/addons/$e-android-$short.qbpkg" ] || bad "release: the engine package $e-android-$short.qbpkg was not made"
  done
  [ -f "$FF/lib/libavcodec.so" ] && [ "$FFREP" = 5 ] && [ "${frc:-1}" = 0 ] && ok "release: the project's FFmpeg replaced Qt's (5 libraries)" \
    || bad "release: the project's FFmpeg is not in the APK (built: $([ -f "$FF/lib/libavcodec.so" ] && echo yes || echo no), replaced $FFREP of 5, rc ${frc:-none})"
fi

if [ $fails -eq 0 ]; then
  say "result: ok"
else
  say "result: apk built, $fails checks failed"
fi
exit 0
