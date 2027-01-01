#!/usr/bin/env python3
"""Writes updates-1.json, the file the program's check for updates reads (0.92.0; its form: src/core/UpdateCheck.h).

    tools/update-feed.py --dist <folder with the release's files> --tag <tag> --repo <owner/name> --out <file>
                         [--system linux-x86_64] [--runtime <id>] [--previous <the file published so far>]
                         [--date <UTC time, ISO>] [--label <the version's label>]

It names, for one system, the program's newest version (its program update and its AppImages, each with address,
size and SHA-256) and the newest version of every add-on package in the folder. The blocks of the other systems and
the add-ons of this system that the folder does not hold (add-ons released on their own) are taken over from
--previous. The versions that were security updates come from packaging/update-feed/security.json and from
--previous. The release workflow signs the result with the release key (job sign-checksums); this script signs
nothing and needs no key.

Windows 0.92.0: with --system windows-x64 (and --runtime, --label of the Windows files) the whole program anew is
named only by its full installer ("setupFull").

Android 0.92.0: with --system android-arm64 the program is named by its APK only ("apk": the file "...-android-arm64.apk"
of the version; Android takes no program update), and the headlines of the section "## Android <version> ..." of
docs/CHANGES.md come before those of the version itself. Android 0.93.0: Android's block also names the add-ons
without libraries that only the Linux release carries (the formats, templates, themes; no runtime in the Linux
block), with their files there, so that a tablet is told of a newer one.
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import sys
import urllib.parse
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import file_names  # noqa: E402 (beside this file: what a file of a release is, by its name)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# the files a program block can name: the program update, Linux's AppImages, the full Windows installer
FILE_KINDS = ("update", "appimage", "appimageFull", "setupFull", "apk")


def cmake_var(name):
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r'^set\(%s\s+"([^"]*)"\)' % name, f.read(), re.M)
    return m.group(1) if m else ""


def windows_runtime():
    # The same CMake setting read by win-ci.sh and win-check.sh.
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        ids = re.findall(r'^\s*set\(APP_RUNTIME "(win64-[^"]+)"\)', f.read(), re.M)
    if len(ids) != 1:
        raise ValueError("Expected exactly one Windows runtime in CMakeLists.txt")
    return ids[0]


def version_var(system):
    """The line of CMakeLists.txt that holds the system's version (0.93.0: a version line per system)."""
    return {"windows": "APP_VERSION_WINDOWS", "android": "APP_VERSION_ANDROID"}.get(system.split("-")[0], "APP_VERSION")


def label_var(system):
    """The line of CMakeLists.txt that holds the system's label (0.99.0: a label per system; "" for a normal release)."""
    return {"windows": "APP_VERSION_LABEL_WINDOWS", "android": "APP_VERSION_LABEL_ANDROID"}.get(system.split("-")[0], "APP_VERSION_LABEL")


def source_addons(root=ROOT):
    """{id: version} of the add-ons this source has (addons/<id>/manifest.json; 0.109.0, item 387)."""
    out = {}
    base = os.path.join(root, "addons")
    for d in sorted(os.listdir(base)) if os.path.isdir(base) else []:
        try:
            with open(os.path.join(base, d, "manifest.json"), encoding="utf-8") as f:
                m = json.load(f)
        except (OSError, ValueError):
            continue
        if m.get("id") and m.get("version") is not None:
            out[m["id"]] = str(m["version"])
    return out


def system_version(system):
    return cmake_var(version_var(system)) or cmake_var("APP_VERSION")


def version_key(v):
    return [int(x) if x.isdigit() else 0 for x in re.split(r"[.\-]", v)]


def file_entry(path, repo, tag):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    name = os.path.basename(path)
    return {
        "url": "https://github.com/%s/releases/download/%s/%s" % (repo, urllib.parse.quote(tag), urllib.parse.quote(name)),
        "name": file_names.name_for_old_programs(name),
        "size": os.path.getsize(path),
        "sha256": h.hexdigest(),
    }


