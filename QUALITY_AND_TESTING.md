# Windows quality and testing mandate

Owner requirements, 2026-12-17. This policy supplements PROJECT.md and FUNCTIONAL_ACCEPTANCE.md. It defines the expected quality of every build, not a new backlog of unrelated changes.

## Baseline and build independence

Prepare the Windows code, test harness and development environment independently. Before finalizing a new Windows functional baseline, pin the corresponding completed Linux master revision and review its functional changes and test evidence. Do not copy unfinished Linux changes blindly. If Linux is not ready, Windows preparation can continue, but the release compatibility claim remains blocked. Never write to the Linux repository or trigger its CI. Android builds/tests are out of scope.

## Language requirements

Ship two localized versions of the UI and user-facing documentation: English and German, preferably in one installer with selectable language. Keep internationalization extensible: translatable strings, external translation catalogs, locale-aware formatting, no hard-coded language assumptions, no architectural restriction to two locales. Check both locales for missing or incorrect translations, layout overflow, keyboard access, menus, errors, dialogs, documentation and language switching.

The restriction is interpreted as application/interface and documentation languages, not a restriction on the language an author can write in. Preserve Unicode, and spelling, dictionary, translation and other text-processing language capabilities that the corresponding Linux master provides. If the owner intends to restrict those separately, obtain explicit scope clarification before deleting functionality. Historical references to 11 UI languages are superseded.

## Required quality coverage

- Source/code review: architecture, readability, maintainability, dependencies, security, privacy, error handling, resource use, threading, file handling, robustness. Inspect changed code on every build; establish an initial baseline review of inherited code. Record findings by severity and affected function.
- Unit and integration: test relevant algorithms, boundaries, failure cases and component interactions; extend existing tests where suitable.
- Functional: map every author-facing function and option to an executable check. Include normal, invalid, canceled, unavailable-resource and recovery paths where applicable.
- System: test the installed Windows application through realistic author workflows, not just internal APIs. Every author-facing function must be exercised through the UI at least once in system acceptance, including discovering and invoking it, observable results, persistence/reopening when appropriate, and handling relevant failures.
- Usability and accessibility: evaluate whether authors can find, understand and use each function without developer knowledge; clear terminology, meaningful feedback, keyboard operation and focus, accessible labels, reasonable contrast, scalable UI, predictable menus and dialogs, readable layout, and consistency with Linux. Use automated UI checks where suitable and documented human/observational review for judgments not established by automation. Do not claim human usability validation from a passing unit test.
- Interoperability: use representative Linux artifacts and peers for shared project formats, encrypted data, live sync and common interfaces in both directions. No routine Linux or Android build dependency.
- Safety: verify no loss/corruption of manuscript and metadata, safe save, backups and restoration, interruption, disk errors, failed updates, offline/AI-free operation, and signed package verification. Check fresh installation, upgrade and removal without loss of user data.
- Nonfunctional: responsiveness, stability, resource consumption and Windows-specific integration under representative long-novel projects and realistic conditions.

## Living test inventory

Use FUNCTIONAL_ACCEPTANCE.md as the starting inventory. Compare it with the pinned Linux reference and existing Linux/shared test suite; do not assume that a large suite covers the installed product or usability. For every function record stable requirement ID, UI entry point, expected outcome, test case IDs, level, language, evidence and status. Separate missing coverage from failing tests and implementation gaps. Record applicability and rationale for excluded OS-specific tests.

Every build must review coverage against current changes and all newly added or changed functionality. Add or adapt tests and system cases as part of implementation, not as deferred cleanup. Update the inventory for changed workflows and interfaces. A defect fix should add a regression case when reproducible. Never delete or weaken tests merely to obtain a pass.

## Efficient execution and release gates

