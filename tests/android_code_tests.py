#!/usr/bin/env python3
"""Suite androidcode (Android 0.114.0): what works on Linux and not on Android, looked for in the source, offline.

A dynamic_cast from the interface of a plug-in (a tool, an importer, an exporter, a media engine) to its QObject, or to another
interface, finds nothing on Android: the program and each plug-in keep their own copy of the interface's type information, and
Android's C++ library compares it by address. It comes over from Linux easily, compiles, and works in every build for a PC.
PluginManager::toolObject() has the object of a tool; from there qobject_cast works.

The system test (tests/crashsafe) runs on emulated tablets alone, for hours: a case that looks for a button that the program
has no longer fails there first. Its object names are looked for in the source here.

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

# object names that a case of the system test looks for and that are not the program's
NAMES_ELSEWHERE = {
    "qt_calendar_nextmonth", "qt_calendar_calendarview", "fileNameEdit", "sidebar",  # Qt's own
    "installPackage",                                     # the case checks that it is not there
    "speechMode", "speechWriteIntoText",                  # S-R06 checks that the options have neither
    "optDefaults", "fontManager", "findRegex",            # only noted down as a fact, there or not
    "tpDownloadText",                                     # put together in OptionsPage::makeLine
    "firstProgramFirst",                                  # an old choice of the first start: set where it is there
}
# (of a name with a part for each row, "tpChoose:qwen3-1.7b", the source has the beginning, "tpChoose:")
LOOKED_FOR = re.compile(r'(?:findChild(?:ren)?<[^()]*?>|\baction)\((?:\w+, )?(?:QStringLiteral|QLatin1String)?\(?"([A-Za-z0-9_.\-]+(?="|%)|[A-Za-z0-9_.\-]+:)'
                        r'|objectName\(\)(?:\.startsWith\(| == )(?:QStringLiteral|QLatin1String)\("([A-Za-z0-9_.\-]+:)')

found, files, literals = {}, 0, set()
for top in ("src", "plugins", "addons", "engines"):
    for folder, _, names in os.walk(os.path.join(ROOT, top)):
        for name in names:
            if name.endswith((".cpp", ".h", ".mm", ".hpp")):
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="replace") as fh:
                    source = fh.read()
                l = casts(source)
                literals.update(re.findall(r'"([A-Za-z0-9_.\-]+(?="|%)|[A-Za-z0-9_.\-]+:)', source))
                files += 1
                if l:
                    found[os.path.relpath(path, ROOT).replace(os.sep, "/")] = l
check("the source is there", files > 300, files)
wrong = [f"{p}:{n} {c}" for p, l in sorted(found.items()) if len(l) > ALLOWED.get(p, 0) for n, c in l]
check("no dynamic_cast across a plug-in's border", not wrong, "; ".join(wrong))

looked, gone, refused = 0, [], []
folder = os.path.join(ROOT, "tests", "crashsafe")
for name in sorted(os.listdir(folder)):
    if name.endswith((".cpp", ".h")):
        with open(os.path.join(folder, name), encoding="utf-8") as fh:
            text = fh.read()
        for m in LOOKED_FOR.finditer(text):
            looked += 1
            wanted = m.group(1) or m.group(2)
            if wanted not in literals and wanted not in NAMES_ELSEWHERE:
                gone.append(f"{name}:{text.count(chr(10), 0, m.start()) + 1} {wanted}")
        for m in re.finditer(r'"(input [^"<\n]*)"', text):
            if not re.fullmatch(r"input [a-z0-9 ]+", re.sub(r"%\d", "1", m.group(1))) and "output" not in m.group(1):
                refused.append(f"{name}:{text.count(chr(10), 0, m.start()) + 1} {m.group(1)}")
check("the script beside the tablet does every input that a case asks for (small letters, digits, spaces)", not refused, "; ".join(refused))
check("the system test's lookups are found", looked > 300, looked)
check("what the system test looks for by name is in the program", not gone, "; ".join(gone))

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
