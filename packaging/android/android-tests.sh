#!/usr/bin/env bash
# The full test on an emulated tablet (Android 0.100.0): the suites of tests/CMakeLists.txt, built for Android as
# one app (tests/android/suites: each suite a library of the app, its launcher runs the one named in an arguments file),
# started once per suite on an emulated x86_64 tablet, one at a time, with a time limit. Run by
# .github/workflows/android-system-test.yml when packaging/android/system-test-run.txt says "kind: suites".
#
#   packaging/android/android-tests.sh build <results dir>
#       builds the app for the emulator (x86_64): <results dir>/qb-system-test.apk (the workflow's name for its app)
#   packaging/android/android-tests.sh run <results dir> <apk> [shard] [shards] [suites...]
#       runs the suites on an emulated tablet: one line per suite in st-summary.txt
#       ("<name> rc=<n> pass=<n> fail=<n> time=<s>s <summary>"), the FAIL lines under it, the suites' logs in
#       st-logs.tar.gz; at the end "suites: <n> run, <m> failed".
#
# The suites (SUITES below): every C++ suite of tests/CMakeLists.txt, by its short name (qb_<name>_tests; qb_tests).
# Each gets the app's data cleared before it (a fresh home, as the Linux runner gives each suite), its shots folder on
# the tablet's shared storage as its one argument (as on Linux), QB_SKIP_FIRST_START=1 and QB_NO_UPDATE_CHECK=1 (as the
# Linux runner exports them), and QB_ST_TIME_FACTOR when the workflow sets it (timing gates on the emulator take it). The
# source folder the suites read (tests/import, docs, resources ...) is on the tablet's shared storage
# (/sdcard/Download/qbsuites/source; tests/android/suites/CMakeLists.txt names it to the suites).
#
# Not here: the Python checks of the repository's tools, pins and workflow files (tests/*.py), not of the program.
# Every C++ suite is counted on the tablet (Android 0.106.0, item 340), each in an Android form where it rested on a PC's
# facilities (since Android 0.109.0 the Android line holds that form alone):
#   - the repository's Python tools and openssl run on the machine that drives the tablet (packaging/android/host-bridge.py,
#     tests/qbtest_host.h); the source on the tablet keeps no file modes, so a mode is asked of the checkout there;
#   - second processes of the app stand in for Linux's child runs and for the program (tests/android/childrun.h,
#     tests/qbtest_child.h); the fault shim is the app's own (tests/android/faultshim_android.cpp);
#   - the packages Android has (the parts Speech Transcription and Media Playback, the add-ons without libraries) are made from
#     this build (packaging/android/android-addons.sh) into the suites' build folder; the writing tools and importers are the
#     APK's own libraries there (m10, m12), their data in its assets;
#   - the suites' test tools of the older tool interfaces and whisper.cpp's empty test models are put into the build folder;
#   - what the tablet does differently: its own license list (v040, v050, w3), no AppImage, application menu or Uninstall (v0940b,
#     v0104a, v0106w, m13), a new APK in place of program updates (w3, v0700), its package platform and runtime (w2, v0990h),
#     its own dictionaries' and engines' file names (v0100h, v0990h), the device rule of 252 (v0990n, v0990h), the battery
#     without a warning (v0104a), the choices Full, Small and Automatic of the small interface (v0990l), Qt PDF's text in place
#     of poppler's tools (m14), no outside programs (v0650, v0990d, m12's old Word files, v0100x's check program).
# The tablet has 1,920 x 1,200 pixels (the full interface) and the fonts of Linux's test machines.
# (Android 0.100.0 and 1.0, F1: the forms of the suites counted then: the window fills the screen; Large toolbars and the
# handwriting button by default; the device's key ring in the app's folder; the generic font names; the format question of Save
# As, no RTF on the clipboard, a metric system locale for m6, a drag that a test cannot drive, the copy without hard links.)
set -u
MODE=${1:?build or run}
OUT=${2:?results dir}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
ABI=x86_64
SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-/usr/local/lib/android/sdk}}
# (the Android phase, item 345) Android 16 (API 36), the app's target
IMAGE=${QB_EMU_IMAGE:-system-images;android-36;google_apis;x86_64}
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
PKG=io.github.shelin_boop.quillbinder.suites
ACT="$PKG/io.github.shelin_boop.quillbinder.PenActivity"
# (the Android phase) qb_start_app: the app's start, asked again while Android has not registered it (both phases use it)
. packaging/android/android-start-app.sh
DEV=/sdcard/Download/qbsuites
MAXMIN=${QB_ST_MAX_MIN:-300}
LIMIT=${QB_SUITE_SECONDS:-600}
# a tablet of 1,920 x 1,200 pixels: the program's own choice there is the full interface, which the Linux checks expect
# (the third run's tablet of 1,472 x 920 got the small one, View > Small Interface > Automatic, and its inspector hidden)
W=${QB_EMU_WIDTH:-1920}; H=${QB_EMU_HEIGHT:-1200}; DPI=${QB_EMU_DPI:-160}

