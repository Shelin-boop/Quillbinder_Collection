#!/usr/bin/env bash
# A probe of the Android phase (0.106.0 rc2), not part of a release (.github/workflows/android-probe.yml).
#   android-probe.sh images <results dir>          the emulator, the images, Android 16 and 17, two tablets on one network
#   android-probe.sh arm <results dir> <arm64 apk>  the arm64 APK on an Android 16 image through the ARM translation
set -u
MODE=${1:?mode}; OUT=${2:-results}; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
SUM="$OUT/probe-$MODE.txt"; : > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/usr/local/lib/android/sdk}}
SDKM=$(ls "$SDK"/cmdline-tools/*/bin/sdkmanager | sort -V | tail -1)
AVDM=$(dirname "$SDKM")/avdmanager
ADB="$SDK/platform-tools/adb"
export ANDROID_AVD_HOME="$HOME/.android/avd"; mkdir -p "$ANDROID_AVD_HOME"
PKG=io.github.shelin_boop.quillbinder.trial
yes 2>/dev/null | "$SDKM" --licenses > /dev/null 2>&1
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules > /dev/null
sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm
yes 2>/dev/null | "$SDKM" --install emulator platform-tools >> "$OUT/probe-sdk.log" 2>&1
"$ADB" start-server > /dev/null 2>&1

boot() { # <avd> <image> <port> [ram MB]
  local n=$1 img=$2 port=$3 ram=${4:-4096} s ok=0
  yes 2>/dev/null | "$SDKM" --install "$img" >> "$OUT/probe-sdk.log" 2>&1 || { say "$n: image $img could not be installed"; return 1; }
  echo no | "$AVDM" create avd --force -n "$n" -k "$img" >> "$OUT/probe-sdk.log" 2>&1
  local cfg="$ANDROID_AVD_HOME/$n.avd/config.ini"
  [ -f "$cfg" ] || { say "$n: no virtual device for $img"; return 1; }
  sed -i -E '/^(hw\.lcd\.(width|height|density)|hw\.initialOrientation|hw\.keyboard|hw\.ramSize|disk\.dataPartition\.size|hw\.gpu\.(enabled|mode)|showDeviceFrame)[ ]*=/d' "$cfg"
  printf 'hw.lcd.width=1472\nhw.lcd.height=920\nhw.lcd.density=160\nhw.initialOrientation=landscape\nhw.keyboard=yes\nhw.ramSize=%s\ndisk.dataPartition.size=4G\nhw.gpu.enabled=yes\nhw.gpu.mode=swiftshader_indirect\nshowDeviceFrame=no\n' "$ram" >> "$cfg"
  s=$(date +%s)
  "$SDK/emulator/emulator" -avd "$n" -port "$port" -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect \
    -no-metrics > "$OUT/probe-emu-$n.log" 2>&1 &
  for _ in $(seq 1 150); do
    [ "$("$ADB" -s "emulator-$port" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && { ok=1; break; }
    sleep 4
  done
  say "$n ($img): booted=$ok in $(( $(date +%s) - s )) s"
  [ $ok = 1 ] || { tail -15 "$OUT/probe-emu-$n.log" >> "$SUM"; return 1; }
  sleep 8
  "$ADB" -s "emulator-$port" shell input keyevent 82 > /dev/null 2>&1
  return 0
}
on() { local p=$1; shift; "$ADB" -s "emulator-$p" shell "$@" 2>&1 | tr -d '\r'; }
facts() { # <port> <name>
  local p=$1 n=$2
  say "$n: Android $(on "$p" getprop ro.build.version.release) (API $(on "$p" getprop ro.build.version.sdk)), ABIs $(on "$p" getprop ro.product.cpu.abilist), native bridge '$(on "$p" getprop ro.dalvik.vm.native.bridge)'"
  say "$n: $(on "$p" grep MemTotal /proc/meminfo | tr -s ' '), heapgrowthlimit $(on "$p" getprop dalvik.vm.heapgrowthlimit), heapsize $(on "$p" getprop dalvik.vm.heapsize), $(on "$p" wm size | tr '\n' ' '), $(on "$p" wm density | tr '\n' ' ')"
  on "$p" getprop > "$OUT/probe-getprop-$n.txt"
  on "$p" dumpsys activity settings > "$OUT/probe-am-settings-$n.txt"
  on "$p" "dumpsys activity | grep -i -E 'limit|memory|rss' | head -60" > "$OUT/probe-am-memory-$n.txt"
  on "$p" "dumpsys window | grep -i -E 'InsetsSource|statusBar|navigationBar|mStable' | head -40" > "$OUT/probe-insets-$n.txt"
}

if [ "$MODE" = pair ]; then
  # (probe 3) two Android 16 tablets on the emulator's shared Wi-Fi: their addresses, and whether one reaches the other by TCP
  say "emulator: $("$SDK/emulator/emulator" -version 2>/dev/null | head -1)"
  img36='system-images;android-36;google_apis;x86_64'
  boot ta "$img36" 5554 3072 || exit 0
  boot tb "$img36" 5556 3072 || exit 0
  sleep 45
  ipof() { on "$1" ip -4 addr show wlan0 | grep -oE 'inet [0-9.]+' | head -1 | cut -d' ' -f2; }
  for p in 5554 5556; do
    say "$p: wlan0 $(ipof $p); eth0 $(on $p ip -4 addr show eth0 | grep -oE 'inet [0-9./]+' | head -1); route $(on $p ip route | tr '\n' ';' | cut -c1-200)"
    say "$p: wifi $(on $p cmd wifi status 2>/dev/null | head -3 | tr '\n' ' ' | cut -c1-200)"
  done
  a=$(ipof 5554); b=$(ipof 5556)
  for dir in "5554 5556 $b" "5556 5554 $a"; do
    set -- $dir
    on "$2" "rm -f /data/local/tmp/got.txt; (nc -l -p 47700 > /data/local/tmp/got.txt 2>&1 &)" > /dev/null
    sleep 2
    r=$(on "$1" "echo hello-from-$1 | nc -w 5 $3 47700; echo rc=\$?")
    sleep 2
    say "TCP $1 -> $2 ($3:47700): sender '$r', received '$(on "$2" cat /data/local/tmp/got.txt)'"
    say "ping $1 -> $3: $(on "$1" ping -c 2 -W 2 "$3" | tail -2 | tr '\n' ' ')"
  done
  # through the host: B's port forwarded to the build machine, A connects to the machine (10.0.2.2)
  "$ADB" -s emulator-5556 forward tcp:47711 tcp:47700 > /dev/null 2>&1
  on 5556 "rm -f /data/local/tmp/got.txt; (nc -l -p 47700 > /data/local/tmp/got.txt 2>&1 &)" > /dev/null
  sleep 2
  r=$(on 5554 "echo via-host | nc -w 5 10.0.2.2 47711; echo rc=\$?")
  sleep 2
  say "TCP A -> host 10.0.2.2:47711 -> B:47700: sender '$r', received '$(on 5556 cat /data/local/tmp/got.txt)'"
  "$ADB" -s emulator-5554 emu kill > /dev/null 2>&1; "$ADB" -s emulator-5556 emu kill > /dev/null 2>&1
  exit 0
fi

if [ "$MODE" = images ]; then
  say "emulator: $("$SDK/emulator/emulator" -version 2>/dev/null | head -1)"
  "$SDKM" --list 2>/dev/null | grep -E 'system-images;android-[0-9.]+;(default|google_apis|google_apis_playstore);x86_64' \
    | awk '{print $1}' | sort -u > "$OUT/probe-images.txt"
  say "x86_64 images: $(sed 's/system-images;//; s/;x86_64//' "$OUT/probe-images.txt" | tr '\n' ' ')"
  img37=$(grep -E 'android-37[^;]*;google_apis;x86_64' "$OUT/probe-images.txt" | sort -V | tail -1)
  img36='system-images;android-36;google_apis;x86_64'
  if [ -n "$img37" ] && boot t37 "$img37" 5560 4096; then
    facts 5560 t37
    "$ADB" -s emulator-5560 emu kill > /dev/null 2>&1; sleep 5
  else
    say "Android 17: no google_apis image or it did not boot"
  fi
  boot t36a "$img36" 5554 3072 || exit 0
  boot t36b "$img36" 5556 3072 || exit 0
  facts 5554 t36a
  ipof() { on "$1" ip -4 addr show wlan0 | grep -oE 'inet [0-9.]+' | head -1 | cut -d' ' -f2; }
  A=$(ipof 5554); B=$(ipof 5556)
  say "wlan0: tablet A ${A:-none}, tablet B ${B:-none}"
  on 5554 cmd wifi status 2>/dev/null | head -6 > "$OUT/probe-wifi-a.txt"
  say "A's Wi-Fi: $(head -3 "$OUT/probe-wifi-a.txt" | tr '\n' ' ' | cut -c1-200)"
  say "ping A to B: $(on 5554 ping -c 3 -W 2 "$B" | tail -2 | tr '\n' ' ')"
  say "ping B to A: $(on 5556 ping -c 3 -W 2 "$A" | tail -2 | tr '\n' ' ')"
  say "A to the internet: $(on 5554 ping -c 2 -W 3 quillbinder.net | tail -2 | tr '\n' ' ')"
  CC=$(ls "$SDK"/ndk/*/toolchains/llvm/prebuilt/linux-x86_64/bin/clang 2>/dev/null | sort -V | tail -1)
  cat > /tmp/mcast.c <<'C'
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
static struct in_addr ifaddr(const char *name) {
  struct ifaddrs *a, *p; struct in_addr r; r.s_addr = INADDR_ANY;
  if (getifaddrs(&a) == 0) {
    for (p = a; p; p = p->ifa_next)
      if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET && !strcmp(p->ifa_name, name)) { r = ((struct sockaddr_in *)p->ifa_addr)->sin_addr; break; }
    freeifaddrs(a);
  }
  return r;
}
int main(int c, char **v) {
  if (c < 4) { fprintf(stderr, "mcast send|recv <port> <count|seconds>\n"); return 2; }
  int port = atoi(v[2]), n = atoi(v[3]), one = 1;
  struct in_addr ia = ifaddr("wlan0");
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in g; memset(&g, 0, sizeof g); g.sin_family = AF_INET; g.sin_port = htons(port); inet_aton("224.0.0.251", &g.sin_addr);
  if (!strcmp(v[1], "send")) {
    unsigned char ttl = 255;
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &ia, sizeof ia);
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, 1);
    for (int i = 0; i < n; i++) { char b[64]; snprintf(b, sizeof b, "qb-probe %d", i); printf("sent %d rc=%zd\n", i, sendto(s, b, strlen(b), 0, (struct sockaddr *)&g, sizeof g)); fflush(stdout); sleep(1); }
    return 0;
  }
  struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(s, (struct sockaddr *)&a, sizeof a)) { perror("bind"); return 1; }
  struct ip_mreq m; m.imr_multiaddr = g.sin_addr; m.imr_interface = ia;
  if (setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m)) perror("join");
  struct timeval tv = {1, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  time_t end = time(0) + n; int got = 0;
  while (time(0) < end) {
    char b[600]; struct sockaddr_in f; socklen_t fl = sizeof f;
    ssize_t r = recvfrom(s, b, sizeof b - 1, 0, (struct sockaddr *)&f, &fl);
    if (r > 0) { b[r] = 0; if (!strncmp(b, "qb-probe", 8)) { printf("got '%s' from %s\n", b, inet_ntoa(f.sin_addr)); got++; } }
  }
  printf("received %d\n", got);
  return 0;
}
C
  if [ -n "$CC" ] && "$CC" --target=x86_64-linux-android28 -O2 -o /tmp/mcast /tmp/mcast.c 2> "$OUT/probe-mcast-cc.txt"; then
    for p in 5554 5556; do "$ADB" -s "emulator-$p" push /tmp/mcast /data/local/tmp/mcast > /dev/null 2>&1; on "$p" chmod 755 /data/local/tmp/mcast; done
    for port in 5353 45353; do
      "$ADB" -s emulator-5556 shell /data/local/tmp/mcast recv "$port" 14 > "$OUT/probe-mcast-$port.txt" 2>&1 &
      bg=$!
      sleep 3
      on 5554 /data/local/tmp/mcast send "$port" 6 > /dev/null
      wait $bg
      say "multicast 224.0.0.251:$port from A to B: $(tr -d '\r' < "$OUT/probe-mcast-$port.txt" | tail -1)"
    done
  else
    say "multicast: the test program was not built ($CC)"
  fi
  "$ADB" -s emulator-5554 emu kill > /dev/null 2>&1; "$ADB" -s emulator-5556 emu kill > /dev/null 2>&1
  exit 0
