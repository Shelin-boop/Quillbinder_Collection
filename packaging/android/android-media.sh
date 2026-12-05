#!/usr/bin/env bash
# Media Playback for Android (Android 0.100.0, to-do item 120): the part's package for one ABI, as addons/media-playback/stage.sh
# makes it for Linux: the plug-in (plugins/libqb-media.so) and its player (media/libqb-media-impl.so, Qt Multimedia's FFmpeg
# backend). Qt Multimedia, its FFmpeg backend and FFmpeg itself are inside the APK (CMakeLists.txt), so the package
# holds only the project's two libraries and the license note.
#
#   packaging/android/android-media.sh <build dir> <abi> <out dir>  -> <out dir>/media-playback.qbpkg (unsigned)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:?build dir}
ABI=${2:?abi}
OUT=${3:?out dir}
case "$ABI" in arm64-v8a) short=arm64 ;; x86_64) short=x86_64 ;; *) echo "android-media.sh: unknown ABI $ABI" >&2; exit 2 ;; esac
NDK=${ANDROID_NDK_ROOT:?}
LLVM="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
RUNTIME=$(sed -n 's/^  set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
[ -n "$RUNTIME" ] || { echo "android-media.sh: no Android runtime in CMakeLists.txt" >&2; exit 2; }   # (audit ANDROIDPKG-7)
PLUG=$(find "$B" -name libqb-media.so -not -path '*/android-build/*' | head -1)
IMPL=$(find "$B" -name libqb-media-impl.so -not -path '*/android-build/*' | head -1)
[ -n "$PLUG" ] && [ -n "$IMPL" ] || { echo "android-media.sh: the plug-in or its player is not built in $B" >&2; exit 3; }
S=$(mktemp -d)
trap 'rm -rf "$S"' EXIT
P=$S/payload
mkdir -p "$P/plugins" "$P/media/licenses"
python3 -I - "$ROOT/addons/media-playback/manifest.json" "$S/manifest.json" "android-$short" <<'PY'
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
m["platform"] = sys.argv[3]
m["description"] = ("Plays audio and video files of the binder inside the program: play controls in the editor's footer bar, "
                    "Navigate > Media, pause and rewind for transcription, playing speed, timestamps. On Android it plays "
                    "through Qt Multimedia and the FFmpeg inside the app; the tablet's own decoders play the formats "
                    "licensed under patents.")
json.dump(m, open(sys.argv[2], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
cp "$PLUG" "$P/plugins/"
cp "$IMPL" "$P/media/"
"$LLVM/llvm-strip" --strip-unneeded "$P/plugins/libqb-media.so" "$P/media/libqb-media-impl.so"
cat > "$P/media/licenses/README.txt" <<TEXT
Libraries in this part ("Media Playback", Android $ABI)
=====================================================
The part's own code (plugins/libqb-media.so, media/libqb-media-impl.so) is part of Quillbinder
(GPL-3.0-or-later). The playing goes through Qt Multimedia and FFmpeg, which the Quillbinder app
carries (their licences: Help > Third-Party Licenses).
TEXT
bash "$ROOT/packaging/android/android-part-check.sh" "$ABI" "$P" "$NDK" || { echo "android-media.sh: the part's libraries failed their checks" >&2; exit 4; }
python3 -I "$ROOT/tools/make-package.py" addon --platform "android-$short" --runtime "$RUNTIME" "$S" "$OUT/media-playback.qbpkg"
echo "package: $OUT/media-playback.qbpkg $(stat -c %s "$OUT/media-playback.qbpkg") bytes"
