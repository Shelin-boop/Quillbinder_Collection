# Windows release execution plan

## Full installer validation

Isolated development build from 3ed8c9e with the requested full installer and updater changes. Run the focused Windows suites, inspect setup-run.log and compare the archived EXE with full-setup.sha256. Do not sign, publish or merge. Keep the existing RC10 device requirements open.

Run 50624793990 passed 14 installer checks but v0920 could not compile because of a duplicate test variable. Repeat the same focused run after correcting the fixture.

## RC10 step 2 — external verification pending

Frozen product code remains at 496e581. Work is confined to Windows test infrastructure, synthetic fixtures and evidence. See [the step 2 review](WINDOWS_RC10_INTEGRATION.md) and [external device checks](tests/interop/DEVICE_CHECKS.md).

- Completed the synthetic exchange through the final Linux reopen. Digests verified in 50570283489 and 50574169651. The daily history change is open for investigation.
- Windows run 50570112275 passed locked files, key imports, PDF printing and recovery but could not compile v0100f. The Windows SDK macro collision was corrected in f835c76. Run 50571102620 was stopped before repeating that known error and 50571029081 was superseded while queued.
- Corrected run 50574064357 passed 16 focused suites. Run 50586004681 passed 17 focused suites plus all five real-model suites, including 132 voices. Both independent archive checks passed. Thirteen of 31 historical regression markers now have evidence.
- Resume with [device checks](tests/interop/DEVICE_CHECKS.md) and the installer and kit linked in [the evidence](WINDOWS_RC10_INTEGRATION.md). Verify the EXE digest first. On an isolated Windows machine with working audio, use the same f57f747 checkout and run `bash tools/windows-dev-build.sh audio-results m11` in the configured MSVC/Git Bash environment. Inspect m11.txt inside test-output.zip for the clean summary, both backends and zero SKIP lines. The 18 missing playback results cannot be inferred from generated audio.
- Collect installed encryption and human English/German evidence, complete the same-day history check on intact copies and coordinate authorized peers for S-F11/12/13 and online voice case S-F14. The 11 Android cases and Linux AppImage S-F15 remain outside Windows scope. If artifacts expire, rebuild the frozen revision and record its new digest before device testing.
- No active CI remains. No baseline change, signing, publication or main merge. Keep the history finding open for the next authorized product review.

## RC10 feature freeze — step 1

Step 1 complete on the frozen Windows integration branch. [Full Windows run](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50518957007) and [independent recount](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50528806307) passed for 496e581. All 140 suites passed with 9,810 PASS lines, zero failures and 31 skip markers. See WINDOWS_RC10_INTEGRATION.md for the 46-finding reconciliation and remaining coverage. Next is step 2, starting with the skipped checks and external verification. No signing, publication, baseline change or main merge.

## Combined Text performance • verified 2026-12-19 15:53 UTC

[Windows development run 50504497271](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50504497271) at f82251b84f0771091f82b061063ba602bf9bd244 passed, including independent archive verification and static readiness 50504497252. [Installer ZIP](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50504497271/artifacts/17317666168) expires December 26. Setup EXE SHA-256 c5c8c2ea65a01af3036194b157ea07e5531e3205bbc341dbab8c01f899d8102d.

- Synthetic 150 documents, 134,250 words on the Windows runner. First opening 10,771 ms, return from Single after an edit 87 ms. One measurement. Initial assembly remains expensive.
- Each pane can retain one group of 32–256 editors up to two million UTF-16 units for 60 seconds. Existing documents only. No disk cache. Encrypted projects and active vaults bypass reuse. Verified shared edits, undo/redo, order mismatch, lock, project detach and vault bypass.
- 737 focused checks passed across ten suites, one optional real voice skip. Import 17 and independent recovery 72 passed. Run 50501590624 had passed those focused checks but lacked unzip for reporting. The audit now reads timings via Python. No active build remains. Prior release restrictions and external verification requirements still apply.

## Active reference • 2026-12-19

Owner approved Linux v0.109.1-rc10, commit `3db4394f1d17fc91aebef319b328b80e3aa38207`. Verified published RELEASE_HANDOVER.md SHA-256 `1ac02faa648220a6807591af79567cd511711852ccc0c198804eec1f81ca67f0`. Windows remains 0.109.0 RC10 on its independent patch line. Use windows/rc9-integration from 1ca7281. The earlier references and campaign results below are historical.

## Previous Windows development build • 2026-12-19 12:39 UTC

