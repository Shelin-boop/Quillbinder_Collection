#!/usr/bin/env bash
# The AI engine's libraries for Windows (Windows 0.100.0): the counterpart of tools/get-ai-engine.sh, with the same pins
# (read from that script, so the two cannot drift apart): ggml, whisper.cpp, qwentts.cpp (Qwen3-TTS) and Sonic, built with
# MSVC as DLLs, the compute modules separate (GGML_BACKEND_DL): one CPU module per instruction set and, with the Vulkan
# SDK, the Vulkan module for graphics cards. llama.cpp (Windows 0.110.0: the Translation Helper's Hy-MT3 7B) gives llama.dll
# alone: no common library, no multimedia library, no tools, no server.
#
#   packaging/windows/win-ai-engine.sh <prefix>
#
# Runs in Git Bash inside MSVC's environment; needs git, cmake, ninja and, for Vulkan, the Vulkan SDK (VULKAN_SDK set,
# glslc on the PATH; .github/workflows/windows-packs.yml installs the pinned SDK). Without the SDK it builds the
# processor modules only and says so (vulkan.txt = OFF).
# What differs from Linux, and why: Sonic is a static library inside qbai.dll (its source has no Windows export marks);
# qwentts.cpp is built with WINDOWS_EXPORT_ALL_SYMBOLS (its own QT_API marks export the interface; the flag makes sure
# the import library is complete) and _USE_MATH_DEFINES (M_PI in its headers). ggml's GGML_MAX_NAME is raised to 128 as
# on Linux (Qwen3-TTS's tensor names). Nothing else is changed.
# Result: <prefix>/bin (ggml.dll, ggml-base.dll, ggml-cpu-*.dll, ggml-vulkan.dll, whisper.dll, llama.dll, qwentts.dll),
# <prefix>/lib (their import libraries, sonic.lib), <prefix>/include, <prefix>/licenses, <prefix>/samples/jfk.wav (the
# Speech Transcription check's recording, as whisper.cpp ships it), vulkan.txt, version.txt.
set -euo pipefail
# The Vulkan SDK that .github/workflows/windows-packs.yml installs (LunarG's newest for Windows on 2026-12-03; it needs
# Visual Studio 2022 or newer); its installer's SHA-256 is pinned in that workflow.
VULKAN_SDK_VERSION=1.4.363.1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PREFIX=$1
L="$ROOT/tools/get-ai-engine.sh"
pin() { sed -n "s/^$1=//p" "$L" | head -1; }
GGML_TAG=$(pin GGML_TAG); GGML_COMMIT=$(pin GGML_COMMIT)
WHISPER_TAG=$(pin WHISPER_TAG); WHISPER_COMMIT=$(pin WHISPER_COMMIT)
LLAMA_TAG=$(pin LLAMA_TAG); LLAMA_COMMIT=$(pin LLAMA_COMMIT)
QWENTTS_COMMIT=$(pin QWENTTS_COMMIT); SONIC_COMMIT=$(pin SONIC_COMMIT)
for v in GGML_TAG GGML_COMMIT WHISPER_TAG WHISPER_COMMIT LLAMA_TAG LLAMA_COMMIT QWENTTS_COMMIT SONIC_COMMIT; do
    [ -n "${!v}" ] || { echo "win-ai-engine: $v not found in tools/get-ai-engine.sh" >&2; exit 1; }
done
VULKAN=ON
if [ -z "${VULKAN_SDK:-}" ] || ! command -v glslc > /dev/null; then
    echo "win-ai-engine: no Vulkan SDK (VULKAN_SDK, glslc): building the processor modules only" >&2
    VULKAN=OFF
fi
if [ "$VULKAN" = ON ] && [ "$(basename "$(cygpath -u "$VULKAN_SDK")")" != "$VULKAN_SDK_VERSION" ]; then
    echo "win-ai-engine: the Vulkan SDK is $(basename "$(cygpath -u "$VULKAN_SDK")"), not the pinned $VULKAN_SDK_VERSION" >&2
    exit 1
fi
if [ "$VULKAN" = OFF ] && [ "${QB_REQUIRE_VULKAN:-0}" = 1 ]; then
    echo "win-ai-engine: QB_REQUIRE_VULKAN=1 and no Vulkan SDK" >&2
    exit 1
