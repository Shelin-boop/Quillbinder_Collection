#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The test of the sync server's install script (item 165), run by linux.yml's jobs "server-ubuntu" (the Ubuntu 24.04
# runner itself, the address found by the script) and "server-debian" (a Debian 13 container with systemd as its first
# process, the address given with --address).
#
#   sudo -E tests/server/relay-run.sh ubuntu|debian <folder of the unpacked archive> <python with cryptography, blake3>
#
# The script runs from the unpacked release archive. Checked: options refused before anything is installed; an older
# relay 1.x installed (QB_RELAY_VERSION) and the server code; the service's own user, its sandbox and its one
# capability; 80/tcp, 443/tcp and 7842/udp open, 9090 closed; the firewall; the files' rights; the captive portal
# check; the printed fingerprint against the served certificate; the relay's handshake (as iroh's client does it) with
# the secret allowed in under 5 s, without it and with a wrong one denied; the log filter (lines with an address never
# reach the journal) and the relay's own journal; the update timer, the dry run and the update to the pinned version; a
# second run that keeps secret and certificate; --new-secret; users with a password (0.115.0: --add-user, --remove-user,
# --remove-code, --list-users, the questions at a terminal); --uninstall. "ok" or "FAIL" per check, then
# "<n> failure(s)"; exit 1 when a check failed. QB_RELAY_GITHUB_TOKEN (optional) only raises GitHub's request limit.
set -uo pipefail
target=${1:?ubuntu or debian}
dir=$(cd "${2:?folder of the unpacked archive}" && pwd)
py=${3:?python with cryptography and blake3}
here=$(cd "$(dirname "$0")" && pwd)
NAME=quillbinder-relay
fails=0

ok() { echo "ok    $1"; }
bad() { echo "FAIL  $1${2:+: $2}"; fails=$((fails + 1)); }
check() { local what=$1; shift; if "$@"; then ok "$what"; else bad "$what"; fi; }

if [ "$target" = debian ]; then
    sdir=/qb
    on() { docker exec -e QB_RELAY_GITHUB_TOKEN="${QB_RELAY_GITHUB_TOKEN:-}" qbdeb bash -c "$1"; }
    docker rm -f qbdeb > /dev/null 2>&1 || true
    docker run -d --name qbdeb --hostname qbdeb --privileged --cgroupns=private -e container=docker \
        --tmpfs /run --tmpfs /run/lock -v "$dir:/qb:ro" debian:13 bash -c \
        'export DEBIAN_FRONTEND=noninteractive; apt-get update -q > /dev/null && apt-get install -y -q --no-install-recommends systemd systemd-sysv dbus ca-certificates > /dev/null && exec /sbin/init' > /dev/null
    for _ in $(seq 1 150); do
        [ "$(docker exec qbdeb cat /proc/1/comm 2>/dev/null)" = systemd ] && break
        sleep 2
    done
    timeout 180 docker exec qbdeb systemctl is-system-running --wait > /dev/null 2>&1 || true
    addr=$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' qbdeb)
    echo "Debian 13 in a container: systemd $(docker exec qbdeb systemctl --version | head -1 | cut -d' ' -f2), address $addr"
    give=(--address "$addr")
else
    sdir=$dir
    on() { bash -c "$1"; }
    addr=""
    give=()
    echo "Ubuntu on the runner: systemd $(systemctl --version | head -1 | cut -d' ' -f2)"
    # (Android 0.106.0) the runner's own web server, when its image brings one, holds port 80 or 443, which the relay needs (the run
    # of 2026-12-15: "another program already uses port 80, 443 or 7842"): stopped first, as a server for the relay would have none
    for svc in nginx apache2 lighttpd caddy; do
        systemctl is-active --quiet "$svc" 2>/dev/null && { systemctl stop "$svc"; echo "the runner's $svc stopped (it held a port the relay needs)"; }
    done
    busy=$(ss -Hltnup '( sport = :80 or sport = :443 or sport = :7842 )' 2>/dev/null)
    [ -z "$busy" ] || echo "still in use before the set-up: $(echo "$busy" | tr -s ' ' | tr '\n' ';')"
fi
args="${give[*]}"

