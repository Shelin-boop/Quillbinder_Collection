#!/bin/bash
# Puts libqbvoice and its license list into a staged copy of the package "Small Voices Engine" (0.102.0, item 199).
#   stage.sh <build dir> <stage dir>      (called by packaging/linux/build-addons.sh)
# Needs <build dir>/qbvoice (tools/build-qbvoice.sh linux <build dir>/qbvoice, or QB_QBVOICE_DIR): without it exit code 3 (left out).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$1
STAGE=$2
Q=${QB_QBVOICE_DIR:-$BUILD/qbvoice}
for f in lib/libqbvoice.so.1 lib/libqbvoice-avx2.so.1 licenses/THIRD-PARTY-qbvoice.txt licenses/LICENSE-pocket-tts.txt version.txt; do
    if [ ! -f "$Q/$f" ]; then
        echo "voice-engine: $Q/$f is missing (tools/build-qbvoice.sh linux $Q)" >&2
        exit 3
    fi
done
L=$STAGE/payload/engine/lib
LIC=$STAGE/payload/engine/licenses
mkdir -p "$L" "$LIC"
cp -L "$Q/lib/libqbvoice.so.1" "$Q/lib/libqbvoice-avx2.so.1" "$L/"
cp "$Q/licenses/THIRD-PARTY-qbvoice.txt" "$Q/licenses/LICENSE-pocket-tts.txt" "$LIC/"
VERSION=$(python3 -I -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$STAGE/manifest.json")
HOME_URL=$(sed -n 's/^set(APP_HOMEPAGE *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
cat > "$LIC/README.txt" <<TEXT
The libraries in the package "Small Voices Engine" $VERSION
===========================================================

engine/lib/libqbvoice.so.1, engine/lib/libqbvoice-avx2.so.1
    $(cat "$Q/version.txt"): the same library built twice, for every processor with SSE4.2 and for processors with AVX2.
    Quillbinder's engine of Read Aloud's small voices (engines/qbvoice of the Quillbinder source, $HOME_URL; GNU General
    Public License 3.0 or later). It holds, linked statically, the crate ptts by Gradium (Phonon's and Pocket TTS' model code,
    MIT or Apache-2.0) and the Rust crates it is built from: THIRD-PARTY-qbvoice.txt names every crate with its license and
    holds the license texts. A part of it is adapted from Kyutai's pocket-tts (MIT License, LICENSE-pocket-tts.txt).
    The crates' sources are those of crates.io at the versions pinned in engines/qbvoice/Cargo.lock.

The voices are not part of the package: the settings page of Read Aloud downloads them from Hugging Face (Pocket TTS by Kyutai,
CC BY 4.0; Phonon by Gradium, Apache License 2.0).
TEXT
