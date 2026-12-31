# Quillbinder 0.114.0 beta (Linux)

| | |
|---|---|
| Version | 0.114.0 beta |
| Release | tested |
| Tag | v0.114.0-beta |
| Source commit | 02f836dd3d1fe786776e2f2bba5a0bc49f73e996, 2026-12-31 09:21 UTC |
| Previous release | v0.113.0-beta, 1289943213608b3a2c7795d32ad7bee2b218592c |
| Commits | 4 |

## 1 Functionality

### Added
- **check-and-clean-up-looks** (verified): Project > Check and Clean Up... looks through the project, its snapshots, everything put aside, and its backups, and lists the sentences that stand only in an old copy, what takes up space, and files that cannot be read. This part only looks and changes nothing. Files: `src/core/ProjectCheck.h`, `src/core/ProjectCheck.cpp`, `src/ui/ProjectCheckDialog.h`, `src/ui/ProjectCheckDialog.cpp`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowExtras.cpp`. Suites: v0114c, m13.
- **check-and-clean-up-puts-aside** (verified): The window of Project > Check and Clean Up has a second part now that puts old copies, unused files, and backups aside, after every sentence that stands only in them was written into the project's collection of old passages and read again; one missing sentence brings everything back. The way back works for 30 days, also when the project was encrypted, decrypted, or given other keys since; what belongs to all devices of a project that was shared since stays aside while it is shared. Files: `src/core/ProjectCleanup.h`, `src/core/ProjectCleanup.cpp`, `src/core/OldPassages.h`, `src/core/OldPassages.cpp`, `src/core/ProjectCheck.h`, `src/core/ProjectCheck.cpp`, `src/core/BackupFonts.cpp`, `src/core/Snapshots.h`, `src/core/Snapshots.cpp`, `src/core/collab/Gate.h`, `src/core/collab/ServiceClient.h`, `src/core/collab/ServiceClient.cpp`, `src/ui/ProjectCheckDialog.h`, `src/ui/ProjectCheckDialog.cpp`, `src/ui/ProjectCheckDialogClean.cpp`, `src/ui/ProjectCheckParts.h`, `src/ui/MainWindow.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowExtras.cpp`. Suites: v0114c, v0114l, v0114b, ls3.
- **check-without-opening-first** (verified): File > Check and Clean Up a Project..., and a button beside Open in the start window, start the check without opening the project first: the project is chosen there, an encrypted one asks for the six words when this device has no access to it, and the window for checking comes at once. Files: `src/ui/StartDialog.h`, `src/ui/StartDialog.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowBars.cpp`. Suites: v0114c, m13, v0990g.
- **synced-folder-told** (verified): A window tells when a shared project lies in the folder of a sync program or such a program changed files in it, and how to get the project out of there. Share This Project and Put on the Server ask before they share a project in such a folder. Files: `src/ui/SharedFolder.cpp`, `src/ui/SharedFolder.h`, `src/ui/LiveSyncUi.cpp`, `src/ui/LiveSyncUi.h`, `src/ui/LiveSyncControl.h`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/LiveSyncServiceControl.h`, `src/ui/PutOnServerDialog.cpp`. Suites: v0114f.

