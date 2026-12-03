#!/bin/bash
# Puts libqbkokoro, ONNX Runtime and espeak-ng's data into a staged copy of the package "Kokoro Engine" (0.100.0, item 141).
#   stage.sh <build dir> <stage dir>      (called by packaging/linux/build-addons.sh)
# Needs libqbkokoro (<build dir>/qbkokoro/libqbkokoro.so.1: built with the program when the static espeak-ng of tools/get-espeak.sh was
# there at configure time), ONNX Runtime (tools/get-onnxruntime.sh: build/onnxruntime or QB_ONNXRUNTIME_DIR) and espeak-ng's data
# (build/espeak-ng/data-min, or QB_ESPEAK_DIR). Without them: exit code 3 (left out).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$1
STAGE=$2
LIBQB=$BUILD/qbkokoro/libqbkokoro.so.1
O=${QB_ONNXRUNTIME_DIR:-$ROOT/build/onnxruntime}
ES=${QB_ESPEAK_DIR:-$ROOT/build/espeak-ng}
ORT=$(ls "$O"/lib/libonnxruntime.so.1.* 2>/dev/null | grep -v '\.debug$' | head -1 || true)
if [ ! -f "$LIBQB" ]; then
    echo "kokoro-engine: libqbkokoro is not built in $BUILD (tools/get-espeak.sh, then configure and build again)" >&2
    exit 3
fi
if [ -z "$ORT" ] || [ ! -f "$O/version.txt" ]; then
    echo "kokoro-engine: ONNX Runtime is missing (tools/get-onnxruntime.sh, then build again)" >&2
    exit 3
fi
if [ ! -f "$ES/data-min/phontab" ] || [ ! -f "$ES/version.txt" ]; then
    echo "kokoro-engine: espeak-ng's data is missing (tools/get-espeak.sh)" >&2
    exit 3
fi
L=$STAGE/payload/engine/lib
LIC=$STAGE/payload/engine/licenses
mkdir -p "$L" "$LIC" "$STAGE/payload/engine"
cp -L "$LIBQB" "$L/"
cp -L "$ORT" "$L/libonnxruntime.so.1"
strip --strip-unneeded "$L"/*.so* 2>/dev/null || true
cp -a "$ES/data-min" "$STAGE/payload/engine/espeak-ng-data"
for f in "$O"/licenses/*; do
    [ -f "$f" ] && cp "$f" "$LIC/"
done
[ -f "$O/README.txt" ] && cp "$O/README.txt" "$LIC/SOURCE-onnxruntime.txt"
# ONNX Runtime's own MIT text: the Maven Central package the pack takes the library from carries only Microsoft's
# third-party notices, so the text is the one the handwriting engine's recipe keeps (the same ONNX Runtime)
[ -f "$LIC/LICENSE-onnxruntime.txt" ] || cp "$ROOT/addons/handwriting-engine/payload/engine/licenses/LICENSE-onnxruntime.txt" "$LIC/"
cp "$ES"/licenses/* "$LIC/"
PARTS="$(cat "$O/version.txt"); $(cat "$ES/version.txt")"
VERSION=$(python3 -I -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$STAGE/manifest.json")
HOME_URL=$(sed -n 's/^set(APP_HOMEPAGE *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
cat > "$LIC/README.txt" <<TEXT
Libraries in the package "Kokoro Engine" $VERSION
=================================================

engine/lib/libqbkokoro.so.1
    Quillbinder's wrapper (engines/kokoro of the Quillbinder source, $HOME_URL; since 0.100.0 under the GNU
    General Public License 3.0 or later, as espeak-ng is part of this library): the one library the program opens. It
    holds espeak-ng, linked statically.

espeak-ng (the text to phonemes; English and German only)
    espeak-ng $(cat "$ES/version.txt"): Ubuntu 24.04's source package, unchanged but for its own patches. Licence: GPL-3.0-or-later
    (COPYING-espeak-ng.txt; the sources of the parts that have other licences are named in COPYING.UCD-espeak-ng.txt and
    COPYING.BSD2-espeak-ng.txt). The source is on the release page of this version (tools/collect-sources.py).
    engine/espeak-ng-data: its pronunciation data for English and German (the same licence).

engine/lib/libonnxruntime.so.1
    ONNX Runtime ($(cat "$O/version.txt")) by Microsoft, Microsoft's own build for Linux x64, unchanged (SOURCE-onnxruntime.txt names
    the file and its SHA-256). Licence: MIT (LICENSE-onnxruntime.txt); the notices of the parts it holds are in the other files of
    this folder that come with it.

The models are not part of the package: the settings page of Read Aloud downloads them (Kokoro-82M, Apache License 2.0).
TEXT
