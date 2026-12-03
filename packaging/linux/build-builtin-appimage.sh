#!/bin/bash
# Puts the program's own parts into the AppImage (0.100.0, item 145): the official add-ons that became parts of the program
# (packaging/builtin-addons.txt) are carried inside, in usr/share/<id>/builtin-addons/, and a start script (AppRun)
# installs them at the first start of this version, with a window (`<program> --install-builtin-folder`), before the program
# starts. The program does the same for itself at its start when the script did not (core/Addons.h, installBuiltin: once per
# version, a part switched off stays off, a part that is there in this or a newer version is not installed again).
#
#   packaging/linux/build-builtin-appimage.sh [AppImage build dir] [add-on packages dir]
#
# Needs: <build dir>/<Name>-<version>-<label>-x86_64.AppImage (packaging/linux/build-appimage.sh, which also fetches
# appimagetool and the runtime) and one <id>.qbpkg per id of packaging/builtin-addons.txt in the packages dir
# (packaging/linux/build-addons.sh). The AppImage is replaced by the one with the parts inside (the same file name).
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
[ -f "$IN" ] || { echo "no AppImage: $IN (packaging/linux/build-appimage.sh)" >&2; exit 1; }
for t in appimagetool-x86_64.AppImage runtime-x86_64; do
    [ -f "$TOOLS/$t" ] || { echo "missing $TOOLS/$t (packaging/linux/build-appimage.sh fetches it)" >&2; exit 1; }
done
packages=()
while read -r id; do
    case "$id" in ''|'#'*) continue ;; esac
    if [ ! -f "$ADDONS/$id.qbpkg" ]; then
        # the two parts with libraries that a local build may not have (their packs): left out with a message; the release
        # workflow stops before this when one of them was not built
        echo "left out: $id (no $ADDONS/$id.qbpkg)"
        continue
    fi
    packages+=("$ADDONS/$id.qbpkg")
done < "$ROOT/packaging/builtin-addons.txt"
[ ${#packages[@]} -gt 0 ] || { echo "no part of the program was built in $ADDONS" >&2; exit 1; }

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
(cd "$WORK" && "$IN" --appimage-extract > /dev/null)
APPDIR="$WORK/squashfs-root"
DIR="$APPDIR/usr/share/$APP_ID/builtin-addons"
mkdir -p "$DIR"
cp "${packages[@]}" "$DIR/"
# the start script: install the parts once per version, then start the program as before
rm -f "$APPDIR/AppRun"
cat > "$APPDIR/AppRun" <<SCRIPT
#!/bin/sh
# $APP_NAME: installs the program's own parts inside this AppImage at the first start of version $VERSION
# (packaging/linux/build-builtin-appimage.sh), then starts the program.
HERE=\$(dirname "\$(readlink -f "\$0")")
BIN="\$HERE/usr/bin/$APP_ID"
MARK="\${XDG_DATA_HOME:-\$HOME/.local/share}/$APP_NAME/builtin-addons-installed-$VERSION"
# a call that only asks or checks something (the version, the versions, the self-test, an install by hand) is no start:
# it runs the program as it is, and the parts come with the next real start
case "\$1" in
    --version|-v|--versions|--selftest|--help|-h|--install|--install-folder|--install-builtin-folder) ;;
    *)
        if [ ! -e "\$MARK" ]; then
            # the program writes the marker itself when the parts are installed (a failure is told in the window, tried once
            # more at the next start, then left to "Repair Parts"). QB_NO_UPDATES: this run is the AppImage's own program, also
            # when a program update is active (the update installs its own set at its start), and it is no start of that update
            QB_NO_UPDATES=1 "\$BIN" --install-builtin-folder "\$HERE/usr/share/$APP_ID/builtin-addons" > /dev/null 2>&1
        fi ;;
esac
exec "\$BIN" "\$@"
SCRIPT
chmod +x "$APPDIR/AppRun"
chmod -R a+rX "$APPDIR"
OUT="$WORK/out.AppImage"
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$TOOLS/appimagetool-x86_64.AppImage" --no-appstream \
    --comp zstd --mksquashfs-opt -Xcompression-level --mksquashfs-opt 22 \
    --runtime-file "$TOOLS/runtime-x86_64" "$APPDIR" "$OUT" > "$WORK/appimagetool.log" 2>&1 \
    || { tail -20 "$WORK/appimagetool.log"; exit 1; }
chmod +x "$OUT"
mv -f "$OUT" "$IN"
echo "Built: $IN (${#packages[@]} parts of the program inside)"
