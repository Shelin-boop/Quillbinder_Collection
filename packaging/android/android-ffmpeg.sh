#!/usr/bin/env bash
# FFmpeg for Android (Android 0.100.0, to-do item 120): FFmpeg 9.1 for one Android ABI, built by the project with the
# NDK's compiler by Qt's documented recipe for Qt Multimedia on Android (--enable-jni --enable-mediacodec, shared
# libraries, 16 KB pages). It takes the place of the FFmpeg 9.0.2 that The Qt Company's Qt Multimedia for Android brings
# (the High findings of issue #7): android-ci.sh puts these five libraries into the APK in place of Qt's. Qt's FFmpeg
# plug-in takes libraries of the same major versions (FFmpeg 9.x).
#
#   packaging/android/android-ffmpeg.sh <ndk folder> <abi: arm64-v8a | x86_64> <prefix>
#
# Result: <prefix>/lib/libavcodec.so, libavformat.so, libavutil.so, libswresample.so, libswscale.so (FFmpeg names its
# libraries for Android without a version after ".so", as an APK must carry them), <prefix>/license/ (FFmpeg's texts),
# <prefix>/version.txt, <prefix>/source.sha256, <prefix>/configure.txt (the switches).
#
# The same version, archive pin and patches as the Linux media add-on (tools/get-ffmpeg.sh, tools/build-ffmpeg.sh) and
# the same choice of decoders as its built-in part Media Playback ("base": formats that no patent pool licenses; the
# list is read from tools/build-ffmpeg.sh), LGPL 2.1 or later, no external libraries but Android's own zlib; and
# Android's MediaCodec decoders, which hand H.264, H.265, MPEG-2/4, VP8, VP9, AV1, AAC, AMR and MP3 to the tablet's own
# codecs (they come with the tablet; FFmpeg carries no decoder of its own for the patent-pool formats here).
# No network, no encoders, no muxers, no filters, no devices (as on Linux). x86_64 (the emulator only) without NASM.
set -euo pipefail
NDK=${1:?ndk folder}
ABI=${2:?abi}
PREFIX=${3:?prefix}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION=$(sed -n 's/^VERSION=//p' "$ROOT/tools/get-ffmpeg.sh")
WANT=$(sed -n 's/^SHA256="\(.*\)"/\1/p' "$ROOT/tools/get-ffmpeg.sh")
API=28 # Android 9, the program's minimum (CMakeLists.txt, QT_ANDROID_MIN_SDK_VERSION)
[ -n "$VERSION" ] && [ -n "$WANT" ] || { echo "no FFmpeg version or SHA-256 in tools/get-ffmpeg.sh" >&2; exit 2; }

case "$ABI" in
  arm64-v8a) ARCH=aarch64; CPU=armv8-a; TRIPLE=aarch64-linux-android; ASM=() ;;
  x86_64)    ARCH=x86_64; CPU=x86-64; TRIPLE=x86_64-linux-android; ASM=(--disable-x86asm) ;;
  *) echo "unknown ABI: $ABI" >&2; exit 2 ;;
esac
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
BIN="$TC/bin"
CC="$BIN/$TRIPLE$API-clang"
[ -x "$CC" ] || { echo "no compiler: $CC" >&2; exit 2; }
LIBS="libavcodec.so libavformat.so libavutil.so libswresample.so libswscale.so"
STAMP="$VERSION $ABI $(sha256sum "$0" "$ROOT/tools/build-ffmpeg.sh" | cut -d' ' -f1 | tr '\n' ' ')"

have=1
for l in $LIBS; do [ -f "$PREFIX/lib/$l" ] || have=0; done
if [ $have = 1 ] && [ "$(cat "$PREFIX/version.txt" 2>/dev/null)" = "$STAMP" ]; then
  echo "FFmpeg $VERSION for $ABI is there: $PREFIX"
  exit 0
fi

