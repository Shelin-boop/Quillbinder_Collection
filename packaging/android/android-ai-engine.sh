#!/usr/bin/env bash
# The AI engine's libraries for Android (Android 0.100.0): ggml, whisper.cpp, llama.cpp (libllama alone, 0.110.0: the
# Translation Helper's Hy-MT3 7B), qwentts.cpp and Sonic for one ABI, built
# with the NDK's clang from the sources and commits that tools/get-ai-engine.sh pins for Linux (it reads them from
# there, so that the two cannot drift apart), as shared libraries in one prefix: the counterpart of
# tools/get-ai-engine.sh. No OpenMP, no BLAS. ggml is built with GGML_BACKEND_DL and its
# CPU modules (one per processor generation where ggml offers them for the ABI: GGML_CPU_ALL_VARIANTS; else one module
# for the ABI's baseline), so that an older tablet loads the module its processor runs and a newer one the faster one.
# Android 0.106.0 (item 252): and ggml's Vulkan module (libggml-vulkan.so) for the tablet's graphics chip, loaded only when the
# program chose the chip (it uses it only where it measured it faster than the processor). Its headers: Vulkan's and SPIR-V's
# of the build machine (Ubuntu 24.04's libvulkan-dev and spirv-headers, as Linux's engine), the shader compiler the NDK's glslc,
# and the library Android's own libvulkan.so (API 28). QB_AI_ENGINE_VULKAN=OFF builds without it.
# Android 0.106.0 (item 220): qwentts.cpp's processor threads from QWENTTS_N_THREADS, the one change Linux's script makes to it.
#
#   packaging/android/android-ai-engine.sh <ndk folder> <abi: arm64-v8a | x86_64> <prefix>
#
# Result: <prefix>/lib/{libggml-base,libggml,libggml-cpu*,libwhisper,libllama,libqwentts,libsonic}.so, <prefix>/include,
# <prefix>/licenses, <prefix>/version.txt (the parts, as on Linux, and the ABI), <prefix>/cpu.txt (how ggml's CPU
# modules were built). Every library is aligned for 16 KB pages, has no versioned file name (Android's own way) and
# uses the NDK's shared C++ library, the one Qt's libraries and the program use (libc++_shared.so in the APK).
# ggml.h is changed in the one line Linux's script changes (the length of a tensor's name, 128; qwentts.cpp needs it).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
NDK=${1:?ndk folder}
ABI=${2:?abi}
PREFIX=${3:?prefix}
API=28 # Android 9, the program's minimum (CMakeLists.txt, QT_ANDROID_MIN_SDK_VERSION)
JOBS=${QB_JOBS:-$(nproc)}
case "$ABI" in
  arm64-v8a) TRIPLE=aarch64-linux-android ;;
  x86_64)    TRIPLE=x86_64-linux-android ;;
  *) echo "android-ai-engine.sh: unknown ABI $ABI" >&2; exit 2 ;;
esac
BIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="$BIN/clang"
[ -x "$CC" ] || { echo "android-ai-engine.sh: no compiler: $CC" >&2; exit 2; }

# the pins of the Linux recipe
eval "$(grep -E '^(GGML|WHISPER|LLAMA)_(TAG|COMMIT)=|^(QWENTTS|SONIC)_COMMIT=' "$ROOT/tools/get-ai-engine.sh")"
VULKAN=${QB_AI_ENGINE_VULKAN:-ON}
GLSLC="$NDK/shader-tools/linux-x86_64/glslc"
if [ "$VULKAN" = ON ] && { [ ! -f /usr/include/vulkan/vulkan.hpp ] || [ ! -d /usr/share/cmake/SPIRV-Headers ]; } && command -v sudo > /dev/null; then
  # (GitHub's runner has neither; Linux's engine takes the same two packages)
  sudo apt-get install -y -q libvulkan-dev spirv-headers > /dev/null 2>&1 || true
fi
if [ "$VULKAN" = ON ] && { [ ! -x "$GLSLC" ] || [ ! -f /usr/include/vulkan/vulkan.hpp ] || [ ! -d /usr/share/cmake/SPIRV-Headers ]; }; then
  echo "the NDK's glslc ($GLSLC), Vulkan's C++ headers or the SPIR-V headers are missing (apt-get install libvulkan-dev spirv-headers): no Vulkan" >&2
  VULKAN=OFF
