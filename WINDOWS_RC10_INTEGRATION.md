# Windows RC10 verification

## Full installer rehearsal, 21 December 2026 10:08 UTC

[Windows run 50773505707](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50773505707/job/156681946548) took 19m33s. A disposable test key replaced the trust anchor only in the runner checkout for an offline production-configuration build. The run staged 29 packages, verified signed contents, rejected an unsigned package, installed the media bundle and AI, handwriting and voice engines, and passed first start. All 14 setup checks and 18 release checks passed. The single RC10 installer checksum, local feed and bilingual draft matched. Only test fonts were retained. This rehearsal used no production signing key and produced no distributable release.

## Co-Op and takeover, 21 December 2026 08:18 UTC

[Windows job 156617995359](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50754190647/job/156617995359) at 1ad1835 exercised two application instances on a single runner. S-F11 Co-Op passed 30 checks in 56 seconds. S-F13 takeover and reunion passed 29 checks in 141 seconds. Both returned case and verification exit codes 0 with zero failures or skips. Keep the original system ledger intact. These supplemental results do not attest to separate physical computers or S-F12 and S-F14.

## Production Windows update verification, 21 December 2026 08:09 UTC

[Isolated signer](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50755640505/job/156622461955) signed a fixed, offline-only fixture under verification approval. No checkout or artifact export in the signing job. The fixture used verification.invalid and a synthetic digest. The one-time workflow was removed at 1f21050.

[Windows verification job](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50755640505/job/156622500854) at 84c73c8 built the production configuration with tests and test switches OFF. The probe linked against qbcore and passed raw and Base64 signature acceptance, rejection of changed JSON, changed signature and missing signature, and selection of the full setup for 0.108.0 with no offer for 0.109.0. No production installer or live feed was signed. No live download, UI installation or publication occurred. The configured Pages route remains disabled.

## Networking acceptance, 21 December 2026 07:51 UTC

Owner granted networking acceptance, superseding the earlier provisional status. No additional device-specific results were supplied for S-F11 through S-F14. Retain their original test records. Signing, publishing and merging are separate decisions.

## Windows Live Sync repeatability, 21 December 2026 07:47 UTC

[Run 50749723482](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50749723482/job/156603754941) at 5d223e0 completed ten fresh sessions on one Windows runner. Each session logged five phases, 49 passes and exit 0, including relay connection, Stop Sharing and clean peer shutdown. All 490 repeated assertions passed. The three WAN suites passed 31, 60 and 80 checks with no failures. The original timeout did not recur and its cause remains unknown. This is local relay evidence only.

## Windows Live Sync, 21 December 2026 07:16 UTC

[Diagnostic run](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50745486930/job/156591771873) at 3a8231b passed all 49 peer checks in five phases from 07:06:31 to 07:06:36 UTC, exit 0. Two processes on one hosted Windows machine paired, exchanged edits in both directions, used the local test relay, stopped sharing and shut down cleanly. The WAN suites passed 31, 60 and 80 checks respectively with zero failures on both this run and 50741445905. The latter timed out in the separate peer step after 12 minutes. The rerun changed the test environment and diagnostics. It does not establish the cause of the timeout or verify physical devices, public internet connectivity or simultaneous Read Aloud.

## Playback kit verification, 21 December 2026 05:45 UTC

[Run 50733777662](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50733777662/job/156553541625) at bc76381 passed checksum validation and isolated startup after the manifest fix. Exit 0, 62 passes including child output, 18 sound-dependent skips on the hosted runner. The earlier regression audit counted only 44 direct PASS lines for m11. These counts overlap. Device results are recorded separately below.

[Playback test ZIP](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50733777662/artifacts/17410197142), 44,952,671 bytes, expires 28 December 2026 05:33 UTC. GitHub SHA-256 `6014b38b8f97522978212727e48970430cf632b60ef96b2862d04d870f2ed17b`. Internal test use only.

## Owner device report, 21 December 2026

