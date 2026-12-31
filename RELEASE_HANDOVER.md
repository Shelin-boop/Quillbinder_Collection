# Quillbinder 0.115.0 beta (Linux)

| | |
|---|---|
| Version | 0.115.0 beta |
| Release | tested |
| Tag | v0.115.0-beta |
| Source commit | 195d41343be0c2a52e5eba2cf36105dff391666c, 2026-12-31 19:19 UTC |
| Previous release | v0.114.0-beta, 02f836dd3d1fe786776e2f2bba5a0bc49f73e996 |
| Commits | 3 |

## 1 Functionality

### Added
- **encrypted-projects-off-the-list** (verified): File > Options > Encryption has a button Remove From the List... for the encrypted projects of this device. Only the entry goes; the project, its backups, and the access of this device stay, and opening the project brings the entry back. Files: `src/ui/EncryptionPage.*`, `src/ui/ProjectCryptoUi.cpp`, `src/core/crypto/ProjectKeys.*`. Suites: v0115k, v0113u, v0113c.
- **leave-a-joined-project-that-does-not-open** (verified): Join a Project... lists this device's copies that cannot be opened (the folder is gone, the files are damaged, no key here opens them, or nobody has let this device in yet), with the button Leave...; after it the project is offered again. The message of a copy that does not open names this way. Files: `src/core/collab/Service.*`, `src/core/collab/ClientSession.cpp`, `src/ui/LiveSync*`, `src/ui/MainWindow.*`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/Ask.h`. Suites: v0115j, ls5, ls7.
- **sync-server-login** (verified): A sync server for Live Sync over the internet can ask for a user name and a password: the set-up on the server asks who may use it, short commands add and remove people, and the Live Sync page and a project's own sync server have two fields for the login. Servers and devices with a server code go on working, and a server can still be open to everyone. Files: `packaging/server/`, `src/core/collab/WanNode.*`, `src/ui/LiveSyncControl.*`, `src/ui/LiveSyncPage.*`, `src/ui/LiveSyncDialogs.*`, `src/ui/LiveSyncTab.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/SecretPlace.cpp`. Suites: v0115a, wan2, wan3, v0106b, syncserver.

