#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The Quillbinder sync server: sets up iroh's relay program (iroh-relay, made by n0) on a Linux server of your own, as
# the connecting server for Quillbinder's Live Sync over the internet. The server only helps two devices find each
# other; your project's text never goes through it. Debian 13, Ubuntu 24.04 and Ubuntu 26.04. README.md beside this
# script says what it does, step by step.
#
#   sudo ./install-relay.sh [--address <IP>]                     set up (it asks who may use the server), or run again to
#                                                                 bring an old set-up up to date
#   sudo ./install-relay.sh --domain <name> --contact <e-mail>    with a domain name and a Let's Encrypt certificate
#   sudo quillbinder-relay --add-user <name>                      let a person in (it asks for a password); for a name that is
#                                                                 there already: a new password
#   sudo quillbinder-relay --remove-user <name>                   shut a person out
#   sudo quillbinder-relay --list-users                           who may use the server
#   sudo quillbinder-relay --public                               open the server to everyone
#   sudo quillbinder-relay --private                              close it again: only people with a login
#   sudo quillbinder-relay --new-secret                           a new server code (for a server that has one instead of users)
#   sudo quillbinder-relay --remove-code                          end the server code, once everyone has a login
#   sudo quillbinder-relay --uninstall                            remove everything this script set up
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
USERS=$ETC/users              # 0.115.0: one line for each user: "<name> <login key>"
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
    sed -n '3,/^set -/p' "$0" | sed '$d; s/^# \{0,1\}//'
    exit "${1:-0}"
}

# ---------------------------------------------------------------- the options

DOMAIN="" CONTACT="" ADDRESS="" PUBLIC="" MODE=install NEW_SECRET=0 DRY=0 ADD_USER="" REMOVE_USER="" NO_CODE=0
while [ $# -gt 0 ]; do
    case "$1" in
        --domain) DOMAIN=${2:-}; shift 2 || die "--domain needs a name" ;;
        --contact) CONTACT=${2:-}; shift 2 || die "--contact needs an e-mail address" ;;
        --address) ADDRESS=${2:-}; shift 2 || die "--address needs an IP address" ;;
        --public) PUBLIC=1; shift ;;
        --private) PUBLIC=0; shift ;;
        --new-secret) NEW_SECRET=1; shift ;;
        --add-user) ADD_USER=${2:-}; [ -n "$ADD_USER" ] || die "--add-user needs a name"; shift 2 ;;
        --remove-user) REMOVE_USER=${2:-}; [ -n "$REMOVE_USER" ] || die "--remove-user needs a name"; shift 2 ;;
        --list-users) MODE=list; shift ;;
        --remove-code) NO_CODE=1; shift ;;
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

# ---------------------------------------------------------------- the users (0.115.0)

# Who may use the server is chosen at the set-up and can be changed at any time: people with a user name and a password, or
# everyone (--public). A server of before 0.115.0 has one server code for all of its devices instead; it goes on working, alone
# or beside the users.
#
# The relay knows no passwords. It lets a device in that shows one of the keys in its settings (access.shared_token), and a
# user's key is worked out from the name and the password: PBKDF2 with HMAC-SHA-256, the salt made from the name. Quillbinder
# works out the same key from the two fields (wanLoginKey in src/core/collab/WanNode.cpp): change both or none. The server
# keeps the key only, never the password.
LOGIN_ROUNDS=600000
MIN_PASSWORD=10

lower() { printf '%s' "$1" | tr 'A-Z' 'a-z'; }
valid_user() { [[ $1 =~ ^[a-z0-9][a-z0-9._-]{0,31}$ ]]; }
need_user_name() { valid_user "$1" || die "\"$1\" cannot be a user name: up to 32 letters a to z, digits, and . _ - (no spaces, no accents)"; }

# what is wrong with a password ("" = nothing)
password_fault() {
    local printable='^[ -~]+$'
    if ! [[ $1 =~ $printable ]]; then
        say "Please use only letters without accents, digits, and the signs of an English keyboard: others can come out differently on another device."
    elif [ "${#1}" -lt "$MIN_PASSWORD" ]; then
        say "The password needs at least $MIN_PASSWORD characters."
    elif [ "${#1}" -gt 128 ]; then
        say "The password can have up to 128 characters."
    elif [[ $1 == " "* || $1 == *" " ]]; then
        say "The password cannot begin or end with a space."
    fi
}

made_password() { # 20 letters and digits that are not mistaken for each other, in groups of five
    head -c 2000 /dev/urandom | tr -dc 'a-hjkmnp-z2-9' | cut -c1-20 | sed 's/.\{5\}/&-/g; s/-$//'
}

