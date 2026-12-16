#!/usr/bin/env bash
# Live Sync between the Linux program and the Android app (1.0 process, card L): the suite lsx (tests/lsx_tests.cpp) with
# its conductor built for Linux on this machine and its far device in the suites' app on an emulated tablet, the two
# talking over the emulator's network. Run by .github/workflows/android-system-test.yml (job "lsx").
#
#   packaging/android/android-lsx.sh <results dir> <suites apk> <Linux build dir>
#
# The network: the tablet reaches this machine's 127.0.0.1 as 10.0.2.2 (the emulator's own address for its host), so the
# conductor's control port and its Live Sync port are open on 127.0.0.1 here; this machine reaches the tablet's Live Sync
# port through "adb forward" (127.0.0.1:$FWD here to $FAR on the tablet). No discovery (mDNS does not pass the emulator's
# network); the addresses are given, as the Live Sync suites give them on one machine. 1.0 (card N3): the case over the
# internet goes through libqbwan's test relay (from the app's artifact), bound to 127.0.0.1 here and reached by the tablet
# as 10.0.2.2; the conductor takes libqbwan from <Linux build dir>/qbwan (tools/build-qbwan.sh).
# Prints the conductor's lines, then the tablet's log; ends with "lsx: passed" (exit 0) or "lsx: failed ..." (exit 1).
set -u
OUT=${1:?results dir}
APKIN=${2:?suites apk}
LB=${3:?Linux build dir}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-/usr/local/lib/android/sdk}}
IMAGE=${QB_EMU_IMAGE:-system-images;android-36;google_apis;x86_64}   # (item 345: Android 16)
PKG=io.github.shelin_boop.quillbinder.suites
ACT="$PKG/io.github.shelin_boop.quillbinder.PenActivity"
DEV=/sdcard/Download/qbsuites
CONTROL=47810; NEAR=47811; FAR=47812; FWD=47912
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
SUITE="$LB/tests/qb_lsx_tests"
[ -x "$SUITE" ] || { echo "lsx: failed: no Linux build of the suite ($SUITE)"; exit 1; }
[ -f "$APKIN" ] || { echo "lsx: failed: no suites app ($APKIN)"; exit 1; }

# ---- the emulator (as android-tests.sh)
SDKM=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager 2>/dev/null | sort -V | tail -1)
AVDM=$(dirname "${SDKM:-/none/x}")/avdmanager
[ -x "$SDKM" ] || { echo "lsx: failed: no sdkmanager in $SDK/cmdline-tools"; exit 1; }
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules > /dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
yes 2>/dev/null | "$SDKM" --install "emulator" "platform-tools" "$IMAGE" > "$OUT/lsx-sdk.log" 2>&1
export ANDROID_AVD_HOME="$HOME/.android/avd"; mkdir -p "$ANDROID_AVD_HOME"
echo no | "$AVDM" create avd --force -n qblsx -k "$IMAGE" >> "$OUT/lsx-sdk.log" 2>&1
CFG="$ANDROID_AVD_HOME/qblsx.avd/config.ini"
[ -f "$CFG" ] || { echo "lsx: failed: the virtual device could not be made"; exit 1; }
sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$CFG"
{ echo "hw.lcd.width=1920"; echo "hw.lcd.height=1200"; echo "hw.lcd.density=160"; echo "hw.initialOrientation=landscape"
  echo "hw.keyboard=yes"; echo "hw.ramSize=4096"; echo "disk.dataPartition.size=4G"; echo "hw.gpu.enabled=yes"
  echo "hw.gpu.mode=swiftshader_indirect"; echo "showDeviceFrame=no"; } >> "$CFG"