1. On every development build: inspect the change and coverage, execute applicable automated unit/integration/functional tests, focused UI/system regressions and an appropriate Windows smoke test; document selection, results and any coverage/evidence gaps. No automatic full release rebuild for an unrelated small change.
2. On every Windows release-candidate build: run the complete applicable Windows automated regression and system acceptance suite against the actual candidate installer, with English/German coverage and relevant compatibility checks. Re-evaluate usability coverage for every author-facing function and retain explicit evidence of previously reviewed unchanged behavior only where its validity is demonstrated. Any missing coverage or unverified requirement blocks compatibility approval. Do not reuse stale binary test results as if they were results for the current candidate; results count as long as the software is the same (below).
3. Build once per candidate where practicable, cache pinned dependencies, shard independent tests, keep logs and artifacts, rerun failed isolated cases for diagnosis rather than rebuilding everything. A fixed binary must be retested as a new candidate; a corrected test is no new candidate (below). Infrastructure failures are not passes; retain failure evidence and resume safely where possible.
4. Report exact Linux/Windows commits, installer hash, test/coverage results, defects, exclusions and usability findings. No false pass claims. No publishing or signing without owner authorization.

A complete quality review is mandatory; the test strategy must not create needless repeated cross-platform builds or historic requirements. The owner has delegated Windows development, build and test decisions; this document does not itself start a build. Public signing and distribution remain gated by release acceptance. Implementation and actual test execution remain to be done.

## A complete run only when the software changed

The owner's rule (2026-12-23), which wins over everything above: when a test case turns out wrong while the software is unchanged, the test case is corrected, that test runs again alone, and the work goes on where it was. The whole sequence does not start again for it, nor for a test that failed once and passes alone. A complete run is for changed software. A failure is first looked into: a test is corrected when the test was wrong, never to get past a fault of the program.

- **What to do**: correct the test (or add one) and push it. The first job (`plan`) of `windows-dev.yml` finds out what is open and runs only that; nothing is built when nothing is open. For a case of the system test start `windows-system-test.yml` with its inputs as they are, or let the commit message begin with `[system-test]`. A complete run that is still going goes on beside it; only a new complete development build (the software changed) ends an older one of its branch. By hand the inputs `suites` and `cases` take names, or "all"; left as they are ("open"), the choice is the plan's.
- **How it is decided** (`tools/release-gate.py`, one file for the three systems): the newest complete run of *the same software* counts, that is, every file that differs is on the list `tests/test-only-files.txt` of both commits. Open are then the tests that failed in it (or that a lost machine never ran), and the tests whose own text changed since: a suite's file by `tests/CMakeLists.txt`, a case by its function in `tests/crashsafe/`, its line in `cs_list.cpp` or a helper that no other case uses, and what the list names for a file. Each has to pass alone in a run of the same software, with the test as it is now. Test files of several tests are only named, for the next complete run.
- **The list** holds the tests, the workflows and scripts that run them, and the notes. Everything else is the software: the sources, the help and its pictures, the setup program, the scripts that build them and their libraries. A file is not put on it to save a run; a file added together with its change does not count, because the tested commit's list counts, too.
- **The records**: each run ends with one line that says what ran and what failed, its artifact `windows-suites-record` or `windows-system-record` (kept 90 days; `tools/windows-test-record.py`; the Windows workflows may not write to the repository). The job `record` also says what is still open for the source. Names that are no suites or cases: `program`, `layout`, `setup` (the checks of the program, its folder and its setup), `steps` (the other steps of the development build), `offline` (the cases without a network, and any other failed step of the system test).
- **The release** (`release-windows.yml`) asks the same gate for both kinds of run instead of looking for runs of the very same source.
- `tests/release_gate_tests.py` checks all of it on a small history of its own, with `tools/test_windows_*.py` in `windows-readiness.yml`.

## Owner privacy gate

Follow OWNER_PRIVACY.md before any public commit and for every release candidate. Inspect imported source and assets, Git identity, public logs, metadata and actual distributed installer/files. No personal identifiers in public test configuration or output. Any unresolved privacy concern blocks release; verify legal third-party attribution separately.
