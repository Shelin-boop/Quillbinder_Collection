# Windows functional acceptance inventory — 0.108.0

Source: owner-supplied "QB Functions.odt", received 2026-12-17, a Claude-generated inventory and RC9 handover. This is a starting checklist, not proof that any function works. The exact Linux master revision for the target release remains authoritative (PROJECT.md). Reconcile this inventory against it before approving a release. Windows development is independent; do not run Linux or Android build pipelines.

Initial source review: Windows commit b193848a73e4e2de526cc0cbf7290a93a8022c8b, imported from Collection 18216578f092a197d4f65c881e2d075d1a483730 (0.108.0 RC9). No Windows build or runtime tests were performed in this review. All acceptance boxes are intentionally unchecked. Follow [QUALITY_AND_TESTING.md](QUALITY_AND_TESTING.md); maintain traceable function-to-test coverage on every build, including author-facing system tests and usability. Split grouped requirements into individual cases as needed; tick a box only when each covered function has evidence. Existing applicable evidence may be reused, but source presence alone is insufficient.

## Existing functionality (reported by the inventory)

### Plan and organize
- [ ] Binder: icons, labels, status, Include in Compile, collections.
- [ ] Combined Text, Corkboard and Outliner, with filters.
- [ ] Mind maps for every document; object sheets for characters, places and things.
- [ ] Keywords, custom metadata, section types, document and project templates.

### Write
- [ ] Formatting, styles, ruler, invisible characters; documents stored as Markdown or RTF.
- [ ] Comments, footnotes, annotations, sticky notes, tables, pictures with captions, links.
- [ ] Spelling check and corrections while typing; verify dictionary installation and use on Windows.
- [ ] Page view, zoom, typewriter scrolling, scriptwriting (film, stage, comics).
- [ ] Split editor, copyholders (up to four documents in view), Quick Reference panels, bookmarks.
- [ ] Focus mode, full screen, small interface with round buttons for tablets where part of the Linux functional baseline.
- [ ] Word targets, text statistics, Name Generator, Scratch Pad, snapshots.
- [ ] Audio and video playback in the binder.
- [ ] Quick search, project search and replace, Find by Formatting.

### Finish
- [ ] Compile to PDF, EPUB and Word; ODT and Markdown through extra formats.
- [ ] Import Word (including old .doc), LibreOffice, Markdown and web pages.
- [ ] Scrivener 3 project import and direct editing in Scrivener format.
- [ ] Compare and Transfer, export, printing.

### Keep it safe
- [ ] Autosave; backup on each project close (last 25 retained, project ID in name); restore and verify data integrity.
- [ ] Optional encryption of Quillbinder-format projects and backups, key generator; encrypted backups also supported for Scrivener-format projects.
- [ ] Independently decrypt actual installed Windows candidate's encrypted manuscript files and .zip.gpg backups using a compatible GnuPG installation and exported writer/recovery private keys and passphrases. Compare decrypted bytes to originals; verify both recipient keys separately and reject incorrect credentials/damaged data. Verify reverse OpenPGP interoperability for supported key types. Existing tests/v0990e_tests.cpp exercises GnuPG both ways but can skip when gpg is absent; such a skip is not acceptance evidence. Verify installed candidate separately from test executables.
- [ ] Passwords and keys in key store, under Quillbinder PIN or in Quillbinder wallet.

### AI
All on-device, off until set up, models downloaded separately.
- [ ] Read Aloud: Qwen3-TTS, Pocket TTS, Phonon; voice settings and presets.
- [ ] Speech Transcription: record first, then transcribe.
- [ ] Handwriting: off, editor, inspector or both; learns writer's handwriting.
- [ ] Translation Helper: translation, spelling and grammar checks in 11 languages.
- [ ] Memory limit, unload unused models, energy-saving mode with battery warning.
- [ ] Core workflow works with no AI models installed or enabled; independently verify completely offline operation, including save, reopen, compile and recovery. No story generation by the tool.

### Synchronization and Live Sync
- [ ] Externally synchronized folders (e.g. OneDrive, Nextcloud or Syncthing): verify sequential use, delayed lock propagation, conflict-copy and snapshot preservation, detection of incomplete files, and prevention of overwrite when preserving a conflicting version fails. External software performs the file transfer; conflict precautions do not guarantee simultaneous safe editing.
- [ ] Built-in Live Sync is separate: verify actual direct encrypted peer-to-peer replication on LAN and WAN. WAN needs a connection server for discovery; verify refusal to sync via relayed path and preservation of recovery drafts when direct connection is unavailable.
- [ ] Same project across devices: LAN pairing and WAN invitations through quillbinder.net or self-hosted server.
- [ ] Encrypted connections; one editing lock per document; Ask to Edit; host failover; recovery drafts.
- [ ] Co-Op live writing together.
- [ ] Own sync server installation script remains available and compatible. Do not treat the Linux relay as a Windows desktop build target.