# the new password of user <name>, typed twice (or read from the standard input, one line, when nobody sits at a terminal)
PASSWORD="" MADE=0
ask_password() {
    local again why
    while :; do
        PASSWORD="" MADE=0
        if [ -t 0 ]; then
            printf 'Password for %s (at least %s characters, it is not shown; only Enter: the script makes one): ' "$1" "$MIN_PASSWORD"
            IFS= read -rs PASSWORD || die "no password was given: nothing was changed"
            echo
        else
            IFS= read -r PASSWORD || true
        fi
        if [ -z "$PASSWORD" ]; then
            PASSWORD=$(made_password) MADE=1
            return 0
        fi
        why=$(password_fault "$PASSWORD")
        if [ -n "$why" ]; then
            [ -t 0 ] || die "$why"
            say "$why"
            continue
        fi
        [ -t 0 ] || return 0
        printf 'The same password once more: '
        IFS= read -rs again || die "no password was given: nothing was changed"
        echo
        [ "$again" != "$PASSWORD" ] || return 0
        say "The two are not the same. Please type it again."
    done
}

ask_user_name() {
    local n
    while :; do
        printf 'User name (for example anna): '
        read -r n || die "no user name was given: nothing was changed"
        n=$(lower "$n")
        if valid_user "$n"; then
            ADD_USER=$n
            return 0
        fi
        say "Please use up to 32 letters a to z, digits, and . _ - (no spaces, no accents)."
    done
}

# asked once, at the first set-up, when someone sits at the terminal and no option says it already
ask_access() {
    local c
    say "Who may use this server?"
    say "  1  only people with a user name and a password (you add and remove them at any time)"
    say "  2  everyone (an open server, without a password)"
    while :; do
        printf 'Your choice (1 or 2; only Enter: 1): '
        read -r c || die "no choice was made: nothing was changed"
        case "$c" in
            ""|1) ask_user_name; return 0 ;;
            2) PUBLIC=1; return 0 ;;
        esac
    done
}

login_key() { # <name>; the password on the standard input
    local salt key
    salt=$(printf 'quillbinder-login-1:%s' "$1" | sha256sum | cut -c1-16)
    key=$(openssl enc -aes-256-cbc -pbkdf2 -iter "$LOGIN_ROUNDS" -md sha256 -S "$salt" -P -pass stdin | sed -n 's/^key *= *//p' | tr 'A-F' 'a-f')
    [[ $key =~ ^[0-9a-f]{64}$ ]] || die "openssl could not work out the login key"
    printf '%s' "$key"
}

# (names are compared as text: "1.0" is not "1")
user_names() { [ ! -f "$USERS" ] || cut -d' ' -f1 "$USERS"; }
has_user() { user_names | grep -qxF -- "$1"; }
user_key() { awk -v n="$1" '($1 "") == (n "") { print $2 }' "$USERS"; }

save_users() { # the new list on the standard input
    local tmp
    tmp=$(mktemp "$ETC/.users.XXXXXX")
    cat > "$tmp"
    chmod 0600 "$tmp"
    mv -f "$tmp" "$USERS"
}

keep_user() { # <name>, with the password in PASSWORD
    local key
    key=$(printf '%s\n' "$PASSWORD" | login_key "$1") || exit 1
    { [ ! -f "$USERS" ] || awk -v n="$1" '($1 "") != (n "")' "$USERS"; printf '%s %s\n' "$1" "$key"; } | save_users
}

drop_user() { awk -v n="$1" '($1 "") != (n "")' "$USERS" | save_users; }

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

