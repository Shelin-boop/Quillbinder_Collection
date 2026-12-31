#!/usr/bin/env python3
"""Writes the download page of a release (2026-11-12): one button per system for the full version (the program with
all add-ons), the steps to start it, and links to the files. The release workflows publish it on the repository's
GitHub Pages (job download-page of .github/workflows/release.yml, release-windows.yml and release-android.yml).

Since Android 0.94.0 (to-do item 105) the page is two pages:
  - index.html: each system's card has the button for the full version, then the program alone and the program
    update (Android has neither: a new version is a new APK), and one link to the add-ons page;
  - addons/index.html (the folder addons/ of the site): every add-on of each system on its own (name, one line,
    size), the other files (the audio and video package, the Windows zip files) and the official add-ons that are not
    parts of the program (0.114.0; none so far).
(From 0.90.2 to 0.94.0 the cards listed all of it.)

Since 2026-12-25 (the writer's wish) the programs for a computer of the writer's own that serves the other devices have one card,
"Servers", below the systems: the server for a NAS (0.111.0), the sync server and the translation server for Windows and for Linux
(before, the sync server had the card alone, and the translation server was among each system's other downloads).

    tools/download-page.py <folder with the release's files (their names are enough)> <tag> <out dir>
        [--also <folder> <tag>]... [--addon <folder> <tag>]...

"--addon" (Android 0.109.1, to-do item 371) names a published release of an official add-on (tag addon-<id>-<version>,
or addon-<id>-<version>-<system>) and a folder with its files' names: the add-ons page says an official add-on is "for"
the systems that have a package of it there, and for Android also when the app carries it (packaging/builtin-addons.txt).

A file "full-addons-size" in the folder (the add-ons' installed size in bytes) adds the space to the Linux card.
A file of the folder may hold its own size in bytes (the release workflow writes it so); the add-ons page names the
size of each add-on package (0.94.0).

Since 0.91.2 each system can have a last number of its own (working rules, section 8), so a new Linux release may
come before the Windows files of its number: a system without a file in the release is taken from the "--also"
release that has one (give them newest first), and its card names that version. Since 0.93.0 (a version line per
system in CMakeLists.txt) each system shows its newest release: where several releases have a file of the system,
the one with the highest version wins, whichever order they are given in. A system that none of them
has shows "comes later". The visitor's own system comes first (the page's
script reads the browser's user agent; without script the order is Windows, Linux, Android).
"""
import html
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

INSTALL = "Help &gt; Add-ons and Updates &gt; Add-on Manager &gt; Install From File"


def cmake_var(name):
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r'^set\(%s\s+"([^"]*)"\)' % name, f.read(), re.M)
    v = m.group(1) if m else ""
    # (the Android line since 0.109.0: APP_VERSION is "${APP_VERSION_ANDROID}" and so on: one step of a reference is followed)
    ref = re.fullmatch(r"\$\{(\w+)\}", v)
    return cmake_var(ref.group(1)) if ref and ref.group(1) != name else v


def is_server(f):
    """0.110.0: Quillbinder Translation Server, a program of its own."""
    return f.startswith("Quillbinder-Translation-Server")


def pick(files):
    """The full version of each system ("" when the release has none)."""
    win = lambda f: "windows" in f.lower()
    linux = next((f for f in files if f.endswith(".AppImage") and "-full-" in f), "")
    # Windows (0.90.4): the setup program first (it asks for a folder and unpacks into it), else the zip
    windows = next((f for f in files if f.endswith("-setup.exe") and win(f) and "-full-" in f), "") \
        or next((f for f in files if f.endswith(".zip") and win(f) and "-full-" in f), "")
    android = next((f for f in files if f.endswith(".apk")), "")
    return {"linux": linux, "windows": windows, "android": android}


def others(files):
    """The other downloads on each system's card (item 105): the program alone, the program update; [(file, what it is, how to
    use it)], only those the release has. Android has neither. (The translation server is on the card "Servers".)"""
    win = lambda f: "windows" in f.lower()
    files = [f for f in files if not is_server(f)]
    first = lambda test: next((f for f in files if test(f)), "")
    alone = "with its add-ons built in, without the extra video and audio formats and the engine packages (they can be installed later)"
    update = "for a Quillbinder you already have (%s)" % INSTALL
    linux = [
        (first(lambda f: f.endswith(".AppImage") and "-full-" not in f), "The program alone (the small AppImage)", alone),
        (first(lambda f: f.endswith("-update.qbpkg") and not win(f)), "Program update", update),
    ]
    has_setup = bool(first(lambda f: f.endswith("-setup.exe") and win(f) and "-full-" in f))
    # Windows: the setup program of the program alone when the release has setup programs, else its zip
    small = first(lambda f: f.endswith("-setup.exe") and win(f) and "-full-" not in f) if has_setup else \
        first(lambda f: f.endswith(".zip") and win(f) and "-full-" not in f and "symbols" not in f)
    windows = [
        (small, "The program alone (setup program)" if has_setup else "The program alone", alone),
        (first(lambda f: f.endswith("-update.qbpkg") and win(f)), "Program update", update),
    ]
    keep = lambda rows: [r for r in rows if r[0]]
    return {"linux": keep(linux), "windows": keep(windows), "android": []}


