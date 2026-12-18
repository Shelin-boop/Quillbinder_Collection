# Quillbinder 0.109.0 rc10 (Linux)

| | |
|---|---|
| Version | 0.109.0 rc10 |
| Release | tested |
| Tag | v0.109.0-rc10 |
| Source commit | 3ec6b3813086114c890f142419c44af14f9137a4, 2026-12-18 15:32 UTC |
| Previous release | v0.108.0-rc9, 015726757457d0ceabebe79823e593765fd86510 |
| Commits | 15 |

## 1 Functionality

### Added
- **binder-undo** (verified): New Text, New Folder, Duplicate, Split and moves in the binder (the Move commands and dragging) can be undone and redone with Edit > Undo and Redo while the binder has the keyboard; undone new documents go into the Trash. Files: `src/ui/MainWindow.cpp`, `src/ui/MainWindowGroup.cpp`, `src/ui/MainWindow.h`, `src/core/BinderModel.cpp`, `src/core/BinderModel.h`. Suites: v0108b.
- **fuzz-html** (verified): The web importer's HTML reader is now tested with damaged pages in every test run, as the other readers are, and every reader is fuzzed for a longer time once a week on GitHub. Files: `plugins/importers/web/Html.cpp`, `plugins/importers/web/Article.cpp`. Suites: fuzz, deps.
- **settings-search** (verified): File > Options has a search field that finds a setting by its words and shows its page; Help > Find Command offers the same search for words that name a setting. Files: `src/ui/OptionsDialog.cpp`, `src/ui/OptionsDialog.h`, `src/ui/CommandFinder.cpp`, `src/ui/CommandFinder.h`, `src/ui/MainWindowExtras.cpp`. Suites: v0108b, m13.

### Changed
- **addon-key-expiry** (verified): Add-on key certificates now run out (three years after they are made, at most five; an older certificate two years after it was issued), and the signed update file can name add-on keys that are no longer trusted. A package signed through an expired or revoked add-on key counts as not signed when it is installed; add-ons already installed stay as they are. Files: `src/core/Signing.cpp`, `src/core/UpdateCheck.cpp`, `src/ui/UpdateChecker.cpp`, `tools/make-package.py`, `tools/update-feed.py`. Suites: v0913.
- **board-unknown-elements** (verified): A mind map keeps the parts of its file that this version does not know and writes them back unchanged. A project whose mind maps use linked notes, the binder's auto-map or story logic now says that it needs version 0.108.0, so that an older version warns before it opens the project instead of silently losing them when it saves. Files: `src/core/MindMap.cpp`, `src/core/Project.cpp`, `src/ui/MindMapDoc.cpp`. Suites: v0108a.
- **combined-text-note** (verified): A very large Combined Text shows a small window while it is put together, instead of a window that seems to hang. Files: `src/ui/EditorPane.cpp`. Suites: v0108b.
- **download-page-lines** (verified): The download page and the add-ons page show each system with the version of its own newest published release and never an untested one; the add-ons page's title names no single version, and both the page and the README say that devices share a project only when their versions have the same first two numbers. The README no longer lists spelling dictionaries among the downloads. Files: `tools/download-page.py`, `README.md`. Suites: v0902.
- **encrypted-names** (verified): The backups of an encrypted project are named without its title, and a project file is renamed to project.qbx when the project is encrypted, so neither the backup folder nor a cloud shows the title. Files: `src/core/Backup.cpp`, `src/ui/ProjectCryptoUi.cpp`. Suites: v0990f.
- **german-texts** (verified): The German texts and both manuals describe this version's changes; the German manual also gained the 0.108.0 parts on linked notes, the auto-map and story logic that it lacked. Files: `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`, `docs/i18n/de/manual.md`, `docs/manual.md`. Suites: v0700.
- **import-cancel** (verified): Import > Files and files dropped into the binder are read beside the window: a file that takes long shows a window that names it, with Cancel, and the program stays responsive. Cancel imports neither that file nor the ones after it. Files: `src/import/FileImporter.cpp`, `src/ui/MainWindow.cpp`. Suites: v0108b.
- **relay-pinned** (verified): The sync server's install script now installs one pinned iroh-relay version, checked against the SHA-256 the script itself names, instead of taking the newest release from upstream by itself; a newer relay comes only with a newer sync server archive, and the daily security watch follows the pinned version. Files: `packaging/server/install-relay.sh`, `packaging/server/README.md`, `tools/security-watch.json`. Suites: secwatch, syncserver.
- **suites-wait-for-state** (verified): Checks that waited a fixed time before looking at a window's state now wait for that state (at most 5 s), and v0930f compares the documents' files, not this computer's layout file; Linux's full run of 0.109.0 had no failure caused by timing. Files: `tests/v0100f_tests.cpp`, `tests/v0100o_tests.cpp`, `tests/v0812_tests.cpp`, `tests/v0931_tests.cpp`, `tests/wan3_tests.cpp`, `tests/v0930f_tests.cpp`. Suites: v0100f, v0100o, v0812, v0931, wan3, v0930f.
- **uninstall-own-files** (verified): Help > Uninstall names the personal dictionary and the writer's own compile formats among what goes, and Save a Copy... copies them into a folder of the writer's choice. Files: `src/ui/UninstallDialog.cpp`, `src/ui/UninstallDialog.h`. Suites: v0108b.
- **version-rc10** (verified): The version is 0.109.0 rc10 (new functions of the audit's fixes: the settings search, Cancel for the import, the binder's Undo); the AppStream description names rc10, the tenth release candidate. Files: `CMakeLists.txt`, `packaging/linux/quillbinder.metainfo.xml`. Suites: v050, verlines.
- **workflows-security** (verified): The release's build uses no cache, there are no untested releases any more, the test workflows write their raw output to branches (ci/linux-st, ci/wan-peer) instead of pre-releases and only their writing jobs may write, a weekly run fuzzes every reader, and Dependabot watches the pinned actions. Files: `.github/workflows/release.yml`, `.github/workflows/system-test.yml`, `.github/workflows/wan-peer.yml`, `.github/workflows/fuzz.yml`, `.github/dependabot.yml`, `tools/ci-branch.sh`. Suites: stshard, deps, handover.