The owner reported that physical audio and language checks passed and networking appeared to work. Record audio and language as owner-reported passes. The report did not identify a build, individual decoder counts or specific network scenarios. Keep the hosted m11 skip count separate. Networking is provisional pending identification of the scenarios exercised. No signing, publication or merge decision was included.

## Damaged backup rejection and retry

[Plain ZIP run 50726908200](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50726908200) and [encrypted ZIP run 50726908216](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50726908216) exercised the installed Restore From Backup command on disposable projects. The harness moved the valid archives aside and presented copies missing their final ten bytes. Both runs confirmed the explicit failure message, unchanged index and document hashes, continuing source lock and absence of a partial restored folder. The harness then returned the originals to the backup folder. Both restores succeeded in the same application sessions. The plain case preserved a newer edit. Both independent key exports recovered the encrypted restored documents and both archives. These checks cover truncation on development builds.

## Installed encrypted restore after upgrade

[Run 50723462700](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50723462700) upgraded the disposable 0.108.0 installation to 0.109.0, created another encrypted backup, invoked Restore From Backup and opened the restored project separately. The original lock cleared, the restored project acquired and released its own lock, and the restored encryption marker retained both recipients. Gpg4win independently recovered all three restored manuscripts and both encrypted backups with each wizard export. The three documents matched the pinned originals directly and inside both archives.

[Run 50723723583](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50723723583) repeated that workflow and checked the three restored manuscripts and two archives in fresh GnuPG stores. An unrelated key failed for every input. Both exports separately rejected incorrect passphrases and copies missing the last ten bytes. All five files were unchanged after testing. These negative cases concern GnuPG behavior. The application restore used the valid backup. Both runs used development installers on hosted Windows.

## First start, update preferences and independent backup reopening

[Run 50716567821](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50716567821) and [run 50716882283](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50716882283) exercised the archived development installer without suppressing startup dialogs or update checks. The English privacy notice named GitHub and the internet address. The test disabled automatic checks, chose a Unicode backup path and selected German. File and Edit changed to Datei and Bearbeiten on the next launch. The app recorded the opt-out and no check or feed timestamp. This is a settings check without packet capture.

Both automatic ZIP backups passed integrity checks and contained all three original Markdown documents. The second run extracted the latest backup with Windows Expand-Archive, moved the synthetic original out of its expected location and opened the recovered root index with session restore disabled. The installed app acquired and released the recovered project lock, exited cleanly and preserved all three document hashes. This covers independent extraction. Human translation review remains separate.

[Run 50720405314](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50720405314) also exercised File > Back Up > Restore From Backup in English with normal dialogs. After the extraction test, the harness moved that copy aside before returning the original to its path to avoid a backup ID conflict. It appended a newer edit to one original document, selected Restore and Open, verified the complete restoration message and selected Open Restored Project. The original lock cleared and the restored copy acquired its own lock in a separate folder. After clean shutdown all three recovered files matched the archived revision and the original documents retained their newer hashes. This test used plain automatic backups on the archived development installer.

## Visible setup and offline update feed

[Windows run 50709848517](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50709848517) used the archived 4bee0cc development installer. With each language selected by command line, UI Automation matched localized text and an enabled navigation button on the welcome, destination and completion pages. Keyboard navigation completed both installations into separate Unicode paths and both contained quillbinder.exe. Human language, typography and layout acceptance remain open.

The same run used a disposable copy under the RC10 release filename. The offline test feed matched the 83,948,160-byte installer digest and size, Windows runtime win64-qt6.12-msvc-r2 and setupFull name. Neither legacy program field was present. The feed used a fixture repository and tag. No signing, hosting or client update was performed. Release verification must regenerate the feed from the final staged installer and retain verified prior security metadata.

## Cross-version encrypted portable upgrade

[Windows run 50706831720](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50706831720) verified the archived RC9 results digest from 50286912962 (artifact 17223253458, expires December 25). The full 0.108.0 installer SHA-256 was `7460ea194d0efa1379311d53ba09801c3579fbba33c4417b32a4fb4fa37274df`. The installed version was checked before and after installing the archived 4bee0cc full 0.109.0 setup into the same folder.