def extras(files):
    """The other files of each system for the add-ons page (item 105): [(file, what it is, how to use it)]."""
    win = lambda f: "windows" in f.lower()
    first = lambda test: next((f for f in files if test(f)), "")
    media = "sound and video in all common formats (%s)" % INSTALL
    linux = [(first(lambda f: f == "media-all-formats.qbpkg"), "Audio and video add-ons", media)]
    has_setup = bool(first(lambda f: f.endswith("-setup.exe") and win(f) and "-full-" in f))
    unpack = "the same files as the setup program unpacks; unpack it into a folder of your own"
    windows = [
        (first(lambda f: has_setup and f.endswith(".zip") and win(f) and "-full-" in f), "The full version as a zip file", unpack),
        (first(lambda f: has_setup and f.endswith(".zip") and win(f) and "-full-" not in f and "symbols" not in f),
         "The program alone as a zip file", unpack),
        (first(lambda f: f.startswith("media-all-formats") and win(f) and f.endswith(".qbpkg")), "Audio and video add-ons", media),
    ]
    keep = lambda rows: [r for r in rows if r[0]]
    return {"linux": keep(linux), "windows": keep(windows), "android": []}


# the size of each file by its name, in bytes (filled by main() from the folder: an empty file has none)
SIZES = {}


def builtin_ids(root=ROOT):
    """The add-ons that are parts of the program (0.100.0, packaging/builtin-addons.txt): no files of their own on a release."""
    try:
        with open(os.path.join(root, "packaging", "builtin-addons.txt"), encoding="utf-8") as f:
            return {l.strip() for l in f if l.strip() and not l.startswith("#")}
    except OSError:
        return set()


def known_addons(root=ROOT):
    """{id: (name, one line)} of the project's own add-ons (addons/<id>/manifest.json) and the official ones (0.94.0)."""
    out = {}
    folder = os.path.join(root, "addons")
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        try:
            with open(os.path.join(folder, name, "manifest.json"), encoding="utf-8") as f:
                m = json.load(f)
        except (OSError, ValueError):
            continue
        if isinstance(m, dict) and m.get("name") and m.get("description"):
            out[m.get("id", name)] = (m["name"], first_sentence(m["description"]))
    for a in official_addons(root):
        out.setdefault(a["id"], (a["name"], first_sentence(a["summary"])))
    return out


def news(tag, root=ROOT):
    """The new functions of a release (item 170): the bullets "- **New: <name>.** <text>" of its section of docs/CHANGES.md
    ("## <version> ..."), as (name, the text's first sentence)."""
    m = re.search(r"\d+\.\d+\.\d+", tag or "")
    if not m:
        return []
    try:
        with open(os.path.join(root, "docs", "CHANGES.md"), encoding="utf-8") as f:
            text = f.read()
    except OSError:
        return []
    sec = re.search(r"^## %s\b[^\n]*\n(.*?)(?=^## |\Z)" % re.escape(m.group(0)), text, re.M | re.S)
    if not sec:
        return []
    return [(b.group(1), first_sentence(b.group(2)))
            for b in re.finditer(r"^- \*\*New: ([^*]+?)\.\*\*\s+(.+?)(?=^- |\Z)", sec.group(1), re.M | re.S)]


def first_sentence(text):
    """The first sentence of a description (up to 160 characters): the one line of an add-on on the page."""
    text = " ".join(text.split())
    m = re.match(r"(.+?[.!?])(\s|$)", text)
    line = m.group(1) if m else text
    if len(line) > 160:
        colon = line.find(":")
        line = line[:colon] + "." if 20 < colon < 160 else line[:157].rsplit(" ", 1)[0] + "..."
    return line


def addon_rows(files, root=ROOT):
    """The add-on packages of a release, by system (0.94.0): {"linux": [(file, name, line, bytes)], "windows": ..., "android": ...}.
    Only packages of add-ons that are known (addons/ and official-addons/); the program update and the audio and video
    package have their own lines."""
    known = {k: v for k, v in known_addons(root).items() if k not in builtin_ids(root)}
    ids = sorted(known, key=len, reverse=True)
    out = {"linux": [], "windows": [], "android": []}
    for f in files:
        low = f.lower()
        if not f.endswith(".qbpkg") or f.endswith("-update.qbpkg") or f.startswith("media-all-formats"):
            continue
        stem = f[:-len(".qbpkg")]
        found = next((i for i in ids if stem == i or stem.startswith(i + "-")), "")
        if not found:
            continue
        key = "windows" if "windows" in low else "android" if "android" in low else "linux"
        name, line = known[found]
        out[key].append((f, name, line, SIZES.get(f, 0)))
    for key in out:
        out[key].sort(key=lambda r: r[1].lower())
    return out


def size_text(n):
    if n <= 0:
        return ""
    return "%d MB" % max(1, int(round(n / 1e6)))


# the systems of an official add-on in the page's words, in this order (Linux, the master line, first)
ADDON_SYSTEMS = [("linux", "Linux"), ("windows", "Windows"), ("android", "Android")]


def addon_releases_of(entry_id, version, releases):
    """The published releases of an official add-on's version (Android 0.109.1, item 371): [(tag, {system key: [package
    files]})] of releases = [(files, tag)] whose tag is addon-<id>-<version> or addon-<id>-<version>-<anything>. A
    package is a .qbpkg file; its name says the system (windows, android), else it is Linux's."""
    base = "addon-%s-%s" % (entry_id, version)
    out = []
    for files, tag in releases:
        if tag != base and not tag.startswith(base + "-"):
            continue
        by = {}
        for f in sorted(files):
            if not f.endswith(".qbpkg"):
                continue
            low = f.lower()
            key = "windows" if "windows" in low else "android" if "android" in low else "linux"
            by.setdefault(key, []).append(f)
        out.append((tag, by))
    return out


