#!/usr/bin/env bash
# The engine packages of the AI functions for Android (Android 0.100.0), one ABI: "ai-engine" (libqbai with ggml,
# whisper.cpp, llama.cpp, qwentts.cpp and Sonic; packaging/android/android-ai-engine.sh), and, when their libraries are there,
# "handwriting-engine" (ONNX Runtime of the AAR; tools/get-onnxruntime.sh's pin) and (Android 0.106.0, item 199) "voice-engine"
# (libqbvoice of tools/build-qbvoice.sh android, in place of 0.100.0's kokoro-engine). They are what the Linux and Windows packages are, built for
# Android: the program installs them from the settings pages of Read Aloud, Speech Transcription and Handwriting, as on
# the other systems, into its private folder (Android loads code only from there).
#
#   packaging/android/android-engines.sh <build dir> <abi: arm64-v8a | x86_64> <out dir> <ai engine prefix> [<onnx prefix> [<qbvoice dir>]]
#     -> <out dir>/<id>-android-<arm64|x86_64>.qbpkg (unsigned: the release workflow signs them)
#
# Needs ANDROID_NDK_ROOT (llvm-readelf, llvm-strip). A package whose libraries are missing is left out with a line that
# says why (exit code 0); a package whose libraries do not fit Android ends the script with exit code 1.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:?build dir}
ABI=${2:?abi}
OUT=${3:?out dir}
E=${4:?ai engine prefix}
ONNX=${5:-}
QBVOICE=${6:-}
case "$ABI" in
  arm64-v8a) short=arm64 ;;
  x86_64)    short=x86_64 ;;
  *) echo "android-engines.sh: unknown ABI $ABI" >&2; exit 2 ;;
esac
PLATFORM=android-$short
NDK=${ANDROID_NDK_ROOT:?}
LLVM="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
RUNTIME=$(sed -n 's/^ *set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
[ -n "$RUNTIME" ] || { echo "android-engines.sh: no Android runtime in CMakeLists.txt" >&2; exit 2; }
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
HOME_URL=$(sed -n 's/^set(APP_HOMEPAGE *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")

# <id> <stage>: the manifest of the Linux package, for this device (no graphics cards, "device" for "computer")
manifest() {
  python3 -I - "$ROOT/addons/$1/manifest.json" "$2/manifest.json" "$PLATFORM" <<'PY'
import json, sys
m = json.load(open(sys.argv[1], encoding="utf-8"))
m["platform"] = sys.argv[3]
def fit(t):
    return (t.replace("on this computer", "on this device").replace("this computer", "this device")
             .replace(" and, where the package has it, Vulkan for NVIDIA, AMD and Intel graphics cards; the processor is the fallback",
                      "; on Android the processor and, where it is measured faster, the tablet's graphics chip (Vulkan)")
             .replace(" The package holds it twice: for processors with AVX2 and for older ones.", ""))
m["description"] = fit(m.get("description", ""))
m["details"] = [fit(d) for d in m.get("details", [])]
json.dump(m, open(sys.argv[2], "w", encoding="utf-8"), indent=2, ensure_ascii=False)
PY
}

# <stage> <allowed names (a regular expression)>: the libraries are for this ABI, have 16 KB segments, and need nothing
# but Android's own libraries, the app's C++ library and the libraries of the same package
check_libs() {
  local want bad=0 so m a needs n
  want=$([ "$ABI" = arm64-v8a ] && echo AArch64 || echo X86-64)
  while IFS= read -r so; do
    m=$("$LLVM/llvm-readelf" -h "$so" | sed -n 's/^ *Machine: *//p')
    a=$("$LLVM/llvm-readelf" -lW "$so" | awk '$1 == "LOAD" { print $NF }' | sort -u | tr '\n' ' ')
    needs=$("$LLVM/llvm-readelf" -dW "$so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')
    echo "  $(basename "$so"): $m, LOAD $a, needs $needs"
    case "$m" in *"$want"*) ;; *) echo "  FAIL: $(basename "$so") is not for $ABI"; bad=1 ;; esac
    case " $a" in *" 0x1000 "*) echo "  FAIL: $(basename "$so") has 4 KB segments"; bad=1 ;; esac
    for n in $needs; do
      case "$n" in
        libc.so | libm.so | libdl.so | liblog.so | libandroid.so | libc++_shared.so | libaaudio.so | libOpenSLES.so | libvulkan.so) ;;
        *) [ -f "$(dirname "$so")/$n" ] || { echo "  FAIL: $(basename "$so") needs $n, which the package does not have"; bad=1; } ;;
      esac
    done
  done < <(find "$1" -name '*.so' | sort)
  return $bad
}