[Native build 50485884444](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444) passed after 26 minutes at a01f070aba29ceb36ee6d0fc5ac4e7c136f0c3ad. Static readiness 50485884448 passed. No application source changes since 652dae8. Step 6 remains open for external verification.

- [Development archive](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444/artifacts/17310365516) contains results/Quillbinder-0.109.0-full-windows-x64-setup.exe, 83,933,608 bytes. SHA-256 af2ea0552133a3cd2f53d01a43782eff4cad506118cb90857ba129f4c1eae819. A separate Windows runner downloaded the artifact and verified the same digest, setup records, ten suite logs and offline full-file update offer. This test artifact expires December 26. No distribution or signing authorization.
- 726 passing checks across ten focused suites, no failures. The offline first-start privacy notice now ran. One optional real-voice check in v0100c needs the Qwen model and reference audio. Program 35, setup 17, layout 11, import 17 and recovery 72 passed separately. The complete system campaign from the previous baseline is historical evidence only.
- [Synthetic exchange kit](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444/artifacts/17309627556) passed the Windows read, edit and reopen checks on the Linux fixture. Pending work requires the matching Linux desktop or prebuilt probe for the return leg, separate peer and real-audio resources, installed encryption and human acceptance. Use tests/interop/README.md. No Linux build was triggered. No active build remains.

### Earlier verification notes

Active step 6. Verify retained per-occurrence quick search (v0109a and existing suites), immediate speech requeue, -1 dBFS peak limiting, pause/resume and old volume preferences (v0100c, v0990n), dense and long Draft zoom (storyarc), German resources, layout and setup. Then reconcile the 46 prior regression findings and 16 system skips. Keep installer, real-device and peer evidence separate. No release, signing or main merge.

- Native focused run 50449027981 started at 05:28 UTC on 65bb41a. Check the nine suites, both setups, layout, S-M02 and independent recovery. Recent focused builds took 19–38 minutes.
- The model checker matches the 44 Windows catalog references to Collection models-2, models-3 and models-4 by size and SHA-256. All matched in local metadata. Five positive and negative catalog tests passed, plus four existing evidence tests. SHA-256 of split files is checked per part against release metadata. No model execution is implied.
- The existing static script defined Linux and test macros. It now checks 16 inputs with production Windows macros and fails on analyzer failure. Local Cppcheck 2.17.1 exhaustive analysis passed after reviewing 15 specific Qt value-return performance suggestions. The list records why callers need independent snapshots. This is separate from checking the actual MSVC build.
- Model and source validation run 50449352293 passed. All 15 offline Windows tool tests passed, including altered packages and full-only feed selection.
- Queued work for the second focused build includes v0920, legacy speech volume, full installation payload hashes, startup and reinstall, and a synthetic project generated by the Linux reference. Windows saves it with qb_roundtrip. Download windows-linux-roundtrip and use the Linux reference build of the same probe with arguments <kit>/Windows <empty-output> return. Check both PASS lines. Real machines, models, desktop use and networking are separate gates, see tests/interop/README.md.
- Resume with gh run view 50449027981 and gh run list -w windows-dev.yml -b windows/rc9-integration. Inspect the suite audit and setup results on the new revision. Production signing, publication and live signed-feed verification remain outside the development run. No change to production feed routing.

- 05:46 UTC · Run 50450215774 (bb4df94) is queued behind 50449027981. The test kit passed the Linux-only rehearsal with fresh output directories. The two-machine check is pending.
- Fixed the Windows update feed generator defaulting to the Linux runtime unless overridden. Use --system windows-x64 --windows-full-only with the files directory and keep feed output separate. Retain the previous verified feed when refreshing. The public route, production keys and signing workflow remain unverified. No publication.
- 22 offline tests passed including EN/DE preview structure and links, distribution rejection, candidate digest and installer evidence. After the second build download windows-development-results in a read-only evidence job. Run python -I tools/windows-candidate-evidence.py evidence/results bb4df943389f08d1f01fac937667e8f56677f597 to compare the archived development installer and test log with an offline full-file update offer. Never publish this development build.