### Make it yours and maintenance
- [ ] English and German UI and user-facing documentation; extensible localization architecture; themes, profiles, layouts, shortcuts. (The original inventory listed 11 UI languages; owner scope supersedes that.)
- [ ] Freely moved toolbars, vertical beside panes, custom toolbars, positions stored per computer.
- [ ] Update check, separate security updates, Add-on Manager.
- [ ] Windows uninstaller, crash reports, manual, Quick Start Guide, Welcome project.

## Planned 0.108.0 RC9 functionality and fixes

All entries remain unverified at runtime. Initial source review findings:
| Item | Requirement | Initial finding |
|---|---|---|
| 360–362 | Story Arc Analyzer: tension graph, two methods, built in, English and German UI (original inventory: 11 languages) | Reported open/discarded in the supplied handover; no dedicated implementation identified in imported tree or RC9 changelog. Reconcile with Linux master and implement if required. |
| 363 | Previous/Next search hit, opening each result and highlighting matching text | Code present: src/ui/MainWindowSearch.cpp (stepSearchHit), tests/v0108a_tests.cpp (searchHits). Handover reports a crash on all platforms at 1821657; treat as a known release blocker until reproduced or disproved and regression verified on Windows. |
| 364 | Auto-map follows binder | Code present: src/ui/MindMapDoc.cpp, src/ui/MindMapController.cpp, tests/v0108a_tests.cpp. |
| 365 | Linked objects show document label color, icon and name | Code and test present: src/ui/MindMapDoc.cpp, src/ui/MindMapScene.cpp, tests/v0108a_tests.cpp. |
| 366 | Story logic AND, OR, XOR; mark reached events | Code and test present: src/ui/MindMapController.cpp, tests/v0108a_tests.cpp. RC9 source also implements NOT; verify against master. |
| 331 | Read Aloud equalizes sentence loudness | Code present: src/core/ReadAloud.cpp calls normalizeLoudness; src/core/ReadAloudAudio.cpp implements normalization. |
| 311 | Localized compile format and theme names | Listed in 0.107.0 changelog; runtime and source-level confirmation incomplete. |
| 329 | Handwriting button follows toolbar setting | Code present: src/ui/MainWindowBars.cpp (item 329). |
| 318 | Alt letters in Help menu | Listed in 0.107.0 changelog; precise shortcut fix unverified. |
| 328 | Restore full screen at next start | Reopen-full-screen logic present in src/ui/MainWindow.cpp; exact fix unverified. |
| 321 | Co-Op lock fix | Listed in 0.107.0 changelog; precise fix unverified. |
| 358 | Disable Qt regex JIT for PCRE2 issue | Code present: src/main.cpp sets QT_ENABLE_REGEXP_JIT to 0; verify release binary behavior. |
| 353–356 | Only full Windows setup.exe publicly distributed, signed checksum list; updates download full file | Not established. packaging/windows/win-release.sh and win-setup.sh retain separate plain/full builds and update packages; src/core/UpdateCheck.cpp retains incremental update selection and old Collection feed. Verify and adapt independent release/update path without bypassing signing. Do not publish partial installer variants. |

## Next Windows build acceptance

- [ ] Owner privacy: review public source, imports, commit metadata, screenshots, logs and actual release assets according to OWNER_PRIVACY.md; no unresolved personal-information disclosure.

- [ ] Review the existing Linux/shared test coverage for every function; identify missing system/usability cases and add or adapt tests for new and changed functions. Execute the full applicable Windows acceptance suite for each authorized release candidate, as defined in QUALITY_AND_TESTING.md.
- [ ] Verify EN/DE localization, extensibility and author-text language compatibility; no inherited third-language UI requirement.

- [ ] Pin the authoritative Linux MAJOR.MINOR reference and compare its full feature list, visual behavior and interfaces to this inventory. Include shared requirements omitted by this export.
- [ ] Resolve the Story Arc Analyzer status with the Linux master; do not omit a master feature or add Windows-only functionality unilaterally.
- [ ] Verify and resolve the reported search crash (item 363); run focused search regression tests before spending time on a full release build.
- [ ] Verify all applicable functionality above, including both directions of file/format, encryption and Live Sync interoperability with compatible Linux references, and look-and-feel parity.
- [ ] Produce and validate the single full Windows installer and signed full-file update behavior; exercise clean install, upgrade, dictionary/model download, uninstall and recovery without losing user data.
- [ ] Record the target Windows commit, exact Linux reference commit, tested installer hash, test evidence, unverified requirements and open defects. No compatibility-approved release while a requirement is missing, unverified or failing.

## Scope exclusions and uncertainty

The inventory also lists Android-specific items: Android Read Aloud engine and AI Engine 1.3, automatic energy saving on battery, measured Vulkan use on tablets, Android 16 layout/system bars, Android 17 memory limit, tablet usability (34); items 233, 345, 346, 348, 351 reported open. Android implementation and tests are outside this Windows repository; corresponding shared Linux functionality remains in scope. macOS is later and outside this release. The document's unresolved question about combined vs separate releases is superseded by the owner's independent Windows development mandate.

The handover explicitly says it does not know which additional items are in 1821657, because the to-do list was not updated after CI began. Do not convert that uncertainty into a claim of passing tests. This inventory is not a request to modify the Linux repository, resurrect discarded implementation, run cross-platform builds, or publish a release.