made=""
# ---- ai-engine
if [ -f "$E/lib/libggml.so" ] && [ -f "$B/qbai/libqbai.so" ]; then
  S=$(mktemp -d)
  L=$S/payload/engine/lib
  LIC=$S/payload/engine/licenses
  mkdir -p "$L" "$LIC"
  manifest ai-engine "$S"
  cp -L "$B/qbai/libqbai.so" "$L/"
  for l in libggml.so libggml-base.so libwhisper.so libllama.so libqwentts.so libsonic.so; do cp -L "$E/lib/$l" "$L/"; done
  cp "$E"/lib/libggml-cpu*.so "$L/"
  # (Android 0.106.0, item 252) ggml's Vulkan module for the tablet's graphics chip, where the engine has it
  [ -f "$E/lib/libggml-vulkan.so" ] && cp "$E/lib/libggml-vulkan.so" "$L/"
  "$LLVM/llvm-strip" --strip-unneeded "$L"/*.so
  cp "$E"/licenses/LICENSE-*.txt "$LIC/"
  cp "$ROOT/addons/ai-engine/licenses/miniaudio.txt" "$ROOT/addons/ai-engine/licenses/llamafile-sgemm-MIT.txt" "$LIC/"
  cat > "$LIC/README.txt" <<TEXT
Libraries in the package "AI Engine" for Android ($ABI)
=======================================================

Built from their sources at fixed versions by packaging/android/android-ai-engine.sh of the Quillbinder
source ($HOME_URL), with the Android NDK, on one ggml:
    $(cat "$E/version.txt")
ggml's processor modules: $(cat "$E/cpu.txt" 2>/dev/null); its Vulkan module for the tablet's graphics chip: $(cat "$E/vulkan.txt" 2>/dev/null || echo OFF)
(libggml-vulkan.so, loaded only when the program uses the graphics chip: where it measured it faster than the processor).

engine/lib/libqbai.so
    Quillbinder's wrapper (engines/qbai of the Quillbinder source, GPL-3.0-or-later): the one library
    the program opens; the others are separate shared libraries under their own licences, each
    replaceable by another build of the same version (same file name). It holds miniaudio (public
    domain or MIT No Attribution: miniaudio.txt): the sound output of Read Aloud.

engine/lib/libggml.so, libggml-base.so, libggml-cpu*.so, libggml-vulkan.so
    ggml (github.com/ggml-org/ggml): the computations. Licence: MIT (LICENSE-ggml.txt). Its header
    ggml.h differs from the tag in one line (the length of a tensor's name, 128). The processor
    modules hold llamafile's sgemm (Mozilla Foundation, MIT: llamafile-sgemm-MIT.txt).

engine/lib/libwhisper.so
    whisper.cpp (github.com/ggml-org/whisper.cpp): speech recognition. Licence: MIT (LICENSE-whisper.cpp.txt).

engine/lib/libllama.so
    llama.cpp (github.com/ggml-org/llama.cpp): the language model of the Translation Helper (Hy-MT3 7B).
    Licence: MIT (LICENSE-llama.cpp.txt).

engine/lib/libqwentts.so
    qwentts.cpp (github.com/ServeurpersoCom/qwentts.cpp): Qwen3-TTS. Licence: MIT (LICENSE-qwentts.cpp.txt).

engine/lib/libsonic.so
    Sonic (github.com/waywardgeek/sonic): the speed of speech, the pitch kept. Licence: Apache License 2.0
    (LICENSE-sonic.txt).

The sources: the repositories named above, at the tags and commits of the line at the top.
TEXT
  echo "ai-engine ($ABI):"
  check_libs "$L" || { echo "android-engines.sh: ai-engine's libraries do not fit Android" >&2; exit 1; }
  python3 -I "$ROOT/tools/make-package.py" addon --platform "$PLATFORM" --runtime "$RUNTIME" "$S" "$OUT/ai-engine-android-$short.qbpkg"
  rm -rf "$S"
  made="$made ai-engine-android-$short.qbpkg"
else
  echo "ai-engine ($ABI): left out (no engine libraries in $E or no libqbai in $B/qbai)"
fi

# ---- handwriting-engine: ONNX Runtime alone
if [ -n "$ONNX" ] && [ -f "$ONNX/lib/libonnxruntime.so" ]; then
  S=$(mktemp -d)
  L=$S/payload/engine/lib
  LIC=$S/payload/engine/licenses
  mkdir -p "$L" "$LIC"
  manifest handwriting-engine "$S"
  cp -L "$ONNX/lib/libonnxruntime.so" "$L/"
  cp "$ONNX"/licenses/* "$LIC/" 2>/dev/null || true
  cat > "$LIC/README.txt" <<TEXT
The library in the package "Handwriting Engine" for Android ($ABI)
==================================================================

engine/lib/libonnxruntime.so
    ONNX Runtime $(cat "$ONNX/onnxruntime-version.txt" 2>/dev/null) (github.com/microsoft/onnxruntime), Microsoft's own build for
    Android from its AAR on Maven Central (com.microsoft.onnxruntime:onnxruntime-android), unchanged, checked
    by its SHA-256 (packaging/android/android-onnxruntime.sh of the Quillbinder source, $HOME_URL).
    Licence: MIT (the licence files of the AAR beside this file).
TEXT
  echo "handwriting-engine ($ABI):"
  check_libs "$L" || { echo "android-engines.sh: handwriting-engine's library does not fit Android" >&2; exit 1; }
  python3 -I "$ROOT/tools/make-package.py" addon --platform "$PLATFORM" --runtime "$RUNTIME" "$S" "$OUT/handwriting-engine-android-$short.qbpkg"
  rm -rf "$S"
  made="$made handwriting-engine-android-$short.qbpkg"
else
  echo "handwriting-engine ($ABI): left out (no ONNX Runtime for Android)"
fi

# ---- voice-engine (Android 0.106.0, item 199): libqbvoice, Read Aloud's small voices Pocket TTS and Phonon (tools/build-qbvoice.sh
# android), in place of kokoro-engine, as on Linux since 0.102.0 and on Windows since its 0.104.0
if [ -n "$QBVOICE" ] && [ -f "$QBVOICE/lib/libqbvoice.so" ] && [ -f "$QBVOICE/licenses/THIRD-PARTY-qbvoice.txt" ]; then
  S=$(mktemp -d)
  L=$S/payload/engine/lib
  LIC=$S/payload/engine/licenses
  mkdir -p "$L" "$LIC"
  manifest voice-engine "$S"
  cp -L "$QBVOICE/lib/libqbvoice.so" "$L/"
  "$LLVM/llvm-strip" --strip-unneeded "$L/libqbvoice.so"
  cp "$QBVOICE/licenses/THIRD-PARTY-qbvoice.txt" "$QBVOICE/licenses/LICENSE-pocket-tts.txt" "$LIC/"
  cat > "$LIC/README.txt" <<TEXT
The library in the package "Small Voices Engine" for Android ($ABI)
==================================================================

engine/lib/libqbvoice.so
    $(cat "$QBVOICE/version.txt" 2>/dev/null): Quillbinder's engine of Read Aloud's small voices (engines/qbvoice of the
    Quillbinder source, $HOME_URL, GPL-3.0-or-later), built with the Android NDK by tools/build-qbvoice.sh. It holds,
    linked statically, the crate ptts by Gradium (Phonon's and Pocket TTS' model code, MIT or Apache-2.0) and the Rust
    crates it is built from: THIRD-PARTY-qbvoice.txt names every crate with its license and holds the license texts. A
    part of it is adapted from Kyutai's pocket-tts (MIT License, LICENSE-pocket-tts.txt). The crates' sources are those
    of crates.io at the versions pinned in engines/qbvoice/Cargo.lock.

The voices are not part of the package: the settings page of Read Aloud downloads them from Hugging Face (Pocket TTS by
Kyutai, CC BY 4.0; Phonon by Gradium, Apache License 2.0).
TEXT
  echo "voice-engine ($ABI):"
  check_libs "$L" || { echo "android-engines.sh: voice-engine's library does not fit Android" >&2; exit 1; }
  python3 -I "$ROOT/tools/make-package.py" addon --platform "$PLATFORM" --runtime "$RUNTIME" "$S" "$OUT/voice-engine-android-$short.qbpkg"
  rm -rf "$S"
  made="$made voice-engine-android-$short.qbpkg"
else
  echo "voice-engine ($ABI): left out (no libqbvoice for Android or its licenses in ${QBVOICE:-<not named>})"
fi
echo "engine packages:${made:- none}"
