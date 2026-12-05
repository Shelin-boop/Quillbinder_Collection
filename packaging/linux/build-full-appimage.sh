#!/bin/bash
# Builds the full version of the AppImage (0.60): the AppImage of packaging/linux/build-appimage.sh with every
# add-on package inside. At the first start of this version the add-ons are installed (as with
# Help > Add-ons and Updates > Install Update or Add-on), so the program comes with the commonly used audio and video formats, the
# themes, templates, writing tools and importers, and all the libraries they need.
#
#   packaging/linux/build-full-appimage.sh [AppImage build dir] [add-on packages dir]
#
# Needs: <build dir>/<Name>-<version>-<label>-x86_64.AppImage (packaging/linux/build-appimage.sh, which also
# fetches appimagetool and the runtime) and one <id>.qbpkg per folder of addons/ in the packages dir
# (packaging/linux/build-addons.sh; the media add-ons need tools/get-ffmpeg.sh).
# Result: <build dir>/<Name>-<version>-full-<label>-x86_64.AppImage
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=$(cd "${1:-$ROOT/build-appimage}" && pwd)
ADDONS=$(cd "${2:-$ROOT/dist}" && pwd)
TOOLS=${TOOLS:-$ROOT/packaging/tools}
APP_ID=$(sed -n 's/^set(APP_ID *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
APP_NAME=$(sed -n 's/^set(APP_NAME *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
VERSION=$(sed -n 's/^set(APP_VERSION *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
LABEL=$(sed -n 's/^set(APP_VERSION_LABEL *"\(.*\)")/\1/p' "$ROOT/CMakeLists.txt")
IN="$BUILD/$APP_NAME-$VERSION${LABEL:+-$LABEL}-x86_64.AppImage"
OUT="$BUILD/$APP_NAME-$VERSION-full${LABEL:+-$LABEL}-x86_64.AppImage"
[ -f "$IN" ] || { echo "no AppImage: $IN (packaging/linux/build-appimage.sh)" >&2; exit 1; }
for t in appimagetool-x86_64.AppImage runtime-x86_64; do
    [ -f "$TOOLS/$t" ] || { echo "missing $TOOLS/$t (packaging/linux/build-appimage.sh fetches it)" >&2; exit 1; }
done
# every add-on of the source that is not a part of the program (packaging/builtin-addons.txt: those are in the AppImage
# already, packaging/linux/build-builtin-appimage.sh) and not a spelling dictionary (downloaded when its language is chosen),
# nothing else (not the program update, not the media bundle, which holds two of these packages again): since 0.100.0 these
# are the extra video and audio formats and the two engine packages
packages=()
BUILTIN=$(grep -v '^#' "$ROOT/packaging/builtin-addons.txt" | tr -s ' \n' '  ')
# 0.99.0: an add-on folder with a file "may-be-missing" (the engine packages, built only where their pack is) is left out
# when its package was not built, with a message
for d in "$ROOT"/addons/*/; do
    id=$(basename "$d")
    case " $BUILTIN " in *" $id "*) continue ;; esac
    case "$id" in dictionary-*) continue ;; esac
    if [ ! -f "$ADDONS/$id.qbpkg" ] && [ -f "$d/may-be-missing" ]; then
        echo "left out: $id ($(head -1 "$d/may-be-missing"))"
        continue
    fi
    [ -f "$ADDONS/$id.qbpkg" ] || { echo "missing add-on package: $ADDONS/$id.qbpkg" >&2; exit 1; }
    packages+=("$ADDONS/$id.qbpkg")
done

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
(cd "$WORK" && "$IN" --appimage-extract > /dev/null)
APPDIR="$WORK/squashfs-root"
FULL="$APPDIR/usr/share/$APP_ID/full-addons"
mkdir -p "$FULL"
cp "${packages[@]}" "$FULL/"
cat > "$FULL/README.txt" <<TEXT
$APP_NAME $VERSION${LABEL:+ $LABEL}, full version

This AppImage is $APP_NAME with its own add-ons built in (the extra themes, the project templates, the compile
format, the scriptwriting pack, the writing tools, the importers, Media Playback, Speech Transcription and Translation
Helper: the same as in the small AppImage) and, in addition, the extra video and audio formats (H.264, H.265, AAC and
the other formats licensed under patents) and the engine packages of the AI functions and of handwriting recognition.
These are installed at the first start of this version (a window shows the progress), as
Help > Add-ons and Updates > Install Update or Add-on would install them, and can be switched off or
removed in Help > Add-ons and Updates > Add-on Manager like any other add-on. Whether a patent license is needed to use
some video and audio formats depends on the country. The licenses of every part: Help > Third-Party Licenses and the
add-ons' own license files.
TEXT
# the start script: install the packages once per version, then start the program as before
rm -f "$APPDIR/AppRun"
cat > "$APPDIR/AppRun" <<SCRIPT
#!/bin/sh
# $APP_NAME, full version: installs the add-ons inside this AppImage at the first start of
# version $VERSION (packaging/linux/build-full-appimage.sh), then starts the program.
HERE=\$(dirname "\$(readlink -f "\$0")")
BIN="\$HERE/usr/bin/$APP_ID"
BMARK="\${XDG_DATA_HOME:-\$HOME/.local/share}/$APP_NAME/builtin-addons-installed-$VERSION"
MARK="\${XDG_DATA_HOME:-\$HOME/.local/share}/$APP_NAME/full-addons-installed-$VERSION"
# 0.100.0: the program's own parts first (packaging/linux/build-builtin-appimage.sh), as in the small AppImage (0.100.1: as
# there, only on a real start, not for a call that only asks or checks, and as the AppImage's own program, QB_NO_UPDATES)
case "\$1" in
    --version|-v|--versions|--selftest|--help|-h|--install|--install-folder|--install-builtin-folder) ;;
    *)
        if [ -d "\$HERE/usr/share/$APP_ID/builtin-addons" ] && [ ! -e "\$BMARK" ]; then
            QB_NO_UPDATES=1 "\$BIN" --install-builtin-folder "\$HERE/usr/share/$APP_ID/builtin-addons" > /dev/null 2>&1
        fi ;;
esac
if [ ! -e "\$MARK" ]; then
    # one call installs every package of the folder (0.94.0): with a window (the logo, a progress bar and what is
    # going on) when there is a display, else without; the marker is written when every package installed
    if "\$BIN" --install-folder "\$HERE/usr/share/$APP_ID/full-addons" > /dev/null 2>&1; then # part of this AppImage (0.65.0)
        [ -e "\$MARK" ] || { mkdir -p "\$(dirname "\$MARK")" && : > "\$MARK"; }
    fi
fi
exec "\$BIN" "\$@"
SCRIPT
chmod +x "$APPDIR/AppRun"
# the extracted folders can come out readable by their owner only; appimagetool refuses those
chmod -R a+rX "$APPDIR"
rm -f "$OUT"
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$TOOLS/appimagetool-x86_64.AppImage" --no-appstream \
    --comp zstd --mksquashfs-opt -Xcompression-level --mksquashfs-opt 22 \
    --runtime-file "$TOOLS/runtime-x86_64" "$APPDIR" "$OUT" > "$WORK/appimagetool.log" 2>&1 \
    || { tail -20 "$WORK/appimagetool.log"; exit 1; }
echo "Built: $OUT (${#packages[@]} add-ons inside)"
