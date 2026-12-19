# Building Quillbinder for Android

For programmers. What the program does and where to download it: [README.md](../README.md); the user manual:
[manual.md](manual.md). This page holds the parts of the README that are about building, testing and packaging. Since
2026-12-17 Linux, Windows and Android are code bases of their own, and since Android 0.109.0 this source holds the
Android line alone: it builds only for Android, and there is no build for a PC.

## How the downloads are made

Everything on the Releases page for Android is built by GitHub from this source code. A release
(`.github/workflows/release-android.yml`) publishes the APK of the commit whose suites passed, signed with the project's
key for Android, with its list of checksums (`SHA256SUMS-android.txt`, signed with the project's key
`packaging/quillbinder-signing-public.pem` in `SHA256SUMS-android.txt.sig`); no release is published with a failing
suite, and the signing keys are used only in jobs of their own that run no third-party code. How to check a download
yourself: the user manual, section 17.

The source code of every third-party library the APK carries, in exactly the versions used, is named in the release's
`THIRD-PARTY-SOURCES-android.txt` and is on the release
[Third-party source code](https://github.com/Shelin-boop/Quillbinder_Collection/releases/tag/third-party-sources).

## Build

The APK is built by GitHub on its Ubuntu 24.04 machines (`.github/workflows/android.yml`, started by hand on a branch
`android/...`) with The Qt Company's Qt for Android (`QB_QT_VERSION` in `CMakeLists.txt`, installed by
`packaging/android/android-qt.sh`) and the Android NDK the workflow names (`QB_NDK`). Everything runs through one
script, `packaging/android/android-ci.sh`: the program for arm64-v8a, packed into an APK for tablets and signed with the
key for trial builds, then the program once more for x86_64, started on an emulated tablet
(`packaging/android/android-emulator.sh`). A build on your own computer takes the same steps with the tools the
workflow installs. `CMakeLists.txt` stops with a message when it is not configured with Qt's toolchain file for Android.

## Tests

```
packaging/android/android-tests.sh          # the suites on an emulated tablet (.github/workflows/android-system-test.yml, kind suites)
packaging/android/android-system-test.sh    # the system test (tests/crashsafe/) on emulated tablets (the same workflow)
python3 -I tests/<name>_tests.py            # the Python checks of the repository's tools, on any computer
python3 -I tools/release-handover.py --check-entries
```

A suite that runs one of the repository's Python tools on the tablet asks the machine that controls the emulated
tablet (`packaging/android/host-bridge.py`), because the tablet has no Python.

## Add-ons

Extensions are delivered as `.qbpkg` packages (see `src/core/Addons.h` and section 17 of the manual); the app itself
comes only as an APK. Wrote an add-on of your own and want it listed as an official add-on (reviewed, built and signed
by the project, its source staying in your repository)? See [docs/official-addons.md](official-addons.md) and the
issue form "Add-on for the official list".

```
tools/make-package.py addon [--platform android-arm64 --runtime <APP_RUNTIME>] <folder> <out.qbpkg>
tools/make-package.py bundle --id ... --name ... --version ... a.qbpkg b.qbpkg out.qbpkg
```

The parts and add-ons with libraries are made by Android scripts of their own (`packaging/android/android-speech.sh`,
`android-media.sh`, `android-engines.sh`, `android-translator.sh`); the add-ons without libraries (themes, compile
formats, templates) are one file for every system.

## Releases

Quillbinder for Android is developed on branches `android/...`; `android/main` gets a merge only on the project
owner's word, and the workflows start only by hand. A release (`release-android.yml`) runs on the tested commit:
every suite on several machines, then the tested files are published, with no new build.

`src/text/PageLayout.cpp` calls a private Qt class (page margins without an entry in the undo history). The program must
therefore run on the Qt it was built with, which the APK carries itself (`APP_RUNTIME` names it; an add-on with
libraries is built for the same runtime).

## Writing tools (add-ons with a plugin)

The name generator, the scratch pad and text statistics are Qt plugins that implement `src/tools/ToolApi.h`
(a header of pure virtual classes: the program gives a tool a `ToolHost`; nothing is linked against the
program). On Android they are libraries inside the APK (their data in its assets), so they have no packages of their own
(`addons/tool-*` and their `plugins.txt` name them).

The name lists are made from the Python package Faker (MIT licence) by `tools/make-name-lists.py`.
Running instances find each other through local sockets (`src/ui/ToolHost.h`).

## Audio and video (add-ons with libraries of their own)

Playback is the add-on "Media Playback" (`addons/media-playback`). Since 1.1 (program 0.50) its FFmpeg decodes
free formats only (set "base" of `tools/build-ffmpeg.sh`); the add-on "Extra Video and Audio Formats"
(`addons/media-extra-formats`) brings the full FFmpeg (set "full"), which Media Playback loads instead while it is
installed and switched on (`plugins/media/MediaEngine.*`). Without it, a file in a format the base set cannot
decode gets a message naming its formats and the add-on (`plugins/media/impl/QtPlayer.cpp`). The program only knows the interface
`src/media/MediaApi.h` and draws the controls (`src/ui/MediaPlayback.*`, `MediaView`, `MainWindowMedia.cpp`);
the add-on brings two libraries from `plugins/media` (a small plugin the program loads at start, and the
player built on Qt Multimedia, loaded with the first audio or video file) plus Qt Multimedia 6.12.1 (with the
Qt Quick and Qt QML libraries its FFmpeg backend needs) and an FFmpeg 9.1 that decodes only. On the tablet Media Playback is a
part of the app (`packaging/android/android-media.sh`, FFmpeg built by `packaging/android/android-ffmpeg.sh`), and the
tablet's own decoders play H.264, H.265, AAC and the like.

