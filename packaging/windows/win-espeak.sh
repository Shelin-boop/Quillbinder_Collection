#!/usr/bin/env bash
# espeak-ng for libqbkokoro on Windows (Windows 0.100.0): the counterpart of tools/get-espeak.sh. The same source files as
# Linux (Ubuntu 24.04's source package espeak-ng 1.51+dfsg-12build1: its pins are read from tools/get-espeak.sh), the
# package's own patches applied in the order of debian/patches/series, the library built with MSVC by the project's
# small build file packaging/windows/espeak/CMakeLists.txt (static; the text-to-phonemes part only, as Linux's configure
# switches), and the compiled English and German data taken unchanged from Linux's espeak pack (tools/deps-packs.txt;
# espeak-ng's compiled data are the same on every little-endian 64-bit system, so data compiled on Linux serve Windows).
#
#   packaging/windows/win-espeak.sh <prefix>
#
# Our one change to the source: the first line of the Windows branch in espeak_ng.h and speak_lib.h gets
# "&& !defined(ESPEAK_NG_STATIC)", so that a static build marks no function for export or import (Linux hides them
# with --exclude-libs). Needs GH_TOKEN for the Linux pack (gh), curl, git (git apply), cmake, ninja, cl.
# Result: <prefix>/lib/espeak-ng.lib, <prefix>/include/espeak-ng/, <prefix>/data-min/, <prefix>/licenses/, version.txt.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PREFIX=$1
L="$ROOT/tools/get-espeak.sh"
pin() { sed -n "s/^$1=//p" "$L" | head -1; }
POOL=$(pin 'POOL=${QB_ESPEAK_POOL:-' | sed 's/}$//')
POOL=${POOL:-http://archive.ubuntu.com/ubuntu/pool/main/e/espeak-ng}
VERSION=$(pin VERSION); SHA_ORIG=$(pin SHA_ORIG); SHA_DEBIAN=$(pin SHA_DEBIAN)
ORIG=$(pin ORIG); DEBIAN="espeak-ng_$VERSION.debian.tar.xz"
for v in VERSION SHA_ORIG SHA_DEBIAN ORIG; do [ -n "${!v}" ] || { echo "win-espeak: $v not found in tools/get-espeak.sh" >&2; exit 1; }; done
PACKLINE=$(awk '$1 == "espeak" { print $3, $4 }' "$ROOT/tools/deps-packs.txt" | tail -1)
PACKFILE=${PACKLINE% *}; PACKSUM=${PACKLINE#* }
[ -n "$PACKFILE" ] || { echo "win-espeak: no espeak pack in tools/deps-packs.txt" >&2; exit 1; }
STAMP="espeak-ng $VERSION static en de; windows msvc; data of $PACKFILE"
WORK=$(mktemp -d)
cd "$WORK"
fetch() {  # <file> <sha256>
    curl -fsSL --retry 3 -o "$1" "$POOL/$1"
    got=$(sha256sum "$1" | cut -d' ' -f1)
    [ "$got" = "$2" ] || { echo "win-espeak: $1 has the SHA-256 $got, not the pinned $2" >&2; exit 1; }
}
fetch "$ORIG" "$SHA_ORIG"
fetch "$DEBIAN" "$SHA_DEBIAN"
mkdir src && tar -xzf "$ORIG" -C src --strip-components=1 && tar -xJf "$DEBIAN" -C src
cd src
while read -r p; do
    case "$p" in ''|'#'*) continue ;; esac
    git apply -p1 --whitespace=nowarn "debian/patches/$p" || { echo "win-espeak: the patch $p does not apply" >&2; exit 1; }
done < debian/patches/series
for h in espeak_ng.h speak_lib.h; do
    f=src/include/espeak-ng/$h
    n=$(grep -n '^#ifdef LIBESPEAK_NG_EXPORT' "$f" | head -1 | cut -d: -f1)
    [ -n "$n" ] && sed -n "$((n - 1))p" "$f" | tr -d '\r' | grep -qx '#if defined(_WIN32) || defined(_WIN64)' \
        || { echo "win-espeak: $h has not the expected Windows branch" >&2; exit 1; }
    sed -i "$((n - 1))s/.*/#if (defined(_WIN32) || defined(_WIN64)) \&\& !defined(ESPEAK_NG_STATIC)/" "$f"
done
cd "$WORK"
launcher=()
command -v sccache > /dev/null && launcher=(-DCMAKE_C_COMPILER_LAUNCHER=sccache)
cmake -S "$(cygpath -m "$ROOT/packaging/windows/espeak")" -B "$(cygpath -m "$WORK/b")" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=cl.exe "${launcher[@]}" -DESPEAK_SRC="$(cygpath -m "$WORK/src")" -DESPEAK_VERSION="${VERSION%%+*}" \
    -DCMAKE_INSTALL_PREFIX="$(cygpath -m "$WORK/install")"
cmake --build "$(cygpath -m "$WORK/b")"
cmake --install "$(cygpath -m "$WORK/b")"
# the compiled data of Linux's pack (checked by its pinned SHA-256)
gh release download "deps-espeak-linux-$(echo "$PACKFILE" | sed 's/^espeak-linux-//; s/\.tar\.xz$//')" \
    --repo Shelin-boop/Quillbinder_Collection -p "$PACKFILE" -D "$WORK"
echo "$PACKSUM  $WORK/$PACKFILE" | sha256sum -c --quiet || { echo "win-espeak: $PACKFILE does not match its pin" >&2; exit 1; }
mkdir linux && tar -xJf "$PACKFILE" -C linux
LP=linux; [ -d linux/espeak/data-min ] && LP=linux/espeak   # (the Linux pack keeps its files under espeak/)
rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/include" "$PREFIX/licenses"
cp "$WORK/install/lib/espeak-ng.lib" "$PREFIX/lib/"
cp -r "$WORK/install/include/espeak-ng" "$PREFIX/include/"
cp -r "$LP/data-min" "$PREFIX/"
cp "$LP"/licenses/* "$PREFIX/licenses/"
test -f "$PREFIX/data-min/phontab" && test -f "$PREFIX/data-min/en_dict" && test -f "$PREFIX/data-min/de_dict"
( cd "$PREFIX/data-min" && find . -type f | LC_ALL=C sort | xargs sha256sum ) > "$PREFIX/data-min.sha256"
echo "$STAMP" > "$PREFIX/version.txt"
rm -rf "$WORK"
echo "espeak-ng built: $PREFIX ($VERSION)"