### Changed
- **fonts-beside-backups** (verified): The fonts of a project lie once in the backup folder, in the folder Quillbinder fonts with the project's ID, and no longer in every backup. Restore From Backup and Decrypt a Project put them back; Back Up To and a backup that waits have them inside. Version 0.113 opens such a backup with every text and without the fonts. Files: `src/core/BackupFonts.cpp`, `src/core/BackupFonts.h`, `src/core/Backup.cpp`, `src/core/Backup.h`, `src/core/Zip.cpp`, `src/core/Zip.h`, `src/core/DecryptCopy.cpp`, `src/core/crypto/ProjectKeys.cpp`, `src/core/crypto/ProjectKeys.h`, `src/ui/MainWindow.cpp`. Suites: v0114b, v0111f, v0111b, v0113d.
- **no-backup-without-a-change** (verified): When a project is closed, opened, or saved by hand, a backup is made only when something has changed since the last complete one of this device and that one is still there and whole. Back Up Now and Back Up To always make one. Files: `src/core/Backup.cpp`, `src/core/Backup.h`, `src/ui/MainWindow.cpp`. Suites: v0114b, v0111b.
- **one-place-for-models-and-parts** (verified): The AI models, voices and dictionaries of every function are in one list under File > Options > General > AI Models, and the page of each function has one line with one Download button. The three engines are parts of the program and are put back from the program's own files when one is missing or damaged. The tool interface is 1.9 (ToolModelFiles: files of a model from a folder, what a model is). Files: `src/core/Addons.*`, `src/core/AiCatalog.*`, `src/core/AiEngine.cpp`, `src/core/VoiceEngine.cpp`, `src/main.cpp`, `src/ui/AddonDialogs.*`, `src/ui/AiDownloadRow.*`, `src/ui/AiDownloads.*`, `src/ui/AiEngineBar.*`, `src/ui/AiInstallPanel.*`, `src/ui/AiModelForm.*`, `src/ui/AiModelList.*`, `src/ui/ToolAiModels.*`, `src/ui/ToolHost.*`, `src/ui/OptionsDialog.*`, `src/ui/PronunciationDialog.*`, `src/ui/handwriting/`, `src/tools/ToolApi.h`, `plugins/tools/speech-transcription/`, `plugins/tools/transcription-model/`, `addons/translation-proofreading/`. Suites: v0114o, v0111i, v0100f, v0100g, v0100h, v0100j, v0100l, v0990h, translator.
- **packed-before-encryption** (verified): The files of an encrypted project are packed before they are encrypted, when that makes them smaller. An encrypted project and its backups take about as much room as without encryption. Every version since 0.99.0 reads both kinds; a file from before is packed at its next save. Files: `src/core/crypto/OpenPgp.cpp`, `src/core/crypto/OpenPgp.h`. Suites: v0114b, v0990e, v0990f.
- **six-words-are-the-password** (verified): The recovery sheet, the README of every encrypted backup, the guide under Help, and the manual say that the six words, with one space between them, are the password that Kleopatra or GnuPG asks for. The name of a new recovery key says it as well, because that name is the only text of ours in the window of those programs; the files stay readable for 0.113. Files: `src/core/crypto/ProjectKeys.h`, `src/core/crypto/ProjectKeys.cpp`, `src/core/Project.cpp`, `src/core/Backup.cpp`, `src/core/DecryptCopy.cpp`, `src/ui/RecoverySheet.cpp`. Suites: v0113d, v0113k, v0113u, v0114c.