- 05:57 UTC · First native build 50449027981 completed red after 28 minutes. Passed 35 program, 13 setup and 11 layout checks, 470 checks across eight suites and 89 import/recovery assertions. MSVC C2039 at v0990n_tests.cpp:918 referred to the removed 160 ms playback queue. Of the two failures, the archive traceback was a consequence of that missing test executable. 50450215774 was cancelled on startup to avoid the same compile error. Use the new run instead of bb4df94 for the archive audit.
- Restored the Linux RC10 minimum three-sentence buffer assertion with the four-ahead limit. Kept Windows volume, legacy preferences and slider checks. The archive audit now diagnoses every missing suite log before failing. Resume with gh run list -w windows-dev.yml -b windows/rc9-integration and inspect the new ten-suite job, full installer checks and project artifact.

- 11:45 UTC · Resumed at 652dae8. Windows run 50451608756 failed v0990n because the volume migration test cached an empty catalog before the fixture was written. Move migration assertions after fixture creation and stop on invalid fixture. The full setup verified under sha256sum but Python rejected the binary mode marker despite identical bytes. Validate both exact formats and rerun the ten suites, setup, preview metadata, and synthetic exchange on one revision.

- 12:12 UTC · Native run 50483347609 on b7b4645 passed after 26 minutes. All ten suites reported 725 passes, zero failures, two skip markers. Setup 17, layout 11, program 35, import 17 and recovery 72 passed. The full installer digest matched the offline update simulation. The Windows roundtrip artifact is 17308119590. Local tooling passed 24 tests. First-start privacy text was hidden by the offline test setting. Require the notice using the dialog constructor only, restore offline mode before processing events and rerun. Real Qwen speech still needs the model and a suitable reference clip. No Linux build or release actions.

## Earlier campaign

Current phase: step 6, automated RC10 campaign concluded with outstanding acceptance gates.
1. [x] Inspect regression run 50225280805 full artifacts; classify every failed check as product, test, infrastructure or unresolved. Update WINDOWS_RC9_TEST_FINDINGS.md with severity, reproduction and evidence.
2. [x] Inventory current functions against FUNCTIONAL_ACCEPTANCE.md and actual code; adapt and expand system/usability tests for Windows, including data loss, recovery, encryption, sync, installation, offline operation, accessibility and realistic author workflows. Document missing/manual coverage.
3. [x] Inspect active run 50274891897; verify CRLF selection correction, complete case coverage across 12 shards, no duplicates or omissions, explicit skipped/unanswered/timeout/nonzero exit handling. Fix test infrastructure only and execute full campaign. Preserve artifacts and do not cancel other shards on failure.
4. [x] Consolidate regression/system/usability findings; identify every unresolved or unexecuted case. Deliver test evidence and prioritized defect list. No product fixes yet.
5. [x] Owner gate: approve next Linux baseline after owner basic-function check. Integrate only approved changes and fix documented Windows product defects in next build.
6. [ ] Run complete regression, system, usability, security and installation verification on final candidate. Human usability acceptance is separate from automated tests. No unapproved waivers.
7. [ ] Owner acceptance gate; only then prepare/publish/sign release as explicitly authorized.
Use bounded CI iterations, cached builds and independent test shards. Record status, run IDs, elapsed time, ETA if supported by evidence, blockers and next action.

## Current RC10 status · 2026-12-18 22:12 UTC

- Completed the owner-approved baseline integration and requested Windows features. Product tree 03563dc. [Candidate evidence and outstanding boundaries](WINDOWS_RC10_INTEGRATION.md), [system cases](WINDOWS_RC10_CASES.tsv), [regression findings](WINDOWS_RC10_REGRESSION.tsv).
- Completed diagnostic run 50394972048 at b4d7607 in about 25 minutes. All four requested suites and 219 checks passed. S-M02 passed 17 in 12 seconds and four recovery cases passed 72. No Windows jobs pending from this task.
- Step 6 remains open. The 16 explicit system skips and 46 unresolved regression findings are recorded separately. No additional application failure was identified in the executed checks. No compatibility or release approval. No ETA for external evidence.
- Resume from latest branch HEAD. Use the full-run artifacts 50372295573 and 50372295570 with the SHA-256 values in the evidence document. The next external requirement is an authorized isolated second host for S-F11/13, a matching WAN peer for S-F12 and representative bidirectional Linux fixtures. Obtain independent installed Gpg4win, real voice and human review. Keep release, signing and main merge gated. Do not trigger Linux or Android.

## RC10 execution history · 2026-12-18

