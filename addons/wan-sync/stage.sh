#!/bin/bash
# Puts libqbwan and its license list into a staged copy of the part "Live Sync over the Internet" (1.0, item 164).
#   stage.sh <build dir> <stage dir>      (called by packaging/linux/build-addons.sh)
# Needs <build dir>/qbwan (tools/build-qbwan.sh linux <build dir>/qbwan, or QB_QBWAN_DIR): without it exit code 3 (left out).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$1
STAGE=$2
Q=${QB_QBWAN_DIR:-$BUILD/qbwan}
if [ ! -f "$Q/lib/libqbwan.so" ] || [ ! -f "$Q/licenses/THIRD-PARTY-qbwan.txt" ] || [ ! -f "$Q/version.txt" ]; then
    echo "wan-sync: libqbwan is not built in $Q (tools/build-qbwan.sh linux $Q)" >&2
    exit 3
fi
L=$STAGE/payload/engine/lib
LIC=$STAGE/payload/engine/licenses
mkdir -p "$L" "$LIC"
cp -L "$Q/lib/libqbwan.so" "$L/"
cp "$Q/licenses/THIRD-PARTY-qbwan.txt" "$LIC/"
VERSION=$(python3 -I -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$STAGE/manifest.json")
HOME_URL=$(sed -n 's/^set(APP_HOMEPAGE *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
cat > "$LIC/README.txt" <<TEXT
The library in the part "Live Sync over the Internet" $VERSION
=============================================================

engine/lib/libqbwan.so
    $(cat "$Q/version.txt"): Quillbinder's WAN library (engines/qbwan of the Quillbinder source, $HOME_URL; GNU General
    Public License 3.0 or later). It holds iroh, n0's connection library, and the Rust crates it is built from, linked
    statically. THIRD-PARTY-qbwan.txt names every crate with its license and holds the license texts (MIT, Apache-2.0,
    BSD, ISC, Zlib, Unicode-3.0, CDLA-Permissive-2.0 and MPL-2.0 are the licenses allowed; the build stops at any other).
    The crates' sources are those of crates.io at the versions pinned in engines/qbwan/Cargo.lock.
TEXT