fi
STAMP="ggml $GGML_TAG $GGML_COMMIT; whisper.cpp $WHISPER_TAG $WHISPER_COMMIT; llama.cpp $LLAMA_TAG $LLAMA_COMMIT; qwentts.cpp $QWENTTS_COMMIT threads-env; sonic $SONIC_COMMIT; vulkan $VULKAN; android $ABI"
if [ "$(cat "$PREFIX/version.txt" 2>/dev/null)" = "$STAMP" ] && [ -f "$PREFIX/lib/libggml.so" ] && [ -f "$PREFIX/lib/libsonic.so" ]; then
  echo "the AI engine's libraries for $ABI are there: $PREFIX"
  exit 0
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
clone() {  # <dir> <url> <tag> <commit>
  git clone -q --depth 1 --branch "$3" "$2" "$WORK/$1"
  test "$(git -C "$WORK/$1" rev-parse 'HEAD^{commit}')" = "$4" || { echo "android-ai-engine: the tag $3 of $2 is not the commit $4" >&2; exit 1; }
}
fetch_commit() {  # <dir> <url> <commit>
  git init -q "$WORK/$1"
  git -C "$WORK/$1" fetch -q --depth 1 "$2" "$3"
  git -C "$WORK/$1" checkout -q FETCH_HEAD
  test "$(git -C "$WORK/$1" rev-parse HEAD)" = "$3" || { echo "android-ai-engine: $2 does not give the commit $3" >&2; exit 1; }
}
clone ggml https://github.com/ggml-org/ggml "$GGML_TAG" "$GGML_COMMIT"
clone whisper.cpp https://github.com/ggml-org/whisper.cpp "$WHISPER_TAG" "$WHISPER_COMMIT"
clone llama.cpp https://github.com/ggml-org/llama.cpp "$LLAMA_TAG" "$LLAMA_COMMIT"
[ "$(cat "$WORK/llama.cpp/scripts/sync-ggml.last")" = "$GGML_COMMIT" ] || { echo "android-ai-engine: llama.cpp $LLAMA_TAG is not made for ggml $GGML_TAG" >&2; exit 1; }
fetch_commit qwentts.cpp https://github.com/ServeurpersoCom/qwentts.cpp "$QWENTTS_COMMIT"
fetch_commit sonic https://github.com/waywardgeek/sonic "$SONIC_COMMIT"

rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/include" "$PREFIX/licenses"
step() { echo "=== $1 ($(date +%H:%M:%S))"; }
LDF="-Wl,-z,max-page-size=16384"
TC=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-$API
    -DANDROID_STL=c++_shared -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX"
    -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" -DBUILD_SHARED_LIBS=ON
    -DCMAKE_SHARED_LINKER_FLAGS="$LDF" -DCMAKE_MODULE_LINKER_FLAGS="$LDF"
    -DCMAKE_INSTALL_RPATH='$ORIGIN' -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON)

step "ggml"
sed -i 's/^#\( *\)define GGML_MAX_NAME        64$/#\1define GGML_MAX_NAME        128/' "$WORK/ggml/include/ggml.h"
grep -q '^# *define GGML_MAX_NAME        128$' "$WORK/ggml/include/ggml.h" || { echo "android-ai-engine: ggml.h has no GGML_MAX_NAME line to change" >&2; exit 1; }
GGML=(-DGGML_BACKEND_DL=ON -DGGML_NATIVE=OFF -DGGML_VULKAN="$VULKAN" -DGGML_OPENMP=OFF -DGGML_CCACHE=OFF -DGGML_CUDA=OFF
      -DGGML_BLAS=OFF -DGGML_OPENCL=OFF -DGGML_BUILD_TESTS=OFF -DGGML_BUILD_EXAMPLES=OFF)