fi

if [ "$MODE" = kbd2 ]; then
  # (probe 5) the AT keyboard's layout when Android's language is German, and keys written into its device node
  boot tkbd 'system-images;android-36;default;x86_64' 5580 3072 || exit 0
  "$ADB" -s emulator-5580 root > /dev/null 2>&1; sleep 4; "$ADB" -s emulator-5580 wait-for-device
  say "before: $(on 5580 dumpsys input | grep -iE 'KeyboardLayoutInfo|KeyCharacterMapFile' | sort | uniq -c | tr -s ' ' | tr '\n' ';')"
  on 5580 getevent -pl /dev/input/event1 > "$OUT/probe-kbd2-event1.txt" 2>&1
  say "event1: $(head -3 "$OUT/probe-kbd2-event1.txt" | tr '\n' ' ')"
  on 5580 setprop persist.sys.locale de-DE
  on 5580 settings put system system_locales de-DE
  on 5580 stop; sleep 3; on 5580 start
  ok=0; for _ in $(seq 1 60); do [ "$(on 5580 getprop sys.boot_completed)" = 1 ] && { ok=1; break; }; sleep 3; done
  sleep 15
  say "after German (restarted: $ok): locale $(on 5580 getprop persist.sys.locale); $(on 5580 dumpsys input | grep -iE 'KeyboardLayoutInfo|KeyCharacterMapFile|layout' | sort | uniq -c | tr -s ' ' | tr '\n' ';' | cut -c1-900)"
  say "IME: $(on 5580 settings get secure default_input_method); subtypes: $(on 5580 ime list -a 2>/dev/null | grep -iE 'mId|Subtype|locale|languageTag' | head -12 | tr -s ' ' | tr '\n' ';' | cut -c1-600)"
  # a key written into the AT keyboard's node: does Android read it, and as what?
  on 5580 input keyevent 82 > /dev/null
  ( timeout 10 "$ADB" -s emulator-5580 shell getevent -l /dev/input/event1 > "$OUT/probe-kbd2-getevent.txt" 2>&1 & )
  sleep 2
  on 5580 'sendevent /dev/input/event1 1 21 1; sendevent /dev/input/event1 0 0 0; sendevent /dev/input/event1 1 21 0; sendevent /dev/input/event1 0 0 0'
  sleep 8
  say "getevent after sendevent: $(grep -E 'KEY_' "$OUT/probe-kbd2-getevent.txt" | head -4 | tr -s ' ' | tr '\n' ';')"
  on 5580 logcat -d | grep -iE 'KeyboardLayout|keyboard layout|InputReader|KeyCharacterMap' | tail -20 > "$OUT/probe-kbd2-logcat.txt"
  say "logcat: $(tail -8 "$OUT/probe-kbd2-logcat.txt" | cut -c1-160 | tr '\n' ';')"
  say "InputDevices: $(on 5580 pm path com.android.inputdevices)"
  "$ADB" -s emulator-5580 pull "$(on 5580 pm path com.android.inputdevices | head -1 | cut -d: -f2)" /tmp/InputDevices.apk > /dev/null 2>&1
  say "layout files in it: $(unzip -l /tmp/InputDevices.apk 2>/dev/null | grep -iE 'german|res/raw' | head -6 | tr -s ' ' | tr '\n' ';' | cut -c1-500)"
  "$ADB" -s emulator-5580 emu kill > /dev/null 2>&1
  exit 0
