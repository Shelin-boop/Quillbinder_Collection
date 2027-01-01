#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Suite syncserver (1.0, item 165): the sync server's install script and its release file, offline (no root, no
network; the script itself runs on GitHub in linux.yml's job "server", tests/server/relay-run.sh).

  python3 -I tests/sync_server_tests.py

Checked: tools/sync-server-archive.sh (exactly the script, its README and the license, the same bytes as the
repository's, the same archive twice, a bad version refused); the script's settings as settled for 165 (access by
the secret, metrics off, the ports, the limits, the systems, the sandbox, the updates); no address, name or secret
of a real server in the script or its README; the log filter's patterns on lines with and without an address; the
download page's card (from the newest release that carries the archive, none before); the three release
workflows make the archive before their checksums; linux.yml runs the script's test from the archive.
"""
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import warnings

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else ": %s" % (detail,)))
    if not ok:
        FAILS += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


def raw(rel):
    with open(os.path.join(ROOT, rel), "rb") as fh:
        return fh.read()


SCRIPT = read("packaging/server/install-relay.sh")
README = read("packaging/server/README.md")

# ---------------------------------------------------------------- the archive
tool = os.path.join(ROOT, "tools", "sync-server-archive.sh")
tmp = tempfile.mkdtemp()
try:
    outs = []
    for i in (1, 2):
        d = os.path.join(tmp, "out%d" % i)
        r = subprocess.run(["bash", tool, "9.8.7", d], capture_output=True, text=True)
        outs.append((r, os.path.join(d, "Quillbinder-9.8.7-Linux-Sync-Server.tar.gz")))
    (r1, a1), (r2, a2) = outs
    check("sync-server-archive.sh makes Quillbinder-<version>-Linux-Sync-Server.tar.gz and names it",
          r1.returncode == 0 and os.path.isfile(a1) and r1.stdout.strip() == a1, r1.stderr[-300:])
    if os.path.isfile(a1) and os.path.isfile(a2):
        h1 = hashlib.sha256(open(a1, "rb").read()).hexdigest()
        h2 = hashlib.sha256(open(a2, "rb").read()).hexdigest()
        check("... the same files give the same bytes", h1 == h2, (h1, h2))
        with tarfile.open(a1) as tf:
            members = {m.name: m for m in tf.getmembers()}
            top = "Quillbinder-9.8.7-Linux-Sync-Server"
            want = {top, top + "/install-relay.sh", top + "/README.md", top + "/LICENSE"}
            check("... exactly the folder with the script, its README and the license", set(members) == want, sorted(members))
            same = all(tf.extractfile(members[top + "/" + n]).read() == raw(src)
                       for n, src in (("install-relay.sh", "packaging/server/install-relay.sh"),
                                      ("README.md", "packaging/server/README.md"), ("LICENSE", "LICENSE"))
                       if top + "/" + n in members)
            check("... each file the same bytes as in the repository", same and len(members) == 4)
            modes = {n: members[n].mode & 0o777 for n in members}
            check("... the script executable (755), the others 644, owner 0",
                  modes.get(top + "/install-relay.sh") == 0o755 and modes.get(top + "/README.md") == 0o644
                  and modes.get(top + "/LICENSE") == 0o644 and all(m.uid == 0 and m.gid == 0 for m in members.values()), modes)
    r = subprocess.run(["bash", tool, "1.0;rm", os.path.join(tmp, "bad")], capture_output=True, text=True)
    check("... a version that is none is refused", r.returncode == 64 and not os.path.exists(os.path.join(tmp, "bad")), r.returncode)
finally:
    shutil.rmtree(tmp, ignore_errors=True)
check("the archive's license is the GNU GPL version 3", "GNU GENERAL PUBLIC LICENSE" in read("LICENSE") and "Version 3, 29 June 2007" in read("LICENSE"))

# ---------------------------------------------------------------- the script as settled for 165
r = subprocess.run(["bash", "-n", os.path.join(ROOT, "packaging/server/install-relay.sh")], capture_output=True, text=True)
check("install-relay.sh: bash reads it without a syntax error", r.returncode == 0, r.stderr[-300:])
check("install-relay.sh is executable in the repository", os.access(os.path.join(ROOT, "packaging/server/install-relay.sh"), os.X_OK))
need = {
    "the secret: access.shared_token, 32 random bytes": ['access.shared_token = [\\"$secret\\"]', "head -c 32 /dev/urandom"],
    "metrics off, QUIC address discovery on": ['enable_metrics = false', 'enable_quic_addr_discovery = true'],
    "the limits: 16 KiB/s per client, bursts of 256 KiB; 5 new connections a second, bursts of 20":
        ["bytes_per_second = 16384", "max_burst_bytes = 262144", "accept_conn_limit = 5.0", "accept_conn_burst = 20"],
    "the systems: Debian 13, Ubuntu 24.04 and 26.04, systemd 253 or newer, x86_64 and aarch64":
        ['"debian 13"|"ubuntu 24.04"|"ubuntu 26.04"', '-ge 253', "x86_64) ARCH=x86_64", "aarch64|arm64) ARCH=aarch64"],
    "the firewall: 80/tcp, 443/tcp, 7842/udp and SSH, everything else closed, no firewall log (0.104.0)":
        ["ufw allow 80/tcp", "ufw allow 443/tcp", 'ufw allow "$QUIC_PORT/udp"', "QUIC_PORT=7842", "ufw default deny incoming", "IPV6=yes",
         "ufw logging off"],
    "the log: errors only, the filter for addresses": ["RUST_LOG=error", "LogFilterPatterns=$p"],
    "the service's own user and its sandbox":
        ["SVC_USER=qbrelay", "NoNewPrivileges=yes", "ProtectSystem=strict", "AmbientCapabilities=CAP_NET_BIND_SERVICE",
         "CapabilityBoundingSet=CAP_NET_BIND_SERVICE", "ProtectHome=yes", "PrivateDevices=yes"],
    "the relay program: n0's release 1.x for the processor, checked against GitHub's SHA-256":
        ["MAJOR=1", '-unknown-linux-musl.tar.gz', 'startswith("sha256:")', "sha256sum -c"],
    "a daily timer for the relay, the system's security updates with a restart at 04:30":
        ["OnCalendar=daily", 'Unattended-Upgrade::Automatic-Reboot-Time "04:30";', "unattended-upgrades"],
    "back to the old program when the new one does not start": ["iroh-relay.old", "back to"],
    "the certificates: Let's Encrypt with a domain, else a self-signed ECDSA P-256 whose key is pinned":
        ['cert_mode = \\"LetsEncrypt\\"', 'cert_mode = \\"Manual\\"', "prime256v1", "-outform DER | sha256sum"],
    "0.115.0: a login's key: PBKDF2 with SHA-256, 600000 rounds, the salt from the user name; the file of the users only for root":
        ["LOGIN_ROUNDS=600000", "quillbinder-login-1:", "-pbkdf2", "USERS=$ETC/users", "chmod 0600"],
    "0.115.0: the commands for the users: --add-user, --remove-user, --list-users, --remove-code":
        ["--add-user)", "--remove-user)", "--list-users)", "--remove-code)"],
    "the options --domain, --contact, --address, --public, --private, --new-secret, --uninstall, --update, --dry-run":
        ["--domain)", "--contact)", "--address)", "--public)", "--private)", "--new-secret)", "--uninstall)", "--update)", "--dry-run)"],
    "the server code: qbserver1~<address>~<fingerprint>~<secret>": ["printf 'qbserver1~%s~%s~%s'"],
}
for what, parts in need.items():
    missing = [p for p in parts if p not in SCRIPT]
    check("install-relay.sh: " + what, not missing, missing)
check("install-relay.sh: never relay 2.x by itself (only tags v1.x)", '"^v" + $major + "[.][0-9]+[.][0-9]+$"' in SCRIPT)

# 0.115.0: the script works a login's key out just as the program does (the same example: tests/v0115a_tests.cpp, part "key")
m = re.search(r"\nlogin_key\(\) \{.*?\n\}\n", SCRIPT, re.S)
rounds = re.search(r"^LOGIN_ROUNDS=\d+", SCRIPT, re.M)
if m and rounds:
    r = subprocess.run(["bash", "-c", "set -eu\ndie() { echo \"$*\" >&2; exit 1; }\n" + rounds.group(0) + m.group(0)
                        + "printf '%s' 'the weir at dusk' | login_key anna"], capture_output=True, text=True)
    check("install-relay.sh: the key of a login is the one the program works out (0.115.0)",
          r.stdout == "bdc360a1e95ee7b192a1013f078cc04a9af3c07cd2b8c0e8a6d1d758be750ecb", (r.stdout, r.stderr[-300:]))
else:
    check("install-relay.sh: the key of a login is the one the program works out (0.115.0)", False, "login_key not found")

# no address, name or secret of a real server: IPv4 addresses only from the documentation ranges, host names only
# GitHub's, rustup's and example.org
doc_v4 = re.compile(r"^(192\.0\.2|198\.51\.100|203\.0\.113)\.\d+$")
for rel, text in (("packaging/server/install-relay.sh", SCRIPT), ("packaging/server/README.md", README)):
    v4 = [m for m in re.findall(r"(?<![\d.])\d{1,3}(?:\.\d{1,3}){3}(?![\d.])", text) if not doc_v4.match(m)]
    hosts = set(re.findall(r"(?:https?://)?((?:[a-z0-9-]+\.)+(?:org|com|net|io|de|computer|link|rs))\b", text))
    # (quillbinder.net: the project's own public server, which the program names too, item 181)
    hosts -= {"github.com", "api.github.com", "sh.rustup.rs", "example.org", "sync.example.org", "quillbinder.net"}
    check("%s: no address but the documentation's, no host name but GitHub's, rustup's, example.org and the public server's" % rel,
          not v4 and not hosts, (v4, sorted(hosts)))
    check("%s: no secret written in it (no 43-character token)" % rel,
          not re.search(r"(?<![A-Za-z0-9_-])[A-Za-z0-9_-]{43}(?![A-Za-z0-9_-])", text))
check("the README explains the logins: the questions, the commands, and that no password is kept (0.115.0)",
      all(x in README for x in ("--add-user", "--remove-user", "--list-users", "--remove-code", "keeps no password")))
check("the README says what the server never does: no project data, no addresses in its log",
      "Your text never goes through it" in README and "It keeps no addresses" in README and "16 KiB" in README)

# ---------------------------------------------------------------- the log filter's patterns
m = re.search(r"\nLOG_FILTERS=\(\n((?:    '[^'\n]*'\n)+)\)", SCRIPT)
pats = re.findall(r"'([^']*)'", m.group(1)) if m else []
check("the script has six log filter patterns, each one that drops (~), without backslashes or spaces",
      len(pats) == 6 and all(p.startswith("~") and "\\" not in p and " " not in p and "%" not in p for p in pats), pats)
with warnings.catch_warnings():
    warnings.simplefilter("ignore")
    rx = [re.compile(p[1:]) for p in pats]
dropped = ["peer 203.0.113.7:443 closed", "from [2001:db8::7]:51234 failed", "remote 2001:db8:1:2:3:4:5:6 refused",
           "link fe80::1 refused", "loopback ::1", "mapped ::ffff:198.51.100.9 refused", "bound at [::]:443",
           "prefix 2001:db8:: given", "x 2001:DB8::A1 y", "ERROR iroh_relay::server: client 198.51.100.20 gone"]
kept = ["2026-12-06T19:00:00.123456Z ERROR iroh_relay::server::http_server: a plain error",
        "iroh_relay::server::clients: client gone", "iroh_relay::defaults::timeouts: too slow",
        "iroh_relay::quic::server: accept failed: io: timed out", "iroh-relay 1.6.0 started",
        "access denied for endpoint ae12bc34", "Error::Io: connection reset", "14:03:59 tls: handshake failed"]
miss = [l for l in dropped if not any(r.search(l) for r in rx)]
over = [l for l in kept if any(r.search(l) for r in rx)]
check("the log filter drops every line with an IPv4 or IPv6 address (%d kinds)" % len(dropped), not miss, miss)
check("... and keeps error lines without one (times, the program's names, numbers)", not over, over)
# 0.104.0 (item 236): a device's ID, as iroh writes it (64 lowercase hexadecimal digits, or the first 10 in short)
ids = ["relay: client 5e1f0c2a9b7d43e8a1c06f9e2b4d8a7c3e5f1a2b4c6d8e0f1a3b5c7d9e1f2a3b gone",
       "ERROR iroh_relay::server::clients: endpoint=5e1f0c2a9b connection lost",
       "PublicKey(0a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4e5f60718293a4b5c6d7e8f9) refused"]
miss_ids = [l for l in ids if not any(r.search(l) for r in rx)]
check("the log filter also drops every line with a device's ID, whole or short (%d kinds; 0.104.0)" % len(ids), not miss_ids and not over,
      (miss_ids, over))

# ---------------------------------------------------------------- the download page's card
spec = importlib.util.spec_from_file_location("download_page", os.path.join(ROOT, "tools", "download-page.py"))
dp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dp)
# (the files of the new release have the names since 0.116.0, those of the older ones the names before)
lin = ["Quillbinder-1.0.1-Linux.AppImage"]
arch = "Quillbinder-1.0.1-Linux-Sync-Server.tar.gz"
check("download-page.py: the archive of the release itself", dp.sync_server(lin + [arch], "v1.0.1") == (arch, "v1.0.1"))
check("... from the newest release that has one (an older one given with --also)",
      dp.sync_server(lin, "v1.0.1", [(["quillbinder-sync-server-1.0.0.tar.gz"], "v1.0.0-windows")])
      == ("quillbinder-sync-server-1.0.0.tar.gz", "v1.0.0-windows")
      and dp.sync_server([arch], "v1.0.1", [(["quillbinder-sync-server-1.0.0.tar.gz"], "v1.0.0-windows")]) == (arch, "v1.0.1"))
check("... none before a release carries it", dp.sync_server(lin, "v0.100.1-beta") == ("", ""))
site = tempfile.mkdtemp()
try:
    names = os.path.join(site, "names")
    os.makedirs(names)
    for f in lin + [arch]:
        open(os.path.join(names, f), "wb").close()
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "download-page.py"), names, "v1.0.1", os.path.join(site, "out")],
                       capture_output=True, text=True)
    page = open(os.path.join(site, "out", "index.html"), encoding="utf-8").read() if r.returncode == 0 else ""
    home = "https://github.com/Shelin-boop/Quillbinder_Collection"
    check("... the page has the card: its button and address, the systems, the one line, the README",
          'id="sync-server"' in page and 'href="%s/releases/download/v1.0.1/%s"' % (home, arch) in page
          and "Debian 13, Ubuntu 24.04 or 26.04" in page
          and "tar xzf %s &amp;&amp; sudo ./Quillbinder-1.0.1-Linux-Sync-Server/install-relay.sh" % arch in page
          and 'href="%s/blob/v1.0.1/packaging/server/README.md"' % home in page, r.stderr[-300:])
    check("... on the card \"Servers\" (2026-12-25), under the address the Live Sync page of the program links to",
          0 < page.find('<section class="system" id="servers">') < page.find('<div class="server" id="sync-server">')
          < page.find("</section>", page.find('id="servers"')) and "Translation server" not in page, r.stderr[-300:])
    check("... below the three systems (outside the part the page's script reorders)",
          page.find('id="sync-server"') > page.find('<div id="systems">') and page.find('id="sync-server"') > page.find("  </div>\n"))
    # 0.115.0 (the writer's wish): the open server stays and is named here, with the place where its address is typed in; the Legal
    # Notice is gone, from the page as from the program
    card = page[page.find('id="sync-server"'):page.find("</section>", page.find('id="sync-server"'))]
    check("... it names the open server quillbinder.net and where its address is typed in, and says that a server can ask for a login (0.115.0)",
          "quillbinder.net" in card and "File &gt; Options" in card and "Live Sync" in card and "a user name and a password" in card, card[:900])
    check("... and no Legal Notice any more, neither on the page nor in the program's files (0.115.0)",
          page != "" and not re.search(r"legal[ -]notice|Rechtlicher Hinweis|voluntary service", page, re.I)
          and not os.path.exists(os.path.join(ROOT, "resources", "legal")) and "legal/" not in read("resources/resources.qrc"))
    os.remove(os.path.join(names, arch))
    r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "download-page.py"), names, "v1.0.1", os.path.join(site, "out2")],
                       capture_output=True, text=True)
    page = open(os.path.join(site, "out2", "index.html"), encoding="utf-8").read() if r.returncode == 0 else "x"
    check("... and no card without the archive", r.returncode == 0 and "sync-server" not in page and 'id="servers"' not in page, r.stderr[-300:])
    # 2026-12-25 (the writer's wish): the sync server and the two translation servers on one card, "Servers", and no longer among
    # the other downloads of Linux and Windows; each file from the newest release that has it
    tsl, tsw = "Quillbinder-1.0.1-Linux-Translation-Server.AppImage", "Quillbinder-Translation-Server-1.0.0-windows-x64-setup.exe"
    old = [(["Quillbinder-1.0.0-full-windows-x64-setup.exe", tsw, tsw + ".sha256"], "v1.0.0-windows"),
           (["Quillbinder-Translation-Server-1.0.0-x86_64.AppImage"], "v1.0.0"),
           (["Quillbinder-Translation-Server-1.1.0-untested-x86_64.AppImage"], "v1.1.0-untested")]
    page = dp.page(lin + [arch, tsl], "v1.0.1", old)
    card = page[page.find('id="servers"'):page.find("</section>", page.find('id="servers"'))]
    systems = page[page.find('<div id="systems">'):page.find('id="servers"')]
    link = 'href="%s/releases/download/%%s/%%s"' % home
    check("the card \"Servers\": the sync server, then the translation server for Windows and for Linux, each from its newest tested release",
          0 < card.find(link % ("v1.0.1", arch)) < card.find('id="translation-server"') < card.find(link % ("v1.0.0-windows", tsw))
          < card.find(link % ("v1.0.1", tsl)) and card.count('class="button"') == 3 and "untested" not in page and ".sha256" not in page, card)
    check("... and the systems' cards do not list the translation server a second time",
          "Quillbinder-1.0.1-Linux.AppImage" in systems and "Quillbinder-1.0.0-full-windows-x64-setup.exe" in systems
          and "Translation-Server" not in systems and page.count(tsl) == 2 and page.count(tsw) == 2, systems)
    page = dp.page(lin + [tsl], "v1.0.1")
    check("... with the one server a release has: one button, no word of Windows",
          page.count('<div class="server"') == 1 and "with Linux (64-bit)" in page and "Download for Windows</a>\n    <p" not in page
          and "<b>On Windows</b>" not in page and "blob/v1.0.1/docs/manual.md#translation-helper" in page)
    # 0.111.0: the server for a NAS stands first: a button for the text for the Docker app in each language (the NAS fetches the image by
    # itself), and the image as a file for a NAS that cannot; since 2026-12-29 (the writer's wish: "very hard to find") the image has a
    # button, too, in front of the folded steps and right above the sync server
    nas = "Quillbinder-1.0.1-Linux-NAS-Server.tar.gz"
    page = dp.page(lin + [arch, nas, "compose.yaml", "compose-de.yaml"], "v1.0.1", old)
    card = page[page.find('id="servers"'):page.find("</section>", page.find('id="servers"'))]
    part = card[card.find('id="nas-server"'):card.find('id="sync-server"')]
    check("the card \"Servers\": the server for a NAS beside the sync server, with its Docker image and the two texts for the Docker app",
          0 < card.find('id="nas-server"') < card.find('id="sync-server"') and card.count(link % ("v1.0.1", nas)) == 1
          and part.count('class="button"') == 3 and "The NAS fetches the server by itself" in part
          and 0 < part.find('class="button" ' + link % ("v1.0.1", nas) + ">Download the Docker image</a>") < part.find("<details>")
          and "Docker image" in part[part.find("<h3>"):part.find("</h3>")]
          and card.count(link % ("v1.0.1", "compose.yaml")) == 1 and card.count(link % ("v1.0.1", "compose-de.yaml")) == 1
          and "blob/v1.0.1/docs/manual.md#a-server-on-your-nas" in card, card)
    page = dp.page(lin, "v1.0.2", [([nas, "compose.yaml", "compose-de.yaml"], "v1.0.1")])
    check("... with the texts of the release that has the image; and no such part without one",
          page.count(link % ("v1.0.1", "compose-de.yaml")) == 1 and 'id="nas-server"' not in dp.page(lin + [arch], "v1.0.1", old), page)
    check("... and the manual has the section", "\n### A server on your NAS\n" in read("docs/manual.md"))
    check("... the manual has the section that the card links to and names",
          "\n### Translation Helper\n" in read("docs/manual.md") and "**Your own translation server**" in read("docs/manual.md"))
finally:
    shutil.rmtree(site, ignore_errors=True)

# ---------------------------------------------------------------- the workflows
for wf in ("release.yml",):
    t = read(".github/workflows/" + wf)
    job = t[t.find("\n  sign-checksums:"):t.find("Hand the files", t.find("\n  sign-checksums:"))]
    a, k, s = job.find('tools/sync-server-archive.sh "${v%%-*}" release/dist'), job.find("printf '%s\\n' \"$QB_SIGNING_KEY\""), job.find("sha256sum -- *")
    check("%s: the archive is made in sign-checksums, before the key is on the disk and before the checksums" % wf,
          0 <= a < k < s and "v=${TAG#v}" in job, (a, k, s))
    # 0.111.0: the server for a NAS: collected by the build, made and tried where docker is, and among the files that are signed
    part = lambda a, b: t[t.find("\n  %s:" % a):t.find("\n  %s:" % b)]
    check("%s: the image for a NAS is made, tried and signed with the release" % wf,
          "build-image.sh --collect-only build-appimage build-nas-image" in part("build", "tests")
          and 0 < part("nas-image", "sign-packages").find("build-image.sh --image-only") < part("nas-image", "sign-packages").find("check-image.sh")
          and "container:" not in part("nas-image", "sign-packages") and "secrets." not in part("nas-image", "sign-packages")
          and "needs: [version, assemble, nas-image]" in job and 0 < job.find("cp nas-image/* release/dist/") < s)
    # ... and then goes into the registry where the texts say that a NAS finds it, by a job that may do nothing else
    job = part("nas-registry", "download-page")
    check("%s: the image goes to the registry after the release is published, by the only job that may write packages" % wf,
          "needs: [version, nas-image, publish]" in job and "needs.publish.result == 'success'" in job and "publish-image.sh nas-image/" in job
          and "      contents: read\n      packages: write\n" in job and t.count("packages: write") == 1
          and "secrets." not in job, job)
names = [re.findall(r"^    image: (\S+)$", read("nas-server/" + f), re.M) for f in ("compose.yaml", "compose-de.yaml")]
home = re.search(r"^home=(\S+)$", read("nas-server/packaging/publish-image.sh"), re.M).group(1)
check("the two texts for the Docker app name the image where the release puts it, by the first two numbers of a version",
      names[0] == names[1] and len(names[0]) == 1 and re.fullmatch(re.escape(home) + r":\d+\.\d+", names[0][0]) is not None, names)
lt = read(".github/workflows/linux.yml")
check("linux.yml: the job server runs the script's test from the unpacked archive on Ubuntu and Debian",
      "system: [ubuntu, debian]" in lt and "tools/sync-server-archive.sh 0.0.0 /tmp/archive" in lt
      and "tests/server/relay-run.sh ${{ matrix.system }} /tmp/unpacked/Quillbinder-0.0.0-Linux-Sync-Server" in lt)
status = lt[lt.index("\n  status:"):]
needs = re.search(r"^    needs: \[([^\]]*)\]$", status, re.M)
check("... and its result is part of the status linux/full",
      needs is not None and {"plan", "tests", "server", "nas-image", "code-check", "record"} <= set(needs.group(1).split(", "))
      and "SERVER: ${{ needs.server.result }}" in status and "CODE: ${{ needs.code-check.result }}" in status, needs and needs.group(1))
check("linux.yml: the image of the server for a NAS is made and started from the test build, with the release's scripts, and counts too",
      0 < lt.find("build-image.sh --collect-only build build-nas-image") < lt.find("build-image.sh --image-only build-nas-image") < lt.find("check-image.sh --registry")
      and "NAS: ${{ needs.nas-image.result }}" in lt and 'case "$NAS" in' in lt)
r = subprocess.run(["bash", "-n", os.path.join(ROOT, "tests/server/relay-run.sh")], capture_output=True, text=True)
try:
    compile(read("tests/server/relay_check.py"), "relay_check.py", "exec")
    client_ok = True
except SyntaxError as e:
    client_ok = False
check("tests/server/relay-run.sh and relay_check.py: no syntax error", r.returncode == 0 and client_ok, r.stderr[-300:])

print("\n%d failure(s)" % FAILS)
sys.exit(1 if FAILS else 0)