def official_addons(root=ROOT, releases=()):
    """The official add-ons (0.93.0), read from official-addons/*.json: [{name, summary, systems, builtin, inapp, id,
    version, nonCommercial, releases}] sorted by name. Since Android 0.109.1 (to-do item 371) "systems" are the systems the
    add-on is really there for, the same whichever line's release writes the shared page: those with a package of it on
    its published releases (releases: [(files, tag)], see addon_releases_of), and Android also when the app carries it
    ("inapp": the add-on is a part of the app, packaging/builtin-addons.txt). Before, the Android line wrote "Android" for
    every entry and the Linux line "Linux" (the entries of each line describe its own build). "builtin" is true for an
    add-on of the project's own (a folder in addons/)."""
    inapp = builtin_ids(root)
    found = []
    folder = os.path.join(root, "official-addons")
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        if not name.endswith(".json"):
            continue
        try:
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                e = json.load(f)
        except (OSError, ValueError):
            continue
        if not isinstance(e, dict) or not all(isinstance(e.get(k), str) and e[k] for k in ("id", "name", "version", "summary")):
            continue
        rels = addon_releases_of(e["id"], e["version"], releases)
        have = {key for _tag, by in rels for key in by}
        if e["id"] in inapp:
            have.add("android")
        systems = [label for key, label in ADDON_SYSTEMS if key in have]
        nc = [d for d in e.get("nonCommercialData", []) if isinstance(d, dict) and d.get("name") and d.get("license")]
        found.append({"id": e["id"], "name": e["name"], "version": e["version"], "summary": e["summary"].strip(),
                      "systems": systems, "nonCommercial": nc, "inapp": e["id"] in inapp,
                      "releases": sorted(tag for tag, by in rels if by),
                      "builtin": os.path.isdir(os.path.join(root, "addons", e["id"]))})
    return sorted(found, key=lambda a: a["name"].lower())


def words(items):
    """"A", "A and B", "A, B, and C" (Chicago's serial comma)."""
    items = list(items)
    return items[0] if len(items) == 1 else " and ".join(items) if len(items) == 2 else ", ".join(items[:-1]) + ", and " + items[-1]


def addons_section(addons, home):
    """The list of official add-ons for the add-ons page (empty when there are none): name and version, one line, the
    systems it is for, where to get it, and the note for data that may be used non-commercially only. An add-on that no
    system has yet (no published package, not in the app) is left out (Android 0.109.1, item 371)."""
    addons = [a for a in addons if a["systems"]]
    if not addons:
        return ""
    items = []
    for a in addons:
        entry = "%s/blob/main/official-addons/%s.json" % (home, a["id"])
        # where to get it: in the app (Android), and the releases with a package of it, each linked (item 371)
        rels = ", ".join('<a href="%s/releases/tag/%s"><code>%s</code></a>' % (html.escape(home), html.escape(t), html.escape(t))
                         for t in a.get("releases", []))
        pkg_systems = [s for s in a["systems"] if s != "Android" or not a.get("inapp")]
        where = []
        if a.get("inapp"):
            where.append("Part of the Android app; nothing to install there.")
        if rels:
            where.append("A package of its own for %s on %s %s." % (words(pkg_systems),
                                                                   "its releases" if len(a["releases"]) > 1 else "its release", rels))
        where = " ".join(where)
        note = ""
        if a["nonCommercial"]:
            note = ('\n        <p class="small">Free; it must not be sold. It can download %s, whose license allows non-commercial use only.</p>'
                    % html.escape("; ".join("%s (%s)" % (d["name"], d["license"]) for d in a["nonCommercial"])))
        items.append('      <li data-addon="%s"><b>%s</b> <span class="file">version %s &middot; for %s</span>\n'
                     '        <p>%s</p>\n        <p class="small">%s <a href="%s">Its entry</a>, <a href="%s/blob/main/docs/official-addons.md">'
                     'how an add-on becomes official</a>.</p>%s</li>'
                     % (html.escape(a["id"]), html.escape(a["name"]), html.escape(a["version"]),
                        html.escape(", ".join(a["systems"])), html.escape(a["summary"]), where, html.escape(entry), html.escape(home), note))
    return ('  <section class="system official" id="official-addons">\n    <h2>Official add-ons</h2>\n'
            '    <p class="later">Reviewed, built and signed by the project; all are free.</p>\n    <ul class="others">\n%s\n    </ul>\n  </section>\n'
            % "\n".join(items))


def tag_version(tag):
    """[0, 93, 0] for "v0.93.0-beta" and "v0.93.1-windows-experimental" (what the tag's number compares as)."""
    m = re.match(r"v(\d+(?:\.\d+)*)", tag)
    return [int(x) for x in m.group(1).split(".")] if m else []


def shown_of(tag):
    return tag[1:].replace("-", " ") if tag.startswith("v") else tag


def space_note(addon_bytes):
    """The space the full version's own add-ons (the extra formats and the engines, 0.100.0) take beside its button (0.94.0); nothing when the release gives no number."""
    if addon_bytes <= 0:
        return ""
    mb = max(1, int(round(addon_bytes / 1e6)))
    return ('\n      <p class="small">The add-ons inside take about %d MB of disk space once they are unpacked (at the first start); '
            'a window shows the progress.</p>' % mb)


# the systems in the page's order without script: (key, name, what it runs on)
SYSTEMS = [("windows", "Windows 11", "64-bit"), ("linux", "Linux", "x86_64, an AppImage"),
           ("android", "Android", "tablets, Android 9 or later")]


