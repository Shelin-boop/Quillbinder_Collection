#!/usr/bin/env bash
# The system test on an emulated tablet (2026-11-14), run by .github/workflows/android-system-test.yml.
#
# The system test (tests/crashsafe: crash safety and usability; each case a process of its own) for Android: the test
# program is an app (tests/android), and this script starts it once per case on an emulated tablet:
#   - the app's data is cleared before each case (a fresh home, as the Linux runner gives each case), the access to
#     the shared folders given anew;
#   - the arguments of the start are written into a file the app reads (tests/android/st_android.cpp);
#   - the case's folder is on the tablet's shared storage, where a writer's projects are (Download/qbst/results);
#   - a case that does not end within its time is stopped; after each case the fresh process of the Linux
#     procedure checks what it left ("--verify");
#   - one line per case goes into st-summary.txt, the cases' logs into st-logs.tar.gz.
# Never stops at the first failure.
#
#   packaging/android/android-system-test.sh build <results dir>
#       builds the test program as an APK for the emulator (x86_64): <results dir>/qb-system-test.apk
#   packaging/android/android-system-test.sh run <results dir> <apk> [shard] [shards] [cases...]
#       runs cases on an emulated tablet
#
# shard/shards: this run takes the cases whose place in the list, modulo <shards>, is <shard> (several runs side by
# side); cases named after them are the only ones run, shared among the tablets the same way.
# QB_CS_PROFILE=quick|full|smoke (quick), QB_ST_TIME_FACTOR (a
# case may take this many times its estimate, which is from the Linux machine: 4), QB_ST_MAX_MIN (the whole run's
# limit in minutes: 300; cases left over are named). "build" needs what android-ci.sh needs; "run" needs the
# Android SDK's command line tools and /dev/kvm.
set -u
MODE=${1:?build or run}
OUT=${2:-results}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
if [ "$MODE" = run ]; then
  APKIN=${3:?the APK}
  SHARD=${4:-0}
  SHARDS=${5:-1}
  shift $(( $# < 5 ? $# : 5 ))
  ONLY="$*"
  SUM="$OUT/st-summary.txt"
else
  SHARD=0; SHARDS=1; ONLY=""
  SUM="$OUT/st-build-summary.txt"
fi
: > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
SDK=${ANDROID_SDK_ROOT:?}
ABI=x86_64
# (the Android phase, item 345) Android 16 (API 36), the app's target; QB_EMU_API names another (28, 34, 37: the short run).
# QB_EMU_TAG: the image's kind (default; google_apis has Google's ARM translation). Android 17's image is named android-37.0.
API=${QB_EMU_API:-36}
IMAGE="system-images;android-$([ "$API" = 37 ] && echo 37.0 || echo "$API");${QB_EMU_TAG:-default};x86_64"
PKG=io.github.shelin_boop.quillbinder.systemtest
ACT="$PKG/io.github.shelin_boop.quillbinder.PenActivity"   # (Android 0.100.0: Qt's activity with the pen's facts)
# (the Android phase) qb_start_app: the app's start, asked again while Android has not registered it (both phases use it)
. packaging/android/android-start-app.sh
DEV=/sdcard/Download/qbst
PROFILE=${QB_CS_PROFILE:-quick}
FACTOR=${QB_ST_TIME_FACTOR:-4}
MAXMIN=${QB_ST_MAX_MIN:-300}
# (Android 0.100.0) 1,920 x 1,200 pixels: the full interface, as the cases expect (below 1,920 x 1,080 the program's own
# choice is the small one, View > Small Interface > Automatic; the small interface has suites of its own)
W=${QB_EMU_WIDTH:-1920}; H=${QB_EMU_HEIGHT:-1200}; DPI=${QB_EMU_DPI:-160}

if [ "$MODE" = build ]; then
say "commit: ${GITHUB_SHA:-local}"
NDK=${ANDROID_NDK_ROOT:?}
# ---- the test program as an APK for the emulator's ABI (with the test switches, as the Linux test builds)
qtver=$(sed -n 's/^set(QB_QT_VERSION *"\(.*\)")/\1/p' CMakeLists.txt)
QT_TARGET="${QT_ANDROID_BASE:?}/$qtver/android_x86_64"
QT_HOST="$QT_ANDROID_BASE/$qtver/gcc_64"
BT="$SDK/build-tools/${QB_BUILD_TOOLS:-none}"
[ -d "$BT" ] || BT=$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -1)
LAUNCH=""
command -v sccache > /dev/null 2>&1 && LAUNCH="-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache"
# the program's packs (D1, as packaging/android/android-ci.sh), else built; the dictionaries as assets: the cases meet
# the same program as the tablet's APK (2026-11-16: the first run had neither Hunspell nor OpenSSL, and the spelling and
# web page cases failed for it; Android 0.100.0, audit ANDROIDPKG-5: the encryption and the AI engine too, so that the
# encrypted variants encrypt and the engine cases load it)
pack() { # <name> <dir> <script args...>
  local name=$1 dir=$2; shift 2
  bash packaging/android/android-deps-pack.sh get "$name-$ABI" "$NDK" "$dir" > "$OUT/st-$name.log" 2>&1 || "$@" >> "$OUT/st-$name.log" 2>&1
}
pack hunspell "$PWD/.hunspell/$ABI" bash packaging/android/android-hunspell.sh "$NDK" "$ABI" "$PWD/.hunspell/$ABI"
pack openssl "$PWD/.openssl/$ABI" bash packaging/android/android-openssl.sh "$NDK" "$ABI" "$PWD/.openssl/$ABI"
pack crypto "$PWD/.crypto/$ABI" bash packaging/android/android-crypto.sh "$NDK" "$ABI" "$PWD/.crypto/$ABI"
# (Android 0.114.0) without them the program is built with no encryption at all, and the tests run for hours for nothing
[ -f "$PWD/.crypto/$ABI/lib/librnp.a" ] || { tail -15 "$OUT/st-crypto.log" >> "$SUM"; say "result: build failed (the encryption libraries)"; exit 0; }
pack aiengine "$PWD/.aiengine/$ABI" bash packaging/android/android-ai-engine.sh "$NDK" "$ABI" "$PWD/.aiengine/$ABI"
bash packaging/android/android-onnxruntime.sh "$ABI" "$PWD/.onnxruntime/$ABI" > "$OUT/st-onnxruntime.log" 2>&1
# (Android 0.106.0, item 199: no espeak-ng any more; it was Kokoro's, and libqbvoice is in its place)
HUNARGS=""
[ -f "$PWD/.hunspell/$ABI/lib/libhunspell-1.7.a" ] && HUNARGS="-DQB_HUNSPELL_INCLUDE=$PWD/.hunspell/$ABI/include -DQB_HUNSPELL_LIB=$PWD/.hunspell/$ABI/lib/libhunspell-1.7.a"
SSLARGS=""
[ -f "$PWD/.openssl/$ABI/lib/libssl_3.so" ] && SSLARGS="-DQB_ANDROID_OPENSSL=$PWD/.openssl/$ABI"
[ -f "$PWD/.crypto/$ABI/lib/librnp.a" ] && SSLARGS="$SSLARGS -DQB_CRYPTO_DIR=$PWD/.crypto/$ABI"
[ -f "$PWD/.aiengine/$ABI/lib/libggml.so" ] && export QB_AI_ENGINE_DIR="$PWD/.aiengine/$ABI"
# (Android 0.106.0, items 341, 344) the real parts of the cases over the internet and of Read Aloud with the real voice (S-F12, S-F14):
# libqbwan and libqbvoice, into the app (tests/android/CMakeLists.txt; the WAN library cache of the workflow keeps their crates)
ANDROID_NDK_ROOT="$NDK" bash tools/build-qbwan.sh android "$ABI" "$PWD/.qbwan/$ABI" > "$OUT/st-qbwan.log" 2>&1
say "qbwan: rc=$?, $(grep -E '^(library|version):' "$OUT/st-qbwan.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
ANDROID_NDK_ROOT="$NDK" bash tools/build-qbvoice.sh android "$ABI" "$PWD/.qbvoice/$ABI" > "$OUT/st-qbvoice.log" 2>&1
say "qbvoice: rc=$?, $(grep -E '^(library|version):' "$OUT/st-qbvoice.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
[ -f "$PWD/.qbvoice/$ABI/lib/libqbvoice.so" ] && SSLARGS="$SSLARGS -DQB_QBVOICE_DIR=$PWD/.qbvoice/$ABI"
ASSETS="$PWD/.apk-assets"
rm -rf "$ASSETS"
mkdir -p "$ASSETS"
bash packaging/android/android-dictionaries.sh "$ASSETS" > "$OUT/st-dictionaries.log" 2>&1
say "packs: $(for n in hunspell openssl crypto aiengine; do printf '%s %s; ' $n "$(grep -E -m1 '^(from the pack|no pack)' "$OUT/st-$n.log" | cut -c1-40)"; done)args: ${HUNARGS:+hunspell }${SSLARGS:-none}; dictionaries: $(ls "$ASSETS/dictionaries" 2>/dev/null | grep -c '\.dic$') ($(mins))"
. packaging/android/android-trial-key.sh
B="build-android-st-$ABI"
cmake -S . -B "$B" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$QT_TARGET/lib/cmake/Qt6/qt.toolchain.cmake" \
  -DQT_HOST_PATH="$QT_HOST" \
  -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" \
  -DQT_ANDROID_SIGN_APK=ON \
  -DQT_ANDROID_SDK_BUILD_TOOLS_REVISION="$(basename "$BT")" \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
  -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 -DCMAKE_MODULE_LINKER_FLAGS=-Wl,-z,max-page-size=16384 \
  -DQB_ANDROID_BUILD="$(( ${QB_ANDROID_BUILD:-0} % 1000 ))" \
  $LAUNCH $HUNARGS $SSLARGS -DQB_ANDROID_ASSETS="$ASSETS" \
  -DQB_BUILD_TESTS=OFF -DQB_TEST_SWITCHES=ON -DQB_ANDROID_SYSTEM_TEST=ON -DQB_BUILD_TOOLS=OFF -DQB_BUILD_TOOL_PLUGINS=ON \
  -DQB_BUILD_IMPORTER_PLUGINS=ON -DQB_BUILD_MEDIA_PLUGIN=ON -DQB_BUILD_EXAMPLE_PLUGIN=ON \
  > "$OUT/st-configure.log" 2>&1
rc=$?
say "configure: rc=$rc ($(mins))"
if [ $rc -ne 0 ]; then
  tail -60 "$OUT/st-configure.log" > "$OUT/st-errors.txt"
  say "result: configure failed"; exit 0
fi
cmake --build "$B" --target qb_system_test -- -k 0 > "$OUT/st-build.log" 2>&1
rc=$?
grep -E ': (fatal )?error: |^ld(\.lld)?: error|: undefined (reference|symbol)|^FAILED:|ninja: (error|build stopped)' "$OUT/st-build.log" \
  | sort -u > "$OUT/st-errors.txt"
say "build: rc=$rc, error lines $(grep -c 'error' "$OUT/st-errors.txt"), failed files $(grep -c '^FAILED:' "$OUT/st-errors.txt") ($(mins))"
if [ $rc -ne 0 ]; then
  grep -nE -m 80 -A4 ': (fatal )?error: ' "$OUT/st-build.log" | cut -c1-400 > "$OUT/st-errors-context.txt"
  say "result: build failed"; exit 0
fi
cmake --build "$B" --target qb_system_test_make_apk > "$OUT/st-apk.log" 2>&1
rc=$?
APK=$(find "$B/tests/android" -name '*.apk' 2>/dev/null | head -1)
say "apk: rc=$rc, ${APK:-none} ($(mins))"
if [ $rc -ne 0 ] || [ -z "$APK" ]; then
  { grep -nE -B2 -A12 'FAILURE:|What went wrong|error:|Error:|Exception|Cannot|not found|failed' "$OUT/st-apk.log" | cut -c1-400 | head -150
    echo "---- the end of st-apk.log"; tail -40 "$OUT/st-apk.log"; } > "$OUT/st-errors.txt"
  say "result: apk failed"; exit 0
fi
cp "$APK" "$OUT/qb-system-test.apk"
say "test program: qb-system-test.apk $(stat -c %s "$OUT/qb-system-test.apk") bytes"
# (Android 0.100.0, audit ANDROIDFLOW-6) Speech Transcription's part, as the cases look for it in <build>/addons-dist (the
# run mode puts it there on the tablet): recording, the foreground service and Transcribe run on the tablet too
mkdir -p "$OUT/addons-dist"
if cmake --build "$B" --target qb-speech qb-speech-impl > "$OUT/st-speech-build.log" 2>&1; then
  bash packaging/android/android-speech.sh "$B" "$ABI" "$OUT/addons-dist" "${QB_AI_ENGINE_DIR:-}" > "$OUT/st-speech.log" 2>&1
  say "speech transcription: rc=$?, $(tail -1 "$OUT/st-speech.log" | cut -c1-140)"
else
  say "speech transcription: not built ($(grep -m1 -E 'error|unknown target' "$OUT/st-speech-build.log" | cut -c1-150))"
fi
# (F1, A-M01) Media Playback's part, the same way: its plug-in and player (Qt Multimedia and FFmpeg are in the APK)
if cmake --build "$B" --target qb-media qb-media-impl > "$OUT/st-media-build.log" 2>&1; then
  bash packaging/android/android-media.sh "$B" "$ABI" "$OUT/addons-dist" > "$OUT/st-media.log" 2>&1
  say "media playback: rc=$?, $(tail -1 "$OUT/st-media.log" | cut -c1-140)"
else
  say "media playback: not built ($(grep -m1 -E 'error|unknown target' "$OUT/st-media-build.log" | cut -c1-150))"
fi
# (Android 0.106.0, item 162) the engine packages for this processor, as the release makes them for the tablets (ai-engine with
# whisper.cpp and qwentts.cpp, voice-engine): A-R02 installs them as a writer's Install the Engine does and works with real models
mkdir -p "$OUT/addons-dist/engines"
if [ -n "${QB_AI_ENGINE_DIR:-}" ] && cmake --build "$B" --target qbai > "$OUT/st-engines-build.log" 2>&1; then
  bash packaging/android/android-engines.sh "$B" "$ABI" "$OUT/addons-dist/engines" "$QB_AI_ENGINE_DIR" "" "$PWD/.qbvoice/$ABI" > "$OUT/st-engines.log" 2>&1
  say "engine packages for A-R02: rc=$?, $(ls "$OUT/addons-dist/engines" | tr '\n' ' ')"
else
  say "engine packages for A-R02: not built ($(grep -m1 -E 'error|unknown target' "$OUT/st-engines-build.log" 2>/dev/null | cut -c1-150))"
fi
# (Android 0.106.0, item 343, S-A09) the build's own Scratch Pad plug-in for the tablet, as the case looks for it in <build>/tool-plugins
mkdir -p "$OUT/tool-plugins"
sp=$(find "$B" -name 'libqb-scratch-pad*.so' 2>/dev/null | head -1)
[ -n "$sp" ] && cp "$sp" "$OUT/tool-plugins/libqb-scratch-pad.so"
say "tool plug-ins for the cases: $(ls "$OUT/tool-plugins" | tr '\n' ' ')"
# (Android 0.109.0, A-R02) whisper.cpp's sample recording of the engine's version, where the speech cases look for it
# (<build>/tool-plugins/speech/samples/jfk.wav), as android-tests.sh puts it there for the suites
WCOMMIT=$(sed -n 's/^WHISPER_COMMIT=//p' tools/get-ai-engine.sh | head -1)
mkdir -p "$OUT/tool-plugins/speech/samples"
curl -fsSL --retry 3 -o "$OUT/tool-plugins/speech/samples/jfk.wav" \
  "https://raw.githubusercontent.com/ggml-org/whisper.cpp/$WCOMMIT/samples/jfk.wav" || rm -f "$OUT/tool-plugins/speech/samples/jfk.wav"
say "the speech sample for A-R02: $(ls "$OUT/tool-plugins/speech/samples" | tr '\n' ' ') ($WCOMMIT)"
# (Android 0.106.0, item 343, S-A08) the Translation Helper's own plug-in with its test switches and the stand-in of its engine
# (tests/crashsafe/tp-standin), built for the tablet: <build>/tp-st on the tablet
if cmake -S tests/crashsafe/tp-standin -B "$B-tp-st" -G Ninja -DCMAKE_BUILD_TYPE=Release \
     -DCMAKE_TOOLCHAIN_FILE="$QT_TARGET/lib/cmake/Qt6/qt.toolchain.cmake" -DQT_HOST_PATH="$QT_HOST" \
     -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" > "$OUT/st-tp-st.log" 2>&1 \
   && cmake --build "$B-tp-st" --target qb-translation-proofreading qb-tp-standin >> "$OUT/st-tp-st.log" 2>&1; then
  mkdir -p "$OUT/tool-plugins/tp-st/addon/plugins" "$OUT/tool-plugins/tp-st/engine"
  cp "$B-tp-st"/addon/plugins/*.so "$OUT/tool-plugins/tp-st/addon/plugins/" 2>/dev/null
  cp "$B-tp-st"/engine/*.so "$OUT/tool-plugins/tp-st/engine/" 2>/dev/null
  say "the Translation Helper's stand-in for S-A08: $(ls "$OUT/tool-plugins/tp-st/addon/plugins" "$OUT/tool-plugins/tp-st/engine" | tr '\n' ' ')"
else
  say "the Translation Helper's stand-in for S-A08: not built ($(grep -m1 -E 'error' "$OUT/st-tp-st.log" | cut -c1-150))"
fi
# (Android 0.106.0, item 343, S-Z05) keys of other kinds than the program makes (RSA, version 5), made by gpg here: a tablet has none
mkdir -p "$OUT/tool-plugins/gpg-keys"
gh=$(mktemp -d)
for kind in rsa2048 ed448; do
  GNUPGHOME=$gh gpg --batch --pinentry-mode loopback --passphrase '' --quick-gen-key "Kind $kind <k$kind@example.org>" "$kind" default never > /dev/null 2>&1
  GNUPGHOME=$gh gpg --batch --armor --export "k$kind@example.org" > "$OUT/tool-plugins/gpg-keys/$kind.asc" 2>/dev/null
  [ -s "$OUT/tool-plugins/gpg-keys/$kind.asc" ] || rm -f "$OUT/tool-plugins/gpg-keys/$kind.asc"
done
gpgconf --homedir "$gh" --kill all > /dev/null 2>&1; rm -rf "$gh"
say "keys of other kinds for S-Z05: $(ls "$OUT/tool-plugins/gpg-keys" | tr '\n' ' ')"
command -v sccache > /dev/null 2>&1 && sccache --show-stats > "$OUT/st-sccache.txt" 2>&1
say "result: ok"
exit 0
fi

# ================================================================ run
say "commit: ${GITHUB_SHA:-local}; shard $SHARD of $SHARDS; profile $PROFILE; cases named: ${ONLY:-none}"
[ -f "$APKIN" ] || { say "result: no APK ($APKIN)"; exit 1; }
cp "$APKIN" /tmp/qb-system-test.apk
# room on the disk for the emulator (as android-emulator.sh)
if [ -n "${GITHUB_ACTIONS:-}" ]; then
  for d in "$SDK"/ndk/*; do sudo rm -rf "$d"; done
  sudo rm -rf /usr/share/dotnet /opt/ghc /usr/local/share/boost /opt/hostedtoolcache/CodeQL 2>/dev/null
fi
say "disk: $(df -h --output=avail / | tail -1 | tr -d ' ') free"

# ---- the emulator
SDKM=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager 2>/dev/null | sort -V | tail -1)
AVDM=$(dirname "${SDKM:-/none/x}")/avdmanager
if [ ! -x "$SDKM" ]; then say "result: no sdkmanager in $SDK/cmdline-tools"; exit 1; fi
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules > /dev/null
sudo udevadm control --reload-rules
sudo udevadm trigger --name-match=kvm
# (Android 0.109.2) up to three times: a damaged download ("Error on ZipFile unknown archive") left tablet 12 of the run 51167148684
# without Android, and none of its cases ran
: > "$OUT/st-sdk.log"
for try in 1 2 3; do
  yes 2>/dev/null | "$SDKM" --install "emulator" "platform-tools" "$IMAGE" >> "$OUT/st-sdk.log" 2>&1
  say "system image: rc=$?, $IMAGE ($(mins))"
  [ -n "$(ls "$SDK/${IMAGE//;//}"/*.img 2>/dev/null)" ] && [ -x "$SDK/emulator/emulator" ] && break
  say "  (not whole after try $try)"
  rm -rf "$SDK/${IMAGE//;//}" "$SDK/.temp"
  sleep 20
done
export ANDROID_AVD_HOME="$HOME/.android/avd"
mkdir -p "$ANDROID_AVD_HOME"
echo no | "$AVDM" create avd --force -n qbtablet -k "$IMAGE" >> "$OUT/st-sdk.log" 2>&1
CFG="$ANDROID_AVD_HOME/qbtablet.avd/config.ini"
if [ ! -f "$CFG" ]; then say "result: the virtual device could not be made"; exit 1; fi
sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$CFG"
{
  echo "hw.lcd.width=$W"; echo "hw.lcd.height=$H"; echo "hw.lcd.density=$DPI"
  # (Android 0.106.0, item 162) 6 GB and 12 GB of storage: A-R03's Qwen3 1.7B asks for about 2.8 GB, and the real models are on the
  # tablet twice (pushed, then in the app's folder); the runner has 16 GB
  echo "hw.initialOrientation=landscape"; echo "hw.keyboard=yes"; echo "hw.ramSize=6144"; echo "disk.dataPartition.size=12G"
  echo "hw.gpu.enabled=yes"; echo "showDeviceFrame=no"
} >> "$CFG"
# (Android 0.109.0) the emulator's drawing: SwiftShader (swiftshader_indirect). ANGLE on SwiftShader's Vulkan (swangle_indirect),
# tried in the full run of 2026-12-20 because the other had stalled a program's drawing in eglSwapBuffers, stalled in the same
# cases all the same (a window that is not shown waits for a free buffer) and made every frame about ten times as slow (the typing
# gate's median from 3 ms to 28 ms in S-W11 and S-V05: five cases failed it); it stays the fallback when the tablet does not start
# with SwiftShader (QB_EMU_GPU names one)
GPU=${QB_EMU_GPU:-swiftshader_indirect}
ADBBIN="$SDK/platform-tools/adb"
"$ADBBIN" start-server > /dev/null 2>&1
# (Android 0.109.2) ten minutes at the most for one call: a call that never came back held a tablet of the run 51081007657 for an hour
# (Android 0.106.0, item 341) this tablet by its serial: a second one joins for the cases of two computers in one network
printf '#!/bin/sh\nexec timeout -k 5 600 "%s" -s emulator-5554 "$@"\n' "$ADBBIN" > /tmp/qb-adb-a; chmod +x /tmp/qb-adb-a
printf '#!/bin/sh\nexec timeout -k 5 600 "%s" -s emulator-5556 "$@"\n' "$ADBBIN" > /tmp/qb-adb-b; chmod +x /tmp/qb-adb-b
ADB=/tmp/qb-adb-a
ADBB=/tmp/qb-adb-b
booted=0
FALLBACK_GPU=swangle_indirect; [ "$GPU" = swangle_indirect ] && FALLBACK_GPU=swiftshader_indirect
for gpu in "$GPU" "$FALLBACK_GPU"; do
  "$SDK/emulator/emulator" -avd qbtablet -port 5554 -no-window -no-audio -no-boot-anim -no-snapshot -gpu "$gpu" \
    -no-metrics > "$OUT/st-emulator.log" 2>&1 &
  EMU=$!
  for _ in $(seq 1 150); do
    if [ "$("$ADB" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; then booted=1; break; fi
    kill -0 $EMU 2>/dev/null || break
    sleep 4
  done
  [ $booted -eq 1 ] && { GPU=$gpu; break; }
  [ "$gpu" = "$FALLBACK_GPU" ] && break
  say "emulator: no start with -gpu $gpu ($(mins)), once more with $FALLBACK_GPU"
  kill $EMU 2>/dev/null; sleep 5; kill -9 $EMU 2>/dev/null; "$ADB" kill-server > /dev/null 2>&1; "$ADBBIN" start-server > /dev/null 2>&1
done
say "emulator: booted=$booted, drawing $GPU ($(mins))"
if [ $booted -ne 1 ]; then
  tail -30 "$OUT/st-emulator.log" >> "$SUM"
  kill $EMU 2>/dev/null
  say "result: the emulator did not start"; exit 1
fi
sleep 10
"$ADB" shell input keyevent 82 > /dev/null 2>&1
for s in window_animation_scale transition_animation_scale animator_duration_scale; do "$ADB" shell settings put global $s 0 > /dev/null 2>&1; done
# the screen stays on, and no screen lock (a long run)
"$ADB" shell svc power stayon true > /dev/null 2>&1
"$ADB" shell settings put system screen_off_timeout 2147483647 > /dev/null 2>&1
# (Android 0.109.2) Android's notice "Viewing full screen" lies over the first window that fills the screen until somebody closes it;
# a writer has closed it long ago. And room for the program's own lines of a case with a few hundred taps
"$ADB" shell settings put secure immersive_mode_confirmations confirmed > /dev/null 2>&1
"$ADB" logcat -G 8M > /dev/null 2>&1
# (Android 0.109.0) Android's freezer of cached apps stops every thread of a process with no window in front, ten seconds after it
# went behind: the case's own process, while a program it started was in front (the case's thread and its watch stood still for
# thirteen minutes, until the time limit's stack dump woke the process: X-01, X-09, the run on 5f3d271), and a program behind
# another, which then took connections in the kernel and answered none (Live Sync between two programs on one tablet). A writer's
# tablet keeps it: there the app in front is the writer's.
no_freezer() {   # $1: the adb of the tablet
  "$1" shell settings put global cached_apps_freezer disabled > /dev/null 2>&1
  "$1" shell device_config put activity_manager_native_boot use_freezer false > /dev/null 2>&1
  "$1" shell dumpsys activity settings 2>/dev/null | tr -d '\r' | grep -m1 -i 'use_freezer' | sed 's/^ *//'
}
"$ADB" root > /dev/null 2>&1; sleep 4; "$ADB" wait-for-device > /dev/null 2>&1; sleep 2
FREEZER=$(no_freezer "$ADB")
case "$FREEZER" in
  *true*)   # (taken over only at the framework's start)
    "$ADB" shell stop > /dev/null 2>&1; sleep 3; "$ADB" shell start > /dev/null 2>&1
    for _ in $(seq 1 60); do [ "$("$ADB" shell getprop sys.boot_completed | tr -d '\r')" = 1 ] && break; sleep 3; done
    sleep 15
    "$ADB" shell input keyevent 82 > /dev/null 2>&1
    FREEZER="after the framework's restart: $("$ADB" shell dumpsys activity settings 2>/dev/null | tr -d '\r' | grep -m1 -i 'use_freezer' | sed 's/^ *//')" ;;
