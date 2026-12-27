#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the container image of Quillbinder Server (0.111.0) from a finished build of the program on Ubuntu 24.04.
#
#   nas-server/packaging/build-image.sh [--collect-only] <build folder> <folder for the result>
#   nas-server/packaging/build-image.sh --image-only <folder for the result>
#
# --collect-only stops before docker is needed, --image-only goes on from there, on another computer (release.yml: the build runs in a
# container without docker).
# The build folder is a release build with QB_BUILD_NAS_SERVER (on by itself): build-appimage/ of packaging/linux/build-appimage.sh will do.
# The result:
#   context/                                          what docker gets: the server, its parts of Qt, the licenses (root/), the Dockerfile
#   quillbinder-server-<version>-docker-image.tar.gz  the image as a file, for a NAS without internet (Image > Import) or "docker load"
#   compose.yaml, compose-de.yaml                     the text for the Docker app; it names the image in GitHub's registry
# Nothing is published here (publish-image.sh does that, after a release). QB_DOCKER_BUILD_ARGS: more arguments for "docker build" (a proxy, a network).
# A build with the test switches is refused unless QB_IMAGE_FOR_TESTS=1 is set.
set -euo pipefail

usage() { sed -n '3,16s/^# \{0,1\}//p' "$0" >&2; exit 64; }
top=$(cd "$(dirname "$0")/../.." && pwd)
version=$(sed -n 's/^set(APP_VERSION *"\(.*\)")/\1/p' "$top/CMakeLists.txt")
qt_version=$(sed -n 's/^set(QB_QT_VERSION *"\(.*\)")/\1/p' "$top/CMakeLists.txt")
qt=${QB_QT_DIR:-/opt/qt/$qt_version/gcc_64}
image=${QB_IMAGE:-ghcr.io/shelin-boop/quillbinder-server}

# ---------------------------------------------------------------- the image, from what was collected in $out/context
make_image() {
    # shellcheck disable=SC2086
    docker build --platform linux/amd64 --provenance=false --sbom=false --label "org.opencontainers.image.version=$version" ${QB_DOCKER_BUILD_ARGS:-} -t "$image:$version" -t "$image:${version%.*}" -t "$image:latest" "$out/context"
    local file=$out/quillbinder-server-$version-docker-image.tar.gz
    docker save "$image:$version" "$image:${version%.*}" "$image:latest" | gzip -n -9 > "$file.part"
    mv "$file.part" "$file"
    echo "$file"
}

mode=${1:-}
case "$mode" in --collect-only|--image-only) shift ;; *) mode=all ;; esac
if [ "$mode" = --image-only ]; then
    [ $# = 1 ] || usage
    out=$(cd "$1" && pwd)
    [ -x "$out/context/root/opt/quillbinder-server/bin/quillbinder-server" ] || { echo "no server in $out/context: run this script with --collect-only first" >&2; exit 1; }
    make_image
    exit 0
fi
[ $# = 2 ] || usage
build=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
[ -x "$build/nas-server/quillbinder-server" ] || { echo "no nas-server/quillbinder-server in $build: build the target quillbinder-server first" >&2; exit 1; }
if grep -q '^QB_TEST_SWITCHES:BOOL=ON' "$build/CMakeCache.txt" && [ "${QB_IMAGE_FOR_TESTS:-0}" != 1 ]; then
    echo "$build is a build for the tests (QB_TEST_SWITCHES): its server must not go into an image" >&2
    exit 1
fi

# ---------------------------------------------------------------- the server and its parts of Qt
rm -rf "$out/context"
app=$out/context/root/opt/quillbinder-server
mkdir -p "$app/lib" "$app/plugins/platforms" "$app/plugins/tls"
cmake --install "$build" --component nas-server --prefix "$app" --strip > /dev/null
install -m 755 "$top/nas-server/packaging/entrypoint.sh" "$app/entrypoint.sh"
printf '[Paths]\nPrefix = ..\nPlugins = plugins\n' > "$app/bin/qt.conf"
install -m 755 "$qt/plugins/platforms/libqoffscreen.so" "$app/plugins/platforms/"
install -m 755 "$qt/plugins/tls/libqopensslbackend.so" "$app/plugins/tls/"
LD_LIBRARY_PATH=$qt/lib ldd "$app/bin/quillbinder-server" "$qt/plugins/platforms/libqoffscreen.so" "$qt/plugins/tls/libqopensslbackend.so" \
    | awk -v qt="$qt/" 'index($3, qt) == 1 { print $3 }' | sort -u | while read -r lib; do
    install -m 755 "$(readlink -f "$lib")" "$app/lib/$(basename "$lib")"
done
[ -f "$app/lib/libQt6Core.so.6" ] || { echo "Qt's libraries were not found below $qt" >&2; exit 1; }

# ---------------------------------------------------------------- the licenses
# Every library that was copied must have its text in resources/licenses (the same list as the program's); Ubuntu's packages bring their own
# (/usr/share/doc/<package>/copyright).
flat=$(mktemp -d /tmp/qb-nas-licenses.XXXXXX)
trap 'rm -rf -- "$flat"' EXIT
mkdir -p "$flat/usr"
cp -r "$app/lib" "$app/plugins" "$flat/usr/"
QB_QT_DIR=$qt python3 -I "$top/tools/collect-licenses.py" --check "$flat" "$top/resources/licenses"
mkdir -p "$app/licenses"
cp "$top/LICENSE" "$top/NOTICE" "$top/THIRD-PARTY.md" "$app/licenses/"
cp -r "$top/resources/licenses/." "$app/licenses/"
cp "$top/nas-server/Dockerfile" "$out/context/Dockerfile"
# (the texts name the image by the first two numbers of the version, whatever stood there before)
for text in compose.yaml compose-de.yaml; do
    sed "s|^\( *image: .*/quillbinder-server\):.*|\1:${version%.*}|" "$top/nas-server/$text" > "$out/$text"
    grep -q "^ *image: .*/quillbinder-server:${version%.*}\$" "$out/$text" || { echo "nas-server/$text has no line with the image" >&2; exit 1; }
done
echo "collected in $out/context"
[ "$mode" = --collect-only ] || make_image
