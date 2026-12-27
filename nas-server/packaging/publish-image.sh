#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Puts the finished image of Quillbinder Server (0.111.0) into the registry that the compose texts name, so that a NAS fetches it by itself.
#
#   nas-server/packaging/publish-image.sh <quillbinder-server-<version>-docker-image.tar.gz>
#
# release.yml calls it after the release is published (job "nas-registry"), with the same file that is on the release. Three names of one
# image: <version> (0.111.0), its first two numbers (0.111, which the compose texts use: corrections come with it, the next version with new
# functions does not), and "latest". Needs a docker that is logged in there ("docker login ghcr.io").
# QB_IMAGE: another place, for a check (localhost:5000/quillbinder-server).
#
# On GitHub a new package is private until its owner makes it public, once and for good; no program can do that. While it is, this script says
# so and ends well: the release is complete, and the file can be imported on the NAS by hand.
set -euo pipefail
home=ghcr.io/shelin-boop/quillbinder-server
image=${QB_IMAGE:-$home}
file=${1:?image file}
version=$(basename "$file"); version=${version#quillbinder-server-}; version=${version%-docker-image.tar.gz}
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "no version in the name of $file" >&2; exit 64; }

docker load -i "$file"
have=$(docker image inspect -f '{{index .Config.Labels "org.opencontainers.image.version"}}' "$home:$version")
[ "$have" = "$version" ] || { echo "the image in $file says that it is version \"$have\"" >&2; exit 1; }
for tag in "$version" "${version%.*}" latest; do
    [ "$image:$tag" = "$home:$version" ] || docker tag "$home:$version" "$image:$tag"
    docker push "$image:$tag"
done

# As a NAS asks for it: without an account
case "$image" in ghcr.io/*) ;; *) exit 0 ;; esac
name=${image#ghcr.io/}
token=$(curl -sS "https://ghcr.io/token?scope=repository:$name:pull" | sed -n 's/.*"token":"\([^"]*\)".*/\1/p') || token=
code=$(curl -sS -o /dev/null -w '%{http_code}' -H "Authorization: Bearer $token" \
    -H 'Accept: application/vnd.oci.image.manifest.v1+json, application/vnd.docker.distribution.manifest.v2+json' "https://ghcr.io/v2/$name/manifests/${version%.*}") || code=000
if [ "$code" = 200 ]; then
    echo "PASS  $image:${version%.*} can be fetched without an account"
else
    echo "::warning title=The NAS server's image is not public yet::GitHub answered $code. Its owner opens the package (profile > Packages > ${name#*/}), then Package settings > Change visibility > Public. This is needed once."
fi