esac
say "the freezer of cached apps: ${FREEZER:-not shown}"
say "device: Android $("$ADB" shell getprop ro.build.version.release | tr -d '\r') (API $("$ADB" shell getprop ro.build.version.sdk | tr -d '\r')), screen $("$ADB" shell wm size | tr -d '\r' | tr '\n' ' ')"
# (Android 0.106.0, S-W17's German half) the emulator's AT keyboard with Android's German layout: its own key character map
# (Android's generic map with the German overlay of InputDevices.apk laid over it, packaging/android/kcm-keys.py), which Android
# reads from /data/system/devices/keychars when the framework starts; the case's keys go into that keyboard's device node
# (outside step "evkeys de"). TestInput's keys use the virtual keyboard's own map, so no other case sees the change.
KBD_DE=0
if [ -z "$ONLY" ] || [[ " $ONLY " == *" S-W17 "* ]]; then
  d=/tmp/qb-kbd; rm -rf "$d"; mkdir -p "$d"
  "$ADB" pull "$("$ADB" shell pm path com.android.inputdevices | head -1 | cut -d: -f2 | tr -d '\r')" "$d/InputDevices.apk" > /dev/null 2>&1
  "$ADB" pull /system/usr/keychars/Generic.kcm "$d/" > /dev/null 2>&1
  "$ADB" pull /system/usr/keylayout/Generic.kl "$d/" > /dev/null 2>&1
  unzip -o -q -j "$d/InputDevices.apk" res/raw/keyboard_layout_german.kcm -d "$d" 2>/dev/null
  node=$("$ADB" shell getevent -pl 2>/dev/null | tr -d '\r' | awk '/^add device/ {n=$4} /name:/ && /AT Translated Set 2 keyboard/ {print n; exit}')
  ident=$("$ADB" shell dumpsys input | tr -d '\r' | grep -A6 'AT Translated Set 2 keyboard' | grep -m1 -oE 'vendor=0x[0-9a-f]+, product=0x[0-9a-f]+')
  if [ -f "$d/keyboard_layout_german.kcm" ] && [ -n "$node" ] \
     && python3 -I packaging/android/kcm-keys.py merge "$d/Generic.kcm" "$d/keyboard_layout_german.kcm" "$d/de.kcm" \
     && python3 -I packaging/android/kcm-keys.py plan "$d/de.kcm" "$d/Generic.kl" "$d/keys-de.sh" "$d/keys-de.expected" "$node" > "$d/plan.txt"; then
    "$ADB" shell mkdir -p /data/system/devices/keychars > /dev/null 2>&1
    "$ADB" push "$d/de.kcm" /data/system/devices/keychars/AT_Translated_Set_2_keyboard.kcm > /dev/null 2>&1
    v=$(echo "$ident" | sed -E 's/vendor=0x([0-9a-f]+), product=0x([0-9a-f]+)/\1 \2/')
    [ -n "$v" ] && "$ADB" push "$d/de.kcm" "/data/system/devices/keychars/$(printf 'Vendor_%04x_Product_%04x' "0x${v% *}" "0x${v#* }").kcm" > /dev/null 2>&1
    "$ADB" shell "chmod 644 /data/system/devices/keychars/*.kcm; restorecon -R /data/system/devices" > /dev/null 2>&1
    "$ADB" shell stop > /dev/null 2>&1; sleep 3; "$ADB" shell start > /dev/null 2>&1
    for _ in $(seq 1 60); do [ "$("$ADB" shell getprop sys.boot_completed | tr -d '\r')" = 1 ] && break; sleep 3; done
    sleep 15
    "$ADB" shell input keyevent 82 > /dev/null 2>&1
    kcm=$("$ADB" shell dumpsys input | tr -d '\r' | grep -A25 'AT Translated Set 2 keyboard' | grep -m1 'KeyCharacterMapFile' | sed 's/^ *//')
    case "$kcm" in *"/data/system/devices/keychars/"*) KBD_DE=1 ;; esac
    say "the AT keyboard ($node, $ident) in German: $([ $KBD_DE = 1 ] && echo yes || echo NO), $kcm; $(cat "$d/plan.txt")"
  else
    say "the AT keyboard in German: not made (layout file $([ -f "$d/keyboard_layout_german.kcm" ] && echo there || echo missing), node '${node}')"
  fi
