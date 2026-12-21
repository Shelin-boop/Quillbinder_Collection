#!/usr/bin/env python3
"""Writes a Quillbinder add-on package (.qbpkg) from a staged folder.

    make-package.py <folder> <out.qbpkg>
      <folder>/manifest.json   id, name, version, description, author, whatsNew, minApp
      <folder>/payload/...     the add-on's files

The package format is the one of Quillbinder's developer guide (docs/developer-guide.md of the public source, sections
2 and 5): a ZIP file with manifest.json and payload/; the manifest lists every file of payload/ with its SHA-256 and
size. An add-on with Linux libraries names the runtime it was built for (the Qt inside Quillbinder's AppImage) and
needs at least the first program version with that runtime. Packages of this add-on are not signed (only Quillbinder's
own packages are); the program says so when it installs one.
"""
import hashlib
import json
import os
import re
import sys
import zipfile

# Quillbinder's runtime: Ubuntu 24.04 with The Qt Company's Qt (APP_RUNTIME and APP_RUNTIME_SINCE in Quillbinder's
# CMakeLists.txt). 0.93.1 (to-do item 52): read from that file when the add-on's source is inside Quillbinder's
# (addons/translation-proofreading/source), so that the add-on's own build cannot name an older runtime than the
# program's (it said "-r1" after Quillbinder 0.93.0 had moved to "-r2"); the values below only for a source alone.
RUNTIME = "u2404-qt6.12-r2"
RUNTIME_SINCE = "0.93.0"
# (0.108.0: this is the add-on of the Linux line; Windows and Android have code bases of their own)


QUILLBINDER_CMAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "CMakeLists.txt")


def quillbinder_runtimes(path=QUILLBINDER_CMAKE):
    """(runtime, its first version) of Quillbinder's CMakeLists.txt, or None without one."""
    try:
        text = open(path, encoding="utf-8").read()
    except OSError:
        return None
    linux = re.search(r'^set\(APP_RUNTIME "([^"]+)"\)', text, re.M)
    since = re.search(r'^set\(APP_RUNTIME_SINCE "([^"]+)"\)', text, re.M)
    if not (linux and since):
        raise SystemExit("make-package.py: %s names no runtime (APP_RUNTIME, APP_RUNTIME_SINCE)" % path)
    return linux.group(1), since.group(1)


def version_key(v):
    return [int(x) if x.isdigit() else 0 for x in v.split(".")]


def main():
    folder, out = sys.argv[1], sys.argv[2]
    manifest = json.load(open(os.path.join(folder, "manifest.json"), encoding="utf-8"))
    manifest["format"] = 1
    manifest["kind"] = "addon"
    files, payload = [], []
    root = os.path.join(folder, "payload")
    for d, _, names in sorted(os.walk(root)):
        for n in sorted(names):
            p = os.path.join(d, n)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            data = open(p, "rb").read()
            e = {"path": rel, "sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}
            if n.endswith(".so") or ".so." in n:
                e["executable"] = True
            files.append(e)
            payload.append((rel, data))
    manifest["files"] = files
    if any(f["path"].endswith(".so") or ".so." in f["path"] for f in files):
        runtime, since = quillbinder_runtimes() or (RUNTIME, RUNTIME_SINCE)
        manifest["runtime"] = runtime
        if version_key(manifest.get("minApp", "0")) < version_key(since):
            manifest["minApp"] = since
    if os.path.exists(out):
        os.remove(out)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr("manifest.json", json.dumps(manifest, indent=2, ensure_ascii=False).encode("utf-8"))
        for rel, data in payload:
            z.writestr("payload/" + rel, data)
    print(f"{out}  ({os.path.getsize(out) / 1e6:.2f} MB, {len(files)} files)")


if __name__ == "__main__":
    main()
