#!/usr/bin/env python3
"""Suite androidcode (Android 0.114.0): what works on Linux and not on Android, looked for in the source, offline.

A dynamic_cast from the interface of a plug-in (a tool, an importer, an exporter, a media engine) to its QObject, or to another
interface, finds nothing on Android: the program and each plug-in keep their own copy of the interface's type information, and
Android's C++ library compares it by address. It comes over from Linux easily, compiles, and works in every build for a PC.
PluginManager::toolObject() has the object of a tool; from there qobject_cast works.

  python3 -I tests/android_code_tests.py
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0

# where the object and its interface are of one library
ALLOWED = {
    "src/compile/PluginManager.h": 1,    # addToolForTests: a tool of the suite's own sources
    "src/compile/PluginManager.cpp": 1,  # the program's own exporters
}
CAST = re.compile(r"\bdynamic_cast\s*<\s*(?:const\s+)?(?:qb::)?(?:QObject|(?:tools|importers|media|compile)::\w+|\w*Interface)\b[^>]*>")


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def casts(text):
    """[(line, the cast)] outside of comments."""
    out = []
    for n, line in enumerate(text.splitlines(), 1):
        out += [(n, m.group(0)) for m in CAST.finditer(line.split("//", 1)[0])]
    return out


check("a cast of a tool to its object is found", casts("    auto *obj = dynamic_cast<QObject *>(tool);") == [(1, "dynamic_cast<QObject *>")])
check("... and one to an interface", len(casts("dynamic_cast<tools::ToolInterface *>(o)\ndynamic_cast<const qb::tools::ToolModels*>(o)\n"
                                               "dynamic_cast<ExporterInterface *>(o)")) == 3)
check("... but none in a comment, and no other cast", not casts("// dynamic_cast<QObject *>(tool)\nqobject_cast<tools::ToolModels *>(o)\ndynamic_cast<QWidget *>(o)"))

found, files = {}, 0
for top in ("src", "plugins", "addons", "engines"):
    for folder, _, names in os.walk(os.path.join(ROOT, top)):
        for name in names:
            if name.endswith((".cpp", ".h", ".mm", ".hpp")):
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="replace") as fh:
                    l = casts(fh.read())
                files += 1
                if l:
                    found[os.path.relpath(path, ROOT).replace(os.sep, "/")] = l
check("the source is there", files > 300, files)
wrong = [f"{p}:{n} {c}" for p, l in sorted(found.items()) if len(l) > ALLOWED.get(p, 0) for n, c in l]
check("no dynamic_cast across a plug-in's border", not wrong, "; ".join(wrong))

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
