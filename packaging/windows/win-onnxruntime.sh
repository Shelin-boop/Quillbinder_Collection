#!/usr/bin/env bash
# ONNX Runtime for Windows (Windows 0.100.0): the counterpart of tools/get-onnxruntime.sh, from the same pinned Maven
# Central files (version and SHA-256 read from that script): onnxruntime.dll is ai/onnxruntime/native/win-x64/ of the JAR
# (Microsoft's own build, unchanged), the C headers come from the AAR. The program loads it by its full path
# (LoadLibrary, OrtGetApiBase) as Linux uses dlopen.
#
#   packaging/windows/win-onnxruntime.sh <prefix>
#
# Needs curl and 7z. Result: <prefix>/bin/onnxruntime.dll, <prefix>/include, <prefix>/licenses, README.txt, version.txt.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PREFIX=$1
L="$ROOT/tools/get-onnxruntime.sh"
pin() { sed -n "s/^$1=\"\{0,1\}\([^\"]*\)\"\{0,1\}$/\1/p" "$L" | head -1; }
VERSION=$(pin VERSION); SHA256_JAR=$(pin SHA256_JAR); SHA256_AAR=$(pin SHA256_AAR)
for v in VERSION SHA256_JAR SHA256_AAR; do [ -n "${!v}" ] || { echo "win-onnxruntime: $v not found in tools/get-onnxruntime.sh" >&2; exit 1; }; done
MAVEN=https://repo1.maven.org/maven2/com/microsoft/onnxruntime
JAR=onnxruntime-$VERSION.jar
AAR=onnxruntime-android-$VERSION.aar
WORK=$(mktemp -d)
cd "$WORK"
curl -fsSL --retry 3 -o "$JAR" "$MAVEN/onnxruntime/$VERSION/$JAR"
curl -fsSL --retry 3 -o "$AAR" "$MAVEN/onnxruntime-android/$VERSION/$AAR"
echo "$SHA256_JAR  $JAR" | sha256sum -c --quiet || { echo "win-onnxruntime: $JAR does not match its pin" >&2; exit 1; }
echo "$SHA256_AAR  $AAR" | sha256sum -c --quiet || { echo "win-onnxruntime: $AAR does not match its pin" >&2; exit 1; }
mkdir jar aar
7z x -y -ojar "$JAR" > /dev/null
7z x -y -oaar "$AAR" > /dev/null
DLL=$(find jar -path '*win-x64/onnxruntime.dll' | head -1)
HDR=$(find aar -name onnxruntime_c_api.h | head -1)
[ -n "$DLL" ] || { echo "win-onnxruntime: the JAR has no win-x64/onnxruntime.dll" >&2; exit 1; }
[ -n "$HDR" ] || { echo "win-onnxruntime: the AAR has no onnxruntime_c_api.h" >&2; exit 1; }
rm -rf "$PREFIX"
mkdir -p "$PREFIX/bin" "$PREFIX/include" "$PREFIX/licenses"
cp "$DLL" "$PREFIX/bin/onnxruntime.dll"
cp "$(dirname "$HDR")"/*.h "$PREFIX/include/"
found=0
for z in jar aar; do
    while IFS= read -r f; do
        cp "$f" "$PREFIX/licenses/$(basename "$f")-onnxruntime-$z"; found=1
    done < <(find "$z" -type f \( -name 'LICENSE*' -o -name 'ThirdPartyNotices*' -o -name 'NOTICE*' -o -name 'Privacy*' \))
done
[ "$found" = 1 ] || cp "$ROOT/addons/handwriting-engine/payload/engine/licenses/LICENSE-onnxruntime.txt" "$PREFIX/licenses/"
cat > "$PREFIX/README.txt" <<README
ONNX Runtime $VERSION for Windows x64, unchanged, from Maven Central:
  com.microsoft.onnxruntime:onnxruntime:$VERSION         ($JAR, SHA-256 $SHA256_JAR)
      bin/onnxruntime.dll is ${DLL#jar/} of this JAR
  com.microsoft.onnxruntime:onnxruntime-android:$VERSION ($AAR, SHA-256 $SHA256_AAR)
      include/ is the folder of onnxruntime_c_api.h of this AAR (the C headers)
License: MIT (Microsoft). Fetched by packaging/windows/win-onnxruntime.sh of Quillbinder.
README
echo "onnxruntime $VERSION windows-x64" > "$PREFIX/version.txt"
rm -rf "$WORK"
echo "ONNX Runtime is in $PREFIX ($VERSION, $(du -k "$PREFIX/bin/onnxruntime.dll" | cut -f1) KiB)"