The RC9 wizard generated both keys, encrypted the project and created a backup. All 221 files across portable data, the external project, exported keys and backup kept their paths and hashes through installation. RC10 opened the original encrypted project without session restore and closed cleanly. Both exports independently recovered the three original documents directly and through both backup encryption layers before and after upgrade. RC9 retains the original index name, so conversion was checked using encryption.json. This covers an English manual installer upgrade with development builds. Signed automatic update acceptance remains open.

## Installed manuscript recovery

[Windows run 50699602873](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50699602873) used the archived 4bee0cc development setup and a separate synthetic copy with an interrupted encryption marker. GnuPG encrypted the project index for two disposable recipients. The installed application loaded the project with the writer export and a temporary test store, completed encryption of the three previously plain manuscript files, released its lock and cleared the conversion marker. Separate Gpg4win key stores recovered each file with each recipient and compared the result byte for byte with the pinned originals. Each recipient rejected an incorrect password for the first file and truncated copies of all three files. This covers the supported Ed25519/Cv25519 fixture and simulated interruption.

[Run 50699826086](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50699826086) repeated the conversion and then launched the installed app twice with the test key store and test wallet passphrase unset. Desktop automation supplied the disposable writer password through the Unlock prompt only in the first process. The next process reopened without password input. Both acquired and released the project lock and exited cleanly. Independent manuscript recovery passed again after both cycles. This demonstrates persistence on the Windows runner without inspecting the underlying store.

## Installed backup recovery

[Run 50696541170](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50696541170) tested the archived development installer with two nonexpiring GnuPG Ed25519/Cv25519 public recipients. The harness provisioned the portable public ring, backup settings and encryption marker directly in a synthetic project. The installed English setup produced encrypted ZIPs before and after same-version repair. Gpg4win recovered both archives separately with the writer and recovery exports in isolated key stores. Each contained all three matching Markdown files. The German installation remained a plain control. The earlier RSA fixture in 50696487478 failed the encrypted backup requirement and was replaced with supported key types.

[Run 50696698159](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50696698159) repeated the check against the original pinned checkout. Both recipients recovered exactly two archives with three matching documents per archive. GnuPG rejected an incorrect passphrase for the first archive in each fresh key store and rejected both archives with the final ten bytes removed.

## Installed wizard exports

[Windows run 50703196296](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50703196296) drove the installed English Create Keys wizard in a disposable installation, completed the two-word challenge and verified both key pairs and README. [Run 50703581916](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50703581916) repeated the wizard, enabled encrypted project storage in Options, made a backup through Ctrl+Shift+B and closed cleanly. Each exported private key was imported separately into a temporary Gpg4win store. Both recovered the three installed Markdown documents and the three encrypted entries inside the encrypted ZIP. Every comparison used the original pinned fixture bytes. The earlier 50703393654 comparison omitted the inner decryption documented in tests/v0990f_tests.cpp. Only the verifier changed. No keys or phrases were uploaded as artifacts.

The wizard test used the 4bee0cc development installer. Final candidate verification and human walkthroughs remain required.

## Recovery verifier qualification

[Windows run 50693616443](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50693616443) passed with native Gpg4win using synthetic data generated by GnuPG. Each private export was imported into a separate temporary key store. Both recovered matching manuscript bytes directly and from the ZIP. Wrong manuscript passwords and truncating ten trailing bytes of either ciphertext led to failures as expected. An earlier local midpoint cut could produce an empty output with a successful process status, so status alone cannot establish recovery. Compare actual plaintext bytes. See installed backup evidence above for subsequent application coverage.

## Same-version portable repair

