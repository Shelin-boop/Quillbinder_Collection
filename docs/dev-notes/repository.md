# The repository: build, tests, delivery, publishing, layout

Moved out of `CLAUDE.md` unchanged on 2026-12-05 (S0 of the 1.0 process), so that `CLAUDE.md` stays one page; only the
names of the project's working documents were brought up to date. Search with grep and read only the section a job
needs. Where the project's rules card (`claude/quillbinder-rules-card.md`) says otherwise, it wins.

## The names of a release's files (0.116.0, 2027-01-01)

- `Quillbinder-<version>-<system>[-<what it is>].<extension>` on every system, without a label. `tools/file_names.py` says what a file is by its name (`kind()`), under these names and under those of the releases up to
  0.115; the download page, the release text, the update file, and the handover ask it, so no tool looks for "-full-" or "-setup.exe" any more. Suite `v0116u` runs the lines of the scripts and of `release.yml` that
  make, pick, or check a file. The AppImage of `build-appimage.sh` (the program alone) is a step to the release and keeps its name with the label; that is how the workflow tells the two apart.
- **The update file gives the Windows setup program a name of the old kind** (`name_for_old_programs()`), with the address of the new file: Windows 0.108 to 0.115 takes a setup program only when its *name* begins with `Quillbinder-<version>-full-` and
  ends with `-windows-x64-setup.exe`; otherwise it says that there is no update. It uses the name only for a file in a temporary folder. Linux and Android take every name. Keep it until nobody has a Windows version before 0.116 any more.
- The placeholder `{{APP}}` of `docs/CHANGES.md` is filled in by `release-notes.py` and `update-feed.py`.

## 0.109.0 (the audit of 2026-12-18): releases, CI output, fuzzing

- **No untested releases** (item 403): `untested-release.yml` and `publish-release.yml` are gone, and `release.yml` has no
  `untested` input; its system test gate cannot be skipped. The download page takes published releases only (no
  pre-release). **The release's job `build` restores no cache** (item 400): everything whose files are signed is built from
  its pinned sources in every release; the caches are still written on main for the job `tests` and the test builds.
- **CI output on branches** (item 386): `system-test.yml` and `wan-peer.yml` write their raw output to `ci/linux-st` and
  `ci/wan-peer` with `tools/ci-branch.sh` (reset, notes, put, remove, get, show), not to pre-releases among the downloads.
  Read a run with `git fetch --depth 1 origin ci/linux-st && git show FETCH_HEAD:NOTES`; `release.yml` reads its gate there
  (since 2026-12-23 the records `FULL` and `RERUNS` of `ci/linux-st` and `ci/linux-suites`: a complete run only when the software
  changed, a corrected test runs alone; `test-suites.md`, first section).
  Each job that writes has `contents: write` of its own; the workflows are read-only otherwise (item 398).
- **Fuzzing** (item 389): `fuzz.yml` runs every libFuzzer harness of `tests/fuzz` (the HTML reader of the web importer
  included) once a week, 10 minutes each; findings are its artifact `fuzz-findings`. **Dependabot** (item 401,
  `.github/dependabot.yml`) proposes updates of the pinned actions in one weekly pull request.
- **GitHub settings that only the owner can make** (item 393): the environment `release` limited to `main` and tags `v*`, with
  the owner as required reviewer, and the keys only as that environment's secrets (U4 of the to-do list).

## RELEASE_HANDOVER.md and handover/ (0.108.0, item 367)

