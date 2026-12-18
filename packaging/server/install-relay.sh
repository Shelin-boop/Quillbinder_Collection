#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The Quillbinder sync server: sets up iroh's relay program (iroh-relay, made by n0) on a Linux server of your own, as
# the connecting server for Quillbinder's Live Sync over the internet. The server only helps two devices find each
# other; your project's text never goes through it. Debian 13, Ubuntu 24.04 and Ubuntu 26.04. README.md beside this
# script says what it does, step by step.
#
#   sudo ./install-relay.sh [--address <IP>]                     set up, or run again to update the settings
#   sudo ./install-relay.sh --domain <name> --contact <e-mail>    with a domain name and a Let's Encrypt certificate
#   sudo ./install-relay.sh ... --public                          a public server: without a secret, for everyone
#   sudo ./install-relay.sh --private                             a public server made private again (with a secret)
#   sudo ./install-relay.sh --new-secret                          a new secret (devices with the old one are shut out)
#   sudo ./install-relay.sh --uninstall                           remove everything this script set up
#   sudo quillbinder-relay --update [--dry-run]                   what the daily timer runs (the relay version this script pins)
set -euo pipefail
umask 022
export LC_ALL=C

NAME=quillbinder-relay
SVC_USER=qbrelay
LIB=/usr/local/lib/$NAME
ETC=/etc/$NAME
STATE=/var/lib/$NAME
CONF=$ETC/relay.toml
SETTINGS=$ETC/install.conf
SELF=/usr/local/sbin/$NAME
UNIT=/etc/systemd/system/$NAME.service
UPD_SERVICE=/etc/systemd/system/$NAME-update.service
UPD_TIMER=/etc/systemd/system/$NAME-update.timer
APT_CONF=/etc/apt/apt.conf.d/52$NAME
MAJOR=1                       # iroh changes its wire only with the major version: never 2.x by itself
QUIC_PORT=7842                # iroh's QUIC address discovery (iroh-relay's default port)
RELEASES="https://api.github.com/repos/n0-computer/iroh/releases?per_page=50"
DOWNLOAD=https://github.com/n0-computer/iroh/releases/download
# 0.109.0 (the audit of 2026-12-18, item 402): the relay is pinned to one version and its files' SHA-256, the same iroh-relay
# version as Live Sync's own library (engines/qbwan/Cargo.lock); the security watch follows it (tools/security-watch.json). A
# newer relay comes only with a newer copy of this script (a new sync server archive), never by itself from upstream.
RELAY_VERSION=v1.6.0
RELAY_SHA256_x86_64=273c04f3d7c1d6367276b6b08c84fc573c519233d3bfd6ae826d4b03e8d61167
RELAY_SHA256_aarch64=1085ee6a158a1aa83837e0a646e13342085581c2432191b3657bf60f953e93da
# A test may name another 1.x version to install (QB_RELAY_VERSION=v1.5.0); it is checked against GitHub's own SHA-256.
PIN=${QB_RELAY_VERSION:-$RELAY_VERSION}

say() { printf '%s\n' "$*"; }
die() { printf 'install-relay.sh: %s\n' "$*" >&2; exit 1; }

usage() {
    sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
    exit "${1:-0}"
}

# ---------------------------------------------------------------- the options

DOMAIN="" CONTACT="" ADDRESS="" PUBLIC="" MODE=install NEW_SECRET=0 DRY=0
while [ $# -gt 0 ]; do
    case "$1" in
        --domain) DOMAIN=${2:-}; shift 2 || die "--domain needs a name" ;;
        --contact) CONTACT=${2:-}; shift 2 || die "--contact needs an e-mail address" ;;
        --address) ADDRESS=${2:-}; shift 2 || die "--address needs an IP address" ;;
        --public) PUBLIC=1; shift ;;
        --private) PUBLIC=0; shift ;;
        --new-secret) NEW_SECRET=1; shift ;;
        --uninstall) MODE=uninstall; shift ;;
        --update) MODE=update; shift ;;
        --dry-run) DRY=1; shift ;;
        -h|--help) usage 0 ;;
        *) say "Unknown option: $1"; usage 64 ;;
    esac