[Run 50693379133](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50693379133) reinstalled the verified development setup after moving qwindows.dll out of each disposable installation and adding a dummy obsolete package. Both English and German setups restored the exact plugin, removed the obsolete package and retained matching paths and SHA-256 digests for 201 portable data files and eight external project files per installation. Each repaired application reopened the folder without restoring the session and exited cleanly. See the cross-version run above for upgrade evidence.

## Installed project cycles on 4bee0cc

Run 50690525085 traced the startup wait to the bundled component notice in src/core/Addons.cpp. The Windows harness now accepts only the expected success text with a single OK button. Unexpected message boxes fail the test.

[File reopening](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50690685766) and [file then folder reopening](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50690789147) verified the development setup digest below. Each run installed both English and German setups with matching 79-file manifests and passed startup self-tests. All eight desktop cycles acquired the synthetic project lock, closed cleanly, released the lock and preserved three document hashes. Folder launches used --no-restore. Each pair shared a Windows user profile. Silent setup language selection and automated project loading leave human translation and first-run walkthroughs outstanding.

## Unsigned production configuration

[Run 50684229056](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50684229056) passed on a99793b. The staged archive passed integrity checks with 75 files, no duplicate names or prohibited extensions. Both test build options were off and the executable contained none of the three tested switch strings. Executable SHA-256 was `db64301cc2081c4cf145f1623f0e0485304ddc09124ad7c1f4e1e1bcf7bbd3e8`. This check exported no distribution files. Recheck the final signed package separately.

## Full regression on 4bee0cc

[Windows regression](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50677950250) and [independent archive recount](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50687359531) agree on 140 suites, 9,826 passes, zero failed assertions and 25 skip markers. The same native m6 gestures passed when scheduled first on a fresh desktop. The run also passed v020, all 14 setup checks, 10 layout checks, both daily history checks and the single full-file update offer check.

The skips include five real-model checks covered by the separate f79ab02 build and two native print checks covered by S-C05 and U-05. The remaining 18 m11 checks require working audio output. Keep these evidence sources separate.

[Development installer for device testing](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50687359531/artifacts/17390766487) expires December 27. ZIP SHA-256 is `085374a6b2725100dfa7635f1cca120820e7cf7c88c742325ca78f6062e300cf`. The 83,948,160-byte setup EXE has SHA-256 `9fbb8b3c4e82b17a55d8c7b65cf68a84455c601fb55af83bcddc116896e89869`. This test build has development switches enabled.

## Windows development installer f79ab02

[Development installer ZIP](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200/artifacts/17386894008) expires December 27. The ZIP SHA-256 is `960ce19eccf37b31dde383574949d3b8916327b458460a140def838d4aa73808`. The enclosed EXE is 83,950,203 bytes with SHA-256 `70d7d9593b40664b1dbe59500e675ba9fcce70c7c7080cd294cfa53d4ddc9ca1`.

[Fresh Windows installation](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50680963644) verified the EXE digest before execution. Silent English and German setups produced matching relative paths and hashes for all 79 files. Both installed startup self-tests passed. The filename screen found none of the specified debug or key file extensions. This limited screen leaves the full privacy review and interactive language checks open.

[Focused Windows build](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200) recorded 1,296 passes in 19 suites with five model skip markers. Each corresponding model suite later passed with real data on the build worker. Native drag suites m6 and v020 passed 55 and 121 checks. Native printing S-C05 and U-05 passed 37 checks. Recovery S-Z04, S-Z05, W-G01 and S-Z06 passed 72 checks. Separate installed and device tests are still required.

### Voice coverage on f79ab02

All 132 voices passed both automated sound and loudness checks. The build worker covered 48 Pocket and Phonon voices. The four Qwen workers each verified 21 voices across seven languages with 55 assertions, zero failures and zero skips per worker.

| Model | Male voices | Female voices |
| --- | --- | --- |
| Qwen 1.7B | [21 verified](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200/job/156379485528) | [21 verified](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200/job/156379485541) |
| Qwen 0.6B | [21 verified](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200/job/156379485546) | [21 verified](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50674684200/job/156379485622) |