fi
# (0.111.0) the app is installed once the tablet's user is unlocked, and its own folder is looked for: tablet 5 of the run 52082826900
# had the app installed without it ("Failed to ensure /data/user/0/.../files: mkdir failed: ENOENT", from the first case to the last), so
# no case there could start a second program (the launcher's "every slot stayed busy for 60 s"): C-36, S-P01, S-F09 and X-03 failed,
# before that S-I12 and S-F03 on tablet 13 of the run 52070150806. "pm clear" keeps such an app as it is; a new install makes the folder
own_folder() { [ "$("$1" shell "[ -d /data/user/0/$PKG ] && echo y" < /dev/null 2>/dev/null | tr -d '\r')" = y ]; }   # $1: the tablet's adb
install_app() {   # $1: the tablet's adb, $2: the file for the install's answer
  local try rc=1
  for try in 1 2 3; do
    for _ in $(seq 1 40); do
      "$1" shell am get-started-user-state 0 < /dev/null 2>/dev/null | grep -q RUNNING_UNLOCKED && break
      sleep 3
    done
    "$1" install -r /tmp/qb-system-test.apk > "$2" 2>&1; rc=$?
    { [ $rc -ne 0 ] || own_folder "$1"; } && return $rc
    say "the app was installed without its own folder (try $try): once more"
    "$1" uninstall "$PKG" > /dev/null 2>&1
    sleep 15
  done
  return $rc
}
install_app "$ADB" "$OUT/st-install.txt"
say "install: rc=$?, $(tail -1 "$OUT/st-install.txt" | tr -d '\r'); the app's own folder: $(own_folder "$ADB" && echo there || echo MISSING)"
# (Android 0.106.0) the launcher of the second processes must be a file of the app's library folder (Android runs no program from
# elsewhere): its native libraries extracted at the install
LIBDIR=$("$ADB" shell "dirname \$(pm path $PKG | head -1 | cut -d: -f2)" | tr -d '\r')/lib/x86_64
say "the app's library folder: $("$ADB" shell "ls $LIBDIR 2>/dev/null | wc -l" | tr -d '\r') files; the launcher: $("$ADB" shell "ls -l $LIBDIR/libqbchild.so 2>&1" | tr -d '\r' | cut -c1-120)"

alive() { "$ADB" shell pidof "$PKG" 2>/dev/null | tr -d '\r'; }

