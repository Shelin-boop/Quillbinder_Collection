# Quillbinder: notes for Claude Code

Quillbinder is a writing program (binder, editor, corkboard, outliner, inspector, compile), for writers who know
Scrivener; it reads and writes Scrivener's file formats but is an independent program (GPL-3.0-or-later since 0.100.0).
C++17, Qt 6.12.1 (The Qt Company's build). **This is the Android line** (branches `android/...`): since 2026-12-17 Linux,
Windows and Android are code bases of their own, and since Android 0.109.0 this line holds Android's parts alone. It
builds only for Android (Qt's toolchain file for Android, on GitHub's Ubuntu machines); there is no build for a PC. Never copy text, pictures or code of Scrivener, Scapple or their manuals and tutorials into the source;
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

- **Version line** in `CMakeLists.txt`: `APP_VERSION_ANDROID` (numbers only; the word in `APP_VERSION_LABEL_ANDROID`: beta or stable, no rc); the
  build takes them as `APP_VERSION` and `APP_VERSION_LABEL`. A real new function raises the middle number, a fix the last.
- **Checks**: every change gets checks under `tests/`; a reported problem gets a check that fails without the fix;
  every suite ends with "0 failure(s)". Look at the screenshots of what you changed. Every menu command works and is
  enabled only when it can act (`tests/m13_tests.cpp` walks them all).
- **A complete test only when the software changed** (the user, 2026-12-23; wins over every older text). A test case that turns
  out wrong while the software is unchanged is corrected, that test runs again alone, and the work goes on where it was; the
  whole sequence never starts again for it, nor for a test that failed once. The test workflow and the release's gate decide it
  by themselves (`tools/release-gate.py`; what is not the software: `tests/test-only-files.txt`): push the correction, start
  `android-system-test.yml` with its inputs as they are, start nothing complete by hand ("all"). A test is corrected when it was
  wrong, never to get past a fault of the program. How: `docs/dev-notes/test-suites.md`, the section of 2026-12-23.
- Keep `docs/manual.md` and `docs/CHANGES.md` in step with every change.
- **Every change adds one entry file in `handover/`** (kind, areas, the program files, the suites that test it, finished or
  unfinished, one to three sentences; the format: `handover/README.md`; check: `tools/release-handover.py --check-entries`).
  A release writes RELEASE_HANDOVER.md from them and takes them out of `main`: start a work branch from `main` after that
  commit.
- **Branches** `android/...`; `android/main` gets a merge only when the user says so. The workflows start only by hand
  (2026-12-17): `android.yml` (the APK and its start on an emulated tablet), `android-system-test.yml` (the suites, or the
  system test, on emulated tablets; when only tests changed, only those run), `release-android.yml`.
- Every picture, sound, video, font and document file says where it comes from; every font has its license beside it;
  FFmpeg is built without GPL or non-free parts.
- The view of several documents as one text is called **Combined Text**. Do not use the word "Scrivenings" in the
  program or its texts; "Scrivener" only where the file format or the import is meant.
- Credits: "Main Developer: Claude.AI w. Opus 5.5 Extra" only; `NOTICE` names no person.

## Builds and checks

    packaging/android/android-ci.sh        # the APK (run by .github/workflows/android.yml)
    packaging/android/android-tests.sh     # the suites on an emulated tablet (android-system-test.yml, kind: suites)
    python3 -I tests/<name>_tests.py       # the Python checks of the repository's tools, here
    python3 -I tools/release-handover.py --check-entries

## Where things are

- `src/core`, `src/text`, `src/ui`, `src/compile`, `src/import`, `src/android`; `addons/`; `packaging/android/`;
  `tools/`; `resources/`; `tests/` (the system test in `tests/crashsafe/`).
- `docs/dev-notes/` by topic, newest section first (grep them): `repository.md`, `test-suites.md`, `ui.md`,
  `saving-and-safety.md`, `scrivener-format.md`, `runtime-and-addons.md`, `live-sync.md`, `android.md`;
  the reasons behind the design: `docs/design-decisions.md`.