These checks measure synthesized output. Listening, playback controls and the m11 checks on a Windows audio device remain open.

## Windows history correction on 76cc48c

[Windows run 50667217949](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50667217949) verified an edit adding two draft words and eleven characters. Same-day draft counts advanced from 7 words and 40 characters to 9 and 51. Other writing remained at 6 words and 39 characters. The next-day edit recorded 2 words and 11 characters. Research changes after reopening preserved draft contributions. [Independent archive verification](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50677965907) confirmed both exported edits and intact previous-day totals. These synthetic results leave physical device exchange pending.

The earlier 76cc48c full regression failed five m6 drag assertions. The [system ledger](WINDOWS_RC10_CASES.tsv) records 296 clean cases and 16 skips on the corrected revision. S-F11 through S-F14 remain required external checks.

## Earlier step 2 verification

**13 of the original 31 markers have subsequent evidence.** The remaining 18 belong to m11. Step 2 is blocked on external verification. The results below are focused development checks against the frozen product source. No full installed release-candidate acceptance is implied.

[Real-model run 50586004681](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50586004681) passed at `f57f747a143825cff22cd298ed7c0f08c2c59a12` with [static checks](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50586004701) and independent archive verification. The ordinary regression stage reported 1,119 passes in 17 suites. Do not add these to the earlier focused run because the selections overlap. The [full development installer ZIP](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50586004681/artifacts/17351280480) and [synthetic kit](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50586004681/artifacts/17349989290) expire December 27. The EXE inside the ZIP has SHA-256 `4dd0dbfbc8a92b806f95be9e69add50f3ccce02fbf9ee0e3e9210cec31af3b48`.

The separate real-model stage reported zero failures and zero skips in all five suites. It exercised v0100i (149 passes), v0100c (125), v0990o (83 with English and German word lists), v0105b (37 with four BRUSH writers) and v0106c (109 on the build worker, 55 on each of four additional workers). The voice audit required exactly one sound result and one loudness result per voice. It verified 48 Pocket and Phonon voices and 84 Qwen combinations across two model sizes, seven languages and six voices. This verifies synthesized samples. Audible playback and listening judgments still require device tests.

The preceding model attempt 50570727840 skipped handwriting recognition because its two word lists were missing. The all-voices check exceeded two hours. Both cases were rerun with the missing inputs and distributed voice checks. No threshold was relaxed.

[Native focused run 50574064357](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50574064357) passed on `f835c761ace868f6d3d903b734006ca96698b160`. All 16 suites passed, with 1,207 PASS lines and no failures. The usual v0100c real-voice marker remained in this focused run. Other counts were 35 program, 17 setup, 11 layout, 17 import, 37 printing and usability, and 72 independent recovery checks. The archived installer and focused evidence job also passed. [Development installer archive](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50574064357/artifacts/17346405972) expires December 27. The full setup EXE SHA-256 is `0a479b5adc4ecaf81aef23d04408c3e23fd884096822d11ff45e658976dc758d`. This is an unsigned development build.

| Original markers | Verification on Windows | Outcome |
| --- | --- | --- |
| v0100f (1) | Compared the production RAM total to physical pages times page size from GetPerformanceInfo. | Passed the Windows equivalent. Linux procfs is inapplicable. |
| v0102a (1) | Held all four synthetic files without delete sharing, compared every reported path, then released and deleted them. | Passed deletion failure and cleanup. No general ACL denial claim. |
| v0990k (2) | Gpg4win generated key fixtures. Accepted supported Curve25519 and refused unsupported RSA. v0990e also checked both encryption directions. | Passed. Installed application evidence still required. |
| m6 and v020 (2) | Native mouse drags on the isolated Windows desktop, including Alt to open a copyholder and an object moved to a folder. | Both passed. |
| m14 (2) | S-C05 checked the Selection radio button with and without selected text and verified the printed PDF. U-05 checked Cancel. | Both covered through system tests. |
| m11 (18) | The hosted machine lacked sound output. | Pending a Windows audio device. |
| v0990o, v0100c, v0100i, v0105b, v0106c (5) | Separate real-model execution in 50586004681. | All five passed with no skips. |