# the counted suites (50 suites, 3,171 checks in run 5 of android-st/0.100.0, 70f95ee; 29 more since F1; the rest above)
SUITES="m8 m9 fixes v018 v021 v0211 v0212 v0403 v0603 v0604 v0605 v0611 v064 v0812 v0813 v0900 v0910 v0911 v0930b v0930c
v0930d v0931 v0940a v0950a v0950c v0950d v0990c v0990g v0990o v0100a v0100b v0100f v0100k v0100n v0100s v0100t v0100u
ls1 ls2 ls3 ls5 ls6 ls7 ls9 ls10 lsroute fuzz welcdark mmfmt notesplain
qb_tests v017 v0990k v0100o v0602 saveas v0940d v0990f ls8 v0601 v0901 v0940c m7 m13 v0811 v0930f v0940e v0930e v0641
v0642 v0950b v0990j v062 m6 v0920 ui v020 v0402 mmoverview sticky wan1 wan2 wan3 v0108a v0108b v0109a v0109b v0109c v1000a v1000b v1100a v1100t v1100z storyarc
translator
v0106c v0106d
v0102a v0103a v0104a v0105a v0105b v0106a v0106b v0106w
m11 v019 v0100x v0950f v0950g ls4 v0650 v0990d v0990e v0100p v0810 v0903 v0930 audit1
v0100c v0100i v0100j v0990n v0990b
v060 v0100e v0100h v0100r v0700 v0902 v0904 v0913 w2 w3 v040 v050 v0940b v0401 m10 m12 v061 v0100g v0100l v0990h v0990m w4c
m14 v0990l
v0111r v0111q v0111b v0111f v0111i v1101l
v0112n v0112p v0112h v0112r v0112b v0112g v0113k v0113u v0113c v0113d v0113s v0114t v0114c v0114s v0114r v0114b v0114e v0114a v0114o v0114f v0115b v0115k v0115a v0115t v0115j v0116s v0116r v0116w v0116g v0116t v0116a v0116e"
lib_of() { case "$1" in qb_tests) echo qb_tests ;; *) echo "qb_$1_tests" ;; esac; }

if [ "$MODE" = build ]; then
SUM="$OUT/st-build-summary.txt"; : > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
say "commit: ${GITHUB_SHA:-local}"
# room on the disk: 124 suites' libraries pass through several of Gradle's folders (the first run ran out of space)
if [ -n "${GITHUB_ACTIONS:-}" ]; then
  sudo rm -rf /usr/share/dotnet /opt/ghc /usr/local/share/boost /opt/hostedtoolcache/CodeQL /usr/local/.ghcup /usr/share/swift 2>/dev/null
fi
# the build on the runner's second disk (/mnt) when it has more room than / (the third run filled /: the runner
# itself stopped, without a log); the free room of both every minute in st-disk.log
B="build-android-suites-$ABI"
if [ -n "${GITHUB_ACTIONS:-}" ] && [ -d /mnt ]; then
  if [ "$(df --output=avail -k /mnt | tail -1)" -gt "$(df --output=avail -k / | tail -1)" ]; then
    sudo mkdir -p /mnt/qb-suites && sudo chown "$(id -u):$(id -g)" /mnt/qb-suites && B="/mnt/qb-suites/build-android-suites-$ABI"
  fi
fi
free() { echo "/ $(df -h --output=avail / | tail -1 | tr -d ' '), /mnt $(df -h --output=avail /mnt 2>/dev/null | tail -1 | tr -d ' ')"; }
( while sleep 60; do echo "$(date -u +%H:%M:%S) $(free)"; done >> "$OUT/st-disk.log" ) &
DISKLOG=$!
trap 'kill $DISKLOG 2>/dev/null' EXIT
say "disk: $(free) free; build folder $B"
NDK=${ANDROID_NDK_ROOT:?}
qtver=$(sed -n 's/^set(QB_QT_VERSION *"\(.*\)")/\1/p' CMakeLists.txt)
QT_TARGET="${QT_ANDROID_BASE:?}/$qtver/android_x86_64"
QT_HOST="$QT_ANDROID_BASE/$qtver/gcc_64"
BT="$SDK/build-tools/${QB_BUILD_TOOLS:-none}"
[ -d "$BT" ] || BT=$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -1)
LAUNCH=""
command -v sccache > /dev/null 2>&1 && LAUNCH="-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache"
# the packs of the program (packaging/android/android-ci.sh): from their pins, else built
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
ARGS=""
[ -f "$PWD/.hunspell/$ABI/lib/libhunspell-1.7.a" ] && ARGS="$ARGS -DQB_HUNSPELL_INCLUDE=$PWD/.hunspell/$ABI/include -DQB_HUNSPELL_LIB=$PWD/.hunspell/$ABI/lib/libhunspell-1.7.a"
[ -f "$PWD/.openssl/$ABI/lib/libssl_3.so" ] && ARGS="$ARGS -DQB_ANDROID_OPENSSL=$PWD/.openssl/$ABI"
[ -f "$PWD/.crypto/$ABI/lib/librnp.a" ] && ARGS="$ARGS -DQB_CRYPTO_DIR=$PWD/.crypto/$ABI"
[ -f "$PWD/.aiengine/$ABI/lib/libggml.so" ] && export QB_AI_ENGINE_DIR="$PWD/.aiengine/$ABI"
# 1.0 (item 164): libqbwan for the suite wan1 (into the app by tests/android/suites/CMakeLists.txt) and the test relay, which
# runs on the runner beside the emulator (handed to the tablets' jobs with the APK)
QB_QBWAN_TESTRELAY=1 ANDROID_NDK_ROOT="$NDK" bash tools/build-qbwan.sh android "$ABI" "$PWD/.qbwan/$ABI" > "$OUT/st-qbwan.log" 2>&1
say "qbwan: rc=$?, $(grep -E '^(library|test relay|version):' "$OUT/st-qbwan.log" | sed 's|^library: .*/|library: |' | tr '\n' ' ')($(mins))"
cp "$PWD/.qbwan/$ABI/bin/qbwan-testrelay" "$OUT/" 2>/dev/null
ASSETS="$PWD/.apk-assets"
rm -rf "$ASSETS"; mkdir -p "$ASSETS"
bash packaging/android/android-dictionaries.sh "$ASSETS" > "$OUT/st-dictionaries.log" 2>&1
say "packs: $(for n in hunspell openssl crypto aiengine; do printf '%s %s; ' $n "$(grep -E -m1 '^(from the pack|no pack)' "$OUT/st-$n.log" | cut -c1-40)"; done)($(mins))"
. packaging/android/android-trial-key.sh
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
  $LAUNCH $ARGS -DQB_ANDROID_ASSETS="$ASSETS" \
  -DQB_BUILD_TESTS=OFF -DQB_TEST_SWITCHES=ON -DQB_ANDROID_SUITES=ON -DQB_BUILD_TOOLS=OFF -DQB_BUILD_TOOL_PLUGINS=ON \
  -DQB_BUILD_IMPORTER_PLUGINS=ON -DQB_BUILD_MEDIA_PLUGIN=ON -DQB_BUILD_EXAMPLE_PLUGIN=ON \
  > "$OUT/st-configure.log" 2>&1