if [ "$VULKAN" = ON ]; then
  # (the headers are the build machine's, copied beside the prefix so that the NDK's toolchain, which searches only its own root
  # and the prefix, finds them; the library is Android's, of the NDK's root for API 28; vulkan-shaders-gen is built for the build
  # machine by ggml itself with its compiler)
  mkdir -p "$WORK/vk/include"
  cp -a /usr/include/vulkan /usr/include/vk_video "$WORK/vk/include/" 2>/dev/null || cp -a /usr/include/vulkan "$WORK/vk/include/"
  # (the SPIR-V headers beside them: their CMake package names /usr/include, which the NDK's compiler does not search; the first
  # build of 2026-12-15 stopped at "spirv/unified1/spirv.hpp file not found")
  cp -a /usr/include/spirv "$WORK/vk/include/"
  GGML+=(-DVulkan_INCLUDE_DIR="$WORK/vk/include" -DVulkan_GLSLC_EXECUTABLE="$GLSLC"
         -DVulkan_LIBRARY="$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/$TRIPLE/$API/libvulkan.so"
         -DSPIRV-Headers_DIR=/usr/share/cmake/SPIRV-Headers -DCMAKE_FIND_ROOT_PATH="$PREFIX;$WORK/vk")
fi
if cmake -S "$WORK/ggml" -B "$WORK/b-ggml" "${TC[@]}" "${GGML[@]}" -DGGML_CPU_ALL_VARIANTS=ON > "$WORK/ggml-configure.log" 2>&1; then
  echo "all variants" > "$WORK/cpu.txt"
else
  echo "ggml has no CPU variants for $ABI here: one module for the ABI's baseline"
  tail -8 "$WORK/ggml-configure.log"
  rm -rf "$WORK/b-ggml"
  cmake -S "$WORK/ggml" -B "$WORK/b-ggml" "${TC[@]}" "${GGML[@]}" -DGGML_CPU_ALL_VARIANTS=OFF > "$WORK/ggml-configure.log" 2>&1 \
    || { tail -30 "$WORK/ggml-configure.log" >&2; exit 4; }
  echo "baseline" > "$WORK/cpu.txt"
fi
cmake --build "$WORK/b-ggml" -j"$JOBS"
cmake --install "$WORK/b-ggml" > /dev/null
for f in "$PREFIX"/bin/libggml-*.so; do
  [ -f "$f" ] && mv -f "$f" "$PREFIX/lib/"
done
rmdir "$PREFIX/bin" 2>/dev/null || true
git -C "$WORK/ggml" checkout -q -- include/ggml.h

step "whisper.cpp"
cmake -S "$WORK/whisper.cpp" -B "$WORK/b-whisper" "${TC[@]}" -DWHISPER_USE_SYSTEM_GGML=ON -Dggml_DIR="$PREFIX/lib/cmake/ggml" \
    -DWHISPER_BUILD_EXAMPLES=OFF -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_SERVER=OFF -DWHISPER_SDL2=OFF > "$WORK/whisper-configure.log" 2>&1 \
    || { tail -30 "$WORK/whisper-configure.log" >&2; exit 4; }
cmake --build "$WORK/b-whisper" -j"$JOBS"
cmake --install "$WORK/b-whisper" > /dev/null

step "llama.cpp"
# (Android 0.110.0) libllama only, as on Linux: no common library, no multimedia library, no tools, no server (nothing that opens a connection)
cmake -S "$WORK/llama.cpp" -B "$WORK/b-llama" "${TC[@]}" -DLLAMA_USE_SYSTEM_GGML=ON -Dggml_DIR="$PREFIX/lib/cmake/ggml" -DLLAMA_BUILD_COMMON=OFF \
    -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_TOOLS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_APP=OFF \
    -DLLAMA_BUILD_MTMD=OFF -DLLAMA_OPENSSL=OFF > "$WORK/llama-configure.log" 2>&1 \
    || { tail -30 "$WORK/llama-configure.log" >&2; exit 4; }
cmake --build "$WORK/b-llama" -j"$JOBS"
cmake --install "$WORK/b-llama" > /dev/null