### Fixed
- **check-and-clean-up-earlier-sharing** (verified): Project > Check and Clean Up... also compares the texts that an earlier sharing left behind (livesync-local/earlier) and the texts of recovery drafts. Files: `src/core/ProjectCheck.cpp`. Suites: v0114c.
- **full-drive-whole-copy** (verified): A device that ended in the middle of taking in changes and started again with a full drive counted as up to date with the versions of before, so a document made then became a draft. The versions are written first now, and the next connection compares everything again when that fails. Files: `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSession.h`. Suites: ls4, lsr.
- **live-sync-icons-stay** (verified): The network icons beside the state of Live Sync, in the footer of the binder or the editor, keep their place when the word of the state changes. The room is that of the longest word; in a narrow binder a longer word ends in "..." and the tool tip shows it whole. Files: `src/ui/LiveSyncUi.cpp`, `src/ui/LiveSyncUi.h`, `src/core/collab/StatusModel.h`. Suites: v0114s, ls7.
- **live-sync-switches-jump-back** (verified): OK or Apply in File > Options, set to "This project", put the switches and the sync server of Live Sync back to what they were when the project was opened. It takes only what was changed in the window itself. Files: `src/core/SettingsLayer.cpp`, `src/ui/LiveSyncControl.cpp`. Suites: v0113n, v062.
- **lock-after-the-window** (verified): A document stayed "being edited on" a device whose project was closed within a few seconds after the connection to the other devices had come back, until the program there ended. A lock that comes after the last window is closed goes back at once now. Files: `src/core/collab/Service.cpp`, `src/core/collab/ClientSession.cpp`. Suites: ls4, ls10, v0113n.
- **one-size-in-32768** (verified): An encrypted file of more than 32 kB whose size inside the encryption was an exact multiple of 32768 bytes was refused as damaged although it was intact, in every version since 0.99.0. The library is patched and reads it, and the program writes no file of that size any more, so earlier versions read every new one. Files: `src/core/crypto/OpenPgp.cpp`, `src/core/crypto/OpenPgp.h`, `src/core/collab/Reseal.cpp`. Suites: v0114e, v0114b, v0990e, v0112n.
- **read-aloud-voices** (verified): Read Aloud fetches the voices of the language in use whenever they are missing, starts with the program's language, and says on its page what is missing and why no speed is measured. The button Measure starts the speed test, a reading measures the speed by itself from its second sentence on, and a test that a reading ended is taken up again. Files: `src/core/ReadAloud.cpp`, `src/core/ReadAloud.h`, `src/ui/ReadAloudPage.cpp`, `src/ui/ReadAloudPage.h`, `src/ui/ReadAloudController.cpp`, `src/ui/ReadAloudController.h`, `src/ui/AiDownloads.cpp`, `src/ui/AiDownloads.h`, `src/ui/Language.cpp`. Suites: v0114r, v0990n, v0990h, v0100s, v0100o.
- **save-as-shared-by-nobody** (verified): A project saved under a new name, and a copy made under Export, left the marks of Live Sync's sharing in the new project, which was then refused as shared by another device. They stay with the original now; the text that was not sent yet is in both. Files: `src/import/ScrivenerFormat.cpp`. Suites: v0113n.
- **shared-by-an-earlier-setup** (verified): After a device was set up anew, Share and Put on the Server refused a project that the same device shared before, and told the writer to delete a folder. They ask now: the window names the device and the day, and "It Is Not Shared Any More" moves what the earlier sharing left to livesync-local/earlier in the project's folder. A host that is paired with this device is never put aside. Files: `src/core/collab/Service.cpp`, `src/core/collab/Service.h`, `src/ui/LiveSyncDialogs.cpp`, `src/ui/LiveSyncUi.cpp`, `src/ui/PutOnServerDialog.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/LiveSyncControl.h`. Suites: v0113n, ls5, v0111n.
- **shared-folder-moved** (verified): The folder of a shared project that was moved or copied by hand opened as a project of its own without a word, and nothing written there reached the other devices. The program asks now, and Go On Sharing From Here takes up the sharing at the new place. Files: `src/ui/SharedFolder.cpp`, `src/ui/SharedFolder.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindowLiveSync.cpp`, `src/core/collab/Service.cpp`. Suites: v0114f.
- **synced-folder-copies** (verified): A project no longer opens with a copy of its project file that a sync program put beside it, also when that copy is the newer file. In a shared project such copies are moved to the folder settings/conflicts, and the other devices do not get them. Files: `src/core/SyncSafety.cpp`, `src/core/SyncSafety.h`, `src/core/Project.cpp`, `src/core/DecryptCopy.cpp`. Suites: v0114f.
- **synced-folder-older-text** (verified): An older text that a sync program such as OneDrive put into the folder of a shared project was taken for the newest one, and the next sentence replaced the newer text on every device. Live Sync now knows which files it wrote itself: the newest text stays or comes back, and a text that it does not know becomes a question with both versions. Files: `src/core/collab/KnownFiles.cpp`, `src/core/collab/KnownFiles.h`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSession.h`, `src/core/collab/ClientSettle.cpp`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/HostBackup.cpp`, `src/core/collab/Versions.cpp`, `src/core/collab/Versions.h`, `src/core/collab/Service.cpp`, `src/core/collab/Service.h`, `src/core/collab/ServiceClient.cpp`, `src/core/collab/ServiceClient.h`, `src/core/collab/ServiceProtocol.h`, `src/core/collab/Gate.cpp`, `src/core/collab/Gate.h`, `src/core/collab/Registry.cpp`, `src/core/collab/Registry.h`, `src/core/collab/Questions.cpp`, `src/core/collab/Authority.h`, `src/core/collab/Handover.cpp`, `src/core/SaveBatch.cpp`, `src/core/SaveBatch.h`, `src/core/DocumentStore.cpp`, `src/core/MindMap.cpp`. Suites: v0114f, v0113n, ls4, ls5, v0111q.

