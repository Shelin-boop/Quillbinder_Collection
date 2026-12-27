#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks the image file of Quillbinder Server as a person would use it: loads it, starts it with each compose text beside it (only
# the two folders and the password are filled in), and looks at the container's health, its page, its log and its end.
#
#   nas-server/packaging/check-image.sh [--registry] <quillbinder-server-<version>-docker-image.tar.gz>
#
# --registry: once more as on a NAS that fetches the image by itself: publish-image.sh puts it into a registry of this check (a container on
# this computer), every copy of it here is removed, and the compose text (with that registry's name) has to bring it back.
# Needs docker with "compose", and that nothing else uses the server's ports. The containers of the check are removed at the end; the image stays.
set -euo pipefail
registry=
[ "${1:-}" != --registry ] || { registry=localhost:5000/quillbinder-server; shift; }
file=$(cd "$(dirname "${1:?image file}")" && pwd)/$(basename "$1")
version=$(basename "$file"); version=${version#quillbinder-server-}; version=${version%-docker-image.tar.gz}
page=http://127.0.0.1:50575
home=ghcr.io/shelin-boop/quillbinder-server
work=$(mktemp -d /tmp/qb-nas-check.XXXXXX)
compose=()
end() {
    rc=$?
    if [ ${#compose[@]} -gt 0 ]; then
        [ $rc = 0 ] || "${compose[@]}" logs --no-color 2>&1 | tail -40
        "${compose[@]}" down --timeout 30 > /dev/null 2>&1 || true
    fi
    [ -z "$registry" ] || docker rm -f -v quillbinder-check-registry > /dev/null 2>&1 || true
    rm -rf -- "$work"
    exit $rc
}
trap end EXIT
fail() { echo "FAIL  $*"; exit 1; }

healthy() {
    for _ in $(seq 60); do
        docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --health > /dev/null 2>&1 && break
        sleep 1
    done
    docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --health
}

# try <compose text> <"never": the image has to be here already; "missing": it is fetched, as docker does by itself> [another image name]
try() {
    local text=$1 pull=$2 name=${3:-$home} dir owner begin
    dir=$work/${text%.yaml}-$pull
    mkdir -p "$dir/data" "$dir/backups"
    chown 1234:1235 "$dir/data" "$dir/backups" 2> /dev/null || true
    sed -e "s|/volume1/docker/quillbinder/|$dir/|" -e 's|QUILLBINDER_PASSWORD: ""|QUILLBINDER_PASSWORD: "for the check"|' -e "s|$home:|$name:|" "$(dirname "$file")/$text" > "$dir/compose.yaml"
    [ "$(grep -c "$dir/" "$dir/compose.yaml")" = 2 ] && grep -q '"for the check"' "$dir/compose.yaml" || fail "$text has no longer the lines this check fills in"
    grep -q "^ *image: $name:${version%.*}\$" "$dir/compose.yaml" || fail "$text does not name the image of version ${version%.*}"
    compose=(docker compose -p quillbinder-check -f "$dir/compose.yaml")
    "${compose[@]}" up -d --pull "$pull"
    healthy || fail "the server is not healthy after a minute"
    docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --version | grep -F "$version" || fail "the server is not version $version"
    curl -fsS --noproxy '*' -L "$page/" | grep -q 'type="password"' || fail "the setup page does not ask for the password"
    owner=$(stat -c %u "$dir/data/keys")
    [ "$owner" != 0 ] || fail "the server works as root"
    # (0.112.0, encrypted projects) the program that reads the key file is there
    docker exec quillbinder-server smbclient --version > /dev/null || fail "smbclient does not run in the image"
    begin=$(date +%s)
    "${compose[@]}" stop
    [ "$(docker inspect -f '{{.State.ExitCode}}' quillbinder-server)" = 0 ] || fail "the server did not end by itself when the container was stopped"
    echo "PASS  $text: healthy, the page answers, the files belong to user $owner, stopped in $(( $(date +%s) - begin )) s"
    # (0.112.0) A server with locks keeps its memory off the drives (swap) from its start on: the right to that comes from the compose text. A file
    # of locks that nobody can read is enough for it, and the server has to come up with that, too.
    docker run --rm -v "$dir/data:/data" --entrypoint /bin/sh "$name:${version%.*}" -c 'mkdir -p /data/encrypted && echo "{}" > /data/encrypted/locks.json && chown -R "$(stat -c %u:%g /data/keys)" /data/encrypted'
    "${compose[@]}" start
    healthy || fail "the server is not healthy with a damaged file of locks"
    docker exec quillbinder-server grep -Eq '^VmLck:[[:space:]]+[1-9]' /proc/1/status || fail "the server's memory can be written to a drive (the lines \"ulimits\" of $text)"
    echo "PASS  $text: with locks, the server's memory stays off the drives"
    "${compose[@]}" down > /dev/null 2>&1
    compose=()
}

docker load -i "$file"
for text in compose.yaml compose-de.yaml; do
    echo "== $text"
    try "$text" never
done
[ -n "$registry" ] || exit 0

echo "== fetched from a registry"
docker run -d --name quillbinder-check-registry -p 127.0.0.1:5000:5000 registry:2 > /dev/null
for _ in $(seq 30); do curl -fsS --noproxy '*' http://127.0.0.1:5000/v2/ > /dev/null 2>&1 && break; sleep 1; done
QB_IMAGE=$registry "$(dirname "$0")/publish-image.sh" "$file"
docker image ls --format '{{.Repository}}:{{.Tag}}' | grep -E "^($registry|$home):" | xargs docker image rm > /dev/null
[ -z "$(docker image ls -q --filter "label=org.opencontainers.image.version=$version")" ] || fail "a copy of the image is still here"
try compose.yaml missing "$registry"