The initial run 50570112275 and the model build 50570727840 had an MSVC collision between the Windows SDK macro `small` and an existing test variable. Their incomplete regression evidence was rejected. The corrected focused run supersedes those results for the affected suite. It does not replace the original full 140-suite record.

### Synthetic exchange

The [independent exchange audit](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50570283489) checked the original 496e581 Windows run and printed digests for the Linux and Windows versions of the synthetic index and three documents. Direct artifact download to the desktop was unavailable. The project was reconstructed from the committed fixture and the synthetic changes, then all four Windows SHA-256 values were matched before opening. Windows index `8170ab1748c414bcaf8ee21076afda16f8a249092ab48c59a8a909eb1e05aa8b`.

Linux 0.109.1 RC10 full AppImage SHA-256 `89ffe40da4c06035164fe324ecbcfcd4fce0f2d48e762fed5ce16f82c45bcf55` matched release metadata. The extracted AppRun opened the project with a clean offline profile. Arrival preceded Abfahrt. The synopsis, bold Lighthouse, Windows 44., German, Japanese, Greek and Reference 43 were visible. Appended Linux 45., saved and closed. The [four returned files](tests/interop/returned) exclude local settings. Returned index SHA-256 `f85a282d49bf468858c15e6ef456b0c03a620a7a6de6b0f7ccc4d9c4d3cf8887`.

The Windows core in [run 50570727840](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50570727840) read that return, verified both edits, appended Windows 46., saved and reopened it. [Audit 50574169651](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50574169651) independently fingerprinted Final. The same reconstruction procedure matched all four files, including index `706b1618deeec4090eb94d230b08f427549a635f18b98c440b9a2828fbc4d787`. The Linux desktop recognized the copy, assigned a separate backup ID and displayed all three edits, bold Lighthouse, draft order and synopsis. This covers the synthetic core/desktop exchange only.

**Original writing-history defect before 76cc48c.** The original Day entry for December 19 recorded 7 draft words and 6 other words, with 40 and 39 characters. The Windows save on the same day reset all four values to zero. The first Linux edit on December 20 also recorded zero for that day. Document contents survived. DocumentStore::recount updates counts before Project::recordHistory initializes the daily baseline from device-local UI state. Without that state the first edit establishes the baseline and replaces the same-day entry. Repeat with the whole closed folder on distinct profiles and check the intended semantics against the approved reference. No product fix or metadata acceptance claimed.

## RC10 freeze • Step 1 regression reconciliation

[Full native run 50518957007](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50518957007) at `496e5817feb1c7da2f23dd88c725f94df7d9d09c` passed. No suite filter. The current runner includes v0109a. All 129 required and 11 exploratory suites passed. The archive audit reported TOTAL 140 0. Static readiness 50518956998 and seven offline distribution checks also passed.

The original 56 assertion fingerprints in WINDOWS_RC10_REGRESSION.tsv remain historical. Ten were addressed in earlier diagnostics. The 46 outstanding at that point reconcile as follows.

| Suites | Findings | Windows evidence |
| --- | ---: | --- |
| v0920 | 1 | Model catalog workflow restored before freeze. Included in the full rerun. |
| v050, v060, v0930e | 10 | Frozen README, legal source access, bilingual preview, installer template and read-only development workflows. |
| v0700, v0810, v0913 | 9 | Secret-free development jobs, pinned actions, code-check registration, unsigned Windows package and platform checks. No independent Android publishing. |
| v0902, v0904, v0940d | 22 | Both static pages and full-file feed fixtures replace cross-platform cards. Reject alternate packages and invalid installers. Keep package size exercise. |
| v0940b | 2 | Windows full-addons staging and startup path, including overlay exclusion. |
| v0990h | 1 | Missing or empty AI, handwriting or voice engine packages now make the build incomplete. |
| v0100e | 1 | Compare numeric tagged versions through the current feed version key. |

