#!/usr/bin/env bash
# ONNX Runtime for Android (Android 0.100.0): Microsoft's own build from its AAR on Maven Central
# (com.microsoft.onnxruntime:onnxruntime-android), the version and the AAR's SHA-256 that tools/get-onnxruntime.sh pins
# for Linux (read from there, so that the two cannot drift apart). The library is taken unchanged; the program opens it
# with dlopen (OrtGetApiBase), as on Linux and Windows: the engine packages "Handwriting Engine" and "Kokoro Engine"
# carry it (packaging/android/android-engines.sh).
#
#   packaging/android/android-onnxruntime.sh <abi: arm64-v8a | x86_64> <prefix>
#
# Result: <prefix>/lib/libonnxruntime.so, <prefix>/include (the C headers of the AAR), <prefix>/licenses,
# <prefix>/version.txt.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
ABI=${1:?abi}
PREFIX=${2:?prefix}
case "$ABI" in arm64-v8a | x86_64) ;; *) echo "android-onnxruntime.sh: unknown ABI $ABI" >&2; exit 2 ;; esac
eval "$(grep -E '^(VERSION|SHA256_AAR)=' "$ROOT/tools/get-onnxruntime.sh")"
[ -n "${VERSION:-}" ] && [ -n "${SHA256_AAR:-}" ] || { echo "android-onnxruntime.sh: tools/get-onnxruntime.sh pins no AAR" >&2; exit 2; }
MAVEN=${QB_MAVEN_URL:-https://repo1.maven.org/maven2}
STAMP="onnxruntime-android $VERSION $SHA256_AAR $ABI"
if [ "$(cat "$PREFIX/version.txt" 2>/dev/null)" = "$STAMP" ] && [ -f "$PREFIX/lib/libonnxruntime.so" ]; then
  echo "ONNX Runtime for $ABI is there: $PREFIX"
  exit 0
fi
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
AAR=$WORK/onnxruntime-android-$VERSION.aar
# (Android 0.100.0) Maven Central answers a busy runner with 429 for minutes at a time (the release's trial build of
# 2026-12-05 lost its two ONNX engines that way): four tries, a longer pause before each
for wait in 0 60 120 240; do
  sleep "$wait"
  curl -fsSL --retry 5 -o "$AAR" "$MAVEN/com/microsoft/onnxruntime/onnxruntime-android/$VERSION/onnxruntime-android-$VERSION.aar" && break
  echo "android-onnxruntime.sh: the download failed; again in a while" >&2
done
[ -s "$AAR" ] || { echo "android-onnxruntime.sh: the AAR could not be downloaded" >&2; exit 2; }
GOT=$(sha256sum "$AAR" | cut -d' ' -f1)
[ "$GOT" = "$SHA256_AAR" ] || { echo "android-onnxruntime.sh: the AAR has the SHA-256 $GOT, not the pinned $SHA256_AAR" >&2; exit 3; }
mkdir -p "$WORK/x"
unzip -q "$AAR" -d "$WORK/x"
[ -f "$WORK/x/jni/$ABI/libonnxruntime.so" ] || { echo "android-onnxruntime.sh: the AAR has no jni/$ABI/libonnxruntime.so" >&2; exit 3; }
rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/include" "$PREFIX/licenses"
cp "$WORK/x/jni/$ABI/libonnxruntime.so" "$PREFIX/lib/"
cp "$WORK/x"/headers/*.h "$PREFIX/include/" 2>/dev/null || true
for f in $(cd "$WORK/x" && find . -maxdepth 2 \( -iname 'LICENSE*' -o -iname 'ThirdPartyNotices*' -o -iname 'NOTICE*' \) -type f); do
  cp "$WORK/x/$f" "$PREFIX/licenses/onnxruntime-$(basename "$f")"
done
if [ -z "$(ls "$PREFIX/licenses")" ]; then
  # (an AAR without its license file: the MIT text of the POM's license, as tools/get-onnxruntime.sh does)
  cp "$ROOT"/build/onnxruntime/licenses/* "$PREFIX/licenses/" 2>/dev/null || echo "MIT License (ONNX Runtime, Microsoft Corporation): https://github.com/microsoft/onnxruntime/blob/main/LICENSE" > "$PREFIX/licenses/onnxruntime-LICENSE.txt"
fi
echo "$VERSION" > "$PREFIX/onnxruntime-version.txt"
echo "$STAMP" > "$PREFIX/version.txt"
echo "ONNX Runtime $VERSION for $ABI: $(stat -c %s "$PREFIX/lib/libonnxruntime.so") bytes, from the AAR ($GOT)"