# (Android 0.106.0, item 344) S-F14's voice: Pocket TTS's English voice (the files resources/ai/models.json names, checked by their
# SHA-256), downloaded here and put on the tablet once (<build>/pocket-en, QB_CS_POCKET_DIR: the case reads it from there)
POCKET_DONE=0
fetch_pocket() {
  [ $POCKET_DONE = 1 ] && return 0
  POCKET_DONE=1
  local d=/tmp/qb-pocket-en n=0
  mkdir -p "$d"
  python3 -I - resources/ai/models.json https://github.com/Shelin-boop/Quillbinder_Collection/releases/download > /tmp/qb-pocket.txt << 'PYEOF'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
ms = d.get("models", d) if isinstance(d, dict) else d
m = next(x for x in ms if x.get("id") == "pocket-en")
for f in m["files"]:
    url = f.get("url") or f"{sys.argv[2]}/{m.get('release', 'models-5')}/{f.get('asset') or f['name']}"
    print(url, f["name"], f["sha256"])
PYEOF
  while read -r url file sha; do
    curl -fsSL --retry 3 -o "$d/$file" "$url" && [ "$(sha256sum < "$d/$file" | cut -d' ' -f1)" = "$sha" ] && n=$((n + 1)) || say "pocket-en: $file failed"
  done < /tmp/qb-pocket.txt
  "$ADB" shell mkdir -p "$DEV/build/pocket-en" > /dev/null 2>&1
  for f in "$d"/*; do "$ADB" push "$f" "$DEV/build/pocket-en/" > /dev/null 2>&1; done
  say "pocket-en for S-F14: $n file(s) on the tablet ($(mins))"
}

# (Android 0.106.0, item 162) A-R02's real models: Pocket TTS's English voice and Whisper (the files resources/ai/models.json names,
# checked by their SHA-256), put on the tablet once (<build>/models/<id>); the engine packages beside them (<build>/addons-dist/engines)
# fetch_model <catalog> <id>: one model of a catalog (the program's, or an add-on's: A-R03's Qwen3 1.7B)
fetch_model() {
  local catalog=$1 id=$2 d n=0
  [ -n "$("$ADB" shell "ls $DEV/build/models/$id 2>/dev/null" | tr -d '\r')" ] && return 0
  d=/tmp/qb-model-$id; mkdir -p "$d"
  python3 -I - "$catalog" https://github.com/Shelin-boop/Quillbinder_Collection/releases/download "$id" > /tmp/qb-model.txt << 'PYEOF'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
ms = d.get("models", d) if isinstance(d, dict) else d
m = next(x for x in ms if x.get("id") == sys.argv[3])
for f in m["files"]:
    url = f.get("url") or f"{sys.argv[2]}/{m.get('release', 'models-5')}/{f.get('asset') or f['name']}"
    print(url, f["name"], f["sha256"])
PYEOF
  while read -r url file sha; do
    [ -s "$d/$file" ] && [ "$(sha256sum < "$d/$file" | cut -d' ' -f1)" = "$sha" ] && { n=$((n + 1)); continue; }
    curl -fsSL --retry 3 -o "$d/$file" "$url" && [ "$(sha256sum < "$d/$file" | cut -d' ' -f1)" = "$sha" ] && n=$((n + 1)) || say "$id: $file failed"
  done < /tmp/qb-model.txt
  "$ADB" shell mkdir -p "$DEV/build/models/$id" > /dev/null 2>&1
  for f in "$d"/*; do "$ADB" push "$f" "$DEV/build/models/$id/" > /dev/null 2>&1; done
  say "$id: $n file(s) on the tablet, $(du -sh "$d" | cut -f1) ($(mins))"
}
MODELS_DONE=0
fetch_models() {
  [ $MODELS_DONE = 1 ] && return 0
  MODELS_DONE=1
  fetch_model resources/ai/models.json pocket-en
  fetch_model resources/ai/models.json whisper-large-v3-turbo-q8
  push_engines
}
# (Android 0.109.0) the engine packages alone, for S-F14's Read Aloud (A-R02 takes them with its models)
ENGINES_DONE=0
push_engines() {
  [ $ENGINES_DONE = 1 ] && return 0
  ENGINES_DONE=1
  "$ADB" shell mkdir -p "$DEV/build/addons-dist/engines" > /dev/null 2>&1
  for f in "$APKDIR"/addons-dist/engines/*.qbpkg; do [ -f "$f" ] && "$ADB" push "$f" "$DEV/build/addons-dist/engines/" > /dev/null 2>&1; done
  say "engine packages on the tablet: $("$ADB" shell "ls $DEV/build/addons-dist/engines" 2>/dev/null | tr -d '\r' | tr '\n' ' ')"
}

# (Android 0.106.0, item 341) the second computer of S-F11 and S-F13: a second tablet on the emulator's shared Wi-Fi (its own
# address there: probe 3 of the Android phase), where the system test's agent (--remote-agent, cs_livesync.cpp) starts and drives
# its device's program; the cases here reach it at its address. Started when the first such case comes; QB_CS_PARTNER and
# QB_CS_SELF go to those cases (an empty PARTNER: the tablet did not come up, and the cases say so).
PARTNER=""; SELF=""; PARTNER_TRIED=0; EMU2=""
start_partner() {
  [ $PARTNER_TRIED = 1 ] && return 0
  PARTNER_TRIED=1
  echo no | "$AVDM" create avd --force -n qbtablet2 -k "$IMAGE" >> "$OUT/st-sdk.log" 2>&1
  local cfg2="$ANDROID_AVD_HOME/qbtablet2.avd/config.ini" ok=0 ipa ipb
  [ -f "$cfg2" ] || { say "second tablet: the virtual device could not be made"; return 0; }
  sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$cfg2"
  # (Android 0.109.0) the first tablet's screen: below 1,920 x 1,080 the program takes its small interface, with the binder in
  # a panel (Laptop's binder answered nothing, S-F01, S-F02, S-F03 and S-F08 in the full run of 2026-12-20 on d309fb1)
  printf 'hw.lcd.width=%s\nhw.lcd.height=%s\nhw.lcd.density=%s\nhw.initialOrientation=landscape\nhw.keyboard=yes\nhw.ramSize=3072\ndisk.dataPartition.size=4G\nhw.gpu.enabled=yes\nshowDeviceFrame=no\n' "$W" "$H" "$DPI" >> "$cfg2"
  "$SDK/emulator/emulator" -avd qbtablet2 -port 5556 -no-window -no-audio -no-boot-anim -no-snapshot -gpu "$GPU" \
    -no-metrics > "$OUT/st-emulator2.log" 2>&1 &
  EMU2=$!
  for _ in $(seq 1 150); do
    [ "$("$ADBB" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && { ok=1; break; }
    kill -0 $EMU2 2>/dev/null || break
    sleep 4
  done
  [ $ok = 1 ] || { say "second tablet: did not start ($(mins))"; return 0; }
  sleep 10
  "$ADBB" shell input keyevent 82 > /dev/null 2>&1
  "$ADBB" shell svc power stayon true > /dev/null 2>&1
  "$ADBB" root > /dev/null 2>&1; sleep 4; "$ADBB" wait-for-device > /dev/null 2>&1; sleep 2
  local fz; fz=$(no_freezer "$ADBB")   # (as on the first tablet: the agent's process is behind its programs)
  case "$fz" in
    *true*)
      "$ADBB" shell stop > /dev/null 2>&1; sleep 3; "$ADBB" shell start > /dev/null 2>&1
      for _ in $(seq 1 60); do [ "$("$ADBB" shell getprop sys.boot_completed | tr -d '\r')" = 1 ] && break; sleep 3; done
      sleep 15
      "$ADBB" shell input keyevent 82 > /dev/null 2>&1
      fz="after the framework's restart: $("$ADBB" shell dumpsys activity settings 2>/dev/null | tr -d '\r' | grep -m1 -i 'use_freezer' | sed 's/^ *//')" ;;
  esac
  say "second tablet: the freezer of cached apps: ${fz:-not shown}"
  install_app "$ADBB" "$OUT/st-install2.txt"
  "$ADBB" shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null 2>&1
  "$ADBB" shell mkdir -p "$DEV/agent" > /dev/null 2>&1
  {
    echo "--env"; echo "QB_CS_LOG=$DEV/agent/agent.log"
    echo "--env"; echo "QB_CS_FIXTURES=$DEV/fixtures"
    echo "--env"; echo "QB_CS_PROFILE=$PROFILE"
    echo "--env"; echo "QB_CS_SOURCE=$DEV/source"
    echo "--env"; echo "QB_CS_BUILD=$DEV/build"
    echo "--env"; echo "QB_SKIP_FIRST_START=1"
    echo "--env"; echo "QB_NO_UPDATE_CHECK=1"
    echo "--remote-agent"; echo "47700"; echo "$DEV/agent"
  } > /tmp/qbst-agent-args.txt
  "$ADBB" push /tmp/qbst-agent-args.txt "$DEV/next-args.txt" > /dev/null 2>&1
  qb_start_app "$ADBB" "$ACT" /tmp/qbst-start2.txt
  sleep 20
  ipa=$("$ADB" shell ip -4 addr show wlan0 | grep -oE 'inet [0-9.]+' | head -1 | cut -d' ' -f2)
  ipb=$("$ADBB" shell ip -4 addr show wlan0 | grep -oE 'inet [0-9.]+' | head -1 | cut -d' ' -f2)
  if [ -n "$ipb" ] && [ -n "$("$ADBB" shell pidof "$PKG" | tr -d '\r')" ]; then PARTNER="$ipb:47700"; SELF="$ipa"; fi
  say "second tablet: $(tail -1 "$OUT/st-install2.txt" | tr -d '\r'); this tablet $ipa, the agent's ${ipb:-none}; partner '${PARTNER}' ($(mins))"
}
# (Android 0.114.0) S-F09 measures how fast a typed word arrives at the other tablet, and it began in the second in which that tablet was
# ready: Android had been started anew there a minute before and still had work of its own, on the same processors as both programs. Now
# the case waits until the machine rests, four minutes at most, and the job's log says how busy the machine was before and during it
cpu_now() { awk '/^cpu / { t = 0; for (k = 2; k <= 9; k++) t += $k; print t, $5 + $6, $9 }' /proc/stat; }   # all, at rest, taken by others
cpu_since() { # <what cpu_now said before>: "<busy, percent> <taken from this machine by others, percent>"
  awk -v a="$1" -v b="$(cpu_now)" 'BEGIN { split(a, x); split(b, y); d = y[1] - x[1]; if (d < 1) d = 1
    printf "%d %d", 100 - 100 * (y[2] - x[2]) / d, 100 * (y[3] - x[3]) / d }'
}
# what the processors of both tablets do while a case runs, in the last of its repetitions (QB_ST_REPEAT)
PROFILES=0; PROFILED=0
profile_start() { # <case>
  PROFILES=$((PROFILES + 1)); PROFILED=0
  [ $PROFILES -eq "$(grep -c "^$1[[:space:]]" "$OUT/st-list-run.txt")" ] || return 0
  PROFILED=1
  "$ADB" shell "simpleperf record -a -e cpu-clock -f 300 --duration 50 -o /data/local/tmp/qb.perf" < /dev/null > /tmp/qbst-perf1.txt 2>&1 &
  [ -n "$PARTNER" ] && "$ADBB" shell "simpleperf record -a -e cpu-clock -f 300 --duration 50 -o /data/local/tmp/qb.perf" < /dev/null > /tmp/qbst-perf2.txt 2>&1 &
}
profile_end() { # <folder>
  [ $PROFILED = 1 ] || return 0
  local n=1 a
  for a in "$ADB" "$ADBB"; do
    { tail -3 /tmp/qbst-perf$n.txt
      "$a" shell "cd /data/local/tmp && simpleperf report -i qb.perf --sort comm 2>&1 | head -30; simpleperf report -i qb.perf --sort comm,dso 2>&1 | head -40; simpleperf report -i qb.perf --sort comm,dso,symbol 2>&1 | head -110" < /dev/null | tr -d '\r' | cut -c1-230
    } > "$1/perf-$n.txt" 2>&1
    n=$((n + 1))
  done
}
calm() { # <case>
  local t before b=0 quiet=0 first=""
  t=$(date +%s)
  while [ $(( $(date +%s) - t )) -lt 240 ]; do
    before=$(cpu_now); sleep 5
    b=$(cpu_since "$before"); b=${b%% *}
    [ -n "$first" ] || first=$b
    if [ "$b" -lt 40 ]; then quiet=$((quiet + 1)); else quiet=0; fi
    [ $quiet -ge 3 ] && break
  done
  say "$1: waited $(( $(date +%s) - t )) s for the machine to rest: $first % busy at first, $b % at the end ($(nproc) processors,$(sed -n 's/^model name[^:]*://p' /proc/cpuinfo | head -1))"
}
fresh() { # the app as never started: no data, the access to the shared folders given
  "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
  # (Android 0.106.0, item 346) the tablet wide again, after a case that turned it from outside
  "$ADB" shell cmd window user-rotation lock 0 > /dev/null 2>&1
  [ "$API" -lt 30 ] && "$ADB" shell settings put system user_rotation 0 > /dev/null 2>&1
  "$ADB" shell wm size reset > /dev/null 2>&1
  "$ADB" shell wm density reset > /dev/null 2>&1
  "$ADB" shell settings put secure show_ime_with_hard_keyboard 0 > /dev/null 2>&1
  "$ADB" shell pm clear "$PKG" > /dev/null 2>&1
  own_folder "$ADB" || { say "the app's own folder is gone: installed again"; install_app "$ADB" "$OUT/st-install.txt"; }
  # (Android 0.100.0) the app's own folder on the shared storage, where Android 11 and later keep the program's data folder
  # (crash reports, keys, the standard backups): pm clear leaves it, and the full run's one crash report failed the
  # check afterwards ("no crash report") of every later case of its tablet
  "$ADB" shell rm -rf "/storage/emulated/0/Android/data/$PKG" "/data/media/0/Android/data/$PKG" > /dev/null 2>&1
  # (the second run still found an earlier case's report: the folder under the storage's own path too, where root
  # reaches it without the storage's access rules; the count of what is left goes into the log)
  local left; left=$("$ADB" shell "ls /data/media/0/Android/data/$PKG/files/Quillbinder/CrashReports 2>/dev/null | wc -l" | tr -d '\r')
  [ "${left:-0}" = 0 ] || echo "fresh: $left crash report(s) left in the app's folder" >> "$OUT/st-fresh.log"
  "$ADB" shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null 2>&1
  # (Android 0.106.0, item 345: the short run on Android 9, API 28, which has no access to all files: the storage's own permissions)
  if [ "$API" -lt 30 ]; then
    "$ADB" shell pm grant "$PKG" android.permission.READ_EXTERNAL_STORAGE > /dev/null 2>&1
    "$ADB" shell pm grant "$PKG" android.permission.WRITE_EXTERNAL_STORAGE > /dev/null 2>&1
  fi
  # (F1) the microphone and the notifications, which Android asks the writer for with a window of its own that no case
  # can answer (pm clear takes them away again): Record only and its service's notification (S-R01, S-R05, A-S01)
  "$ADB" shell pm grant "$PKG" android.permission.RECORD_AUDIO > /dev/null 2>&1
  "$ADB" shell pm grant "$PKG" android.permission.POST_NOTIFICATIONS > /dev/null 2>&1
}
# O (F1, tests/crashsafe/cs_android2.cpp): the steps a case wrote into outside-<n>.txt, done in order, answered with
# outside-<n>.done: "input <arguments>" (Android's input command: letters, digits and spaces only), "sleep <seconds>" (at
# most 60), "wake" (the screen on, its lock away), "crash" (Android's own crash of the app, am crash). Every adb call
# (Android 0.106.0, the Android phase) where every process of the app stands: Android's Java and native stacks of each, its own log
# lines, and the activities Android holds for the app (a second process that started but never came up, X-03 and X-09 of the full
# run of 2026-12-16; an app that stood with an empty log and no thread of Qt's, C-33's check, U-28, S-R07)
dump_stacks() { # <file>
  local pp pn
  { echo "-- activities"
    "$ADB" shell dumpsys activity activities < /dev/null 2>/dev/null | tr -d '\r' | grep -E "$PKG|mResumedActivity|mFocusedApp" | head -30 | cut -c1-300
  } >> "$1" 2>/dev/null
  "$ADB" shell ps -A -o PID,NAME < /dev/null 2>/dev/null | tr -d '\r' | grep -F "$PKG" | while read -r pp pn; do
    { echo "== $pn ($pp)"
      "$ADB" shell debuggerd -j "$pp" < /dev/null 2>/dev/null | tr -d '\r' | grep -E '^"|^  at |^  - |state=' | head -160
      echo "-- native"
      "$ADB" shell debuggerd -b "$pp" < /dev/null 2>/dev/null | tr -d '\r' | grep -E '^"|#[0-9]+ pc' | head -600 | cut -c1-240
      echo "-- log"
      "$ADB" shell logcat -d -v time --pid "$pp" < /dev/null 2>/dev/null | tr -d '\r' | grep -v s_glBind | tail -40 | cut -c1-300
    } >> "$1" 2>/dev/null
  done
}
# reads no input: the steps are read from a variable that adb would swallow otherwise.
outside_steps() {
  local f="$WATCH_DIR/outside-$onext.txt" steps step
  [ "$("$ADB" shell "test -f $f && echo y" < /dev/null 2>/dev/null | tr -d '\r')" = y ] || return 0
  steps=$("$ADB" shell cat "$f" < /dev/null 2>/dev/null | tr -d '\r')
  while IFS= read -r step; do
    case "$step" in
      "input "*) if [[ "${step#input }" =~ ^[a-z0-9\ ]+$ ]]; then "$ADB" shell input ${step#input } < /dev/null > /dev/null 2>&1
                 else echo "NOT DONE, only small letters, digits, and spaces: $step" >> "$OUT/st-outside.log"; fi ;;
      "sleep "*) if [[ "${step#sleep }" =~ ^[0-9]+$ ]] && [ "${step#sleep }" -le 60 ]; then sleep "${step#sleep }"; fi ;;
      # (Android 0.106.0, item 346) the tablet turned: Android's user rotation, locked (0 wide, 1 upright), as a writer turns it
      "rotate "*) if [[ "${step#rotate }" =~ ^[0-3]$ ]]; then
                    "$ADB" shell settings put system accelerometer_rotation 0 < /dev/null > /dev/null 2>&1
                    "$ADB" shell cmd window user-rotation lock "${step#rotate }" < /dev/null > /dev/null 2>&1
                    # (Android 9 has no "cmd window user-rotation": the setting itself)
                    [ "$API" -lt 30 ] && "$ADB" shell settings put system user_rotation "${step#rotate }" < /dev/null > /dev/null 2>&1
                    sleep 2
                  fi ;;
      # (Android 0.106.0, item 346, A-W01) the display's size from outside, as split screen and free windows give an app any size on
      # Android 16 tablets: "size <width>x<height>" in pixels, "size reset" back to the tablet's own
      "size "*) if [[ "${step#size }" =~ ^[0-9]{3,4}x[0-9]{3,4}$ ]] || [ "${step#size }" = reset ]; then
                  "$ADB" shell wm size "${step#size }" < /dev/null > /dev/null 2>&1; sleep 3
                fi ;;
      # (Android 0.109.2, A-W02) the pixels a unit has (Android's density: 160 is 1, 320 is 2), and Android's on-screen keyboard also
      # with the emulator's hardware keyboard attached
      "density "*) if [[ "${step#density }" =~ ^[0-9]{3}$ ]] || [ "${step#density }" = reset ]; then
                     "$ADB" shell wm density "${step#density }" < /dev/null > /dev/null 2>&1; sleep 3
                   fi ;;
      # (Android 0.109.2, A-W03, A-W04) a picture of the whole screen, as the writer sees it (a window's own picture does not show
      # what lies beyond the screen or under another window): st-shots/<case>-<name>.png
      "screen "*) if [[ "${step#screen }" =~ ^[a-z0-9-]{1,40}$ ]]; then
                    # (A-W05 compares the pictures itself: the file stands in the case's folder, too)
                    "$ADB" shell "screencap -p $WATCH_DIR/screen-${step#screen }.png; chmod 666 $WATCH_DIR/screen-${step#screen }.png" < /dev/null > /dev/null 2>&1
                    "$ADB" pull "$WATCH_DIR/screen-${step#screen }.png" "$OUT/st-shots/$(basename "$WATCH_DIR")-${step#screen }.png" < /dev/null > /dev/null 2>&1
                  fi ;;
      # (Android 0.114.0, A-W11) a picture of Android's list of recent apps, opened from the program; then the program in front again
      "recents "*) if [[ "${step#recents }" =~ ^[a-z0-9-]{1,40}$ ]]; then
                     "$ADB" shell input keyevent 187 < /dev/null > /dev/null 2>&1; sleep 4
                     "$ADB" shell "screencap -p $WATCH_DIR/screen-${step#recents }.png; chmod 666 $WATCH_DIR/screen-${step#recents }.png" < /dev/null > /dev/null 2>&1
                     "$ADB" pull "$WATCH_DIR/screen-${step#recents }.png" "$OUT/st-shots/$(basename "$WATCH_DIR")-${step#recents }.png" < /dev/null > /dev/null 2>&1
                     "$ADB" shell am start -n "$ACT" < /dev/null >> "$OUT/st-outside.log" 2>&1; sleep 3
                   fi ;;
      # (Android 0.112.0, A-L02) an address in a VPN: an interface as Android makes it for one ("tun" and a number)
      "vpn on") "$ADB" shell "ip tuntap add dev tun9 mode tun || ip link add tun9 type dummy; ip addr add 10.77.0.2/24 dev tun9; ip link set tun9 up; ip addr show tun9" < /dev/null >> "$OUT/st-outside.log" 2>&1; sleep 1 ;;
      "vpn off") "$ADB" shell "ip link delete tun9" < /dev/null >> "$OUT/st-outside.log" 2>&1 ;;
      "ime on") "$ADB" shell settings put secure show_ime_with_hard_keyboard 1 < /dev/null > /dev/null 2>&1; sleep 1 ;;
      "ime off") "$ADB" shell settings put secure show_ime_with_hard_keyboard 0 < /dev/null > /dev/null 2>&1; sleep 1 ;;
      # (S-W17's German half) every key of the plan through the AT keyboard in German (set up after the boot), then the text the
      # editor must show into the case's folder
      "evkeys de") if [ "$KBD_DE" = 1 ]; then
                     "$ADB" push /tmp/qb-kbd/keys-de.sh "$DEV/build/keys-de.sh" < /dev/null > /dev/null 2>&1
                     "$ADB" shell sh "$DEV/build/keys-de.sh" < /dev/null > "$OUT/st-evkeys.log" 2>&1
                     "$ADB" push /tmp/qb-kbd/keys-de.expected "$WATCH_DIR/keys-de.expected" < /dev/null > /dev/null 2>&1
                   fi ;;
      # (Android 0.106.0, the Android phase) where every process of the app stands (a second process that started but never came up,
      # X-03 and X-09 of the full run of 2026-12-16): Android's Java and native stacks of each, and its own log lines
      stacks) mkdir -p "$OUT/st-logs/$(basename "$WATCH_DIR")"
              dump_stacks "$OUT/st-logs/$(basename "$WATCH_DIR")/stacks-$onext.txt" ;;
      wake) "$ADB" shell input keyevent 224 < /dev/null > /dev/null 2>&1; sleep 1
            "$ADB" shell wm dismiss-keyguard < /dev/null > /dev/null 2>&1; sleep 1 ;;
      crash) "$ADB" shell am crash "$PKG" < /dev/null >> "$OUT/st-outside.log" 2>&1; planned=1; sleep 4
             # (F1: the package's form did not end the app on the first run) the process by its number, and what Android said;
             # (F1, A-C01@java) an app still there after the crash: what the screen showed
             if [ -n "$(alive)" ]; then
               echo "$(basename "$WATCH_DIR") outside-$onext: the app is still there 4 s after the crash" >> "$OUT/st-outside.log"
               "$ADB" exec-out screencap -p < /dev/null > "$OUT/st-shots/crash-alive-$(basename "$WATCH_DIR").png" 2>/dev/null
               "$ADB" shell am crash "$(alive)" < /dev/null >> "$OUT/st-outside.log" 2>&1; sleep 4
             fi
             "$ADB" shell logcat -d -b all -v time < /dev/null 2>/dev/null \
               | grep -E "AndroidRuntime|CrashedByAdb|crashApplication|am_crash|am_proc_bad|am_process_crashed_too_much|crashed too many|AppErrorDialog|Showing crash|am_kill" \
               | grep -v "	at " | tail -16 >> "$OUT/st-outside.log" ;;
      "") ;;
      *) echo "outside $onext: an unknown step: $step" >> "$OUT/st-outside.log"; continue ;;
    esac
    echo "$(basename "$WATCH_DIR") outside-$onext: $step" >> "$OUT/st-outside.log"
  done <<< "$steps"
  "$ADB" shell "echo done > $WATCH_DIR/outside-$onext.done" < /dev/null > /dev/null 2>&1
  onext=$((onext + 1))
}
# Starts the app with the test program's arguments and waits until it has ended, at most <seconds>.
# Prints "ended", "timeout" (stopped then) or "no start".
run_app() { # <seconds> <log file on the device> <arguments...>
  local limit=$1 log=$2; shift 2
  {
    echo "--env"; echo "QB_CS_LOG=$log"
    echo "--env"; echo "QB_CS_FIXTURES=$DEV/fixtures"
    echo "--env"; echo "QB_CS_PROFILE=$PROFILE"
    echo "--env"; echo "QB_CS_SOURCE=$DEV/source"
    echo "--env"; echo "QB_CS_BUILD=$DEV/build"
    echo "--env"; echo "QB_SKIP_FIRST_START=1"
    [ -n "${QB_CS_SEED:-}" ] && { echo "--env"; echo "QB_CS_SEED=$QB_CS_SEED"; }
    [ -n "${QB_CS_ONLY:-}" ] && { echo "--env"; echo "QB_CS_ONLY=$QB_CS_ONLY"; }
    # a sub-run's variables come last ("NAME=" takes one away: tests/android/st_android.cpp)
    for e in "${EXTRA_ENV[@]}"; do echo "--env"; echo "$e"; done
    for a in "$@"; do echo "$a"; done
  } > /tmp/qbst-args.txt
  "$ADB" push /tmp/qbst-args.txt "$DEV/next-args.txt" > /dev/null 2>&1
  qb_start_app "$ADB" "$ACT" /tmp/qbst-start.txt
  # (Android 0.109.0, S-E04 in the run of 2026-12-20 on 7d91b94) a case that ends while another window is in front leaves its
  # activity in the task without a process; Android then hands the next start to that empty top ("intent has been delivered to
  # currently running top-most instance", result code 3) and starts no process: the check afterwards never ran. With no
  # process of the app left, the task is cleared and the start asked again
  if grep -q 'delivered to currently running top-most' /tmp/qbst-start.txt; then
    sleep 2
    if [ -z "$(alive)" ]; then
      echo "  (the start went to an empty window of the app: its task cleared, the start asked again)" >> "$SUM"   # (not to stdout: run_app answers there)
      # (Android 0.109.0, S-E04 on e327802) another app's window on top of the app's task (the menu monkey opened a web page:
      # org.chromium.webview_shell in front) gets every start of the app; that app is ended first
      local top
      top=$("$ADB" shell dumpsys activity activities 2>/dev/null | tr -d '\r' | grep -m1 'topResumedActivity' | sed -E 's/.* u0 ([A-Za-z0-9_.]+)\/.*/\1/')
      case "$top" in
        ""|"$PKG"|com.android.launcher3|*launcher*) ;;
        *) echo "  (in front: $top, which is ended)" >> "$SUM"; "$ADB" shell am force-stop "$top" > /dev/null 2>&1 ;;
      esac
      "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
      qb_start_app "$ADB" "$ACT" /tmp/qbst-start.txt
      # (Android 0.109.0, S-E04 on d309fb1: no process after the second start either) what Android answered and had in front
      sleep 4
      if [ -z "$(alive)" ]; then
        { echo "  (still no process: Android answered: $(tr -d '\r' < /tmp/qbst-start.txt | grep -v '^$' | tr '\n' ' ' | cut -c1-400))"
          echo "  (in front: $("$ADB" shell dumpsys activity activities 2>/dev/null | tr -d '\r' | grep -E 'topResumedActivity|ResumedActivity:|mFocusedApp|mLastPausedActivity' | sed 's/^ *//' | head -4 | tr '\n' ' ' | cut -c1-500))"
        } >> "$SUM"
      fi
    fi
  fi
  local t=0 seen=0 acted=0 planned=0 onext=1 misses=0
  local invite=""
  invite_on_branch=${invite_on_branch:-0}
  # (Android 0.106.0, the Android phase) on Android 16 "am start -W" answers only when the activity is drawn: a short run (the
  # check after a case, the list) could end before the first look at the app, and counted as "no start" though its log ended
  # with "END verify" (~5 cases a shard in the full run of 2026-12-16). Android's "Status: ok" counts as the start; the app
  # counts as ended after two empty answers of pidof in a row (an answer adb lost does not end a running case)
  grep -q '^Status: ok' /tmp/qbst-start.txt && seen=1
  # (2026-12-30, U-13 of run 52662459041) a case that ends just as it has stopped a recording leaves the stop of the app's service open, and
  # Android starts an empty process of the app a second later to hand it over: that one is not the case. Another process than the
  # one of the start, and the case's log has its last line: the case has ended
  local pids="" first=""
  while [ $t -lt "$limit" ]; do
    pids=$(alive); [ -z "$first" ] && first=${pids%% *}
    if [ -n "$pids" ] && [[ " $pids " != *" $first "* ]] && "$ADB" shell tail -n 1 "$log" < /dev/null 2>/dev/null | grep -q '^END '; then
      echo "$(basename "$(dirname "$log")") the case has ended; Android started the app anew by itself (process $pids, the case's was $first)" >> "$OUT/st-outside.log"
      "$ADB" shell am force-stop "$PKG" < /dev/null > /dev/null 2>&1; seen=1; break
    fi
    if [ -n "$pids" ]; then seen=1; misses=0
    elif [ $seen -eq 1 ] || [ $t -ge 20 ]; then misses=$((misses + 1)); [ $misses -ge 2 ] && break; fi
    # (Android 0.106.0, item 341) S-F12's host: its join code goes onto the pre-release wan-peer as invite-<word>.txt while the case
    # runs, as wan-peer.yml does on Linux; the guest (the Linux program on a computer elsewhere) reads it there. Android 0.109.1 (item
    # 386): on the branch ci/wan-peer (tools/ci-branch.sh), where the Linux line's guest has read it since Linux 0.109.0
    if [ -n "${QB_ST_WAN_NONCE:-}" ] && [ -n "${GH_TOKEN:-}" ] && [ "$(basename "$WATCH_DIR")" = S-F12 ]; then
      local now; now=$("$ADB" shell cat "$WATCH_DIR/invite.txt" 2>/dev/null | tr -d '\r')
      if [ -n "$now" ] && [ "$now" != "$invite" ]; then
        invite=$now
        printf '%s' "$now" > "/tmp/invite-$QB_ST_WAN_NONCE.txt"
        # (the branch is made anew by the first code of the run, as wan-peer.yml's host does at its start)
        if [ "$invite_on_branch" != 1 ]; then
          tools/ci-branch.sh reset wan-peer "nonce=$QB_ST_WAN_NONCE status=running host=android run=${GITHUB_RUN_ID:-}" > /dev/null 2>&1 && invite_on_branch=1
        fi
        tools/ci-branch.sh put wan-peer "/tmp/invite-$QB_ST_WAN_NONCE.txt" > /dev/null 2>&1 && echo "S-F12: the code is on the branch ci/wan-peer ($(date -u +%H:%M:%S))" >> "$OUT/st-wan.log"
      fi
    fi
    # (Android 0.106.0, item 346: every case may ask for a step from outside, plat::turnScreen too, not only those with "O")
    [ $seen -eq 1 ] && outside_steps
    # what a case asks of the script from outside (tests/crashsafe/cs_android.cpp): K kills the app once the
    # case wrote "kill-now" (kill -9, as Android ends an app whose memory it needs), H presses Home once it wrote
    # "home-now", waits, then kills it (an app put away is ended later without a word)
    if [ $acted -eq 0 ] && [ -n "$WATCH_NEEDS" ] && [ $seen -eq 1 ]; then
      case "$WATCH_NEEDS" in
        *K*) if [ "$("$ADB" shell "test -f $WATCH_DIR/kill-now && echo y" 2>/dev/null | tr -d '\r')" = y ]; then
               "$ADB" shell "kill -9 \$(pidof $PKG)" > /dev/null 2>&1; acted=1
               sleep 1; [ -n "$(alive)" ] && "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1 # (no root: the same end)
             fi ;;
        *H*) if [ "$("$ADB" shell "test -f $WATCH_DIR/home-now && echo y" 2>/dev/null | tr -d '\r')" = y ]; then
               "$ADB" shell input keyevent 3 > /dev/null 2>&1; sleep 6
               "$ADB" shell "kill -9 \$(pidof $PKG)" > /dev/null 2>&1; acted=1
               sleep 1; [ -n "$(alive)" ] && "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
             fi ;;
      esac
    fi
    sleep 2; t=$((t + 2))
  done
  # C (F1): an app that ended after the case wrote crash-now (or after the "crash" step) ended as planned
  if [ $acted -eq 0 ] && [ -z "$(alive)" ]; then
    case "$WATCH_NEEDS" in
      *C*) if [ $planned -eq 1 ] || [ "$("$ADB" shell "test -f $WATCH_DIR/crash-now && echo y" 2>/dev/null | tr -d '\r')" = y ]; then acted=1; fi
           # (F1, A-C01@java found no report once) Android's record of the planned end before the next start looks
           # for it, and what Android said into st-outside.log
           if [ $acted -eq 1 ]; then
             local cpid w=0 info=""
             cpid=$("$ADB" shell cat "$WATCH_DIR/crash-now" < /dev/null 2>/dev/null | tr -d '\r' | awk '{print $2}')
             if [[ "$cpid" =~ ^[0-9]+$ ]]; then
               while [ $w -lt 20 ]; do
                 info=$("$ADB" shell dumpsys activity exit-info "$PKG" < /dev/null 2>/dev/null | tr -d '\r')
                 grep -qE "pid=$cpid([^0-9]|\$)" <<< "$info" && break
                 sleep 1; w=$((w + 1))
               done
               { if [ $w -lt 20 ]; then echo "$(basename "$WATCH_DIR") Android's record of process $cpid: there after $w s"
                 else echo "$(basename "$WATCH_DIR") Android's record of process $cpid: not there after 20 s"; fi
                 grep -E -A2 "pid=$cpid([^0-9]|\$)" <<< "$info" | head -6; } >> "$OUT/st-outside.log"
             fi
           fi ;;
    esac
  fi
  if [ -n "$(alive)" ]; then
    "$ADB" exec-out screencap -p > "$OUT/st-shots/timeout-$(basename "$(dirname "$log")").png" 2>/dev/null
    mkdir -p "$OUT/st-logs/$(basename "$(dirname "$log")")"
    dump_stacks "$OUT/st-logs/$(basename "$(dirname "$log")")/stacks-timeout-$(basename "$log" .log).txt"
    "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
    echo timeout
  elif [ $acted -eq 1 ]; then echo killed
  elif [ $seen -eq 1 ]; then echo ended; else echo "no start"; fi
}
EXTRA_ENV=(); WATCH_NEEDS=""; WATCH_DIR=""
# The add-on Translation Helper for this tablet's processor (case A-A01, needs "T"). Android 0.92.0: the package the
# workflow's build job made from addons/translation-proofreading (packaging/android/android-translator.sh x86_64;
# QB_ST_ADDON_FILE); no model since F1 (2.0's models are a real-model check). Without QB_ST_ADDON_FILE the package is
# fetched from QB_ST_ADDON_URL and checked against its SHA256SUMS. Put where the case looks (QB_CS_SOURCE: addons/), once.
ADDON_BASE=${QB_ST_ADDON_URL:-}
provided=""
provide_addon() {
  [ -n "$provided" ] && return 0
  provided=tried
  local d=/tmp/qbst-addon f pkg="translation-proofreading-android-$ABI.qbpkg" got=no
  rm -rf "$d"; mkdir -p "$d"
  if [ -n "${QB_ST_ADDON_FILE:-}" ] && [ -f "$QB_ST_ADDON_FILE" ]; then
    cp "$QB_ST_ADDON_FILE" "$d/$pkg" && got=yes
  elif [ -n "$ADDON_BASE" ] && curl -fsSL --retry 2 -o "$d/$pkg" "$ADDON_BASE/$pkg" && curl -fsSL --retry 2 -o "$d/SUMS" "$ADDON_BASE/SHA256SUMS-android.txt" \
     && (cd "$d" && grep " \*\?$pkg\$" SUMS | sha256sum -c - > /dev/null 2>&1); then
    got=yes
  fi
  if [ "$got" = yes ]; then
    "$ADB" shell mkdir -p "$DEV/source/addons" "$DEV/source/models" > /dev/null 2>&1
    "$ADB" push "$d/$pkg" "$DEV/source/addons/" > /dev/null 2>&1
    # (F1, item 160: Translation Helper 2.0 has no OPUS-MT models any more; A-A01 checks its options and its panel, and a
    # translation with one of its models is a real-model check, item 162: no model is put on the tablet)
    provided=yes
    say "add-on: $pkg put on the tablet ($(mins))"
  else
    say "add-on: $pkg is not there (QB_ST_ADDON_FILE '${QB_ST_ADDON_FILE:-}', QB_ST_ADDON_URL '$ADDON_BASE')"
  fi
}
# (Android 0.109.2) Android's own notice that a part of it "isn't responding" (System UI, on a slow machine, while the tablet
# starts) lies over everything until somebody answers it, and took every tap of the eleven cases of one tablet: "Wait".
close_notice() {
  local i b
  for i in 1 2 3; do
    "$ADB" shell dumpsys window windows 2> /dev/null | grep -q "Application Not Responding" || return 0
    say "Android's own notice that something isn't responding is open: Wait ($(mins))"
    "$ADB" shell uiautomator dump /data/local/tmp/qb-notice.xml > /dev/null 2>&1
    b=$("$ADB" shell cat /data/local/tmp/qb-notice.xml 2> /dev/null | tr '>' '\n' | grep 'android:id/aerr_wait' \
        | sed -n 's/.*bounds="\[\([0-9]*\),\([0-9]*\)\]\[\([0-9]*\),\([0-9]*\)\]".*/\1 \2 \3 \4/p' | head -1)
    # shellcheck disable=SC2086
    [ -n "$b" ] && set -- $b && "$ADB" shell input tap $((($1 + $3) / 2)) $((($2 + $4) / 2)) > /dev/null 2>&1
    sleep 3
  done
}
# Runs one case, or a sub-run of it, and writes its line into the summary.
# run_case <id> <title> <time limit s> <needs> <variant or ""> <keep data 0|1> [NAME=VALUE...]
run_case() {
  local id=$1 title=$2 limit=$3 needs=$4 variant=$5 keep=$6
  shift 6
  local name=$id
  [ -n "$variant" ] && name="$id@$variant"
  EXTRA_ENV=()
  [ -n "$variant" ] && EXTRA_ENV+=("QB_CS_VARIANT=$variant")
  for e in "$@"; do EXTRA_ENV+=("$e"); done
  case "$needs" in *T*) provide_addon ;; esac
  # (Android 0.100.0) Speech Transcription is a built-in part on Android (the APK's assets), not one of the build's tool
  # plug-ins as on Linux: its cases install it from the package of this build first, as the program's start does
  case "$id" in S-R0[1-6]|U-23|A-S01|A-M01) EXTRA_ENV+=("QB_BUILTIN_ADDONS=$DEV/build/addons-dist") ;; esac
  # (Android 0.114.0) every entry of the menu monkey in its log: the last line says where it was
  case "$id" in S-E04) EXTRA_ENV+=("QB_CS_MONKEY_ALL=1") ;; esac
  case "$id" in S-F14) fetch_pocket; EXTRA_ENV+=("QB_CS_POCKET_DIR=$DEV/build/pocket-en") ;; esac
  # (item 162) A-R02: the real models and the engine packages
  case "$id" in A-R02) fetch_models ;; S-F14) push_engines ;; A-R03) fetch_model addons/translation-proofreading/source/resources/catalog.json qwen3-1.7b ;; esac
  # (item 341) S-F12 over the internet, this tablet the host (the run of a branch android-wan-peer/<word>: QB_ST_WAN_NONCE)
  case "$id" in S-F12) [ -n "${QB_ST_WAN_NONCE:-}" ] && EXTRA_ENV+=("QB_CS_ROLE=host" "QB_CS_NONCE=$QB_ST_WAN_NONCE" "QB_CS_LIMIT_SEC=6600") ;; esac
  # (Android 0.109.0) and the Live Sync cases of two programs: Laptop runs there (two programs on one tablet never reached each
  # other, the run of 2026-12-20 on 7dae8d4)
  case "$id" in S-F01|S-F02|S-F03|S-F08|S-F09|S-F11|S-F13)
    start_partner
    [ -n "$PARTNER" ] && EXTRA_ENV+=("QB_CS_PARTNER=$PARTNER" "QB_CS_SELF=$SELF") ;;
  esac
  # (the crash buffer too, Android 0.109.0: crash-log.txt holds the case's own crashes)
  "$ADB" logcat -b main -b system -b crash -c > /dev/null 2>&1
  [ "$keep" = 1 ] || fresh
  # (F1, A-C01@java: twice the app was not ended by Android's own crash of it, but held about 15 s more, and then ended
  # for another reason, so that no crash was recorded) a planned crash's case without Android's crash messages
  # (Android 0.109.2) nor a case of taps from outside: Android's "System UI isn't responding" took every tap of A-W03
  case "$needs" in *C*|*O*) "$ADB" shell settings put global hide_error_dialogs 1 > /dev/null 2>&1 ;; esac
  close_notice
  # (Android 0.109.2) the tablet's screen, before the app starts: a program that runs keeps the size of a pixel it started with
  # (W: 2560 x 1600 with 2 pixels a unit; D: the Lenovo Idea Tab Pro 12.7, 2944 x 1840 with 2 pixels a unit)
  local screen=""
  case "$needs" in *W*) screen=2560x1600 ;; *D*) screen=2944x1840 ;; esac
  if [ -n "$screen" ]; then
    "$ADB" shell wm size "$screen" > /dev/null 2>&1
    "$ADB" shell wm density 320 > /dev/null 2>&1
    sleep 8
  fi
  local c0 r secs v="" cpu0
  case "$id" in S-F09) calm "$name" ;; esac
  [ -n "${QB_ST_REPEAT:-}" ] && profile_start "$id"
  cpu0=$(cpu_now)
  c0=$(date +%s)
  WATCH_NEEDS=$needs; WATCH_DIR="$DEV/results/$name"
  printf '%s' "$name" > /tmp/qbst-case
  r=$(run_app "$limit" "$DEV/results/$name/case.log" --case "$id" "$DEV/results/$name")
  WATCH_NEEDS=""
  secs=$(( $(date +%s) - c0 ))
  case "$id" in S-F09) say "$name: the machine was $(cpu_since "$cpu0" | sed 's/ / % busy while it ran, and others took /') % of its time" ;; esac
  if [ "$r" = ended ] || [ "$r" = killed ]; then
    # (Android 0.100.0) the case's start: the check afterwards counts only the ends Android recorded since then (each case
    # starts without the app's data, so the program takes Android's record of earlier cases' ends for new; G1)
    EXTRA_ENV+=("QB_CS_CASE_START=$c0")
    # (Android 0.109.2) the case's steps from outside are done: the check read them again, pressed Back and turned the tablet once more,
    # and its pictures (the home screen, after the check had ended) took the place of the case's own
    "$ADB" shell "rm -f $WATCH_DIR/outside-*.txt" > /dev/null 2>&1
    v=$(run_app 240 "$DEV/results/$name/verify.log" --verify "$DEV/results/$name")
    # (Android 0.109.2, A-P19 of the run 51167148684) the check ended by itself (Android's record: reason 1, no crash) and nothing of
    # what it printed was in its log. It only reads, so it is asked once more, and the summary says so; after a crash it is not
    if [ "$v" = ended ] && ! "$ADB" shell grep -q "'^END verify'" "$DEV/results/$name/verify.log" 2>/dev/null \
       && [ "$("$ADB" logcat -d -b crash -v time 2>/dev/null | grep -c "$PKG")" -eq 0 ]; then
      say "  ($name: the check afterwards ended without its result and without a crash; asked once more)"
      v=$(run_app 240 "$DEV/results/$name/verify.log" --verify "$DEV/results/$name")
    fi
  fi
  EXTRA_ENV=()
  case "$needs" in *C*|*O*) "$ADB" shell settings delete global hide_error_dialogs > /dev/null 2>&1 ;; esac
  if [ -n "$screen" ]; then
    "$ADB" shell wm size reset > /dev/null 2>&1
    "$ADB" shell wm density reset > /dev/null 2>&1
    sleep 4
  fi
  mkdir -p "$OUT/st-logs/$name"
  [ -n "${QB_ST_REPEAT:-}" ] && profile_end "$OUT/st-logs/$name"
  for f in case.log verify.log facts.json subcases.txt; do "$ADB" pull "$DEV/results/$name/$f" "$OUT/st-logs/$name/$f" > /dev/null 2>&1; done
  # Android 0.93.2 (to-do item 35): the program's own log lines of the case (the paste's "clipboard: ...", the
  # keyboard's "keyboard: ...", the tablet's "qb.tablet" lines), as Android's log has them
  "$ADB" logcat -d -v time 2>/dev/null | grep -E "clipboard: |keyboard: |qb\.tablet|files: |handles: |crash guard: " | tail -200 | cut -c1-400 > "$OUT/st-logs/$name/program-log.txt"
  [ -s "$OUT/st-logs/$name/program-log.txt" ] || rm -f "$OUT/st-logs/$name/program-log.txt"
  # (Android 0.109.2) what the program heard of fingers, pen and windows, for the cases of a hand
  case "$id" in A-[TPX]*|A-F02|A-W0*) "$ADB" logcat -d -v time 2>/dev/null | grep -E "fingers: |pen: |windows: |tablet: " | tail -4000 | cut -c1-260 > "$OUT/st-logs/$name/hand-log.txt" ;; esac
  # (Android 0.113.0) who opened and closed the on-screen keyboard, and why: Android's own words (a keyboard that closed under a tap, A-W07)
  case "$id" in A-W*) { "$ADB" logcat -d -v time 2>/dev/null | tr -d '\r' | grep -E "ImeTracker|InsetsController|InputMethodManager|QtInputDelegate|keyboard: |fingers: " | tail -1500 | cut -c1-260
                        "$ADB" shell dumpsys input_method < /dev/null 2>/dev/null | tr -d '\r' | grep -iA400 -E "ImeTracker|ShowHideHistory" | head -900 | cut -c1-260
                      } > "$OUT/st-logs/$name/ime-log.txt" ;; esac
  # (Android 0.116.0) what Android and Qt said about a drag, which is Android's own since Qt 6.12 (A-W17, A-W18)
  case "$id" in A-W1[78]*) "$ADB" logcat -d -v time 2>/dev/null | tr -d '\r' | grep -v s_glBind | grep -i -E "drag|transfer.*touch|touch.*transfer|[WE]/(default|qt\.|View|ViewRootImpl|WindowManager|InputDispatcher|InputManager)|fingers: " \
                             | tail -1200 | cut -c1-300 > "$OUT/st-logs/$name/drag-log.txt" ;; esac
  # (Android 0.106.0, items 341 to 344) the case's second processes (tests/android/childrun.h): what Android said about starting
  # them, and each slot's files (arguments, exit code, output); with the case's own program.log
  "$ADB" logcat -d -v time 2>/dev/null | grep -E "ChildActivity|:child[1-5]|qbchild|START u0 .*$PKG|Start proc [0-9]+:$PKG|Process $PKG|libqbchild|avc: denied.*$PKG|test (mouse|pointer|scroll|key|keys|sender)" \
    | tail -240 | cut -c1-400 > "$OUT/st-logs/$name/children-log.txt"
  "$ADB" shell "cd /data/user/0/$PKG/files/qbchild 2>/dev/null && for d in child-*; do [ -d \$d ] || continue; echo \"== \$d: \$(ls \$d | tr '\\n' ' ')\"; for f in args.used rc pid failed; do [ -f \$d/\$f ] && echo \"-- \$f: \$(head -c 600 \$d/\$f | tr '\\n' ' ')\"; done; for f in out.log err.log; do [ -f \$d/\$f ] && { echo \"-- \$f\"; tail -n 40 \$d/\$f; }; done; done" \
    >> "$OUT/st-logs/$name/children-log.txt" 2>/dev/null
  "$ADB" pull "$DEV/results/$name/program.log" "$OUT/st-logs/$name/program.log" > /dev/null 2>&1
  # (Android 0.109.0) a second process's native crash: Android's record of it with the backtrace (debuggerd's lines in the crash
  # buffer, which the lines above leave out: they name no child process; the full run of 2026-12-19 had six crashes at a
  # program's close and kept none of their backtraces), and the logs of the case's sub-runs (variant-<name>/case.log)
  "$ADB" logcat -d -b crash -v time 2>/dev/null | tail -300 | cut -c1-400 > "$OUT/st-logs/$name/crash-log.txt"
  [ -s "$OUT/st-logs/$name/crash-log.txt" ] || rm -f "$OUT/st-logs/$name/crash-log.txt"
  # (its own name: $v holds the check afterwards' state, which a variant's folder took over in the run of 2026-12-20)
  local vdir
  for vdir in $("$ADB" shell "ls -d $DEV/results/$name/variant-* 2>/dev/null" | tr -d '\r'); do
    "$ADB" pull "$vdir/case.log" "$OUT/st-logs/$name/$(basename "$vdir").log" > /dev/null 2>&1
  done
  [ -s "$OUT/st-logs/$name/children-log.txt" ] || rm -f "$OUT/st-logs/$name/children-log.txt"
  ran=$((ran + 1))
  local log="$OUT/st-logs/$name/case.log" vlog="$OUT/st-logs/$name/verify.log" pass fail vfail end vend
  pass=$(grep -c '^PASS' "$log" 2>/dev/null); fail=$(grep -c '^FAIL' "$log" 2>/dev/null)
  vfail=$(grep -c '^FAIL' "$vlog" 2>/dev/null)
  end=$(grep -c "^END $id" "$log" 2>/dev/null)
  vend=$(grep -c '^END verify' "$vlog" 2>/dev/null)
  local outside=0
  case "$needs" in *K*|*H*|*C*) outside=1 ;; esac
  if [ "$r" = timeout ]; then
    hung=$((hung + 1)); badids="$badids $id"; say "HUNG  $name  $title  (stopped after $secs s; passed ${pass:-0}, failed ${fail:-0} so far; last line: $(tail -1 "$log" 2>/dev/null | cut -c1-140))"
  elif [ $outside -eq 1 ] && [ "$r" = ended ]; then
    failed=$((failed + 1)); badids="$badids $id"; say "FAILED  $name  $title  (the app was not ended from outside or by its planned crash: no kill-now/home-now/crash-now came; passed ${pass:-0}, failed ${fail:-0}; $secs s)"
  elif { [ "$r" = killed ] || [ "$r" = ended ]; } && { [ "${vend:-0}" -eq 0 ] || [ "$v" != ended ]; }; then
    # (audit ANDROIDFLOW-3) the check afterwards must end by itself with its END line for every case that got one, not only
    # for a case the script killed: a crash or a hang there is the kind of damage the test exists for
    broke=$((broke + 1)); badids="$badids $id"; say "ENDED EARLY  $name  $title  (the case $r after $secs s, but the check afterwards did not end: $v; last line: $(tail -1 "$vlog" 2>/dev/null | cut -c1-140))"
  elif [ "$r" != killed ] && [ "${end:-0}" -eq 0 ]; then
    broke=$((broke + 1)); badids="$badids $id"
    "$ADB" logcat -d -v time 2>/dev/null | grep -E "Fatal signal|Abort message|FATAL EXCEPTION|backtrace:|#0[0-9] pc" | head -14 | cut -c1-260 > "$OUT/st-logs/$name/crash.txt"
    say "ENDED EARLY  $name  $title  ($r after $secs s; passed ${pass:-0}, failed ${fail:-0}; last line: $(tail -1 "$log" 2>/dev/null | cut -c1-140); $(head -1 "$OUT/st-logs/$name/crash.txt" 2>/dev/null | cut -c1-120))"
  elif [ "${fail:-0}" -gt 0 ] || [ "${vfail:-0}" -gt 0 ]; then
    failed=$((failed + 1)); badids="$badids $id"; say "FAILED  $name  $title  (passed ${pass:-0}, failed ${fail:-0}, in the check afterwards $v: failed ${vfail:-0}; $secs s)"
  elif grep -q '^SKIP' "$log" 2>/dev/null && [ "${pass:-0}" -eq 0 ]; then
    # (audit ANDROIDFLOW-6) a case that only said SKIP is no clean case
    skipped=$((skipped + 1)); say "SKIP  $name  $title  ($(grep -m1 '^SKIP' "$log" | cut -c1-160))"
  else
    clean=$((clean + 1))
    # (the user, 2026-12-31) a speed goal that was missed while every limit was kept (cs::goal): no failure, but the summary names the case
    if grep -q '^GOAL  missed' "$log" 2>/dev/null; then say "GOAL  $name  $(grep -m1 -A1 '^GOAL  missed' "$log" | tr '\n' ' ' | cut -c14-400)"; fi
    if [ "$r" = killed ]; then say "clean  $name  $title  (ended as planned; passed ${pass:-0}, the check afterwards found what it looked for; $secs s)"
    else say "clean  $name  $title  (passed ${pass:-0}; $secs s)"; fi
  fi
  # (Android 0.100.0) the program's crash and freeze reports of this case into its logs (G1 named only their files)
  local reports
  reports=$("$ADB" shell "ls /data/media/0/Android/data/$PKG/files/Quillbinder/CrashReports 2>/dev/null" | tr -d '\r')
  for f in $reports; do
    mkdir -p "$OUT/st-logs/$name/reports"
    "$ADB" pull "/data/media/0/Android/data/$PKG/files/Quillbinder/CrashReports/$f" "$OUT/st-logs/$name/reports/" > /dev/null 2>&1
  done
  # the pictures the case took are many: only those of cases that did not come out clean
  if { [ "$r" != ended ] && [ "$r" != killed ]; } || [ "${fail:-0}" -gt 0 ] || [ "${vfail:-0}" -gt 0 ] || { [ "$r" = ended ] && [ "${end:-0}" -eq 0 ]; }; then
    "$ADB" shell "cd $DEV/results/$name && ls *.png 2>/dev/null | tail -3" 2>/dev/null | tr -d '\r' | while read -r p; do
      [ -n "$p" ] && "$ADB" pull "$DEV/results/$name/$p" "$OUT/st-shots/$name-$p" > /dev/null 2>&1
    done
  fi
}