rc=$?
say "configure: rc=$rc, $(grep -m1 'suites in the app' "$OUT/st-configure.log" | sed 's/^-- //') ($(mins))"
if [ $rc -ne 0 ]; then
  grep -E -A6 'CMake Error' "$OUT/st-configure.log" | head -80 > "$OUT/st-errors.txt"
  say "result: configure failed"; exit 0
fi
cmake --build "$B" --target qb_suites -- -k 0 > "$OUT/st-build.log" 2>&1
rc=$?
grep -E ': (fatal )?error: |^ld(\.lld)?: error|: undefined (reference|symbol)|^FAILED:|ninja: (error|build stopped)' "$OUT/st-build.log" \
  | sort -u > "$OUT/st-errors.txt"
say "build: rc=$rc ($(free) free), error lines $(grep -c 'error' "$OUT/st-errors.txt"), failed files $(grep -c '^FAILED:' "$OUT/st-errors.txt") ($(mins))"
if [ $rc -ne 0 ]; then
  grep -nE -m 120 -A4 ': (fatal )?error: |undefined (reference|symbol)' "$OUT/st-build.log" | cut -c1-400 > "$OUT/st-errors-context.txt"
  say "result: build failed"; exit 0
fi
# (Android 0.106.0, item 340) the libraries of the parts Speech Transcription and Media Playback for the suites' packages (packed after
# the APK), before the objects go
cmake --build "$B" --target qb-speech qb-speech-impl qb-media qb-media-impl qb-test-old-tool qb-test-tool12 qb-test-tool13 -- -k 0 \
  > "$OUT/st-addons-build.log" 2>&1
