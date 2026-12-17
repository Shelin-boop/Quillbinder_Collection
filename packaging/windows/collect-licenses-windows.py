#!/usr/bin/env python3
"""Writes resources/licenses-windows/ (Help > Third-Party Licenses of the Windows program; port, W3, 2026-11-08).

The Windows program ships other files than the AppImage: Qt's own build of Qt 6.12.1 for MSVC (Windows 0.93.0; Qt 6.12.0 since W4a, 2026-11-11; Qt 6.8.3
in W3), with the third-party
code compiled into its DLLs), Hunspell and zlib linked in (vcpkg), Microsoft's C++ runtime DLLs and the spelling
dictionaries. The list has the format of resources/licenses/index.json (tools/collect-licenses.py) and is compiled
into the Windows program under the same resource names (resources/resources-windows.qrc, tools/gen-resources.py).

It is made in a Claude session from these checkouts (the cloud session cannot reach download.qt.io; GitHub works):
  <lic>/qtbase, <lic>/qtsvg,          tools/get-qt-licenses.sh <lic> (the checkouts of the Linux list): Qt's repositories
  <lic>/qtimageformats                at the tag of QB_QT_VERSION (CMakeLists.txt), sparse: every qt_attribution.json,
                                      /LICENSES/, and the files they name
  <lic>/chromium                      the same script: https://github.com/qt/qtwebengine-chromium at the commit that
                                      qtwebengine's tag v<QB_QTPDF_VERSION> builds (Windows 0.93.1: v6.140.0,
                                      e2b413ea3e2d): license files of PDFium and the parts Qt names in "Qt PDF Licensing"
                                      (doc.qt.io/qt-6/qtpdf-licensing.html). Since Qt 6.12 Qt PDF is a Qt Extensions
                                      release of its own (Qt WebEngine's source), listed apart from Qt (to-do item 48)
  <lic>/hunspell                      https://github.com/hunspell/hunspell at v1.7.6 (the overlay port, packaging/windows/vcpkg-ports)
  <lic>/zlib                          https://github.com/madler/zlib at v1.4 (vcpkg's port, packaging/windows/win-vcpkg.sh)
  <dict>                              https://github.com/LibreOffice/dictionaries at libreoffice-25.8.7.3 (en/, de/)

  packaging/windows/collect-licenses-windows.py <lic> <dict>
"""
import json
import os
import re
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # packaging/windows/ (since 2026-11-12)
OUT = os.path.join(ROOT, "resources", "licenses-windows")
LINUX_TEXTS = os.path.join(ROOT, "resources", "licenses", "texts")
LIC, DICT = sys.argv[1], sys.argv[2]


def cmake_var(name):
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r'^set\(%s\s+"([^"]+)"\)' % name, f.read(), re.M)
    if not m:
        sys.exit("collect-licenses-windows.py: %s is not in CMakeLists.txt" % name)
    return m.group(1)


QT_VERSION = cmake_var("QB_QT_VERSION")
QTPDF_VERSION = cmake_var("QB_QTPDF_VERSION")
SOURCES = "https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources"

QT_MODULES = {
    "qtcore": "Qt6Core.dll",
    "qtgui": "Qt6Gui.dll (and the Windows platform plugin qwindows.dll, image plugins)",
    "qtnetwork": "Qt6Network.dll",
    "qtsvg": "Qt6Svg.dll, qsvg.dll, qsvgicon.dll",
    "qtimageformats": "the image plugin qwebp.dll",
}
# Qt's third-party parts that the Windows build carries (by the Id of their qt_attribution.json);
# left out: build system, Android, Unix-only (forkfd), ARM NEON (pixman), SQL, WebAssembly, XCB,
# macOS, D-Bus, Wayland, SQL and the test library: none of them is in the Windows program. Qt 6.12 (W4a): IAccessible2
# is no longer listed; emoji-segmenter (Qt Gui) and tl-expected (Qt Core) are new; WebP from Qt Image Formats, the one
# image plugin of that module the Windows program keeps (as the AppImage: packaging/windows/win-ci.sh removes the others)
QT_PARTS = [
    "blake2", "doubleconversion", "easing", "md4", "md5", "pcre2", "pcre2-sljit", "rfc6234", "sha1",
    "sha3_endian", "sha3_keccak", "siphash", "tinycbor", "zlib", "tika-mimetypes", "unicode-character-database",
    "unicode-cldr", "d3d12memoryallocator", "vulkanmemoryallocator", "freetype", "freetype-zlib", "freetype-bdf",
    "freetype-pcf", "harfbuzz-ng", "icc-srgb-color-profile", "libjpeg", "libpng", "md4c",
    "opengl-headers", "opengl-es2-headers", "grayraster", "smooth-scaling-algorithm", "xserverhelper",
    "rhi-miniengine-d3d12-mipmap", "aglfn", "vulkan-xml-spec", "webgradients", "wintab", "psl-data", "libpsl",
    "xsvg", "emoji-segmenter", "tlexpected", "libwebp",
]