mkdir -p "$OUT/st-shots" "$OUT/st-logs"

# ---- the files the cases read from the repository, the list of cases, the fixtures
"$ADB" shell rm -rf "$DEV" > /dev/null 2>&1
# (Android 0.109.0) the pushes are checked and tried again: on some machines the shared storage took them only later (S-M01,
# A-M01 and A-R02 found no test files on tablet 2 in the full run of 2026-12-20 on d309fb1, and A-M01 on 7dae8d4)
pushed_files() {   # how many of the test files are on the tablet
  "$ADB" shell "find $DEV/source/tests $DEV/source/docs -type f 2>/dev/null | wc -l" 2>/dev/null | tr -dc '0-9'
}
want=$(find tests/import tests/media tests/fonts docs -type f 2>/dev/null | wc -l)
for try in 1 2 3; do
  "$ADB" shell mkdir -p "$DEV/source/tests" "$DEV/build" "$DEV/results" > /dev/null 2>&1
  for d in tests/import tests/media tests/fonts; do [ -d "$d" ] && "$ADB" push "$d" "$DEV/source/tests/" > /dev/null 2>&1; done
  "$ADB" push docs "$DEV/source/" > /dev/null 2>&1
  got=$(pushed_files)
  [ "${got:-0}" -ge "$want" ] && break
  say "the test files on the tablet: ${got:-0} of $want (try $try); again in 20 s"
  sleep 20