### Fixed
- **automap-keeps-changed-notes** (verified): When a document leaves a mind map's folder, the auto-map removes its note only when the writer did not change it; a note with the writer's own text, arrows, story logic or ticks stays as an ordinary note. Files: `src/core/MindMap.cpp`, `src/ui/MindMapDoc.cpp`. Suites: v0108b.
- **backup-id-copy** (verified): A project folder copied outside the program gets a backup ID of its own when it is opened while the original is still on this computer, so the two no longer push out each other's backups; a moved folder keeps its ID. Files: `src/core/Backup.cpp`, `src/core/Backup.h`, `src/ui/MainWindow.cpp`. Suites: v0108b.
- **first-start-window** (verified): The First Start window no longer has an empty band above its first line, and the notes on the check for updates say that the server sees the computer's internet address. Files: `src/ui/FirstStartDialog.cpp`, `src/ui/UpdateChecker.cpp`, `src/ui/MainWindowExtras.cpp`. Suites: v0108b, v0920.
- **format-bar-empty** (verified): With no text open (a folder on the corkboard or in the outliner), the format bar's font, size and line spacing fields stay empty. Files: `src/ui/MainWindow.cpp`. Suites: v0108b.
- **handwriting-lines-rights** (verified): The handwriting lines the program keeps for learning (the pictures of the ink and their corrected texts) and their folder can now be read by their owner only, as the keys and the wallet are. Files: `src/ui/handwriting/LearningStore.cpp`. Suites: v0102a.
- **livesync-detached-check** (verified): A Live Sync session whose connection breaks while it asks for the files of a change no longer tries to ask for the next file through the missing connection; it waits and takes the whole change once it is connected again. This was the only untested change of 0.108.0 and now has its check. Files: `src/core/collab/ClientSession.cpp`. Suites: ls4.
- **no-dialogs-test-only** (verified): The program as released no longer obeys the test switch QB_NO_DIALOGS, which had come back into five places since the audit of 0.80.0 made it a test switch: a failed encryption or decryption of a project, an incomplete installation of the program's parts and Live Sync's warning at the end are always shown again. A check of the sources finds any test switch read by the released program. Files: `src/main.cpp`, `src/ui/FullInstallWindow.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/ProjectCryptoUi.cpp`. Suites: audit1.
- **open-document-kept** (verified): The automatic save keeps which documents the editors show, so after a crash the project opens at the document the writer was working in. Files: `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`. Suites: v0108b.
- **release-build-switch** (verified): The program built for release (without the test switches) compiles again: a test-only switch read with no place for its "ok" answer did not compile there, which stopped the release build of 0.109.0 rc10. A check now compiles every form of the test switches as a release build has them. Files: `src/core/TestSwitches.h`. Suites: audit1.
- **sf15-full-appimage** (verified after publishing): The helper that fetches Live Sync's internet library, the voice engine and the AI engine for tests now takes them out of the full AppImage, which is the only one a release publishes since 0.108.0, so the system test case S-F15 can run again. The system test's runner no longer prints an error when a display server removes its lock while the runner reads it. Files: `tools/get-wan-lib.sh`, `tools/run-crashsafe.sh`, `tests/crashsafe/cs_livesync.cpp`, `tests/crashsafe/cs_list.cpp`. Suites: none. (S-F15 passed on the published AppImage after publishing: 2026-12-18 17:06 UTC, 21 checks, 0 failures)
- **update-feed-linux-addons** (verified): The update file's Linux block no longer names add-ons that the program no longer has (the nine other spelling dictionaries, Kokoro) or older versions than the program carries (Translation Helper 1.6 against 2.0). Files: `tools/update-feed.py`. Suites: v0920.
- **word97-note-ranges** (verified): A damaged Word 97 file whose footnotes, endnotes or comments name text positions far outside the document no longer keeps the import busy for minutes: each note's text is limited to its own part of the document. Files: `plugins/importers/word97/WordReader.cpp`. Suites: fuzz.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **binder-undo** (verified): New Text, New Folder, Duplicate, Split and moves in the binder (the Move commands and dragging) can be undone and redone with Edit > Undo and Redo while the binder has the keyboard; undone new documents go into the Trash.
- **combined-text-note** (verified): A very large Combined Text shows a small window while it is put together, instead of a window that seems to hang.
- **first-start-window** (verified): The First Start window no longer has an empty band above its first line, and the notes on the check for updates say that the server sees the computer's internet address.
- **format-bar-empty** (verified): With no text open (a folder on the corkboard or in the outliner), the format bar's font, size and line spacing fields stay empty.
- **german-texts** (verified): The German texts and both manuals describe this version's changes; the German manual also gained the 0.108.0 parts on linked notes, the auto-map and story logic that it lacked.
- **import-cancel** (verified): Import > Files and files dropped into the binder are read beside the window: a file that takes long shows a window that names it, with Cancel, and the program stays responsive. Cancel imports neither that file nor the ones after it.
- **no-dialogs-test-only** (verified): The program as released no longer obeys the test switch QB_NO_DIALOGS, which had come back into five places since the audit of 0.80.0 made it a test switch: a failed encryption or decryption of a project, an incomplete installation of the program's parts and Live Sync's warning at the end are always shown again. A check of the sources finds any test switch read by the released program.
- **settings-search** (verified): File > Options has a search field that finds a setting by its words and shows its page; Help > Find Command offers the same search for words that name a setting.
- **uninstall-own-files** (verified): Help > Uninstall names the personal dictionary and the writer's own compile formats among what goes, and Save a Copy... copies them into a folder of the writer's choice.