### Removed
- **old-options-and-menus-removed** (verified): Gone are the windows AI Models, All AI Models and Install Handwriting, the buttons that installed an engine, the command Install Update or Add-on, the versions of the program and Open Folder in the Add-on Manager, the notice about new parts after an update, the page Extras > Add-ons and Plugins, and the menu Decoding. Program updates of the old kind that lie on the disk are removed at the start. Files: `src/core/Addons.*`, `src/ui/AddonDialogs.*`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowTools.cpp`, `src/ui/OptionsDialog.*`, `src/ui/CrashDialogs.cpp`, `plugins/media/MediaEngine.cpp`, `docs/manual.md`, `docs/i18n/de/manual.md`. Suites: v0114o, m11, m13, v021, v050, v0901, v0940b, v0940e.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **check-and-clean-up-looks** (verified): Project > Check and Clean Up... looks through the project, its snapshots, everything put aside, and its backups, and lists the sentences that stand only in an old copy, what takes up space, and files that cannot be read. This part only looks and changes nothing.
- **check-and-clean-up-puts-aside** (verified): The window of Project > Check and Clean Up has a second part now that puts old copies, unused files, and backups aside, after every sentence that stands only in them was written into the project's collection of old passages and read again; one missing sentence brings everything back. The way back works for 30 days, also when the project was encrypted, decrypted, or given other keys since; what belongs to all devices of a project that was shared since stays aside while it is shared.
- **check-without-opening-first** (verified): File > Check and Clean Up a Project..., and a button beside Open in the start window, start the check without opening the project first: the project is chosen there, an encrypted one asks for the six words when this device has no access to it, and the window for checking comes at once.
- **live-sync-icons-stay** (verified): The network icons beside the state of Live Sync, in the footer of the binder or the editor, keep their place when the word of the state changes. The room is that of the longest word; in a narrow binder a longer word ends in "..." and the tool tip shows it whole.
- **old-options-and-menus-removed** (verified): Gone are the windows AI Models, All AI Models and Install Handwriting, the buttons that installed an engine, the command Install Update or Add-on, the versions of the program and Open Folder in the Add-on Manager, the notice about new parts after an update, the page Extras > Add-ons and Plugins, and the menu Decoding. Program updates of the old kind that lie on the disk are removed at the start.
- **one-place-for-models-and-parts** (verified): The AI models, voices and dictionaries of every function are in one list under File > Options > General > AI Models, and the page of each function has one line with one Download button. The three engines are parts of the program and are put back from the program's own files when one is missing or damaged. The tool interface is 1.9 (ToolModelFiles: files of a model from a folder, what a model is).
- **read-aloud-voices** (verified): Read Aloud fetches the voices of the language in use whenever they are missing, starts with the program's language, and says on its page what is missing and why no speed is measured. The button Measure starts the speed test, a reading measures the speed by itself from its second sentence on, and a test that a reading ended is taken up again.
- **shared-by-an-earlier-setup** (verified): After a device was set up anew, Share and Put on the Server refused a project that the same device shared before, and told the writer to delete a folder. They ask now: the window names the device and the day, and "It Is Not Shared Any More" moves what the earlier sharing left to livesync-local/earlier in the project's folder. A host that is paired with this device is never put aside.
- **shared-folder-moved** (verified): The folder of a shared project that was moved or copied by hand opened as a project of its own without a word, and nothing written there reached the other devices. The program asks now, and Go On Sharing From Here takes up the sharing at the new place.
- **six-words-are-the-password** (verified): The recovery sheet, the README of every encrypted backup, the guide under Help, and the manual say that the six words, with one space between them, are the password that Kleopatra or GnuPG asks for. The name of a new recovery key says it as well, because that name is the only text of ours in the window of those programs; the files stay readable for 0.113.
- **synced-folder-told** (verified): A window tells when a shared project lies in the folder of a sync program or such a program changed files in it, and how to get the project out of there. Share This Project and Put on the Server ask before they share a project in such a folder.

### Behavior
- **check-and-clean-up-earlier-sharing** (verified): Project > Check and Clean Up... also compares the texts that an earlier sharing left behind (livesync-local/earlier) and the texts of recovery drafts.
- **check-and-clean-up-looks** (verified): Project > Check and Clean Up... looks through the project, its snapshots, everything put aside, and its backups, and lists the sentences that stand only in an old copy, what takes up space, and files that cannot be read. This part only looks and changes nothing.
- **check-and-clean-up-puts-aside** (verified): The window of Project > Check and Clean Up has a second part now that puts old copies, unused files, and backups aside, after every sentence that stands only in them was written into the project's collection of old passages and read again; one missing sentence brings everything back. The way back works for 30 days, also when the project was encrypted, decrypted, or given other keys since; what belongs to all devices of a project that was shared since stays aside while it is shared.
- **fonts-beside-backups** (verified): The fonts of a project lie once in the backup folder, in the folder Quillbinder fonts with the project's ID, and no longer in every backup. Restore From Backup and Decrypt a Project put them back; Back Up To and a backup that waits have them inside. Version 0.113 opens such a backup with every text and without the fonts.
- **full-drive-whole-copy** (verified): A device that ended in the middle of taking in changes and started again with a full drive counted as up to date with the versions of before, so a document made then became a draft. The versions are written first now, and the next connection compares everything again when that fails.
- **live-sync-switches-jump-back** (verified): OK or Apply in File > Options, set to "This project", put the switches and the sync server of Live Sync back to what they were when the project was opened. It takes only what was changed in the window itself.
- **lock-after-the-window** (verified): A document stayed "being edited on" a device whose project was closed within a few seconds after the connection to the other devices had come back, until the program there ended. A lock that comes after the last window is closed goes back at once now.
- **no-backup-without-a-change** (verified): When a project is closed, opened, or saved by hand, a backup is made only when something has changed since the last complete one of this device and that one is still there and whole. Back Up Now and Back Up To always make one.
- **old-options-and-menus-removed** (verified): Gone are the windows AI Models, All AI Models and Install Handwriting, the buttons that installed an engine, the command Install Update or Add-on, the versions of the program and Open Folder in the Add-on Manager, the notice about new parts after an update, the page Extras > Add-ons and Plugins, and the menu Decoding. Program updates of the old kind that lie on the disk are removed at the start.
- **one-place-for-models-and-parts** (verified): The AI models, voices and dictionaries of every function are in one list under File > Options > General > AI Models, and the page of each function has one line with one Download button. The three engines are parts of the program and are put back from the program's own files when one is missing or damaged. The tool interface is 1.9 (ToolModelFiles: files of a model from a folder, what a model is).
- **one-size-in-32768** (verified): An encrypted file of more than 32 kB whose size inside the encryption was an exact multiple of 32768 bytes was refused as damaged although it was intact, in every version since 0.99.0. The library is patched and reads it, and the program writes no file of that size any more, so earlier versions read every new one.
- **packed-before-encryption** (verified): The files of an encrypted project are packed before they are encrypted, when that makes them smaller. An encrypted project and its backups take about as much room as without encryption. Every version since 0.99.0 reads both kinds; a file from before is packed at its next save.
- **read-aloud-voices** (verified): Read Aloud fetches the voices of the language in use whenever they are missing, starts with the program's language, and says on its page what is missing and why no speed is measured. The button Measure starts the speed test, a reading measures the speed by itself from its second sentence on, and a test that a reading ended is taken up again.
- **save-as-shared-by-nobody** (verified): A project saved under a new name, and a copy made under Export, left the marks of Live Sync's sharing in the new project, which was then refused as shared by another device. They stay with the original now; the text that was not sent yet is in both.
- **shared-by-an-earlier-setup** (verified): After a device was set up anew, Share and Put on the Server refused a project that the same device shared before, and told the writer to delete a folder. They ask now: the window names the device and the day, and "It Is Not Shared Any More" moves what the earlier sharing left to livesync-local/earlier in the project's folder. A host that is paired with this device is never put aside.
- **shared-folder-moved** (verified): The folder of a shared project that was moved or copied by hand opened as a project of its own without a word, and nothing written there reached the other devices. The program asks now, and Go On Sharing From Here takes up the sharing at the new place.
- **synced-folder-copies** (verified): A project no longer opens with a copy of its project file that a sync program put beside it, also when that copy is the newer file. In a shared project such copies are moved to the folder settings/conflicts, and the other devices do not get them.
- **synced-folder-older-text** (verified): An older text that a sync program such as OneDrive put into the folder of a shared project was taken for the newest one, and the next sentence replaced the newer text on every device. Live Sync now knows which files it wrote itself: the newest text stays or comes back, and a text that it does not know becomes a question with both versions.
- **synced-folder-told** (verified): A window tells when a shared project lies in the folder of a sync program or such a program changed files in it, and how to get the project out of there. Share This Project and Put on the Server ask before they share a project in such a folder.

### File formats
- **check-and-clean-up-puts-aside** (verified): The window of Project > Check and Clean Up has a second part now that puts old copies, unused files, and backups aside, after every sentence that stands only in them was written into the project's collection of old passages and read again; one missing sentence brings everything back. The way back works for 30 days, also when the project was encrypted, decrypted, or given other keys since; what belongs to all devices of a project that was shared since stays aside while it is shared.
- **fonts-beside-backups** (verified): The fonts of a project lie once in the backup folder, in the folder Quillbinder fonts with the project's ID, and no longer in every backup. Restore From Backup and Decrypt a Project put them back; Back Up To and a backup that waits have them inside. Version 0.113 opens such a backup with every text and without the fonts.
- **packed-before-encryption** (verified): The files of an encrypted project are packed before they are encrypted, when that makes them smaller. An encrypted project and its backups take about as much room as without encryption. Every version since 0.99.0 reads both kinds; a file from before is packed at its next save.
- **six-words-are-the-password** (verified): The recovery sheet, the README of every encrypted backup, the guide under Help, and the manual say that the six words, with one space between them, are the password that Kleopatra or GnuPG asks for. The name of a new recovery key says it as well, because that name is the only text of ours in the window of those programs; the files stay readable for 0.113.

### Interfaces
- **one-place-for-models-and-parts** (verified): The AI models, voices and dictionaries of every function are in one list under File > Options > General > AI Models, and the page of each function has one line with one Download button. The three engines are parts of the program and are put back from the program's own files when one is missing or damaged. The tool interface is 1.9 (ToolModelFiles: files of a model from a folder, what a model is).

### Protocols
- **synced-folder-older-text** (verified): An older text that a sync program such as OneDrive put into the folder of a shared project was taken for the newest one, and the next sentence replaced the newer text on every device. Live Sync now knows which files it wrote itself: the newest text stays or comes back, and a text that it does not know becomes a question with both versions.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0114b, v0114c, v0114e, v0114f, v0114l, v0114o, v0114r, v0114s
- Changed: addonentry, ls10, ls3, ls4, m11, m13, translator, v0100f, v0100g, v0100h, v0100j, v0100k, v0100l, v0100o, v0100p, v0100r, v0111b, v0111f, v0111i, v0113d, v0113k, v0113n, v0113u, v021, v050, v060, v0601, v061, v0810, v0901, v0920, v0930c, v0940b, v0940e, v0990b, v0990g, v0990h, v0990j, v0990m, v0990o
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs_audit.cpp`, `tests/crashsafe/cs_list.cpp`, `tests/crashsafe/cs_new0100.cpp`, `tests/crashsafe/cs_new0100b.cpp`, `tests/crashsafe/cs_new099c.cpp`, `tests/keys_fixture.h`, `tests/nas_fixture.h`, `tests/test-only-files.txt`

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
| lsr | passed | 131 checks |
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
| syncserver | passed | 56 checks |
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
| v0104a | passed | 40 checks |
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
| v0111r | passed | 76 checks |
| v0112b | passed | 42 checks |
| v0112g | passed | 54 checks |
| v0112h | passed | 76 checks |
| v0112n | passed | 418 checks |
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
| v0114f | passed | 153 checks |
| v0114l | passed | 69 checks |
| v0114o | passed | 47 checks |
| v0114r | passed | 82 checks |
| v0114s | passed | 65 checks |
| v017 | passed | 131 checks |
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