def gather(files, tag, also=()):
    """Each system's files from its newest release: (full, more, extra, addon_of, tag_of). also: [(files, tag)] of
    older releases, newest first (0.91.2): a system the release has no file for is taken from them."""
    full, more, extra, addon_of = pick(files), others(files), extras(files), addon_rows(files)
    tag_of = {key: tag for key in full}
    # 0.93.0 (a version line per system): each system shows its newest release, the one with the highest version
    # among the release and the older ones (a tie goes to the earlier one in the list: this release, then the
    # newest-first "--also" ones); before, the first release that had a file of the system won
    for older_files, older_tag in also:
        # 0.109.0 (items 371, 392, 403): never an untested release (release.yml passes published ones only)
        if "untested" in older_tag.lower():
            continue
        older_full, older_more, older_extra, older_addons = pick(older_files), others(older_files), extras(older_files), addon_rows(older_files)
        for key in full:
            if older_full[key] and (not full[key] or tag_version(older_tag) > tag_version(tag_of[key])):
                full[key], more[key], extra[key], tag_of[key] = older_full[key], older_more[key], older_extra[key], older_tag
                addon_of[key] = older_addons[key]
    return full, more, extra, addon_of, tag_of


STYLE = """<style>
  :root { --bg: #fbfaf7; --fg: #1d1d1b; --muted: #5d5b55; --card: #ffffff; --line: #dedbd2; --accent: #2f5d8a; --accent-fg: #ffffff; }
  @media (prefers-color-scheme: dark) {
    :root { --bg: #1b1c1e; --fg: #ecebe7; --muted: #a9a6a0; --card: #242528; --line: #3a3b3f; --accent: #7fb0e0; --accent-fg: #10161c; }
  }
  * { box-sizing: border-box; }
  body { margin: 0; background: var(--bg); color: var(--fg); font: 17px/1.55 system-ui, -apple-system, "Segoe UI", sans-serif; }
  main { max-width: 760px; margin: 0 auto; padding: 32px 16px 48px; }
  h1 { font-size: 30px; margin: 0 0 4px; }
  .lead { color: var(--muted); margin: 0 0 28px; }
  details { margin: 12px 0 0; }
  summary { cursor: pointer; color: var(--accent); font-weight: 600; }
  summary:focus-visible { outline: 3px solid var(--fg); outline-offset: 2px; }
  .system { background: var(--card); border: 1px solid var(--line); border-radius: 12px; padding: 20px 22px; margin: 0 0 16px; }
  .system h2 { font-size: 21px; margin: 0 0 12px; }
  .system h2 span { font-size: 15px; font-weight: normal; color: var(--muted); margin-left: 6px; }
  .button { display: inline-block; background: var(--accent); color: var(--accent-fg); text-decoration: none; font-weight: 600;
            padding: 11px 20px; border-radius: 8px; }
  .button:focus-visible { outline: 3px solid var(--fg); outline-offset: 2px; }
  .file { color: var(--muted); font-size: 14px; margin: 8px 0 0; word-break: break-all; }
  ol { margin: 12px 0 0; padding-left: 22px; }
  h3 { font-size: 16px; margin: 18px 0 6px; }
  .server { border-top: 1px solid var(--line); margin: 18px 0 0; padding: 18px 0 0; }
  .server h3 { font-size: 18px; margin: 0 0 8px; }
  .server h3 span { font-size: 15px; font-weight: normal; color: var(--muted); margin-left: 6px; }
  .server p { margin: 0 0 12px; }
  .server .file { margin: 8px 0 0; }
  .server .folder { margin: 14px 0 0; }
  .downloads { display: flex; flex-wrap: wrap; gap: 16px 24px; }
  .downloads div { flex: 1 1 280px; }
  .downloads .whole { flex-basis: 100%; }
  .downloads .small { margin: 4px 0 0; }
  .others { margin: 0; padding-left: 22px; }
  .others li { margin: 4px 0; }
  .others a { color: var(--accent); font-weight: 600; }
  .others .file { display: block; margin: 0; }
  .folder { margin: 14px 0 0; }
  .folder a { color: var(--accent); font-weight: 600; }
  .later { color: var(--muted); margin: 0; }
  .official p { margin: 2px 0 6px; }
  .small { color: var(--muted); font-size: 14px; }
  .more { margin-top: 28px; }
  .more a { color: var(--accent); }
  .note { color: var(--muted); font-size: 14px; margin-top: 28px; }
  code { font-size: 15px; }
  pre { background: var(--bg); border: 1px solid var(--line); border-radius: 8px; padding: 10px 12px; overflow-x: auto; }
</style>"""

SCRIPT = """<script>
  // the visitor's own system first
  (function () {
    var ua = navigator.userAgent || "";
    var own = /Android/i.test(ua) ? "android" : /Windows/i.test(ua) ? "windows" : /Linux|X11/i.test(ua) ? "linux" : "";
    var box = document.getElementById("systems");
    var card = own && box.querySelector('[data-system="' + own + '"]');
    if (card) box.insertBefore(card, box.firstChild);
  })();
</script>"""


NAS_FILE = re.compile(r"^quillbinder-server-\d+(?:\.\d+)*-docker-image\.tar\.gz$")
SERVER_FILE = re.compile(r"^quillbinder-sync-server-(\d+(?:\.\d+)*(?:-[A-Za-z0-9.]+)?)\.tar\.gz$")