### Behavior
- **automap-keeps-changed-notes** (verified): When a document leaves a mind map's folder, the auto-map removes its note only when the writer did not change it; a note with the writer's own text, arrows, story logic or ticks stays as an ordinary note.
- **backup-id-copy** (verified): A project folder copied outside the program gets a backup ID of its own when it is opened while the original is still on this computer, so the two no longer push out each other's backups; a moved folder keeps its ID.
- **binder-undo** (verified): New Text, New Folder, Duplicate, Split and moves in the binder (the Move commands and dragging) can be undone and redone with Edit > Undo and Redo while the binder has the keyboard; undone new documents go into the Trash.
- **handwriting-lines-rights** (verified): The handwriting lines the program keeps for learning (the pictures of the ink and their corrected texts) and their folder can now be read by their owner only, as the keys and the wallet are.
- **import-cancel** (verified): Import > Files and files dropped into the binder are read beside the window: a file that takes long shows a window that names it, with Cancel, and the program stays responsive. Cancel imports neither that file nor the ones after it.
- **no-dialogs-test-only** (verified): The program as released no longer obeys the test switch QB_NO_DIALOGS, which had come back into five places since the audit of 0.80.0 made it a test switch: a failed encryption or decryption of a project, an incomplete installation of the program's parts and Live Sync's warning at the end are always shown again. A check of the sources finds any test switch read by the released program.
- **open-document-kept** (verified): The automatic save keeps which documents the editors show, so after a crash the project opens at the document the writer was working in.
- **word97-note-ranges** (verified): A damaged Word 97 file whose footnotes, endnotes or comments name text positions far outside the document no longer keeps the import busy for minutes: each note's text is limited to its own part of the document.