- Every release, untested ones too, carries RELEASE_HANDOVER.md beside its files (not in the signed checksum list):
  `tools/release-handover.py` (Python's standard library, git, gh) in the job `handover` of `release.yml`,
  `untested-release.yml` and `publish-release.yml`, after the release is out. The same job commits the file to the root of
  `main` and takes the entry files it used out of `handover/` (`tools/handover-commit.sh`, with the workflow's own token
  and `[skip ci]`, so the commit starts no workflow); a failure there leaves the release and shows in the run.
- The range: the newest earlier release on the Releases page with a Linux AppImage and another source commit (so the
  tested release of an untested release's files, same commit, has the same range, now with the suite results of the
  run behind `linux/full`). The layout and its headings are fixed (`HEADINGS` in the script).
- Entries: one file per change in `handover/`, format in `handover/README.md`. An entry is verified only when it names
  suites and all of them passed in the release's own run. Kinds (2026-12-22): added, changed, fixed and removed go under
  1 Functionality; defect only for a defect the version still has (state unfinished, else `parse_entry` refuses it) and goes
  under "Known defects" (the handovers of 0.109.0 rc10 and 0.109.2 rc10 had listed fixes there). Changed program files that no entry covers are listed as
  coverage gaps and under "Changes without description" with their commits; files only the Windows or Android programs
  used are left out (`other_system()`).
- Dependencies: the pin files and patterns of `tools/security-watch.json` and every `Cargo.lock`, at both commits.
- The suite `handover` (`tests/release_handover_tests.py`) runs the script on a history it makes, checks the entry files
  of the repository and the three workflows. A work branch starts from `main` after the last release's handover commit,
  or merges it, so that its source tree is the one the release gate compares.

## Hard rules

- **One line** (since 0.60.0 alpha, 2026-10-31): there is one source and one version number for everyone.
  Audio and video for everyone: the add-on "Media Playback" (free formats), the add-on "Extra
  Video and Audio Formats" (formats licensed under patents), and the package `media-all-formats.qbpkg` that installs
  both in one step (built by `packaging/linux/build-addons.sh`).
- **Runtime**: the AppImages since 0.93.0 have the runtime id `u2404-qt6.12-r2` (Qt 6.12.1; 0.80.0 to 0.92.x: `-r1`, Qt 6.12.0) (`APP_RUNTIME`, `QB_QT_VERSION`,
  `APP_RUNTIME_SINCE`, `APP_RUNTIME_DATE` in CMakeLists.txt; a new AppImage with other libraries needs a new id).
  The AppImages 0.2.0 to 0.70.0 had `u2404-qt6.4-r1` (Ubuntu's Qt 6.4.2). Program updates (.qbpkg) run on the
  AppImage's libraries: build on Ubuntu 24.04 with Qt 6.12.1 of `tools/get-qt.sh` (`/opt/qt/6.12.1/gcc_64`; CMake
  refuses another Qt version on Linux) and add **no new library dependencies**. Something that needs a library goes
  into an add-on (`addons/`, see the Media Playback add-on with its own FFmpeg). Add-ons with Linux libraries name
  the runtime in their manifest (`tools/make-package.py` adds it, and `minApp` = `APP_RUNTIME_SINCE`); the program
  refuses to install or load one of another runtime (`addons::fitsRuntime`).
- **Version**: `APP_VERSION` in CMakeLists.txt (numbers only: it is compared by the loader and
  the packages; a word such as "alpha" goes into `APP_VERSION_LABEL`, which is only shown; the writer, 2026-12-22: no rc
  labels after Android 0.109.2 rc4, only "beta" and "stable", and 1.0.0 is stable; Linux says beta from 0.109.4 on);
  raise it for every delivery: a real new function raises the second number, fixes and tiny changes the third,
  which each system (Linux, Windows, Android) counts on its own; the details are in the project's rules card.
- **Checks**: every change gets checks in a test program under `tests/` (scripted UI
  runs with screenshots: see `tests/fixes_tests.cpp` for a small, current example).
  A reported problem gets a check that fails without the fix. Which suites run is set by the
  project's rules card (since S0: every push runs the full suites of all three systems on GitHub; before: the changed parts, their neighbors and a random 10 % sample, X11 only;
  the full suite only when the user asks; since 2026-12-23 everything only when the software changed, a corrected test alone:
  `test-suites.md`, first section); every suite that runs must end with "0 failure(s)".
- **Menus**: every menu command must work and be enabled only when it can act; the
  menu audit in `tests/m13_tests.cpp` walks all of them.
- Look at screenshots of what you changed (the tests save them); several bugs were
  found only that way.
