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
- **You decide who may use it.** The set-up asks: only people with a **user name and a password**, or everyone (an
  *open* server). You can change your mind later, and add and remove people at any time, each with one short command
  (see below). A device without a login is turned away.
- **It keeps no password.** The server works a key out of the user name and the password (PBKDF2 with SHA-256, 600000
  rounds) and keeps only that; so does the device. Quillbinder shows the server this key, never the password.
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

Download `Quillbinder-<version>-Linux-Sync-Server.tar.gz` from the download page, copy it to the server, and there:

    tar xzf Quillbinder-<version>-Linux-Sync-Server.tar.gz
    sudo ./Quillbinder-<version>-Linux-Sync-Server/install-relay.sh

The script finds the server's address by itself. If the server has more than one, or the one it finds is a local
address, name the public one:

    sudo ./Quillbinder-<version>-Linux-Sync-Server/install-relay.sh --address 203.0.113.10

With a domain name that points at the server (Let's Encrypt needs an e-mail address to warn you before a certificate
runs out):

    sudo ./Quillbinder-<version>-Linux-Sync-Server/install-relay.sh --domain sync.example.org --contact you@example.org

**An open server**, for everyone and without a password (quillbinder.net is set up this way), without the question:

    sudo ./Quillbinder-<version>-Linux-Sync-Server/install-relay.sh --domain sync.example.org --contact you@example.org --public

Two DNS records point the domain at the server: an A record with its IPv4 address and an AAAA record with its IPv6
address. Anyone who knows the address can then use the server to find a device, within the limits above; what may
connect with what is decided by the invitations alone. To ask for a login there later, add the users first
(`--add-user`), and then close it with `--private`. A server that runs for other people may be subject to your country's
rules for public services.

The first time, the script asks who may use the server:

    Who may use this server?
      1  only people with a user name and a password (you add and remove them at any time)
      2  everyone (an open server, without a password)

With 1 it asks for a user name (letters from a to z, digits, and `. _ -`) and a password of at least 10 characters. With
only Enter instead of a password, it makes a good one and shows it, this once. (Started by another script, without a
terminal to ask at, it asks nothing and makes a server code with a secret, as before 0.115.0.)

At the end the script prints what to type into Quillbinder, under *File > Options > Live Sync*, *Over the Internet*: the
**sync server** (its domain name; without one, a whole line that holds the address and the server's fingerprint), the
**user name** and the **password**. Below that it prints a **server code**, one line that holds all three:

    qbserver1~203.0.113.10~<fingerprint>~<key>

*Paste Server Code...* in the same place takes it, so that nothing has to be typed. It lets a device in as the password
does: **keep it private, like a password.** The other devices of a project need none of this: the join code of the device
that shares the project carries it to them. So whoever you invite to a project gets into the server with your login.

Running the script again keeps the users, the server code and the certificate (so your devices keep working) and brings
its settings up to date. It also installs itself as `/usr/local/sbin/quillbinder-relay`.

## Who may use the server

These commands work at any time. The server starts again after each of them, which takes a few seconds; devices come back
by themselves, and those that are connected with each other already stay connected.

    sudo quillbinder-relay --add-user anna        let anna in (it asks for a password)
    sudo quillbinder-relay --remove-user anna     shut anna out
    sudo quillbinder-relay --list-users           show the users
    sudo quillbinder-relay --public               open the server to everyone
    sudo quillbinder-relay --private              close it again: the same users as before

- **A new password**: `--add-user` with the name of somebody who is there already. Devices with the old password are shut
  out until the new one is typed in there.
- **A lost tablet**: give its user a new password.
- **One user for all of your own devices** is enough. A user of their own for each person lets you shut one person out
  without a change for the others.
- The last user cannot be removed, because nobody could use the server then. Open it to everyone, or uninstall it.

**A server from before 0.115.0** has no users. It has one server code with a secret, the same for everybody, and it goes
on working as it is, also after this script ran on it. Add users whenever you like; the old server code lets devices in
beside them until you end it:

    sudo quillbinder-relay --remove-code

The logins also work with Quillbinder 0.114 and older, which have no fields for them: paste the server code there.

## Later

- **The server's address for Quillbinder, once more**: run the script again; it prints the address and the names of the
  users at the end (no password: the server does not know it).
- **A new server code**, for a server that has one instead of users, when a device with the old one should no longer get in:

      sudo quillbinder-relay --new-secret

  Then paste the new server code into the sharing device again.
- **The relay's update by hand**: `sudo quillbinder-relay --update` (`--dry-run` only tells what it would do).
- **Its state**: `systemctl status quillbinder-relay`; errors: `journalctl -u quillbinder-relay`.
- **Removing it**: `sudo quillbinder-relay --uninstall` removes the service, the relay program, its settings,
  certificate, logins, system user, timer and firewall rules. The firewall itself stays on with its SSH rule, and
  unattended-upgrades and the installed packages stay.

## What the script installs and where

| What | Where |
|---|---|
| the relay program (iroh-relay 1.x) and the old one after an update | `/usr/local/lib/quillbinder-relay/` |
| its settings, with the keys of the logins (readable only by root and the service) | `/etc/quillbinder-relay/relay.toml` |
| the users and their keys (readable only by root) | `/etc/quillbinder-relay/users` |
| the certificate and its key (without a domain name) | `/etc/quillbinder-relay/` |
| Let's Encrypt's certificate (with a domain name) | `/var/lib/quillbinder-relay/acme/` |
| the service and the daily update | `quillbinder-relay.service`, `quillbinder-relay-update.timer` |
| the security updates and the restart at 04:30 | `/etc/apt/apt.conf.d/52quillbinder-relay` |
| the script itself | `/usr/local/sbin/quillbinder-relay` |

Packages it installs if missing: ca-certificates, curl, jq, openssl, ufw, unattended-upgrades, iproute2, tar, procps.
Only if n0 ever published no ready-made relay program for your processor would the script build it from its source
with Rust's own tools, in a temporary folder that it removes afterwards.

## The server code

`qbserver1~<address>~<fingerprint>~<key>`: the format's version, the server's domain name or IP address (IPv6
without brackets), the SHA-256 of the certificate's public key as 64 hexadecimal digits (`-` with a domain name, whose
Let's Encrypt certificate changes), and what lets a device in: the key of a login (64 hexadecimal digits), the secret of a
server without users (43 characters of base64url), or `-` (an open server, or a line that is typed together with a user
name and a password).

## License

This script is part of Quillbinder and, like it, free software under the GNU General Public License, version 3 or
later (the file `LICENSE` beside it). iroh-relay, which it downloads, is n0's, under the MIT and Apache 2.0 licenses.
Quillbinder is an independent program; it is not made by or connected with n0 or the iroh project.