done

# ---------------------------------------------------------------- checks

check_system() {
    [ "$(id -u)" = 0 ] || die "run it as root (sudo $0 ...)"
    [ -r /etc/os-release ] || die "this system has no /etc/os-release: only Debian 13, Ubuntu 24.04 and Ubuntu 26.04 are supported"
    local id ver
    id=$(. /etc/os-release && echo "${ID:-}")
    ver=$(. /etc/os-release && echo "${VERSION_ID:-}")
    case "$id $ver" in
        "debian 13"|"ubuntu 24.04"|"ubuntu 26.04") ;;
        *) die "this is $id $ver: only Debian 13, Ubuntu 24.04 and Ubuntu 26.04 are supported (the log filter needs systemd 253 or newer, and the script is tested on these)" ;;
    esac
    [ "$(cat /proc/1/comm 2>/dev/null)" = systemd ] || die "systemd does not run this system (process 1): the relay runs as a systemd service"
    local sd
    sd=$(systemctl --version | sed -n '1s/^systemd \([0-9]*\).*/\1/p')
    [ -n "$sd" ] && [ "$sd" -ge 253 ] || die "systemd ${sd:-?} is too old: the filter that keeps IP addresses out of the log needs 253 or newer"
    case "$(uname -m)" in
        x86_64) ARCH=x86_64 ;;
        aarch64|arm64) ARCH=aarch64 ;;
        *) die "the processor $(uname -m) is not supported (x86_64 and aarch64 are)" ;;
    esac
}

