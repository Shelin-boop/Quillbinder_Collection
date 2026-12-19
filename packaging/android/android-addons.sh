#!/usr/bin/env bash
# The add-on packages of this Android build for the suites on the emulated tablet (Android 0.106.0, item 340), of what Android has
# as packages: the parts Speech Transcription and Media Playback (packaging/android/android-speech.sh and android-media.sh, which the
# APK carries in assets/builtin-addons) and the add-ons without libraries (themes, compile formats, templates). The writing tools and
# the importers are libraries inside the APK on Android (their data in its assets), so they have no packages there. The suites find
# the packages in <build>/addons-dist (the build folder on the tablet). Unsigned (test packages).
#
#   packaging/android/android-addons.sh <build dir> <abi> <out dir> [<ai engine prefix>]
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:?build dir}
ABI=${2:?abi}
OUT=${3:?out dir}
E=${4:-}
case "$ABI" in arm64-v8a) short=arm64 ;; x86_64) short=x86_64 ;; *) echo "android-addons.sh: unknown ABI $ABI" >&2; exit 2 ;; esac
mkdir -p "$OUT"
made=""; left=""
for dir in "$ROOT"/addons/*/; do
    id=$(basename "$dir")
    # (the writing tools and importers are libraries inside the APK on Android, their data in its assets: no packages of theirs)
    [ -f "$dir/plugins.txt" ] && continue
    # the add-ons with libraries: made by Android scripts of their own (the parts below, android-engines.sh, android-translator.sh)
    # or not offered on Android (until Android 0.109.0 their Linux build step, stage.sh, told them apart)
    case "$id" in
        ai-engine|handwriting-engine|import-web|kokoro-engine|media-extra-formats|media-playback|speech-transcription|translation-proofreading|voice-engine|wan-sync) continue ;;
    esac
    # an add-on without libraries (themes, compile formats, templates): one file for every system
    if [ -d "$dir/payload" ] && [ -z "$(find "$dir/payload" -name '*.so*' -print -quit)" ]; then
        if python3 -I "$ROOT/tools/make-package.py" addon "$dir" "$OUT/$id.qbpkg" > /dev/null; then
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