def newest_file(test, files, tag, also=()):
    """The file that passes the test and the release it is in: (file, tag), from the newest release that has one (the highest
    version; a tie goes to the earlier one in the list; never an untested release), or ("", "") when none has."""
    best = ("", "")
    for names, t in [(files, tag)] + [(n, t) for n, t in also if "untested" not in t.lower()]:
        f = next((n for n in sorted(names) if test(n)), "")
        if f and (not best[0] or tag_version(t) > tag_version(best[1])):
            best = (f, t)
    return best


def sync_server(files, tag, also=()):
    """The sync server's archive (item 165) and the release it is in."""
    return newest_file(SERVER_FILE.match, files, tag, also)


def translation_servers(files, tag, also=()):
    """The translation server's program for each system that has one: [(system, file, tag)], in the page's order."""
    found = []
    for name, windows, end in (("Windows", True, ".exe"), ("Linux", False, ".AppImage")):
        f, t = newest_file(lambda n: is_server(n) and n.endswith(end) and ("windows" in n.lower()) == windows, files, tag, also)
        if f:
            found.append((name, f, t))
    return found


def nas_server(files, tag, also=()):
    """Quillbinder Server for a NAS (0.111.0): (the file with its container image, tag, the texts for the Docker app beside it)."""
    f, t = newest_file(NAS_FILE.match, files, tag, also)
    beside = next((names for names, r in [(files, tag)] + list(also) if r == t and f in names), [])
    return f, t, [n for n in ("compose.yaml", "compose-de.yaml") if n in beside]


def sync_server_part(home, f, t):
    """The sync server on the card "Servers" (item 165): its button, the systems it runs on, the one line that unpacks and
    starts it, and its README. The program's Live Sync page links to its id."""
    folder = f[:-len(".tar.gz")]
    return ("""    <div class="server" id="sync-server">
    <h3>Sync server <span>for a Linux server of your own: Debian 13, Ubuntu 24.04 or 26.04 (x86_64 or ARM64)</span></h3>
    <p>For Live Sync over the internet: it helps your devices find each other. Your text never goes through it, and it
    keeps no addresses in its log.</p>
    <a class="button" href="%(url)s">Download the sync server</a>
    <p class="file">%(file)s</p>
    <details><summary>How to install it</summary>
    <p>On the server, in the folder of the download:</p>
    <pre><code>tar xzf %(file)s &amp;&amp; sudo ./%(folder)s/install-relay.sh</code></pre>
    <p class="folder"><a href="%(readme)s">What it does and how to set it up</a></p>
    </details>
    </div>
""" % {"url": html.escape("%s/releases/download/%s/%s" % (home, t, f)), "file": html.escape(f), "folder": html.escape(folder),
       "readme": html.escape("%s/blob/%s/packaging/server/README.md" % (home, t))})


def translation_server_part(home, servers):
    """The translation server on the card "Servers" (0.110.0): a button for each system, and the first steps."""
    start = {
        "Windows": "<b>On Windows</b>, start the downloaded file. Windows may warn because it is not signed: &ldquo;More info&rdquo;, then "
                   "&ldquo;Run anyway&rdquo;. Leave the box for Windows Firewall ticked, so that your devices can reach the server.",
        "Linux": "<b>On Linux</b>, make the file executable (right-click &gt; Properties &gt; Permissions &gt; <i>Is executable</i>) and "
                 "double-click it.",
    }
    names = [name for name, _f, _t in servers]
    buttons = "\n".join('    <div><a class="button" href="%s">Download for %s</a>\n    <p class="file">%s</p></div>'
                        % (html.escape("%s/releases/download/%s/%s" % (home, t, f)), name, html.escape(f)) for name, f, t in servers)
    steps = ["<br>".join(start[name] for name in names),
        "The server&rsquo;s window leads you through the rest: download the translation model, open the firewall, connect your devices.",
        "On each device, open File &gt; Options &gt; Translation Helper in Quillbinder (0.110 or later) and press "
        "<b>Set Up...</b> under <b>Translation server</b>. Choose the server, press <b>Connect</b>, and then <b>Allow</b> on the "
        "strong computer."]
    # (the manual of the newest of these releases; of two alike Windows', which describes both programs)
    manual = "%s/blob/%s/docs/manual.md#translation-helper" % (home, max((t for _n, _f, t in servers), key=tag_version))
    return ("""    <div class="server" id="translation-server">
    <h3>Translation server <span>for a strong computer of your own with %(systems)s (64-bit)</span></h3>
    <p>For the Translation Helper: a computer with a good graphics card translates for your weaker computers and tablets. Always
    encrypted, only for devices that you allowed, and only in your own network or VPN.</p>
    <div class="downloads">
%(buttons)s
    </div>
    <details><summary>How to set it up</summary>
    <ol>%(steps)s</ol>
    <p class="folder"><a href="%(manual)s">More in the manual</a> (section 10, &ldquo;Your own translation server&rdquo;)</p>
    </details>
    </div>
""" % {"systems": " or ".join("Windows 11" if n == "Windows" else n for n in names), "buttons": buttons,
       "steps": "".join("<li>%s</li>" % x for x in steps), "manual": html.escape(manual)})