valid_domain() { [[ $1 =~ ^([A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?\.)+[A-Za-z]{2,63}$ ]]; }
valid_mail() { [[ $1 =~ ^[A-Za-z0-9._%+-]+@([A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?\.)+[A-Za-z]{2,63}$ ]]; }
valid_ipv4() {
    [[ $1 =~ ^([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})\.([0-9]{1,3})$ ]] || return 1
    local i
    for i in 1 2 3 4; do [ "${BASH_REMATCH[$i]}" -le 255 ] || return 1; done
}
valid_ipv6() { [[ $1 =~ ^[0-9A-Fa-f:.]+$ && $1 == *:* && ${#1} -le 45 ]]; }
private_ip() { [[ $1 =~ ^(10\.|127\.|192\.168\.|172\.(1[6-9]|2[0-9]|3[01])\.|100\.(6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7])\.|169\.254\.) || $1 =~ ^([Ff][CcDd]|[Ff][Ee]80|::1$) ]]; }

# the address the devices reach the server by, when it has no domain name: the source address of the default route
# (no packet is sent: "ip route get" only asks the routing table)
detect_address() {
    local a
    a=$(ip -4 route get 192.0.2.1 2>/dev/null | sed -n 's/.* src \([0-9.]*\).*/\1/p' | head -1 || true)
    [ -n "$a" ] || a=$(ip -6 route get 2001:db8::1 2>/dev/null | sed -n 's/.* src \([0-9A-Fa-f:]*\).*/\1/p' | head -1 || true)
    printf '%s' "$a"
}

# ---------------------------------------------------------------- the relay program

# the pinned release: "<tag> <url> <sha256>" (this script's own SHA-256; GitHub is not asked), or, for another
# processor or a version a test names, the release from GitHub's list with the SHA-256 GitHub lists; "<tag> - -" (built from
# its source) when it has no ready-made program for this processor
latest_release() {
    local json asset auth=() own
    own=$(eval "printf '%s' \"\${RELAY_SHA256_${ARCH}:-}\"")
    if [ "$PIN" = "$RELAY_VERSION" ] && [ -n "$own" ]; then
        printf '%s %s %s\n' "$RELAY_VERSION" "$DOWNLOAD/$RELAY_VERSION/iroh-relay-$RELAY_VERSION-${ARCH}-unknown-linux-musl.tar.gz" "$own"
        return 0
    fi
    # (a token only raises GitHub's limit of requests; the list is public)
    [ -z "${QB_RELAY_GITHUB_TOKEN:-}" ] || auth=(-H "Authorization: Bearer $QB_RELAY_GITHUB_TOKEN")
    json=$(curl -fsSL --max-time 60 --retry 3 -H 'Accept: application/vnd.github+json' "${auth[@]}" "$RELEASES") \
        || die "GitHub's list of iroh's releases cannot be read"
    asset="-${ARCH}-unknown-linux-musl.tar.gz"
    printf '%s' "$json" | jq -r --arg major "$MAJOR" --arg suffix "$asset" --arg pin "$PIN" '
        [ .[] | select(.draft == false and .prerelease == false)
              | select(.tag_name | test("^v" + $major + "[.][0-9]+[.][0-9]+$"))
              | select($pin == "" or .tag_name == $pin)
              | . as $r
              | { tag: .tag_name,
                  v: (.tag_name | ltrimstr("v") | split(".") | map(tonumber)),
                  asset: ([ $r.assets[] | select(.name == ("iroh-relay-" + $r.tag_name + $suffix)) ] | first) } ]
        | sort_by(.v)
        | ([ .[] | select(.asset != null and (.asset.digest // "" | startswith("sha256:"))) ] | last) as $ready
        | if $ready != null then "\($ready.tag) \($ready.asset.browser_download_url) \($ready.asset.digest | ltrimstr("sha256:"))"
          elif length > 0 then "\(last.tag) - -"
          else empty end'
}

# fetches (or builds) the program of <tag> into the file <out>, checked against the SHA-256 this script pins (or, for a
# version a test names, the one GitHub lists for it)
fetch_relay() {
    local tag=$1 url=$2 sum=$3 out=$4 tmp
    tmp=$(mktemp -d)
    if [ "$url" != - ]; then
        case "$url" in "$DOWNLOAD/$tag/"*) ;; *) rm -rf "$tmp"; die "unexpected download address: $url" ;; esac
        curl -fsSL --max-time 300 --retry 3 -o "$tmp/relay.tar.gz" "$url" || { rm -rf "$tmp"; die "the download of iroh-relay $tag failed"; }
        printf '%s  %s\n' "$sum" "$tmp/relay.tar.gz" | sha256sum -c --quiet - \
            || { rm -rf "$tmp"; die "iroh-relay $tag: the file's SHA-256 is not the one expected for it"; }
        tar -xzf "$tmp/relay.tar.gz" -C "$tmp" ./iroh-relay 2>/dev/null || tar -xzf "$tmp/relay.tar.gz" -C "$tmp" iroh-relay \
            || { rm -rf "$tmp"; die "iroh-relay $tag: the archive holds no program iroh-relay"; }
    else
        build_relay "${tag#v}" "$tmp"
    fi
    install -m 0755 "$tmp/iroh-relay" "$out"
    rm -rf "$tmp"
}

# n0 published no program for this processor: build it with Rust's own tools in a folder that is removed afterwards
build_relay() {
    local v=$1 dir=$2
    say "n0 published no ready-made iroh-relay $v for $ARCH: building it from its source (this can take half an hour)."
    apt-get -o DPkg::Lock::Timeout=300 install -y -q --no-install-recommends build-essential pkg-config > /dev/null
    curl --proto '=https' --tlsv1.2 -fsSL https://sh.rustup.rs -o "$dir/rustup-init.sh" || die "Rust's installer cannot be fetched"
    RUSTUP_HOME=$dir/rustup CARGO_HOME=$dir/cargo sh "$dir/rustup-init.sh" -y -q --no-modify-path --profile minimal > /dev/null
    RUSTUP_HOME=$dir/rustup CARGO_HOME=$dir/cargo "$dir/cargo/bin/cargo" install -q --locked --root "$dir/out" \
        iroh-relay --version "=$v" --features server || die "building iroh-relay $v failed"
    mv "$dir/out/bin/iroh-relay" "$dir/iroh-relay"
    rm -rf "$dir/rustup" "$dir/cargo" "$dir/out"
}

installed_version() { cat "$LIB/version" 2>/dev/null || true; }

newer() { # is version $1 newer than $2? (both "v1.2.3")
    [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "${1#v}" "${2#v}" | sort -V | tail -1)" = "${1#v}" ]
}

# the service runs and the relay answers on 443 (up to 30 s)
relay_up() {
    local i
    for i in $(seq 1 30); do
        if systemctl is-active --quiet "$NAME" && [ -n "$(ss -Hltn 'sport = :443' 2>/dev/null)" ]; then
            return 0
        fi
        sleep 1
    done
    return 1
}

# ---------------------------------------------------------------- the update (the daily timer)

update() {
    [ -f "$CONF" ] || die "the sync server is not set up here"
    check_system
    local cur line tag url sum
    cur=$(installed_version)
    line=$(latest_release) || exit 1
    [ -n "$line" ] || die "GitHub lists no iroh release $MAJOR.x"
    read -r tag url sum <<< "$line"
    if ! newer "$tag" "${cur:-v0.0.0}"; then
        say "iroh-relay ${cur:-?} is the version this script installs ($tag) or newer: nothing to do."
        return 0
    fi
    if [ "$DRY" = 1 ]; then
        say "would update iroh-relay ${cur:-?} to $tag ($([ "$url" = - ] && echo 'built from its source' || echo "$url"))"
        return 0
    fi
    say "updating iroh-relay ${cur:-?} to $tag"
    fetch_relay "$tag" "$url" "$sum" "$LIB/iroh-relay.new"
    cp -p "$LIB/iroh-relay" "$LIB/iroh-relay.old"
    mv -f "$LIB/iroh-relay.new" "$LIB/iroh-relay"
    systemctl restart "$NAME" || true
    if relay_up; then
        echo "$tag" > "$LIB/version"
        say "iroh-relay $tag runs."
    else
        mv -f "$LIB/iroh-relay.old" "$LIB/iroh-relay"
        systemctl restart "$NAME" || true
        relay_up || true
        die "iroh-relay $tag did not start: back to ${cur:-the old program}"
    fi
}

# ---------------------------------------------------------------- the pieces of the set-up

install_packages() {
    say "Installing the system's packages it needs (curl, jq, openssl, ufw, unattended-upgrades) ..."
    export DEBIAN_FRONTEND=noninteractive
    apt-get -o DPkg::Lock::Timeout=300 update -q > /dev/null
    apt-get -o DPkg::Lock::Timeout=300 install -y -q --no-install-recommends ca-certificates curl jq openssl ufw unattended-upgrades iproute2 \
        tar procps > /dev/null
}

make_user() {
    id "$SVC_USER" > /dev/null 2>&1 \
        || useradd --system --user-group --no-create-home --home-dir "$STATE" --shell /usr/sbin/nologin "$SVC_USER"
    install -d -m 0750 -o root -g "$SVC_USER" "$ETC"
    install -d -m 0755 "$LIB"
}

new_secret() { head -c 32 /dev/urandom | base64 | tr '+/' '-_' | tr -d '=\n'; }

current_secret() {
    [ -f "$CONF" ] || return 0
    sed -n 's/^access\.shared_token = \["\([A-Za-z0-9_-]*\)"\]$/\1/p' "$CONF" | head -1
}

# a self-signed ECDSA P-256 certificate for a server reached by its IP address; Quillbinder pins its key
make_cert() {
    local san=$1
    if [ -s "$ETC/cert.pem" ] && [ -s "$ETC/key.pem" ]; then
        return 0
    fi
    openssl ecparam -name prime256v1 -genkey -noout -out "$ETC/key.pem.tmp" || die "the certificate's key cannot be made"
    openssl req -new -x509 -key "$ETC/key.pem.tmp" -out "$ETC/cert.pem" -days 3650 -sha256 \
        -subj "/CN=Quillbinder sync server" -addext "subjectAltName=$san" > /dev/null 2>&1 || die "the certificate cannot be made"
    openssl pkcs8 -topk8 -nocrypt -in "$ETC/key.pem.tmp" -out "$ETC/key.pem" || die "the certificate's key cannot be written"
    rm -f "$ETC/key.pem.tmp"
    chown root:"$SVC_USER" "$ETC/key.pem" "$ETC/cert.pem"
    chmod 0640 "$ETC/key.pem"
    chmod 0644 "$ETC/cert.pem"
}

# the SHA-256 of the certificate's public key (its SubjectPublicKeyInfo): what Quillbinder pins
fingerprint() {
    openssl x509 -in "$1" -pubkey -noout | openssl pkey -pubin -outform DER | sha256sum | cut -d' ' -f1
}

write_config() {
    local secret=$1 tmp
    tmp=$(mktemp "$ETC/.relay.toml.XXXXXX")
    {
        echo "# The Quillbinder sync server (iroh-relay). Written by install-relay.sh: run it again to change it."
        if [ "$PUBLIC" = 1 ]; then
            echo "# A public server: any device may use it, within the limits below. It connects nobody by itself."
        else
            echo "# Only devices with the secret below may use this server; keep it private like a password."
            echo "access.shared_token = [\"$secret\"]"
        fi
        echo "enable_relay = true"
        echo "enable_quic_addr_discovery = true"
        echo "enable_metrics = false"
        echo
        echo "[tls]"
        if [ -n "$DOMAIN" ]; then
            echo "cert_mode = \"LetsEncrypt\""
            echo "hostname = \"$DOMAIN\""
            echo "contact = \"$CONTACT\""
            echo "prod_tls = true"
            echo "cert_dir = \"$STATE/acme\""
        else
            echo "cert_mode = \"Manual\""
            echo "manual_cert_path = \"$ETC/cert.pem\""
            echo "manual_key_path = \"$ETC/key.pem\""
        fi
        echo
        echo "# enough to find and connect two devices, far too little for a project's data"
        echo "[limits]"
        echo "accept_conn_limit = 5.0"
        echo "accept_conn_burst = 20"
        echo
        echo "[limits.client.rx]"
        echo "bytes_per_second = 16384"
        echo "max_burst_bytes = 262144"
    } > "$tmp"
    chown root:"$SVC_USER" "$tmp"
    chmod 0640 "$tmp"
    mv -f "$tmp" "$CONF"
}

write_settings() {
    ( umask 077
      printf 'DOMAIN=%q\nCONTACT=%q\nADDRESS=%q\nPUBLIC=%q\n' "$DOMAIN" "$CONTACT" "$ADDRESS" "$PUBLIC" > "$SETTINGS" )
}

# Patterns for systemd's LogFilterPatterns= (PCRE2): a log line that holds an IPv4 or IPv6 address, or an address in
# brackets, never reaches the journal. Written without backslashes and spaces, which unit files would change.
# 0.104.0: nor one that holds a device's ID: iroh writes a device's public key as 64 lowercase hexadecimal digits, and in
# short as its first 10 (iroh-base's PublicKey and fmt_short); a line with such a run of digits is dropped too.
LOG_FILTERS=(
    '~[0-9]{1,3}[.][0-9]{1,3}[.][0-9]{1,3}[.][0-9]{1,3}'
    '~[0-9A-Fa-f]{0,4}:[0-9A-Fa-f]{0,4}:[0-9A-Fa-f]{0,4}:'
    '~(^|[^0-9A-Za-z_])[0-9A-Fa-f]{0,4}::[0-9A-Fa-f]{1,4}($|[^0-9A-Za-z_])'
    '~[[][0-9A-Fa-f:.]*:[0-9A-Fa-f:.]*[]]'
    '~[0-9a-f]{64}'
    '~(^|[^0-9A-Za-z_])[0-9a-f]{10}($|[^0-9A-Za-z_])'
)

write_units() {
    {
        echo "[Unit]"
        echo "Description=Quillbinder sync server (iroh-relay)"
        echo "Documentation=https://github.com/Shelin-boop/Quillbinder_Collection/tree/main/packaging/server"
        echo "After=network-online.target"
        echo "Wants=network-online.target"
        echo
        echo "[Service]"
        echo "Type=simple"
        echo "User=$SVC_USER"
        echo "Group=$SVC_USER"
        echo "ExecStart=$LIB/iroh-relay --config-path $CONF"
        echo "WorkingDirectory=$STATE"
        echo "StateDirectory=$NAME"
        echo "StateDirectoryMode=0700"
        echo "Environment=RUST_LOG=error NO_COLOR=1"
        echo "Restart=on-failure"
        echo "RestartSec=5"
        echo "LimitNOFILE=65536"
        echo "UMask=0077"
        echo "# the sandbox: its own user, no new privileges, a read-only system, only the right to use ports below 1024"
        echo "AmbientCapabilities=CAP_NET_BIND_SERVICE"
        echo "CapabilityBoundingSet=CAP_NET_BIND_SERVICE"
        echo "NoNewPrivileges=yes"
        echo "ProtectSystem=strict"
        echo "ProtectHome=yes"
        echo "PrivateTmp=yes"
        echo "PrivateDevices=yes"
        echo "ProtectKernelTunables=yes"
        echo "ProtectKernelModules=yes"
        echo "ProtectKernelLogs=yes"
        echo "ProtectControlGroups=yes"
        echo "ProtectClock=yes"
        echo "ProtectHostname=yes"
        echo "ProtectProc=invisible"
        echo "RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX AF_NETLINK"
        echo "RestrictNamespaces=yes"
        echo "RestrictRealtime=yes"
        echo "RestrictSUIDSGID=yes"
        echo "LockPersonality=yes"
        echo "MemoryDenyWriteExecute=yes"
        echo "SystemCallArchitectures=native"
        echo "SystemCallFilter=@system-service"
        echo "SystemCallFilter=~@privileged"
        echo "# errors only, and never a line with an IP address"
        local p
        for p in "${LOG_FILTERS[@]}"; do echo "LogFilterPatterns=$p"; done
        echo
        echo "[Install]"
        echo "WantedBy=multi-user.target"
    } > "$UNIT"
    {
        echo "[Unit]"
        echo "Description=Quillbinder sync server: the iroh-relay version its install script pins"
        echo "After=network-online.target"
        echo "Wants=network-online.target"
        echo
        echo "[Service]"
        echo "Type=oneshot"
        echo "ExecStart=$SELF --update"
    } > "$UPD_SERVICE"
    {
        echo "[Unit]"
        echo "Description=Quillbinder sync server: look for a newer iroh-relay $MAJOR.x once a day"
        echo
        echo "[Timer]"
        echo "OnCalendar=daily"
        echo "RandomizedDelaySec=2h"
        echo "Persistent=true"
        echo
        echo "[Install]"
        echo "WantedBy=timers.target"
    } > "$UPD_TIMER"
    chmod 0644 "$UNIT" "$UPD_SERVICE" "$UPD_TIMER"
}

write_apt_conf() {
    {
        echo "// The Quillbinder sync server: the system's security updates by themselves, and a restart at 04:30 when one"
        echo "// needs it. Written by install-relay.sh; --uninstall removes this file."
        echo 'APT::Periodic::Update-Package-Lists "1";'
        echo 'APT::Periodic::Unattended-Upgrade "1";'
        echo 'Unattended-Upgrade::Automatic-Reboot "true";'
        echo 'Unattended-Upgrade::Automatic-Reboot-Time "04:30";'
    } > "$APT_CONF"
    chmod 0644 "$APT_CONF"
}

ssh_ports() {
    {
        command -v sshd > /dev/null 2>&1 && sshd -T 2>/dev/null | awk '$1 == "port" {print $2}'
        ss -Htlnp 2>/dev/null | awk '/"sshd/ {n = split($4, a, ":"); print a[n]}'
    } | grep -E '^[0-9]+$' | sort -un || true
}

open_firewall() {
    local p ports
    sed -i 's/^IPV6=.*/IPV6=yes/' /etc/default/ufw 2>/dev/null || true
    ports=$(ssh_ports)
    if [ -z "$ports" ] && command -v sshd > /dev/null 2>&1; then
        ports=22
    fi
    for p in $ports; do
        ufw allow "$p/tcp" comment "$NAME ssh" > /dev/null
    done
    ufw allow 80/tcp comment "$NAME" > /dev/null
    ufw allow 443/tcp comment "$NAME" > /dev/null
    ufw allow "$QUIC_PORT/udp" comment "$NAME" > /dev/null
    ufw default deny incoming > /dev/null
    ufw default allow outgoing > /dev/null
    ufw --force enable > /dev/null
    # 0.104.0: the firewall logs nothing (its log would keep the source address of every blocked packet)
    ufw logging off > /dev/null
    say "Firewall (ufw): open are 80/tcp, 443/tcp, $QUIC_PORT/udp${ports:+ and SSH ($(echo $ports | tr ' ' ','))/tcp}; everything else coming in is closed; its log is off."
}

ports_free() {
    local own="" busy
    own=$(systemctl show -p MainPID --value "$NAME" 2>/dev/null || true)
    # (0.108.0: the message names the address and the program that holds the port: ss's columns 4 and 6)
    busy=$( { ss -Hltnp 'sport = :80'; ss -Hltnp 'sport = :443'; ss -Hlunp "sport = :$QUIC_PORT"; } 2>/dev/null \
            | grep -v "pid=${own:-x}," || true)
    [ -z "$busy" ] || die "another program already uses port 80, 443 or $QUIC_PORT, which the relay needs: $(echo "$busy" | awk '{print $4, $6}' | sort -u | tr '\n' ';')"
}

server_code() {
    local host fp
    if [ -n "$DOMAIN" ]; then host=$DOMAIN fp=-; else host=$ADDRESS fp=$(fingerprint "$ETC/cert.pem"); fi
    printf 'qbserver1~%s~%s~%s' "$host" "$fp" "$([ "$PUBLIC" = 1 ] && printf -- - || current_secret)"
}

report() {
    say ""
    say "The Quillbinder sync server runs (iroh-relay $(installed_version))."
    if [ -n "$DOMAIN" ]; then
        say "  Address:     $DOMAIN (a Let's Encrypt certificate; the first one comes with the first connection)"
    else
        say "  Address:     $ADDRESS"
        say "  Fingerprint: $(fingerprint "$ETC/cert.pem")"
    fi
    say ""
    say "The server code: paste it once into Quillbinder's Live Sync settings on the device that shares the project."
    if [ "$PUBLIC" = 1 ]; then
        say "This is a public server: it has no secret, and the code may be known to everyone."
    else
        say "It holds the server's secret: keep it private like a password."
    fi
    say ""
    say "$(server_code)"
    say ""
}

# ---------------------------------------------------------------- set-up, new secret, removal

install_all() {
    check_system
    # the settings of an earlier run stay when neither --domain nor --address is given; a public server stays public and
    # a private one private until --private or --public says otherwise
    local want=$PUBLIC
    if [ -f "$SETTINGS" ]; then
        local c=$CONTACT d=$DOMAIN a=$ADDRESS
        # shellcheck disable=SC1090
        . "$SETTINGS"
        if [ -n "$d$a" ]; then
            DOMAIN=$d CONTACT=$c ADDRESS=$a
        elif [ -n "$c" ]; then
            CONTACT=$c
        fi
    fi
    PUBLIC=${want:-${PUBLIC:-0}}
    [ "$PUBLIC" = 0 ] || [ "$NEW_SECRET" = 0 ] || die "a public server has no secret: --new-secret goes with --private"
    if [ -n "$DOMAIN" ]; then
        valid_domain "$DOMAIN" || die "\"$DOMAIN\" is not a domain name"
        [ -n "$CONTACT" ] || die "--domain needs --contact <e-mail>: Let's Encrypt writes there before a certificate runs out"
        valid_mail "$CONTACT" || die "\"$CONTACT\" is not an e-mail address"
        [ -z "$ADDRESS" ] || die "give --domain or --address, not both"
    else
        [ -z "$CONTACT" ] || die "--contact goes with --domain"
        [ -z "$ADDRESS" ] || valid_ipv4 "$ADDRESS" || valid_ipv6 "$ADDRESS" || die "\"$ADDRESS\" is not an IP address"
    fi
    install_packages
    if [ -z "$DOMAIN" ]; then
        [ -n "$ADDRESS" ] || ADDRESS=$(detect_address)
        [ -n "$ADDRESS" ] || die "the server's address cannot be found: give it with --address <IP>"
        valid_ipv4 "$ADDRESS" || valid_ipv6 "$ADDRESS" || die "\"$ADDRESS\" is not an IP address"
        if private_ip "$ADDRESS"; then
            say "Note: $ADDRESS is an address of a local network. Devices on the internet need the server's public address:"
            say "      run the script again with --address <public IP> if this is not the one they reach it by."
        fi
    fi
    ports_free
    make_user
    local line tag url sum secret
    # (a second run keeps the relay that is there; a newer one comes with --update, which keeps the old one beside it; a test
    # names a version with QB_RELAY_VERSION)
    if [ ! -x "$LIB/iroh-relay" ] || [ -n "${QB_RELAY_VERSION:-}" ]; then
        line=$(latest_release) || exit 1
        [ -n "$line" ] || die "GitHub lists no iroh release $MAJOR.x${PIN:+ named $PIN}"
        read -r tag url sum <<< "$line"
        say "Fetching iroh-relay $tag ..."
        fetch_relay "$tag" "$url" "$sum" "$LIB/iroh-relay.new"
        mv -f "$LIB/iroh-relay.new" "$LIB/iroh-relay"
        echo "$tag" > "$LIB/version"
    fi
    install -m 0755 "$0" "$SELF.new" && mv -f "$SELF.new" "$SELF"
    if [ -z "$DOMAIN" ]; then
        make_cert "IP:$ADDRESS"
    else
        install -d -m 0700 -o "$SVC_USER" -g "$SVC_USER" "$STATE" "$STATE/acme"
    fi
    secret=$(current_secret)
    [ -n "$secret" ] && [ "$NEW_SECRET" = 0 ] || secret=$(new_secret) # (a public server's settings do not hold it)
    write_config "$secret"
    write_settings
    write_units
    write_apt_conf
    open_firewall
    systemctl daemon-reload
    systemctl enable --quiet "$NAME" "$NAME-update.timer"
    systemctl restart "$NAME"
    systemctl restart "$NAME-update.timer"
    relay_up || die "the relay did not start: see \"journalctl -u $NAME\" and \"systemctl status $NAME\""
    report
}

renew_secret() {
    [ -f "$CONF" ] || die "the sync server is not set up here: run the script without --new-secret first"
    check_system
    # shellcheck disable=SC1090
    . "$SETTINGS"
    [ "${PUBLIC:-0}" = 0 ] || die "this is a public server: it has no secret (--private makes it a private one)"
    write_config "$(new_secret)"
    systemctl restart "$NAME"
    relay_up || die "the relay did not start again: see \"journalctl -u $NAME\""
    say "A new secret is in place: devices that know only the old one can no longer use this server."
    report
}

uninstall_all() {
    [ "$(id -u)" = 0 ] || die "run it as root (sudo $0 --uninstall)"
    systemctl disable --now --quiet "$NAME-update.timer" 2>/dev/null || true
    systemctl disable --now --quiet "$NAME" 2>/dev/null || true
    rm -f "$UNIT" "$UPD_SERVICE" "$UPD_TIMER" "$APT_CONF" "$SELF"
    systemctl daemon-reload
    if command -v ufw > /dev/null 2>&1; then
        local n
        # the relay's own rules go; the SSH rule stays, so that the server stays reachable
        while n=$(ufw status numbered 2>/dev/null | sed -n "s/^\[ *\([0-9]*\)\].*# $NAME\$/\1/p" | tail -1); [ -n "$n" ]; do
            ufw --force delete "$n" > /dev/null
        done
    fi
    rm -rf "$LIB" "$ETC" "$STATE"
    if id "$SVC_USER" > /dev/null 2>&1; then userdel "$SVC_USER" 2>/dev/null || true; fi
    if getent group "$SVC_USER" > /dev/null 2>&1; then groupdel "$SVC_USER" 2>/dev/null || true; fi
    say "The Quillbinder sync server is removed: the service, its program, settings, certificate, secret, user, timer"
    say "and firewall rules. Left as they are: the firewall itself with its SSH rule, unattended-upgrades and the packages."
}

case "$MODE" in
    install) if [ "$NEW_SECRET" = 1 ] && [ -z "$DOMAIN$ADDRESS$CONTACT$PUBLIC" ]; then renew_secret; else install_all; fi ;;
    update) update ;;
    uninstall) uninstall_all ;;
esac