fi
SDK=$( [ "$VULKAN" = ON ] && basename "$(cygpath -u "$VULKAN_SDK")" || echo none)
STAMP="ggml $GGML_TAG $GGML_COMMIT; whisper.cpp $WHISPER_TAG $WHISPER_COMMIT; llama.cpp $LLAMA_TAG $LLAMA_COMMIT; qwentts.cpp $QWENTTS_COMMIT threads-env; sonic $SONIC_COMMIT; windows msvc; vulkan sdk $SDK"
WORK=$(mktemp -d)
M() { cygpath -m "$1"; }
clone() {  # <dir> <url> <tag> <commit>
    git clone -q --depth 1 --branch "$3" "$2" "$WORK/$1"
    test "$(git -C "$WORK/$1" rev-parse 'HEAD^{commit}')" = "$4" || { echo "win-ai-engine: the tag $3 of $2 is not $4" >&2; exit 1; }
}
fetch_commit() {  # <dir> <url> <commit>
    git init -q "$WORK/$1"
    git -C "$WORK/$1" fetch -q --depth 1 "$2" "$3"
    git -C "$WORK/$1" checkout -q FETCH_HEAD
    test "$(git -C "$WORK/$1" rev-parse HEAD)" = "$3" || { echo "win-ai-engine: $2 does not give $3" >&2; exit 1; }
}
clone ggml https://github.com/ggml-org/ggml "$GGML_TAG" "$GGML_COMMIT"
clone whisper.cpp https://github.com/ggml-org/whisper.cpp "$WHISPER_TAG" "$WHISPER_COMMIT"
clone llama.cpp https://github.com/ggml-org/llama.cpp "$LLAMA_TAG" "$LLAMA_COMMIT"
[ "$(tr -d '\r\n' < "$WORK/llama.cpp/scripts/sync-ggml.last")" = "$GGML_COMMIT" ] || { echo "win-ai-engine: llama.cpp $LLAMA_TAG is not made for ggml $GGML_TAG" >&2; exit 1; }
fetch_commit qwentts.cpp https://github.com/ServeurpersoCom/qwentts.cpp "$QWENTTS_COMMIT"
fetch_commit sonic https://github.com/waywardgeek/sonic "$SONIC_COMMIT"
rm -rf "$PREFIX"
mkdir -p "$PREFIX/bin" "$PREFIX/lib" "$PREFIX/include" "$PREFIX/licenses" "$PREFIX/samples"
launcher=()
command -v sccache > /dev/null && launcher=(-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache)
COMMON=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe "${launcher[@]}"
        -DCMAKE_INSTALL_PREFIX="$(M "$PREFIX")" -DCMAKE_PREFIX_PATH="$(M "$PREFIX")" -DBUILD_SHARED_LIBS=ON)
# ggml (GGML_MAX_NAME 128, as on Linux)
sed -i 's/^#\( *\)define GGML_MAX_NAME        64$/#\1define GGML_MAX_NAME        128/' "$WORK/ggml/include/ggml.h"
grep -q '^# *define GGML_MAX_NAME        128$' "$WORK/ggml/include/ggml.h" || { echo "win-ai-engine: ggml.h has no GGML_MAX_NAME line to change" >&2; exit 1; }
cmake -S "$(M "$WORK/ggml")" -B "$(M "$WORK/b-ggml")" "${COMMON[@]}" -DGGML_BACKEND_DL=ON -DGGML_CPU_ALL_VARIANTS=ON \
    -DGGML_NATIVE=OFF -DGGML_VULKAN="$VULKAN" -DGGML_OPENMP=OFF -DGGML_CCACHE=OFF -DGGML_CUDA=OFF -DGGML_BLAS=OFF \
    -DGGML_BUILD_TESTS=OFF -DGGML_BUILD_EXAMPLES=OFF
cmake --build "$(M "$WORK/b-ggml")"
cmake --install "$(M "$WORK/b-ggml")"
find "$WORK/b-ggml" -name '*.dll' -exec cp -f {} "$PREFIX/bin/" \;
echo "win-ai-engine: ggml built ($(ls "$PREFIX/bin" | tr '\n' ' '))"
# whisper.cpp against that ggml
cmake -S "$(M "$WORK/whisper.cpp")" -B "$(M "$WORK/b-whisper")" "${COMMON[@]}" -DWHISPER_USE_SYSTEM_GGML=ON \
    -DWHISPER_BUILD_EXAMPLES=OFF -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_SERVER=OFF -DWHISPER_SDL2=OFF
cmake --build "$(M "$WORK/b-whisper")"
cmake --install "$(M "$WORK/b-whisper")"
find "$WORK/b-whisper" -name 'whisper.dll' -exec cp -f {} "$PREFIX/bin/" \;
echo "win-ai-engine: whisper.cpp built"
# llama.cpp against that ggml: libllama only, as on Linux (nothing in it opens a connection)
cmake -S "$(M "$WORK/llama.cpp")" -B "$(M "$WORK/b-llama")" "${COMMON[@]}" -DLLAMA_USE_SYSTEM_GGML=ON -DLLAMA_BUILD_COMMON=OFF \
    -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_TOOLS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_APP=OFF \
    -DLLAMA_BUILD_MTMD=OFF -DLLAMA_OPENSSL=OFF
