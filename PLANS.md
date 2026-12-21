# Windows release execution plan

## Released 21 December 2026 10:32 UTC

[Windows 0.109.0](https://github.com/Shelin-boop/Quillbinder_Windows/releases/tag/v0.109.0) is published as the latest stable release. Main fast-forwarded to ebe1863. [Anonymous download verification](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50781181875) passed for the installer, signed checksum and committed signed feed. Main readiness, model and read-only reference jobs passed. Stop release automation. No additional signing or publication.

GitHub Pages was disabled at verification. Owner notified to enable main /docs. Verify hosted updates-1.json and updates-1.json.sig against docs after activation. Direct GitHub downloads work independently.

## 2026-12-21 10:32 UTC verified release files

All three draft assets verified against the signed Windows feed and checksum for v0.109.0. Release ID 491037946. See WINDOWS_RC10_INTEGRATION.md. No further production signing needed. Publish this draft only, verify anonymous asset downloads, and check Pages deployment separately. GitHub Pages creation denied by integration, owner notified.

## 2026-12-21 10:26 UTC production progress

- Owner approved final release including merge, production signing and publication. Build 50777345146 at 811fa2a passed. Signed input manifests completed via 50779814323 job 156703012234. Follow assembly, checksums and draft jobs in that run. Never repeat signing of completed inputs. One-time workflows retired from branch. Target source 5d6026f differs only in tests and presentation.
- Preserve exact signed feed bytes under docs, verify both signatures and full installer digest, fast-forward main after checking remote ancestry and publish v0.109.0. Verify public assets independently. GitHub denied Pages enablement (403), owner notified. Monitor Pages separately.

## 2026-12-21 10:10 UTC release execution

Owner approved Windows 0.109.0 final, production signing, merge and publication. Build the unlabelled Windows version with the production trust anchor. Keep signing separate, verify all artifacts and publish one full setup. Pages enablement API denied (403), owner notified. Do not duplicate the active production build.

## 2026-12-21 10:08 UTC Windows checkpoint

- Completed full offline rehearsal 50773505707 at 8934edf. Corrected the win-setup.sh arguments and removed references to absent legacy setup, core and partial-update files. Verified actual media bundle and remaining engine installs. 29 packages, 14 setup checks and 18 release checks passed. No release payload exported. Companion 50773505681 and local 41 checks passed.
- No duplicate rehearsal needed. Await owner authorization for production version, signing, merge and publication. Keep rehearsal key and build out of production. Rebuild with the unchanged production trust anchor after label approval. Isolate signing from builds, verify final outputs, then check authorized live Pages and release assets. Owner acceptance of networking does not change the physical evidence ledger.

## 2026-12-21 09:18 UTC Windows checkpoint

- At ca45d66 replaced reliance on equal package counts with an additional pre-assembly check of exact filenames, archive members, payload bytes, nested bundles and signatures against the application trust anchor. Native Windows run 50768234951 job 156664178445 passed the disposable-key round trip and rejected missing signatures, swapped names, changed nested payload and an untrusted signer. Local tooling 34/34 and distribution 7/7 passed. No production key used.
- On production approval keep original stage/packages intact and sign a separate copy. Pass both directories to win-release.sh, which runs the comparison before setup assembly. Actual production inputs remain untested. No active build or release. Pages disabled. Await owner decision on version, production signing, merge and publication.

## 2026-12-21 08:47 UTC Windows checkpoint

- In a disposable export of 8803405, clearing only APP_VERSION_LABEL_WINDOWS reproduced two offline feed errors caused by hardcoded RC10 fixture names. Updated fixtures to use the Windows CMake version and label. Reran tools 33/33 and distribution 7/7 under both RC10 and the empty label. These are offline checks. No production label change or new Windows build.
- Added bilingual setup guidance for test users. UpdateCheck.cpp compares numeric versions, so a 0.109.0 test build will not offer 0.109.0 final automatically. Keep the historical interactive test pinned to its original RC10 installer and digest.
- Await the outstanding final version, production signing, merge and publishing decision. Pages remains disabled. On approval follow the 08:18 packaging steps, then verify live assets and feed. No repeat signing of test feeds needed.

## 2026-12-21 08:18 UTC Windows checkpoint

- Completed Windows run 50754190647. Verified S-F11 30/30 and S-F13 29/29 on one runner. No repeat needed. Physical and public internet coverage remain distinct.
- Added offline draft generator and tested against generated Windows feed fixtures including altered bytes and incorrect tags. Local distribution 7/7 and tooling 33/33. See docs/release-presentation.md.
- No production signing, publishing or merging approval. Current Windows version 0.109.0-rc10. Confirm intended final label before building signed packages. Run win-release.sh with approved packages, verify setup and signed checksums, generate the full-only feed and render the bilingual draft. Pages disabled. Verify live URL after authorized deployment.

## 2026-12-21 08:09 UTC Windows checkpoint

- Signed offline feed verification completed on 50755640505 at 84c73c8. All three groups passed. No additional key use needed for this check. See WINDOWS_RC10_INTEGRATION.md.
- Public update URL depends on GitHub Pages, still disabled. No approval to sign production artifacts, publish or merge. Preserve separate live installer, hosting and signature checks.
- Supplemental run 50754190647 job 156617995359 is exercising Co-Op and takeover. Review its S-F11 and S-F13 summaries when complete. Owner networking acceptance stands.

## 2026-12-21 07:58 UTC Windows checkpoint

- Owner approved signed-update verification only. Fixed offline fixture signing job 156622461955 passed. No installer signing or public update. Removed temporary workflow after signing to restore development isolation. Local tooling 33/33. Distribution suite flagged the temporary workflow as expected and passed 7/7 after removal.
- Follow run 50755640505 job 156622500854 at 84c73c8. Verify production options OFF, trusted feed acceptance, altered and missing signature rejection and Windows installer selection. No duplicate signing while active. Live hosting, publication and merge remain separate.
- Follow supplemental Co-Op run 50754190647. Owner networking acceptance recorded.

## 2026-12-21 07:55 UTC Windows checkpoint

- One-time Windows job 156621125799 in run 50755224747 confirmed the repository signing secret parses and matches the embedded Ed25519 public key. Removed the temporary check. No signing, publication or merge. Await explicit signing approval before signed update verification.
- Continue supplemental Co-Op run 50754190647. Owner networking acceptance recorded below.

## 2026-12-21 07:51 UTC Windows checkpoint

- Owner granted networking acceptance. Keep per-scenario physical results distinct from acceptance. Continue 50754190647 for supplemental Co-Op and takeover coverage.
- Signing preflight found no GitHub environments or release workflow. Secret metadata access returned HTTP 403. Confirm availability of QB_SIGNING_KEY by name only and obtain explicit verification-only approval before signing. Prepare isolated signing and validation separately. No authorization to publish or merge.

## 2026-12-21 07:47 UTC Windows checkpoint

- Verified 10/10 peer sessions on 50749723482. No timeout recurred. See WINDOWS_RC10_INTEGRATION.md.
- Follow gh run view 50754190647 --json jobs,conclusion at 1ad1835. Review the Co-Op step for S-F11 and S-F13 case and verify counts. Diagnose any failing assertion number in tests/crashsafe/cs_livesync.cpp. This runs two app instances on one Windows host with loopback-only agent control. No physical checks replaced. YAML, Bash syntax and 33 local tooling tests passed.
- Physical networking coverage remains provisional. Signed update and owner acceptance pending. No release, signing or merge.

## 2026-12-21 07:16 UTC Windows checkpoint

- Both WAN suite logs verified. Peer diagnostic 50745486930 passed 49/49. Earlier timeout remains unexplained. See WINDOWS_RC10_INTEGRATION.md.
- Follow gh run view 50749723482 --json jobs,conclusion at 5d223e0. Verify ten independent sessions, each with five phases, 49 or more checks, clean exit and no failures. On a stall, locate the last phase and check number in the build log and trace tests/lsx_tests.cpp. No duplicate build. Local tooling 33/33 and YAML parsing passed.
- Physical S-F11 through S-F14 coverage remains provisional. Signed update verification and owner acceptance pending. No signing, publishing or merge.

## 2026-12-21 06:45 UTC Windows checkpoint

- Run 50741445905 job 156577572194 built the candidate and peer executable successfully. The Live Sync step timed out at 06:42:12 after 12 minutes before its local log was summarized. Root cause unknown. Printing was still running at 06:45. Inspect the finished job for wan1/2/3 audit and remaining results.
- Follow gh run view 50745486930 --json jobs,conclusion at 3a8231b. This single retry is serialized behind the first run. The workflow checks the relay executable, selects Qt's Windows runtime and streams numbered phases and check outcomes without peer data. Timeout 20 minutes. Require relay, Stop Sharing, clean child exit and zero failures. YAML parsed and 33 local tests passed. If stalled, map phase and check numbers to runConductor in tests/lsx_tests.cpp before another run.
- No device checks waived. Networking remains provisional. Signed update and final owner acceptance remain open.
## 2026-12-21 06:15 UTC Windows checkpoint

- Static readiness 50741270498 passed at edb5743. Local inventory found 2,134 resource references, none missing. Of 145 targets, 129 regular and 11 exploratory leave the separate system harness, two mobile tests, a D-Bus test and the Live Sync peer harness. Local Windows tooling tests passed 33/33 after the workflow edit.
- Follow Windows run 50741445905 at 04cc14c with gh run view 50741445905 --json jobs,conclusion. Inspect wan1/2/3 and the two-process qb_lsx_tests step including relay and Stop Sharing assertions. Fix failures before retrying. Avoid duplicate builds. Keep raw peer logs private.
- Local relay coverage cannot close physical S-F11 through S-F14. Owner audio and language passed. Signed update and owner acceptance pending. No signing, publishing or merge.

## 2026-12-21 05:45 UTC Windows checkpoint

- Playback kit rerun 50733777662 passed after the UTF-8 fix. Artifact 17410197142 and hosted counts are recorded in WINDOWS_RC10_INTEGRATION.md. No rebuild needed.
- GitHub reports Pages disabled. Removed the inactive site link from the draft. The main branch has the linked Quick Start and bug form. Restore the site link only after live verification.
- Owner audio and language passed. Network coverage S-F11 through S-F14 remains provisional. Signed update testing and owner acceptance remain open. No publication, signing or merge.

## 2026-12-21 05:15 UTC Windows checkpoint

- Owner reports physical audio and language passed. Networking appears functional. Clarify coverage of S-F11 local Co-Op, S-F12 internet invitation and join, S-F13 takeover and reconnection, and S-F14 online sync with Read Aloud. Do not ask for repeat tests already confirmed.
- Run 50730429152 completed the focused m11 build but the isolated kit rejected the checksum manifest before launching. Replaced platform-specific formatting with explicit UTF-8 output and verified the format locally. Follow run 50733777662 at bc76381 for kit smoke and upload. Avoid duplicate builds. Keep signed update and final acceptance separate.

## 2026-12-21 04:48 UTC Windows checkpoint

- Active focused Windows build 50730429152, job 156542991837, commit 7c4db37. Do not duplicate. The exchange kit lacked the m11 executable. This build stages a separate windows-device-playback-test artifact with both media packages, five samples, Qt runtime, checksums and an isolated launcher. Local tooling 33/33, distribution tests 7/7 and shell syntax passed. No product feature changes.
- Inspect the build, staging, isolated smoke and upload steps. Verify artifact digest, expiry and smoke counts before linking. If a packaging dependency fails, inspect the failing step and correct the kit. Updated tests/interop/DEVICE_CHECKS.md in the branch supplements the older instructions embedded at build time. Hosted checks cannot close physical audio or listening. Check both installed decoders independently. Human EN/DE, authorized network and signed updater checks remain open. No signing, publication or merge without explicit acceptance.

## 2026-12-21 04:19 UTC Windows checkpoint

- Installed damaged backup handling passed both 50726908200 (plain) and 50726908216 (encrypted). See WINDOWS_RC10_INTEGRATION.md. All 33 local tooling tests passed. No active build. The runner listing returned HTTP 403 and no device, playback or acceptance artifact names matched in the latest 100 entries. Device availability is unverified.
- Next inspect whether the device kit contains a runnable m11 suite, required media fixtures and both backends. Prepare missing test materials where authorized. See tests/interop/DEVICE_CHECKS.md. Keep real playback, authorized peers, online voice, human EN/DE and signed updater acceptance open. Do not sign, publish or merge without explicit acceptance.

## 2026-12-21 03:51 UTC Windows checkpoint

- Encrypted in-app restore after upgrade passed 50723462700 and 50723723583. Independent wrong passphrase, unrelated key and truncated copy checks passed on all five encrypted inputs. See WINDOWS_RC10_INTEGRATION.md. All 33 local tooling tests passed. No active build or matching physical device results in the most recent 100 artifact names.
- Next verify installed restore failure handling on a disposable damaged backup and preserve the source project. Maintain physical audio, EN/DE human checks, authorized network peers, online voice and signed updater gates. No signing, publication or merge without explicit owner acceptance.

## 2026-12-21 03:22 UTC Windows checkpoint

- Run 50720405314 passed installed in-app restore from a plain automatic backup. All three archived documents matched and the original retained its newer edit. See WINDOWS_RC10_INTEGRATION.md. No application change or active build.
- Next review installed encrypted restoration through the same command and available physical device results. Keep physical playback, human EN/DE review, authorized peer tests, online voice and signed automatic update acceptance open. No signing, publication or merge without explicit owner acceptance.

## 2026-12-21 02:51 UTC Windows checkpoint

- Native run 50716882283 passed normal first-start privacy disclosure, update opt-out persistence, English to German menu change, two automatic ZIP comparisons and reopening with the original path unavailable. See WINDOWS_RC10_INTEGRATION.md. Local Windows tooling tests passed 33/33. No active build.
- Next exercise the installed Restore From Backup command on disposable data (src/ui/MainWindow.cpp restoreBackupGo) and verify separation from the original. Leave physical playback, human EN/DE review, authorized peers, online voice and signed update acceptance open. Signing, publication and merging require explicit acceptance.

## 2026-12-21 01:49 UTC Windows checkpoint

- Run 50709848517 passed visible English and German setup and offline full-only feed checks against the archived development installer. The 33 local tooling tests and win-release.sh syntax check passed. No active build. See WINDOWS_RC10_INTEGRATION.md.
- Next check first-start app UI with normal dialogs and test offline preferences on a disposable installation. Keep physical audio, authorized peers, online voice, human EN/DE review and signed automatic update open. The release script expects externally signed packages. No signing, publication or merge without owner acceptance.

## 2026-12-21 01:23 UTC Windows checkpoint

- Cross-version encrypted portable upgrade passed 50706831720. Both installed versions verified, 221 paths and hashes preserved, encrypted project reopened and both exports recovered all documents and backup before and after. See WINDOWS_RC10_INTEGRATION.md. The workflow uses archived RC9 results expiring Dec 25 and the RC10 installer expiring Dec 27. No build in progress.
- Next inspect remaining Windows acceptance evidence, especially the signed updater preflight and user-facing setup language checks. Keep human EN/DE review, physical audio, authorized network peers and online voice open. No signing, publishing or merging before explicit acceptance.

## 2026-12-21 00:53 UTC Windows checkpoint

- Installed key wizard passed 50703196296. Full wizard to project encryption to backup recovery passed 50703581916. See WINDOWS_RC10_INTEGRATION.md. Both private exports independently recovered all three files directly and through both backup encryption layers. No product changes or active builds.
- Next review remaining release evidence and prepare cross-version portable update checks with an approved prior Windows artifact if available. Keep device playback, human EN/DE review, authorized peers, online voice, signed update and final candidate validation open. Explicit acceptance remains required for signing, publishing and merging.

## 2026-12-21 00:19 UTC Windows checkpoint

- Installed manuscript recovery and GnuPG index input passed 50699602873. Normal desktop unlock and persistence across processes passed 50699826086. Both runs verified backup recovery and byte comparisons with each disposable recipient. See WINDOWS_RC10_INTEGRATION.md. All 33 local Windows tooling tests passed. No application changes or active builds.
- Next use a separate disposable installation for key wizard exports. See src/ui/EncryptionPage.cpp KeyWizard and tools/windows-installed-manuscript.py. Keep generated secrets and recovery words off logs and artifacts. Preserve device audio, human EN/DE walkthroughs, authorized peer and online voice checks, signed update and final candidate verification. Signing, publication and merge still require explicit acceptance.

## Current RC10 feature freeze, 2026-12-20 19:06 UTC

Windows bug fixes and retesting are authorized throughout the feature freeze. Earlier restrictions on product fixes are superseded. Preserve the existing feature set, baseline, privacy and release acceptance requirements.

- 23:48 UTC. Installed encrypted backup creation and independent recovery passed 50696541170 and 50696698159 with supported GnuPG recipients on development setup 4bee0cc. Both isolated exports verified both ZIPs against pinned originals and rejected wrong passwords and truncation. No active build at checkpoint. Next extend tools/windows-installed-backup.py and windows-archive-install.yml on a separate synthetic copy for encrypted manuscript writes and reverse GnuPG input. Inspect src/ui/ProjectCryptoUi.cpp unlockDialog and src/core/crypto/ProjectCrypto.cpp accessFor. Key wizard exports, final signed candidate, device playback, human EN/DE, authorized peers and online voice remain open. Keep passphrases and exports local to ephemeral runners.
- 23:17 UTC. Portable repairs passed in 50693379133 and native synthetic Gpg4win verifier passed in 50693616443. Next use the installed development application on an ephemeral Windows runner to exercise EncryptionPage with synthetic writer and recovery exports. Feed the original bytes, installed encrypted manuscript, encrypted ZIP and two disposable key/password pairs to verify() in tools/windows-recovery.py without publishing any data. Verify reverse interoperability separately. Retain final signed candidate checks, human EN/DE, playback, authorized peers and online voice gates. No active build at checkpoint.
- 22:24 UTC. Full regression 50677950250 passed all 140 suites on 4bee0cc. Recount 50687359531 verified 9,826 passes, zero failures, 25 skips and isolated the matching development installer. See WINDOWS_RC10_INTEGRATION.md for its hash and download. Unsigned production check 50684229056 passed on a99793b with 75 staged files and both test options disabled.
- 22:50 UTC. Installed project timeout resolved in test infrastructure. See WINDOWS_RC10_INTEGRATION.md for runs 50690685766 and 50690789147. All eight cycles passed. All 33 local Windows tooling tests passed. No application change. Next extend installed testing to encrypted backup and recovery with synthetic data and Gpg4win. Retain physical playback, human EN/DE acceptance, authorized peer and online voice checks. No signing, publication or merge without owner acceptance.

- 21:47 UTC. Real-model run 50674684200 succeeded. All four Qwen jobs verified 21 voices each with 55 passes and no failures or skips per worker. Together with 48 Pocket and Phonon voices, all 132 passed sound and loudness checks. Physical playback remains pending.
- Production configuration check 50684229056 on a99793b is pending behind full regression 50677950250. Inspect the latter for native drag results and the former for release-mode compilation, staged packages, self-test, flags and payload scan. The check intentionally keeps production outputs on the ephemeral runner. No signing or publication. Local checks passed 33 tool and seven distribution tests.

- 21:16 UTC. Archived installer verification 50680963644 passed for f79ab02. See WINDOWS_RC10_INTEGRATION.md for the exact download, hash and scope. All five real-model suites passed on build job 156366502908, including 48 voices. Inspect workers 156379485528, 156379485541, 156379485546 and 156379485622 for 21 verified voices each with zero failures and skips before reporting the complete voice inventory.
- Full regression 50677950250 on 4bee0cc is still testing. Inspect the m6 and v020 results plus any DRAG lines. Keep installer hashes distinct. The focused archive passed two silent installations, but installed encryption, human EN/DE review, device playback and peer checks remain pending.

- 20:17 UTC. Eleven completed shards in 50667220274 cover 294 unique cases, excluding three additional offline checks. 278 clean and 16 explicit skips (11 Android, Linux S-F15, Windows S-F11–14). U-16 passed all 32 assertions on shard 6. Shard 1 has 18 cases outstanding. Inspect the final reconciliation job and append its CASE rows to WINDOWS_RC10_CASES.tsv only after checking all IDs and assignments.
- Full regression 50667217949 remains active. Separate model run 50674684200 on f79ab02 has identical application and packaging sources to 76cc48c. It includes the updated native drag diagnostics, handwriting and speech models, voice workers and an independent archive check. Inspect each job and retain distinct installer hashes. Local tests passed 33 tool and seven distribution checks. Physical playback, installed checks, peer and human evidence remain outstanding.

- 20:48 UTC. Revision 76cc48c passed both daily counter probes and reopened-copy checks in 50667217949. Archive verification 50677965907 independently matched both edits. System run 50667220274 had 296 clean cases and 16 skips (11 Android, one Linux, four external Windows S-F11–14). U-16 clean. Ledger updated.
- Full recount 50677886474 reported 9,823 passes, 25 skip markers and five m6 failures. Only the full campaign has reproduced this drag issue. Full run 50677950250 on 4bee0cc moves m6 first, retaining every assertion. Check DRAG diagnostics and totals. Real-model run 50674684200 passed its focused regression and history steps and is testing models. Review all workers and archive separately. Both runs use unchanged application sources. Device checks remain open.

- 19:48 UTC. Full regression 50667217949 on 76cc48c is executing. Six completed system shards (0, 5, 8, 9, 10 and 11) had only explicit skips, including pending S-F12/13. All three firewall-isolated cases passed. Six shards and aggregate reconciliation remain pending.
- Earlier 0743cf1 regression 50658801505 and independent recount 50671536995 reported 9,823 passes, five m6 failures and 25 skip markers in 140 suites. Both old history probes recorded zero. Archive logs could not distinguish drag preconditions from input failures. Updated the test helper to emit fixed labels to stdout without weakening mouse checks. All 33 local tool tests passed. If the corrected full campaign repeats m6 failures, run a focused diagnostic with m6 and v020 on the latest branch and inspect DRAG lines. Do not count an isolated pass as full acceptance.

- 19:18 UTC. All 12 system shards on 76cc48c were building. Full regression 50667217949 is pending behind 50658801505 (0743cf1, printing stage). Inspect the prior run for any independent failures once its logs are available. Do not duplicate these builds.
- Recount 50668472410 verified the earlier bf5aceb archive digest and reproduced its nine failures across four suites, with 9,818 passes and 25 skip markers across 140 suites. This failed comparison run is historical. The four suites subsequently passed in isolation. For 76cc48c, use the updated tools/windows-regression-audit.py against the archived results after confirming the source SHA. Check the skip counts separately from the pass total. All 32 local tool tests and seven distribution checks passed.

- Revision 76cc48c restores the daily baseline from pre-edit totals and any saved same-day contributions. The reopened-copy check also exercises research additions and removal. Local checks passed (31 tool tests and seven distribution checks).
- Follow system run 50667220274 and full regression 50667217949 on 76cc48c. Check all suite and installer outcomes, exact daily deltas, reopened research checks and aggregate system results. Resolve further bugs directly. Prior run 50658801505 uses the unfixed revision and can supply comparison evidence only.
- Installed device tests, real audio, peer/online verification and human review remain open.

## Historical validation notes, 2026-12-20

- 18:47 UTC. Archive comparison 50665245588 job 156336831098 failed its history assertion on both saved Windows projects from 50655553545. Source revision and original index matched. Both manuscript deltas were +2 words and +11 characters, while December 20 history showed zero for all counters. December 19 was unchanged in both. The returned project started with a zero row for December 20, so this establishes a lost increment. The earlier date-adjusted probe separately establishes loss of existing nonzero counts.
- Full Windows run 50658801505 is still executing. Review its native same-day and next-day results, regression audit, setup and layout independently. No rebuild was needed for the archive comparison. The stricter probe still needs a native run on an approved corrected build. No product edits or release actions.

- 18:16 UTC. Independent archive audit 50661846389 job 156326172408 verified all four logs from 50655553545 (213 passes, no skip markers) and the archived full setup SHA-256 fac41d2024022ca94b6e00368e625ad50b9a9e6cb61dda3f27e32d3f09e95a79. This does not clear the history failure.
- Full regression 50658801505 job 156316843634 is still building and testing 0743cf1. Inspect the end-of-run audit and both history probes when complete. The next native build must also exercise the updated probe that compares daily totals against the exact saved draft delta. Local tests now reject partial and double counting (31 tool and 7 distribution checks passed). Product correction remains pending approval.

- 17:47 UTC. Run 50655553545 job 156306625709 passed 213 assertions across v0940b (69), v0990m (40), v0100h (49) and m6 (55). Setup passed 14 and layout passed 10. The audit confirmed four suites with zero failures. The only failed step was the same-day history probe. Its synthetic project reopened with the edited text intact, but draft/other words and characters changed from (7, 6, 40, 39) to (0, 0, 0, 0).
- Confirmed blocker on a fresh Windows project copy. DocumentStore::recount overwrites the old item totals before Project::recordHistory initializes a missing daily baseline. The latter subtracts the just-recorded totals from themselves and replaces today's existing row. Product changes await approval. Preserve prior same-day contributions and count the first edit, including on a new day. Test fresh and existing profiles, repeated saves and reopening.
- Full native regression 50658801505 on 0743cf1 includes independent same-day and next-day probes. Inspect the suite audit, setup digest and both daily totals separately. Local 30 tool tests and 7 distribution checks passed. No device, signing, publication or merge clearance implied.

- 17:17 UTC. U-16 repeatability run 50652114666 job 156295896458 passed three fresh fixture attempts, each 32 passes, zero failures, rc and verify zero. Keep original failure in the campaign ledger.
- Full regression 50642930314 on bf5aceb failed. Audit job 156267089213 counted 140 suites with nine failed assertions. v0940b (1) and v0100h (2) inspected retired packaging commands, v0990m (1) assumed an in-place update on Windows, and m6 (5) failed three native drag gestures and two resulting state checks. Setup digest 7b51c4d0ea57576a9003e9c93d056de62f8678d41437bfe97264819790d82e59 belongs to the failed development run only.
- Active recheck 50655553545 on a34d016 covers those four suites, layout and setup. Local tool and distribution tests passed 28 + 7. Inspect build, regression audit and same-day probe separately. For m6 inspect the archived drag preconditions if needed. The synthetic probe changes only the fixture date and compares all four daily counters after an edit. A failure remains a defect, even if the suites pass. No product code changed. Installed device checks, peer tests and owner acceptance remain outstanding.

- 16:45 UTC. Full system run 50642969513 failed. Reconciliation job 156292250044 confirmed all 312 selections and results exactly once. WINDOWS_RC10_CASES.tsv preserves both campaigns. Of 295 clean, 16 skipped and one failed case, only U-16 changed from the prior campaign. Skips comprise 11 Android cases, Linux S-F15 and pending Windows peer/online cases S-F11–14. Separately, firewall-isolated C-09, S-N03 and S-K01 passed 60 assertions without skips.
- U-16 on 5df7ee0 passed 32 checks with zero failures in job 156286701435, run 50649174861. Timing remains a hypothesis. Inspect three independent fixture attempts in focused run 50652114666 (bde7c99), then review the full regression logs from 50642930314, still executing. Preserve original failures. Device and history checks remain open.

- 16:17 UTC. Native regression 50642930314 and system run 50642969513 still active. Eleven system shards finished. Ten Android cases and S-F11 through S-F15 reported skips in reviewed logs. Shard 6 returned four real U-16 assertion failures. Archive inspection 50649089957 confirmed Options Tab 1–4 failed while button naming and all eight Project Settings and Compile checks passed. Root cause unconfirmed.
- Focused diagnostic 50649174861 on 5df7ee0 checks native modal activation and Options identity without forcing keyboard focus or removing assertions. Check its case result, shard 1 and the full campaign reconciliation next. If U-16 fails again, inspect its case.log with the restricted output pattern in windows-focus-evidence.yml. A single successful rerun cannot establish stability. Device checks and history investigation remain pending.

- 15:45 UTC. All 12 system shards reached execution and regression is running. Local Python discovery (tools/test_windows*.py) found three obsolete fixture errors. After aligning with source comparison and the Windows-only setupFull contract, 28 tool tests and 7 distribution tests passed, including rejection of legacy ZIP evidence and two feed refreshes preserving revocations. Test-only changes leave bf5aceb product binaries unchanged. Next inspect both native runs below, including the aggregate system audit and any skip markers.

- Active on bf5aceb. Use `gh run view 50642930314` for full Windows regression and `gh run view 50642969513` for all 12 system and usability shards. All shards started. Inspect failed steps, reconcile all suite logs and skips, collect the setup digest and compare the installer under test with the proposed release. Do not duplicate queued work.
- Completed. The duplicate variable in run 50624793990 was corrected. Run 50631608677 passed including independent archive verification. The archive job reported 738 passes, zero failures and one skip marker across the ten suites it listed. Its sole full installer offer was 0.109.0 rc10, 83943286 bytes, SHA-256 aadacda1bad7f5e13b2ad323e2f91e2b7a3e27a88c2355a7660576870c1df01e. This is a development artifact.
- Pending. Verify the installed candidate, resolve the same-day counter finding, complete the device and peer checks below, and review privacy, signing and publication requirements before release. Earlier status snapshots below refer to prior runs.

## RC10 step 2 — external verification pending

Frozen product code remains at 496e581. Work is confined to Windows test infrastructure, synthetic fixtures and evidence. See [the step 2 review](WINDOWS_RC10_INTEGRATION.md) and [external device checks](tests/interop/DEVICE_CHECKS.md).

- Completed the synthetic exchange through the final Linux reopen. Digests verified in 50570283489 and 50574169651. The daily history change is open for investigation.
- Windows run 50570112275 passed locked files, key imports, PDF printing and recovery but could not compile v0100f. The Windows SDK macro collision was corrected in f835c76. Run 50571102620 was stopped before repeating that known error and 50571029081 was superseded while queued.
- Corrected run 50574064357 passed 16 focused suites. Run 50586004681 passed 17 focused suites plus all five real-model suites, including 132 voices. Both independent archive checks passed. Thirteen of 31 historical regression markers now have evidence.
- Resume with [device checks](tests/interop/DEVICE_CHECKS.md) and the installer and kit linked in [the evidence](WINDOWS_RC10_INTEGRATION.md). Verify the EXE digest first. On an isolated Windows machine with working audio, use the same f57f747 checkout and run `bash tools/windows-dev-build.sh audio-results m11` in the configured MSVC/Git Bash environment. Inspect m11.txt inside test-output.zip for the clean summary, both backends and zero SKIP lines. The 18 missing playback results cannot be inferred from generated audio.
- Collect installed encryption and human English/German evidence, complete the same-day history check on intact copies and coordinate authorized peers for S-F11/12/13 and online voice case S-F14. The 11 Android cases and Linux AppImage S-F15 remain outside Windows scope. If artifacts expire, rebuild the frozen revision and record its new digest before device testing.
- The earlier focused campaign finished. No baseline change, signing, publication or main merge. Keep the history finding open for the next authorized product review.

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
