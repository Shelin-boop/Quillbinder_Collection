#!/usr/bin/env bash
# One Windows dependency pack, built (.github/workflows/windows-packs.yml, Windows 0.100.0). Nothing is built when a pack
# of the recipe is already published: then the pack itself is downloaded and its pin line is the SHA-256 of that file
# (audit WINwinflow-5: never the .sha256 beside it). A new pack's files go to <out dir> ("win-deps-pack.sh pack"); the
# workflow's job "publish", which runs no build code, uploads them ("win-deps-pack.sh upload").
#
#   packaging/windows/win-pack-build.sh <crypto|aiengine|onnxruntime|espeak|hunspell> <out dir>
#
# Runs in Git Bash inside MSVC's environment; GH_TOKEN (read) for the releases.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
P=$1
# (absolute: win-deps-pack.sh packs from inside the pack's folder)
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
W="$ROOT/packaging/windows"
REPO=Shelin-boop/Quillbinder_Collection
bash "$W/win-deps-pack.sh" recipe "$P"
tag=$(bash "$W/win-deps-pack.sh" tag "$P")
file=$(bash "$W/win-deps-pack.sh" file "$P")
if assets=$(gh api "repos/$REPO/releases/tags/$tag" --jq '.assets[] | "\(.name) \(.url)"' 2> "$OUT/api.err"); then
    url=$(printf '%s\n' "$assets" | awk -v f="$file" '$1 == f { print $2 }')
else
    grep -q 'Not Found' "$OUT/api.err" || { cat "$OUT/api.err" >&2; exit 1; }   # (audit WINwinpack-7) an API fault is no "missing pack"
    url=""
fi
if [ -n "$url" ]; then
    gh api -H 'Accept: application/octet-stream' "$url" > "$OUT/$file"
    echo "pack there already: $file"
    echo "pin: $P $(bash "$W/win-deps-pack.sh" hash "$P") $file $(sha256sum < "$OUT/$file" | cut -d' ' -f1)"
    rm -f "$OUT/$file"
    touch "$OUT/nothing-to-publish"
    exit 0
fi
D="$ROOT/.pack-$P"
case "$P" in
crypto) bash "$W/win-crypto.sh" "$D" ;;
aiengine) bash "$W/win-ai-engine.sh" "$D" ;;
onnxruntime) bash "$W/win-onnxruntime.sh" "$D" ;;
espeak) bash "$W/win-espeak.sh" "$D" ;;
hunspell) D="$(cygpath -u "$VCPKG_INSTALLATION_ROOT")/installed/${VCPKG_TRIPLET:-x64-windows-static-md}" ;;
*) echo "win-pack-build: unknown pack $P" >&2; exit 2 ;;
esac
bash "$W/win-deps-pack.sh" pack "$P" "$D" "$OUT"