# the suites' test tools of the older tool interfaces (v061, v0990b: <build>/tests/tool10-plugins, tool12-plugins, tool13-plugins)
for d in tool10-plugins tool12-plugins tool13-plugins; do
  if [ -d "$B/tests/$d" ]; then mkdir -p "$OUT/test-plugins/tests/$d"; cp "$B/tests/$d"/*.so "$OUT/test-plugins/tests/$d/" 2>/dev/null; fi
done
# the libraries without their symbol tables, and the objects gone, before Gradle copies the libraries around
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
find "$B" -name '*.so' -not -path '*/android-build/*' -exec "$STRIP" --strip-unneeded {} + 2>/dev/null
find "$B" -name '*.o' -delete
say "before the APK: $(du -sh "$B" | cut -f1) in the build folder, $(free) free"
cmake --build "$B" --target qb_suites_make_apk > "$OUT/st-apk.log" 2>&1
rc=$?
APK=$(find "$B/tests/android/suites" -name '*.apk' 2>/dev/null | head -1)
say "apk: rc=$rc, ${APK:-none} ($(mins))"
if [ $rc -ne 0 ] || [ -z "$APK" ]; then
  { grep -nE -B2 -A12 'FAILURE:|What went wrong|error:|Error:|Exception|Cannot|not found|failed' "$OUT/st-apk.log" | cut -c1-400 | head -150
    echo "---- the end of st-apk.log"; tail -40 "$OUT/st-apk.log"; } > "$OUT/st-errors.txt"
  say "result: apk failed"; exit 0
fi
cp "$APK" "$OUT/qb-system-test.apk"
# (Android 0.106.0, item 340) the add-on packages of this build for the suites that install them (v061, w4c, v050 ...), as Linux's
# build/addons-dist (packaging/android/android-addons.sh); the run puts them into the suites' build folder on the tablet
ANDROID_NDK_ROOT="$NDK" bash packaging/android/android-addons.sh "$B" "$ABI" "$OUT/addons-dist" "${QB_AI_ENGINE_DIR:-}" > "$OUT/st-addons.log" 2>&1
say "add-on packages for the suites: $(tr '\n' ' ' < "$OUT/st-addons.log" | cut -c1-400)"
say "test app: $(stat -c %s "$OUT/qb-system-test.apk") bytes, $(unzip -l "$OUT/qb-system-test.apk" | grep -c 'lib/x86_64/libqb_.*_tests\.so\|lib/x86_64/libqb_tests\.so') suite libraries"
say "result: ok"
exit 0
fi

# ================================================================ run
APKIN=${3:?apk}
SHARD=${4:-0}
SHARDS=${5:-1}
shift 5 2>/dev/null || shift $#
ONLY="$*"
SUM="$OUT/st-summary.txt"; : > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
say "commit: ${GITHUB_SHA:-local}; shard $SHARD of $SHARDS; suites named: ${ONLY:-none}"
# (2026-12-23) the whole run's suites by name: when a tablet is lost, only those that no tablet came to run again (android-test-join.py)
say "list=$(echo ${ONLY:-$SUITES} | tr ' ' ',')"
[ -f "$APKIN" ] || { say "result: no APK ($APKIN)"; exit 1; }
cp "$APKIN" /tmp/qb-suites.apk
if [ -n "${GITHUB_ACTIONS:-}" ]; then
  for d in "$SDK"/ndk/*; do sudo rm -rf "$d"; done
  sudo rm -rf /usr/share/dotnet /opt/ghc /usr/local/share/boost /opt/hostedtoolcache/CodeQL 2>/dev/null
fi
# ---- the emulator (as android-system-test.sh)
SDKM=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager 2>/dev/null | sort -V | tail -1)
AVDM=$(dirname "${SDKM:-/none/x}")/avdmanager
[ -x "$SDKM" ] || { say "result: no sdkmanager in $SDK/cmdline-tools"; exit 1; }
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules > /dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
# (Android 0.112.0) up to three times, as android-system-test.sh: a download that broke off left tablet 4 of the run 52349505139 without
# Android; none of its 26 suites ran, and its job was green. A tablet that runs nothing ends with 1 now
: > "$OUT/st-sdk.log"
for try in 1 2 3; do
  yes 2>/dev/null | "$SDKM" --install "emulator" "platform-tools" "$IMAGE" >> "$OUT/st-sdk.log" 2>&1
  say "system image: rc=$?, $IMAGE ($(mins))"
  [ -n "$(ls "$SDK/${IMAGE//;//}"/*.img 2>/dev/null)" ] && [ -x "$SDK/emulator/emulator" ] && break
  say "  (not whole after try $try)"
  rm -rf "$SDK/${IMAGE//;//}" "$SDK/.temp"
  sleep 20
done
export ANDROID_AVD_HOME="$HOME/.android/avd"; mkdir -p "$ANDROID_AVD_HOME"
echo no | "$AVDM" create avd --force -n qbtablet -k "$IMAGE" >> "$OUT/st-sdk.log" 2>&1
CFG="$ANDROID_AVD_HOME/qbtablet.avd/config.ini"
[ -f "$CFG" ] || { say "result: the virtual device could not be made"; exit 1; }
sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$CFG"
{ echo "hw.lcd.width=$W"; echo "hw.lcd.height=$H"; echo "hw.lcd.density=$DPI"; echo "hw.initialOrientation=landscape"
  echo "hw.keyboard=yes"; echo "hw.ramSize=6144"; echo "disk.dataPartition.size=8G"; echo "hw.gpu.enabled=yes"
  echo "hw.gpu.mode=swiftshader_indirect"; echo "showDeviceFrame=no"; } >> "$CFG"
ADB="$SDK/platform-tools/adb"
"$ADB" start-server > /dev/null 2>&1
# (Android 0.109.0: the suites' recordings come from sound files, so the emulator needs no sound of its own; what they lacked was
# the microphone's permission, granted before each suite below)
"$SDK/emulator/emulator" -avd qbtablet -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -no-metrics > "$OUT/st-emulator.log" 2>&1 &
EMU=$!
booted=0
for _ in $(seq 1 150); do
  [ "$("$ADB" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && { booted=1; break; }
  kill -0 $EMU 2>/dev/null || break
  sleep 4
done
say "emulator: booted=$booted ($(mins))"
[ $booted -eq 1 ] || { tail -30 "$OUT/st-emulator.log" >> "$SUM"; say "result: the emulator did not start"; exit 1; }
sleep 10
"$ADB" shell input keyevent 82 > /dev/null 2>&1
for s in window_animation_scale transition_animation_scale animator_duration_scale; do "$ADB" shell settings put global $s 0 > /dev/null 2>&1; done
"$ADB" shell svc power stayon true > /dev/null 2>&1
"$ADB" shell settings put system screen_off_timeout 2147483647 > /dev/null 2>&1
# (Android 0.109.2) no messages of Android's own over the suites, as in the system test (its cases C and O): v019 makes its program crash twice
# on purpose, and from then on Android refused the suite the clipboard ("application is not in focus", run 51250725050)
"$ADB" shell settings put global hide_error_dialogs 1 > /dev/null 2>&1
"$ADB" root > /dev/null 2>&1; sleep 4; "$ADB" wait-for-device > /dev/null 2>&1; sleep 2
say "device: Android $("$ADB" shell getprop ro.build.version.release | tr -d '\r') (API $("$ADB" shell getprop ro.build.version.sdk | tr -d '\r'))"
"$ADB" install -r /tmp/qb-suites.apk > "$OUT/st-install.txt" 2>&1
say "install: rc=$?, $(tail -1 "$OUT/st-install.txt" | tr -d '\r')"
# the source folder the suites read (the files of the commit, without the build folders)
SRC=$(mktemp -d)
git archive HEAD | tar -x -C "$SRC"
"$ADB" shell rm -rf "$DEV" > /dev/null 2>&1
"$ADB" shell mkdir -p "$DEV/results" "$DEV/build" > /dev/null 2>&1
"$ADB" push "$SRC" "$DEV/source" > /dev/null 2>&1
"$ADB" shell "mv $DEV/source/$(basename "$SRC")/* $DEV/source/ 2>/dev/null" > /dev/null 2>&1
rm -rf "$SRC"
say "source on the tablet: $("$ADB" shell "du -sh $DEV/source" 2>/dev/null | tr -d '\r' | cut -f1) ($(mins))"
# (Android 0.106.0, item 340) this build's add-on packages, where the suites look for them (<build>/addons-dist)
if [ -d "$(dirname "$APKIN")/addons-dist" ]; then
  "$ADB" shell mkdir -p "$DEV/build/addons-dist" > /dev/null 2>&1
  for f in "$(dirname "$APKIN")"/addons-dist/*.qbpkg; do [ -f "$f" ] && "$ADB" push "$f" "$DEV/build/addons-dist/" > /dev/null 2>&1; done
fi
say "add-on packages on the tablet: $("$ADB" shell "ls $DEV/build/addons-dist 2>/dev/null | wc -l" | tr -d '\r')"
# (Android 0.106.0, item 340) the test tools of the older tool interfaces, where the suites look for them (<build>/tests/tool1x-plugins)
if [ -d "$(dirname "$APKIN")/test-plugins/tests" ]; then
  "$ADB" shell mkdir -p "$DEV/build/tests" > /dev/null 2>&1
  "$ADB" push "$(dirname "$APKIN")/test-plugins/tests/." "$DEV/build/tests/" > /dev/null 2>&1
fi
say "test tools on the tablet: $("$ADB" shell "ls $DEV/build/tests/*-plugins 2>/dev/null | grep -c '\.so$'" | tr -d '\r')"
# (Android 0.106.0, item 340) whisper.cpp's empty test models of the engine's version (v061's model headers), as the Windows runner fetches
# them (win-tests.sh): where the suites look for them (<build>/../build/whisper/test-models: the tablet's build folder)
WCOMMIT=$(sed -n 's/^WHISPER_COMMIT=//p' tools/get-ai-engine.sh | head -1)
mkdir -p "$OUT/whisper-test-models"
for m in tiny small medium; do
  curl -fsSL --retry 3 -o "$OUT/whisper-test-models/for-tests-ggml-$m.bin" \
    "https://raw.githubusercontent.com/ggml-org/whisper.cpp/$WCOMMIT/models/for-tests-ggml-$m.bin" || rm -f "$OUT/whisper-test-models/for-tests-ggml-$m.bin"
done
"$ADB" shell mkdir -p "$DEV/build/whisper/test-models" > /dev/null 2>&1
"$ADB" push "$OUT/whisper-test-models/." "$DEV/build/whisper/test-models/" > /dev/null 2>&1
say "whisper.cpp's test models on the tablet: $("$ADB" shell "ls $DEV/build/whisper/test-models 2>/dev/null | wc -l" | tr -d '\r') ($WCOMMIT)"
# (Android 0.109.0) whisper.cpp's sample recording of the engine's version, which the speech suites read from the part's folder
# (<build>/tool-plugins/speech/samples/jfk.wav, v0990m; the part in the APK carries it, android-speech.sh, as Linux's build)
curl -fsSL --retry 3 -o "$OUT/jfk.wav" "https://raw.githubusercontent.com/ggml-org/whisper.cpp/$WCOMMIT/samples/jfk.wav" || rm -f "$OUT/jfk.wav"
"$ADB" shell mkdir -p "$DEV/build/tool-plugins/speech/samples" > /dev/null 2>&1
[ -f "$OUT/jfk.wav" ] && "$ADB" push "$OUT/jfk.wav" "$DEV/build/tool-plugins/speech/samples/" > /dev/null 2>&1
rm -f "$OUT/jfk.wav"
say "the speech sample on the tablet: $("$ADB" shell "ls $DEV/build/tool-plugins/speech/samples 2>/dev/null" | tr -d '\r')"
# the fonts the suites' font checks name (those of the PC test machines before 2026-12-19); the suites' app adds them
# (tests/android/suites/suite_entry.cpp)
sudo apt-get install -y -q fonts-dejavu fonts-crosextra-caladea fonts-crosextra-carlito fonts-freefont-ttf fonts-liberation \
  > "$OUT/st-fonts.log" 2>&1
FD=$(mktemp -d); mkdir -p "$FD/fonts"
find /usr/share/fonts/truetype/dejavu /usr/share/fonts/truetype/crosextra /usr/share/fonts/truetype/freefont \
     /usr/share/fonts/truetype/liberation -name '*.ttf' -exec cp {} "$FD/fonts/" \; 2>/dev/null
"$ADB" push "$FD/fonts" "$DEV/" > /dev/null 2>&1
say "fonts on the tablet: $("$ADB" shell "ls $DEV/fonts | wc -l" 2>/dev/null | tr -d '\r') of $(ls "$FD/fonts" | wc -l)"
rm -rf "$FD"

alive() { "$ADB" shell pidof "$PKG" 2>/dev/null | tr -d '\r'; }
list=""
i=0
# (audit ANDROIDFLOW-4) named suites are shared among the tablets as the whole list is
for s in ${ONLY:-$SUITES}; do
  [ $((i % SHARDS)) -eq "$SHARD" ] && list="$list $s"
  i=$((i + 1))
done
mkdir -p "$OUT/st-logs"
# (0.113.0) v0113s has up to five devices, each a process of its own, and one of them has the screen: Android's freezer of cached apps would stop the
# others ten seconds later (as in android-system-test.sh, no_freezer; a new setting counts from the framework's next start). (0.115.0) v0115j has one
case " $list " in
  *" v0113s "*|*" v0115j "*)
    "$ADB" shell settings put global cached_apps_freezer disabled > /dev/null 2>&1
    "$ADB" shell device_config put activity_manager_native_boot use_freezer false > /dev/null 2>&1
    freezer() { "$ADB" shell dumpsys activity settings 2>/dev/null | tr -d '\r' | grep -m1 -i 'use_freezer' | sed 's/^ *//'; }
    FREEZER=$(freezer)
    case "$FREEZER" in
      *true*)
        "$ADB" shell stop > /dev/null 2>&1; sleep 3; "$ADB" shell start > /dev/null 2>&1
        for _ in $(seq 1 60); do [ "$("$ADB" shell getprop sys.boot_completed | tr -d '\r')" = 1 ] && break; sleep 3; done
        sleep 15
        "$ADB" shell input keyevent 82 > /dev/null 2>&1
        FREEZER="after the framework's restart: $(freezer)" ;;
    esac
    say "the freezer of cached apps: ${FREEZER:-not shown}" ;;