fi
if [ "$MODE" = kbd ]; then
  # (probe 4) what Android 16's emulated tablet offers for a physical keyboard's layout and for windows of any size
  boot tkbd 'system-images;android-36;default;x86_64' 5580 3072 || exit 0
  "$ADB" -s emulator-5580 root > /dev/null 2>&1; sleep 4; "$ADB" -s emulator-5580 wait-for-device
  say "keyboard properties: $(on 5580 getprop | grep -iE 'keyboard|kbd|layout|qemu.*key' | tr '\n' ' ' | cut -c1-900)"
  on 5580 dumpsys input > "$OUT/probe-kbd-input.txt"
  say "input devices with keys: $(grep -E '^ *[0-9]+: ' "$OUT/probe-kbd-input.txt" | head -20 | tr '\n' ';' | cut -c1-900)"
  say "layout lines: $(grep -iE 'KeyboardLayout|keyboard layout|KeyCharacterMapFile|Layout' "$OUT/probe-kbd-input.txt" | sort -u | head -30 | tr '\n' ';' | cut -c1-1500)"
  on 5580 cmd input help > "$OUT/probe-kbd-cmd-input.txt" 2>&1
  say "cmd input: $(grep -iE 'layout|keyboard' "$OUT/probe-kbd-cmd-input.txt" | tr '\n' ';' | cut -c1-900)"
  on 5580 ls /data/system/ | grep -i input > "$OUT/probe-kbd-data.txt"
  say "input state file: $(on 5580 ls -l /data/system/input-manager-state.xml); $(on 5580 cat /data/system/input-manager-state.xml | head -c 800 | tr '\n' ' ')"
  say "layouts: $(on 5580 cmd package query-receivers --brief -a android.hardware.input.action.QUERY_KEYBOARD_LAYOUTS | tr '\n' ' ' | cut -c1-400)"
  say "settings with keyboard: $(on 5580 settings list secure | grep -iE 'keyboard|layout' | tr '\n' ';' | cut -c1-600); system: $(on 5580 settings list system | grep -iE 'keyboard|layout' | tr '\n' ';' | cut -c1-300)"
  # the emulator's own keyboard from its console: does a key reach Android (getevent)?
  ( timeout 8 "$ADB" -s emulator-5580 shell getevent -l > "$OUT/probe-kbd-getevent.txt" 2>&1 & )
  sleep 2
  TOKEN=$(cat ~/.emulator_console_auth_token 2>/dev/null)
  { echo "auth $TOKEN"; sleep 1; echo "event send EV_KEY:KEY_Y:1 EV_KEY:KEY_Y:0"; sleep 1; echo "event send EV_KEY:KEY_SEMICOLON:1 EV_KEY:KEY_SEMICOLON:0"; sleep 1; echo quit; } \
    | timeout 10 nc localhost 5580 > "$OUT/probe-kbd-console.txt" 2>&1
  sleep 7
  say "console: $(tr -d '\r' < "$OUT/probe-kbd-console.txt" | tr '\n' ';' | cut -c1-300)"
  say "getevent: $(grep -E 'KEY_' "$OUT/probe-kbd-getevent.txt" | head -8 | tr -s ' ' | tr '\n' ';')"
  # free windows: the commands the shell has
  on 5580 cmd activity help > "$OUT/probe-kbd-am.txt" 2>&1
  say "am task: $(grep -iE '^ *task (resize|lock)|windowingMode|resizeable' "$OUT/probe-kbd-am.txt" | head -8 | tr -s ' ' | tr '\n' ';' | cut -c1-600)"
  say "freeform: $(on 5580 settings get global enable_freeform_support) $(on 5580 pm has-feature android.software.freeform_window_management && echo has-feature)"
  "$ADB" -s emulator-5580 emu kill > /dev/null 2>&1
  exit 0