ADB="$SDK/platform-tools/adb"
. packaging/android/android-start-app.sh
"$ADB" start-server > /dev/null 2>&1
"$SDK/emulator/emulator" -avd qblsx -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -no-metrics > "$OUT/lsx-emulator.log" 2>&1 &
EMU=$!
trap 'kill $EMU 2>/dev/null' EXIT
booted=0
for _ in $(seq 1 150); do
  [ "$("$ADB" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && { booted=1; break; }
  kill -0 $EMU 2>/dev/null || break
  sleep 4
done
echo "emulator: booted=$booted ($(mins))"
[ $booted -eq 1 ] || { tail -30 "$OUT/lsx-emulator.log"; echo "lsx: failed: the emulator did not start"; exit 1; }
sleep 10
"$ADB" shell input keyevent 82 > /dev/null 2>&1
"$ADB" shell svc power stayon true > /dev/null 2>&1
"$ADB" root > /dev/null 2>&1; sleep 4; "$ADB" wait-for-device > /dev/null 2>&1; sleep 2
echo "device: Android $("$ADB" shell getprop ro.build.version.release | tr -d '\r') (API $("$ADB" shell getprop ro.build.version.sdk | tr -d '\r'))"
"$ADB" install -r "$APKIN" > "$OUT/lsx-install.txt" 2>&1
echo "install: rc=$?, $(tail -1 "$OUT/lsx-install.txt" | tr -d '\r')"
"$ADB" shell am force-stop "$PKG" > /dev/null 2>&1
"$ADB" shell pm clear "$PKG" > /dev/null 2>&1
"$ADB" shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null 2>&1
"$ADB" shell rm -rf "$DEV" > /dev/null 2>&1
"$ADB" shell mkdir -p "$DEV/results" > /dev/null 2>&1
"$ADB" forward tcp:$FWD tcp:$FAR > /dev/null 2>&1 || { echo "lsx: failed: adb forward"; exit 1; }

# ---- the test relay for the case over the internet
RELAY_INFO=""; RELAY_PID=""
R="$(dirname "$APKIN")/qbwan-testrelay"
if [ -f "$R" ]; then
  chmod +x "$R"
  "$R" --secret "lsx-$(date +%s)-$RANDOM" --advertise 10.0.2.2 --info-file "$OUT/lsx-relay.json" > "$OUT/lsx-relay.log" 2>&1 &
  RELAY_PID=$!
  trap 'kill $EMU $RELAY_PID 2>/dev/null' EXIT
  for _ in $(seq 1 50); do [ -s "$OUT/lsx-relay.json" ] && break; sleep 0.2; done
  RELAY_INFO=$(head -1 "$OUT/lsx-relay.json" 2>/dev/null)
fi
echo "test relay: ${RELAY_INFO:-did not start ($R)}"

# ---- the conductor here (offscreen: no window), then the far device on the tablet
QT_QPA_PLATFORM=offscreen QB_LSX_ROLE=conductor QB_LSX_CONTROL_PORT=$CONTROL QB_LSX_PORT=$NEAR QB_LSX_SELF_FOR_FAR=10.0.2.2 \
  QB_LSX_FAR_PORT=$FAR QB_LSX_FAR=127.0.0.1:$FWD QB_LSX_WAIT=300 QB_SKIP_FIRST_START=1 QB_NO_UPDATE_CHECK=1 \
  QB_WAN_TEST_RELAY="$RELAY_INFO" QB_LSX_RELAY_HOST=127.0.0.1 QB_WAN_LIB="$LB/qbwan/lib/libqbwan.so" \
  timeout 1800 "$SUITE" "$OUT/shots-lsx" > "$OUT/lsx-conductor.log" 2>&1 &
COND=$!
sleep 2
{ echo qb_lsx_tests
  echo "--env"; echo "QB_SKIP_FIRST_START=1"
  echo "--env"; echo "QB_NO_UPDATE_CHECK=1"
  echo "--env"; echo "QB_LSX_ROLE=remote"
  echo "--env"; echo "QB_LSX_CONTROL=10.0.2.2:$CONTROL"
  echo "$DEV/results/shots-lsx"; } > /tmp/qblsx-args.txt
"$ADB" push /tmp/qblsx-args.txt "$DEV/next-args.txt" > /dev/null 2>&1
qb_start_app "$ADB" "$ACT" /tmp/qblsx-start.txt
echo "far device started on the tablet ($(mins))"
wait $COND
rc=$?
for _ in $(seq 1 20); do
  [ "$("$ADB" shell "test -f $DEV/results/qb_lsx_tests.rc && echo y" 2>/dev/null | tr -d '\r')" = y ] && break
  sleep 3
done
"$ADB" pull "$DEV/results/qb_lsx_tests.log" "$OUT/lsx-tablet.log" > /dev/null 2>&1
trc=$("$ADB" shell "cat $DEV/results/qb_lsx_tests.rc 2>/dev/null" | tr -d '\r\n')
[ -n "$trc" ] || "$ADB" logcat -d -t 300 2>/dev/null | grep -E -i "fatal|crash|abort|signal|libqb" | tail -40 > "$OUT/lsx-logcat.txt"
echo "---- the conductor (Linux, rc=$rc)"
cat "$OUT/lsx-conductor.log"
echo "---- the far device (the tablet, rc=${trc:-none})"
cat "$OUT/lsx-tablet.log" 2>/dev/null
[ -s "$OUT/lsx-logcat.txt" ] && { echo "---- logcat"; cat "$OUT/lsx-logcat.txt"; }
summary=$(grep -E '^[0-9]+ failure\(s\)' "$OUT/lsx-conductor.log" | tail -1)
pass=$(grep -c '^PASS' "$OUT/lsx-conductor.log")
fail=$(grep -c '^FAIL' "$OUT/lsx-conductor.log")
echo "lsx rc=$rc pass=$pass fail=$fail time=$(( $(date +%s) - t0 ))s ${summary:-(no summary line)}"
if [ "$rc" = 0 ] && [ "$fail" = 0 ] && [ "$summary" = "0 failure(s)" ] && [ "$trc" = 0 ]; then
  echo "lsx: passed"; exit 0
fi
echo "lsx: failed (conductor rc=$rc, tablet rc=${trc:-none})"; exit 1
