#!/usr/bin/env bash
# One Windows dependency pack, built and published (.github/workflows/windows-packs.yml, Windows 0.100.0): nothing is
# built when a pack of the recipe is already published; either way the pin line is printed for win-packs.txt.
#
#   packaging/windows/win-pack-build.sh <crypto|aiengine|onnxruntime|espeak|hunspell>
#
# Runs in Git Bash inside MSVC's environment; GH_TOKEN for the releases.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
P=$1
W="$ROOT/packaging/windows"
bash "$W/win-deps-pack.sh" recipe "$P"
tag=$(bash "$W/win-deps-pack.sh" tag "$P")
file=$(bash "$W/win-deps-pack.sh" file "$P")
if gh api "repos/Shelin-boop/Quillbinder_Collection/releases/tags/$tag" --jq '.assets[].name' 2> /dev/null | grep -qxF "$file"; then
    sum=$(gh release download "$tag" --repo Shelin-boop/Quillbinder_Collection -p "$file.sha256" -O - | cut -d' ' -f1)
    echo "pack there already: $file"
    echo "pin: $P $(bash "$W/win-deps-pack.sh" hash "$P") $file $sum"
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
bash "$W/win-deps-pack.sh" publish "$P" "$D"
