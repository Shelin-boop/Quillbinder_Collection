#!/usr/bin/env bash
# espeak-ng for libqbkokoro on Android (Android 0.100.0): the counterpart of tools/get-espeak.sh and
# packaging/windows/win-espeak.sh. The same source (Ubuntu 24.04's source package, its pins read from tools/get-espeak.sh)
# with the package's own patches in the order of debian/patches/series, the library built static with the NDK by the
# Windows build's small build file (packaging/windows/espeak/CMakeLists.txt, without its compat/ folder, which only
# stands in for POSIX headers that Android has), the text-to-phonemes part only; the compiled English and German data
# taken unchanged from Linux's espeak pack (tools/deps-packs.txt; the same on every little-endian 64-bit system).
#
#   packaging/android/android-espeak.sh <ndk folder> <abi: arm64-v8a | x86_64> <prefix>
#
# Result: <prefix>/lib/libespeak-ng.a, <prefix>/include/espeak-ng/, <prefix>/data-min/, <prefix>/licenses/, version.txt.
# Needs gh (GH_TOKEN) for Linux's pack, curl, git (git apply), cmake, ninja.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
NDK=${1:?ndk folder}
ABI=${2:?abi}
PREFIX=${3:?prefix}
API=28
L="$ROOT/tools/get-espeak.sh"
pin() { sed -n "s/^$1=//p" "$L" | head -1; }
POOL=$(pin 'POOL=${QB_ESPEAK_POOL:-' | sed 's/}$//')
POOL=${POOL:-http://archive.ubuntu.com/ubuntu/pool/main/e/espeak-ng}
VERSION=$(pin VERSION); SHA_ORIG=$(pin SHA_ORIG); SHA_DEBIAN=$(pin SHA_DEBIAN)
ORIG=$(pin ORIG); DEBIAN="espeak-ng_$VERSION.debian.tar.xz"
for v in VERSION SHA_ORIG SHA_DEBIAN ORIG; do [ -n "${!v}" ] || { echo "android-espeak: $v not found in tools/get-espeak.sh" >&2; exit 1; }; done
PACKLINE=$(awk '$1 == "espeak" { print $3, $4 }' "$ROOT/tools/deps-packs.txt" | tail -1)
PACKFILE=${PACKLINE% *}; PACKSUM=${PACKLINE#* }
[ -n "$PACKFILE" ] || { echo "android-espeak: no espeak pack in tools/deps-packs.txt" >&2; exit 1; }
STAMP="espeak-ng $VERSION static en de; android $ABI; data of $PACKFILE"
if [ "$(cat "$PREFIX/version.txt" 2>/dev/null)" = "$STAMP" ] && [ -f "$PREFIX/lib/libespeak-ng.a" ]; then
  echo "espeak-ng for $ABI is there: $PREFIX"
  exit 0
fi
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"
fetch() {  # <file> <sha256>
  curl -fsSL --retry 3 -o "$1" "$POOL/$1"
  got=$(sha256sum "$1" | cut -d' ' -f1)
  [ "$got" = "$2" ] || { echo "android-espeak: $1 has the SHA-256 $got, not the pinned $2" >&2; exit 1; }
}
fetch "$ORIG" "$SHA_ORIG"
fetch "$DEBIAN" "$SHA_DEBIAN"
mkdir src && tar -xzf "$ORIG" -C src --strip-components=1 && tar -xJf "$DEBIAN" -C src
(cd src && while read -r p; do
   case "$p" in ''|'#'*) continue ;; esac
   git apply -p1 --whitespace=nowarn "debian/patches/$p" || { echo "android-espeak: the patch $p does not apply" >&2; exit 1; }
 done < debian/patches/series)
mkdir cm && cp "$ROOT/packaging/windows/espeak/CMakeLists.txt" cm/
cmake -S cm -B b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-$API -DANDROID_STL=c++_shared -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DCMAKE_C_FLAGS="-w" -DESPEAK_SRC="$WORK/src" -DESPEAK_VERSION="${VERSION%%+*}" -DCMAKE_INSTALL_PREFIX="$WORK/install" > configure.log 2>&1 \
    || { tail -30 configure.log >&2; exit 4; }
cmake --build b
cmake --install b > /dev/null
# (audit ANDROIDFLOW-7) the public address, without a token
curl -fsSL --retry 5 --retry-all-errors -o "$WORK/$PACKFILE" \
    "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/deps-espeak-linux-$(echo "$PACKFILE" | sed 's/^espeak-linux-//; s/\.tar\.xz$//')/$PACKFILE"
echo "$PACKSUM  $WORK/$PACKFILE" | sha256sum -c --quiet || { echo "android-espeak: $PACKFILE does not match its pin" >&2; exit 1; }
mkdir linux && tar -xJf "$PACKFILE" -C linux
LP=linux; [ -d linux/espeak/data-min ] && LP=linux/espeak
rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/include" "$PREFIX/licenses"
cp "$WORK/install/lib/libespeak-ng.a" "$PREFIX/lib/"
cp -r "$WORK/install/include/espeak-ng" "$PREFIX/include/"
cp -r "$LP/data-min" "$PREFIX/"
cp "$LP"/licenses/* "$PREFIX/licenses/"
test -f "$PREFIX/data-min/phontab" && test -f "$PREFIX/data-min/en_dict" && test -f "$PREFIX/data-min/de_dict"
echo "${VERSION}" > "$PREFIX/espeak-version.txt"
echo "$STAMP" > "$PREFIX/version.txt"
echo "espeak-ng for $ABI built: $PREFIX ($VERSION; $(stat -c %s "$PREFIX/lib/libespeak-ng.a") bytes)"
