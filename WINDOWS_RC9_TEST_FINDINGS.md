# RC9 Windows test findings

## Regression evidence

Windows 43787aa98fcecc215a5ba575dcc1b98191a9ec88, reference 015726757457d0ceabebe79823e593765fd86510. Development run [50225280805](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50225280805) built and passed 57 program/setup/layout checks. Audit [50278726039](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50278726039) read artifact 17199177518 inside Actions, including test-output.zip. Every suite's FAIL count matched tests-run.log. Of 127 required and 11 exploratory suites, 23 required and one exploratory failed. The 125 failed checks include 2 exploratory failures. Nonzero process exit values are not assertion counts.

Reproduce with the Windows development workflow at the regression revision using the indicated suite name or full selection. For exact evidence open results/test-output.zip and read the indicated one-based lines in <suite>.txt, then inspect tests/<suite>_tests.cpp. Audit CHECK records give label hashes and candidate source lines. Dynamic labels can match multiple source locations. Classifications refer to each original failed check, including failures caused by an earlier missing input. P0 blocks release on safety grounds, P1 affects capability or acceptance, P2 concerns obsolete expectations or supporting material. A test mismatch does not waive the underlying Windows requirement.

| Suite | Log lines | Class | Severity | Reproduction and interpretation |
|---|---|---|---|---|
| v0990j | 42,153 | Product | P1 | Open Handwriting options and inspect the Russian unavailable state and all input choices. HandwritingPage.cpp:67 enumerates only the two UI languages, also hiding supported author languages. |
| v0990n | 131 | Product | P1 | Inspect Read Aloud language choices and unavailable-model labels. ReadAloudPage.cpp:352 uses the same restricted list. Preserve the author-language checks. |
| m8 | 9 | Test | P1 | Search for keeper and open Logbook. TextEditor.cpp adds a third overlay for the active hit over two matches. Check both distinct spans and the active overlay. Item 363 crash verification is separate. |
| v0700 | 51 | Test | P2 | Open startup options. The old check requires eleven UI languages. Windows ships two. |
| v0700 | 66,67 | Infrastructure | P0 | Inspect signing key isolation and signed publication dependencies. The release workflow is absent. No release allowed. |
| v0604 | 4 | Test | P2 | README assertion requires a Kubuntu/Wayland download row in the Windows repository. |
| v0902 | 7,8,11,12,13,14,15,16,17,18,19 | Test | P2 | Render legacy multi-platform download cards and older release fallbacks. tools/download-page.py is absent and the ZIP/update choices conflict with the single-installer mandate. |
| v0904 | 24,28 | Test | P2 | Render old setup and ZIP fallback cards with the same absent generator. |
| v0913 | 17,18,27,29 | Infrastructure | P0 | Inspect certificate, package verification and add-on job isolation. Required release and official add-on workflows are missing. |
| v0913 | 32 | Test | P2 | The Android signing workflow is outside this repository. |
| v0920 | 103 | Infrastructure | P1 | Inspect translator staging and release model validation. models-check.yml is absent. Development staging alone cannot prove this gate. |
| v0930e | 29 | Test | P2 | Check README against a versioned public RC download. README correctly withholds it while unapproved. |
| v0940b | 73,74 | Test | P2 | Check Linux AppImage startup and the Linux add-on space notice in the old page generator. |
| v0940d | 92,96,97,98,100,101,103,104,105 | Test | P2 | Generate cross-platform add-on cards and inspect AppImage size propagation and legacy Pages job. Those inputs are absent. Review Windows presentation independently. |
| v0950f | 2,4,6,7,9,11,12,14,18,20,21,23,34,36,40,42,46,48,52,54,58,60,64,66,70,72,76,78,82,84,142,144,146,148,150,152,154,156,158,168,171,172,175 | Test | P2 | Enumerate 11 UI languages, settings, marks, compiled catalogs, welcome choices and first-start selection. Nine extra UI catalogs are outside Windows scope. Retest EN/DE and unsupported locale fallback. |
| v0950g | 19,20,29,30,39,40,49,58,59,68,69,78,79,88,89,98,99 | Test | P2 | Start child processes for nine unsupported UI preferences and inspect File. Require English fallback. Retain all author language checks. |
| v060 | 13,14,20 | Infrastructure | P1 | Inspect Latest, repository guard and Pages job permissions. No independent publication workflow exists. |
| v060 | 18,19,21,22 | Test | P2 | Legacy cross-platform download/add-on pages, trial releases and three-system packaging tree do not describe Windows delivery. |
| v0990h | 110 | Infrastructure | P0 | Inspect release.yml for mandatory engine package failure. No such release gate is available. |
| v0100e | 11 | Unresolved | P1 | Exercise tool version ordering across 0.99.x, 0.100.0 and 1.0.0. Missing download-page.py is a candidate. Confirm the exact dynamic tool label before attributing. |
| v0100g | 12,13,17 | Test | P2 | Android service declaration, lifecycle and multi-platform suite registration are outside the Windows tree. |
| v0100h | 2 | Test | P2 | Compare built-in IDs with packaging/builtin-addons.txt. Story Arc brings the count to 15. |
| v0100h | 6 | Test | P1 | Dictionary table checks incorrectly require every spelling language to be a selectable UI locale. Validate real dictionary installation separately before closing. |
| v0100h | 51,52,53,54 | Test | P2 | AppImage staging, both startup scripts and AppImage publication are Linux-only. |
| v0100k | 36,37 | Test | P2 | Check inherited suite index and tools/run-all-tests.sh registration against the separate Windows runner. |
| ls3 | 142 | Test | P1 | File audit lists two absent src/android/Mobile files. Keep the complete writer scan and remove stale entries only. |
| sticky | 2 | Test | P2 | ToolHost.h reports 160 for RC9. Check exact API 1.6 instead of 1.5. |
| v050 | 13 | Infrastructure | P0 | Inspect Windows release prerequisites, including clean system acceptance. Workflow missing. |
| v050 | 14 | Unresolved | P2 | Combined README and third-party notice assertion includes a gated download. Independently validate notices before distribution. |
| v0810 (exploratory) | 41,42 | Infrastructure | P0 | Inspect test and cppcheck dependencies and cppcheck job. Missing release workflow prevents proof. |

