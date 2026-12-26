#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks the image file of Quillbinder Server (0.111.0) as a person would use it: loads it, starts it with each compose text beside it (only
# the two folders and the password are filled in), and looks at the container's health, its page, its log and its end.
#
#   nas-server/packaging/check-image.sh <quillbinder-server-<version>-docker-image.tar.gz>
#
# Needs docker with "compose", and that nothing else uses the server's ports. The container of the check is removed at the end; the image stays.
set -euo pipefail
file=$(cd "$(dirname "${1:?image file}")" && pwd)/$(basename "$1")
version=$(basename "$file"); version=${version#quillbinder-server-}; version=${version%-docker-image.tar.gz}
page=http://127.0.0.1:50575
work=$(mktemp -d /tmp/qb-nas-check.XXXXXX)
compose=()
end() {
    rc=$?
    if [ ${#compose[@]} -gt 0 ]; then
        [ $rc = 0 ] || "${compose[@]}" logs --no-color 2>&1 | tail -40
        "${compose[@]}" down --timeout 30 > /dev/null 2>&1 || true
    fi
    rm -rf -- "$work"
    exit $rc
}
trap end EXIT
fail() { echo "FAIL  $*"; exit 1; }

docker load -i "$file"
for text in compose.yaml compose-de.yaml; do
    echo "== $text"
    dir=$work/${text%.yaml}
    mkdir -p "$dir/data" "$dir/backups"
    chown 1234:1235 "$dir/data" "$dir/backups" 2> /dev/null || true
    sed -e "s|/volume1/docker/quillbinder/|$dir/|" -e 's|QUILLBINDER_PASSWORD: ""|QUILLBINDER_PASSWORD: "for the check"|' "$(dirname "$file")/$text" > "$dir/compose.yaml"
    [ "$(grep -c "$dir/" "$dir/compose.yaml")" = 2 ] && grep -q '"for the check"' "$dir/compose.yaml" || fail "$text has no longer the lines this check fills in"
    compose=(docker compose -p quillbinder-check -f "$dir/compose.yaml")
    # (--pull never: the image is the one from the file, by the name that the compose text gives)
    "${compose[@]}" up -d --pull never
    for _ in $(seq 60); do
        docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --health > /dev/null 2>&1 && break
        sleep 1
    done
    docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --health || fail "the server is not healthy after a minute"
    docker exec quillbinder-server /opt/quillbinder-server/bin/quillbinder-server --version | grep -F "$version" || fail "the server is not version $version"
    curl -fsS --noproxy '*' -L "$page/" | grep -q 'type="password"' || fail "the setup page does not ask for the password"
    owner=$(stat -c %u "$dir/data/keys")
    [ "$owner" != 0 ] || fail "the server works as root"
    begin=$(date +%s)
    "${compose[@]}" stop
    [ "$(docker inspect -f '{{.State.ExitCode}}' quillbinder-server)" = 0 ] || fail "the server did not end by itself when the container was stopped"
    echo "PASS  $text: healthy, the page answers, the files belong to user $owner, stopped in $(( $(date +%s) - begin )) s"
    "${compose[@]}" down > /dev/null 2>&1
    compose=()
done