- Keep `docs/manual.md` and `docs/CHANGES.md` in step with every change.

## Build

    tools/cloud-setup.sh                  # once on a fresh Ubuntu 24.04 (as root); fetches Qt 6.12.1 (tools/get-qt.sh)
    tools/get-ccache.sh                   # the compiled files of main (0.91.2); before the first configure
    tools/get-ffmpeg.sh; tools/get-whisper.sh   # ready-made packs, seconds (only when the media or speech suites run)
    cmake -S . -B build -G Ninja -DQB_TEST_SWITCHES=ON   # the switches the suites need (off by default since 0.70.0)
    cmake --build build -j"$(nproc)"

## Tests

    QB_SUITES="v040 m13" QB_SAMPLE=10 tools/run-all-tests.sh build/test-results-x11 x11   # the default run
    tools/run-all-tests.sh build/test-results-x11 x11       # the full suite, only when the user asks
    xvfb-run -a build/tests/qb_fixes_tests /tmp/shots       # one suite by hand

- Which suites a job runs is set by the project's rules card (`claude/quillbinder-rules-card.md`). `QB_SUITES` names suites
  as the runner prints them (`qb_tests`, `ui`, `m6` ... `m14`, `fixes`, `v017` ...); `QB_SAMPLE=10` adds whole suites
  drawn at random until about 10 % of the checks are covered and prints the seed (`QB_SEED=<n>` repeats it). A full
  X11 run writes `tests/check-counts.txt` anew: commit it. Read the runner's one line per suite and the FAIL lines,
  not whole logs.
- What each suite checks, its switches and its needs (FFmpeg, whisper.cpp, LibreOffice): `docs/dev-notes/test-suites.md`.
- The suites and scripted starts set `QB_NO_UPDATE_CHECK=1` (0.92.0): a program they start never looks for updates.
- Offscreen runs have no window manager: a widget has focus only after `activateWindow()`; modal dialogs are answered
  with `QTimer` + `activeModalWidget()`.
- Never run `pkill -f` / `pgrep -f` with a pattern that also appears in your own command line: it kills the shell
  that runs it.

## Delivery

1. Raise `APP_VERSION`, update `docs/manual.md` and `docs/CHANGES.md`.
2. Tests as the working rules say (see Tests above).
3. Update package: `packaging/linux/build-update.sh "What is new, line 1" "line 2"`
   gives `dist/quillbinder-<version>-update.qbpkg` (separate build dir `build-update`).
