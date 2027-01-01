#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The names of a release's files (0.116.0, the writer's wish): one pattern on every system,

    Quillbinder-<version>-<system>[-<what it is>].<extension>

    Quillbinder-0.116.0-Linux.AppImage                       the program (the full version, the only one there is since 0.109.0)
    Quillbinder-0.116.0-Windows.exe                          its setup program
    Quillbinder-0.116.0-Android.apk
    Quillbinder-0.116.0-Linux-Translation-Server.AppImage    and ...-Windows-Translation-Server.exe
    Quillbinder-0.116.0-Linux-Sync-Server.tar.gz
    Quillbinder-0.116.0-Linux-NAS-Server.tar.gz              the Docker image

The word of the release ("beta") is not in the names any more: the release page and the program say it. Releases up to 0.115
had other names (Quillbinder-0.115.0-full-beta-x86_64.AppImage ...); the tools that read releases (the download page, the
release text, the update file) ask kind() and know both.

    tools/file_names.py <file name>...      says what each file is
"""
import re
import sys

NEW = re.compile(r"^Quillbinder-(\d+(?:\.\d+)+)-(Linux|Windows|Android)(?:-([A-Za-z]+(?:-[A-Za-z]+)*))?\.(AppImage|exe|apk|tar\.gz|zip)$")
PARTS = {  # (system, what it is in the name, extension) -> kind
    ("Linux", "", "AppImage"): "full", ("Windows", "", "exe"): "full", ("Android", "", "apk"): "full",
    ("Linux", "Translation-Server", "AppImage"): "translation-server", ("Windows", "Translation-Server", "exe"): "translation-server",
    ("Linux", "Sync-Server", "tar.gz"): "sync-server", ("Linux", "NAS-Server", "tar.gz"): "nas-server",
    ("Windows", "Symbols", "zip"): "symbols",
}


def kind(name):
    """(system, what) of a release's file: the system is "linux", "windows" or "android"; what is "full" (the program with all its
    parts), "small" (the program alone, up to 0.107), "full-zip" and "small-zip" (Windows' zip files, up to 0.91), "symbols",
    "translation-server", "sync-server" or "nas-server". ("", "") for every other file (packages, checksums, texts)."""
    m = NEW.match(name)
    if m:
        what = PARTS.get((m.group(2), m.group(3) or "", m.group(4)))
        return (m.group(2).lower(), what) if what else ("", "")
    # the names up to 0.115
    if re.match(r"^quillbinder-sync-server-\d+(?:\.\d+)*(?:-[A-Za-z0-9.]+)?\.tar\.gz$", name):
        return "linux", "sync-server"
    if re.match(r"^quillbinder-server-\d+(?:\.\d+)*-docker-image\.tar\.gz$", name):
        return "linux", "nas-server"
    windows = "windows" in name.lower()
    if name.startswith("Quillbinder-Translation-Server"):
        if windows and name.endswith(".exe"):
            return "windows", "translation-server"
        return ("linux", "translation-server") if name.endswith(".AppImage") and not windows else ("", "")
    full = "-full-" in name
    if name.endswith(".AppImage"):
        return "linux", "full" if full else "small"
    if windows and name.endswith("-setup.exe"):
        return "windows", "full" if full else "small"
    if windows and name.endswith(".zip"):
        return "windows", "symbols" if "symbols" in name else "full-zip" if full else "small-zip"
    if name.endswith(".apk"):
        return "android", "full"
    return "", ""


def name_for_old_programs(name):
    """The name that the update file gives a file. Quillbinder for Windows up to 0.115 takes a setup program only under the pattern of
    its own time, and never looks at the address: under the new name it would say that there is no update. So the update file goes
    on with the old name (it is that of a file in a temporary folder, which nobody sees), and its address leads to the new one."""
    m = NEW.match(name)
    if m and kind(name) == ("windows", "full"):
        return "Quillbinder-%s-full-windows-x64-setup.exe" % m.group(1)
    return name


if __name__ == "__main__":
    for n in sys.argv[1:]:
        print("%s: %s" % (n, " ".join(kind(n)).strip() or "no file with a name of its own"))