## Importers: old Word files and web pages (add-ons with a plugin)

`src/import/ImporterApi.h` (interface 1.0) lets an add-on read files by suffix and import web pages. An importer
hands back plain structs (`Content`: paragraphs with runs, notes, pictures); the program makes the document
(`src/import/ImportedContent.*`), so styles, lists, notes and pictures follow the project. On Android both importers are
libraries inside the APK:

- `plugins/importers/word97` → add-on "Word 97–2003 Import" (`addons/import-word97`): a reader of the Word binary
  format (compound file, piece table, character / paragraph / style properties, lists, tables, fields, footnotes,
  endnotes, comments, inline pictures) without another program (a Word 6.0 / 95 file is saved as .docx on a computer first: the tablet runs no LibreOffice).
- `plugins/importers/web` → add-on "Web Page Import" (`addons/import-web`): fetching with Qt Network, a forgiving
  HTML parser (`Html.*`), the article finder (`Article.*`, the approach of "readability" tools) and the window.
  The APK brings Qt's TLS plugin and OpenSSL.

## Projects in Scrivener 3 format

`src/import/ScrivenerFormat.*` reads and writes `.scriv` folders (File > Save As, New Project > Format, opening a
`.scrivx`). The window works on a working copy (an ordinary project in `ScrivenerProjects` of the program's data folder)
whose `Project::scrivenerPath` names the `.scriv`; `Project::save` then calls `scrivener::sync`, which writes only what
changed (state in `settings/scrivener-sync.json`: hashes of both sides, so files Scrivener changed meanwhile are not
overwritten). What is written follows a real Scrivener 3.4 project (the sample of github.com/writerslogic/scrivener-mcp,
`tests/sample-project.scriv`); the header of `ScrivenerFormat.h` lists what is and is not written. `tests/scrivener_checks.cpp`
checks it (with `QB_SCRIV_SAMPLE` also against the real sample: an unchanged save leaves every file byte for byte as it was).

## Compile part 2: format editor, PDF, EPUB

`src/compile/PdfExporter.*` (own paginator on top of Qt's text layout: footnotes at the page bottom, headers and footers,
right-hand chapter pages, widows and orphans, a contents page with links, PDF bookmarks written into the file by an
incremental update), `src/compile/EpubExporter.*` (EPUB 3 with NCX, checked with epubcheck), `src/compile/Look.*` (the
look of a paragraph, shared by both and matching the DOCX writer), `src/ui/FormatEditor.cpp` (the nine pages of the
format editor). Style overrides, replacements, transformations and the contents settings are part of
`compile::Format` (`CompileFormat.h`); the compiler applies them (`Compiler::finish`). The exporter interface is 1.3
(`ExporterApi.h`): plugins built for 1.2 must be rebuilt (the bundled Markdown plugin is part of the app).

## Layout

| Folder | Contents |
|--------|----------|
| `src/core` | project model, binder, document store, snapshots, backups, search, templates |
| `src/text` | script formats and their elements (`Script`), Fountain and Final Draft files (`ScriptIO`), Markdown dialect and RTF reader/writer, display formats, formatting set by hand (`DirectFormat`), paragraph and character styles (`Styles`), pages of the page view (`PageLayout`, the one file that uses private Qt headers) |
| `src/compile` | compile model, formats, DOCX writer, PDF and EPUB writers (`PdfExporter`, `EpubExporter`, `Look`), Fountain and Final Draft exporters (`ScriptExporters`), plugin manager, exporter API |
| `src/import` | file import (txt, md, rtf, docx, odt, fountain, fdx, images, PDF), Scrivener import, projects in Scrivener 3 format (`ScrivenerFormat`), the importer interface for add-ons (`ImporterApi.h`) and what the program makes of their content (`ImportedContent`) |
| `src/ui` | all windows and dialogs; the program's side of the writing tools and the link between running instances (`ToolHost`, `MainWindowTools`); themes (`Theme`: colors and fonts per area, theme files; `ThemeDialogs`: preview, theme list); commands and shortcuts (`Commands`, `KeyboardPage`); menus, toolbars and layouts of the main window (`MainWindowBars`, `ToolbarConfig`, `Layouts`); copyholders (`Copyholder`); page size dialog (`PageDialogs`); scriptwriting (`ScriptEditing`: Tab, Enter and auto-completion in the text editor; `MainWindowScript`: commands; `ScriptDialogs`: Script Settings) |
| `src/tools` | `ToolApi.h`: the interface between the program and writing tools (plugins) |
| `src/media` | `MediaApi.h`: the interface between the program and a media engine (add-on "Media Playback") |
| `plugins/` | example C++ exporter (Markdown), JSON command plugins (LibreOffice, Pandoc), writing tools (`plugins/tools/`: name generator, scratch pad, text statistics), media engine (`plugins/media/`), importers (`plugins/importers/`: Word 97–2003, web pages) |
| `resources/` | app icon, bundled Breeze icon subset (LGPL-3.0-or-later, see `resources/icons/COPYING-BREEZE`) |
| `addons/` | sources of the add-ons (themes, project templates, compile format, scriptwriting pack, the three writing tools, media playback, the two importers) |
| `tools/` | `make-package.py` (builds .qbpkg), `addon-entry.py` (the official add-ons' entries), `make-name-lists.py` (name lists from Faker), `build-ffmpeg.sh` and `ffmpeg-patches/` (FFmpeg), `gen-resources.py`, `update-icon-index.sh`, `release-handover.py`, `release-notes.py`, `download-page.py` |
| `packaging/android/` | the APK, its parts and checks: `android-ci.sh`, `android-tests.sh`, `android-system-test.sh`, `android-*.sh` for each part |
