#!/usr/bin/env bash
# The release's start check of its own signed APK (Android 0.106.0, item 351): the published, signed arm64 APK, installed and started
# on an emulated Android 16 tablet (Google APIs, x86_64) through Google's ARM translation (libndk_translation), as a writer's tablet
# installs and starts it. Run by .github/workflows/release-android.yml (job "start-apk") before it publishes; the tests' own apps are
# x86_64 builds, so this is the only start of the APK that is published.
#
#   packaging/android/android-release-start.sh <signed apk> <results dir>
#
# Passes when the app installs, its process lives and its activity is in front 60 and 120 seconds after the start (with two presses of
# Return between, which close the first start's page), and Android's log has no crash of the app (FATAL EXCEPTION, Fatal signal,
# UnsatisfiedLinkError). Writes start-summary.txt (its last line "start check: passed" or "start check: failed: ...") and pictures.
set -u
APK=${1:?signed apk}
OUT=${2:?results dir}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SUM="$OUT/start-summary.txt"; : > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
fail() { say "start check: failed: $*"; exit 1; }
[ -f "$APK" ] || fail "no APK ($APK)"
SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
SDKM=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager 2>/dev/null | sort -V | tail -1)
[ -x "$SDKM" ] || fail "no sdkmanager in $SDK/cmdline-tools"
AVDM=$(dirname "$SDKM")/avdmanager
ADB="$SDK/platform-tools/adb"
IMAGE='system-images;android-36;google_apis;x86_64'
PKG=io.github.shelin_boop.quillbinder.app
export ANDROID_AVD_HOME="$HOME/.android/avd"; mkdir -p "$ANDROID_AVD_HOME"
say "APK: $(basename "$APK") $(stat -c %s "$APK") bytes; library folders: $(unzip -l "$APK" | grep -oE ' lib/[^/]+/' | sort -u | tr -d ' ' | tr '\n' ' ')"
yes 2>/dev/null | "$SDKM" --licenses > /dev/null 2>&1
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules > /dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
yes 2>/dev/null | "$SDKM" --install emulator platform-tools "$IMAGE" > "$OUT/start-sdk.log" 2>&1 || fail "the image $IMAGE could not be installed"
echo no | "$AVDM" create avd --force -n qbrelease -k "$IMAGE" >> "$OUT/start-sdk.log" 2>&1
CFG="$ANDROID_AVD_HOME/qbrelease.avd/config.ini"
[ -f "$CFG" ] || fail "no virtual device"
sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$CFG"
printf 'hw.lcd.width=1920\nhw.lcd.height=1200\nhw.lcd.density=240\nhw.initialOrientation=landscape\nhw.keyboard=yes\nhw.ramSize=4096\ndisk.dataPartition.size=6G\nhw.gpu.enabled=yes\nhw.gpu.mode=swiftshader_indirect\nshowDeviceFrame=no\n' >> "$CFG"
"$ADB" start-server > /dev/null 2>&1
"$SDK/emulator/emulator" -avd qbrelease -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -no-metrics \
  > "$OUT/start-emulator.log" 2>&1 &
EMU=$!
ok=0
for _ in $(seq 1 150); do
  [ "$("$ADB" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && { ok=1; break; }
  kill -0 $EMU 2>/dev/null || break
  sleep 4
done
[ $ok = 1 ] || fail "the emulated tablet did not start"
sleep 10
on() { "$ADB" shell "$@" 2>&1 | tr -d '\r'; }
on input keyevent 82 > /dev/null
say "tablet: Android $(on getprop ro.build.version.release) (API $(on getprop ro.build.version.sdk)), ABIs $(on getprop ro.product.cpu.abilist), native bridge '$(on getprop ro.dalvik.vm.native.bridge)'"
"$ADB" install -r "$APK" > "$OUT/start-install.txt" 2>&1
say "install: $(tail -1 "$OUT/start-install.txt" | tr -d '\r')"
grep -q Success "$OUT/start-install.txt" || { "$ADB" emu kill > /dev/null 2>&1; fail "the APK did not install"; }
on appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null
"$ADB" logcat -c
on monkey -p "$PKG" -c android.intent.category.LAUNCHER 1 > /dev/null
bad=""
for k in 1 2 3 4; do
  sleep 30
  p=$(on pidof "$PKG")
  front=$(on dumpsys activity activities | grep -m1 -E 'topResumedActivity' | sed 's/^ *//' | cut -c1-140)
  say "after $((k * 30)) s: process '${p}'; in front: $front"
  "$ADB" exec-out screencap -p > "$OUT/start-$k.png" 2>/dev/null
  if [ $k = 2 ] || [ $k = 4 ]; then
    [ -n "$p" ] || bad="$bad no process after $((k * 30)) s;"
    case "$front" in *"$PKG/"*) ;; *) bad="$bad not in front after $((k * 30)) s;" ;; esac
  fi
  [ $k = 2 ] && { on input keyevent 66; sleep 6; on input keyevent 66; }
done
on logcat -d > /tmp/start-logcat.txt
grep -E "FATAL EXCEPTION|Fatal signal|UnsatisfiedLinkError|Abort message|AndroidRuntime|$PKG" /tmp/start-logcat.txt | tail -200 > "$OUT/start-logcat.txt"
crashes=$(grep -cE "FATAL EXCEPTION|Fatal signal|UnsatisfiedLinkError" /tmp/start-logcat.txt)
say "crash marks in Android's log: $crashes"
[ "$crashes" -eq 0 ] || bad="$bad $crashes crash mark(s) in Android's log;"
"$ADB" emu kill > /dev/null 2>&1
sleep 3; kill $EMU 2>/dev/null
[ -z "$bad" ] || fail "$bad"
say "start check: passed"
exit 0
