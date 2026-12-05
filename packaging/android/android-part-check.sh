#!/usr/bin/env bash
# (Android 0.100.0, audit ANDROIDPKG-7) the checks of a part's libraries before it is packed (android-speech.sh,
# android-media.sh), as android-engines.sh checks the engines': the processor of the ABI, segments of 16 KB or more
# (the parts are loaded from the app's own folder, where the APK's zipalign check does not reach), and every library
# a part needs is Android's, Qt's or the program's (inside the APK) or the part's own.
#   packaging/android/android-part-check.sh <abi> <payload folder> <ndk>
set -uo pipefail
ABI=${1:?abi}
P=${2:?payload}
LLVM="${3:?ndk}/toolchains/llvm/prebuilt/linux-x86_64/bin"
want=$([ "$ABI" = arm64-v8a ] && echo AArch64 || echo X86-64)
bad=0
n=0
while IFS= read -r so; do
  n=$((n + 1))
  m=$("$LLVM/llvm-readelf" -h "$so" | sed -n 's/^ *Machine: *//p')
  a=$("$LLVM/llvm-readelf" -lW "$so" | awk '$1 == "LOAD" { print $NF }' | sort -u | tr '\n' ' ')
  needs=$("$LLVM/llvm-readelf" -dW "$so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')
  echo "  $(basename "$so"): $m, LOAD $a, needs $needs"
  case "$m" in *"$want"*) ;; *) echo "  FAIL: $(basename "$so") is not for $ABI"; bad=1 ;; esac
  [ -n "$a" ] || { echo "  FAIL: $(basename "$so") has no LOAD segment"; bad=1; }
  for x in $a; do [ $((x)) -lt $((0x4000)) ] && { echo "  FAIL: $(basename "$so") has segments under 16 KB ($x)"; bad=1; break; }; done
  for d in $needs; do
    case "$d" in
      # (Android's own libraries of the NDK's stable interface, which every tablet has)
      libc.so | libm.so | libdl.so | liblog.so | libandroid.so | libc++_shared.so | libaaudio.so | libOpenSLES.so | libz.so) ;;
      libEGL.so | libGLESv1_CM.so | libGLESv2.so | libGLESv3.so | libvulkan.so | libjnigraphics.so | libmediandk.so) ;;
      libOpenMAXAL.so | libcamera2ndk.so | libnativewindow.so | libsync.so | libbinder_ndk.so | libicu.so) ;;
      libQt6*_"$ABI".so | libquillbinder_"$ABI".so | libav*.so | libsw*.so) ;;
      *) [ -n "$(find "$P" -name "$d" | head -1)" ] || { echo "  FAIL: $(basename "$so") needs $d, which neither the APK nor the part has"; bad=1; } ;;
    esac
  done
done < <(find "$P" -name '*.so' | sort)
[ $n -gt 0 ] || { echo "  FAIL: no library in the part"; bad=1; }
exit $bad
