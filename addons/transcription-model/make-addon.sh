#!/usr/bin/env bash
# Packs the add-on "Transcription Model" from a build of the program's source (used by its entry official-addons/transcription-model.json
# on the three systems; packaging/linux/build-addons.sh and packaging/windows/win-addons.sh pack it too, with all the other add-ons).
#   addons/transcription-model/make-addon.sh <build dir> <out dir> [linux | windows-x64 | android-arm64]
# The plugin comes from <build dir>/tool-plugins (libqb-transcription-model.so; qb-transcription-model.dll on Windows; on Android
# <build dir> holds libqb-transcription-model_<abi>.so or the file the APK build names). Qt only: no other library goes in.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${1:?build dir}
OUT=${2:?out dir}
PLATFORM=${3:-linux}
mkdir -p "$OUT"
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
cp "$ROOT/addons/transcription-model/manifest.json" "$STAGE/"
cp -r "$ROOT/addons/transcription-model/payload" "$STAGE/"
mkdir -p "$STAGE/payload/plugins"
case "$PLATFORM" in
  linux)
    cp "$BUILD/tool-plugins/libqb-transcription-model.so" "$STAGE/payload/plugins/"
    strip "$STAGE/payload/plugins/libqb-transcription-model.so" 2>/dev/null || true
    python3 "$ROOT/tools/make-package.py" addon "$STAGE" "$OUT/transcription-model.qbpkg" ;;
  windows-x64)
    cp "$BUILD/tool-plugins/qb-transcription-model.dll" "$STAGE/payload/plugins/"
    python3 "$ROOT/tools/make-package.py" addon --platform windows-x64 "$STAGE" "$OUT/transcription-model-windows.qbpkg" ;;
  android-arm64)
    lib=$(ls "$BUILD"/libqb-transcription-model*.so "$BUILD"/tool-plugins/libqb-transcription-model*.so 2>/dev/null | head -n 1)
    [ -n "$lib" ] || { echo "make-addon.sh: no libqb-transcription-model*.so in $BUILD" >&2; exit 1; }
    cp "$lib" "$STAGE/payload/plugins/libqb-transcription-model.so"
    python3 "$ROOT/tools/make-package.py" addon --platform android-arm64 "$STAGE" "$OUT/transcription-model-android-arm64.qbpkg"
    # the runtime of Quillbinder for Android (the APK's), not Linux's
    rt=$(sed -n 's/^  set(APP_RUNTIME "\(android-[^"]*\)")/\1/p' "$ROOT/CMakeLists.txt" | sed -n 1p)
    python3 -I - "$OUT/transcription-model-android-arm64.qbpkg" "$rt" <<'PY'
import json, sys, zipfile
path, runtime = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(path) as z:
    items = {n: z.read(n) for n in z.namelist()}
m = json.loads(items["manifest.json"])
m["runtime"] = runtime
items["manifest.json"] = json.dumps(m, indent=2, ensure_ascii=False).encode("utf-8")
items.pop("manifest.sig", None)   # the release workflow signs the package
with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
    for n, d in items.items():
        z.writestr(n, d)
PY
    ;;
  *) echo "make-addon.sh: unknown platform $PLATFORM" >&2; exit 2 ;;
esac
