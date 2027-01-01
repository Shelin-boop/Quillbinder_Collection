#!/bin/bash
# Builds the AppImage of Quillbinder Translation Server on Ubuntu 24.04 LTS, with the Qt of the program (CMakeLists.txt, QB_QT_VERSION).
#
#   tools/cloud-setup.sh; tools/get-crypto.sh; tools/get-ai-engine.sh
#   translation-server/packaging/build-appimage.sh
#
# Result: build-translation-server/Quillbinder-<version>-Linux-Translation-Server.AppImage (tools/file_names.py)
# In it: the program, Qt, the AI engine (addons/ai-engine/stage.sh: the same libraries as in the package "AI Engine"), and OpenSSL 3 for
# the download of a model: unlike the program's AppImage this one brings it, because a system may have a later OpenSSL only (Fedora). The
# connection to the devices does not use it (Botan, linked in).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
TOOLS=${TOOLS:-$ROOT/packaging/tools}
BUILD=${BUILD:-$ROOT/build-translation-server}
APPDIR=$BUILD/AppDir
ID=quillbinder-translation-server
value() { sed -n "s/^set($1 *\"\(.*\)\")/\1/p" "$ROOT/CMakeLists.txt"; }
VERSION=$(value APP_VERSION)
LABEL=$(value APP_VERSION_LABEL)
export QB_QT_DIR=${QB_QT_DIR:-/opt/qt/$(value QB_QT_VERSION)/gcc_64}
[ -x "$QB_QT_DIR/bin/qmake" ] || { echo "Qt is not in $QB_QT_DIR (tools/get-qt.sh)" >&2; exit 1; }
export APPIMAGE_EXTRACT_AND_RUN=1

# the packaging tools of the program's AppImage, at its pinned versions and sums
mkdir -p "$TOOLS"
eval "$(sed -n '/^fetch() {/,/^}/p' "$ROOT/packaging/linux/build-appimage.sh")"
eval "$(sed -n '/^fetch linuxdeploy-x86_64/,/^# -.* licenses/p' "$ROOT/packaging/linux/build-appimage.sh" | grep -v '^#')"

cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DQB_BUILD_TESTS=OFF -DQB_TEST_SWITCHES=OFF -DCMAKE_INSTALL_PREFIX=/usr \
    -DQB_QT_DIR="$QB_QT_DIR"
cmake --build "$BUILD" -j"$(nproc)" --target $ID qbai
[ -f "$BUILD/qbai/libqbai.so.1" ] || { echo "error: no AI engine (tools/get-ai-engine.sh, then again)" >&2; exit 1; }

rm -rf "$APPDIR"
install -Dm755 -s "$BUILD/translation-server/$ID" "$APPDIR/usr/bin/$ID"

export PATH="$TOOLS:$PATH" QMAKE=$QB_QT_DIR/bin/qmake
export LD_LIBRARY_PATH="$QB_QT_DIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so" EXTRA_QT_MODULES="svg;waylandclient" DISABLE_COPYRIGHT_FILES_DEPLOYMENT=1
"$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --executable "$APPDIR/usr/bin/$ID" \
    --desktop-file "$HERE/$ID.desktop" --icon-file "$ROOT/translation-server/resources/$ID.svg" --plugin qt
