#!/bin/bash
# rc8 (items 232, 272, 273): Live Sync over the internet in a test build. The test builds have no libqbwan (engines/qbwan, Rust: the
# release builds it into the part "wan-sync"); this script takes it from a released AppImage of the project: the AppImage is
# downloaded from the release, checked against the release's SHA256SUMS.txt, unpacked (--appimage-extract, no FUSE needed), and
# libqbwan.so is taken out of its part wan-sync.qbpkg. A test build then uses it with QB_WAN_LIB=<out>/libqbwan.so. Use a release
# whose engines/qbwan is the same as the source tree's (rc8: rc7's).
#
#   tools/get-wan-lib.sh [<release tag> [<out dir>]]     default v0.106.1-rc7 and build/qbwan-released
#
# Also keeps the AppImage there (<out>/Quillbinder.AppImage), which the system test case of item 232 runs.
set -eu
TAG=${1:-v0.106.1-rc7}
OUT=${2:-build/qbwan-released}
REPO=https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/$TAG
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
W=$(mktemp -d /tmp/qbwanlib.XXXX)
trap 'rm -rf "$W"' EXIT
curl -sfL --retry 3 -o "$W/SHA256SUMS.txt" "$REPO/SHA256SUMS.txt"
name=$(grep -E ' [^ ]*-x86_64\.AppImage$' "$W/SHA256SUMS.txt" | grep -v -- -full- | awk '{print $2}' | head -1)
[ -n "$name" ] || { echo "no AppImage in $TAG's SHA256SUMS.txt"; exit 1; }
want=$(grep -F " $name" "$W/SHA256SUMS.txt" | awk '{print $1}' | head -1)
if [ ! -f "$OUT/Quillbinder.AppImage" ] || [ "$(sha256sum "$OUT/Quillbinder.AppImage" | cut -d' ' -f1)" != "$want" ]; then
    curl -sfL --retry 3 -o "$W/app.AppImage" "$REPO/$name"
    got=$(sha256sum "$W/app.AppImage" | cut -d' ' -f1)
    [ "$got" = "$want" ] || { echo "the AppImage's SHA-256 is not the one SHA256SUMS.txt names"; exit 1; }
    mv "$W/app.AppImage" "$OUT/Quillbinder.AppImage"
    chmod +x "$OUT/Quillbinder.AppImage"
fi
(cd "$W" && "$OUT/Quillbinder.AppImage" --appimage-extract > /dev/null 2>&1)
pkg=$(find "$W/squashfs-root" -name 'wan-sync.qbpkg' | head -1)
[ -n "$pkg" ] || { echo "no wan-sync.qbpkg in $name"; exit 1; }
python3 -I - "$pkg" "$OUT" << 'PY'
import sys, zipfile, os
pkg, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(pkg) as z:
    names = [n for n in z.namelist() if n.endswith("/libqbwan.so") or n == "libqbwan.so"]
    if not names:
        sys.exit("no libqbwan.so in " + pkg)
    data = z.read(names[0])
with open(os.path.join(out, "libqbwan.so"), "wb") as f:
    f.write(data)
PY
echo "$OUT/libqbwan.so (from $name of $TAG)"