### Changed
- **closing-hands-over-to-the-server** (verified): Closing the last window on a device that hosts hands the hosting over to a connected Quillbinder server, with the last words typed and without a question. A small window with Cancel shows when it takes longer than a moment, also when the hosting is just moving or the server was connected a moment ago. The question "Close and Stop Hosting" comes only when no server is connected or when it does not take over within 20 seconds. Files: `src/core/collab/HandToServer.cpp`, `src/core/collab/HandToServer.h`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/MainWindow.h`, `src/ui/LiveSyncPage.cpp`. Suites: v0115h.
- **format-bar-colors** (verified): The two color buttons of the format bar show the color of the text at the cursor or of the selection, and no longer the color that the next click would apply. A click on a button opens the colors, with the one used last in front, so that a finger reaches them, too. Files: `src/ui/ColorPickButton.*`, `src/ui/MainWindow*.cpp`, `src/ui/TextEditor.*`, `src/ui/MindMapController.cpp`, `src/ui/NoteFormatTarget.h`. Suites: v0115b, v017, v0403, v0211, mmfmt.
- **nas-locks-need-a-yes** (verified): Changing the locks of the encrypted projects on the server's page takes effect only after a yes on one of the devices that the locks allow so far; the question names the new locks and every new device. When none of these devices is left, the page sets the encrypted projects and their locks aside, whole and still encrypted, and new locks can be set up. Files: `nas-server/src/Lock*`, `nas-server/src/SetupPage.h`, `nas-server/src/main.cpp`, `src/core/collab/ServerLocks.*`, `src/core/collab/ServiceVault.cpp`, `src/core/collab/Service.h`, `src/ui/LiveSync*`. Suites: v0115n, v0112n, v0112t.
- **speed-goals** (untested): The system test reports a speed goal that is missed by a little as a line "GOAL" and not as a failure. The hard limit beside it (1.5 seconds for a word on the other device) still fails. Files: `tests/crashsafe/cs_common.cpp`, `tests/crashsafe/cs_livesync.cpp`. Suites: none.
- **word-contents** (verified): The table of contents of a compiled Word file shows the names of the chapters with links to their places before Word has updated it, and after No, instead of a note. Its entries have the indent of their level and not that of a paragraph. Files: `src/compile/DocxWriter.cpp`. Suites: v0115t, qb_tests, v0112h.

### Fixed
- **clean-up-in-a-synced-folder** (verified): Check and Clean Up works for a shared project that lies in the folder of OneDrive or another sync program; 0.114 refused it by the name of the folder. The Overview says how many files of an earlier cleanup such a program brought back. Sharing a project or putting it on the server from such a folder no longer asks first, and no window advises to move the project. Files: `src/core/ProjectCleanup.cpp`, `src/core/ProjectCleanup.h`, `src/ui/ProjectCheckDialog.cpp`, `src/ui/SharedFolder.cpp`, `src/ui/SharedFolder.h`, `src/ui/LiveSyncUi.cpp`, `src/ui/PutOnServerDialog.cpp`, `src/core/collab/Service.cpp`. Suites: v0114f, v0114c.
- **copy-without-the-owners-public-keys** (verified): A device that joined an encrypted project of before 0.113 on a server before it was allowed there gets the public parts of the owner's keys when it is allowed, and goes on in the copy that it has. Before, the server ended this copy, and the device had to join once more. Files: `src/core/collab/KeyAccess.*`, `src/core/collab/Service.cpp`. Suites: v0115n, v0112n.
- **hosting-back-to-the-server** (verified): A Quillbinder server gets the hosting of a project back also when a file in the folder of the hosting device was changed from outside before its first start with 0.114. The server compares its copy with the host's after a hand-over that was refused, a text that differs becomes a question with both versions, and the next hand-over goes through. Before, the PC hosted the project for good, and the server only followed. Files: `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSession.h`, `src/core/collab/Service.cpp`. Suites: v0114f, v0115h.
- **recovery-sheet-letters** (verified): A recovery sheet that was saved as a PDF no longer joins letters such as ff and fi into one sign, so its words can be copied and used as a password in GnuPG and Kleopatra. Quillbinder accepts the words of older sheets with such signs as well. Files: `src/ui/RecoverySheet.cpp`, `src/core/crypto/ProjectKeys.cpp`. Suites: v0115k, v0113u, v0113d.
- **two-snapshots-of-one-moment** (verified): Two snapshots of the same document that two devices without a connection take at the same moment both keep their titles when the devices meet. Files: `src/core/collab/Reconcile.cpp`. Suites: v0111r, lsr.

### Removed
- **official-server-choice** (verified): The choice of the official connecting server and its Legal Notice are gone from the Live Sync page, and the Legal Notice from the download page. The address of a sync server is typed in; a device that used quillbinder.net has it in the field and stays connected, and the download page names it. Files: `src/ui/LiveSyncPage.*`, `src/ui/LiveSyncControl.*`, `src/ui/LiveSyncDialogs.*`, `resources/legal/`, `tools/download-page.py`. Suites: v0115a, v0106b, wan2, syncserver.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **clean-up-in-a-synced-folder** (verified): Check and Clean Up works for a shared project that lies in the folder of OneDrive or another sync program; 0.114 refused it by the name of the folder. The Overview says how many files of an earlier cleanup such a program brought back. Sharing a project or putting it on the server from such a folder no longer asks first, and no window advises to move the project.
- **closing-hands-over-to-the-server** (verified): Closing the last window on a device that hosts hands the hosting over to a connected Quillbinder server, with the last words typed and without a question. A small window with Cancel shows when it takes longer than a moment, also when the hosting is just moving or the server was connected a moment ago. The question "Close and Stop Hosting" comes only when no server is connected or when it does not take over within 20 seconds.
- **encrypted-projects-off-the-list** (verified): File > Options > Encryption has a button Remove From the List... for the encrypted projects of this device. Only the entry goes; the project, its backups, and the access of this device stay, and opening the project brings the entry back.
- **format-bar-colors** (verified): The two color buttons of the format bar show the color of the text at the cursor or of the selection, and no longer the color that the next click would apply. A click on a button opens the colors, with the one used last in front, so that a finger reaches them, too.
- **leave-a-joined-project-that-does-not-open** (verified): Join a Project... lists this device's copies that cannot be opened (the folder is gone, the files are damaged, no key here opens them, or nobody has let this device in yet), with the button Leave...; after it the project is offered again. The message of a copy that does not open names this way.
- **nas-locks-need-a-yes** (verified): Changing the locks of the encrypted projects on the server's page takes effect only after a yes on one of the devices that the locks allow so far; the question names the new locks and every new device. When none of these devices is left, the page sets the encrypted projects and their locks aside, whole and still encrypted, and new locks can be set up.
- **official-server-choice** (verified): The choice of the official connecting server and its Legal Notice are gone from the Live Sync page, and the Legal Notice from the download page. The address of a sync server is typed in; a device that used quillbinder.net has it in the field and stays connected, and the download page names it.
- **sync-server-login** (verified): A sync server for Live Sync over the internet can ask for a user name and a password: the set-up on the server asks who may use it, short commands add and remove people, and the Live Sync page and a project's own sync server have two fields for the login. Servers and devices with a server code go on working, and a server can still be open to everyone.

### Behavior
- **clean-up-in-a-synced-folder** (verified): Check and Clean Up works for a shared project that lies in the folder of OneDrive or another sync program; 0.114 refused it by the name of the folder. The Overview says how many files of an earlier cleanup such a program brought back. Sharing a project or putting it on the server from such a folder no longer asks first, and no window advises to move the project.
- **closing-hands-over-to-the-server** (verified): Closing the last window on a device that hosts hands the hosting over to a connected Quillbinder server, with the last words typed and without a question. A small window with Cancel shows when it takes longer than a moment, also when the hosting is just moving or the server was connected a moment ago. The question "Close and Stop Hosting" comes only when no server is connected or when it does not take over within 20 seconds.
- **copy-without-the-owners-public-keys** (verified): A device that joined an encrypted project of before 0.113 on a server before it was allowed there gets the public parts of the owner's keys when it is allowed, and goes on in the copy that it has. Before, the server ended this copy, and the device had to join once more.
- **encrypted-projects-off-the-list** (verified): File > Options > Encryption has a button Remove From the List... for the encrypted projects of this device. Only the entry goes; the project, its backups, and the access of this device stay, and opening the project brings the entry back.
- **format-bar-colors** (verified): The two color buttons of the format bar show the color of the text at the cursor or of the selection, and no longer the color that the next click would apply. A click on a button opens the colors, with the one used last in front, so that a finger reaches them, too.
- **hosting-back-to-the-server** (verified): A Quillbinder server gets the hosting of a project back also when a file in the folder of the hosting device was changed from outside before its first start with 0.114. The server compares its copy with the host's after a hand-over that was refused, a text that differs becomes a question with both versions, and the next hand-over goes through. Before, the PC hosted the project for good, and the server only followed.
- **leave-a-joined-project-that-does-not-open** (verified): Join a Project... lists this device's copies that cannot be opened (the folder is gone, the files are damaged, no key here opens them, or nobody has let this device in yet), with the button Leave...; after it the project is offered again. The message of a copy that does not open names this way.
- **nas-locks-need-a-yes** (verified): Changing the locks of the encrypted projects on the server's page takes effect only after a yes on one of the devices that the locks allow so far; the question names the new locks and every new device. When none of these devices is left, the page sets the encrypted projects and their locks aside, whole and still encrypted, and new locks can be set up.
- **official-server-choice** (verified): The choice of the official connecting server and its Legal Notice are gone from the Live Sync page, and the Legal Notice from the download page. The address of a sync server is typed in; a device that used quillbinder.net has it in the field and stays connected, and the download page names it.
- **recovery-sheet-letters** (verified): A recovery sheet that was saved as a PDF no longer joins letters such as ff and fi into one sign, so its words can be copied and used as a password in GnuPG and Kleopatra. Quillbinder accepts the words of older sheets with such signs as well.
- **sync-server-login** (verified): A sync server for Live Sync over the internet can ask for a user name and a password: the set-up on the server asks who may use it, short commands add and remove people, and the Live Sync page and a project's own sync server have two fields for the login. Servers and devices with a server code go on working, and a server can still be open to everyone.
- **two-snapshots-of-one-moment** (verified): Two snapshots of the same document that two devices without a connection take at the same moment both keep their titles when the devices meet.

### File formats
- **word-contents** (verified): The table of contents of a compiled Word file shows the names of the chapters with links to their places before Word has updated it, and after No, instead of a note. Its entries have the indent of their level and not that of a paragraph.

### Interfaces
- **sync-server-login** (verified): A sync server for Live Sync over the internet can ask for a user name and a password: the set-up on the server asks who may use it, short commands add and remove people, and the Live Sync page and a project's own sync server have two fields for the login. Servers and devices with a server code go on working, and a server can still be open to everyone.

### Protocols
- **copy-without-the-owners-public-keys** (verified): A device that joined an encrypted project of before 0.113 on a server before it was allowed there gets the public parts of the owner's keys when it is allowed, and goes on in the copy that it has. Before, the server ended this copy, and the device had to join once more.
- **nas-locks-need-a-yes** (verified): Changing the locks of the encrypted projects on the server's page takes effect only after a yes on one of the devices that the locks allow so far; the question names the new locks and every new device. When none of these devices is left, the page sets the encrypted projects and their locks aside, whole and still encrypted, and new locks can be set up.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0115a, v0115b, v0115h, v0115j, v0115k, v0115n, v0115t
- Changed: lsr, qb_tests, syncserver, v0104a, v0106b, v0111r, v0112n, v0112t, v0113n, v0114f, v017, wan2
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs.h`, `tests/crashsafe/cs_common.cpp`, `tests/crashsafe/cs_livesync.cpp`, `tests/keys_fixture.h`, `tests/nas_keys_fixture.h`, `tests/nas_locks_fixture.h`, `tests/server/relay-run.sh`, `tests/v0115_home.h`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 174 checks |
| ls10 | passed | 204 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 316 checks |
| ls5 | passed | 289 checks |
| ls6 | passed | 229 checks |
| ls7 | passed | 238 checks |
| ls8 | passed | 156 checks |
| ls9 | passed | 113 checks |
| lsr | passed | 132 checks |
| lsroute | passed | 15 checks |
| lsx | passed | 50 checks |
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
| models8 | passed | 13 checks |
| notesplain | passed | 22 checks |
| qb_tests | passed | 401 checks |
| relgate | passed | 84 checks |
| saveas | passed | 58 checks |
| secwatch | passed | 90 checks |
| sticky | passed | 90 checks |
| storyarc | passed | 53 checks |
| stshard | passed | 38 checks |
| syncserver | passed | 60 checks |
| translator | passed | 120 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 85 checks |
| v0100f | passed | 61 checks |
| v0100g | passed | 56 checks |
| v0100h | passed | 34 checks |
| v0100i | passed | 72 checks |
| v0100j | passed | 95 checks |
| v0100k | passed | 39 checks |
| v0100l | passed | 27 checks |
| v0100n | passed | 37 checks |
| v0100o | passed | 59 checks |
| v0100p | passed | 38 checks |
| v0100q | passed | 13 checks |
| v0100r | passed | 21 checks |
| v0100s | passed | 33 checks |
| v0100t | passed | 39 checks |
| v0100u | passed | 36 checks |
| v0100x | passed | 9 checks |
| v0102a | passed | 48 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 37 checks |
| v0105a | passed | 83 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 93 checks |
| v0106b | passed | 92 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v0109b | passed | 34 checks |
| v0111b | passed | 110 checks |
| v0111f | passed | 147 checks |
| v0111i | passed | 53 checks |
| v0111n | passed | 155 checks |
| v0111q | passed | 82 checks |
| v0111r | passed | 79 checks |
| v0112b | passed | 42 checks |
| v0112g | passed | 54 checks |
| v0112h | passed | 76 checks |
| v0112n | passed | 417 checks |
| v0112p | passed | 63 checks |
| v0112r | passed | 17 checks |
| v0112t | passed | 116 checks |
| v0113c | passed | 55 checks |
| v0113d | passed | 123 checks |
| v0113k | passed | 122 checks |
| v0113n | passed | 262 checks |
| v0113s | passed | 269 checks |
| v0113u | passed | 64 checks |
| v0114b | passed | 104 checks |
| v0114c | passed | 516 checks |
| v0114e | passed | 71 checks |
| v0114f | passed | 215 checks |
| v0114l | passed | 69 checks |
| v0114o | passed | 47 checks |
| v0114r | passed | 82 checks |
| v0114s | passed | 65 checks |
| v0115a | passed | 52 checks |
| v0115b | passed | 44 checks |
| v0115h | passed | 81 checks |
| v0115j | passed | 78 checks |
| v0115k | passed | 28 checks |
| v0115n | passed | 117 checks |
| v0115t | passed | 15 checks |
| v017 | passed | 132 checks |
| v018 | passed | 56 checks |
| v019 | passed | 61 checks |
| v020 | passed | 122 checks |
| v021 | passed | 109 checks |
| v0211 | passed | 90 checks |
| v0212 | passed | 104 checks |
| v040 | passed | 52 checks |
| v0401 | passed | 26 checks |
| v0402 | passed | 89 checks |
| v0403 | passed | 60 checks |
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
| v064 | passed | 99 checks |
| v0641 | passed | 27 checks |
| v0642 | passed | 47 checks |
| v0650 | passed | 59 checks |
| v0700 | passed | 63 checks |
| v0810 | passed | 43 checks |
| v0811 | passed | 22 checks |
| v0812 | passed | 56 checks |
| v0813 | passed | 99 checks |
| v0900 | passed | 101 checks |
| v0901 | passed | 84 checks |
| v0902 | passed | 62 checks |
| v0903 | passed | 39 checks |
| v0904 | passed | 12 checks |
| v0910 | passed | 41 checks |
| v0911 | passed | 48 checks |
| v0913 | passed | 32 checks |
| v0920 | passed | 106 checks |
| v0930 | passed | 72 checks |
| v0930b | passed | 36 checks |
| v0930c | passed | 19 checks |
| v0930d | passed | 90 checks |
| v0930e | passed | 38 checks |
| v0930f | passed | 50 checks |
| v0931 | passed | 30 checks |
| v0940a | passed | 38 checks |
| v0940b | passed | 86 checks |
| v0940c | passed | 49 checks |
| v0940d | passed | 100 checks |
| v0940e | passed | 90 checks |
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
| v0990f | passed | 239 checks |
| v0990g | passed | 61 checks |
| v0990h | passed | 112 checks |
| v0990j | passed | 159 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 62 checks |
| v1000a | passed | 43 checks |
| v1000b | passed | 49 checks |
| v1100a | passed | 39 checks |
| v1100t | passed | 215 checks |
| v1100z | passed | 46 checks |
| v1101l | passed | 203 checks |
| verlines | passed | 21 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- Entry speed-goals: untested
- File without an entry: `CMakeLists.txt`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/i18n/de/nas-guide.md`
- File without an entry: `docs/manual.md`
- File without an entry: `docs/nas-guide.md`
- File without an entry: `nas-server/compose-de.yaml`
- File without an entry: `nas-server/compose.yaml`
- File without an entry: `resources/resources.qrc`
- File without an entry: `translations/quillbinder_de.qm`
- File without an entry: `translations/quillbinder_de.ts`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `docs/i18n/de/manual.md` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `docs/i18n/de/nas-guide.md` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `docs/manual.md` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `docs/nas-guide.md` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `nas-server/compose-de.yaml` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `nas-server/compose.yaml` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `resources/resources.qrc` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `translations/quillbinder_de.qm` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
- `translations/quillbinder_de.ts` (changed): 393aca84 Merge the repair of closing: no question while the hosting moves to the server (pull request #146) [skip ci]