4. End-to-end with the real AppImage: `packaging/linux/e2e-appimage.sh <AppImage> <update.qbpkg>` (it also checks the first
   start with the welcome project and prints its first document; `-` instead of the package checks a new AppImage
   alone; give the work dir a short path: the instance socket's path may have at most 107 bytes). Only the current
   base AppImage, the update and the way back; older AppImages (`packaging/linux/e2e-old-version.sh`) only when asked.
   Add-ons are packed with `packaging/linux/build-addons.sh`; an update and add-ons go to the user as one bundle
   (`tools/make-package.py bundle`).
   The base AppImage is the last published one: download only that file (its place, name and SHA-256 are on
   the project's board, `claude/quillbinder-board.md`).
5. Commit on a branch and open a pull request. The user installs an update with **File > Install Update or Add-on**.
   A session cannot create releases: files that have to be kept between sessions go on the branch `assets` with
   `tools/put-asset.sh <files>` (it fetches only the newest commit and file list with `--filter=blob:none`, adds the
   files and pushes one commit), and a test build for the writer goes on a test release (push the branch
   `test-release`, see "Downloads and the repository's layout").
6. A release, only when the user says so: merge the version's pull request. A version on `main` that has no release
   yet starts `.github/workflows/release.yml`, which builds, tests and publishes everything and creates the tag
   `v<version>-<label>`; the session follows it through GitHub's API (runs, jobs and job logs; not the caches): see
   the project's pitfalls (`claude/quillbinder-pitfalls.md`, "Reference").

## Downloads and the repository's layout (2026-11-12, the writer's choices 1, 2, 4, 5, 6)

- **The sync server** (1.0, item 165): `packaging/server/install-relay.sh` and its README. The three release workflows
  make `Quillbinder-<version>-Linux-Sync-Server.tar.gz` (`tools/sync-server-archive.sh`: the script, the README, `LICENSE`;
  the version is the tag's number) in their job `sign-checksums` before the key is written, so it is in each release's
  checksum list; `tools/download-page.py` gives it a card below the three systems, from the newest release that has it.
  Tested by the suite `syncserver` and linux.yml's job `server` (`test-suites.md`).
- **Build scripts per system**: `packaging/linux/` (build-appimage, build-update, build-addons, build-full-appimage,
  e2e-appimage, e2e-old-version, desktop/AppStream/MIME files, `licenses/` of the AppImage runtime),
  `packaging/windows/` (win-ci, win-addons, win-check, win-check-layout, win-tests, win-dictionaries,
  collect-licenses-windows.py), `packaging/android/` (android-ci, android-emulator, android-qt, android-hunspell, package files); shared tools stay in `tools/`. Moved scripts find the
  repository two folders up (`$(dirname "$0")/../..`). `packaging/README.md` and the developer guide (section 8) map it.
- **Release text** (`tools/release-notes.py`): the files as before, sorted by system under a short headline each
  (`## Linux`, `## Windows`, `## Android`, `## Add-ons for every system`, `## Checking the files`); add-ons are sorted by
  their manifest (`platform`, `runtime`, `.so` files, or the packages inside a bundle). `--test` leaves out the source
  and the news. The source note says GPL-3.0-or-later since 0.100.0 (Apache License 2.0 before; Zero-Clause BSD until 2026-11-12).
- **Download page** (`tools/download-page.py`, job `download-page` of `release.yml` after `publish`; GitHub Pages of
  this repository, https://shelin-boop.github.io/Quillbinder_Collection/): a button per system for the full version, the
  visitor's system first. Needs, once, Settings > Pages > Source "GitHub Actions" (the writer).
  The README's download part links it and is sorted by system too.
- **Test releases** (`tools/test-release.sh`, `.github/workflows/test-release.yml`): push the branch `test-release`
  with `test-release.txt` (`tag: test-...`, `title:`, `note:`, `assets: <file>`, `win-ci: <file> [> <new name>]`); the
  workflow copies the files into a pre-release with the sorted text, marked as a test build that is not published.
  This is where the writer downloads test builds; `assets` and `win-ci` are working storage. The pre-releases
  `win-ci`, `android-ci`, `android-st`, `qt-<version>-linux`, `deps-...` and `ccache-linux` are titled "not for
  downloading".
- **Branches**: work branches `linux/...`, `win/...`, `android/...`, `all/...`. The session cannot delete branches (the
  proxy refuses `git push --delete` and the API): the writer deletes merged ones on GitHub; the repository setting
  "Automatically delete head branches" does it at each merge.

## Where things are

- `src/core`: project, binder model, document store (Markdown or RTF files), snapshots,
  search, backups, package installer. `src/text`: formatting (`DirectFormat` = what
  was set by hand, `Styles`, `DisplayFormat`), Markdown and RTF reading/writing.
  `src/ui`: main window (split over `MainWindow*.cpp`), editor, inspector, dialogs.
  `src/compile`: compile, built-in PDF/EPUB/DOCX. `src/import`: file import, Scrivener,
  Compare and Transfer (`Compare.*` engine, `CompareFiles.*` Word/LibreOffice writers, `MiniXml.*`).
- `src/android`: Android's own code (the Android program only).
- `nas-server`: Quillbinder Server, the program for a NAS (0.111.0), with its Dockerfile, the compose files and the image's script; notes: `live-sync.md`.
- `.claude/agents/`: the helpers' role files (`qb-runner`, `qb-ci`, `qb-coder`, `qb-analyst`, `qb-expert`); a lead
  that cannot load them as agent types starts a general helper with the role's model and tells it to read its file.
- `addons/`: add-on packages (the parts in `packaging/builtin-addons.txt` are built in since 0.100.0; the full AppImage adds the extra formats, the engine packages and the transcription model); `packaging/`: AppImage, update and add-on build scripts per system;
  `tools/`: helper scripts; `resources/`: icons (`qbicons` themes), templates, manual.

## Developer notes by topic (`docs/dev-notes/`)

The notes each version added (how a part works, why, its pitfalls) are kept by topic, newest section first. Search
them with grep (`grep -n '<word>' docs/dev-notes/*.md`) and read only the section a job needs; this file stays a
short index (under about 20 KB), so that it costs little when it is loaded.

- `test-suites.md`: what each test suite checks, its switches and what it needs.
- `ui.md`: the marks of a binder row, the fixed mind map and the shown lock (0.92.0), toolbars and their places (0.91.x), theme buttons, menus filled on opening, undo names, the format bar,
  the look per project, fonts with several designs, zoom parts, objects.
- `saving-and-safety.md`: 0.92.0 (the content decides, the project ID in backup names, checked copies, failures that are told), backups and sync programs, the save journal, safe copies, signatures, the audits' fixes
  (0.64.1 to 0.81.1), the system test's fixes, settings per project, speed with large projects, crash reports.
- `scrivener-format.md`: reading and writing .scriv (styles, inline notes, web pages, keywords, metadata, collections,
  the rest of a project).
- `runtime-and-addons.md`: the check for updates and the translator add-on (0.92.0), Qt 6.12.1 and FFmpeg 9.1 (the runtime r2, 0.93.0), Qt PDF's own source, the official entries' folder and the generic font names (0.93.1), tool interface 1.1 and Speech Transcription,
  release files and third-party sources.
- `windows.md`: Windows 0.93.0 (Qt 6.12.1 through `win-qt.sh`, vcpkg pinned, FFmpeg 9.1 built by the project, the
  mind map reader without MSVC's optimizer), Windows 0.92.0 (the translator's build, the check for updates with the setup program's update run, the
  update file's Windows block, what a Windows job may add to shared files), the Windows port (W1 to W4c), what 0.90.4
  brought, the public Windows files, Windows 0.91.3 (its own release, `[build-only]` / `[suites: ...]` in a commit
  message, the Windows dependency packs, the run on main).
- `android.md`: the Android trial builds, the public APK, add-ons on Android.

## Publishing

- `README.md` starts with direct download links of the current version (`releases/download/v<version>-<label>/...`
  for the AppImage and `media-all-formats.qbpkg`): change them with every new version (`qb_v060_tests` checks them).
  Releases are full releases marked "Latest" (`tools/publish-release.sh`).
- **A version on `main` releases by itself**: `release.yml` runs on a push to `main` that changes `CMakeLists.txt` or
  the workflow, and publishes when that version has no release yet. Until a version is finished, its work stays on
  branches; a commit that must reach `main` without a release carries `[skip ci]`.
- **Full version** (0.60): `packaging/linux/build-full-appimage.sh [AppImage build dir] [add-on packages dir]` makes
  `<Name>-<version>-Linux.AppImage`: the AppImage extracted, every `addons/*` package that is no built-in part and no dictionary in
  `usr/share/quillbinder/full-addons/`, and a start script (`AppRun`) that runs `quillbinder --install` for each at the
  first start of that version (marker `~/.local/share/Quillbinder/full-addons-installed-<version>`), then the program.
  No program change; the release workflow builds and checks it, and builds a release again when it lacks one.
- **The update file** (0.92.0): `tools/update-feed.py` writes `updates-1.json` for the program's check for updates, the
  job `sign-checksums` signs it and `download-page` publishes it; every workflow that publishes the page carries it
  along (`tools/keep-update-feed.sh`); a security update is marked in `packaging/update-feed/security.json` in the
  commit that raises the version. The address is built into the program and must never change.
- **Translation Helper** (0.92.0 as Translation and Proofreading; 1.5 since 0.95.0) is a built-in part of the program since 0.100.0 (an add-on of the project's own, `addons/translation-proofreading`, a
  project of its own in `source/`, listed in `packaging/builtin-addons.txt`: the twelve parts travel inside the AppImages and the update, not as release files); its engine libraries come from `tools/get-translator-deps.sh`, its models are on
  the releases `models-1` to `models-4` (`models-4`: the eleven languages, built by `translator-data-4.yml`).
- **The security watch** (2026-11-21): `.github/workflows/security-watch.yml` checks the parts in
  `tools/security-watch.json` daily and opens an issue (label `security`) only for High or Critical findings; a
  new version of a part goes into that list in the same commit (suite `secwatch`). `docs/dev-notes/runtime-and-addons.md`.
- **Official add-ons** (0.91.3): `official-addons/<id>.json`, workflow `addon-release.yml`, `tools/addon-entry.py`;
  `docs/official-addons.md` (the way to the list, the add-on key) and `docs/dev-notes/saving-and-safety.md` ("Add-on keys").
- Every picture, sound, video, font and document file says where it comes from (a README, LICENSE or COPYING file in
  its folder or above), and every font has its license beside it. FFmpeg is built without GPL or non-free parts and is
  named with its LGPL in About and the media add-ons.
- Texts and pictures of Scrivener, Scapple and their manuals, templates and tutorials are never copied, not even as
  a list of fields or a layout taken from a screenshot; describe and design in words and choices of your own. The
  built-in character and place sheets were written anew in 0.60 for this reason.

## Welcome project, licenses, names (0.40)

- The welcome project is an outline (`resources/welcome/outline.json` with Markdown files in `docs/`), made into a
  project by `src/core/OutlineProject.*` (also used by `tools/qb-template.cpp`; the outline can carry a mind map per
  item and objects). `MainWindow::openWelcomeOnFirstStart` (called by `main.cpp` when no project file was given)
  opens it once (`AppSettings::welcomeShown`); **Help > Welcome Project** opens it again or makes a fresh copy.
  Keep its texts short; `tests/v040_tests.cpp` checks every menu place they name. After changing files in
  `resources/welcome` or `resources/licenses`, run `python3 tools/gen-resources.py`.
- Since 0.116.0 the tour is a folder of its own above the Draft, and the Draft is a small story, "The Ferry of Ashvale": what looks
  at the Draft (the planning views, the revision pass, compile, the story arc) shows the story and not the tour. A new function gets
  a page in the tour and, when it can show something, data in the story: the outline can hold plot lines and notes, dates, who appears,
  marks of the revision pass, snapshots, keywords, and collections (`OutlineProject.h`). `tests/v0116e_tests.cpp` checks that what the
  pages say about the story is true (for example the one wrong time in the timeline); with `QB_STORY_PART=pages` (or `pages-de`) it
  makes a picture of every page. The same change belongs into both languages.
- `docs/quick-start.md` is **Help > Quick Start Guide**; keep it in step with the manual.
- **Help > Third-Party Licenses** (`src/ui/LicensesDialog.*`) shows `resources/licenses` (made by
  `tools/collect-licenses.py` from the Ubuntu packages of the AppImage's libraries; `tools/licenses-extra.json` for
  the parts that are no Ubuntu package). `packaging/linux/build-appimage.sh` fails when a library has no license text.
- The license is the GNU General Public License version 3 or later (`GPL-3.0-or-later`) since 0.100.0 (`LICENSE` is the GPL 3
  text unchanged, `NOTICE` with "Copyright 2026 The Quillbinder project" and the link to the public source; no person
  named; the Apache License 2.0 from 0.80.0 to 0.99.x, 0BSD up to 0.70.0). Credits:
  "Main Developer: Claude.AI w. Opus 5.5 Extra" only.
- The view of several documents as one text is called **Combined Text** (`ViewMode::Combined`); the settings keys
  of older versions (`scriveningsTitles`, font `scriveningsTitle`) are still read. The rule on that word and on "Scrivener" is in `CLAUDE.md`.
