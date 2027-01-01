#!/bin/bash
# rc8 (items 232, 272, 273): Live Sync over the internet in a test build. The test builds have no libqbwan (engines/qbwan, Rust: the
# release builds it into the part "wan-sync"); this script takes it from a released AppImage of the project: the AppImage is
# downloaded from the release, checked against the release's SHA256SUMS.txt, unpacked (--appimage-extract, no FUSE needed), and
# libqbwan.so is taken out of its part wan-sync.qbpkg. A test build then uses it with QB_WAN_LIB=<out>/libqbwan.so. Use a release
# whose engines/qbwan is the same as the source tree's (rc8: rc7's).
# 0.109.0 (item 372): a release publishes only the full AppImage (`-full-` in its name), with the engines inside; the script takes
# the small AppImage where a release still has one (up to 0.107.0), else the full one, and the two engine packages from the
# release's files where it lists them, else from the full AppImage itself (its full-addons folder; the AppImage's SHA-256 covers them).
#
#   tools/get-wan-lib.sh [<release tag> [<out dir>]]     default v0.108.0-rc9 and build/qbwan-released
#   QB_GET_VOICE=1 tools/get-wan-lib.sh ...              also the voice engine (<out>/voice/libqbvoice.so.1, from the release's
#                                                         voice-engine.qbpkg) and Pocket TTS's English voice (<out>/pocket-en, the
#                                                         files resources/ai/models.json names, checked by their SHA-256)
#
#                                                         and the release's packages voice-engine.qbpkg and ai-engine.qbpkg
#
# Also keeps the AppImage there (<out>/Quillbinder.AppImage). The system test case S-F14 (item 232) uses the three files; S-F15
# the AppImage itself, the two packages and the voice:
#   QB_CS_APPIMAGE=<out>/Quillbinder.AppImage QB_CS_ENGINE_PKGS=<out>/voice-engine.qbpkg:<out>/ai-engine.qbpkg QB_CS_POCKET_DIR=<out>/pocket-en
set -eu
TAG=${1:-v0.108.0-rc9}
OUT=${2:-build/qbwan-released}
REPO=https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/$TAG
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
W=$(mktemp -d /tmp/qbwanlib.XXXX)
trap 'rm -rf "$W"' EXIT
curl -sfL --retry 3 -o "$W/SHA256SUMS.txt" "$REPO/SHA256SUMS.txt"
name=$(grep -E ' [^ ]*-x86_64\.AppImage$' "$W/SHA256SUMS.txt" | grep -v -- -full- | awk '{print $2}' | head -1)
[ -n "$name" ] || name=$(grep -E ' [^ ]*-full-[^ ]*x86_64\.AppImage$' "$W/SHA256SUMS.txt" | awk '{print $2}' | head -1)
[ -n "$name" ] || name=$(grep -E ' Quillbinder-[0-9.]+-Linux\.AppImage$' "$W/SHA256SUMS.txt" | awk '{print $2}' | head -1)   # (the names since 0.116.0)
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
[ "${QB_GET_VOICE:-0}" = 1 ] || exit 0
# (372) an engine package: from the release's files where SHA256SUMS.txt lists it, else out of the full AppImage
engine_pkg() {
    local n=$1 to=$2 sum inside
    sum=$(grep -F " $n" "$W/SHA256SUMS.txt" | awk '{print $1}' | head -1)
    if [ -n "$sum" ]; then
        if [ ! -f "$to" ] || [ "$(sha256sum "$to" | cut -d' ' -f1)" != "$sum" ]; then
            curl -sfL --retry 3 -o "$to.part" "$REPO/$n"
            [ "$(sha256sum "$to.part" | cut -d' ' -f1)" = "$sum" ] || { rm -f "$to.part"; echo "$n: not the SHA-256 SHA256SUMS.txt names"; return 1; }
            mv "$to.part" "$to"
        fi
        return 0
    fi
    inside=$(find "$W/squashfs-root" -path '*/full-addons/*' -name "$n" | head -1)
    [ -n "$inside" ] || { echo "$n: neither a file of $TAG nor inside $name"; return 1; }
    cp "$inside" "$to"
}
engine_pkg voice-engine.qbpkg "$W/voice-engine.qbpkg" || exit 1
mkdir -p "$OUT/voice"
python3 -I - "$W/voice-engine.qbpkg" "$OUT/voice" << 'PY'
import sys, zipfile, os
pkg, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(pkg) as z:
    for n in z.namelist():
        if n.startswith("payload/engine/lib/libqbvoice"):
            with open(os.path.join(out, os.path.basename(n)), "wb") as f:
                f.write(z.read(n))
PY
echo "$OUT/voice/libqbvoice.so.1"
# (S-F15) the release's two engine packages as they are, for the program's own --install
cp "$W/voice-engine.qbpkg" "$OUT/voice-engine.qbpkg"
engine_pkg ai-engine.qbpkg "$OUT/ai-engine.qbpkg" || exit 1
echo "$OUT/voice-engine.qbpkg $OUT/ai-engine.qbpkg"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$OUT/pocket-en"
python3 -I - "$ROOT/resources/ai/models.json" "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download" << 'PY' | while read -r url file sha; do
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
ms = d.get("models", d) if isinstance(d, dict) else d
m = next(x for x in ms if x.get("id") == "pocket-en")
for f in m["files"]:
    url = f.get("url") or f"{sys.argv[2]}/{m.get('release', 'models-5')}/{f.get('asset') or f['name']}"
    print(url, f["name"], f["sha256"])
PY
    t=$OUT/pocket-en/$file
    if [ -f "$t" ] && [ "$(sha256sum < "$t" | cut -d' ' -f1)" = "$sha" ]; then continue; fi
    curl -fsSL --retry 3 -o "$t.part" "$url" && [ "$(sha256sum < "$t.part" | cut -d' ' -f1)" = "$sha" ] && mv "$t.part" "$t" \
        || { echo "pocket-en: $file failed"; rm -f "$t.part"; exit 1; }
done
echo "$OUT/pocket-en"