done
say "the test files on the tablet: $(pushed_files) of $want"
# (Android 0.109.0) the add-ons' descriptions, which cases make their packages from (S-R07: "The package description is incomplete"
# without them, the full run of 2026-12-20)
for m in addons/*/manifest.json; do
  [ -f "$m" ] || continue
  "$ADB" shell mkdir -p "$DEV/source/$(dirname "$m")" > /dev/null 2>&1
  "$ADB" push "$m" "$DEV/source/$m" > /dev/null 2>&1
done
# (audit ANDROIDFLOW-6) the parts the cases install from <build>/addons-dist (Speech Transcription's package of this build)
APKDIR=$(dirname "$APKIN")
if [ -d "$APKDIR/addons-dist" ]; then
  "$ADB" shell mkdir -p "$DEV/build/addons-dist" > /dev/null 2>&1
  for f in "$APKDIR"/addons-dist/*.qbpkg; do [ -f "$f" ] && "$ADB" push "$f" "$DEV/build/addons-dist/" > /dev/null 2>&1; done
  say "parts on the tablet: $(ls "$APKDIR/addons-dist" | tr '\n' ' ')"
fi
if [ -d "$APKDIR/tool-plugins" ]; then
  "$ADB" shell mkdir -p "$DEV/build/tool-plugins" "$DEV/build/gpg-keys" > /dev/null 2>&1
  for f in "$APKDIR"/tool-plugins/*.so; do [ -f "$f" ] && "$ADB" push "$f" "$DEV/build/tool-plugins/" > /dev/null 2>&1; done
  for f in "$APKDIR"/tool-plugins/gpg-keys/*.asc; do [ -f "$f" ] && "$ADB" push "$f" "$DEV/build/gpg-keys/" > /dev/null 2>&1; done
  [ -d "$APKDIR/tool-plugins/tp-st" ] && "$ADB" push "$APKDIR/tool-plugins/tp-st" "$DEV/build/" > /dev/null 2>&1
  [ -d "$APKDIR/tool-plugins/speech" ] && "$ADB" push "$APKDIR/tool-plugins/speech" "$DEV/build/tool-plugins/" > /dev/null 2>&1
fi
"$ADB" shell mkdir -p "$DEV/source/tests/crashsafe/tp-standin" > /dev/null 2>&1
# (the Android phase, S-A08) the stand-in models' catalog of Translation Helper's case
"$ADB" push tests/crashsafe/tp-standin/catalog.json "$DEV/source/tests/crashsafe/tp-standin/" > /dev/null 2>&1
fresh
r=$(run_app 120 "$DEV/list.txt" --list)
"$ADB" pull "$DEV/list.txt" "$OUT/st-list.txt" > /dev/null 2>&1
# (Android 0.109.0) a start that ended after a second without its list (one tablet of six in run 50529780837; Android noted no
# crash) is made once more, as the suites' runner does for a start that fails in the emulator's graphics
if [ "$(grep -c . "$OUT/st-list.txt" 2>/dev/null || echo 0)" -lt 10 ]; then
  say "the list of cases: $r without the list; the app is started once more"
  "$ADB" logcat -d -v time 2>/dev/null | grep -E "$PKG|AndroidRuntime|FATAL|Fatal signal|libqb|Qt" | tail -60 | cut -c1-300 > "$OUT/st-logcat-list-first.txt"
  fresh
  r=$(run_app 120 "$DEV/list.txt" --list)
  "$ADB" pull "$DEV/list.txt" "$OUT/st-list.txt" > /dev/null 2>&1
fi
# Android 0.93.2 (to-do item 35): lines that are no case (the emulated graphics driver writes lines such as
# "s_glBindAttribLocation: ..." into the program's output) are counted out: a case's line is "<id> <quick> <full>
# <needs> <title>", its minutes as numbers
if [ -s "$OUT/st-list.txt" ]; then
  awk 'NF >= 5 && $2 ~ /^[0-9]+$/ && $3 ~ /^[0-9]+$/' "$OUT/st-list.txt" > "$OUT/st-list-cases.txt"
  other=$(( $(grep -c . "$OUT/st-list.txt") - $(grep -c . "$OUT/st-list-cases.txt") ))
  [ "$other" -gt 0 ] && say "the list of cases: $other lines that are no case counted out (st-list.txt keeps them)"
  cp "$OUT/st-list-cases.txt" "$OUT/st-list-run.txt"; rm -f "$OUT/st-list-cases.txt"
fi
total=$(grep -c . "$OUT/st-list-run.txt" 2>/dev/null)
say "the list of cases: $r, ${total:-0} cases ($(mins))"
if [ "${total:-0}" -lt 10 ]; then
  "$ADB" exec-out screencap -p > "$OUT/st-shots/list-failed.png" 2>/dev/null
  "$ADB" logcat -d -v time 2>/dev/null | grep -E "$PKG|AndroidRuntime|FATAL|Fatal signal|libqb|Qt" | tail -120 | cut -c1-300 > "$OUT/st-logcat-list.txt"
  # (Android 0.109.0) Android's whole record of a native end (signal, cause, every frame), which the lines above cut
  "$ADB" logcat -d -b crash -v time 2>/dev/null | tail -200 | cut -c1-300 > "$OUT/st-logcat-crash.txt"
  cat /tmp/qbst-start.txt >> "$SUM"
  say "result: the test program did not give its list of cases"
  # (Android 0.93.2, to-do item 51: a run without cases is a failure; the workflow still uploads what there is)
  "$ADB" emu kill > /dev/null 2>&1; exit 3
fi
fresh
r=$(run_app 1500 "$DEV/fixtures.log" --fixtures "$DEV/fixtures")
"$ADB" pull "$DEV/fixtures.log" "$OUT/st-fixtures.log" > /dev/null 2>&1
say "fixtures: $r, $(tail -1 "$OUT/st-fixtures.log" 2>/dev/null | tr -d '\r') ($(mins))"
# (Android 0.114.0) named cases several times in a row, to compare what they measure between two builds (android-probe.yml)
if [ -n "${QB_ST_REPEAT:-}" ] && [ -n "$ONLY" ]; then
  awk -v o=" $ONLY " -v n="$QB_ST_REPEAT" 'index(o, " " $1 " ") { l[++c] = $0 } END { for (i = 1; i <= n; i++) for (j = 1; j <= c; j++) print l[j] }' \
    "$OUT/st-list-run.txt" > "$OUT/st-list-n.txt" && mv "$OUT/st-list-n.txt" "$OUT/st-list-run.txt"
fi

# (Android 0.114.0) what the machine under the tablet has left, into the job's own log while the cases run: twice the machine went away in the
# middle of S-E04 (tablet 5 of the runs 52897402904 and 52924205903, "The runner has received a shutdown signal") and took every log
# with it. One line every five minutes, and every minute when the memory gets short; with less than 600 MB the case is ended (it then
# counts as failed) before the machine goes down
watch_machine() {
  local n=0 free emu app name last pid
  while sleep 60; do
    n=$((n + 1))
    free=$(awk '/^MemAvailable:/ { printf "%d", $2 / 1024 }' /proc/meminfo)
    [ $((n % 5)) -eq 0 ] || [ "$free" -lt 3000 ] || continue
    emu=$(ps -eo rss=,comm= | awk '$2 ~ /^qemu/ { printf "%s%d", c, $1 / 1024; c = "+" }')
    name=$(cat /tmp/qbst-case 2>/dev/null)
    pid=$(alive); pid=${pid%% *}
    app=""; [ -n "$pid" ] && app=$("$ADB" shell ps -A -o PID,RSS < /dev/null 2>/dev/null | tr -d '\r' | awk -v p="$pid" '$1 == p { printf "%d", $2 / 1024 }')
    last=$("$ADB" shell tail -n 1 "$DEV/results/$name/case.log" < /dev/null 2>/dev/null | tr -d '\r' | cut -c1-160)
    echo "  machine ($(mins)): $free MB of memory free, the tablet takes ${emu:-?} MB, the program on it ${app:-?} MB, disk $(df -h --output=avail / | tail -1 | tr -d ' ') free; $name: $last"
    if [ "$free" -lt 600 ]; then
      echo "  machine: too little memory, $name is ended"
      "$ADB" shell am force-stop "$PKG" < /dev/null > /dev/null 2>&1
    fi
  done
}
watch_machine &
WATCHER=$!

# ---- the cases
# (2026-12-23) the whole run's cases by name: when a tablet is lost, only those that no tablet came to run again (android-test-join.py)
say "list=$(awk -v o=" $ONLY " '$1 != "" && (o ~ /^ *$/ || index(o, " " $1 " ")) { printf "%s%s", c, $1; c = "," }' "$OUT/st-list-run.txt")"
skipfile=packaging/android/system-test-skip.txt
n=0; ran=0; clean=0; failed=0; hung=0; broke=0; skipped=0; left=0
# (Android 0.109.1, item 403) the cases that did not come out clean, by their ids (a case with its sub-runs once): the run's FULL
# names them, and the release's gate counts them passed when they pass again alone (tools/release-gate.py)
badids=""
# (the list is read through its own channel: "adb shell" inside the loop would swallow the rest of it, as the first
# shakedown showed, which ran one case of six)
while read -r id quick full needs title <&3; do
  [ -n "$id" ] || continue
  # named cases (2026-11-16): only those, shared among the tablets as the whole list is
  if [ -n "$ONLY" ]; then
    case " $ONLY " in *" $id "*) ;; *) continue ;; esac
  fi
  idx=$n; n=$((n + 1))
  [ $(( idx % SHARDS )) -eq "$SHARD" ] || continue
  why=$(grep -E "^${id}[[:space:]]" "$skipfile" 2>/dev/null | head -1 | sed -E "s/^${id}[[:space:]]+//")
  if [ -n "$why" ]; then
    skipped=$((skipped + 1)); say "SKIP  $id  $title  ($why)"; continue
  fi
  if [ $(( ($(date +%s) - t0) / 60 )) -ge "$MAXMIN" ]; then
    left=$((left + 1)); badids="$badids $id"; say "LEFT  $id  $title  (the run's time was over)"; continue
  fi
  est=$quick; [ "$PROFILE" = full ] && est=$full
  limit=$(awk -v e="$est" -v f="$FACTOR" 'BEGIN { printf "%d", e * f + 120 }')
  run_case "$id" "$title" "$limit" "$needs" "" 0
  if [ -n "${QB_ST_REPEAT:-}" ]; then
    rm -rf "$OUT/st-logs/$id-$n"; mv "$OUT/st-logs/$id" "$OUT/st-logs/$id-$n"
    "$ADB" shell "rm -rf '$DEV/results/$id' '$DEV/results/$id@'*" > /dev/null 2>&1
    continue
  fi
  # the sub-runs the case asked for (subcases.txt: "<variant>" and NAME=VALUE pairs; QB_ST_KEEP_DATA=1 keeps the
  # app's data, as after a restart), each counted as a case of its own: <case>@<variant>
  if [ -s "$OUT/st-logs/$id/subcases.txt" ]; then
    while IFS=$'\t' read -r -a sub <&4; do
      [ ${#sub[@]} -gt 0 ] && [ -n "${sub[0]}" ] || continue
      keep=0
      for e in "${sub[@]:1}"; do [ "$e" = QB_ST_KEEP_DATA=1 ] && keep=1; done
      run_case "$id" "$title" "$limit" "$needs" "${sub[0]}" "$keep" "${sub[@]:1}"
    done 4< "$OUT/st-logs/$id/subcases.txt"
  fi
  # (Android 0.100.0) a case's results on the tablet go after its sub-runs, which may work on them (S-Z02@second opens
  # the project and the key file of S-Z02's run as a second computer)
  "$ADB" shell "rm -rf '$DEV/results/$id' '$DEV/results/$id@'*" > /dev/null 2>&1
done 3< "$OUT/st-list-run.txt"
say "cases of this run: $ran run, $clean clean, $failed with failed checks, $hung stopped at their time limit, $broke ended early, $skipped skipped, $left left over ($(mins))"
[ -n "${QB_ST_WAN_NONCE:-}" ] && [ -n "${GH_TOKEN:-}" ] && tools/ci-branch.sh remove wan-peer "invite-$QB_ST_WAN_NONCE.txt" > /dev/null 2>&1
if [ -n "$EMU2" ]; then
  mkdir -p "$OUT/st-logs/agent"
  "$ADBB" pull "$DEV/agent/agent.log" "$OUT/st-logs/agent/" > /dev/null 2>&1
  "$ADBB" emu kill > /dev/null 2>&1
fi
tar -C "$OUT" -czf "$OUT/st-logs.tar.gz" st-logs 2>/dev/null
rm -rf "$OUT/st-logs"
"$ADB" emu kill > /dev/null 2>&1
sleep 3
pkill -P $WATCHER 2>/dev/null; kill $WATCHER 2>/dev/null
kill $EMU 2>/dev/null
[ -n "$EMU2" ] && kill "$EMU2" 2>/dev/null
nf=$((failed + hung + broke + left))
say "cases failed: $(echo $badids | tr ' ' '\n' | awk 'NF && !seen[$0]++' | tr '\n' ' ' | sed 's/ $//; s/^$/none/')"
say "failed=$nf"
# (Android 0.106.0, item 349) the cases that ran to their end here, which the join adds up for the gate
say "ended=$ran"
say "result: done"
# (audit ANDROIDFLOW-2) failed, hung, ended early or left over: this tablet's job fails, as on Linux (summary and logs first)
[ "$nf" -eq 0 ] || exit 1
exit 0