- Completed baseline decision. Owner approved the latest finished Linux build. Pinned v0.109.0-rc10 at 3ec6b3813086114c890f142419c44af14f9137a4, build 50327575731, release 50328170270. Published handover SHA-256 166e2aeee7de00e92aee46128c3cca8eedc8436470d977b49de146d3fd3901de. Linux and Android remain read-only.
- Completed step 5. Ported shared code, audit tests, manuals and German strings from the RC9 to RC10 delta. Preserved Windows setup. Added Windows handwriting ACL enforcement and checks. S-M02 now batches insertions and selections and skips empty terminal sections. Verify exact count, G2 and existing timeout.
- Correction to RC9 findings. Both references explicitly specify EN/DE recognition and read-aloud in handover/speech-languages-english-german.md. Reclassify the three stale v0990j/n expectations as test defects. Keep manuscript and spelling support unrestricted.
- 17:37 UTC · Focused run 50350936572 on d7bd4a4 started about 2 minutes ago. Fonts passed, native prerequisites running. Added follow-up coverage for the writer audit, certificate expiry, revocation persistence and state-based waits. Three accounting tests and the synthetic two-refresh Windows feed test passed locally. The follow-up needs a new Windows run.
- See the latest entry below for the current queue. Preserve failures and address remaining gaps.
- Blocked pending evidence and separate decisions. Human acceptance, peer and installed checks, main merge, signing and publication remain outstanding.

- 17:56 UTC · Owner confirmed EN/DE with future extension support. Added the RC10 quick-search reproduction, preserved query, per-occurrence navigation, live refresh, clearing, previous/next with wraparound and both manuals. Verify v0108b mouse and v0106b keyboard behavior, including the rotated toolbar in v0106a. Prior run 50350936572 still building at 21 min. Queue a focused Windows run behind it and inspect both before broader verification.

- 18:03 UTC · Added owner-requested Read Aloud volume button and slider, persisted 0–200% with 100% default, and bounded the device queue to 160 ms so volume follows during playback. Added v0990n gain, settings and playback checks. Local readiness passed. 50350936572 running, search follow-up 50354865547 pending. Run v0990n again with the volume revision after the queue advances.

- 18:14 UTC · Run 50350936572 failed after about 38 min. Build, layout and both setups passed. v0108a 71, v0940a 38, v0990j 162, v0990n 131 and v0102a 46 passed. S-M02 passed all 17 checks in 13 seconds. Four independent recovery cases passed 72 checks. v0108b exited 127 at startup, zero checks. Inspect the sanitized artifact audit. 50354865547 running with the MSVC buffering correction and search changes.

- 18:22 UTC · Evidence audit 50358101822 measured 0xC0000409 before the first check in v0108b. This matches the known MSVC zero-size line buffer failure. Windows unbuffered mode is in 50354865547. Confirm execution there.
- Added Story Arc Analyzer fit-to-width default, slider and cursor-centered wheel zoom, drag panning and spacing based on measured number widths. Check storyarc including the synthetic 2,000-document axis. Locale registry now derives its size from the supported entries. Keep EN/DE enabled, with independent spelling and unrestricted document text. Next run must include storyarc and v0990n on this revision or newer.

- 18:42 UTC · 50354865547 completed after about 28 min. v0108b startup fixed, all 52 checks passed including live search, click, arrows, wrap and X. Eight required suites clean. S-M02 17 checks in 12 s and recovery 72 clean. Exploratory v0106b failed Enter navigation, keeping the run red. Route Enter through the selected model index and verify document ID, title, single activation and retained text. Next focused build also covers volume, graph, locale and interop.

- 19:12 UTC · Run 50363241150 finished in about 29 min. Story Arc 49, Read Aloud 139, v0108b 52, v0106a 87, v0950g 145, v0990e 103, import 17 and recovery 72 clean. v0950f found 17 old translation keys lost in the RC10 delta. Restored all 17 alongside the new copy. v0106b traced keyboard failure to clearing the current index above the first result before Enter. Block the empty completion during that transition and test query retention explicitly. Repeat focused native verification.

- 19:32 UTC · 50368712724 passed in about 19 minutes at b76fa95. All 365 focused suite checks passed including keyboard (85), click and search (52 in the audit suite), locale (40), graph (49), voice (139). S-M02 passed 17 in 11 seconds, recovery 72. Layout, setup and application probes passed. Active step 6. Run full regression and all 12 system shards on the same product tree. Inspect the sanitized suite audit, reconciliation and offline evidence. No ETA before the queue settles. No release authorization.

- 19:32 UTC · Active [RC10 candidate and feature checklist](WINDOWS_RC10_INTEGRATION.md). Both 50372295573 (regression) and 50372295570 (system) started on 03563dc. Inspect check-locations.txt and campaign.txt and the offline step. Preserve all artifacts on failure.