- File without an entry: `CMakeLists.txt`
- File without an entry: `THIRD-PARTY.md`
- File without an entry: `addons/ai-engine/manifest.json`
- File without an entry: `addons/handwriting-engine/manifest.json`
- File without an entry: `addons/media-extra-formats/manifest.json`
- File without an entry: `addons/media-playback/manifest.json`
- File without an entry: `addons/speech-transcription/manifest.json`
- File without an entry: `addons/speech-transcription/stage.sh`
- File without an entry: `addons/transcription-model/manifest.json`
- File without an entry: `addons/voice-engine/manifest.json`
- File without an entry: `docs/developer-guide.md`
- File without an entry: `docs/encryption-guide.md`
- File without an entry: `docs/i18n/de/encryption-guide.md`
- File without an entry: `docs/i18n/de/quick-start.md`
- File without an entry: `docs/quick-start.md`
- File without an entry: `nas-server/compose-de.yaml`
- File without an entry: `nas-server/compose.yaml`
- File without an entry: `packaging/linux/build-addons.sh`
- File without an entry: `packaging/linux/build-full-appimage.sh`
- File without an entry: `plugins/media/MediaEngine.h`
- File without an entry: `plugins/media/impl/QtPlayer.cpp`
- File without an entry: `plugins/tools/name-generator/NameGenerator.cpp`
- File without an entry: `resources/licenses/index.json`
- File without an entry: `resources/welcome/docs/09-updates.md`
- File without an entry: `resources/welcome/i18n/de/docs/09-updates.md`
- File without an entry: `src/core/AiModelInfo.h`
- File without an entry: `src/import/FileImporter.cpp`
- File without an entry: `src/ui/AboutDialog.cpp`
- File without an entry: `src/ui/AiModelWindow.cpp`
- File without an entry: `src/ui/AiModelWindow.h`
- File without an entry: `src/ui/FullInstallWindow.cpp`
- File without an entry: `src/ui/LiveSyncDialogs.h`
- File without an entry: `src/ui/MainWindowMedia.cpp`
- File without an entry: `src/ui/MainWindowReadAloud.cpp`
- File without an entry: `src/ui/MediaPlayback.cpp`
- File without an entry: `translations/quillbinder_de.qm`
- File without an entry: `translations/quillbinder_de.ts`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `THIRD-PARTY.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/ai-engine/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/handwriting-engine/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/media-extra-formats/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/media-playback/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/speech-transcription/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/speech-transcription/stage.sh` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/transcription-model/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `addons/voice-engine/manifest.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `docs/developer-guide.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `docs/encryption-guide.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `docs/i18n/de/encryption-guide.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `docs/i18n/de/quick-start.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `docs/quick-start.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `nas-server/compose-de.yaml` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `nas-server/compose.yaml` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `packaging/linux/build-addons.sh` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `packaging/linux/build-full-appimage.sh` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `plugins/media/MediaEngine.h` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `plugins/media/impl/QtPlayer.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `plugins/tools/name-generator/NameGenerator.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `resources/licenses/index.json` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `resources/welcome/docs/09-updates.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `resources/welcome/i18n/de/docs/09-updates.md` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/core/AiModelInfo.h` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/import/FileImporter.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/AboutDialog.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/AiModelWindow.cpp` (removed): no commit found
- `src/ui/AiModelWindow.h` (removed): no commit found
- `src/ui/FullInstallWindow.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/LiveSyncDialogs.h` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/MainWindowMedia.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/MainWindowReadAloud.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `src/ui/MediaPlayback.cpp` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `translations/quillbinder_de.qm` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
- `translations/quillbinder_de.ts` (changed): 5d123a2e An encrypted file of one rare size is no longer called damaged (suite v0114e)