esac
# 1.0 (item 164): the suites wan1, wan2 (card N3) and wan3 (card N4) need a relay: libqbwan's test relay (built with the app) runs here on the
# runner, bound to 127.0.0.1, which the emulator reaches as 10.0.2.2; a suite gets its line (address, pin, secret, ports) as
# QB_WAN_TEST_RELAY
RELAY_INFO=""; RELAY_PID=""
case " $list " in
  *" wan1 "*|*" wan2 "*|*" wan3 "*|*" v0115a "*)
    R="$(dirname "$APKIN")/qbwan-testrelay"
    # (0.115.0) v0115a signs in with a user name and a password: the relay's secret is the key that belongs to its invented login
    SECRET="wan1-$(date +%s)-$RANDOM"
    case " $list " in *" v0115a "*) SECRET=bdc360a1e95ee7b192a1013f078cc04a9af3c07cd2b8c0e8a6d1d758be750ecb ;; esac
    if [ -f "$R" ]; then
      chmod +x "$R"
      "$R" --secret "$SECRET" --advertise 10.0.2.2 --info-file "$OUT/st-relay.json" > "$OUT/st-relay.log" 2>&1 &
      RELAY_PID=$!
      for _ in $(seq 1 50); do [ -s "$OUT/st-relay.json" ] && break; sleep 0.2; done
      RELAY_INFO=$(head -1 "$OUT/st-relay.json" 2>/dev/null)
    fi
    say "test relay for wan1 to wan3 and v0115a: ${RELAY_INFO:-did not start ($R)}" ;;
