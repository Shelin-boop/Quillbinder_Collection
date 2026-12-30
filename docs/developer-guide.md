# Developer Guide: Updates and Add-ons

This guide is for people who build {{APP}} or write extensions for it. It explains how add-ons work on Quillbinder for Android, how they are made and checked, and which tools in the source tree do the work. (This is the Android line's guide: since Android 0.109.0 its source holds Android alone; the Linux and Windows lines have guides of their own.) Writers do not need it: a new version is a new APK, and an add-on is installed with **Help > Add-ons and Updates > Add-on Manager > Install From File** (manual, section 17).

This copy belongs to program version {{VERSION}}, runtime `{{RUNTIME}}`. The source tree has the same text in `docs/developer-guide.md`; what each version brought is in `docs/CHANGES.md`.

---

## 1. The idea in short

{{APP}} for Android is one app, the APK: the program and the libraries it needs (The Qt Company's Qt for Android, the runtime `{{RUNTIME}}`). A new version of the program is a new APK, which Android installs over the one there and which keeps the settings and add-ons; there are no program updates as packages. Everything else comes as small **package files** ending in `.qbpkg`:

- an **add-on** (kind `addon`) is content (themes, templates, compile formats, dictionaries, layouts, script formats) and, if needed, plugins and libraries of its own, built for the tablets (`platform` `android-arm64`; `android-x86_64` for the emulated tablets of the checks);
- a **bundle** (kind `bundle`) packs several packages that are installed in one step.

A package of kind `core` (a program update of the Linux line) and a package for another system are refused with the reason. The program downloads packages only when the writer asks (the check for updates, **Install the Engine**, the model downloads); every package carries the SHA-256 sums of its files, and the project's packages are signed (manual, section 17).

---

## 2. The package file

A `.qbpkg` is a ZIP archive:

    manifest.json          what the package is
    payload/...            the files of the add-on
    packages/*.qbpkg       only in bundles: the packages inside

`manifest.json` (see `src/core/Addons.h`, struct `Manifest`):

| Key | Meaning |
|-----|---------|
| `format` | 1 |
| `id` | lower case, e.g. `themes-extra` (`core` is the id of the Linux line's program updates, which this line refuses) |
| `name`, `version`, `description`, `author` | shown in the install window and the Add-on Manager; versions are `1.2` or `1.2.3` |
| `kind` | `addon` or `bundle` (`core`: refused) |
| `whatsNew` | list of lines, shown before installing |
| `details` | optional (0.94.0): list of technical lines (libraries, engines, the runtime), shown under **Details** (folded) in the install window; `description` is for writers |
| `minApp` | add-on: the lowest program version that can use it |
| `platform` | add-on with libraries: the system they were built for (`android-arm64`, `android-x86_64`) |
| `runtime` | add-on with libraries: the runtime (Qt for Android of the APK) it was built for |
| `files` | `path` (relative to `payload/`), `sha256`, `size`, `executable` |
| `packages` | bundle: the file names inside `packages/` |

---

## 3. What happens when a package is installed

`addons::install()` in `src/core/Addons.cpp` does this (**Help > Add-ons and Updates > Add-on Manager > Install From File**; on the tablet the file window opens in the Download folder):

1. **Inspect.** The manifest is read; every file of `payload/` must be listed, with the right size and SHA-256 sum. A cut-off or changed package is refused, and so is a signature that does not match.
2. **Fit.** An add-on with a `minApp` above the running version is refused. An add-on with libraries must name the tablet's `platform` and the APK's `runtime` (`APP_RUNTIME` in `CMakeLists.txt`, now `{{RUNTIME}}`); a package of kind `core` or for another system is refused with the reason.
3. **Unpack** into a temporary folder `<data>/addons/.new-<id>` (`<data>` is the program's data folder, in the app's own folder: `qb::dataDir()` in `src/core/Paths.h`). Android loads the libraries an app carries only from its private folder.
4. **Move into place:** `<data>/addons/<id>/`. A bundle installs its packages together: when one of them cannot be installed, none is.
5. **Start again** when the add-on brings plugins: the program offers it; the open project is saved and reopened.

---

## 4. A new version of the program

There is no loader and no list of program versions on the tablet: the APK holds the one program version, and **Help > Add-ons and Updates > Add-on Manager** shows no program versions (`src/ui/AddonDialogs.cpp`). The check for updates (`src/ui/UpdateChecker.*`) reads the project's signed update file; for a new version of the app it opens the download of the APK in the browser, and Android installs it over the app that is there. The built-in parts of a new version (the former official add-ons, manual section 17) are installed from the APK's own files at its first start.

---

## 5. Add-ons

Installed add-ons live in `<data>/addons/<id>/`. They can be switched off (they stay installed) or removed in the Add-on Manager. The program looks for content in folders of a fixed name inside every enabled add-on (`addons::contentDirs(kind)`):

| Folder | Content | Used by |
|--------|---------|---------|
| `themes/*.json` | color themes | View > Themes |
| `layouts/*.json` | window layouts | View > Layout |
| `scripts/*.json` | script formats | Format > Scriptwriting |
| `templates/*.zip` | project templates | New Project |
| `compile-formats/*.json` | compile formats | Compile |
| `dictionaries/*.aff, *.dic` | spelling dictionaries | Options > Editing |
| `plugins/*.so, *.json` | plugins (below) | at program start |

An add-on folder in the source tree (`addons/<id>/`) holds `manifest.json` and `payload/`. Extras:

- `outline.json` or `outlines/*.json`: project templates written as outlines, made into template files like the welcome project of the program (`src/core/OutlineProject.*`);
- `plugins.txt`: the plugin libraries of a writing tool or importer; on Android these are libraries inside the APK (their data in its assets), so they have no packages of their own.

On Android the add-ons without libraries (themes, compile formats, templates) are one file for every system; the parts and add-ons with libraries are made by Android scripts of their own (`packaging/android/android-speech.sh`, `android-media.sh`, `android-engines.sh`, `android-translator.sh`; the test packages of the checks: `packaging/android/android-addons.sh`).

---

## 6. Plugins

Plugins are Qt plugins (`QPluginLoader`) found in `plugins/` folders: of the APK, of every enabled add-on, of `<data>/plugins` (**Help > Troubleshooting and Development > Open Plugin Folder**) and of `QB_PLUGIN_PATH` (colon-separated, for developers; since 0.64.1 only in builds with the tests, `-DQB_TEST_SWITCHES=ON`). They talk to the program only through **interface headers of pure virtual classes**; nothing is linked against the program. A plugin built for another interface version is not loaded.

| Interface | Header | IID | Examples |
|-----------|--------|-----|----------|
| compile output | `src/compile/ExporterApi.h` | `org.quillbinder.ExporterInterface/1.5` | Markdown exporter (part of the app) |
| writing tools | `src/tools/ToolApi.h` | `org.quillbinder.ToolInterface/1.0`, since 0.61 also `org.quillbinder.ToolExtension/1.1` | Name Generator, Scratch Pad, Text Statistics; Speech Transcription (1.1) |
| importers | `src/import/ImporterApi.h` | `org.quillbinder.ImporterInterface/1.0` | Word 97–2003, Web Page |
| audio and video | `src/media/MediaApi.h` | `org.quillbinder.MediaEngine/1.0` | Media Playback |

Command plugins (`plugins/command/*.json`) run another program (LibreOffice, Pandoc) for a compile output; they need no code, but a tablet runs no program outside the app, so the formats they make are not offered there.

Plugins are loaded once at program start, so an add-on with plugins needs a restart after it is installed.

Compile output 1.4 (0.62): `Manuscript::tables` holds the tables of the text (rows, columns, column shares, lines,
padding, header rows, width, alignment, the place beside the text, and each cell once with its spans and background);
the paragraphs of a table cell carry `table` and `cell` and follow each other cell by cell. A picture with its caption:
the picture's paragraph has `figure` (1 left and 2 right with the text flowing around it, 3 centered), the caption's
paragraphs after it `figureCaption`. `Run::imageDescription` is the alt text of a picture. An exporter that knows none
of this still gets every paragraph in order. The IID changed, so exporters built for 1.3 must be rebuilt.

Writing tools 1.1 (0.61): a tool may also implement `ToolExtension` (list both interfaces in `Q_INTERFACES`, keep the
IID of `Q_PLUGIN_METADATA` at 1.0) for tabs in the inspector, a button with a menu on the main toolbar and a section of
its own in File > Options, and call the three newer `ToolHost` functions when `apiVersion()` is 110 or more. The 1.0
parts never change, so tools built for 1.0 keep working and a 1.1 tool still loads in an older program (without the
1.1 parts). A function that needs more of the program than the interface offers is the only reason for a new version
of the app; everything else of such a tool comes with an update of its add-on.

**The license of your add-on (not legal advice).** Quillbinder is under the GNU General Public License, version 3 or later
(GPL-3.0-or-later) since 0.100.0. The Free Software Foundation's view is that a plug-in that is loaded into a
program's own process can form one work with that program. An author of an add-on that contains program code
(a plug-in or a library the program loads) should therefore choose a GPL-compatible license, for example
GPL-3.0-or-later, LGPL, MIT, BSD-2-Clause or Apache-2.0; an add-on that holds only data (themes, templates,
dictionaries, models) is a different case, and its license is the author's choice. The project does not check
this, and a license is not a reason by itself to refuse an add-on, but the add-on's license is shown and must be
stated (an SPDX name) in the application for the official list.

---

## 7. The rules for an add-on with program code

- Build with the Android NDK and The Qt Company's Qt for Android of the APK's runtime (`APP_RUNTIME`, `QB_QT_VERSION` in `CMakeLists.txt`), for arm64 (`android-arm64`; `android-x86_64` only for the emulated tablets of the checks). The package names its `platform` and the `runtime`, and needs at least the first version of that runtime (`APP_RUNTIME_SINCE`); `tools/make-package.py addon --platform ... --runtime ...` writes them.
- Its libraries may need only Android's own, the C++ library and Qt's: the app loads nothing else. They keep to 16 KB memory pages (Android 15 and later may use them).
- An add-on brings every other library it needs (see `addons/media-playback` and the engines).
- `tools/addon-entry.py check-package` checks all of this for an official add-on (`official-addons/README.md`).
- Projects must stay readable by older versions where possible; a project that needs a newer version names it in the attribute `needs` of the project file, and older versions ask before opening it (from 0.10 on).

---

## 8. Tools in the source tree

**Where is what** (Android 0.109.0: this source holds the Android line alone; Linux and Windows are code bases of their own since 2026-12-17):

| Folder | What is in it |
|--------|---------------|
| `src/` | the program: `core` (projects, saving, backups, packages), `text` (formatting, Markdown and RTF), `ui` (the windows), `compile`, `import`, `tools` (the interface of the writing tools), `android` (the tablet's own parts) |
| `plugins/`, `addons/` | the writing tools, importers and media playback as plugins, and the add-on packages made of them |
| `resources/`, `translations/` | icons, templates, the welcome project, the license list of what the APK ships (`resources/licenses-android`); the German texts |
| `tests/` | the test programs (on emulated tablets: `packaging/android/android-tests.sh`; the system test in `tests/crashsafe/`) and the Python checks of the repository's tools (`python3 -I tests/<name>_tests.py`) |
| `packaging/android/` | building and checking the APK and the Android packages |
| `tools/` | shared tools: packages, official add-ons, release text, download page, release handover, security watch |
| `docs/` | the user manual, the quick start guide, this guide, the list of changes, the developer notes (`docs/dev-notes/`) |

Work branches are named `android/...`; the workflows start only by hand: `.github/workflows/android.yml` (the APK and its start on an emulated tablet), `android-system-test.yml` (the suites, or the system test, on emulated tablets), `release-android.yml` (the release), `addon-release-android.yml` (an official add-on).

| Tool | What it does |
|------|--------------|
| `packaging/android/android-ci.sh` | builds the APK (run by `android.yml`) |
| `packaging/android/android-tests.sh` | the suites on an emulated tablet (`android-system-test.yml`, kind suites) |
| `packaging/android/android-system-test.sh` | the system test on emulated tablets |
| `tools/make-package.py addon / bundle / sign / certify / verify` | writes `.qbpkg` files with the manifest and the SHA-256 sums, signs them and checks signatures |
| `tools/addon-entry.py` | the pinned entries of the official add-ons (`official-addons/*.json`) for the workflow of an official add-on |
| `packaging/android/collect-licenses-android.py` | the license list of what the APK ships (`resources/licenses-android`, Help > Third-Party Licenses) |
| `tools/release-notes.py`, `tools/download-page.py` | the text of a release and the download page (GitHub Pages) |
| `tools/release-handover.py` | the entries in `handover/` (`--check-entries`) and the release handover made of them |
| `tools/make-item-icons.py` | draws the document icons of Documents > Change Icon (0.17) |
| `tools/gen-resources.py`, `tools/update-icon-index.sh` | the resource list after adding icons or documents |

---

## 9. Delivering a version

1. Raise `APP_VERSION_ANDROID` in `CMakeLists.txt` (its word in `APP_VERSION_LABEL_ANDROID`); write what is new in `docs/CHANGES.md`; bring `docs/manual.md` up to date; add one entry file in `handover/` for every change.
2. Every change gets checks under `tests/`; every suite ends with "0 failure(s)"; look at the screenshots of what changed.
3. Commit on a branch `android/...` and push it. The APK is built and started on an emulated tablet by `android.yml`, the suites and the system test run on emulated tablets in `android-system-test.yml`; both start only by hand.
4. A release: `release-android.yml` publishes the APK of the tested commit, signed, with its signed list of checksums (`SHA256SUMS-android.txt`), the update file the program's check for updates reads, and the list of third-party sources. `android/main` gets a merge only on the project owner's word.

---

## 10. Reading a crash or freeze report

The program writes a report into the folder `CrashReports` of its data folder when it ends with a fatal signal (`crash-<unix time>-<pid>.txt`) or when its main thread does not answer for 30 s (`freeze-...`); on the tablet since 0.100.0. The writer copies it from **Help > Troubleshooting and Development > Crash Reports**. The code is `src/core/CrashGuard.*` (signal handlers, watchdog, session markers) and `src/ui/CrashDialogs.*` (snapshot, dialogs, recorder of recent actions).

A report has these parts: the header (signal, version, process, time), **Program and system** (the text of Help > Troubleshooting and Development > System Information, prepared before the crash, with "Things to look at" first), **Process** (memory, threads), **Recent actions** (commands, shortcuts, buttons, windows, keys; typing is only counted), **Recent warnings** (Qt messages), the **Backtrace** (crash) or **Where the main thread is** (freeze), and **Program files in memory**.

The offsets of a backtrace refer to the library named in its line (the program is the library of the APK, `libquillbinder_arm64-v8a.so`); **Program files in memory** shows where each library was loaded from.

---

## 11. The objects of a project (0.20)

The Objects sheet (manual, section 7) keeps its data in the project folder, beside the project file, never in it: versions before 0.20 read and write the project file as before and leave the folder `objects/` alone. The code is `src/core/Objects.*` (model, templates, storage; `Project::objects()` loads it on first use) and `src/ui/ObjectsUi.*` (inspector tab, window, form, templates dialog).

    objects/schema.json             {"format": 1, "categories": [...], "folders": [...]}
    objects/<category id>/<id>.json one object
    objects/images/                 pictures of objects (<object>-<field>-<random>.png / .jpg)

A category is `{"id", "name", "color": "#rrggbb", "fields": [...]}`; a field is `{"id", "label", "type", "unit"?, "choices"?, "targets"?}` with the types `text`, `longtext`, `number`, `choice`, `yesno`, `date`, `picture`, `objects` (links to objects; `targets` = the category ids it may link to, empty = all) and `documents` (links to binder items). The standard categories have the ids `characters`, `locations`, `environments`, `pois`, `weather`; categories and fields made by the writer get random ids (`cat-...`, `f-...`), so renaming never touches the objects.

An object is `{"format": 1, "id", "category", "name", "folder"?, "color"?, "created", "modified", "fields": {<field id>: value}}`: a string for text, long text (Markdown), number, choice and date, `true` for yes, a list of ids for links, the file name in `objects/images` for a picture. Values of fields that the template no longer has stay in the file. Links inside long texts are Markdown links to `qbobj://<id>` (document links: `qb://<id>`, as in the texts of documents); a text of a document links to an object the same way. Since 0.21.1 a long text can hold text colors, highlights and underlines: such pieces (and pieces with more than one of bold, italic and strikethrough) are written as HTML spans inside the Markdown, for example `<span style="font-weight:700; color:#d62728;">north</span>`, with characters that Markdown or HTML would read as markup written as character references; Qt's Markdown reader shows them (also in 0.20 and 0.21).

Nothing is written until the first object is made or a template is changed. Files are written with `QSaveFile` (a temporary file, then renamed). A file that cannot be read is reported when the project opens and never overwritten; an object of a category that the templates do not have gets a category of that id; a damaged `schema.json` is renamed to `schema.json.damaged-<time>` before a new one is written. The templates for new projects (**Use for New Projects**) are in `object-templates.json` in the program's data folder (same layout, without folders).

---

## 12. Working with Claude Code

The repository holds a `CLAUDE.md` with the rules above and the user's preferences (a short index; the notes per topic are in `docs/dev-notes/`), so that a Claude Code session (or a person) can take over: change the source on a branch `android/...`, run the Python checks, and let the workflows build the APK and run the suites on emulated tablets, as described in section 9.

---

## 13. Plugins, packages, and the project folder (moved here from the user manual)

This part is for the technically minded: it was section 20 of the user manual until 0.94.0.

### Media engines

Audio and video are played by a plugin of the add-on *Media Playback* that implements `src/media/MediaApi.h` of the source (Qt Multimedia 6.12 with a decoding-only FFmpeg 9.1, see `addons/media-playback` and `tools/build-ffmpeg.sh`). On the tablet it is a part of the app (installed from the APK's own files at the first start), and the FFmpeg inside the app plays the free formats, while the tablet's own decoders play H.264, H.265, AAC and the like (manual, section 1, *On Android tablets*). **File > Options > Extras > Add-ons and Plugins** lists the engine.

### Adding compile formats

**Help > Troubleshooting and Development > Open Plugin Folder** opens the folder *plugins* in the program's data folder. Two kinds of plugins go there (or into the `plugins` folder of an add-on package):

- **Command plugins**: a small `.json` file that tells {{APP}} to run a converter program (such as LibreOffice or Pandoc) on the Word file it has just written; a tablet runs no program outside the app, so these do nothing there. Copy one of the bundled examples and change the program and arguments. The keys are `id`, `name`, `extension`, `input` (`docx` or `md`), `program` or `programs`, `arguments` (with `{input}`, `{inputbase}`, `{outdir}`, `{output}`, `{tmpdir}`, `{title}`, `{author}`), `output`, and `timeout`.
- **Qt plugins**: a shared library (`.so`) built for the tablet against the APK's Qt for Android (section 7) that implements the `ExporterInterface` from the header *ExporterApi.h* in the source code. It receives the compiled manuscript as a simple model of paragraphs, formatted runs, footnotes, and comments. The Markdown exporter in the source code is a complete example. Version 0.3 extended the model with fonts and paragraph formatting (interface 1.1); a plugin built for an earlier version is not loaded until it is built again.

Restart {{APP}} after adding a plugin.

### Package files (.qbpkg)

A package is a ZIP file with a `manifest.json` (id, name, version, kind, description, what's new, required versions, and a list of files with SHA-256 checksums) and a `payload` folder. In an add-on, the payload uses these folders: `themes` (color themes as JSON), `layouts` (window layouts as JSON), `scripts` (script formats as JSON), `templates` (project templates as ZIP), `compile-formats` (JSON), `plugins` (command plugins and Qt plugins), and `dictionaries` (Hunspell files). The source code contains the tool *tools/make-package.py*, which writes the manifest and builds the file, and example add-ons in the *addons* folder.

Installed add-ons are stored in *addons* in the program's data folder.

### Theme files

A theme is a small JSON file: in an add-on as *themes/name.json*, your own themes in *themes* in the program's data folder, exported themes with the ending *.qbtheme*.

```
{ "name": "Northern Night",
  "colors": { "window": "#2b303b", "text": "#e3e7ee", "highlight": "#5e81ac", "cardPaper": "#434c5e" },
  "fonts":  { "binder": { "family": "Noto Sans", "size": 10.5, "bold": false, "italic": false } } }
```

Only `window` and `text` are required; every other color is derived when it is missing. The color names, in the order of the options: `window`, `windowText`, `base`, `inspectorFields` (Inspector Background), `alternateBase`, `text`, `button`, `buttonText`, `highlight`, `highlightedText`, `link`, `toolTipBase`, `toolTipText`, `mid`, `dark`, `light`, `disabledText`, `targetSession`, `targetDraft`, `targetReached`; `binderBackground`, `binderText`; `editorPaper`, `editorText`, `editorMargin`, `editorLink`, `searchHit`, `spellingError`, `headerBar`, `headerBarText`, `headerBarActive`, `headerBarLocked`; `corkboardBackground`, `cardPaper`, `cardTitle`, `cardText`, `cardTitleLine`, `cardLines`, `statusStamp`; `outlinerBackground`, `outlinerAlternate`, `outlinerText`; `inspectorBackground`, `inspectorText`, `synopsisPaper`, `synopsisText`, `notesPaper`, `notesText`; `compositionBackground`, `compositionPaper`, `compositionText`. Font names: `interface`, `binder`, `headerTitle`, `combinedTitle` (written `scriveningsTitle` before 0.40; still read), `cardTitle`, `cardText`, `outliner`, `synopsis`; in a font, leave out what should stay as it is. `"followDesktop": true` takes the window colors from the desktop. Theme files written for versions before 0.5 work unchanged, and versions before 0.5 read the window colors of newer files and ignore the rest.

### Layout and shortcut files

A layout is a JSON file: in an add-on as *layouts/name.json*, your own layouts in *layouts* in the program's data folder, exported layouts with the ending *.qblayout*.

```
{ "format": "qblayout", "version": 1, "name": "Research Desk",
  "state": { "binder": true, "inspector": false, "toolbar": true, "formatBar": true,
             "binderShare": 0.17, "split": "vertical", "splitShare": 0.42,
             "panes": [ { "view": "outliner", "affectsOther": true }, { "view": "text" } ],
             "binderAffects": "first", "active": 1 } }
```

`split` is `none`, `horizontal` (one editor above the other), or `vertical` (side by side). `view` is `text`, `corkboard`, `outliner`, or `keep`; a corkboard can add `"cork": "grid"`, `"freeform"`, or `"labels"`. `binderShare`, `inspectorShare`, and `splitShare` are shares of the width (or height), so a layout fits small and large screens. `binderAffects` is `current`, `first`, `second`, or `other`. Optional: `collections`, `ruler`, `inspectorTab` (0 to 4), and `"window": { "width": 1400, "height": 900, "maximized": false }`.

A shortcut file (*.qbkeys*) lists only the changes: `{ "format": "qbkeys", "version": 1, "shortcuts": { "merge": "Ctrl+Alt+M", "split": "" } }`. The names are those of the commands in the program (an empty text means "no shortcut"); styles are written as `style:Name`, layouts as `layout:id`. The contents of the toolbars and your shortcuts are stored with the other options of the program, in the app's own folder.

### Script format files

A script format is a JSON file: in an add-on as *scripts/name.json*, your own formats in *scripts* in the program's data folder, saved formats with the ending *.qbscript*. The quickest way to make one is **Format > Scriptwriting > Script Settings… > Manage > Save to File…**.

```
{ "name": "Radio Play", "description": "...", "font": "", "size": 12, "unit": "in", "first": "Scene Heading",
  "elements": [
    { "name": "Character", "role": "character", "key": "C", "caps": true, "align": "left",
      "left": 55.9, "right": 0, "firstLine": 0, "linesBefore": 1, "lineSpacing": 1, "keepWithNext": true,
      "enter": "Dialogue", "tabEmpty": "Transition", "tabEnd": "Parenthetical", "completeFromScript": true },
    { "name": "Parenthetical", "role": "parenthetical", "key": "P", "left": 40.6, "right": 50.8,
      "linesBefore": 0, "prefix": "(", "suffix": ")", "enter": "Dialogue", "tabEmpty": "Dialogue" } ] }
```

Lengths are millimeters from the text margins (`unit` only says what the settings window shows). `role` is `scene`, `action`, `character`, `parenthetical`, `dialogue`, `transition`, `shot`, `lyrics`, `centered`, or `section`. `enter`, `tabEmpty`, and `tabEnd` name the element that follows; `tabInserts` is a text that Tab types instead. `completions` are offered at the start of the paragraph, `tabCompletions` after the text typed by Tab; with `completeFromScript` the texts of the same element elsewhere in the document are offered too. Also possible: `bold`, `italic`, `underline`, `color`. The name of an element may not contain `:` or `>`.

### Inside a project folder

```
MyNovel{{SUFFIX}}/
  MyNovel{{FILE}}          the binder and all settings (XML)
  content/<ID>/text.md     the text of a document (or text.rtf)
  content/<ID>/notes.md    its notes
  content/<ID>/images/     pictures used in the text
  content/<ID>/file.pdf    an imported file (pictures, PDFs …)
  content/<ID>/mindmap.scap  the mind map of a document or folder
  icons/                   the project's own icons
  objects/schema.json      categories, templates, colors, and folders of the objects
  objects/<category>/<ID>.json  one object (a character, a location ...)
  objects/images/          pictures of objects
  snapshots/<ID>/          snapshots of a document
  settings/                window layout and other preferences
  settings/spare-copy{{FILE}}  the project file as it was when the project was last opened
  settings/spare-copy-2{{FILE}}, spare-copy-3{{FILE}}  the project file as it was at the two openings before (0.81)
  settings/look.json       the project's look: theme, colors, fonts, column width, border (0.40.2)
  settings/options.ini     the project's own options (File > Options, "This project"; 0.62)
  settings/settings-before-loading-<date>.qbsettings  the settings before Load Project Settings
```

A project in Scrivener format has a working copy of this kind in a folder of its own under *ScrivenerProjects* in the program's data folder; its *settings/scrivener-sync.json* records what was written into the *.scriv* the last time. Deleting the working copy is safe: the next opening asks the first-time question again and reads the *.scriv* anew (what only {{APP}} knew, such as styles and compile settings, is then lost).

---

## 14. Environment variables

{{APP}} reads a few environment variables at its start. You never need them (a writer cannot set them for an app on a tablet; developers start the app with them on the emulated tablets of the checks); they are listed so that nothing changes its behavior without being written down (0.81). Since 0.81 the switches that only the test suites use (for example to answer every warning window by itself, or to make two "computers" on one machine) are not part of the released program at all.

- `QB_LANGUAGE=de` or `en`: the language of the interface for this start (instead of the one chosen in **File > Options**).
- `QB_KEEP_FONT_FAMILIES=1`: font families with several designs (such as Sitka) are left as the system lists them.
- `QB_NO_UPDATE_CHECK=1`: the check for updates does not run by itself, whatever its switch says (manual, section 17).
- `QB_NO_UPDATES=1`, `QB_ALLOW_UNSIGNED_CORE=1`: switches of the loader of installed program updates (`src/core/Launcher.*`, the Linux line's way of updating); the app has no program updates, so they change nothing on a tablet.
- `QB_TIMING=1`, `QB_DEBUG_ENV=1`, `QB_DEBUG_LINK=1`, `QB_DEBUG_SHORTCUTS=1`, `QB_ZOOM_DEBUG=1`, `QB_MIRROR_DEBUG=1`, `QB_SPEECH_DEBUG=1`: messages for finding a fault, on the error output.
- Set by the program itself for its own parts (never set them by hand): `QB_MEDIA_DIR`, `QB_MEDIA_EXTRA_DIR`, `QB_MEDIA_FFMPEG_SET`, `QB_SPEECH_DIR`, `QB_SPEECH_GGML_DIR`, `QB_TOOL_DATA`.

---

## 15. Why some choices look like faults

The reasons behind some deliberate choices that can look like faults (a lock that warns and does not block, a drive that cannot confirm a write, projects that are not encrypted) are written down in [design-decisions.md](https://github.com/Shelin-boop/Quillbinder_Collection/blob/main/docs/design-decisions.md).
