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
2. On every Windows release-candidate build: run the complete applicable Windows automated regression and system acceptance suite against the actual candidate installer, with English/German coverage and relevant compatibility checks. Re-evaluate usability coverage for every author-facing function and retain explicit evidence of previously reviewed unchanged behavior only where its validity is demonstrated. Any missing coverage or unverified requirement blocks compatibility approval. Do not reuse stale binary test results as if they were results for the current candidate.
3. Build once per candidate where practicable, cache pinned dependencies, shard independent tests, keep logs and artifacts, rerun failed isolated cases for diagnosis rather than rebuilding everything. A fixed binary must be retested as a new candidate. Infrastructure failures are not passes; retain failure evidence and resume safely where possible.
4. Report exact Linux/Windows commits, installer hash, test/coverage results, defects, exclusions and usability findings. No false pass claims. No publishing or signing without owner authorization.

A complete quality review is mandatory; the test strategy must not create needless repeated cross-platform builds or historic requirements. The owner has delegated Windows development, build and test decisions; this document does not itself start a build. Public signing and distribution remain gated by release acceptance. Implementation and actual test execution remain to be done.

## Owner privacy gate

Follow OWNER_PRIVACY.md before any public commit and for every release candidate. Inspect imported source and assets, Git identity, public logs, metadata and actual distributed installer/files. No personal identifiers in public test configuration or output. Any unresolved privacy concern blocks release; verify legal third-party attribution separately.