# the decoders of Media Playback, as tools/build-ffmpeg.sh lists them for Linux
eval "$(sed -n '/^BASE_DECODERS=(/,/^)/p' "$ROOT/tools/build-ffmpeg.sh")"
[ "${#BASE_DECODERS[@]}" -gt 50 ] || { echo "could not read the decoders of tools/build-ffmpeg.sh" >&2; exit 2; }
MEDIACODEC=(h264_mediacodec hevc_mediacodec mpeg2_mediacodec mpeg4_mediacodec vp8_mediacodec vp9_mediacodec
            av1_mediacodec aac_mediacodec amrnb_mediacodec amrwb_mediacodec mp3_mediacodec)

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
FILE="$WORK/ffmpeg-$VERSION.tar.xz"
curl -fsSL --retry 5 -o "$FILE" "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
SUM=$(sha256sum "$FILE" | cut -d' ' -f1)
echo "source archive: ffmpeg-$VERSION.tar.xz sha256=$SUM"
[ "$SUM" = "$WANT" ] || { echo "the archive's SHA-256 is not the expected $WANT (tools/get-ffmpeg.sh)" >&2; exit 3; }
tar -C "$WORK" -xJf "$FILE"
SRC="$WORK/ffmpeg-$VERSION"
[ -f "$SRC/configure" ] || { echo "unexpected archive layout" >&2; exit 3; }
cd "$SRC"
for p in "$ROOT"/tools/ffmpeg-patches/*.patch; do
  [ -f "$p" ] || continue
  if patch -p1 -N --dry-run -s < "$p" > /dev/null 2>&1; then
    patch -p1 -N -s < "$p" && echo "patch: $(basename "$p")"
  fi
done

ARGS=(--prefix="$WORK/out" --enable-cross-compile --target-os=android --arch="$ARCH" --cpu="$CPU"
  --cc="$CC" --cxx="$CC++" --nm="$BIN/llvm-nm" --ar="$BIN/llvm-ar" --ranlib="$BIN/llvm-ranlib"
  --strip="$BIN/llvm-strip" --sysroot="$TC/sysroot" "${ASM[@]}"
  --extra-ldflags="-Wl,-z,max-page-size=16384"
  --enable-jni --enable-mediacodec
  --enable-shared --disable-static --disable-programs --disable-doc
  --disable-avdevice --disable-avfilter --disable-network --disable-autodetect
  --enable-zlib --disable-encoders --disable-muxers --disable-hwaccels --disable-indevs
  --disable-outdevs --disable-filters --disable-protocols --enable-protocol=file
  --disable-decoders)
for d in "${BASE_DECODERS[@]}" "${MEDIACODEC[@]}"; do ARGS+=("--enable-decoder=$d"); done
ARGS+=(--disable-debug --enable-pic)
mkdir -p "$WORK/build"
cd "$WORK/build"
"$SRC/configure" "${ARGS[@]}" > "$WORK/configure.log" 2>&1 || { tail -40 "$WORK/configure.log"; tail -60 ffbuild/config.log 2>/dev/null; exit 4; }
grep -E '^(CONFIG_JNI|CONFIG_MEDIACODEC)=yes' ffbuild/config.mak > /dev/null \
  || { echo "configure did not take JNI and MediaCodec" >&2; exit 4; }
make -j"$(nproc)" > "$WORK/make.log" 2>&1 || { tail -60 "$WORK/make.log"; exit 5; }
make install > /dev/null 2>&1
rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/license"
for l in $LIBS; do
  [ -f "$WORK/out/lib/$l" ] || { echo "not built: $l" >&2; exit 6; }
  cp -L "$WORK/out/lib/$l" "$PREFIX/lib/"
  "$BIN/llvm-strip" --strip-unneeded "$PREFIX/lib/$l"
  soname=$("$BIN/llvm-readelf" -d "$PREFIX/lib/$l" | sed -n 's/.*(SONAME).*\[\(.*\)\].*/\1/p')
  [ "$soname" = "$l" ] || { echo "$l: its SONAME is $soname, not $l" >&2; exit 6; }
done
cp "$SRC"/COPYING.LGPLv2.1 "$SRC"/LICENSE.md "$PREFIX/license/"
printf '%s\n' "${ARGS[@]}" | sed "s|$TC|<ndk toolchain>|g; s|$WORK/out|<prefix>|" > "$PREFIX/configure.txt"
echo "$SUM" > "$PREFIX/source.sha256"
echo "$STAMP" > "$PREFIX/version.txt"
echo "decoders: $(grep -c '^CONFIG_.*_DECODER=yes' "$WORK/build/ffbuild/config.mak")"
ls -la "$PREFIX/lib"
echo "FFmpeg $VERSION for $ABI: $PREFIX"