- 20:34 UTC · 11 of 12 system shards complete after 62 minutes. Only explicit skips in nonzero rows inspected. Shard 0 offline C-09, S-N03 and S-K01 passed 61 checks. Await shard 1, all-case reconciliation, regression and candidate setup hashes. Do not treat skipped Live Sync, real voice or platform cases as passed.

- 20:53 UTC · System run 50372295570 finished after about 80 min. Reconcile job 155450003240 matched all 312 IDs, selections and results exactly. [Case ledger](WINDOWS_RC10_CASES.tsv) records 296 clean and 16 explicit skips, no unanswered dialogs or other failures. Eleven Android cases excluded. S-F11/13 need a second host, S-F12 paired WAN roles, S-F14 real voice and network resources and S-F15 a released Linux AppImage outside scope. U-06 found 45 messages and no flagged terminology. Regression still running. No waiver.

- 21:18 UTC · Regression 50372295573 finished after about 103 min. The archive scan matched 139 suites and 56 failures across 17 required and 2 exploratory suites. A stale fixed 138-suite audit rejected the new total. Compare exact identities against inventory and requested selection, tested with complete, omitted, duplicate and focused synthetic lists. Retest updated fixes, m8, v0604, v0100k, v0100g, audit1 and v0920 on Windows. The separate v0920 model validation release gate is still missing. Extract candidate hashes from the original full run.

- 21:46 UTC · Audit 50390358180 verified candidate setup hashes and six suite logs. Run 50390357640 on 52e7afd finished after about 28 min. m8, v0604, v0100k, v0100g and audit1 passed. v0920 feed passed, one outstanding model workflow failure. Exact seven-suite accounting passed. fixes still failed. The expected middle dot used a Latin-1 wrapper around UTF-8 bytes. Correct its encoding and rerun all affected search checks.

## Historical RC9 campaign register · 2026-12-18 12:54 UTC

- Completed 1–4 · See [findings](WINDOWS_RC9_TEST_FINDINGS.md), [coverage](WINDOWS_RC9_COVERAGE.md) and [312-case ledger](WINDOWS_RC9_CASES.tsv). Both full runs reconciled, including all skipped and unanswered cases. 50278102023 ended with failures after 2h12m26s including the queue. Audit 50296282410 captured both development installer hashes and confirmed interop checks ran.
- Completed diagnostics · 50286912962 cleared all four encryption cases using extracted GnuPG. 50292309518 cleared 15 of 16 dialog cases. S-M02 reproduced the extra item and freeze and timed out. Portable accounting controls, simulated launcher faults and readiness checks passed. Native evidence is separate.
- Active decision · Step 5 is the mandatory owner gate. No CI work outstanding in this campaign. No ETA before owner approval.
- Blocked · No product changes, new Linux baseline, main merge, signing or distribution. Do not waive remaining release controls, independent installed encryption, peer or human acceptance. The 11 Android-only entries are outside this Windows task.
- Queued after approval · Confirm the exact approved Linux revision and owner basic-function check, inspect the Windows delta and privacy, then reproduce S-M02, v0990j and v0990n on the approved build. Keep the 300-second timeout and G2 check. Use the focused dialog run for diagnosis, then complete step 6 on a single candidate. Preserve this ledger as historical evidence.

