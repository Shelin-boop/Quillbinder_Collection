#!/usr/bin/env python3
"""Suite dlpage (Android 0.109.1, to-do item 371): the official add-ons on the shared add-ons page name the systems each
add-on is really there for, whichever line's release writes the page: the systems with a package of it on its published
releases (tags addon-<id>-<version> and addon-<id>-<version>-<system>), and Android where the app carries it
(packaging/builtin-addons.txt). Before, the Android line's page said "for Android" for every official add-on (and the
Linux line's "for Linux"). Python only, offline, no build.

  python3 -I tests/download_page_tests.py
"""
import importlib.util
import os
import re
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("downloadpage", os.path.join(ROOT, "tools", "download-page.py"))
dp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dp)

FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def by_id(addons):
    return {a["id"]: a for a in addons}


HOME = "https://github.com/owner/repo"
# the published add-on releases as they were on 2026-12-21 (their files' names), and some that must not count
RELEASES = [
    (["SHA256SUMS.txt", "SOURCES.txt", "transcription-model-1.0-windows-source.tar.gz", "transcription-model-windows.qbpkg"],
     "addon-transcription-model-1.0-windows"),
    (["SHA256SUMS.txt", "SOURCES.txt", "transcription-model-1.0-source.tar.gz", "transcription-model.qbpkg"],
     "addon-transcription-model-1.0"),
    (["SHA256SUMS.txt", "translation-proofreading-1.6-source.tar.gz", "translation-proofreading-1.6.qbpkg"],
     "addon-translation-proofreading-1.6"),
]
OTHERS = [
    (["transcription-model-android-arm64.qbpkg"], "addon-transcription-model-0.9-android"),   # another version
    (["transcription-model-android-arm64.qbpkg"], "addon-transcription-model-1.01-android"),  # not 1.0
    (["SHA256SUMS.txt", "transcription-model-1.0-source.tar.gz"], "addon-transcription-model-1.0-android"),  # no package
]

# ---------------------------------------------------------------------------------------------------- the entries
inapp = dp.builtin_ids(ROOT)
check("the app carries Translation Helper, not Transcription Model (packaging/builtin-addons.txt)",
      "translation-proofreading" in inapp and "transcription-model" not in inapp, sorted(inapp))

none = by_id(dp.official_addons(ROOT))
check("without any add-on release: Translation Helper is for Android (in the app), Transcription Model for no system",
      none["translation-proofreading"]["systems"] == ["Android"] and none["translation-proofreading"]["inapp"]
      and none["transcription-model"]["systems"] == [] and not none["transcription-model"]["inapp"],
      {k: (a["systems"], a["inapp"]) for k, a in none.items()})

real = by_id(dp.official_addons(ROOT, RELEASES + OTHERS))
check("Transcription Model: Linux and Windows, from the packages on its two releases (no Android package is published)",
      real["transcription-model"]["systems"] == ["Linux", "Windows"]
      and real["transcription-model"]["releases"] == ["addon-transcription-model-1.0", "addon-transcription-model-1.0-windows"],
      real["transcription-model"])
check("Translation Helper: Linux from its release's package, Android because the app carries it",
      real["translation-proofreading"]["systems"] == ["Linux", "Android"]
      and real["translation-proofreading"]["releases"] == ["addon-translation-proofreading-1.6"], real["translation-proofreading"])
check("another version's release, a longer version number and a release without a package do not count",
      "Android" not in real["transcription-model"]["systems"]
      and not any(t.endswith("-android") for t in real["transcription-model"]["releases"]), real["transcription-model"])

more = RELEASES + [(["transcription-model-android-arm64.qbpkg", "SHA256SUMS.txt"], "addon-transcription-model-1.0-android")]
check("an Android package on a release of the version makes it for Android too, after Linux and Windows",
      by_id(dp.official_addons(ROOT, more))["transcription-model"]["systems"] == ["Linux", "Windows", "Android"])
rels = dp.addon_releases_of("transcription-model", "1.0", more)
check("a release's packages by system (the file name says windows or android, else Linux)",
      dict(rels).get("addon-transcription-model-1.0-android") == {"android": ["transcription-model-android-arm64.qbpkg"]}
      and dict(rels).get("addon-transcription-model-1.0") == {"linux": ["transcription-model.qbpkg"]}
      and dict(rels).get("addon-transcription-model-1.0-windows") == {"windows": ["transcription-model-windows.qbpkg"]}, rels)
check("lists in words, with Chicago's serial comma",
      dp.words(["Linux"]) == "Linux" and dp.words(["Linux", "Windows"]) == "Linux and Windows"
      and dp.words(["Linux", "Windows", "Android"]) == "Linux, Windows, and Android")

# ---------------------------------------------------------------------------------------------------- the section
sec = dp.addons_section(dp.official_addons(ROOT, RELEASES), HOME)
items = {m.group(1): m.group(0) for m in re.finditer(r'<li data-addon="([^"]+)">.*?</li>', sec, re.S)}
tm, th = items.get("transcription-model", ""), items.get("translation-proofreading", "")
check("Transcription Model is for Linux and Windows, with links to its releases and no word of the Android app",
      "for Linux, Windows</span>" in tm and "A package of its own for Linux and Windows on its releases" in tm
      and HOME + "/releases/tag/addon-transcription-model-1.0-windows" in tm and "Android" not in tm, tm)
check("Translation Helper is for Linux and Android: part of the Android app, a package for Linux on its release",
      "for Linux, Android</span>" in th and "Part of the Android app; nothing to install there." in th
      and "A package of its own for Linux on its release" in th
      and HOME + "/releases/tag/addon-translation-proofreading-1.6" in th and "CC BY-NC 4.0" in th, th)
