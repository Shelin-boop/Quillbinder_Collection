#!/usr/bin/env bash
# Packs the add-on "Transcription Model" for Quillbinder for Android's tablets from an Android build of the program's
# source (used by its entry official-addons/transcription-model.json).
#   addons/transcription-model/make-addon.sh <build dir> <out dir> [android-arm64]
# The plugin comes from <build dir> (libqb-transcription-model_<abi>.so or the file the APK build names, also in
# <build dir>/tool-plugins). Qt only: no other library goes in. (Android 0.109.0: the Linux and Windows packages are
# made in their own lines; the package names the APK's runtime, which tools/make-package.py needs for an Android
# package with a library.)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${1:?build dir}
OUT=${2:?out dir}
PLATFORM=${3:-android-arm64}
[ "$PLATFORM" = android-arm64 ] || { echo "make-addon.sh: the Android line packs for android-arm64 only, not $PLATFORM" >&2; exit 2; }
# the runtime of Quillbinder for Android (APP_RUNTIME in CMakeLists.txt; it was indented inside if(ANDROID) up to 0.108)
RUNTIME=$(sed -n 's/^[[:space:]]*set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
[ -n "$RUNTIME" ] || { echo "make-addon.sh: CMakeLists.txt names no Android runtime (APP_RUNTIME)" >&2; exit 1; }
mkdir -p "$OUT"
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
cp "$ROOT/addons/transcription-model/manifest.json" "$STAGE/"
cp -r "$ROOT/addons/transcription-model/payload" "$STAGE/"
mkdir -p "$STAGE/payload/plugins"
# (not "ls a b | head": ls fails when one of the two places has no such file, which stopped the script under pipefail)
lib=
for f in "$BUILD"/libqb-transcription-model*.so "$BUILD"/tool-plugins/libqb-transcription-model*.so; do
  [ -f "$f" ] && { lib=$f; break; }
done
[ -n "$lib" ] || { echo "make-addon.sh: no libqb-transcription-model*.so in $BUILD" >&2; exit 1; }
cp "$lib" "$STAGE/payload/plugins/libqb-transcription-model.so"
python3 -I "$ROOT/tools/make-package.py" addon --platform android-arm64 --runtime "$RUNTIME" "$STAGE" \
  "$OUT/transcription-model-android-arm64.qbpkg"