### Execution history (superseded by status above)
- Active 1 · Windows 43787aa98fcecc215a5ba575dcc1b98191a9ec88, run 50225280805, artifact 17199177518. Direct archive retrieval denied. Inspect inside Actions using source locations and counts only.
- Active 3 · 50274891897 at 1dbcffa, 12 jobs running at 10:34 UTC (14 min elapsed). Six executing, six building. No reliable ETA. Do not duplicate. Inspect all selections and evidence after completion.
- Queued 2, 4 · Inventory cs_list.cpp against acceptance, add tests and reconcile all outcomes.
- Blocked · Installed candidate and human acceptance remain separate. No product edits or release activity.
- Completed · Verified branch HEAD 5b780c3 and read governing documents. Resume with gh run list --branch windows/rc9-integration and inspect artifact audit job and shard status.
- 10:39 UTC · 50277436256 queued for regression inspection. All 12 jobs of 50274891897 reached execution. Static plan has 312 unique IDs (11 Android-only), 5,423–5,480 estimated seconds per shard, not an observed completion ETA. The inherited launcher can mask nonzero exits, skips and unanswered dialogs. Queue changed full campaign behind original using workflow concurrency, preserve both. Resume by inspecting handover-evidence and reconcile job logs for SHARD, CASE and U-06 records. No case is accepted from a green job alone.
- Step 2 active · Expanded S-Z04, S-F06/08, W-U01 and U-16/17. Portable controls cover CRLF, missing/duplicate selections, compound failures and missing results. Readiness reports 2,134 references, none missing. Native evidence pending.
- 10:41 UTC · d67d80c campaign 50278102023 pending behind 50274891897. No duplicate original run. See WINDOWS_RC9_COVERAGE.md for feature mapping and remaining manual checks. Inspect offline-results independently of the 312-entry manifest. No installer hash or human acceptance established.
- 10:43 UTC · 50277436256 confirmed 138 suite rows, 23 required failures plus v0810 exploratory. Individual logs are nested in test-output.zip. Reconcile nested checks with tests-run.log before classification.
- 10:50 UTC · Nested audit 50278726039 matched all 125 FAIL lines in test-output.zip to tests-run.log. 23 required failures plus one exploratory suite. Classifying in WINDOWS_RC9_TEST_FINDINGS.md. W-G01 on shard 8 failed the Gpg4win presence check. Run a focused independent recovery probe after hash and signature verification. Preserve both the original and the follow-up.
- Queue native focused m8, v0108a, v0700, v0950f/g, v0100h, ls3, sticky and storyarc. RC9 test changes cover the extra active selection, two UI languages and fallback, 15 built-ins, API 1.6 and removed Android-only file entries. Retain the full source writer scan, author language checks and unresolved release checks.
- 10:52 UTC · Step 1 complete. Machine comparison verified 125 distinct suite/line assignments across 24 failing suites. Two unresolved checks are explicitly classified. Windows development 50279806646 at b341e71 is executing. Shard 9 of the original run failed S-Z06 secret import, decryption and ZIP validation. Keep independent backup verification blocking until retested with native GnuPG.
- 11:25 UTC · 50279806646 completed in 34m34s. Seven focused suites passed. The other two retain seven release, AppImage and dictionary failures. The 10-minute Gpg4win setup timed out, so recovery did not execute. Isolate prerequisite before rebuilding. Original system run has 11 shard artifacts. Waiting for shard 1 before 50278102023 starts.
- 11:35 UTC · 50286109600 reproduced the embedded setup stall. 50286780039 successfully verified and extracted the same bundle and ran GnuPG 2.5.24. Run S-Z04/05, W-G01 and S-Z06 with this runtime in a separate focused run, plus v0990e, v0100h, setup and layout. Extraction does not verify installed Gpg4win discovery. Source-only AppImage checks on Windows replaced by Windows staging and startup probes and exact package inventory in both staged trees.
- 11:40 UTC · Original run 50274891897 finished after about 76 min. Audit job 155107415655 matched the 312 IDs and results exactly across all 12 shards, confirming CRLF handling. 276 clean records, 4 explicit encryption failures, 16 skips and 39 unanswered dialogs in 16 further cases. 46 messages collected across shards. Run 50278102023 underway on d67d80c since 11:36. 50286912962 on 3a04135 tests corrected GnuPG and layout prerequisites. Queue [dialog-tests] focused rerun for the 16 unanswered cases. Do not combine passes across builds as release evidence.
- 12:00 UTC · 50286912962 passed setup 13, layout 11, v0100h 49, v0990e 103 and four independent recovery cases, 72 checks. 50287670305 at 5656fe4 is running 16 focused dialog cases. 50278102023 still runs the earlier d67d80c with the original GnuPG environment and dialog handling. Inspect its reconciliation job plus shard 0 offline evidence independently. Follow-up fixes are diagnostic evidence only.
- 12:10 UTC · Dialog run 50287670305 finished 13 of 16 clean. Numeric evidence 50292110440 showed 2,001 items for 2,000 sections in 275,319 ms plus G2 freeze. Keep S-M02 failing for product triage. Retest S-C02 counting selectable formats and S-W04 avoiding replay after an observed dynamic action. 50278102023 shard 0 separately passed offline C-09, S-N03 and S-K01 (61 checks).
- 12:34 UTC · 50292309518 at 622c4e0 running. Eleven shards of 50278102023 finished. Verify the setup file hashes from 50286912962. v0100e dynamic label hash matched download-page exactly, and both files checked by v050 already contain the third-party source reference.