texts = {}      # file name -> text
components = []


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


def add_text(name, body):
    texts[name] = body.rstrip() + "\n"
    return name


def qt_attributions():
    out = {}
    for repo in ("qtbase", "qtsvg", "qtimageformats"):
        base = os.path.join(LIC, repo)
        for dirpath, dirs, files in os.walk(base):
            # (Windows 0.93.1, as tools/collect-licenses.py since Linux 0.93.1: the attribution files of Qt's own tests
            # name made-up parts; none of them is in the program)
            dirs[:] = [d for d in dirs if d not in (".git", "tests")]
            if "qt_attribution.json" not in files:
                continue
            data = json.loads(read(os.path.join(dirpath, "qt_attribution.json")), strict=False)
            for item in data if isinstance(data, list) else [data]:
                item["_dir"] = dirpath
                item["_repo"] = base
                out[item.get("Id", "")] = item
    return out


def spdx_ids(expr):
    return [t for t in re.split(r"[\s()]+", expr or "") if t and t not in ("AND", "OR", "WITH")]


def qt_part_text(item):
    lines = [item.get("Name", item["Id"])]
    if item.get("Version"):
        lines.append("Version: " + item["Version"])
    if item.get("Homepage"):
        lines.append("Homepage: " + item["Homepage"])
    if item.get("Description"):
        lines.append(item["Description"].replace("\n", " "))
    copyright = item.get("Copyright")
    if isinstance(copyright, list):
        copyright = "\n".join(copyright)
    if copyright:
        lines += ["", copyright]
    if item.get("CopyrightFile"):
        lines += ["", read(os.path.normpath(os.path.join(item["_dir"], item["CopyrightFile"])))]
    lines.append("")
    files = item.get("LicenseFiles") or ([item["LicenseFile"]] if item.get("LicenseFile") else [])
    if files:
        for f in files:
            lines += [read(os.path.normpath(os.path.join(item["_dir"], f))), ""]
    else:
        for spdx in spdx_ids(item.get("LicenseId")):
            p = os.path.join(item["_repo"], "LICENSES", spdx + ".txt")
            if os.path.exists(p):
                lines += [read(p), ""]
    return "\n".join(lines)


def comp(name, version, license, where, text, source="", sourceFile=""):
    c = {"name": name, "version": version, "license": license, "where": where, "text": text}
    if source:
        c["source"] = source
    if sourceFile:
        c["sourceFile"] = sourceFile
    components.append(c)


WINDOWS_PARTS = ("Botan", "RNP (with sexpp)", "json-c", "bzip2", "QtKeychain", "EFF large word list", "ZXing-C++")
# 1.0 (card N4): libqbwan (Live Sync over the internet, item 164) and its Rust crates: the list of every crate with its license
# text is made by cargo-about when the library is built (THIRD-PARTY-qbwan.txt, beside qbwan.dll in licenses\, in the APK in
# assets/licenses); the window shows that file ("external") and this note when it is not found
QBWAN_NOTE = """libqbwan, Quillbinder's library for Live Sync over the internet, is built from Quillbinder's own source (engines/qbwan,
GPL-3.0-or-later) and about 300 Rust crates of other projects, chief among them iroh (n0, MIT or Apache-2.0). Each crate is under
its own license: MIT, Apache-2.0, ISC, Unicode-3.0, BSD-3-Clause, Zlib, BSD-2-Clause or CDLA-Permissive-2.0 (the build allows no
other). The list of every crate with its version, and the full text of each license, is the file THIRD-PARTY-qbwan.txt that
cargo-about makes when the library is built: on Windows in the folder licenses beside qbwan.dll, on Android in the APK's
assets/licenses. The crates' sources are those of crates.io at the versions of engines/qbwan/Cargo.lock.
"""