def nas_server_part(home, f, t, compose):
    """The server for a NAS on the card "Servers" (0.111.0): its Docker image as a file (since 2026-12-29 with a button of its own, the
    writer's wish; before, a link at the end of the folded steps), the text for the Docker app in both languages, and the first steps.
    With the text, a NAS fetches the image by itself from the registry that the text names; the file is for a NAS that cannot."""
    link = lambda n: html.escape("%s/releases/download/%s/%s" % (home, t, n))
    names = {"compose.yaml": "English", "compose-de.yaml": "Deutsch"}
    texts = "\n".join('    <div><a class="button" href="%s">The text for the Docker app (%s)</a>\n    <p class="file">%s</p></div>'
                      % (link(n), names[n], n) for n in compose)
    return ("""    <div class="server" id="nas-server">
    <h3>NAS server (Docker image) <span>for a NAS with an Intel or AMD processor (x86_64)</span></h3>
    <p>For Live Sync at home: the NAS keeps your shared projects, is there when your other devices are off, and makes a backup every
    hour in which something changed.</p>
    <div class="downloads">
    <div class="whole"><a class="button" href="%(url)s">Download the Docker image</a>
    <p class="file">%(file)s</p>
    <p class="small">With one of the texts below, the NAS fetches the image by itself. You need this file only when it cannot.</p></div>
%(texts)s
    </div>
    <details><summary>How to set it up</summary>
    <ol><li>Open the text in a text editor and fill in the two folders of your NAS and a password.</li>
    <li>In the Docker app of the NAS make a new project, paste the text, and deploy it. The NAS fetches the server by itself.</li>
    <li>Open the setup page, http://&lt;address of the NAS&gt;:50575, and connect your devices.</li></ol>
    <p class="folder"><b>If the NAS cannot fetch the image by itself</b>, import the file before you deploy:</p>
    <ol><li>Download the Docker image. Do not unpack it.</li>
    <li>Copy the file into a folder on the NAS: the Docker app can only choose files that lie there, not files on your computer.</li>
    <li>In the Docker app of the NAS, open <b>Image</b>, import the file as a local image, and go on with step 2 above.</li></ol>
    <p class="folder"><a href="%(manual)s">More in the manual</a> (section 21, &ldquo;A server on your NAS&rdquo;)</p>
    </details>
    </div>
""" % {"url": link(f), "file": html.escape(f), "texts": texts,
       "manual": html.escape("%s/blob/%s/docs/manual.md#a-server-on-your-nas" % (home, t))})


def servers_card(home, files, tag, also=()):
    """The card "Servers" below the three systems (2026-12-25; the sync server alone before): the server for a NAS, the sync server
    and the translation server, each only when a release has it; no card without any."""
    f, t = sync_server(files, tag, also)
    translation = translation_servers(files, tag, also)
    nf, nt, compose = nas_server(files, tag, also)
    parts = (nas_server_part(home, nf, nt, compose) if nf else "") + (sync_server_part(home, f, t) if f else "") + (translation_server_part(home, translation) if translation else "")
    if not parts:
        return ""
    return ("""  <section class="system" id="servers">
    <h2>Servers <span>for a computer of your own that helps your other devices</span></h2>
    <p class="later">Quillbinder works without them; get one only when you want what it does.</p>
%s  </section>
""" % parts)


def legal_notice(root=ROOT):
    """0.104.0 (item 236): the Legal Notice of the project's public connecting server, in English and German (the program's
    resources/legal), folded below the servers' card; "" when the files are missing."""
    parts = []
    for lang, summary in (("en", "Legal Notice: the connecting server quillbinder.net"), ("de", "Rechtlicher Hinweis: der Verbindungsserver quillbinder.net")):
        path = os.path.join(root, "resources", "legal", "connecting-server-notice.%s.md" % lang)
        if not os.path.isfile(path):
            return ""
        paras = [p.strip() for p in open(path, encoding="utf-8").read().split("\n\n") if p.strip()]
        paras = [p for p in paras if not p.startswith("# ")]
        parts.append('    <details lang="%s"><summary>%s</summary>\n%s\n    </details>'
                     % (lang, html.escape(summary), "\n".join("    <p>%s</p>" % html.escape(" ".join(p.split())) for p in paras)))
    return '  <section class="system" id="legal-notice">\n%s\n  </section>\n' % "\n".join(parts)


def document(title, body):
    return """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%s</title>
%s
</head>
<body>
<main>
%s</main>
%s
</body>
</html>
""" % (html.escape(title), STYLE, body, SCRIPT)


def note():
    # 0.99.0: a release without a label (1.0.0 and later) is no "test version": the sentence leaves that part out
    label = cmake_var("APP_VERSION_LABEL")
    # (0.103.1: "an rc3", as it is said; "a beta")
    article = "an" if label[:1].lower() in "aeiou" or label.lower().startswith("rc") else "a"
    kind = "This is %s %s version: keep" % (article, html.escape(label)) if label else "Keep"
    return ('  <p class="note">Quillbinder is an independent program. It is not made by or connected with Literature &amp; Latte,\n'
            '  the maker of Scrivener; it reads and writes Scrivener 3 projects. %s backups of\n'
            '  your projects and a copy of your manuscripts outside the program.</p>\n' % kind)


def rows_html(key, rows, url):
    return "".join('\n        <li><a href="%s">%s</a>: %s <span class="file">%s</span></li>'
                   % (html.escape(url(key, of)), what, how, html.escape(of)) for of, what, how in rows)


# 0.109.0 (item 385): the systems are released apart; a project goes between devices only within one version line
SHARE_NOTE = ("Each system has its own version. A project can be used on several devices (for example a computer and a tablet, "
              "also with Live Sync) when their versions have the same first two numbers, such as 0.108.0 and 0.108.2; "
              "otherwise update the older device first.")