### File formats
- **board-unknown-elements** (verified): A mind map keeps the parts of its file that this version does not know and writes them back unchanged. A project whose mind maps use linked notes, the binder's auto-map or story logic now says that it needs version 0.108.0, so that an older version warns before it opens the project instead of silently losing them when it saves.
- **encrypted-names** (verified): The backups of an encrypted project are named without its title, and a project file is renamed to project.qbx when the project is encrypted, so neither the backup folder nor a cloud shows the title.

### Interfaces
- **update-feed-linux-addons** (verified): The update file's Linux block no longer names add-ons that the program no longer has (the nine other spelling dictionaries, Kokoro) or older versions than the program carries (Translation Helper 1.6 against 2.0).

### Protocols
- **addon-key-expiry** (verified): Add-on key certificates now run out (three years after they are made, at most five; an older certificate two years after it was issued), and the signed update file can name add-on keys that are no longer trusted. A package signed through an expired or revoked add-on key counts as not signed when it is installed; add-ons already installed stay as they are.
- **livesync-detached-check** (verified): A Live Sync session whose connection breaks while it asks for the files of a change no longer tries to ask for the next file through the missing connection; it waits and takes the whole change once it is connected again. This was the only untested change of 0.108.0 and now has its check.

## 3 Dependencies

- Added: iroh-relay (the sync server) 1.6.0 (packaging/server/install-relay.sh)

## 4 Test cases