copy_plugin() {
    local src="$QB_QT_DIR/plugins/$1/$2"
    [ -f "$src" ] || return 0
    mkdir -p "$APPDIR/usr/plugins/$1"
    [ -f "$APPDIR/usr/plugins/$1/$2" ] && return 0
    cp "$src" "$APPDIR/usr/plugins/$1/"
    "$TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$APPDIR" --deploy-deps-only "$APPDIR/usr/plugins/$1/$2" > /dev/null
}
copy_plugin platformthemes libqxdgdesktopportal.so
copy_plugin platforms libqoffscreen.so
copy_plugin iconengines libqsvgicon.so
copy_plugin imageformats libqsvg.so
copy_plugin tls libqopensslbackend.so
for d in wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
    for f in "$QB_QT_DIR/plugins/$d"/*.so; do [ -f "$f" ] && copy_plugin "$d" "$(basename "$f")"; done
done
# what every desktop has and what is not used: the list of the program's AppImage
eval "$(sed -n '/^SYSTEM_LIBS=(/,/^)/p' "$ROOT/packaging/linux/build-appimage.sh")"
for pattern in "${SYSTEM_LIBS[@]}"; do rm -f "$APPDIR"/usr/lib/$pattern; done
rm -f "$APPDIR"/usr/plugins/imageformats/{libqtiff.so,libqmng.so,libqtga.so,libqwbmp.so,libqicns.so,libqpdf.so} "$APPDIR"/usr/lib/libQt6Pdf.so*
rm -rf "$APPDIR"/usr/plugins/networkinformation "$APPDIR/usr/translations" "$APPDIR/apprun-hooks"
find "$APPDIR/usr/plugins/tls" -type f ! -name libqopensslbackend.so -delete
rm -f "$APPDIR"/usr/lib/{libtiff.so*,libjbig.so*,libLerc.so*,libdeflate.so*,libmng.so*,liblcms2.so*}
if [ -L "$APPDIR/AppRun.wrapped" ]; then
    rm -f "$APPDIR/AppRun" "$APPDIR/AppRun.wrapped"
    ln -s "usr/bin/$ID" "$APPDIR/AppRun"
fi

# the licenses: every library of the system and of Qt has its text in resources/licenses, as in the program's AppImage
python3 -I "$ROOT/tools/collect-licenses.py" --check "$APPDIR" "$ROOT/resources/licenses"
DOC=$APPDIR/usr/share/doc/$ID
mkdir -p "$DOC/licenses"
cp -r "$ROOT/resources/licenses" "$DOC/licenses/libraries"
cp "$ROOT/LICENSE" "$ROOT/THIRD-PARTY.md" "$DOC/"

# OpenSSL 3 for the downloads (Qt opens it by name beside its own libraries)
cp -L /usr/lib/x86_64-linux-gnu/libssl.so.3 /usr/lib/x86_64-linux-gnu/libcrypto.so.3 "$APPDIR/usr/lib/"
cp /usr/share/doc/libssl3t64/copyright "$DOC/licenses/OpenSSL.txt"

# the AI engine
STAGE=$BUILD/engine-stage
rm -rf "$STAGE"
mkdir -p "$STAGE"
cp "$ROOT/addons/ai-engine/manifest.json" "$STAGE/"
"$ROOT/addons/ai-engine/stage.sh" "$BUILD" "$STAGE"
[ -f "$STAGE/payload/engine/lib/libggml-vulkan.so" ] || { echo "error: the engine has no Vulkan module: no graphics card could be used" >&2; exit 1; }
cp -r "$STAGE/payload/engine/lib" "$APPDIR/usr/lib/engine"
cp -r "$STAGE/payload/engine/licenses" "$DOC/licenses/ai-engine"

# every file finds its libraries (libvulkan is the graphics driver's side: the system's)
missing=$(find "$APPDIR/usr" -type f \( -name '*.so*' -o -path '*/bin/*' \) | while read -r f; do
    LD_LIBRARY_PATH="$APPDIR/usr/lib" ldd "$f" 2>/dev/null | grep 'not found' | grep -v 'libvulkan' | sed "s|^|$f: |" || true; done)
[ -z "$missing" ] || { echo "Missing libraries:"; echo "$missing"; exit 1; }

PNG=$ROOT/translation-server/resources/$ID-256.png
install -Dm644 "$PNG" "$APPDIR/usr/share/icons/hicolor/256x256/apps/$ID.png"
rm -f "$APPDIR/$ID.png" "$APPDIR/.DirIcon"
cp "$PNG" "$APPDIR/$ID.png"
cp "$PNG" "$APPDIR/.DirIcon"
OUT="$BUILD/Quillbinder-$VERSION-Linux-Translation-Server.AppImage"
rm -f "$OUT"
ARCH=x86_64 "$TOOLS/appimagetool-x86_64.AppImage" --no-appstream --comp zstd --mksquashfs-opt -Xcompression-level --mksquashfs-opt 22 \
    --runtime-file "$TOOLS/runtime-x86_64" "$APPDIR" "$OUT"
echo
echo "Built: $OUT"
