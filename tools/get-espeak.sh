#!/bin/bash
# Builds espeak-ng 1.51 (GPL-3.0-or-later) as a static library for libqbkokoro, the engine of Read Aloud's Kokoro (0.100.0, item 141).
#   tools/get-espeak.sh [prefix]          (default build/espeak-ng, or QB_ESPEAK_DIR)
# The prefix gets include/espeak-ng/ (the headers), lib/libespeak-ng.a (position independent, no audio output, no Sonic, no
# MBROLA, no Klatt, no speech player: only the text to phonemes), data-min/ (the data of English and German: intonations, phondata,
# phonindex, phontab, phondata-manifest, en_dict, de_dict, lang/gmw/en-US, lang/gmw/de; about 1.3 MB), licenses/ (COPYING of
# espeak-ng) and version.txt.
# The source is Ubuntu 24.04's source package espeak-ng 1.51+dfsg-12build1 (upstream's 1.51 with Ubuntu's fixes), downloaded from
# the Ubuntu archive and checked by the SHA-256 of its three files (pinned below; the same files as `apt-get source espeak-ng`
# fetches). Security: espeak-ng 1.51 is the release that CVE-2023-49990 to CVE-2023-49994 (buffer overflows and a floating-point
# exception on crafted text, fixed upstream in 1.52) were reported against. Ubuntu's security tracker lists espeak-ng in 24.04 (noble)
# as "Not affected" (not vulnerable: 1.51+dfsg-12): Debian bug 1059060 was fixed in 1.51+dfsg-12, and the pinned 1.51+dfsg-12build1 is a
# rebuild of that version, so the pinned source carries the fixes. (Checked on the web by the lead on 2026-12-03; this script cannot
# check it offline.) A newer pin must be a version at or above -12, and tools/security-watch.json watches the part. The engine also gives
# espeak-ng no more than about 1000 bytes of text per call (engines/kokoro/phonemize.cpp). The build runs in a folder of its own, takes about two minutes and needs gcc, make, autoconf, automake, libtool,
# pkg-config and dpkg-dev (apt-get installs the missing ones as root).
# As get-whisper.sh: first the ready-made pack of this recipe (tools/deps-pack.sh, pinned in tools/deps-packs.txt, built by
# .github/workflows/deps.yml), the build from source only without one (QB_DEPS_PACK=0: always).
# QB_ESPEAK_POOL changes the archive address (the tests use a file:// folder).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PREFIX=${1:-${QB_ESPEAK_DIR:-$ROOT/build/espeak-ng}}
WORK=$ROOT/build/espeak-ng-src
POOL=${QB_ESPEAK_POOL:-http://archive.ubuntu.com/ubuntu/pool/main/e/espeak-ng}
VERSION=1.51+dfsg-12build1
ORIG=espeak-ng_1.51+dfsg.orig.tar.gz
SHA_ORIG=72242d7c06a4d80f5056335977c5be1ff79ff27bb502d4d054be1803ff787fa9
DEBIAN=espeak-ng_$VERSION.debian.tar.xz
SHA_DEBIAN=ccd4411d9efe0604030c604bd7369ec19598bc4d2b6435a0782398e174c0ee54
DSC=espeak-ng_$VERSION.dsc
SHA_DSC=7d7e4f7606f1ddf3eb497a4848649eb72fc0acf70caccd9a61987f4d4444d688
STAMP="espeak-ng $VERSION static en de"

done_here() { [ "$(cat "$PREFIX/version.txt" 2>/dev/null)" = "$STAMP" ] && [ -f "$PREFIX/lib/libespeak-ng.a" ] && [ -f "$PREFIX/data-min/phontab" ]; }
if done_here; then
    echo "espeak-ng is there: $PREFIX ($VERSION)"
    exit 0
fi
if "$ROOT/tools/deps-pack.sh" fetch espeak "$PREFIX" && done_here; then
    echo "espeak-ng is there: $PREFIX ($VERSION, ready-made pack)"
    exit 0
fi
need=""
for t in gcc make autoconf automake libtoolize pkg-config dpkg-source; do command -v "$t" > /dev/null || need="$need $t"; done
if [ -n "$need" ]; then
    if [ "$(id -u)" = 0 ] && command -v apt-get > /dev/null; then
        echo "get-espeak: installing the missing tools:$need"
        DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends build-essential autoconf automake libtool pkg-config dpkg-dev > /dev/null
    else
        echo "get-espeak: missing tools:$need (apt-get install build-essential autoconf automake libtool pkg-config dpkg-dev)" >&2
        exit 1
    fi
fi
mkdir -p "$WORK"
cd "$WORK"
fetch() {  # <file> <sha256>
    [ -f "$1" ] || curl -fsSL -o "$1" "$POOL/$1"
    got=$(sha256sum "$1" | cut -d' ' -f1)
    [ "$got" = "$2" ] || { echo "get-espeak: $1 has the SHA-256 $got, not the pinned $2" >&2; rm -f "$1"; exit 1; }
}
fetch "$ORIG" "$SHA_ORIG"
fetch "$DEBIAN" "$SHA_DEBIAN"
fetch "$DSC" "$SHA_DSC"
rm -rf src && dpkg-source --no-check -x "$DSC" src > /dev/null
cd src
# the patches of the package (dpkg-source applies them); the build as the package's own rules do it, minus everything that plays sound
./autogen.sh > "$WORK/autogen.log" 2>&1 || { tail -30 "$WORK/autogen.log"; exit 1; }
CFLAGS="-O2 -fPIC" ./configure --prefix="$WORK/install" --disable-shared --enable-static --without-pcaudiolib --without-sonic \
    --without-speechplayer --without-klatt --without-mbrola --without-async > "$WORK/configure.log" 2>&1 || { tail -30 "$WORK/configure.log"; exit 1; }
make -j"${QB_JOBS:-$(nproc)}" > "$WORK/make.log" 2>&1 || { tail -40 "$WORK/make.log"; exit 1; }
LIB=$(find . -name libespeak-ng.a | head -1)
[ -n "$LIB" ] || { echo "get-espeak: the build made no libespeak-ng.a" >&2; exit 1; }
rm -rf "$PREFIX"
mkdir -p "$PREFIX/lib" "$PREFIX/include/espeak-ng" "$PREFIX/data-min/lang/gmw" "$PREFIX/licenses"
cp "$LIB" "$PREFIX/lib/"
cp src/include/espeak-ng/*.h "$PREFIX/include/espeak-ng/"
D=espeak-ng-data
for f in intonations phondata phonindex phontab phondata-manifest en_dict de_dict; do
    [ -f "$D/$f" ] || { echo "get-espeak: the build made no $D/$f" >&2; exit 1; }
    cp "$D/$f" "$PREFIX/data-min/"
done
cp "$D/lang/gmw/en-US" "$D/lang/gmw/de" "$PREFIX/data-min/lang/gmw/"
cp COPYING "$PREFIX/licenses/COPYING-espeak-ng.txt"
for f in COPYING.UCD COPYING.BSD2 COPYING.APACHE; do [ -f "$f" ] && cp "$f" "$PREFIX/licenses/$f-espeak-ng.txt"; done
echo "$STAMP" > "$PREFIX/version.txt"
echo "get-espeak: libespeak-ng.a undefined audio symbols (should be none that libqbkokoro does not link):"
nm -u "$PREFIX/lib/libespeak-ng.a" 2>/dev/null | grep -E 'pcaudio|sonic' | head -5 || true
echo "espeak-ng is in $PREFIX ($VERSION)"
