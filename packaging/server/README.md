# The Quillbinder sync server

Quillbinder's **Live Sync** keeps a project in step between your devices. On one network it needs nothing else. Over
the internet, two devices first have to find each other, and that is what this server is for: a small Linux server of
your own (a rented virtual server is enough) that introduces your devices to each other. The install script
`install-relay.sh` sets it up in one step.

## What the server does, and what it never does

- **It connects, nothing more.** The server is **iroh-relay**, the relay program of the iroh project (made by n0,
  free software under the MIT and Apache 2.0 licenses). Your devices reach it, learn their own addresses from it, and
  then talk to each other **directly**. Quillbinder sends a project's changes only over that direct connection,
  encrypted from device to device; when no direct connection comes about, it does not sync over the internet (and
  says so).
- **Your text never goes through it.** Each device may send the server at most 16 KiB a second (with short bursts up
  to 256 KiB): enough to find each other, far too little for a project's data, and Quillbinder never tries.
- **Only your devices may use it.** The script makes a secret of 32 random bytes; a device without it is turned away.
  The secret is part of the *server code* the script prints (see below). A *public* server (`--public`, see below) has
  no secret.
- **It connects nobody by itself.** Devices that are online at the same server do not see each other: two devices
  connect only when one invites the other, with a code that is good once and for ten minutes.
- **It keeps no addresses.** The server logs errors only, and the system's journal drops every log line that holds an
  IP address or a device's ID (systemd's log filter); the firewall keeps no log. It stores nothing about your devices or
  projects. (Logins to the server itself over SSH are logged by the system as usual; they are not Live Sync's.)
- **It installs one known relay version.** The script names the relay program's version and the SHA-256 of its file, the
  same iroh-relay version as Quillbinder's own Live Sync; nothing newer is taken from upstream by itself. A newer relay
  comes with a newer sync server archive: run its `install-relay.sh` again, and the daily timer installs that version and
  goes back to the old program if the new one does not start. The system's own security updates come by themselves
  (unattended-upgrades), with a restart at 04:30 when one needs it.
- **It runs walled in.** The relay runs as a user of its own (`qbrelay`) in systemd's sandbox: no new privileges, a
  read-only system, only the right to use ports below 1024.
- **The firewall is closed** except for what the relay needs and SSH: 443/tcp (the relay, encrypted), 80/tcp (a check
  devices make to find out whether they are behind a captive portal, such as a hotel's login page), 7842/udp (devices
  learn their own public address there), and the port your SSH server already uses. Everything else coming in is
  closed, for IPv4 and IPv6 alike (ufw).

## What you need

- A server with **Debian 13**, **Ubuntu 24.04** or **Ubuntu 26.04**, x86_64 or ARM64 (aarch64), with a public IPv4 or
  IPv6 address. The relay needs little: one processor core and 1 GB of memory should do (an estimate). Other
  systems are refused with the reason.
- Root access (sudo) and nothing else on ports 80, 443 and 7842. Use a server of its own for it: the script closes
  every other port coming in.
- A domain name is optional. With one (`--domain`), the server gets a Let's Encrypt certificate by itself. Without one,
  the script makes a certificate of its own, and Quillbinder pins its key: it accepts exactly this server.

## Setting it up

Download `quillbinder-sync-server-<version>.tar.gz` from the download page, copy it to the server, and there:

    tar xzf quillbinder-sync-server-<version>.tar.gz
    sudo ./quillbinder-sync-server-<version>/install-relay.sh

The script finds the server's address by itself. If the server has more than one, or the one it finds is a local
address, name the public one:

    sudo ./quillbinder-sync-server-<version>/install-relay.sh --address 203.0.113.10

With a domain name that points at the server (Let's Encrypt needs an e-mail address to warn you before a certificate
runs out):

    sudo ./quillbinder-sync-server-<version>/install-relay.sh --domain sync.example.org --contact you@example.org

**A public server**, for everyone and without a secret (Quillbinder's own, quillbinder.net, is set up this way):

    sudo ./quillbinder-sync-server-<version>/install-relay.sh --domain sync.example.org --contact you@example.org --public

Two DNS records point the domain at the server: an A record with its IPv4 address and an AAAA record with its IPv6
address. Anyone who knows the address can then use the server to find a device, within the limits above; what may
connect with what is decided by the invitations alone. Run the script with `--private` to make it private again (with
a new secret). A server that runs for other people may be subject to your country's rules for public services.

At the end the script prints the **server code**, one line such as

    qbserver1~203.0.113.10~<fingerprint>~<secret>

Paste it once into Quillbinder's Live Sync settings on the device that shares the project; the join code that device
shows carries it to the others. The server code holds the secret: **keep it private, like a password.** (The code of a
public server has `-` in the secret's place; there it is enough to type the domain name into the settings.)

Running the script again keeps the secret and the certificate (so your devices keep working) and brings its settings
up to date. It also installs itself as `/usr/local/sbin/quillbinder-relay`.

## Later

- **The server code again**: run the script again; it prints it at the end.
- **A new secret**, when a device with the old one should no longer get in (a lost tablet, for example):

      sudo quillbinder-relay --new-secret

  Then paste the new server code into the sharing device again.
- **The relay's update by hand**: `sudo quillbinder-relay --update` (`--dry-run` only tells what it would do).
- **Its state**: `systemctl status quillbinder-relay`; errors: `journalctl -u quillbinder-relay`.
- **Removing it**: `sudo quillbinder-relay --uninstall` removes the service, the relay program, its settings,
  certificate, secret, user, timer and firewall rules. The firewall itself stays on with its SSH rule, and
  unattended-upgrades and the installed packages stay.

## What the script installs and where

| What | Where |
|---|---|
| the relay program (iroh-relay 1.x) and the old one after an update | `/usr/local/lib/quillbinder-relay/` |
| its settings, with the secret (readable only by root and the service) | `/etc/quillbinder-relay/relay.toml` |
| the certificate and its key (without a domain name) | `/etc/quillbinder-relay/` |
| Let's Encrypt's certificate (with a domain name) | `/var/lib/quillbinder-relay/acme/` |
| the service and the daily update | `quillbinder-relay.service`, `quillbinder-relay-update.timer` |
| the security updates and the restart at 04:30 | `/etc/apt/apt.conf.d/52quillbinder-relay` |
| the script itself | `/usr/local/sbin/quillbinder-relay` |

Packages it installs if missing: ca-certificates, curl, jq, openssl, ufw, unattended-upgrades, iproute2, tar, procps.
Only if n0 ever published no ready-made relay program for your processor would the script build it from its source
with Rust's own tools, in a temporary folder that it removes afterwards.

## The server code

`qbserver1~<address>~<fingerprint>~<secret>`: the format's version, the server's domain name or IP address (IPv6
without brackets), the SHA-256 of the certificate's public key as 64 hexadecimal digits (`-` with a domain name, whose
Let's Encrypt certificate changes), and the secret (43 characters of base64url; `-` for a public server).

## License

This script is part of Quillbinder and, like it, free software under the GNU General Public License, version 3 or
later (the file `LICENSE` beside it). iroh-relay, which it downloads, is n0's, under the MIT and Apache 2.0 licenses.
Quillbinder is an independent program; it is not made by or connected with n0 or the iroh project.