def windows_program_parts():
    """Windows 0.100.0: the encryption's libraries, QtKeychain and the passphrase words, from tools/licenses-extra.json (the
    Linux list's entries; the same versions), and dirent (header only, Windows)."""
    with open(os.path.join(ROOT, "tools", "licenses-extra.json"), encoding="utf-8") as f:
        extra = json.load(f)
    entries = extra if isinstance(extra, list) else next(v for v in extra.values() if isinstance(v, list))
    out = []
    for e in entries:
        if e.get("name") not in WINDOWS_PARTS:
            continue
        srcs = e["source"] if isinstance(e["source"], list) else [e["source"]]
        body = "\n".join(read(os.path.join(ROOT, x)) for x in srcs)
        where = e["where"].replace("compiled into the program", "compiled into quillbinder.exe").replace(
            "linked into the program", "linked into quillbinder.exe (Windows: Credential Manager)").replace(
            "built by tools/get-crypto.sh", "built by packaging/windows/win-crypto.sh")
        url = e.get("url", "").replace("built by tools/get-crypto.sh", "built with MSVC by packaging/windows/win-crypto.sh")
        out.append({"name": e["name"], "version": e["version"], "license": e["license"], "where": where,
                    "text": add_text(e["file"], body), "source": url})
    out.append({"name": "dirent for Windows", "version": "1.26", "license": "MIT",
                "where": "a header with which RNP's file code compiles with Microsoft's compiler (packaging/windows/win-crypto.sh)",
                "text": add_text("dirent.txt", read(os.path.join(ROOT, "packaging", "windows", "licenses", "crypto-dirent.txt"))),
                "source": "https://github.com/tronkko/dirent, tag 1.26 (commit 31db6474b5231c180bd4618c8c90e43af50c86d0)"})
    out.append({"name": "libqbwan's Rust crates (iroh and others)", "version": "",
                "license": "MIT, Apache-2.0, ISC, Unicode-3.0, BSD-3-Clause, Zlib, BSD-2-Clause, CDLA-Permissive-2.0 (each crate's own)",
                "where": "Live Sync over the internet: qbwan.dll beside the program, loaded only while sync over the internet is on (1.0)",
                "text": add_text("qbwan.txt", QBWAN_NOTE), "external": "licenses/THIRD-PARTY-qbwan.txt",
                "source": "crates.io, at the versions of engines/qbwan/Cargo.lock of the Quillbinder source"})
    return out


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(os.path.join(OUT, "texts"))

    # ---- the program itself and its icons (as in the Linux list)
    comp("Quillbinder", "", "GPL-3.0-or-later (GNU General Public License version 3 or later)", "the program itself",
         add_text("quillbinder-GPL-3.0.txt", read(os.path.join(LINUX_TEXTS, "quillbinder-GPL-3.0.txt"))),
         "https://github.com/Shelin-boop/Quillbinder_Collection")
    comp("Breeze icons (a subset)", "", "LGPL-3.0-or-later", "icons of the menus and toolbars",
         add_text("breeze-icons.txt", read(os.path.join(LINUX_TEXTS, "breeze-icons.txt"))),
         "the SVG files themselves, in resources/icons of the Quillbinder source "
         "(https://github.com/Shelin-boop/Quillbinder_Collection); upstream: https://invent.kde.org/frameworks/breeze-icons")

    # ---- Qt
    qtsrc = f"qt-everywhere-src-{QT_VERSION}.tar.xz"
    comp(f"Qt {QT_VERSION}", QT_VERSION, "LGPL-3.0-only",
         "Qt6Core, Qt6Gui, Qt6Widgets, Qt6Network, Qt6Xml, Qt6Svg, Qt6PrintSupport (DLLs beside the program) and Qt's "
         "plugins (platforms, styles, imageformats, iconengines, tls, networkinformation, generic). "
         "The DLLs are The Qt Company's own build for Windows (MSVC 2022, 64 bit), unchanged; each can be replaced "
         "by another build of the same version.",
         add_text("qt.txt", "Qt " + QT_VERSION + "\nCopyright (C) The Qt Company Ltd. and other contributors.\n"
                  "https://www.qt.io\n\nQt is used under the GNU Lesser General Public License version 3 (below); "
                  "the GNU General Public License version 3 it refers to is listed under the full texts of common "
                  "licenses.\n\n" + read(os.path.join(LIC, "qtbase", "LICENSES", "LGPL-3.0-only.txt"))),
         f"{SOURCES}, file {qtsrc} (the Qt Project's source release; also https://download.qt.io/official_releases/"
         f"qt/{QT_VERSION.rsplit('.', 1)[0]}/{QT_VERSION}/single/ and the tag v{QT_VERSION} of https://code.qt.io)", qtsrc)

    # Qt PDF (Windows 0.93.1, to-do item 48): since Qt 6.12 a Qt Extensions release with a version of its own, built
    # from Qt WebEngine's source, which qt-everywhere-src no longer holds
    pdfsrc = f"qtwebengine-everywhere-src-{QTPDF_VERSION}.tar.xz"
    comp("Qt PDF", QTPDF_VERSION, "LGPL-3.0-only",
         "Qt6Pdf.dll, Qt6PdfWidgets.dll (beside the program) and the image plugin qpdf.dll",
         add_text("qt-pdf.txt", "Qt PDF " + QTPDF_VERSION + "\nCopyright (C) The Qt Company Ltd. and other contributors.\n"
                  "https://www.qt.io\n\nThe DLLs are The Qt Company's own build of Qt PDF " + QTPDF_VERSION + ", the Qt "
                  "Extensions release for Qt " + QT_VERSION.rsplit(".", 1)[0] + ", for Windows (MSVC 2022, 64 bit), "
                  "unchanged; each can be replaced by another build of the same version. Since Qt 6.12 Qt PDF is "
                  "released with Qt WebEngine, apart from Qt itself; its source is Qt WebEngine's. Qt PDF is used under "
                  "the GNU Lesser General Public License version 3 (below); the parts inside it (PDFium and the parts of "
                  "Chromium it uses) are listed under their own licenses.\n\n"
                  + read(os.path.join(LIC, "qtbase", "LICENSES", "LGPL-3.0-only.txt"))),
         f"{SOURCES}, file {pdfsrc} (the Qt Project's source release of Qt WebEngine and Qt PDF; also "
         f"https://download.qt.io/official_releases/qtwebengine/{QTPDF_VERSION.rsplit('.', 1)[0]}/{QTPDF_VERSION}/src/ "
         f"and the tag v{QTPDF_VERSION} of https://code.qt.io/qt/qtwebengine)", pdfsrc)

    attr = qt_attributions()
    for pid in QT_PARTS:
        item = attr[pid]
        module = item.get("QDocModule", "")
        where = QT_MODULES.get(module, "Qt")
        comp(f"{item.get('Name', pid)} (in Qt)", item.get("Version", ""), item.get("License", item.get("LicenseId", "")),
             where, add_text(f"qt-{pid}.txt", qt_part_text(item)),
             f"the Qt source, file {qtsrc}", qtsrc)

    # ---- Qt PDF (PDFium and the parts it builds in; Qt's list in "Qt PDF Licensing" plus PDFium's own parts)
    ch = os.path.join(LIC, "chromium", "chromium")
    pdf_where = "Qt6Pdf.dll (showing PDF files)"

    def pdf(name, version, license, files, header=""):
        body = header + "".join(read(os.path.join(ch, f)) + "\n" for f in files)
        key = "qtpdf-" + re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") + ".txt"
        comp(f"{name} (in Qt PDF)", version, license, pdf_where, add_text(key, body),
             f"the source of Qt WebEngine and Qt PDF, file {pdfsrc}", pdfsrc)

    pdf("PDFium", "", "BSD-3-Clause", ["third_party/pdfium/LICENSE"])
    pdf("The Chromium Project", "", "BSD-3-Clause", ["LICENSE"])
    pdf("Abseil", "", "Apache-2.0", ["third_party/abseil-cpp/LICENSE"])
    pdf("FreeType", "", "FTL (FreeType License)", ["third_party/freetype/src/docs/FTL.TXT"])
    pdf("ICU", "", "Unicode-3.0 (ICU License)", ["third_party/icu/LICENSE"])
    pdf("libjpeg-turbo", "", "IJG, BSD-3-Clause, Zlib", ["third_party/libjpeg_turbo/LICENSE.md", "third_party/libjpeg_turbo/README.ijg"])
    pdf("libpng", "", "Libpng-2.0, Libpng", ["third_party/libpng/LICENSE"])
    pdf("zlib", "", "Zlib", ["third_party/zlib/LICENSE"])
    pdf("OpenJPEG", "2.5.3", "BSD-2-Clause", [],  # README.pdfium of the chromium commit above
        "\n".join(l[3:] if l.startswith(" * ") else l.lstrip(" *") for l in
                  read(os.path.join(ch, "third_party/pdfium/third_party/libopenjpeg/opj_includes.h")).split("*/")[0].split("\n")) + "\n")
    lcms_head = read(os.path.join(ch, "third_party/pdfium/third_party/lcms/src/cmscnvrt.c")).split("//---------------------------------------------------------------------------------")[1]
    pdf("Little CMS", "2.15", "MIT", [], "\n".join(l[2:] for l in lcms_head.strip().split("\n")) + "\n")
    agg = read(os.path.join(ch, "third_party/pdfium/third_party/agg23/agg_basics.h")).split("#ifndef")[0]
    pdf("Anti-Grain Geometry", "2.3", "MIT-like (permission notice below)", [], "\n".join(l[3:] for l in agg.strip().split("\n")) + "\n")
    pdf("BigInt", "", "Public domain (notice below)", ["third_party/pdfium/third_party/bigint/LICENSE"])
    pdf("FP16", "", "MIT", ["third_party/pdfium/third_party/fp16/LICENSE"])
    pdf("fast_float", "", "MIT", [],
        "Copyright (c) 2021 The fast_float authors\n\n" + read(os.path.join(LIC, "qtbase", "LICENSES", "MIT.txt")))

    # ---- linked into the program (vcpkg, static)
    hs = os.path.join(LIC, "hunspell")
    comp("Hunspell", "1.7.6", "MPL-1.1 or GPL-2.0-or-later or LGPL-2.1-or-later (used under MPL-1.1)",
         "spelling (linked into quillbinder.exe)",
         add_text("hunspell.txt", "".join(read(os.path.join(hs, f)) + "\n" for f in
                                          ("COPYING", "license.hunspell", "license.myspell", "COPYING.MPL"))),
         f"{SOURCES}, file hunspell-1.7.6.tar.gz (also https://github.com/hunspell/hunspell, tag v1.7.6)",
         "hunspell-1.7.6.tar.gz")
    comp("zlib", "1.4", "Zlib", "reading and writing packed files (linked into quillbinder.exe)",
         add_text("zlib.txt", read(os.path.join(LIC, "zlib", "LICENSE"))), "https://github.com/madler/zlib, tag v1.4")
    # 0.65.0: the check of package signatures, compiled in from the Quillbinder source (src/core/third_party)
    comp("Monocypher", "4.0.3", "BSD-2-Clause (dual-licensed: BSD-2-Clause or CC0-1.0)",
         "the check of package signatures (Ed25519), compiled into quillbinder.exe",
         add_text("monocypher.txt", read(os.path.join(ROOT,
                                                       "src", "core", "third_party", "monocypher", "LICENCE.md"))),
         "src/core/third_party/monocypher of the Quillbinder source; upstream: https://github.com/LoupVaillant/Monocypher, tag 4.0.3")

    # ---- the built-in encryption's parts and the key store (Windows 0.100.0): the entries of tools/licenses-extra.json that
    # the Windows program has too (the same pins; win-crypto.sh builds them with MSVC), and dirent's header, with which
    # RNP's file code compiles on Windows
    for c in windows_program_parts():
        components.append(c)

    # ---- Microsoft's C++ runtime
    comp("Microsoft Visual C++ Runtime", "14.x", "Microsoft Software License Terms (redistributable code of Visual Studio)",
         "msvcp140*.dll, vcruntime140*.dll, concrt140.dll, vccorlib140.dll beside the program",
         add_text("msvc-runtime.txt",
                  "Microsoft Visual C++ Runtime\nCopyright (c) Microsoft Corporation. All rights reserved.\n\n"
                  "These DLL files are Microsoft's redistributable C++ runtime, copied unchanged from Visual Studio by\n"
                  "Qt's deployment tool. Microsoft allows them to be distributed with programs built with Visual Studio\n"
                  "under the terms for \"Distributable Code\" of the Microsoft Software License Terms of Visual Studio\n"
                  "(https://visualstudio.microsoft.com/license-terms/, and the file redist.txt of Visual Studio).\n"
                  "They are not covered by Quillbinder's license, may not be changed, and are used only as part of\n"
                  "this program.\n"))

    # ---- spelling dictionaries (LibreOffice's, unchanged; the German ones renamed from de_XX_frami)
    lo = "https://github.com/LibreOffice/dictionaries, tag libreoffice-25.8.7.3"
    en = os.path.join(DICT, "en")
    de = os.path.join(DICT, "de")
    comp("English (United States) spelling dictionary", "2020.12.07", "SCOWL license (BSD-like, permissive)",
         "dictionaries/en_US.aff, en_US.dic", add_text("dict-en_US.txt", read(os.path.join(en, "README_en_US.txt"))),
         f"the files themselves (Hunspell dictionaries are their own source); {lo}, folder en")
    comp("English (United Kingdom) spelling dictionary", "", "GNU LGPL (as stated by its authors, below)",
         "dictionaries/en_GB.aff, en_GB.dic",
         add_text("dict-en_GB.txt", read(os.path.join(en, "README_en_GB.txt")) + "\n" + read(os.path.join(en, "README.txt"))),
         f"the files themselves; {lo}, folder en", "libreoffice-dictionaries-25.8.7.3-en.tar")
    comp("German (Germany, Austria, Switzerland) spelling dictionaries (frami)", "", "GPL-2.0 or GPL-3.0",
         "dictionaries/de_DE, de_AT, de_CH (.aff, .dic)",
         # the README is Latin-1
         add_text("dict-de-frami.txt", open(os.path.join(de, "README_de_DE_frami.txt"), encoding="latin-1").read()
                  + "\n" + read(os.path.join(de, "COPYING_GPLv2")) + "\n" + read(os.path.join(de, "COPYING_GPLv3"))),
         f"{SOURCES}, file libreoffice-dictionaries-25.8.7.3-de.tar (the dictionaries in the form LibreOffice and Ubuntu "
         f"distribute and maintain them; {lo}, folder de)", "libreoffice-dictionaries-25.8.7.3-de.tar")

    # ---- Windows 0.106.0 (item 300): Noto Serif, the program's text font on Windows (packaging/windows/fonts, in the repository)
    comp("Noto Serif", "2020-12-25 (Ubuntu 24.04's fonts-noto-core 20201225-2)", "OFL-1.1",
         "fonts/NotoSerif-Regular.ttf, -Bold.ttf, -Italic.ttf, -BoldItalic.ttf",
         add_text("font-noto-serif.txt", read(os.path.join(ROOT, "packaging", "windows", "fonts", "OFL.txt"))),
         "the font files themselves (fonts are their own source); https://github.com/notofonts")

    # ---- full texts the licenses above refer to
    common = []
    for name, path in (("LGPL-3.0", ("qtbase", "LGPL-3.0-only.txt")), ("GPL-3.0", ("qtbase", "GPL-3.0-only.txt")),
                       ("GPL-2.0", ("qtbase", "GPL-2.0-only.txt")), ("MPL-2.0", ("qtbase", "MPL-2.0.txt")),
                       ("Apache-2.0", ("qtbase", "Apache-2.0.txt")), ("Unicode-3.0", ("qtbase", "Unicode-3.0.txt"))):
        common.append({"name": name, "text": add_text(f"common-{name}.txt", read(os.path.join(LIC, path[0], "LICENSES", path[1])))})
    common.append({"name": "LGPL-2.1", "text": add_text("common-LGPL-2.1.txt", read(os.path.join(DICT, "de", "COPYING_LGPL_v2.1.txt")))})
    common.append({"name": "LGPL-2.0", "text": add_text("common-LGPL-2.0.txt", read(os.path.join(DICT, "de", "COPYING_LGPL_v2.0.txt")))})
    common.append({"name": "GPL-2.0 (as shipped with the English dictionaries)", "text": add_text("common-en-license.txt", read(os.path.join(en, "license.txt")))})

    index = {
        "note": "Made by packaging/windows/collect-licenses-windows.py from Qt " + QT_VERSION + "'s attribution files, the license files of "
                "Qt PDF " + QTPDF_VERSION + "'s parts, Hunspell 1.7.6, the encryption's libraries, zlib 1.4 and LibreOffice's dictionaries (sources pinned in the script).",
        "components": components,
        "commonLicenses": common,
    }
    for name, body in texts.items():
        with open(os.path.join(OUT, "texts", name), "w", encoding="utf-8", newline="\n") as f:
            f.write(body)
    with open(os.path.join(OUT, "index.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(index, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print(f"{len(components)} components, {len(common)} common licenses, {len(texts)} text files")


main()
