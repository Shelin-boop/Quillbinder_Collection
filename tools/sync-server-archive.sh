#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The sync server's release file (item 165): Quillbinder-<version>-Linux-Sync-Server.tar.gz in <folder>, holding exactly the
# install script, its README and the license in a folder of the same name. The same files give the same bytes
# (sorted names, fixed times and owners, gzip without a name or time). Used by the release workflows (each release
# from RC1 on carries it) and by the script's test in linux.yml, which runs the script from the unpacked archive.
#
#   tools/sync-server-archive.sh <version> <folder>      prints the archive's path
set -euo pipefail
version=${1:?version, for example 1.0.0}
out=${2:?folder}
[[ $version =~ ^[0-9]+(\.[0-9]+)+$ ]] || { echo "not a version: $version" >&2; exit 64; }
top=$(cd "$(dirname "$0")/.." && pwd)
name=Quillbinder-$version-Linux-Sync-Server   # (0.116.0: tools/file_names.py)
stage=$(mktemp -d /tmp/qb-sync-server.XXXXXX)
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage/$name" "$out"
install -m 0755 "$top/packaging/server/install-relay.sh" "$stage/$name/install-relay.sh"
install -m 0644 "$top/packaging/server/README.md" "$stage/$name/README.md"
install -m 0644 "$top/LICENSE" "$stage/$name/LICENSE"
chmod 0755 "$stage/$name"
tar --sort=name --mtime='2026-01-01 00:00:00Z' --owner=0 --group=0 --numeric-owner --format=gnu \
    -C "$stage" -cf - "$name" | gzip -n -9 > "$out/$name.tar.gz"
echo "$out/$name.tar.gz"