fi
if [ "$MODE" = arm ]; then
  APK=${3:-}
  [ -f "$APK" ] || { say "arm: no arm64 APK"; exit 0; }
  say "arm64 APK: $(basename "$APK"), library folders: $(unzip -l "$APK" | grep -oE ' lib/[^/]+/' | sort -u | tr -d ' ' | tr '\n' ' ')"
  boot tarm 'system-images;android-36;google_apis;x86_64' 5570 4096 || exit 0
  facts 5570 tarm
  "$ADB" -s emulator-5570 install -r "$APK" > "$OUT/probe-arm-install.txt" 2>&1
  say "install: $(tail -1 "$OUT/probe-arm-install.txt" | tr -d '\r')"
  on 5570 appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow > /dev/null
  "$ADB" -s emulator-5570 logcat -c
  s=$(date +%s)
  on 5570 monkey -p "$PKG" -c android.intent.category.LAUNCHER 1 > /dev/null
  for k in 1 2 3 4; do
    sleep 30
    say "after $((k * 30)) s: process '$(on 5570 pidof "$PKG")'; in front: $(on 5570 dumpsys activity activities | grep -m1 -E 'topResumedActivity' | sed 's/^ *//' | cut -c1-120)"
    "$ADB" -s emulator-5570 exec-out screencap -p > "$OUT/probe-arm-$k.png" 2>/dev/null
    [ $k = 2 ] && { on 5570 input keyevent 66; sleep 6; on 5570 input keyevent 66; }
  done
  on 5570 logcat -d > /tmp/arm-logcat.txt
  grep -i -E 'native.?bridge|ndk_translation|libndk|houdini|FATAL|Fatal signal|AndroidRuntime|Abort message|dlopen|UnsatisfiedLink|quillbinder' /tmp/arm-logcat.txt | tail -150 > "$OUT/probe-arm-logcat.txt"
  tail -c 1500000 /tmp/arm-logcat.txt > "$OUT/probe-arm-logcat-all.txt"
  say "crash marks: $(grep -cE 'FATAL EXCEPTION|Fatal signal' /tmp/arm-logcat.txt); log lines $(wc -l < /tmp/arm-logcat.txt)"
  "$ADB" -s emulator-5570 emu kill > /dev/null 2>&1
  exit 0
fi
say "unknown mode $MODE"