# (0.115.0: systemd refuses a sixth start within ten seconds, and the relay would stay down: several users added in a row are no fault)
restart_relay() {
    systemctl reset-failed "$NAME" 2>/dev/null || true
    systemctl restart "$NAME"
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
    restart_relay || true
    if relay_up; then
        echo "$tag" > "$LIB/version"
        say "iroh-relay $tag runs."
    else
        mv -f "$LIB/iroh-relay.old" "$LIB/iroh-relay"
        restart_relay || true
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

# the secret of the server code ("" on a server that has only users, and on a public one)
current_secret() {
    [ -f "$CONF" ] || return 0
    sed -n 's/^access\.shared_token = \["\([A-Za-z0-9_-]*\)"\]$/\1/p; s/^  "\([A-Za-z0-9_-]*\)", # the server code$/\1/p' "$CONF" | head -1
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
        elif [ -s "$USERS" ]; then
            echo "# Only people with a login may use this server: one key for each user; keep them private like a password."
            echo "access.shared_token = ["
            [ -z "$secret" ] || echo "  \"$secret\", # the server code"
            local name key
            while read -r name key; do echo "  \"$key\", # user $name"; done < "$USERS"
            echo "]"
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

server_code() { # <secret or a user's key, or - for none>
    local host fp
    if [ -n "$DOMAIN" ]; then host=$DOMAIN fp=-; else host=$ADDRESS fp=$(fingerprint "$ETC/cert.pem"); fi
    printf 'qbserver1~%s~%s~%s' "$host" "$fp" "$1"
}

# what the user <name> types into Quillbinder, right after the password was set (PASSWORD, MADE)
report_login() {
    say ""
    say "In Quillbinder (File > Options > Live Sync, \"Over the Internet\"), $1 types:"
    if [ -n "$DOMAIN" ]; then
        say "  Sync server:  $DOMAIN"
    else
        say "  Sync server:  $(server_code -)"
        say "                (this whole line: it holds the address and the server's fingerprint)"
    fi
    say "  User name:    $1"
    if [ "$MADE" = 1 ]; then
        say "  Password:     $PASSWORD"
        say "                (write it down: it is shown only this once)"
    else
        say "  Password:     the one you just typed"
    fi
    say ""
    say "Or $1 pastes this server code instead, which holds all three in one line. Keep it private like a password:"
    say ""
    say "$(server_code "$(user_key "$1")")"
    say ""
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
    if [ "$PUBLIC" = 1 ]; then
        say "This is an open server: everyone may use it, without a password. The code below may be known to everyone."
        [ ! -s "$USERS" ] || say "The users kept for later ($(user_names | paste -sd' ')) are asked for only after: sudo $NAME --private"
        say "The server code: paste it once into Quillbinder's Live Sync settings on the device that shares the project."
        say ""
        say "$(server_code -)"
        say ""
    elif [ -s "$USERS" ]; then
        say "Only people with a login may use it: $(user_names | paste -sd' ')"
        say "  one more, or a new password:  sudo $NAME --add-user <name>"
        say "  shut one out:                 sudo $NAME --remove-user <name>"
        if [ -n "$(current_secret)" ]; then
            say "The server code of before still lets devices in, too. Once everyone has a login, end it: sudo $NAME --remove-code"
        fi
        if [ -n "$ADD_USER" ]; then
            report_login "$ADD_USER"
        else
            say ""
            say "The address for Quillbinder's field \"Sync server\" (it holds no password):"
            say ""
            say "$([ -n "$DOMAIN" ] && printf '%s' "$DOMAIN" || server_code -)"
            say ""
        fi
    else
        say "The server code: paste it once into Quillbinder's Live Sync settings on the device that shares the project."
        say "It holds the server's secret: keep it private like a password. A user name and a password for each person instead:"
        say "sudo $NAME --add-user <name>"
        say ""
        say "$(server_code "$(current_secret)")"
        say ""
    fi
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
    # 0.115.0: who may use it (all questions come first, the work after them)
    if [ -n "$ADD_USER" ]; then
        ADD_USER=$(lower "$ADD_USER")
        need_user_name "$ADD_USER"
    elif [ "$NEW_SECRET" = 0 ] && [ -t 0 ] && [ ! -s "$USERS" ] && [ -z "$(current_secret)" ]; then
        if [ -z "$want" ] && [ ! -f "$SETTINGS" ]; then
            ask_access
        elif [ "$PUBLIC" = 0 ]; then
            ask_user_name
        fi
    fi
    [ -z "$ADD_USER" ] || ask_password "$ADD_USER"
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
    secret=$(current_secret) # (a public server's settings do not hold it)
    [ -z "$ADD_USER" ] || keep_user "$ADD_USER"
    if [ "$NEW_SECRET" = 1 ] || { [ -z "$secret" ] && [ ! -s "$USERS" ]; }; then
        secret=$(new_secret)
    fi
    write_config "$secret"
    write_settings
    write_units
    write_apt_conf
    open_firewall
    systemctl daemon-reload
    systemctl enable --quiet "$NAME" "$NAME-update.timer"
    restart_relay || true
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
    [ ! -s "$USERS" ] || [ -n "$(current_secret)" ] || die "this server has users and no server code: --add-user <name> gives a user a new password"
    write_config "$(new_secret)"
    restart_relay || true
    relay_up || die "the relay did not start again: see \"journalctl -u $NAME\""
    say "A new secret is in place: devices that know only the old one can no longer use this server."
    report
}

# 0.115.0: --add-user, --remove-user and --remove-code on a server that is set up: only its list of keys changes
change_users() {
    check_system
    # shellcheck disable=SC1090
    . "$SETTINGS"
    PUBLIC=${PUBLIC:-0}
    local secret known=0
    secret=$(current_secret)
    if [ -n "$ADD_USER" ]; then
        ADD_USER=$(lower "$ADD_USER")
        need_user_name "$ADD_USER"
        if has_user "$ADD_USER"; then
            known=1
            say "$ADD_USER is a user already: this sets a new password. Devices with the old one are shut out."
        fi
        ask_password "$ADD_USER"
        keep_user "$ADD_USER"
    fi
    if [ -n "$REMOVE_USER" ]; then
        REMOVE_USER=$(lower "$REMOVE_USER")
        has_user "$REMOVE_USER" || die "there is no user \"$REMOVE_USER\" (--list-users shows them)"
        if [ "$PUBLIC" = 0 ] && [ -z "$secret" ] && [ "$(user_names | wc -l)" = 1 ]; then
            die "$REMOVE_USER is the only user: nobody could use the server then. Add another one first (--add-user <name>), open the server to everyone (--public), or remove it (--uninstall)"
        fi
        drop_user "$REMOVE_USER"
    fi
    if [ "$NO_CODE" = 1 ]; then
        [ -n "$secret" ] || die "this server has no server code"
        [ -s "$USERS" ] || die "this server has no users yet: nobody could use it then. Add one first (--add-user <name>)"
        secret=""
    fi
    [ "$0" -ef "$SELF" ] || { install -m 0755 "$0" "$SELF.new" && mv -f "$SELF.new" "$SELF"; }
    write_config "$secret"
    restart_relay || true
    relay_up || die "the relay did not start again: see \"journalctl -u $NAME\""
    if [ -n "$ADD_USER" ]; then
        if [ "$known" = 1 ]; then say "$ADD_USER has a new password."; else say "$ADD_USER may use this server now."; fi
        [ "$PUBLIC" = 0 ] || say "Note: this server is open to everyone. It asks for a login only after: sudo $NAME --private"
        [ -z "$secret" ] || [ "$PUBLIC" = 1 ] || say "The server code of before still lets devices in, too. Once everyone has a login, end it: sudo $NAME --remove-code"
        report_login "$ADD_USER"
    fi
    [ -z "$REMOVE_USER" ] || say "$REMOVE_USER is shut out. Users now: $(user_names | paste -sd' ')"
    [ "$NO_CODE" = 0 ] || say "The server code no longer works. Users: $(user_names | paste -sd' ')"
}

list_users() {
    [ "$(id -u)" = 0 ] || die "run it as root (sudo $0 --list-users)"
    [ -f "$CONF" ] || die "the sync server is not set up here"
    # shellcheck disable=SC1090
    . "$SETTINGS"
    if [ "${PUBLIC:-0}" = 1 ]; then
        say "This server is open to everyone."
    elif [ ! -s "$USERS" ]; then
        say "Devices with its server code may use this server; it has no users (--add-user <name>)."
    elif [ -n "$(current_secret)" ]; then
        say "People with a login may use this server, and devices with its server code."
    else
        say "Only people with a login may use this server."
    fi
    if [ -s "$USERS" ]; then
        say "Users:"
        user_names | sed 's/^/  /'
    fi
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
    say "The Quillbinder sync server is removed: the service, its program, settings, users, certificate, secret, account, timer"
    say "and firewall rules. Left as they are: the firewall itself with its SSH rule, unattended-upgrades and the packages."
}

[ -z "$ADD_USER" ] || [ -z "$REMOVE_USER" ] || die "give --add-user or --remove-user, not both"
[ "$NO_CODE" = 0 ] || [ "$NEW_SECRET" = 0 ] || die "give --new-secret or --remove-code, not both"
case "$MODE" in
    install)
        if [ -z "$DOMAIN$ADDRESS$CONTACT$PUBLIC" ] && [ "$NEW_SECRET" = 1 ] && [ -z "$ADD_USER$REMOVE_USER" ]; then
            renew_secret
        elif [ -n "$REMOVE_USER" ] || [ "$NO_CODE" = 1 ]; then
            [ -z "$DOMAIN$ADDRESS$CONTACT$PUBLIC" ] && [ "$NEW_SECRET" = 0 ] || die "--remove-user and --remove-code go alone"
            [ "$(id -u)" = 0 ] || die "run it as root (sudo $0 ...)"
            [ -f "$CONF" ] || die "the sync server is not set up here"
            change_users
        elif [ -n "$ADD_USER" ] && [ -f "$CONF" ] && [ -z "$DOMAIN$ADDRESS$CONTACT$PUBLIC" ] && [ "$NEW_SECRET" = 0 ]; then
            change_users
        else
            install_all
        fi ;;
    list) list_users ;;
    update) update ;;
    uninstall) uninstall_all ;;
esac