# 0.109.0 (item 402): the version the script pins is the one it updates to; the 1.x release before it (with a ready-made program
# for this processor) is installed first (read on this machine: the archive's folder here, not the container's /qb)
newest=$(sed -n 's/^RELAY_VERSION=\(v[0-9.]*\).*/\1/p' "$dir/install-relay.sh")
[ -n "$newest" ] || { echo "FAIL  install-relay.sh pins no relay version"; exit 1; }
auth=()
[ -z "${QB_RELAY_GITHUB_TOKEN:-}" ] || auth=(-H "Authorization: Bearer $QB_RELAY_GITHUB_TOKEN")
prev=$(curl -fsSL --retry 3 -H 'Accept: application/vnd.github+json' "${auth[@]}" \
        'https://api.github.com/repos/n0-computer/iroh/releases?per_page=50' \
    | jq -r --arg s "-$(uname -m)-unknown-linux-musl.tar.gz" --arg pin "$newest" '
        ($pin | ltrimstr("v") | split(".") | map(tonumber)) as $p
        | [ .[] | select(.draft == false and .prerelease == false)
              | select(.tag_name | test("^v1[.][0-9]+[.][0-9]+$")) | . as $r
              | select(any($r.assets[]; .name == "iroh-relay-" + $r.tag_name + $s and ((.digest // "") | startswith("sha256:"))))
              | .tag_name
              | select((ltrimstr("v") | split(".") | map(tonumber)) < $p) ]
        | sort_by(ltrimstr("v") | split(".") | map(tonumber))
        | last // $pin')
[ -n "${prev:-}" ] || { echo "FAIL  GitHub's list of iroh's releases (no 1.x with a program for $(uname -m))"; exit 1; }
echo "iroh-relay: installed first $prev, the pinned version is $newest"

# ---------------------------------------------------------------- options refused before anything is installed
out=$(on "bash $sdir/install-relay.sh --domain sync.example.org 2>&1"); rc=$?
check "--domain without --contact is refused, with the reason" test "$rc" != 0 -a -n "$(echo "$out" | grep -e '--contact')"
out=$(on "bash $sdir/install-relay.sh --address 300.1.2.3 2>&1"); rc=$?
check "an address that is none is refused" test "$rc" != 0 -a -n "$(echo "$out" | grep 'not an IP address')"
out=$(on "bash $sdir/install-relay.sh --frobnicate 2>&1"); rc=$?
check "an unknown option is refused" test "$rc" = 64
check "nothing was installed by them" on "! test -e /etc/$NAME && ! id qbrelay > /dev/null 2>&1"

# ---------------------------------------------------------------- the set-up
# (0.108.0: what listens on the relay's ports before the set-up, in the log: the Ubuntu runner once had one of them taken)
echo "listening before the set-up: $(on "ss -Hltnup '( sport = :80 or sport = :443 or sport = :7842 )'" 2>&1 | tr '\n' ';')"
on "QB_RELAY_VERSION=$prev bash $sdir/install-relay.sh $args" > /tmp/relay-install.log 2>&1; rc=$?
check "the set-up ends well (iroh-relay $prev)" test "$rc" = 0
[ "$rc" = 0 ] || tail -n 20 /tmp/relay-install.log
code=$(grep '^qbserver1~' /tmp/relay-install.log | tail -1)
IFS='~' read -r _ host fp secret <<< "$code"
[ -n "$addr" ] || addr=$host
check "the server code: qbserver1~<address>~<64 hex digits>~<43 characters of base64url>" \
    test -n "$(echo "$code" | grep -E '^qbserver1~[^~]+~[0-9a-f]{64}~[A-Za-z0-9_-]{43}$')"
check "the server code names the server's address ($addr)" test "$host" = "$addr"
check "the version installed is $prev" test "$(on "cat /usr/local/lib/$NAME/version")" = "$prev"
check "the script installed itself as /usr/local/sbin/$NAME" on "test -x /usr/local/sbin/$NAME"

# ---------------------------------------------------------------- the service, its sandbox, ports, firewall, files
check "the service runs and starts with the system" on "systemctl is-active --quiet $NAME && systemctl is-enabled --quiet $NAME"
pid=$(on "systemctl show -p MainPID --value $NAME")
check "it runs as its own user qbrelay" test "$(on "ps -o user= -p $pid" | tr -d ' ')" = qbrelay
check "its only capability is the one for ports below 1024 (CapEff 0x400)" \
    test "$(on "sed -n 's/^CapEff:[[:space:]]*//p' /proc/$pid/status")" = 0000000000000400
check "no new privileges, a read-only system, its home and devices hidden" on \
    "test \"\$(systemctl show $NAME -p NoNewPrivileges -p ProtectSystem -p ProtectHome -p PrivateDevices | sort | tr '\n' ' ')\" = 'NoNewPrivileges=yes PrivateDevices=yes ProtectHome=yes ProtectSystem=strict '"
check "the relay listens on 80/tcp, 443/tcp and 7842/udp" on \
    "test -n \"\$(ss -Hltn 'sport = :80')\" -a -n \"\$(ss -Hltn 'sport = :443')\" -a -n \"\$(ss -Hlun 'sport = :7842')\""
check "nothing listens on 9090 (no metrics)" on "test -z \"\$(ss -Hltn 'sport = :9090')\""
fw=$(on "ufw status verbose")
check "the firewall is on and closes what comes in by default" test -n "$(echo "$fw" | grep -x 'Status: active')" -a -n "$(echo "$fw" | grep 'Default: deny (incoming)')"
check "the firewall writes no log (no addresses in the kernel's log)" test -n "$(echo "$fw" | grep -x 'Logging: off')"
for p in 80/tcp 443/tcp 7842/udp; do
    check "the firewall opens $p for IPv4 and IPv6" test "$(echo "$fw" | grep -cE "^$p( \(v6\))? +ALLOW IN")" = 2
done
if on "command -v sshd > /dev/null"; then
    check "the firewall keeps SSH open" test -n "$(echo "$fw" | grep -E "# $NAME ssh\$")"
fi
check "the settings with the secret: root and the service only (640 root:qbrelay)" \
    test "$(on "stat -c '%a %U:%G' /etc/$NAME/relay.toml /etc/$NAME/key.pem | sort -u")" = "640 root:qbrelay"
check "the script's own settings: root only (600)" test "$(on "stat -c '%a %U' /etc/$NAME/install.conf")" = "600 root"
check "the settings: metrics off, QUIC address discovery on, the secret, the limits" on \
    "grep -qx 'enable_metrics = false' /etc/$NAME/relay.toml && grep -qx 'enable_quic_addr_discovery = true' /etc/$NAME/relay.toml && grep -q '^access.shared_token = \[\"$secret\"\]\$' /etc/$NAME/relay.toml && grep -qx 'bytes_per_second = 16384' /etc/$NAME/relay.toml"
check "the update timer is on" on "systemctl is-enabled --quiet $NAME-update.timer && systemctl is-active --quiet $NAME-update.timer"
check "security updates by themselves, a restart at 04:30" on "grep -q '\"04:30\"' /etc/apt/apt.conf.d/52$NAME"
check "the captive portal check answers 204 on port 80" test "$(curl -s -o /dev/null -w '%{http_code}' --max-time 10 "http://$addr/generate_204")" = 204

# ---------------------------------------------------------------- the certificate and the relay's handshake
served=$(echo | openssl s_client -connect "$addr:443" 2>/dev/null | openssl x509 -pubkey -noout 2>/dev/null | openssl pkey -pubin -outform DER 2>/dev/null | sha256sum | cut -d' ' -f1)
check "the fingerprint printed is the served certificate's key (openssl s_client)" test "$served" = "$fp"
check "the certificate is ECDSA P-256" test -n "$(echo | openssl s_client -connect "$addr:443" 2>/dev/null | openssl x509 -noout -text 2>/dev/null | grep 'prime256v1')"
client() { "$py" "$here/relay_check.py" "$addr" 443 "$fp" "$1"; }
r=$(client "$secret"); echo "      with the secret: $r"
check "with the secret the relay lets a device in" test "${r%% *}" = allowed
check "... and the set-up takes less than 5 s through the limits" awk -v t="$(echo "$r" | awk '{print $2}')" 'BEGIN { exit !(t != "" && t < 5) }'
r=$(client -); echo "      without a secret: $r"
check "without the secret it turns the device away" test "${r%% *}" = denied
wrong=$(head -c 32 /dev/urandom | base64 | tr '+/' '-_' | tr -d '=\n')
r=$(client "$wrong"); echo "      with a wrong secret: $r"
check "with a wrong secret it turns the device away" test "${r%% *}" = denied
r=$("$py" "$here/relay_check.py" "$addr" 443 "$(printf '%064d' 0)" "$secret")
check "a device that pins another key does not go on (the pin works)" test "${r%% *}" = pin

# ---------------------------------------------------------------- the log: no line with an address
pats=$(on "sed -n 's/^LogFilterPatterns=//p' /etc/systemd/system/$NAME.service")
check "the service has the log filter (6 patterns: addresses and device IDs)" test "$(echo "$pats" | grep -c .)" = 6
props=""
while read -r p; do [ -n "$p" ] && props+=" -p 'LogFilterPatterns=$p'"; done <<< "$pats"
on "systemd-run --quiet --wait --unit qb-log-filter-test --description 'the log filter test' $props /bin/sh -c 'echo \"qbline-A peer 203.0.113.7:443 closed\"; echo \"qbline-B from [2001:db8::7]:51234 failed\"; echo \"qbline-C remote 2001:db8:1:2:3:4:5:6 refused\"; echo \"qbline-D link fe80::1 refused\"; echo \"qbline-E mapped ::ffff:198.51.100.9 refused\"; echo \"qbline-F 2026-12-06T19:00:00.123456Z ERROR iroh_relay::server::http_server: a plain error\"; echo \"qbline-G client 3b6a27bcceb6a42d62a3a8d02a6f0d73653215771de243a63ac048a18b59da29 connected\"; echo \"qbline-H endpoint 3b6a27bcce gone\"; sleep 2'" > /dev/null 2>&1
sleep 2
# (only what the unit's own process wrote: "-u" would add systemd's lines about the unit)
seen=$(on "journalctl --no-pager -o cat _SYSTEMD_UNIT=qb-log-filter-test.service" | grep -o '^qbline-[A-H]' | sort -u | tr '\n' ' ')
check "the service's log filter keeps a line without an address and drops every line with one or with a device ID" test "$seen" = "qbline-F "
[ "$seen" = "qbline-F " ] || echo "      lines in the journal: ${seen:-none}"
rj=$(on "journalctl --no-pager -o cat -u $NAME")
check "the relay's own journal holds no IPv4 address after the test's connections" test -z "$(echo "$rj" | grep -E '[0-9]{1,3}(\.[0-9]{1,3}){3}')"
check "... and not the secret" test -z "$(echo "$rj" | grep -F -- "$secret")"

# ---------------------------------------------------------------- a second run keeps secret and certificate
on "bash $sdir/install-relay.sh" > /tmp/relay-again.log 2>&1; rc=$?
check "a second run without options ends well and prints the same server code" test "$rc" = 0 -a "$(grep '^qbserver1~' /tmp/relay-again.log | tail -1)" = "$code"

# ---------------------------------------------------------------- the update
dry=$(on "/usr/local/sbin/$NAME --update --dry-run 2>&1")
if [ "$prev" != "$newest" ]; then
    check "the timer's dry run names the update $prev to $newest" test -n "$(echo "$dry" | grep "would update iroh-relay $prev to $newest")"
    check "... and changes nothing" test "$(on "cat /usr/local/lib/$NAME/version")" = "$prev"
    upd=$(on "/usr/local/sbin/$NAME --update 2>&1"); rc=$?
    check "the update to $newest ends well and the relay runs" test "$rc" = 0 -a "$(on "cat /usr/local/lib/$NAME/version")" = "$newest"
    [ "$rc" = 0 ] || echo "$upd" | tail -n 5
    check "... the old program is kept beside it" on "test -x /usr/local/lib/$NAME/iroh-relay.old"
    r=$(client "$secret")
    check "... and lets a device with the secret in" test "${r%% *}" = allowed
else
    check "the timer's dry run: nothing newer than $newest" test -n "$(echo "$dry" | grep 'nothing to do')"
fi
check "an update when the newest runs: nothing to do" test -n "$(on "/usr/local/sbin/$NAME --update 2>&1" | grep 'nothing to do')"

# ---------------------------------------------------------------- a new secret
on "/usr/local/sbin/$NAME --new-secret" > /tmp/relay-new.log 2>&1; rc=$?
code2=$(grep '^qbserver1~' /tmp/relay-new.log | tail -1)
IFS='~' read -r _ host2 fp2 secret2 <<< "$code2"
check "--new-secret: a new secret, the same address and key" test "$rc" = 0 -a "$host2" = "$host" -a "$fp2" = "$fp" -a -n "$secret2" -a "$secret2" != "$secret"
r=$(client "$secret")
check "... the old secret is turned away" test "${r%% *}" = denied
r=$(client "$secret2")
check "... the new one gets in" test "${r%% *}" = allowed

# ---------------------------------------------------------------- a public server (item 181) and back
on "/usr/local/sbin/$NAME --public" > /tmp/relay-public.log 2>&1; rc=$?
code3=$(grep '^qbserver1~' /tmp/relay-public.log | tail -1)
check "--public ends well: the same address and key, no secret in the code" test "$rc" = 0 -a "$code3" = "qbserver1~$host~$fp~-"
[ "$rc" = 0 ] || tail -n 10 /tmp/relay-public.log
check "... the settings hold no secret, the limits stay" on "! grep -q shared_token /etc/$NAME/relay.toml && grep -qx 'bytes_per_second = 16384' /etc/$NAME/relay.toml"
r=$(client -); echo "      without a secret, public: $r"
check "... a device without a secret gets in" test "${r%% *}" = allowed
on "/usr/local/sbin/$NAME" > /tmp/relay-public2.log 2>&1; rc=$?
check "... a run without options keeps it public" test "$rc" = 0 -a "$(grep '^qbserver1~' /tmp/relay-public2.log | tail -1)" = "$code3"
out=$(on "/usr/local/sbin/$NAME --new-secret 2>&1"); rc=$?
check "... --new-secret is refused, with the reason" test "$rc" != 0 -a -n "$(echo "$out" | grep 'public server')"
on "/usr/local/sbin/$NAME --private" > /tmp/relay-private.log 2>&1; rc=$?
code4=$(grep '^qbserver1~' /tmp/relay-private.log | tail -1)
IFS='~' read -r _ host4 fp4 secret4 <<< "$code4"
check "--private makes it a private one again, with a new secret" test "$rc" = 0 -a "$host4" = "$host" -a "$fp4" = "$fp" -a ${#secret4} = 43 -a "$secret4" != "$secret2"
r=$(client -)
check "... without the secret a device is turned away" test "${r%% *}" = denied
r=$(client "$secret4")
check "... with it, it gets in" test "${r%% *}" = allowed

# ---------------------------------------------------------------- users with a password (0.115.0), beside and instead of the code
relay=/usr/local/sbin/$NAME
# the login key worked out by other means than the script's (and as Quillbinder does it): PBKDF2, HMAC-SHA-256, 600000 rounds
key_of() { "$py" -I -c 'import hashlib,sys; n,p=(a.encode() for a in sys.argv[1:3]); print(hashlib.pbkdf2_hmac("sha256", p, hashlib.sha256(b"quillbinder-login-1:"+n).digest()[:8], 600000).hex())' "$1" "$2"; }
on "printf 'the weir at dusk\n' | $relay --add-user Anna" > /tmp/relay-user1.log 2>&1; rc=$?
[ "$rc" = 0 ] || tail -n 10 /tmp/relay-user1.log
anna=$(key_of anna 'the weir at dusk')
check "--add-user ends well; its server code holds the login key of the name and the password" \
    test "$rc" = 0 -a "$(grep '^qbserver1~' /tmp/relay-user1.log | tail -1)" = "qbserver1~$host~$fp~$anna"
check "... it says what to type: the address with the fingerprint and the name, and not the password" \
    test -n "$(grep -F "Sync server:  qbserver1~$host~$fp~-" /tmp/relay-user1.log)" -a -n "$(grep -x '  User name:    anna' /tmp/relay-user1.log)" -a -z "$(grep 'the weir' /tmp/relay-user1.log)"
r=$(client "$anna"); echo "      with anna's login: $r"
check "... the user's login gets in" test "${r%% *}" = allowed
r=$(client "$secret4")
check "... the server code of before still does, too" test "${r%% *}" = allowed
r=$(client "$(key_of anna 'the weir at dawn')")
check "... another password does not" test "${r%% *}" = denied
r=$(client -)
check "... nor does a device without a login" test "${r%% *}" = denied
check "the password is nowhere on the server, the list of users is root's (600)" on \
    "! grep -rq 'the weir at dusk' /etc/$NAME /var/lib/$NAME /usr/local/lib/$NAME && test \"\$(stat -c '%a %U' /etc/$NAME/users)\" = '600 root' && test \"\$(stat -c '%a %U:%G' /etc/$NAME/relay.toml)\" = '640 root:qbrelay'"
on "$relay --add-user a.b < /dev/null" > /tmp/relay-user2.log 2>&1; rc=$?
made=$(sed -n 's/^  Password:     \([a-z0-9-]*\)$/\1/p' /tmp/relay-user2.log)
check "a user without a password typed gets one the script makes (four groups of five signs), shown once" \
    test "$rc" = 0 -a -n "$(echo "$made" | grep -E '^[a-z2-9]{5}(-[a-z2-9]{5}){3}$')"
r=$(client "$(key_of a.b "$made")")
check "... it gets in with it" test "${r%% *}" = allowed
on "printf 'another good one\n' | $relay --add-user axb" > /tmp/relay-user3.log 2>&1
check "--list-users names them all" test "$(on "$relay --list-users" | sed -n 's/^  //p' | tr '\n' ' ')" = "anna a.b axb "
for bad in "short:needs at least" "gr\303\274ne wiesen:without accents" " with a space :begin or end"; do
    out=$(on "printf '${bad%%:*}\n' | $relay --add-user ben 2>&1"); rc=$?
    check "a password that would not do is refused (${bad##*:})" test "$rc" != 0 -a -n "$(echo "$out" | grep "${bad##*:}")"
done
out=$(on "$relay --add-user 'Jo Ann' < /dev/null 2>&1"); rc=$?
check "a name with a space is refused" test "$rc" != 0 -a -n "$(echo "$out" | grep 'cannot be a user name')"
check "... and nobody was added by them" test "$(on "$relay --list-users" | sed -n 's/^  //p' | tr '\n' ' ')" = "anna a.b axb "
on "$relay --remove-user a.b" > /dev/null 2>&1; rc=$?
r=$(client "$(key_of a.b "$made")"); r2=$(client "$(key_of axb 'another good one')")
check "--remove-user shuts out that user and no other (a.b, not axb)" test "$rc" = 0 -a "${r%% *}" = denied -a "${r2%% *}" = allowed
out=$(on "$relay --remove-user nobody 2>&1"); rc=$?
check "... a name that is none is refused" test "$rc" != 0 -a -n "$(echo "$out" | grep 'there is no user')"
on "$relay --remove-code" > /dev/null 2>&1; rc=$?
r=$(client "$secret4"); r2=$(client "$anna")
check "--remove-code ends the server code, the users stay" test "$rc" = 0 -a "${r%% *}" = denied -a "${r2%% *}" = allowed
on "$relay --remove-user axb" > /dev/null 2>&1
for i in 1 2 3 4 5 6 7; do on "printf 'one of many here\n' | $relay --add-user guest$i" > /dev/null 2>&1; done
r=$(client "$(key_of guest7 'one of many here')")
check "seven users added in a row: the relay runs on (systemd's limit of five starts in ten seconds)" test "${r%% *}" = allowed
for i in 1 2 3 4 5 6 7; do on "$relay --remove-user guest$i" > /dev/null 2>&1; done
out=$(on "$relay --remove-user anna 2>&1"); rc=$?
r=$(client "$anna")
check "the last user cannot be removed, with the reason: nobody could use the server then" test "$rc" != 0 -a -n "$(echo "$out" | grep 'the only user')" -a "${r%% *}" = allowed
out=$(on "$relay --new-secret 2>&1"); rc=$?
check "a server with users alone has no server code to renew" test "$rc" != 0 -a -n "$(echo "$out" | grep 'no server code')"
on "bash $sdir/install-relay.sh" > /tmp/relay-user4.log 2>&1; rc=$?
r=$(client "$anna")
check "the set-up run again keeps the users, and prints no login" test "$rc" = 0 -a "${r%% *}" = allowed -a "$(grep '^qbserver1~' /tmp/relay-user4.log | tail -1)" = "qbserver1~$host~$fp~-"
on "$relay --public" > /tmp/relay-user5.log 2>&1; rc=$?
r=$(client -)
check "--public opens a server with users to everyone" test "$rc" = 0 -a "${r%% *}" = allowed
on "$relay --private" > /tmp/relay-user6.log 2>&1; rc=$?
r=$(client -); r2=$(client "$anna")
check "... and --private asks for the same logins again, without a server code" test "$rc" = 0 -a "${r%% *}" = denied -a "${r2%% *}" = allowed -a -z "$(on "grep 'the server code' /etc/$NAME/relay.toml")"
on "printf 'a new one for anna\n' | $relay --add-user anna" > /dev/null 2>&1; rc=$?
r=$(client "$anna"); r2=$(client "$(key_of anna 'a new one for anna')")
check "--add-user with a known name: the new password gets in, the old one no longer" test "$rc" = 0 -a "${r%% *}" = denied -a "${r2%% *}" = allowed
rj=$(on "journalctl --no-pager -o cat -u $NAME")
check "the relay's journal holds no login key" test -z "$(echo "$rj" | grep -F -e "$anna" -e "$(key_of anna 'a new one for anna')")"

# ---------------------------------------------------------------- the removal
on "/usr/local/sbin/$NAME --uninstall" > /tmp/relay-uninstall.log 2>&1; rc=$?
check "--uninstall ends well" test "$rc" = 0
check "... the service, its timer and the script are gone" on "! systemctl is-active --quiet $NAME && ! test -e /etc/systemd/system/$NAME.service && ! test -e /etc/systemd/system/$NAME-update.timer && ! test -e /usr/local/sbin/$NAME"
check "... the program, settings, secret, certificate, state and user are gone" on "! test -e /usr/local/lib/$NAME && ! test -e /etc/$NAME && ! test -e /var/lib/$NAME && ! id qbrelay > /dev/null 2>&1 && ! test -e /etc/apt/apt.conf.d/52$NAME"
fw=$(on "ufw status")
check "... the relay's firewall rules are gone (the SSH rule stays)" test -z "$(echo "$fw" | grep -E "# $NAME\$")"
check "... and port 443 is free" on "test -z \"\$(ss -Hltn 'sport = :443')\""

# ---------------------------------------------------------------- the first set-up at a terminal asks who may use the server (0.115.0)
at_terminal() { on "printf '$1' | script -qec 'bash $sdir/install-relay.sh $args' /dev/null" | tr -d '\r'; }
at_terminal '3\n1\nBen Miller\nBen\nshort\nmill on the river\nmill on the rivet\nmill on the river\nmill on the river\n' > /tmp/relay-ask.log 2>&1
code5=$(grep '^qbserver1~' /tmp/relay-ask.log | tail -1)
IFS='~' read -r _ host5 fp5 _ <<< "$code5"
client5() { "$py" "$here/relay_check.py" "$addr" 443 "$fp5" "$1"; }
check "at a terminal the set-up asks who may use the server, then for a name and twice for the password" \
    test -n "$(grep '1  only people with a user name and a password' /tmp/relay-ask.log)" -a "$code5" = "qbserver1~$host5~$fp5~$(key_of ben 'mill on the river')"
[ -n "$code5" ] || tail -n 30 /tmp/relay-ask.log
check "... it asks again after a choice, a name, or a password that will not do, and when the two passwords differ" \
    test "$(grep -o 'Your choice' /tmp/relay-ask.log | wc -l)" = 2 -a -n "$(grep 'no spaces, no accents' /tmp/relay-ask.log)" -a -n "$(grep 'needs at least 10' /tmp/relay-ask.log)" -a -n "$(grep 'not the same' /tmp/relay-ask.log)"
r=$(client5 "$(key_of ben 'mill on the river')"); r2=$(client5 -)
check "... only the login gets in" test "${r%% *}" = allowed -a "${r2%% *}" = denied
on "$relay --uninstall" > /dev/null 2>&1; rc=$?
check "... --uninstall takes the users along" on "test $rc = 0 && ! test -e /etc/$NAME"
at_terminal '2\n' > /tmp/relay-ask2.log 2>&1
fp5=$(grep '^qbserver1~' /tmp/relay-ask2.log | tail -1 | cut -d'~' -f3)
r=$(client5 -)
check "... the answer 2 makes an open server, and no password is asked for" test "${r%% *}" = allowed -a -z "$(grep 'Password for' /tmp/relay-ask2.log)"

if [ "$fails" != 0 ]; then
    echo "---- the set-up's output (last lines)"; tail -n 15 /tmp/relay-install.log
fi
[ "$target" = debian ] && docker rm -f qbdeb > /dev/null 2>&1
echo
echo "$fails failure(s)"
[ "$fails" = 0 ]