def page(files, tag, also=(), addon_bytes=0):
    """The main page (index.html). also: [(files, tag)] of older releases, newest first (0.91.2)."""
    home = cmake_var("APP_HOMEPAGE") or "https://github.com/Shelin-boop/Quillbinder_Collection"
    shown = shown_of(tag)
    full, more, extra, addon_of, tag_of = gather(files, tag, also)
    url = lambda key, f: "%s/releases/download/%s/%s" % (home, tag_of[key], f)
    if full["windows"].endswith("-setup.exe"):
        # 0.90.4: the setup program only unpacks (no admin rights, nothing in the registry, no entry under Apps)
        win_steps = ["Start the downloaded file. Windows may warn because it is not signed: "
                     "&ldquo;More info&rdquo;, then &ldquo;Run anyway&rdquo;.",
                     "Choose a folder of your own, for example "
                     "<code>C:\\Users\\&lt;your name&gt;\\Quillbinder</code> (not Program Files). The setup program only "
                     "unpacks Quillbinder into it: it needs no admin rights and changes nothing else on the computer.",
                     "Start <b>quillbinder.exe</b> in that folder. A guide at the first start explains where the program "
                     "keeps its files and offers a Start menu entry."]
    else:
        win_steps = ["Unpack the zip file completely into a folder of your own, for example "
                     "<code>C:\\Users\\&lt;your name&gt;\\Quillbinder</code> (not into Program Files).",
                     "Start <b>quillbinder.exe</b> in it. Windows may warn because the program is not signed: "
                     "&ldquo;More info&rdquo;, then &ldquo;Run anyway&rdquo;.",
                     "A guide at the first start explains where the program keeps its files."]
    steps_of = {
        "windows": win_steps,
        "linux": ["Make the file executable: right-click &gt; Properties &gt; Permissions &gt; <i>Is executable</i>.",
                  "Double-click it. Your desktop may ask whether to execute the file (KDE Plasma: <i>Execute</i> or <i>Cancel</i>): "
                  "choose <i>Execute</i>. The add-ons are installed at the first start.",
                  "Help &gt; Add to Application Menu puts it into the menu of the desktop."],
        # Android (0.91.3, 2026-11-16, the first public APK)
        "android": ["Download the APK file on the tablet and open it. Android asks whether the browser or the Files app may "
                    "install apps: allow it for this install, then &ldquo;Install&rdquo;.",
                    "At the first start Quillbinder asks for access to the tablet&rsquo;s files: it keeps projects, backups and "
                    "exports in <b>Documents/Quillbinder</b>. Switch on &ldquo;All files access&rdquo; for it and go back.",
                    "A new version comes as a new APK, which installs over the old one and keeps your settings; "
                    "Help &gt; Add-ons and Updates &gt; Check for Updates Now tells you when there is one."],
    }
    cards = []
    for key, name, detail in SYSTEMS:
        f = full[key]
        if f:
            # 0.109.0 (item 371): three release lines; every system names the version of its own newest tested release
            detail += ", version %s" % shown_of(tag_of[key])
        if f:
            # 0.103.1 (item 218): the button stays in view; the steps and the other downloads are folded
            body = ('<a class="button" href="%s">Download for %s</a>\n'
                    '      <p class="file">%s</p>%s\n      <details><summary>How to start it</summary>\n      <ol>%s</ol>\n      </details>'
                    % (html.escape(url(key, f)), html.escape(name), html.escape(f),
                       space_note(addon_bytes) if key == "linux" and tag_of[key] == tag else "",
                       "".join("<li>%s</li>" % s for s in steps_of[key])))
            if more[key]:
                body += ('\n      <details><summary>Other downloads</summary>\n      <ul class="others">%s\n      </ul>\n      </details>'
                         % rows_html(key, more[key], url))
            # item 105: the add-ons and the other files of the system are on the add-ons page (the site's folder addons/)
            body += ('\n      <p class="folder"><a href="addons/#%s">Add-ons and other files for %s</a></p>'
                     % (key, html.escape(name)))
        else:
            body = '<p class="later">Comes later.</p>'
        cards.append('    <section class="system" data-system="%s">\n      <h2>%s <span>%s</span></h2>\n      %s\n    </section>'
                     % (key, html.escape(name), html.escape(detail), body))
    # 0.103.1 (item 218): the page is for the quick download: no version in the title (the file names say it), no line of news,
    # no picture
    body = ("""  <h1>Quillbinder</h1>
  <p class="lead">A writing studio for novels and other long texts. Free, works completely offline, and AI is optional.</p>
  <div id="systems">
%(cards)s
  </div>
  <p class="small">%(share)s</p>
%(server)s%(legal)s  <p class="more"><a href="addons/">Add-ons and other files</a> (only when you need one of them on its own) &middot;
  <a href="%(release)s">All files of this version</a> (the symbols for crash reports, checksums) &middot;
  <a href="%(home)s/releases">Earlier versions</a> &middot; <a href="%(home)s">Source code</a> &middot;
  <a href="%(home)s/issues/new/choose">Report a problem or propose a function</a></p>
""" % {"cards": "\n".join(cards), "share": SHARE_NOTE, "server": servers_card(home, files, tag, also), "legal": legal_notice(), "release": html.escape("%s/releases/tag/%s" % (home, tag)),
       "home": html.escape(home)}) + note()
    return document("Quillbinder Download", body)