step "qwentts.cpp"
# (Android 0.106.0, item 220) the processor threads from QWENTTS_N_THREADS (libqbai sets it to the program's setting), as Linux's
# tools/get-ai-engine.sh changes it
sed -i 's|^    int n = (int) std::thread::hardware_concurrency() / 2;$|    const char *qbThreads = std::getenv("QWENTTS_N_THREADS"); int n = (qbThreads \&\& std::atoi(qbThreads) > 0) ? std::atoi(qbThreads) : (int) std::thread::hardware_concurrency() / 2;|' "$WORK/qwentts.cpp/src/backend.h"
grep -q 'getenv("QWENTTS_N_THREADS")' "$WORK/qwentts.cpp/src/backend.h" || { echo "android-ai-engine: qwentts.cpp's backend.h has no thread line to change" >&2; exit 1; }
cmake -S "$ROOT/tools/ai-engine/qwentts" -B "$WORK/b-qwentts" "${TC[@]}" -Dggml_DIR="$PREFIX/lib/cmake/ggml" \
    -DQWENTTS_SRC="$WORK/qwentts.cpp" -DQWENTTS_COMMIT="${QWENTTS_COMMIT:0:7}" -DQWENTTS_DATE=pinned > "$WORK/qwentts-configure.log" 2>&1 \
    || { tail -30 "$WORK/qwentts-configure.log" >&2; exit 4; }
cmake --build "$WORK/b-qwentts" -j"$JOBS"
cmake --install "$WORK/b-qwentts" > /dev/null

step "sonic"
(cd "$WORK/sonic" && "$CC" --target="$TRIPLE$API" -O2 -fPIC -shared -Wl,-soname,libsonic.so $LDF -o "$PREFIX/lib/libsonic.so" sonic.c -lm)
cp "$WORK/sonic/sonic.h" "$PREFIX/include/"

# Android loads libraries by their plain names: no versioned files or links (CMake's Android platform writes none; a
# library of another build system would)
find "$PREFIX/lib" -maxdepth 1 -name '*.so.*' -print -delete
rm -rf "$PREFIX/lib/pkgconfig"

cp "$WORK/ggml/LICENSE" "$PREFIX/licenses/LICENSE-ggml.txt"
cp "$WORK/whisper.cpp/LICENSE" "$PREFIX/licenses/LICENSE-whisper.cpp.txt"
cp "$WORK/llama.cpp/LICENSE" "$PREFIX/licenses/LICENSE-llama.cpp.txt"
cp "$WORK/qwentts.cpp/LICENSE" "$PREFIX/licenses/LICENSE-qwentts.cpp.txt"
cp "$WORK/sonic/LICENSE" "$PREFIX/licenses/LICENSE-sonic.txt"
cp "$WORK/cpu.txt" "$PREFIX/cpu.txt"
echo "$VULKAN" > "$PREFIX/vulkan.txt"
# the test recording whisper.cpp ships (public domain): Speech Transcription's model check carries it, as on Linux
mkdir -p "$PREFIX/samples" && cp "$WORK/whisper.cpp/samples/jfk.wav" "$PREFIX/samples/"
echo "$STAMP" > "$PREFIX/version.txt"

# the libraries: this ABI, 16 KB segments, and nothing needed but Android's own libraries, the NDK's C++ library and each other
READELF="$BIN/llvm-readelf"
want=$([ "$ABI" = arm64-v8a ] && echo AArch64 || echo X86-64)
bad=0
for so in "$PREFIX"/lib/*.so; do
  m=$("$READELF" -h "$so" | sed -n 's/^ *Machine: *//p')
  a=$("$READELF" -lW "$so" | awk '$1 == "LOAD" { print $NF }' | sort -u | tr '\n' ' ')
  needs=$("$READELF" -dW "$so" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')
  echo "  $(basename "$so"): $m, LOAD $a, needs $needs"
  case "$m" in *"$want"*) ;; *) echo "  FAIL: $(basename "$so") is not for $ABI"; bad=1 ;; esac
  case " $a" in *" 0x1000 "*) echo "  FAIL: $(basename "$so") has 4 KB segments"; bad=1 ;; esac
  for n in $needs; do
    case "$n" in
      libc.so | libm.so | libdl.so | liblog.so | libandroid.so | libc++_shared.so | libvulkan.so) ;;
      libggml-base.so | libggml.so | libwhisper.so | libllama.so | libqwentts.so | libsonic.so) ;;
      *) echo "  FAIL: $(basename "$so") needs $n"; bad=1 ;;
    esac
  done
done
[ $bad -eq 0 ] || { echo "android-ai-engine.sh: the libraries do not fit Android" >&2; exit 1; }
echo "the AI engine's libraries for $ABI are built: $PREFIX (ggml's CPU modules: $(cat "$PREFIX/cpu.txt"); Vulkan $VULKAN)"
ls -l "$PREFIX/lib"
