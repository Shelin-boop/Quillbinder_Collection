# RC9 Windows test inventory

Windows d67d80c targets the approved reference 015726757457d0ceabebe79823e593765fd86510. These mappings describe intended coverage. All rows remain open for installed EN and DE verification. IDs refer to tests/crashsafe/cs_list.cpp unless prefixed with tests/. Source names refer to src/ui unless qualified. S and U cases mix UI and internal calls, C is component and X is fault or process coverage. The per-case ledger for 50274891897 and 50278102023 is the execution evidence. A clean harness result supplies only the named checks. It does not certify every option in a row.

| ID | Entry and source | Expected result | Automated probes | Unverified or manual work |
|---|---|---|---|---|
| P01 | BinderPanel, binder context menu | Retain structure, icons, labels, status, collections and compile flags after moving and reopening | S-B01–11, U-03 | Check inclusion against compiled output and alternate icons |
| P02 | View, MainWindowPanes | Combined Text, Corkboard and Outliner agree after filtering | S-V01–04 | Check switching during edits and keyboard discovery |
| P03 | Inspector, MindMapController | Binder changes update auto-map and linked colors, names and icons. AND, OR, XOR and NOT reflect reached events | S-I06–07, S-I10, S-I13–14, U-27, tests/v0108a | Items 364–366 require visual comparison and object sheet round trips |
| P04 | New Project, templates and Inspector | Keywords, custom fields, section types and templates persist | S-P02/06, S-B07, S-I02 | Validate invalid and cancelled template saves |
| W01 | Format, MainWindowFormat and MainWindowStyles | Styles, lists and ruler survive Markdown and RTF round trips | C-03–05, S-W02–04, S-K01 | Check invisible characters and non-Latin input |
| W02 | Insert and Inspector | Retain comments, footnotes, annotations, notes, tables, links and captions | S-W06/09/16, S-I05/09, S-T01–06, U-15 | Review exported captions and note positioning |
| W03 | SpellChecker and Add-ons | Correct while typing and install or remove dictionaries without restricting author language | S-W05/19, S-A10, S-L07 | Verify real dictionaries and absent network |
| W04 | View and Script, MainWindowScript | Zoom, pages and script styles survive mode changes | S-V10–11, S-A01 | Check typewriter scroll, film, stage and comics separately |
| W05 | Window and Navigate, MainWindowPanes | Each split, copyholder, reference and bookmark targets the correct document | S-V05–09, S-I03 | Exercise four documents simultaneously |
| W06 | View, MainWindowSmall | Focus, small controls and full screen are usable and restored | S-W13, S-S01–03, U-35 | Item 328 restart and DPI review |
| W07 | Tools and Inspector | Targets and statistics track writing, snapshots restore text, tools retain work | S-O04–05, S-A02/09, S-I04/11 | Verify Name Generator and Scratch Pad separately |
| W08 | Binder media, MainWindowMedia | Play supported media and explain missing resources | S-M05–06 | Verify Windows codecs and keyboard playback |
| W09 | Search, MainWindowSearch::stepSearchHit | Quick search, project replace and formatting search select the correct span without crashing | S-W08, S-O01–03, tests/v0108a | Item 363 remains blocking until repeated Next and Previous across documents pass |
| W10 | Tools, plugins/tools/story-arc/StoryArcTool.cpp | story-arc.show opens a local graph for the draft | tests/storyarc | Items 360–362 now have code. Check both methods, empty draft, graph accessibility and EN/DE |
| F01 | File > Compile, CompileDialog | PDF, EPUB and Word retain content, Cancel preserves existing output | C-10–11, S-C01–03, S-K01, U-22 | Verify ODT and Markdown extras and localized format names (311) |
| F02 | File > Import, MainWindowImport | Word, LibreOffice, Markdown and web imports keep text and formatting | C-18, S-M01–04, S-N04 | Check .doc converter unavailable and damaged files |
| F03 | Open Project and project conversion | Scrivener 3 opens, edits and saves without damaging other files | C-02/06, S-N05, S-P03/04/08/09 | Independent file comparison in originating app |
| F04 | Export, Print and Compare | Transfer only chosen content and respect cancelled output | C-19, S-C04–06 | Printer unavailable and permission denial |
| D01 | Save and Backup, src/core/Backup.cpp | Autosave, retry and restore keep text and metadata after interruption | S-N01/03, S-D01–06, C-09, X-13/15/16 | Verify 25-copy rotation and project ID on installed setup |
| D02 | Encryption and recovery, src/core/crypto | Generate keys, encrypt projects and backups, reject wrong keys and restore identical content | S-Z01–07, W-G01, tests/v0990e | Independently decrypt both artifacts with each isolated recipient, compare bytes, test tamper and reverse GnuPG on installed build |
| D03 | Security and credential settings | PIN, wallet and Credential Manager preserve secrets across restart | S-Z08, W-E01 | Locked store, cancelled prompt and recovery |
| A01 | Read Aloud, MainWindowReadAloud | Presets, pronunciation and voice controls work with supported engines | S-J01–11 | Item 331 calls normalizeLoudness in src/core/ReadAloud.cpp. Measure real Qwen3, Pocket and Phonon output |
| A02 | Speech tools | Record first, transcribe later and cancel safely | S-R01–07, U-13/19/23 | Physical microphone, missing model and real transcription |
| A03 | Handwriting, MainWindowBars | Pen settings, learning and toolbar visibility follow mode | S-H01–07 | Item 329 with real pen, editor and inspector |
| A04 | Translation Helper | Translate, spell and proofread without replacing unrelated text | S-A08 | Stand-in cannot establish 11-language real model support |
| A05 | Options > Models | Enforce memory limits, unload and warn | S-G01–05 | Battery warning and power saving on laptop |
| A06 | New novel, save, reopen, compile and recover | Studio works without accounts, network or AI | Offline shard 0 repeats C-09, S-N03 and S-K01 with executable outbound blocks | Check installed system disconnected, no models, no services, no activation and full workflow in one session |
| Y01 | Synced folder, MainWindowSync | Delayed locks, conflicts and incomplete files preserve both versions or prevent overwrite | S-Y01–04 and encrypted variants, X-10–12, U-18 | Real external folder provider and delayed propagation |
| Y02 | Live Sync, MainWindowLiveSync | Direct encrypted pairing, invitation, locking, failover, recovery and Co-Op retain both writers’ edits | S-F01–15, S-Z03 | Item 321, detached session, WAN direct-only refusal, real LAN peers, self-hosted discovery and server script remain open |
| L01 | Options, Theme and MainWindowProfiles | Switch EN/DE, profiles, layouts and shortcuts without clipping | S-N02, S-L01–07, U-04/05/07/12/16/25, W-D01 | Item 311 theme names, screen reader, contrast, keyboard focus and human review |
| L02 | MainWindowBars and ToolbarConfig | Movable, custom and vertical toolbars persist per computer | S-L03, U-21/24/31–34 | Per-device layout after synchronized project changes |
| L03 | UpdateChecker and Add-ons | Separate security checks, trusted packages and full installer updates only | C-12, S-A03/07/09, X-07 | Items 353–356 unresolved. src/core/UpdateCheck.cpp retains Collection feed. Verify signed list, full-file selection and failed upgrade rollback |
| L04 | Help, MainWindowHelp and UninstallDialog | Help accelerators, manual, Quick Start, Welcome, crash reporting and safe removal | S-A05, S-P01, U-08/09/29, W-U01, W-O01–03 | Item 318, documentation in both languages, clean installation, upgrade and removal with projects outside and inside installation tree |
| L05 | Startup, src/main.cpp | Disable regex JIT before pattern use | Source sets QT_ENABLE_REGEXP_JIT to 0 | Item 358 installed startup trace required |

## Evidence boundaries

For each open row use synthetic projects in both locales. Discover commands by mouse and keyboard, perform the task, cancel once, repeat with an unavailable resource, save, restart and compare output. Record build and installer hashes, locale, scale, assistive technology, elapsed time, observed text and recovery result using neutral fixtures. Human reviewers separately assess terminology, findability and feedback. Keep private details and manuscript content out of evidence.

CMake readiness lists 143 targets. The 127 regular and 11 exploratory suites exclude the separate crashsafe harness, two mobile targets, the D-Bus wallet test v0100d and the peer harness lsx. Mobile and D-Bus implementations are outside Windows. Windows secret storage and real peer behavior still need evidence. The 11 A-prefixed entries are Android-only by cs_plat.cpp. Other platform or dependency skips require individual review. No Linux, Android, production service, signing or publishing task is authorized by this matrix.
