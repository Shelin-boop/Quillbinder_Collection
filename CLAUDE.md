# Quillbinder: notes for Claude Code

Quillbinder is a writing program for Linux, Windows and Android (binder, editor, corkboard, outliner, inspector,
compile), for writers who know Scrivener; it reads and writes Scrivener's file formats but is an independent program
(GPL-3.0-or-later since 0.100.0). C++17, Qt 6.12.1 (The Qt Company's build) on all three systems; Linux builds on
Ubuntu 24.04. Never copy text, pictures or code of Scrivener, Scapple or their manuals and tutorials into the source;
describe functions in words of your own.

**Before a job** read the project's rules card `claude/quillbinder-rules-card.md` and, in a work session, its card on
`claude/quillbinder-board.md` (both kept outside this repository; they win over this file). What this file held before
2026-12-05 (build, tests, delivery, publishing, layout, licenses) is in `docs/dev-notes/repository.md`: grep it.

## The person you work for

A writer, not a programmer, who wants results, not code. Explain in plain words what
changed and what was checked. Preferences:

- If something is not verified, say "I don't know" first; mark guesses as guesses.
  Say when information may be out of date.
- Dates yyyy-mm-dd, 24 h times, SI units.
- Ask when a request is unclear; do not guess at things that are expensive to redo.
- Longer texts for the user (reports, status) as an .odt file (A4); write "..." and not the
  single ellipsis character.
- American English, Chicago style for texts meant to be read.

## Hard rules

- **Version lines** in `CMakeLists.txt`: `APP_VERSION`, `APP_VERSION_WINDOWS`, `APP_VERSION_ANDROID` (numbers only; the
  words in the `..._LABEL` lines). A real new function raises the middle number, fixes the last one, per system.
- **Linux program updates run on the AppImage's libraries** (runtime `u2404-qt6.12-r2`): add no new library
  dependency; something that needs a library goes into an add-on (`addons/`).
- **Checks**: every change gets checks under `tests/`; a reported problem gets a check that fails without the fix;
  every suite ends with "0 failure(s)". Look at the screenshots of what you changed. Every menu command works and is
  enabled only when it can act (`tests/m13_tests.cpp` walks them all).
- Keep `docs/manual.md` and `docs/CHANGES.md` in step with every change.
- **Every change adds one entry file in `handover/`** (kind, areas, the program files, the suites that test it, finished or
  unfinished, one to three sentences; the format: `handover/README.md`; check: `tools/release-handover.py --check-entries`).
  A release writes RELEASE_HANDOVER.md from them and takes them out of `main`: start a work branch from `main` after that
  commit.
- **Branches and pull requests** (`linux/...`, `win/...`, `android/...`, `all/...`); `main` gets a merge only when the
  user says so, and a version on `main` releases by itself (`release.yml`). **Every push to a work branch builds and
  tests all three systems on GitHub** (`linux.yml`, `windows.yml`, `android.yml`, `android-system-test.yml`; the commit
  statuses `linux/full`, `windows/full`, `android/build`, `android/suites`); a commit of notes only carries `[skip ci]`.
- Every picture, sound, video, font and document file says where it comes from; every font has its license beside it;
  FFmpeg is built without GPL or non-free parts.
- The view of several documents as one text is called **Combined Text**. Do not use the word "Scrivenings" in the
  program or its texts; "Scrivener" only where the file format or the import is meant.
- Credits: "Main Developer: Claude.AI w. Opus 5.5 Extra" only; `NOTICE` names no person.

## Quick commands

    tools/cloud-setup.sh; tools/get-ccache.sh             # a fresh Ubuntu 24.04 (as root), then the compiler cache
    cmake -S . -B build -G Ninja -DQB_TEST_SWITCHES=ON && cmake --build build -j"$(nproc)"
    QB_SUITES="v040 m13" QB_SAMPLE=10 tools/run-all-tests.sh build/test-results-x11 x11
    xvfb-run -a build/tests/qb_fixes_tests /tmp/shots    # one suite by hand

## Where things are

- `src/core`, `src/text`, `src/ui`, `src/compile`, `src/import`, `src/android`; `addons/`; `packaging/` (per system);
  `tools/`; `resources/`; `tests/` (the system test in `tests/crashsafe/`).
- `docs/dev-notes/` by topic, newest section first (grep them): `repository.md`, `test-suites.md`, `ui.md`,
  `saving-and-safety.md`, `scrivener-format.md`, `runtime-and-addons.md`, `live-sync.md`, `windows.md`, `android.md`;
  the reasons behind the design: `docs/design-decisions.md`.
