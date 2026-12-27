#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The start of the container: finds out which user of the NAS the server works as, makes sure that this user can write into the two
# folders, and then becomes the server itself (exec, so that a stop of the container reaches the server at once).
#
#   PUID, PGID   the user and the group. Empty: the owner of the data folder; if that is root, 1000 and 1000.
#
# The server never works as root. Nothing is changed in a folder that holds something else than the server's own files.
set -eu
umask 022
program=/opt/quillbinder-server/bin/quillbinder-server

say() { printf '%s  %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$1"; }

# "user:" in the compose file: the choice is made already
[ "$(id -u)" = 0 ] || exec "$program" "$@"

number() { case "$1" in '' | *[!0-9]*) return 1 ;; esac; }

uid=${PUID:-}
gid=${PGID:-}
if [ -z "$uid" ] && [ -d /data ]; then
    uid=$(stat -c %u /data)
    [ -n "$gid" ] || gid=$(stat -c %g /data)
    [ "$uid" != 0 ] || { uid=; gid=${PGID:-}; }
fi
[ -n "$uid" ] || uid=1000
[ -n "$gid" ] || gid=$uid
if ! number "$uid" || ! number "$gid" || [ "$uid" -eq 0 ]; then
    say "PUID and PGID have to be the numbers of a user and a group of the NAS, and not 0 (root). They are \"$uid\" and \"$gid\". The server does not start."
    say "(Deutsch) PUID und PGID müssen die Nummern eines Benutzers und einer Gruppe des NAS sein, und nicht 0 (root). Der Server startet nicht."
    exit 1
fi

can_write() { setpriv --reuid="$uid" --regid="$gid" --clear-groups test -w "$1" -a -x "$1"; }

# The top folder changes its owner only when the user cannot write there and it is empty or the server's own.
for d in /data /backups; do
    [ -d "$d" ] || continue # (not connected with a folder of the NAS: the server says so)
    can_write "$d" && continue
    if [ -z "$(ls -A "$d")" ] || { [ "$d" = /data ] && [ -d /data/keys ]; }; then
        chown "$uid:$gid" "$d" || true
    fi
    can_write "$d" || {
        say "The user $uid of the group $gid cannot write into the folder $d (its owner: $(stat -c '%u, group %g' "$d")). Give this user the right to write there, or choose an empty folder."
        say "(Deutsch) Der Benutzer $uid der Gruppe $gid kann nicht in den Ordner $d schreiben (sein Besitzer: $(stat -c '%u, Gruppe %g' "$d")). Geben Sie ihm das Recht dazu, oder nehmen Sie einen leeren Ordner."
    }
done

# Another user than at the last start: the server's own files go with it (its own folders alone, whatever else lies in /data).
if [ -d /data/keys ] && [ "$(stat -c %u /data/keys)" != "$uid" ]; then
    # (encrypted: and the folders of earlier locks beside it, "encrypted 2027-01-31 12-00-00")
    for d in /data/keys /data/livesync /data/projects /data/state /data/server.lock /data/encrypted*; do
        [ ! -e "$d" ] || find "$d" ! -type l ! -user "$uid" -exec chown "$uid:$gid" {} + || true
    done
fi

say "The server works as the user $uid of the group $gid."
exec setpriv --reuid="$uid" --regid="$gid" --clear-groups --no-new-privs "$program" "$@"
