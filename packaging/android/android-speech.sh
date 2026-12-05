#!/usr/bin/env bash
# Speech Transcription for Android (Android 0.100.0): the part's package for one ABI, as addons/speech-transcription/stage.sh
# makes it for Linux: the tool (plugins/libqb-speech.so), its engine (speech/libqb-speech-impl.so: the microphone through
# Qt Multimedia, which the APK carries; the recognition runs in the AI engine package) and the test recording of the
# model check. Built by the program's build (targets qb-speech, qb-speech-impl, Qt for Android).
#
#   packaging/android/android-speech.sh <build dir> <abi> <out dir> [<ai engine prefix: its samples/jfk.wav>]
#     -> <out dir>/speech-transcription.qbpkg (the name of a part; unsigned: the release workflow signs it)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:?build dir}
ABI=${2:?abi}
OUT=${3:?out dir}
E=${4:-}
case "$ABI" in arm64-v8a) short=arm64 ;; x86_64) short=x86_64 ;; *) echo "android-speech.sh: unknown ABI $ABI" >&2; exit 2 ;; esac
NDK=${ANDROID_NDK_ROOT:?}
LLVM="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
RUNTIME=$(sed -n 's/^  set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
[ -n "$RUNTIME" ] || { echo "android-speech.sh: no Android runtime in CMakeLists.txt" >&2; exit 2; }   # (audit ANDROIDPKG-7)
TOOL=$(find "$B" -name libqb-speech.so -not -path '*/android-build/*' | head -1)
IMPL=$(find "$B" -name libqb-speech-impl.so -not -path '*/android-build/*' | head -1)
[ -n "$TOOL" ] && [ -n "$IMPL" ] || { echo "android-speech.sh: the tool or its engine is not built in $B" >&2; exit 3; }
S=$(mktemp -d)
trap 'rm -rf "$S"' EXIT
P=$S/payload
mkdir -p "$P/plugins" "$P/speech/samples" "$P/speech/licenses"
python3 -I - "$ROOT/addons/speech-transcription/manifest.json" "$S/manifest.json" "android-$short" <<'PY'
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
m["platform"] = sys.argv[3]
for k in ("description",):
    m[k] = m.get(k, "").replace("this computer", "this device")
json.dump(m, open(sys.argv[2], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
cp "$TOOL" "$P/plugins/"
cp "$IMPL" "$P/speech/"
"$LLVM/llvm-strip" --strip-unneeded "$P/plugins/libqb-speech.so" "$P/speech/libqb-speech-impl.so"
if [ -n "$E" ] && [ -f "$E/samples/jfk.wav" ]; then
  cp "$E/samples/jfk.wav" "$P/speech/samples/"
fi
VERSION=$(python3 -I -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$S/manifest.json")
cat > "$P/speech/licenses/README.txt" <<TEXT
Libraries in this part ("Speech Transcription" $VERSION, Android $ABI)
====================================================================
The part's own code (plugins/libqb-speech.so, speech/libqb-speech-impl.so) is part of Quillbinder
(GPL-3.0-or-later). The microphone goes through Qt Multimedia, which the Quillbinder app carries
(its licences: Help > Third-Party Licenses). Speech recognition itself (whisper.cpp with ggml) is in
the package "AI Engine", which Quillbinder shares between its AI functions.

speech/samples/jfk.wav
    The test recording of the model check: from President John F. Kennedy's inaugural address (1961),
    a work of the United States government (public domain), as whisper.cpp ships it.
TEXT
bash "$ROOT/packaging/android/android-part-check.sh" "$ABI" "$P" "$NDK" || { echo "android-speech.sh: the part's libraries failed their checks" >&2; exit 4; }
python3 -I "$ROOT/tools/make-package.py" addon --platform "android-$short" --runtime "$RUNTIME" "$S" "$OUT/speech-transcription.qbpkg"
echo "package: $OUT/speech-transcription.qbpkg $(stat -c %s "$OUT/speech-transcription.qbpkg") bytes (jfk.wav: $([ -f "$P/speech/samples/jfk.wav" ] && echo yes || echo no))"