The development checks enforce the freeze. They cannot establish production signing isolation, protection of release environments, signed package verification or live download behavior. Those checks remain mandatory before publication. No product features changed.

[Independent archive recount 50528806307](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50528806307) matched one log per suite, 9,810 PASS lines, zero failures and 31 explicit skip markers. Skips are unverified. Carry into step 2 for platform and fixture review.

- m11 (18) requires audio output. m14 (2), m6 (1) and v020 (1) cover native print and drag interactions.
- v0990k (2) covers GnuPG key fixtures. Keep separate from the successful independent recovery probe.
- v0990o, v0100c, v0100i, v0105b and v0106c (one each) cover real models, handwriting inputs and voices.
- v0100f (1) checks Linux procfs. v0102a (1) needs a restricted write context.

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


The owner selected the completed Linux v0.109.0-rc10 release at 3ec6b3813086114c890f142419c44af14f9137a4. Its build 50327575731 and release 50328170270 succeeded. The Linux system run 50311868492 used d406bf99 with the same file tree. The published handover digest is in PLANS.md. These observations identify the reference only.

Windows candidate 03563dc4fd168bc04d370fa3e0061346b907a6d7 has the same product and suite sources as focused run [50368712724](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50368712724). The Windows workflows changed for evidence collection. Only the candidate's own runs count toward final verification.

## Change checklist

Use the [existing function inventory](WINDOWS_RC9_COVERAGE.md) for unchanged functions. The following entries cover the handover delta and additional owner requests. Suite names identify verification targets. A pass establishes the tested assertions only.

| Area | Windows verification | Remaining boundary |
|---|---|---|
| Import cancellation, settings search, binder undo, progress while combining, active document, First Start, empty format bar, personal files on uninstall, backup copy identity and edited map notes | v0108b, v0940a and S-M02 | Review dialog placement under scaling and installed uninstall with user data |
| Unknown map elements, minimum reader version and round trips | v0108a | Exchange representative projects in both directions |
| Handwriting data, encrypted names, backups and recovery | v0102a checks NTFS permissions, v0990f, S-Z04/05/06 and W-G01 | Installed Gpg4win and peer recovery remain independent |
| Certificate expiry and revocation, release switches, feed generation | v0913, v0920, audit1 and offline Windows feed test | Production signing and publishing remain gated |
| HTML and Word 97 readers | fuzz and audit1 | Native Windows coverage differs from continuous Linux fuzzing |
| Detached Live Sync checks, file writers and network paths | ls3, ls4, wan2 and wan3 | Real peer, service and mixed-version verification remains open |
| EN/DE resources, extensible language registry, manuals and fallback | v0950f/g, v0990j/n | Manuscript text remains unrestricted. Review both interfaces manually |
| Owner additions beyond the pinned reference | v0108b and v0106a/b for retained search and navigation, v0990n for live volume and persistence, storyarc for graph controls and numbering | Human checks include playing real audio and viewing dense graphs at high DPI |
| Infrastructure | Windows setup and layout probes, native regression and system accounting | Linux AppImage, Linux distribution pages, server installation and Android workflows stay outside this branch. Their upstream results cannot validate Windows distribution |

## Runs

- [Regression](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50372295573) includes required and exploratory suites, both setup probes and independent recovery.
- [System and usability](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50372295570) includes 12 shards, the separate offline pass and reconciliation.
- See PLANS.md for status, findings and follow-up. No compatibility, public release, signing or merge approval is implied.

## v0100k

The Windows runner includes the Translation Helper 2.0 suite. It checks the plug-in registration, settings migration, model locking, licenses, privacy and documentation. Run it with the suite selector v0100k.

## Candidate results

The [development artifact audit](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50390358180) confirmed these SHA-256 values for the test installers from run 50372295573. Neither file is approved for distribution.