def whats_new(version, own=""):
    """The headlines of this version's entry in docs/CHANGES.md (the bold starts of its points); with `own` ("Android")
    those of the section "## <own> <version> ..." first."""
    try:
        with open(os.path.join(ROOT, "docs", "CHANGES.md"), encoding="utf-8") as f:
            text = f.read()
    except OSError:
        return []
    out = []
    for head in ([re.escape(own) + r"\s+" + re.escape(version)] if own else []) + [re.escape(version)]:
        m = re.search(r"^## %s\b.*?$(.*?)(?=^## |\Z)" % head, text, re.M | re.S)
        if m:
            lines = re.findall(r"^- \*\*(.+?)\*\*", m.group(1), re.M)
            out += [re.sub(r"\s+", " ", x).strip().rstrip(".") + "." for x in lines]
    out = [x.replace("{{APP}}", "Quillbinder") for x in out]   # the program shows these lines as they are
    return out[:8]


def manifest_of(path):
    try:
        with zipfile.ZipFile(path) as z:
            return json.loads(z.read("manifest.json").decode("utf-8"))
    except (OSError, KeyError, ValueError, zipfile.BadZipFile):
        return None


def merged(a, b):
    out = sorted(set(a or []) | set(b or []), key=version_key)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", required=True)
    ap.add_argument("--tag", required=True)
    ap.add_argument("--repo", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--system", default="linux-x86_64")
    ap.add_argument("--runtime", default="")
    ap.add_argument("--previous", default="")
    ap.add_argument("--date", default="")
    ap.add_argument("--label", default="")
    ap.add_argument("--windows-full-only", action="store_true",
                    help="Require a fresh folder with just the full Windows installer")
    args = ap.parse_args()

    version = system_version(args.system)   # 0.93.0: this system's own line
    label = args.label or cmake_var(label_var(args.system))   # 0.99.0: this system's own label
    default_runtime = windows_runtime() if args.system == "windows-x64" else cmake_var("APP_RUNTIME")
    runtime = args.runtime or default_runtime
    if args.windows_full_only:
        if args.system != "windows-x64" or runtime != default_runtime or label != cmake_var("APP_VERSION_LABEL_WINDOWS"):
            ap.error("Windows distribution must match this build's platform, runtime and label")
        expected = f"Quillbinder-{version}-Windows.exe"
        setup = os.path.join(args.dist, expected)
        if (os.listdir(args.dist) != [expected] or os.path.islink(setup)
                or not os.path.isfile(setup) or not os.path.getsize(setup)):
            ap.error("Expected only the nonempty full installer " + expected)
        if os.path.realpath(args.dist) == os.path.dirname(os.path.realpath(args.out)):
            ap.error("Write the update feed outside the distribution folder")
        if args.previous and not os.path.isfile(args.previous):
            ap.error("Cannot preserve prior security information without the supplied previous feed")
    previous = {}
    if args.previous and os.path.isfile(args.previous):
        with open(args.previous, encoding="utf-8") as f:
            previous = json.load(f)
        if previous.get("format") != 1:
            if args.windows_full_only:
                ap.error("Unrecognized previous feed format")
            previous = {}
    with open(os.path.join(ROOT, "packaging", "update-feed", "security.json"), encoding="utf-8") as f:
        security = json.load(f)
    old_sys = (previous.get("systems") or {}).get(args.system) or {}

    names = sorted(os.listdir(args.dist))
    program = {"version": version, "label": label, "runtime": runtime,
               "security": merged((security.get("program") or {}).get(args.system),
                                  (old_sys.get("program") or {}).get("security")),
               "whatsNew": whats_new(version, "Android" if args.system.startswith("android")
                                     else "Windows" if args.system.startswith("windows") else "")}
    addons = {}
    windows = args.system.startswith("windows")
    if windows:
        installer = f"Quillbinder-{version}-Windows.exe"
        path = os.path.join(args.dist, installer)
        if not os.path.isfile(path) or not os.path.getsize(path):
            ap.error(f"missing or empty full installer: {installer}")
        program["setupFull"] = file_entry(path, args.repo, args.tag)
        names = []  # Never import legacy program packages or other assets.
    for name in names:
        system, what = file_names.kind(name)
        if what.endswith("-server"):
            continue   # (0.110.0) a program of its own: the check for updates must never offer it as Quillbinder
        path = os.path.join(args.dist, name)
        if system == "linux" and version in name:
            program["appimageFull" if what == "full" else "appimage"] = file_entry(path, args.repo, args.tag)
        elif args.system.startswith("android") and system == "android" and version in name:
            program["apk"] = file_entry(path, args.repo, args.tag)
        elif name.endswith(".qbpkg"):
            m = manifest_of(path)
            if not m:
                continue
            kind = m.get("kind")
            if kind == "core" and m.get("version") == version and not args.system.startswith("android"):
                program["update"] = file_entry(path, args.repo, args.tag)
            elif kind == "addon":
                platform = m.get("platform") or ""
                if platform and not args.system.startswith(platform.split("-")[0]):
                    continue   # an add-on built for another system
                if not platform and args.system != "linux-x86_64" and m.get("runtime"):
                    continue   # Linux libraries
                entry = {"id": m.get("id"), "name": m.get("name") or m.get("id"), "version": str(m.get("version")),
                         "minApp": m.get("minApp") or "", "runtime": m.get("runtime") or "",
                         "security": merged((security.get("addons") or {}).get(m.get("id")), []),
                         "whatsNew": [str(x) for x in (m.get("whatsNew") or [])][:8] if isinstance(m.get("whatsNew"), list)
                         else ([str(m.get("whatsNew"))] if m.get("whatsNew") else []),
                         "file": file_entry(path, args.repo, args.tag)}
                if entry["id"]:
                    addons[entry["id"]] = entry
    # Android 0.93.0: the add-ons without libraries come with the Linux release only (no runtime in Linux's block); a
    # tablet installs them too, so Android's block names them, with their files in the Linux release
    if args.system.startswith("android"):
        linux_block = (previous.get("systems") or {}).get("linux-x86_64") or {}
        for old in linux_block.get("addons") or []:
            if old.get("id") and not old.get("runtime") and old["id"] not in addons:
                addons[old["id"]] = old
    # add-ons of this system that this release does not carry (released on their own): kept as they were; 0.109.0 (item 387):
    # in the Linux block only those this source still has, in a version not older than the source's (the full version carries
    # them inside), so that the block names no removed add-on (the nine dictionaries, Kokoro) and no older one
    known = source_addons() if args.system == "linux-x86_64" else None
    for old in ([] if windows else old_sys.get("addons") or []):
        if old.get("id") and old["id"] not in addons:
            if known is not None and (old["id"] not in known
                                      or version_key(str(old.get("version") or "0")) < version_key(known[old["id"]])):
                continue
            addons[old["id"]] = old
        elif old.get("id"):
            addons[old["id"]]["security"] = merged(addons[old["id"]]["security"], old.get("security"))

    # Windows 0.109.1: Windows releases from the collection again, whose file names every system: the other blocks stay as
    # published (Windows 0.109.0 wrote a file of its own repository with the Windows block alone)
    systems = dict(previous.get("systems") or {})
    block = {"addons": [addons[k] for k in sorted(addons)]}
    if any(k in program for k in FILE_KINDS):
        block["program"] = program
    elif old_sys.get("program"):
        block["program"] = old_sys["program"]
    systems[args.system] = block
    date = args.date or datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    feed = {"format": 1, "date": date, "systems": systems}
    # 0.109.0 (item 396): add-on keys that are no longer trusted (packaging/update-feed/security.json "revokedAddonKeys", and
    # those the file before named: a key once revoked stays so); the program keeps the list and trusts no package signed
    # through such a key any more
    revoked = sorted(set(security.get("revokedAddonKeys") or []) | set(previous.get("revoked") or []))
    revoked = [k for k in revoked if re.fullmatch(r"[0-9a-f]{16}", str(k))]
    if revoked:
        feed["revoked"] = revoked
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(feed, f, ensure_ascii=False, indent=1, sort_keys=True)
        f.write("\n")
    prog = block.get("program") or {}
    print("updates-1.json: %s, program %s (%s), %d add-on(s)" % (args.system, prog.get("version", "-"),
          ", ".join(k for k in FILE_KINDS if k in prog) or "no files", len(block["addons"])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