cmake --build "$(M "$WORK/b-llama")"
cmake --install "$(M "$WORK/b-llama")"
find "$WORK/b-llama" -name 'llama.dll' -exec cp -f {} "$PREFIX/bin/" \;
echo "win-ai-engine: llama.cpp built"
# qwentts.cpp with the project's own build file (tools/ai-engine/qwentts, as on Linux), and (Windows 0.104.0, item 220) the one change
# to its source that tools/get-ai-engine.sh makes: the processor threads from the environment value QWENTTS_N_THREADS when it holds a
# number above 0 (libqbai sets it from the program's setting before each load), else half the cores as before; a line end with CR
# is kept as it was
sed -i 's|^    int n = (int) std::thread::hardware_concurrency() / 2;\(\r\?\)$|    const char *qbThreads = std::getenv("QWENTTS_N_THREADS"); int n = (qbThreads \&\& std::atoi(qbThreads) > 0) ? std::atoi(qbThreads) : (int) std::thread::hardware_concurrency() / 2;\1|' "$WORK/qwentts.cpp/src/backend.h"
grep -q 'getenv("QWENTTS_N_THREADS")' "$WORK/qwentts.cpp/src/backend.h" || { echo "win-ai-engine: qwentts.cpp's backend.h has no thread line to change" >&2; exit 1; }
cmake -S "$(M "$ROOT/tools/ai-engine/qwentts")" -B "$(M "$WORK/b-qwentts")" "${COMMON[@]}" -DQWENTTS_SRC="$(M "$WORK/qwentts.cpp")" \
    -DQWENTTS_COMMIT="${QWENTTS_COMMIT:0:7}" -DQWENTTS_DATE=pinned -DCMAKE_WINDOWS_EXPORT_ALL_SYMBOLS=ON \
    -DCMAKE_CXX_FLAGS="-DWIN32 -D_WINDOWS -EHsc -utf-8 -bigobj -D_USE_MATH_DEFINES -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS -FIcstdlib"   # ("-" forms: Git Bash turns "/D..." into a path)
cmake --build "$(M "$WORK/b-qwentts")"
cmake --install "$(M "$WORK/b-qwentts")"
find "$WORK/b-qwentts" -name 'qwentts.dll' -exec cp -f {} "$PREFIX/bin/" \;
find "$WORK/b-qwentts" -name 'qwentts.lib' -exec cp -f {} "$PREFIX/lib/" \;
echo "win-ai-engine: qwentts.cpp built"
# Sonic: a static library (linked into qbai.dll)
( cd "$WORK/sonic" && cl.exe -nologo -O2 -MD -c sonic.c > "$WORK/sonic.log" 2>&1 && lib.exe -nologo -OUT:sonic.lib sonic.obj >> "$WORK/sonic.log" 2>&1 ) \
    || { cat "$WORK/sonic.log"; exit 1; }
cp "$WORK/sonic/sonic.lib" "$PREFIX/lib/"
cp "$WORK/sonic/sonic.h" "$PREFIX/include/"
cp "$WORK/ggml/LICENSE" "$PREFIX/licenses/LICENSE-ggml.txt"
cp "$WORK/whisper.cpp/LICENSE" "$PREFIX/licenses/LICENSE-whisper.cpp.txt"
cp "$WORK/llama.cpp/LICENSE" "$PREFIX/licenses/LICENSE-llama.cpp.txt"
cp "$WORK/qwentts.cpp/LICENSE" "$PREFIX/licenses/LICENSE-qwentts.cpp.txt"
cp "$WORK/sonic/LICENSE" "$PREFIX/licenses/LICENSE-sonic.txt"
cp "$WORK/whisper.cpp/samples/jfk.wav" "$PREFIX/samples/"
need="ggml.dll ggml-base.dll ggml-cpu-x64.dll ggml-cpu-haswell.dll whisper.dll llama.dll qwentts.dll"
[ "$VULKAN" = ON ] && need="$need ggml-vulkan.dll"
for f in $need; do test -f "$PREFIX/bin/$f" || { echo "win-ai-engine: missing after the build: bin/$f" >&2; exit 1; }; done
for f in ggml.lib ggml-base.lib whisper.lib llama.lib qwentts.lib sonic.lib; do
    test -f "$PREFIX/lib/$f" || { echo "win-ai-engine: missing after the build: lib/$f" >&2; exit 1; }
done
for f in qwen.h llama.h; do test -f "$PREFIX/include/$f" || { echo "win-ai-engine: missing after the build: include/$f" >&2; exit 1; }; done
echo "$VULKAN" > "$PREFIX/vulkan.txt"
echo "$STAMP" > "$PREFIX/version.txt"
rm -rf "$WORK"
echo "AI engine built: $PREFIX (Vulkan $VULKAN)"
ls "$PREFIX/bin"