def addons_page(files, tag, also=(), addon_releases=()):
    """The add-ons page (addons/index.html, item 105): per system each add-on on its own and the other files, then the
    official add-ons (addon_releases: [(files, tag)] of their published releases, item 371). (0.114.0: only those that are not parts of
    the program: their old packages, such as Translation Helper 1.6 with its eleven languages, are not for the program of today.)"""
    home = cmake_var("APP_HOMEPAGE") or "https://github.com/Shelin-boop/Quillbinder_Collection"
    shown = shown_of(tag)
    full, more, extra, addon_of, tag_of = gather(files, tag, also)
    url = lambda key, f: "%s/releases/download/%s/%s" % (home, tag_of[key], f)
    how = {"linux": "The full version has them all. With the program alone, install one with %s." % INSTALL,
           "windows": "The full version has them all. With the program alone, install one with %s." % INSTALL,
           # (Android 0.109.0, items 354, 355 and 369) the APK is the full version, with English and German spelling only
           "android": "The app is the full version: Translation Helper, the writing tools and the engines of the AI functions "
                      "are in it already, with English and German spelling (a package on its own is for an app that lacks it; "
                      "install one with %s)." % INSTALL}
    sections = []
    for key, name, detail in SYSTEMS:
        if full[key]:
            detail += ", version %s" % shown_of(tag_of[key])
        parts = []
        if addon_of[key]:
            # the add-ons of this system on their own (name, one line, size)
            arows = "".join('\n        <li data-addon-file="%s"><a href="%s">%s</a>: %s <span class="file">%s%s</span></li>'
                            % (html.escape(af), html.escape(url(key, af)), html.escape(an), html.escape(al), html.escape(af),
                               (" &middot; " + size_text(ab)) if size_text(ab) else "") for af, an, al, ab in addon_of[key])
            parts.append('<h3>Add-ons on their own</h3>\n      <p class="small">%s</p>\n      <ul class="others">%s\n      </ul>'
                         % (how[key], arows))
        if extra[key]:
            parts.append('<h3>Other files</h3>\n      <ul class="others">%s\n      </ul>' % rows_html(key, extra[key], url))
        if not parts:
            parts.append('<p class="later">%s</p>' % ("Every part comes with the program: there is nothing else to download." if full[key] else "Comes later."))
        sections.append('    <section class="system" data-system="%s" id="%s">\n      <h2>%s <span>%s</span></h2>\n      %s\n    </section>'
                        % (key, key, html.escape(name), html.escape(detail), "\n      ".join(parts)))
    body = ("""  <h1>Quillbinder: add-ons and other files</h1>
  <p class="lead">The full version of each system already has its add-ons: <a href="../">the downloads</a>.</p>
  <div id="systems">
%(sections)s
  </div>
%(official)s  <p class="more"><a href="../">Back to the downloads</a> &middot;
  <a href="%(release)s">All files of this version</a> (the symbols for crash reports, checksums) &middot;
  <a href="%(home)s/releases">Earlier versions</a></p>
""" % {"shown": html.escape(shown), "sections": "\n".join(sections),
       "official": addons_section([a for a in official_addons(ROOT, addon_releases) if not a["builtin"]], home),
       "release": html.escape("%s/releases/tag/%s" % (home, tag)), "home": html.escape(home)}) + note()
    return document("Quillbinder Add-ons", body)


def main(argv):
    rest = argv[4:]
    if len(argv) < 4 or len(rest) % 3 or any(rest[i] not in ("--also", "--addon") for i in range(0, len(rest), 3)):
        print(__doc__, file=sys.stderr)
        return 2
    files = sorted(os.listdir(argv[1]))
    # the size of a file: the number it holds (the release workflow writes it so), else its length
    def read_sizes(folder, names):
        for n in names:
            try:
                with open(os.path.join(folder, n), encoding="utf-8") as f:
                    text = f.read(32).strip()
                SIZES[n] = int(text) if text.isdigit() else os.path.getsize(os.path.join(folder, n))
            except (OSError, ValueError):
                pass
    read_sizes(argv[1], [n for n in files if n.endswith(".qbpkg")])
    # 0.94.0: a file "full-addons-size" in the folder (the installed size of the full version's add-ons in bytes, written
    # by the job that builds them) lets the Linux card name the disk space; without it nothing is said
    addon_bytes = 0
    size_file = os.path.join(argv[1], "full-addons-size")
    if "full-addons-size" in files:
        files.remove("full-addons-size")
        try:
            with open(size_file, encoding="utf-8") as f:
                addon_bytes = int(f.read().strip() or 0)
        except (OSError, ValueError):
            addon_bytes = 0
    also_dirs = [(rest[i + 1], rest[i + 2]) for i in range(0, len(rest), 3) if rest[i] == "--also"]
    also = [(sorted(os.listdir(d)), t) for d, t in also_dirs]
    for (d, _tag), (names, _t) in zip(also_dirs, also):
        for n in names:
            if n.endswith(".qbpkg") and n not in SIZES:
                read_sizes(d, [n])
    # (Android 0.109.1, item 371) the official add-ons' published releases
    addon_releases = [(sorted(os.listdir(rest[i + 1])), rest[i + 2]) for i in range(0, len(rest), 3) if rest[i] == "--addon"]
    os.makedirs(os.path.join(argv[3], "addons"), exist_ok=True)
    with open(os.path.join(argv[3], "index.html"), "w", encoding="utf-8") as f:
        f.write(page(files, argv[2], also, addon_bytes))
    with open(os.path.join(argv[3], "addons", "index.html"), "w", encoding="utf-8") as f:
        f.write(addons_page(files, argv[2], also, addon_releases))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