No product or release workflow changes are authorized. For the next approved build prioritize restoring author-language choices, verifying search navigation and preserving the distribution gates. See WINDOWS_RC9_COVERAGE.md for installed, interoperability and manual checks.

## Focused regression 50279806646

Windows b341e71, 34m34s. Native passes were m8 (47 checks), v0108a (66), v0950f (40), v0950g (145), ls3 (140), sticky (90) and storyarc (42). This verifies both search suites on the development binary, including the active highlight and navigation. The reported search crash did not recur here. Installed verification remains open.

v0700 passed 60 and failed the two release checks. v0100h passed 44 and failed the dictionary assertion and four AppImage assertions. The formerly failing startup and built-in count checks passed. Gpg4win setup timed out before independent recovery could execute. The isolated prerequisite run 50285439438 verified the installer digest and signature and localized the stall to installation itself. These failures are not evidence of successful decryption.

## Original system run 50274891897

At 1dbcffa the corrected selection matched all 312 registered IDs in order, including S-W14 before U-17. Independent reconciliation in [job 155107415655](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50278102023/job/155107415655) found 12 exact shards, zero unknown, duplicate or omitted IDs and no timeout. The inherited launcher overlooked 39 unanswered dialogs. Of 312 records, 276 had clean process and evidence checks, 16 had unanswered dialogs, four had explicit failures and 16 skipped. U-06 found 46 messages across all shards, none flagged by its technical-language heuristic. This does not establish human acceptance.

- P0 unresolved encryption. S-Z04 could not import the recovery key or decrypt the backup and document. S-Z05 generated no foreign key. S-Z06 failed writer key import, ZIP decryption and validation. W-G01 failed the Gpg4win prerequisite. Retest using the verified native runtime. Keep independent installed decryption blocked.
- P1 harness. The unanswered cases were S-C03, S-A07, S-P09, U-12, S-P07, S-A03, S-W06, S-C02, S-M01, S-W04, S-M02, S-L06, U-07, S-C04, S-L01, S-A02. Reproduce in full profile with fresh synthetic projects. Themes were cancelled by the watchdog, the split importer entered a separator in the filename, duplicate format editing lacked a nested response, and multiple completion, project chooser and add-on dialogs were left open. The focused run exercises those interactions explicitly.
- Skips. Android-only A-R01, A-A01, A-E01, A-K01, A-H02, A-F01, A-C01, A-S01, A-U01, A-H01, A-M01 are excluded by platform. S-F11 and S-F13 require a second computer, S-F12 needs the WAN roles and nonce, S-F14 needs real voice/model and network prerequisites, and S-F15 uses a released AppImage. A Windows installed equivalent and authorized peer evidence remain outstanding.

## Recovery and packaging retest 50286912962

Windows 3a04135 completed in 23m31s. Setup passed 13 checks and layout passed 11, including exact package inventory in both staged trees. v0100h passed 49 checks, including independent spelling codes and Windows packaging. v0990e passed 103. After provisioning the verified Gpg4win runtime, GnuPG 2.5.24 ran S-Z04 (18), S-Z05 (19), W-G01 (21) and S-Z06 (14). All four returned zero for case and verifier with zero failed or skipped cases. The original failures are reproducible infrastructure gaps on unprovisioned runners. The focused run demonstrated recovery using the extracted runtime, including byte comparison and reopening the restored chapter. It does not cover installed Gpg4win discovery, installed candidate encryption or all supported key types.