check("no official add-on is 'for Android' alone any more when it has packages for other systems",
      "for Android</span>" not in sec, sec)
sec0 = dp.addons_section(dp.official_addons(ROOT), HOME)
check("without add-on releases the section lists only what the app carries (an add-on no system has is left out)",
      'data-addon="translation-proofreading"' in sec0 and 'data-addon="transcription-model"' not in sec0
      and "for Android</span>" in sec0 and "A package of its own" not in sec0, sec0)
check("no add-on for any system: no section at all",
      dp.addons_section([dict(a, systems=[]) for a in dp.official_addons(ROOT)], HOME) == "")

# ---------------------------------------------------------------------------------------------------- the command line
with tempfile.TemporaryDirectory() as tmp:
    def folder(name, files):
        d = os.path.join(tmp, name)
        os.makedirs(d)
        for f in files:
            open(os.path.join(d, f), "w").close()
        return d
    main_dir = folder("main", ["Quillbinder-0.109.1-full-rc10-x86_64.AppImage", "Quillbinder-Translation-Server-0.110.0-beta-x86_64.AppImage"])
    old_dir = folder("older", ["Quillbinder-0.109.0-rc2-android-arm64.apk"])
    args = [main_dir, "v0.109.1-rc10", os.path.join(tmp, "site"), "--also", old_dir, "v0.109.0-android-rc2"]
    for i, (files, tag) in enumerate(RELEASES):
        args += ["--addon", folder("addon-%d" % i, files), tag]
    rc = dp.main(["download-page.py"] + args)
    with open(os.path.join(tmp, "site", "addons", "index.html"), encoding="utf-8") as fh:
        page = fh.read()
    with open(os.path.join(tmp, "site", "index.html"), encoding="utf-8") as fh:
        index = fh.read()
    check("--addon gives the add-on releases, but an add-on that is a part of the program is not on the add-ons page (0.114.0); --also "
          "still gives the other systems' cards",
          rc == 0 and 'data-addon="' not in page and "transcription-model" not in page and "translation-proofreading" not in page
          and "releases/download/v0.109.0-android-rc2/Quillbinder-0.109.0-rc2-android-arm64.apk" in index, page[-2500:])
    card = index[index.find('id="servers"'):]
    check("the translation server's AppImage (0.110.0) is on the card \"Servers\" (2026-12-25), not on Linux' card and not the small program",
          "Quillbinder-Translation-Server-0.110.0-beta-x86_64.AppImage" in card and "The program alone (the small AppImage)" not in index
          and "Translation-Server" not in index[:index.find('id="servers"')]
          and "releases/download/v0.109.1-rc10/Quillbinder-0.109.1-full-rc10-x86_64.AppImage" in index, index[-2500:])
    winfiles = ["Quillbinder-0.110.0-full-beta-windows-x64-setup.exe", "Quillbinder-0.110.0-beta-windows-x64-setup.exe",
                "Quillbinder-Translation-Server-0.110.0-beta-windows-x64-setup.exe"]
    rows = dp.others(winfiles)
    check("... and its setup program too, beside the program alone on Windows' card",
          [r[0] for r in rows["windows"]] == ["Quillbinder-0.110.0-beta-windows-x64-setup.exe"] and not rows["linux"]
          and dp.translation_servers(winfiles, "v0.110.0-windows-beta") == [("Windows", winfiles[2], "v0.110.0-windows-beta")], rows)
    rc2 = dp.main(["download-page.py", main_dir, "v0.109.1-rc10", os.path.join(tmp, "site2"), "--other", old_dir, "v1"])
    check("an unknown option stops with the usage", rc2 == 2)

# ---------------------------------------------------------------------------------------------------- the workflow
with open(os.path.join(ROOT, ".github", "workflows", "release-android.yml"), encoding="utf-8") as fh:
    wf = fh.read()
job = wf.split("\n  download-page:\n", 1)[1] if "\n  download-page:\n" in wf else ""
job = re.split(r"\n  [a-z-]+:\n", job, maxsplit=1)[0]
check("the release's page job passes the published add-on releases (no draft, no pre-release) with --addon",
      'select(.tag_name | startswith("addon-"))' in job and "select(.prerelease | not)" in job
      and 'also+=(--addon "addon-$j" "$t")' in job
      and 'python3 -I tools/download-page.py release-names "$main" site "${also[@]}"' in job, job[:400])

# (Android 0.109.1) the master line's release the page is built around: never another system's, with a label or without one
# (Windows 0.109.1 is tagged v0.109.1-windows); jq's test() is Oniguruma, whose (-|$) Python's re reads the same way
m = re.search(r'select\(test\("([^"]+)"\) \| not\)\] \| \.\[0\]', job)
rx = re.compile(m.group(1).replace("\\\\", "\\")) if m else None
tags = {"v0.109.1-rc10": True, "v1.0.0": True, "v0.109.1-windows": False, "v0.106.0-windows-experimental": False,
        "v0.109.1-android": False, "v0.109.1-android-rc3": False,
        # (Android 0.110.0) beta and stable in place of rc
        "v0.109.4-beta": True, "v0.110.0-android-beta": False, "v0.109.2-windows-beta": False, "v1.0.0-stable": True}
check("the page job's master release is Linux's: no tag of Windows or Android, labeled or not",
      rx is not None and all((rx.search(t) is None) == want for t, want in tags.items())
      and 'contains("-windows-")' not in job, m.group(1) if m else job[:300])

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