esac
# (Android 0.106.0, item 340) the repository's Python tools for the suites that run them (tests/qbtest_host.h): run here, on this
# machine, by packaging/android/host-bridge.py while the suites run (the tablet has no Python)
BRIDGE_STOP="$OUT/st-host-bridge.stop"; rm -f "$BRIDGE_STOP"
python3 -I packaging/android/host-bridge.py "$ADB" "$DEV" "$PWD" "$BRIDGE_STOP" > "$OUT/st-host-bridge.out" 2>&1 &
BRIDGE_PID=$!
failed=""; ran=0
for s in $list; do
  if [ $(( ($(date +%s) - t0) / 60 )) -ge "$MAXMIN" ]; then say "$s left (the run's $MAXMIN minutes are up)"; continue; fi
  lib=$(lib_of "$s")
  # (1.0, card N4) the emulator's graphics can fail at the app's start: Android aborts the app in its RenderThread with
  # "gralloc-mapper is missing" before any check has run (mmfmt in the run of ba69a74, 34 s, no line of the suite); such a
  # start is made once more, and the summary says so. Any other end without a result counts as it is.
  for attempt in 1 2; do
    rm -f "$OUT/st-logs/$s.log"
    "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
    "$ADB" shell pm clear "$PKG" > /dev/null 2>&1
    "$ADB" shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null 2>&1
    # (Android 0.109.0) the microphone and the recording service's notice, which the writer allows at the first recording (pm clear
    # takes them back before each suite)
    "$ADB" shell pm grant "$PKG" android.permission.RECORD_AUDIO > /dev/null 2>&1
    "$ADB" shell pm grant "$PKG" android.permission.POST_NOTIFICATIONS > /dev/null 2>&1
    "$ADB" shell rm -f "$DEV/results/$lib.log" "$DEV/results/$lib.rc" > /dev/null 2>&1
    # (Android 0.109.1, item 291) Android's log from the suite's own start, so that the log a failed suite keeps is its own
    "$ADB" logcat -c > /dev/null 2>&1
    { echo "$lib"
      echo "--env"; echo "QB_SKIP_FIRST_START=1"
      echo "--env"; echo "QB_NO_UPDATE_CHECK=1"
      [ -n "${QB_ST_TIME_FACTOR:-}" ] && { echo "--env"; echo "QB_ST_TIME_FACTOR=$QB_ST_TIME_FACTOR"; }
      case "$s" in wan1|wan2|wan3|v0115a) [ -n "$RELAY_INFO" ] && { echo "--env"; echo "QB_WAN_TEST_RELAY=$RELAY_INFO"; } ;; esac
      [ "$s" = qb_tests ] || echo "$DEV/results/shots-$s"; } > /tmp/qbsuite-args.txt
    "$ADB" push /tmp/qbsuite-args.txt "$DEV/next-args.txt" > /dev/null 2>&1
    start=$(date +%s)
    qb_start_app "$ADB" "$ACT" /tmp/qbsuite-start.txt
    t=0; seen=0; misses=0
    # (F1) a suite that needs longer on an emulated tablet than the others: v0641 (the compile of a long text with a long table,
    # 517 s in the run of 4e24a5b; the run of a48b1ce stopped it at 600 s in its last section)
    limit=$LIMIT
    # (0.113.0) v0113k starts a second process for each step of a device, v0113s has up to four devices at a time
    # (v0113k: 515 s on one emulated tablet and 1002 s on the next, both 2026-12-29, the same checks)
    case "$s" in v0641|v0113s) limit=$((LIMIT * 2)) ;; v0113k) limit=$((LIMIT * 3)) ;; esac
    while [ $t -lt "$limit" ]; do
      [ "$("$ADB" shell "test -f $DEV/results/$lib.rc && echo y" 2>/dev/null | tr -d '\r')" = y ] && break
      # (N2) the app counts as ended only after two empty answers of pidof in a row: once adb answered nothing while v0211 still
      # ran (run of a0e6c90: the wait ended after 22 s and the suite was stopped as if it had run 600 s)
      if [ -n "$(alive)" ]; then seen=1; misses=0
      elif [ $seen -eq 1 ] || [ $t -ge 30 ]; then misses=$((misses + 1)); [ $misses -ge 2 ] && break; fi
      sleep 3; t=$((t + 3))
    done
    "$ADB" pull "$DEV/results/$lib.log" "$OUT/st-logs/$s.log" > /dev/null 2>&1
    rc=$("$ADB" shell "cat $DEV/results/$lib.rc 2>/dev/null" | tr -d '\r\n')
    note=""
    if [ -z "$rc" ]; then
      if [ -n "$(alive)" ]; then
        "$ADB" exec-out screencap -p > "$OUT/st-logs/$s-timeout.png" 2>/dev/null
        # where the suite stood: every thread's stack (Android's debuggerd; the libraries keep their exported names)
        # (Android 0.111.0, ls8: the first 120 lines were those of Java's own threads and ended before the first one of Qt's) the threads
        # of the runtime come last; and a second look three seconds later: a thread that waits for good stands where it stood
        for look in 1 2; do
          echo "---- look $look"
          "$ADB" shell debuggerd -b "$(alive | awk '{print $1}')" 2>/dev/null | tr -d '\r' | grep -E '^"|#[0-9]+ pc' | cut -c1-260 \
            | awk '/^"/ { late = /^"(Signal Catcher|perfetto|Jit thread|HeapTask|ReferenceQueue|Finalizer|binder:|Profile Saver|RenderThread|hwui|SurfaceSync|mali|queued-work)/ }
                   { if (late) rest = rest $0 "\n"; else print } END { printf "%s", rest }' | head -400
          "$ADB" shell "cd /proc/$(alive | awk '{print $1}')/task && for t in *; do echo \"\$t \$(cat \$t/comm) \$(cat \$t/schedstat) \$(cat \$t/wchan 2>/dev/null)\"; done" 2>/dev/null
          [ "$look" = 2 ] || sleep 3
        done > "$OUT/st-logs/$s-stacks.txt"
        # (Android 0.106.0, item 340: two suites stood with an empty log and no thread of Qt's in the app, run of 71aeb97) Android's log of the
        # app's start and of its processes, and what "am start" answered
        { cat /tmp/qbsuite-start.txt; echo "----"; "$ADB" logcat -d -t 2000 2>/dev/null \
            | grep -E -i "qt|quillbinder|libqb|launcher|AndroidRuntime|ActivityManager|ActivityTaskManager|linker|DEBUG" | tail -150 | cut -c1-300
          # (the Android phase) whether Android holds an activity for the process (a suite stood in a process with no activity and no
          # thread of Qt's), and the Java stack of its main thread
          echo "---- activities"; "$ADB" shell dumpsys activity activities 2>/dev/null | grep -E "$PKG|mResumedActivity|mFocusedApp" | head -30 | cut -c1-300
          echo "---- Java stacks"; "$ADB" shell debuggerd -j "$(alive | awk '{print $1}')" 2>/dev/null | grep -E '^"|^  at |state=' | head -80; } \
          > "$OUT/st-logs/$s-logcat.txt"
        "$ADB" shell am force-stop "$PKG" > /dev/null 2>&1; note="(stopped after $t s)"; rc=124
      else
        # (Android 0.111.0: v018 ended after its last check, and the 300 lines before the look held nothing of it. Android writes a crash
        # with its stack into a log of its own, which other programs' messages do not push out; the rest is searched from the suite's start)
        { sleep 2; "$ADB" logcat -b crash -d 2>/dev/null | tail -150
          echo "----"; "$ADB" logcat -d 2>/dev/null | grep -E -i "fatal|crash|abort|signal [0-9]|has died|lowmemorykiller|lmkd|Killing|AndroidRuntime|libqb|DEBUG  *:" | tail -120; } \
          | cut -c1-300 > "$OUT/st-logs/$s-logcat.txt"
        note="(the app ended without a result: see $s-logcat.txt)"; rc=134
      fi
    fi
    if [ "$rc" = 134 ] && [ "$attempt" -eq 1 ] && ! grep -q "PASS\|FAIL" "$OUT/st-logs/$s.log" 2>/dev/null \
       && grep -q "gralloc-mapper is missing" "$OUT/st-logs/$s-logcat.txt" 2>/dev/null; then
      mv "$OUT/st-logs/$s-logcat.txt" "$OUT/st-logs/$s-logcat-1.txt"
      say "$s: the emulator's graphics failed at the app's start (gralloc-mapper is missing, before any check): started once more"
      "$ADB" logcat -c > /dev/null 2>&1
      continue
    fi
    break
  done
  log="$OUT/st-logs/$s.log"; touch "$log"
  pass=$(grep -c "^PASS\|\] PASS \|^  ok\|^ok \|\[ok\]" "$log")
  fail=$(grep -c "^FAIL\|\] FAIL \|\[fail\]\|^  FAIL" "$log")
  summary=$(grep -E "^[0-9]+ failure\(s\)" "$log" | tail -1)
  say "$s rc=$rc pass=$pass fail=$fail time=$(( $(date +%s) - start ))s ${summary:-(no summary line)} $note"
  grep "^FAIL\|\] FAIL " "$log" | head -8 | cut -c1-240 | sed 's/^/    /' | tee -a "$SUM" > /dev/null
  ran=$((ran + 1))
  if [ "$rc" != 0 ] || [ "$fail" != 0 ] || [ -z "$summary" ] || [[ "$summary" != "0 failure(s)"* ]]; then
    failed="$failed $s"
    # (Android 0.109.1, item 291: v018 failed once on a tablet and no log of it was left) a failed suite keeps Android's log of
    # its run (when the stop above wrote none) and its screenshots, beside its own log; they go onto the branch ci/android-suites
    # with st-logs.tar.gz and stay there for the rerun of the failed suites alone (tools/release-gate.py)
    [ -s "$OUT/st-logs/$s-logcat.txt" ] || "$ADB" logcat -d 2>/dev/null \
      | grep -E -i "qt|quillbinder|libqb|AndroidRuntime|ActivityManager|lowmemorykiller|lmkd|linker|DEBUG|ANR|Application Error|AppErrors" | grep -v "nativeloader: Load" | tail -400 | cut -c1-300 \
      > "$OUT/st-logs/$s-logcat.txt"
    # (Android 0.113.0) when its second processes were started and ended, from the suite's start (v0113s: one was lost, and the lines above began
    # long after it)
    { echo "---- second processes"; "$ADB" logcat -d 2>/dev/null | grep -E "START u0 .*ChildActivity|Start proc [0-9]+:$PKG|Process $PKG[^ ]* .*died" \
        | tail -250 | cut -c1-200; } >> "$OUT/st-logs/$s-logcat.txt"
    # which window has the tablet's focus now (a message of Android's stays when the suite has ended)
    "$ADB" shell dumpsys window 2>/dev/null | grep -E "mCurrentFocus|mFocusedApp" | head -4 | tr -d '\r' >> "$OUT/st-logs/$s-logcat.txt"
    [ "$s" = qb_tests ] || "$ADB" pull "$DEV/results/shots-$s" "$OUT/st-logs/$s-shots" > /dev/null 2>&1 || true
  fi
done
tar -C "$OUT" -czf "$OUT/st-logs.tar.gz" st-logs
kill $EMU 2>/dev/null
[ -n "$RELAY_PID" ] && kill "$RELAY_PID" 2>/dev/null
nf=$(echo $failed | wc -w)
say "suites: $ran run, $nf failed:${failed:- none}"
say "failed=$nf"
touch "$BRIDGE_STOP"; sleep 3; kill "$BRIDGE_PID" 2>/dev/null
say "the test machine's tools for the suites: $(grep -c ' rc=' "$OUT/st-host-bridge.log" 2>/dev/null || echo 0) call(s), $(grep -vc ' rc=0 ' "$OUT/st-host-bridge.log" 2>/dev/null || echo 0) with an exit code"
# (Android 0.106.0, item 349) the suites that ran here, which the join adds up
say "ended=$ran"
say "result: done"
# (audit ANDROIDFLOW-2) a failed suite fails this tablet's job (the summary and the
# logs are written first)
[ "$nf" -eq 0 ] || exit 1