| Setup | SHA-256 |
|---|---|
| Full | 9090df1532e9b7a0f9496c1204884f3a38c1e6ed6be5e52da9327929554468ba |
| Main | 78c802905e5601568a99ba2cecc388ab3e39b9c22a9f8d25a52aa04d37aea597 |

- Program 35/35, setup 13/13 and layout 11/11. Four independent recovery cases passed 72 checks with an extracted GnuPG runtime. Import and Split passed 17 in 14 seconds, including the 2,000-part fixture, with the original responsiveness guard and timeout.
- The archived logs confirm v0108b 52, v0106b 85, storyarc 49, v0990n 139, v0950f 40 and v0990e 103 passes without a failed check or SKIPPED marker. Read Aloud uses synthetic audio and a test engine here. Listening on physical hardware is outstanding.
- The [system ledger](WINDOWS_RC10_CASES.tsv) contains 312 unique IDs across 12 shards. Both selection and result sets matched exactly. 296 were clean. Eleven Android cases were outside scope. S-F11 and S-F13 require another computer, S-F12 a coordinated WAN peer, S-F14 real model and network inputs, S-F15 a released AppImage outside this task. These 16 explicit skips kept the workflow red. No other case failed. The separate offline checks passed 61 assertions. Automated UI checks do not establish human acceptance.
- Full regression ran 139 suites. 111 of 128 required and 9 of 11 exploratory suites were clean. The [56 failed assertions](WINDOWS_RC10_REGRESSION.tsv) are keyed to the nested suite logs in test-output.zip. The old audit also rejected any total other than 138. The corrected audit compares each suite name with the complete runner inventory or the explicitly requested subset and rejects duplicates.
- Diagnostic run 50390357640 verified the occurrence list, documented Windows launcher variable, supported platform text, translation helper registration, transcription worker and staging, and feed fixture. It found a remaining encoding error in the search assertion and the absent model-validation workflow in v0920. No application sources changed after 03563dc.

The [final focused Windows rerun](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50394972048) at b4d7607 passed fixes 35, m8 47, v0108b 52 and v0106b 85, all 219 checks. The independent audit matched the four requested suites with zero failed assertions. The import and recovery probes also passed. Together the diagnostic runs resolve 10 of the original 56 findings. The remaining 46 concern distribution, platform or release infrastructure. The original full result stands. No full green rerun or release acceptance is claimed.

## Outstanding boundaries

- P0. Before release, demonstrate Windows signing-key isolation, package verification, model, engine and static analysis gates, repository restrictions and system-test prerequisites. The independent Windows repository has no production release workflow. The legacy checks target different workflows, including those for other platforms. Do not copy their release credentials or publish from this branch.
- P1. Obtain representative bidirectional peer and installed-encryption evidence and complete real-voice and human usability checks. Keep Linux and Android read-only. No Windows compatibility claim follows from a same-version number.
- P2. The inherited distribution tests still expect a multi-platform page generator, AppImage scripts, public versioned links and legacy download cards. The Windows preview deliberately withholds the installer pending approval. Preserve these findings separately from application failures. Revalidate the actual one-installer EN/DE presentation and checksum links when distribution is authorized.

## Approved Windows 0.109.0 full setup, 21 December 2026

Windows production build [50777345146](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50777345146) at 811fa2a used the production trust anchor and both test options OFF. Reference baseline 0.109.1 RC10 at 3db4394f1d17fc91aebef319b328b80e3aa38207. Release source 5d6026f differs from the build only in documentation and tests.

[Assembly and verification](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50779814323/job/156703471481) passed 14 installer and 18 packaging checks. The manifest signing and checksum jobs succeeded. Draft creation returned HTTP 403, resolved by creating the draft separately and [attaching the original verified assets](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50781002375). Verified both Ed25519 signatures and GitHub asset digests. Installer 84,190,619 bytes, SHA-256 `be49c215f785390889f93c0e8a48d2574b42c0dbd37469d1932ae9d09c6968b1`. Signatures cover package manifests, checksum and feed. This does not claim Windows Authenticode certification.
