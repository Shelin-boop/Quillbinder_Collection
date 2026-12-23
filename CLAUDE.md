# Quillbinder: notes for Claude Code

Quillbinder is a writing program (binder, editor, corkboard, outliner, inspector, compile), for writers who know
Scrivener; it reads and writes Scrivener's file formats but is an independent program (GPL-3.0-or-later since 0.100.0).
C++17, Qt 6.12.1 (The Qt Company's build); Linux builds on Ubuntu 24.04.

**Three code bases (2026-12-17, the writer's decision).** This branch line (`main`, work branches `linux/...`) is the
**Linux** program only. Windows (`windows/main`) and Android (`android/main`) are code bases of their own, developed and
released apart; the three stay functionally the same and compatible by their first two version numbers. Nothing of
Windows or Android belongs in this line (no code paths, scripts, workflows or checks of theirs); English and German are
the program's only languages. Never copy text, pictures or code of Scrivener, Scapple or their manuals and tutorials into the source;
describe functions in words of your own.

**Before a job** follow the project's instructions and its to-do list (`claude/quillbinder-version-todo.md`, kept outside
this repository; they win over this file; the rules card and board of before 2026-12-17 are gone). What this file held
before 2026-12-05 (build, tests, delivery, publishing, layout, licenses) is in `docs/dev-notes/repository.md`: grep it.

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

- **Version line** in `CMakeLists.txt`: `APP_VERSION` (numbers only; the word in `APP_VERSION_LABEL`). A real new function
  raises the middle number, fixes the last one; the first two numbers stay the same as Windows' and Android's.
- **Linux program updates run on the AppImage's libraries** (runtime `u2404-qt6.12-r2`): add no new library
  dependency; something that needs a library goes into an add-on (`addons/`).
- **Checks**: every change gets checks under `tests/`; a reported problem gets a check that fails without the fix;
  every suite ends with "0 failure(s)". Look at the screenshots of what you changed. Every menu command works and is
  enabled only when it can act (`tests/m13_tests.cpp` walks them all).
- **A complete test only when the software changed** (the user, 2026-12-23; wins over every older text). A test case that turns
  out wrong while the software is unchanged is corrected, that test runs again alone, and the work goes on where it was; the
  whole sequence never starts again for it, nor for a test that failed once. The workflows and the release's gate decide it by
  themselves (`tools/release-gate.py`; what is not the software: `tests/test-only-files.txt`): push the correction, start
  nothing complete by hand ("all"). A test is corrected when it was wrong, never to get past a fault of the program. How:
  `docs/dev-notes/test-suites.md`, the section of 2026-12-23.
- Keep `docs/manual.md` and `docs/CHANGES.md` in step with every change.
- **Every change adds one entry file in `handover/`** (kind, areas, the program files, the suites that test it, finished or
  unfinished, one to three sentences; the format: `handover/README.md`; check: `tools/release-handover.py --check-entries`).
  A release writes RELEASE_HANDOVER.md from them and takes them out of `main`: start a work branch from `main` after that
  commit.
- **Branches and pull requests** (`linux/...`); `main` gets a merge only when the user says so, and a version on `main`
  releases by itself (`release.yml`, after the Linux system test passed on the same software). **Every push to a work branch
  builds and tests Linux on GitHub** (`linux.yml`, the commit status `linux/full`; when only tests changed, only those run);
  a commit of notes only carries `[skip ci]`.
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

- `src/core`, `src/text`, `src/ui`, `src/compile`, `src/import`; `addons/`; `packaging/linux`;
  `tools/`; `resources/`; `tests/` (the system test in `tests/crashsafe/`).
- `docs/dev-notes/` by topic, newest section first (grep them): `repository.md`, `test-suites.md`, `ui.md`,
  `saving-and-safety.md`, `scrivener-format.md`, `runtime-and-addons.md`, `live-sync.md`;
  the reasons behind the design: `docs/design-decisions.md`.