- Added: v0108b
- Changed: audit1, deps, fuzz, handover, ls3, ls4, stshard, v0100f, v0100o, v0102a, v0108a, v0812, v0902, v0913, v0920, v0930f, v0931, v0990f, wan2, wan3
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs_list.cpp`, `tests/crashsafe/cs_livesync.cpp`, `tests/fuzz/CMakeLists.txt`, `tests/fuzz/fuzz_reader.cpp`, `tests/server/relay-run.sh`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 43 checks |
| ls1 | passed | 165 checks |
| ls10 | passed | 143 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 270 checks |
| ls5 | passed | 276 checks |
| ls6 | passed | 217 checks |
| ls7 | passed | 200 checks |
| ls8 | passed | 145 checks |
| ls9 | passed | 97 checks |
| lsroute | passed | 15 checks |
| lsx | passed | 49 checks |
| m10 | passed | 78 checks |
| m11 | passed | 82 checks |
| m12 | passed | 84 checks |
| m13 | passed | 53 checks |
| m14 | passed | 64 checks |
| m6 | passed | 53 checks |
| m7 | passed | 56 checks |
| m8 | passed | 48 checks |
| m9 | passed | 55 checks |
| mmfmt | passed | 47 checks |
| mmoverview | passed | 54 checks |
| models5 | passed | 174 checks |
| models6 | passed | 61 checks |
| notesplain | passed | 22 checks |
| qb_tests | passed | 392 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 89 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 42 checks |
| stshard | passed | 35 checks |
| syncserver | passed | 44 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 113 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 84 checks |
| v0100f | passed | 60 checks |
| v0100g | passed | 55 checks |
| v0100h | passed | 34 checks |
| v0100i | passed | 72 checks |
| v0100j | passed | 95 checks |
| v0100k | passed | 39 checks |
| v0100l | passed | 27 checks |
| v0100n | passed | 37 checks |
| v0100o | passed | 66 checks |
| v0100p | passed | 38 checks |
| v0100q | passed | 12 checks |
| v0100r | passed | 22 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 35 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 69 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 86 checks |
| v0106b | passed | 82 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v017 | passed | 131 checks |
| v018 | passed | 56 checks |
| v019 | passed | 61 checks |
| v020 | passed | 122 checks |
| v021 | passed | 106 checks |
| v0211 | passed | 90 checks |
| v0212 | passed | 104 checks |
| v040 | passed | 52 checks |
| v0401 | passed | 26 checks |
| v0402 | passed | 89 checks |
| v0403 | passed | 57 checks |
| v050 | passed | 46 checks |
| v060 | passed | 25 checks |
| v0601 | passed | 49 checks |
| v0602 | passed | 15 checks |
| v0603 | passed | 36 checks |
| v0604 | passed | 20 checks |
| v0605 | passed | 34 checks |
| v061 | passed | 69 checks |
| v0611 | passed | 49 checks |
| v062 | passed | 83 checks |
| v064 | passed | 62 checks |
| v0641 | passed | 27 checks |
| v0642 | passed | 47 checks |
| v0650 | passed | 59 checks |
| v0700 | passed | 63 checks |
| v0810 | passed | 43 checks |
| v0811 | passed | 22 checks |
| v0812 | passed | 56 checks |
| v0813 | passed | 99 checks |
| v0900 | passed | 101 checks |
| v0901 | passed | 77 checks |
| v0902 | passed | 62 checks |
| v0903 | passed | 39 checks |
| v0904 | passed | 12 checks |
| v0910 | passed | 41 checks |
| v0911 | passed | 42 checks |
| v0913 | passed | 32 checks |
| v0920 | passed | 106 checks |
| v0930 | passed | 72 checks |
| v0930b | passed | 36 checks |
| v0930c | passed | 19 checks |
| v0930d | passed | 89 checks |
| v0930e | passed | 38 checks |
| v0930f | passed | 50 checks |
| v0931 | passed | 30 checks |
| v0940a | passed | 38 checks |
| v0940b | passed | 87 checks |
| v0940c | passed | 49 checks |
| v0940d | passed | 100 checks |
| v0940e | passed | 88 checks |
| v0950a | passed | 24 checks |
| v0950b | passed | 43 checks |
| v0950c | passed | 129 checks |
| v0950d | passed | 76 checks |
| v0950f | passed | 39 checks |
| v0950g | passed | 33 checks |
| v0990b | passed | 73 checks |
| v0990c | passed | 33 checks |
| v0990d | passed | 82 checks |
| v0990e | passed | 106 checks |
| v0990f | passed | 238 checks |
| v0990g | passed | 61 checks |
| v0990h | passed | 116 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
| verlines | passed | 20 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `packaging/update-feed/security.json`
- File without an entry: `src/core/MindMap.h`
- File without an entry: `src/core/Signing.h`
- File without an entry: `src/core/UpdateCheck.h`
- File without an entry: `src/import/FileImporter.h`

## 7 Known defects

None. (Corrected 2026-12-18: the 12 entries listed here at publishing are fixed defects, not open ones; they are under 1 Functionality, Fixed.)

## 8 Changes without description

- `packaging/update-feed/security.json` (changed): e44b6c94 0.109.0 rc10: the fixes of the audit of 2026-12-18 (Linux)
- `src/core/MindMap.h` (changed): e44b6c94 0.109.0 rc10: the fixes of the audit of 2026-12-18 (Linux)
- `src/core/Signing.h` (changed): e44b6c94 0.109.0 rc10: the fixes of the audit of 2026-12-18 (Linux)
- `src/core/UpdateCheck.h` (changed): e44b6c94 0.109.0 rc10: the fixes of the audit of 2026-12-18 (Linux)
- `src/import/FileImporter.h` (changed): e44b6c94 0.109.0 rc10: the fixes of the audit of 2026-12-18 (Linux)
