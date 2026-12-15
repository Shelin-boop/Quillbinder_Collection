#!/usr/bin/env bash
# The add-on packages of this Android build for the suites on the emulated tablet (Android 0.106.0, item 340), as
# packaging/linux/build-addons.sh and packaging/windows/win-addons.sh make them for Linux's and Windows' suites: the writing tools'
# and importers' add-ons (addons/<id>/plugins.txt) with this build's plug-ins for Android, "platform": "android-<abi>" and the APK's
# runtime, as <id>-android-<abi>.qbpkg; the add-ons without libraries (themes, a compile format, the dictionaries) as <id>.qbpkg; and
# the parts Speech Transcription and Media Playback (packaging/android/android-speech.sh and android-media.sh). The suites find them in
# <build>/addons-dist (tests/android/suites: the build folder on the tablet). Unsigned, as Linux's test packages are.
#
#   packaging/android/android-addons.sh <build dir> <abi> <out dir> [<ai engine prefix>]
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:?build dir}
ABI=${2:?abi}
OUT=${3:?out dir}
E=${4:-}
case "$ABI" in arm64-v8a) short=arm64 ;; x86_64) short=x86_64 ;; *) echo "android-addons.sh: unknown ABI $ABI" >&2; exit 2 ;; esac
RUNTIME=$(sed -n 's/^  set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
[ -n "$RUNTIME" ] || { echo "android-addons.sh: no Android runtime in CMakeLists.txt" >&2; exit 2; }
LLVM="${ANDROID_NDK_ROOT:?}/toolchains/llvm/prebuilt/linux-x86_64/bin"
mkdir -p "$OUT"
made=""; left=""
for dir in "$ROOT"/addons/*/; do
    id=$(basename "$dir")
    plugins=""
    [ -f "$dir/plugins.txt" ] && plugins=$(cat "$dir/plugins.txt")
    # (Web Page Import: its plug-in only; Qt's TLS plug-in is the APK's own on Android)
    [ "$id" = import-web ] && plugins=libqb-import-web.so
    if [ -n "$plugins" ]; then
        stage=$(mktemp -d)
        cp "$dir/manifest.json" "$stage/"
        if [ -d "$dir/payload" ]; then cp -r "$dir/payload" "$stage/"; else mkdir -p "$stage/payload"; fi
        mkdir -p "$stage/payload/plugins"
        missing=""
        while read -r lib; do
            [ -z "$lib" ] && continue
            f=$(find "$B" -name "$lib" -not -path '*/android-build/*' 2>/dev/null | head -1)
            if [ -z "$f" ]; then missing="$lib"; break; fi
            cp "$f" "$stage/payload/plugins/"
            "$LLVM/llvm-strip" --strip-unneeded "$stage/payload/plugins/$lib" 2>/dev/null || true
        done <<< "$plugins"
        if [ -n "$missing" ]; then
            left="$left $id($missing)"
        elif python3 -I "$ROOT/tools/make-package.py" addon --platform "android-$short" --runtime "$RUNTIME" "$stage" "$OUT/$id-android-$short.qbpkg" > /dev/null; then
            made="$made $id-android-$short"
        else
            left="$left $id(make-package)"
        fi
        rm -rf "$stage"
        continue
    fi
    # an add-on without libraries and without a step of its own (themes, compile formats, dictionaries): one file for every system
    if [ ! -x "$dir/stage.sh" ] && [ ! -f "$dir/outline.json" ] && [ ! -d "$dir/outlines" ] && [ -d "$dir/payload" ]; then
        if [ -z "$(find "$dir/payload" -name '*.so*' -print -quit)" ] \
           && python3 -I "$ROOT/tools/make-package.py" addon "$dir" "$OUT/$id.qbpkg" > /dev/null; then
            made="$made $id"
        else
            left="$left $id"
        fi
    fi
done
# the parts of the program with libraries of their own
if bash "$ROOT/packaging/android/android-speech.sh" "$B" "$ABI" "$OUT" "$E" > /dev/null 2>&1; then made="$made speech-transcription"; else left="$left speech-transcription"; fi
if bash "$ROOT/packaging/android/android-media.sh" "$B" "$ABI" "$OUT" > /dev/null 2>&1; then made="$made media-playback"; else left="$left media-playback"; fi
echo "add-on packages:$made"
[ -z "$left" ] || echo "left out:$left"
exit 0
