# Quillbinder 0.113.0 beta (Linux)

| | |
|---|---|
| Version | 0.113.0 beta |
| Release | tested |
| Tag | v0.113.0-beta |
| Source commit | 1289943213608b3a2c7795d32ad7bee2b218592c, 2026-12-30 04:02 UTC |
| Previous release | v0.112.1-beta, a45ba3572d1bd90edf3494bf4d752dd486d9312c |
| Commits | 3 |

## 1 Functionality

### Added
- **change-over-old-projects** (verified): Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it. Files: `src/ui/ChangeOver.cpp`, `src/ui/ChangeOver.h`, `src/core/OldVersion.cpp`, `src/core/OldVersion.h`, `src/core/collab/KeyAccess.cpp`, `nas-server/src/NasServer.cpp`, `src/core/crypto/ProjectKeys.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/Authority.cpp`. Suites: v0113c, v0113s, v0113n, ls4, ls5.
- **help-encryption-of-projects** (verified): Help > Encryption of Projects, below the guide to the NAS server, explains encryption on one page and has the button Decrypt a Project..., which makes a readable copy of an encrypted project or backup at a place the writer chooses. The writer chooses only the folder or the backup, and the device's own key, the six words of the recovery sheet, or the key file with its passphrase open it. The page and the README in every encrypted backup have the commands that decrypt a whole project with GnuPG alone, on Windows and on Linux. Files: `src/core/DecryptCopy.cpp`, `src/core/DecryptCopy.h`, `src/ui/DecryptCopyDialog.cpp`, `src/ui/DecryptCopyDialog.h`, `src/ui/EncryptionGuide.cpp`, `src/ui/EncryptionGuide.h`, `src/ui/MainWindow.h`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowExtras.cpp`, `src/ui/RecoverySheet.cpp`, `src/ui/RecoverySheet.h`, `src/core/OldVersion.cpp`, `src/core/OldVersion.h`, `src/core/crypto/ProjectKeys.cpp`, `src/core/crypto/ProjectKeys.h`, `docs/encryption-guide.md`, `docs/i18n/de/encryption-guide.md`, `docs/manual.md`, `docs/i18n/de/manual.md`, `resources/resources.qrc`, `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`. Suites: v0113d, v0113k, v0113u, v0112g, v0940b, m13, ls3.
- **key-for-every-project** (verified): Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups. Files: `src/core/crypto/ProjectKeys.cpp`, `src/core/crypto/ProjectKeys.h`, `src/core/crypto/ProjectCrypto.cpp`, `src/core/crypto/OpenPgp.cpp`, `src/core/crypto/Vault.cpp`, `src/core/Backup.cpp`, `src/core/Zip.cpp`, `src/ui/RecoverySheet.cpp`, `src/ui/EncryptionPage.cpp`, `src/ui/ProjectCryptoUi.cpp`, `src/ui/ProjectAccess.cpp`, `src/ui/SecretPlace.cpp`. Suites: v0113k, v0113u, v0990f.
- **project-keys-live-sync** (verified): A device that joins an encrypted project asks for access, and one of the devices of its owner allows it; the key goes over encrypted, at home and over the internet. Taking a device away gives the project a new key, which the others get by themselves. Files: `src/core/collab/KeyAccess.cpp`, `src/core/collab/KeyAccess.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/Service.cpp`, `src/ui/AccessAsk.cpp`, `src/ui/LiveSyncDialogs.cpp`, `src/ui/LiveSyncUi.cpp`. Suites: v0113s, ls3, ls4.
- **restore-a-backup-from-anywhere** (verified): File > Back Up > Restore From Backup... takes a backup from anywhere now (Another Backup File...), also when no project is open: a device that has nothing but the backup and the recovery sheet could not choose the file before. The project goes beside the open one, or into the folder for new projects. Files: `src/ui/MainWindow.cpp`, `src/ui/StartDialog.cpp`, `src/ui/RecoverySheet.cpp`, `src/core/crypto/ProjectKeys.cpp`, `src/core/Backup.cpp`. Suites: v0113u, v0930, v0930c, v0700, m13.

### Changed
- **change-over-names-its-backup** (verified): At its end, Change Over... names the folder in which the backup of the old version is; without a backup folder of the writer's choice that is the program's own one. This last page is as tall as its text needs, also with large letters and long names of folders. Files: `src/ui/ChangeOver.cpp`, `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`. Suites: v0113c, v0113s.
- **project-keys-server** (verified): The server for a NAS is one device among others: it gets the keys only of the projects put on it, and putting one on it encrypts nothing anew. A tick on its page means that a device may open the locks, and no longer that it reads every project. Files: `nas-server/src/`, `src/core/collab/PutOnServer.cpp`, `src/core/collab/ServiceVault.cpp`, `src/core/collab/ServerLocks.h`. Suites: v0113n, v0112n, v0112t.
- **texts-for-the-new-keys** (verified): The user manual, the guide to the NAS server and encryption, the quick start, and the welcome project describe a key for every project, a key for every device, and the recovery sheet; the way with one key on a USB stick is described only for projects from before 0.113. The compose text names the server's image 0.113. Files: `docs/manual.md`, `docs/i18n/de/manual.md`, `docs/nas-guide.md`, `docs/i18n/de/nas-guide.md`, `docs/quick-start.md`, `docs/design-decisions.md`, `docs/i18n/de/quick-start.md`, `resources/welcome/docs/00-welcome.md`, `resources/welcome/docs/11-where-next.md`, `resources/welcome/docs/19-encryption.md`, `resources/welcome/docs/20-nas-server.md`, `resources/welcome/outline.json`, `resources/welcome/i18n/`, `nas-server/compose.yaml`, `nas-server/compose-de.yaml`. Suites: v0112g, v040, v0950g, v0940d, v0950f, v0930e, m13.

### Fixed
- **a-copy-opens-while-it-is-changed-over** (verified): On a slow device the copy of a shared project did not open for some seconds while the project was changed over on another device. Opening it takes the device's access from the folder by itself now, and Live Sync tries again when it could not take it at once. Files: `src/core/crypto/ProjectKeys.cpp`, `src/core/crypto/ProjectKeys.h`, `src/core/collab/Service.cpp`, `src/core/collab/ClientSession.cpp`. Suites: v0113s, v0113k, ls4.
- **a-device-let-in-may-write-at-once** (verified): A device that had just been let into an encrypted project could stay read-only ("this device has no access to the encrypted project yet") until it connected again, although the project was open on it. The host said once more what the device needs at the moment in which the device joined with its new key; that word counts no longer, and a device that has its access does not get it. Files: `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSession.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/KeyAccess.cpp`. Suites: ls4, v0113s, v0113k.
- **change-over-keeps-every-device** (verified): Change Over left out every other device without saying so when the copy of the old version and the backup before it took longer than twelve seconds, which is every large project. Each device then had to ask for access, and a server was not asked to keep the old version. Which devices get the new key is settled now at the moment the button is pressed. Files: `src/ui/ChangeOver.cpp`. Suites: v0113s, v0113c.
- **commands-and-stopped-change-over** (verified): The commands of Help > Encryption of Projects that decrypt a project with GnuPG alone work also when the project's folder is typed with a slash at its end. When Change Over... is stopped and its copy of the old version cannot be deleted at once, for example because a virus scanner reads it, the program tries again for five seconds and otherwise names the folder that stayed. Files: `src/core/crypto/ProjectKeys.cpp`, `src/core/OldVersion.cpp`, `src/ui/ChangeOver.cpp`. Suites: v0113c, v0113d, v0113k.
- **decrypt-window-small-things** (verified): Open the Copy, at the end of Decrypt a Project..., closes the page Help > Encryption of Projects, which lay over the opened project. The windows that ask for a backup file begin in the writer's documents while the folder for backups is not there yet, as on a new device. Files: `src/core/Backup.cpp`, `src/core/Backup.h`, `src/ui/DecryptCopyDialog.cpp`, `src/ui/EncryptionGuide.cpp`, `src/ui/EncryptionGuide.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowExtras.cpp`. Suites: v0113d, v0113u.
- **decrypting-window-goes-at-once** (verified): While a backup is decrypted for longer than 0.7 s, its progress window has its text and a moving bar, and the program goes on; before, the window stayed empty and the program stood still. The window goes as soon as that is done, and no longer stands before the other windows until the whole job is over (Change Over, whose Cancel was behind it). Files: `src/ui/MainWindow.cpp`. Suites: v0113c.
- **hand-over-writes-first** (verified): When the hosting of an encrypted project was handed over within two seconds after a change, the word counts were written after the state had been named, the two devices had different project files, and the project did not go back by itself. The host now writes and tells everything first. Files: `src/core/collab/HostSession.cpp`, `src/core/collab/ProjectHostBackend.cpp`, `src/core/collab/Handover.cpp`, `src/core/collab/Service.cpp`. Suites: ls8, ls6, v0113n.
- **links-and-waiting-devices** (verified): A device that was updated from 0.112.0 could crash at its first start while its key was being made and the system's key store took its time; a connection stays now until its work is done, and the key is made once. The hosting of a project does not change its place while two devices compare the six digits, and a device that waits for access takes new recovery words without connecting again. One text in File > Options > Encryption is shorter. Files: `src/core/collab/net/Link.h`, `src/core/collab/net/TlsLink.cpp`, `src/core/collab/net/MemLink.cpp`, `src/core/collab/LocalLink.cpp`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/KeyAccess.cpp`, `src/core/collab/KeyAccess.h`, `src/core/collab/Authority.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/ServiceVault.cpp`, `src/core/crypto/ProjectKeys.cpp`, `src/core/crypto/ProjectKeys.h`, `src/core/crypto/KeyStore.cpp`, `src/ui/EncryptionPage.cpp`. Suites: ls1, v0113k, v0113s, v0100l, v0113c.
- **live-sync-and-free-space** (verified): A device joined no shared project on a drive of which the system does not tell the free space, as if the drive were full; such a drive is used now. When a device really has too little space, the line above the text says so, and no longer that something the host sent was not right. Files: `src/core/collab/Blobs.cpp`, `src/core/collab/HostSession.cpp`, `src/ui/LiveSyncControl.cpp`, `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`. Suites: ls4, ls7.
- **lock-asked-while-joining** (verified): A document that was asked for in the moment between greeting a host and joining the project was refused, and what was typed just then did not come into the text. The request now waits until the host has taken the device in. Files: `src/core/collab/ClientSession.cpp`. Suites: ls4.
- **place-kept-when-read-again** (verified): In a shared project, whoever went on writing in a document in which another device had just written, typed at the end of the document and not where the cursor was: the text is read from its file again then (emptied and filled), and the cursor, the selection, and the view did not go back to their place. They stay at the same words now, also when something was put in or taken out before them, and in both halves of a split editor. An old fault (since Live Sync is there); no text was lost by it. Files: `src/ui/TextEditor.cpp`, `src/ui/TextEditor.h`, `src/ui/TextColumnView.cpp`. Suites: v0106b.
- **problems-of-a-shared-project-in-sentences** (verified): A device whose access to a shared project was taken away showed "NO_ACCESS:" above the text; this and the other reasons for which a shared project stops are sentences now, also the one with which a host refuses a device that is too old, there even in 0.112. Put on the Server says for a project with a key of its own who can open it, and the list of devices in the window Change Over says in full what to do with a device that is not there. Files: `src/ui/LiveSyncControl.cpp`, `src/ui/LiveSyncTab.cpp`, `src/ui/LiveSyncUi.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/PutOnServerDialog.cpp`, `src/ui/ChangeOver.cpp`, `src/core/collab/proto/Messages.cpp`, `src/core/collab/ClientSession.cpp`. Suites: ls4, ls7, v0112n, v0113s, wan3, v0700.
- **unfinished-decrypted-copy-goes** (verified): When the program was ended in the middle of decrypting a project (the power, or Android when it needs the memory), a folder with readable texts, its name with ".part" at the end, stayed in the chosen place. It is noted in the program's work folder now, and the next start takes it away. Only a folder with the note's own mark in it is removed, and the note of a drive that is not there is kept for 90 days. Files: `src/core/DecryptCopy.cpp`, `src/core/DecryptCopy.h`, `src/main.cpp`. Suites: v0113d.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **change-over-names-its-backup** (verified): At its end, Change Over... names the folder in which the backup of the old version is; without a backup folder of the writer's choice that is the program's own one. This last page is as tall as its text needs, also with large letters and long names of folders.
- **change-over-old-projects** (verified): Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it.
- **commands-and-stopped-change-over** (verified): The commands of Help > Encryption of Projects that decrypt a project with GnuPG alone work also when the project's folder is typed with a slash at its end. When Change Over... is stopped and its copy of the old version cannot be deleted at once, for example because a virus scanner reads it, the program tries again for five seconds and otherwise names the folder that stayed.
- **decrypt-window-small-things** (verified): Open the Copy, at the end of Decrypt a Project..., closes the page Help > Encryption of Projects, which lay over the opened project. The windows that ask for a backup file begin in the writer's documents while the folder for backups is not there yet, as on a new device.
- **decrypting-window-goes-at-once** (verified): While a backup is decrypted for longer than 0.7 s, its progress window has its text and a moving bar, and the program goes on; before, the window stayed empty and the program stood still. The window goes as soon as that is done, and no longer stands before the other windows until the whole job is over (Change Over, whose Cancel was behind it).
- **help-encryption-of-projects** (verified): Help > Encryption of Projects, below the guide to the NAS server, explains encryption on one page and has the button Decrypt a Project..., which makes a readable copy of an encrypted project or backup at a place the writer chooses. The writer chooses only the folder or the backup, and the device's own key, the six words of the recovery sheet, or the key file with its passphrase open it. The page and the README in every encrypted backup have the commands that decrypt a whole project with GnuPG alone, on Windows and on Linux.
- **key-for-every-project** (verified): Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups.
- **links-and-waiting-devices** (verified): A device that was updated from 0.112.0 could crash at its first start while its key was being made and the system's key store took its time; a connection stays now until its work is done, and the key is made once. The hosting of a project does not change its place while two devices compare the six digits, and a device that waits for access takes new recovery words without connecting again. One text in File > Options > Encryption is shorter.
- **live-sync-and-free-space** (verified): A device joined no shared project on a drive of which the system does not tell the free space, as if the drive were full; such a drive is used now. When a device really has too little space, the line above the text says so, and no longer that something the host sent was not right.
- **place-kept-when-read-again** (verified): In a shared project, whoever went on writing in a document in which another device had just written, typed at the end of the document and not where the cursor was: the text is read from its file again then (emptied and filled), and the cursor, the selection, and the view did not go back to their place. They stay at the same words now, also when something was put in or taken out before them, and in both halves of a split editor. An old fault (since Live Sync is there); no text was lost by it.
- **problems-of-a-shared-project-in-sentences** (verified): A device whose access to a shared project was taken away showed "NO_ACCESS:" above the text; this and the other reasons for which a shared project stops are sentences now, also the one with which a host refuses a device that is too old, there even in 0.112. Put on the Server says for a project with a key of its own who can open it, and the list of devices in the window Change Over says in full what to do with a device that is not there.
- **project-keys-live-sync** (verified): A device that joins an encrypted project asks for access, and one of the devices of its owner allows it; the key goes over encrypted, at home and over the internet. Taking a device away gives the project a new key, which the others get by themselves.
- **project-keys-server** (verified): The server for a NAS is one device among others: it gets the keys only of the projects put on it, and putting one on it encrypts nothing anew. A tick on its page means that a device may open the locks, and no longer that it reads every project.
- **restore-a-backup-from-anywhere** (verified): File > Back Up > Restore From Backup... takes a backup from anywhere now (Another Backup File...), also when no project is open: a device that has nothing but the backup and the recovery sheet could not choose the file before. The project goes beside the open one, or into the folder for new projects.

### Behavior
- **a-copy-opens-while-it-is-changed-over** (verified): On a slow device the copy of a shared project did not open for some seconds while the project was changed over on another device. Opening it takes the device's access from the folder by itself now, and Live Sync tries again when it could not take it at once.
- **a-device-let-in-may-write-at-once** (verified): A device that had just been let into an encrypted project could stay read-only ("this device has no access to the encrypted project yet") until it connected again, although the project was open on it. The host said once more what the device needs at the moment in which the device joined with its new key; that word counts no longer, and a device that has its access does not get it.
- **change-over-keeps-every-device** (verified): Change Over left out every other device without saying so when the copy of the old version and the backup before it took longer than twelve seconds, which is every large project. Each device then had to ask for access, and a server was not asked to keep the old version. Which devices get the new key is settled now at the moment the button is pressed.
- **change-over-old-projects** (verified): Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it.
- **commands-and-stopped-change-over** (verified): The commands of Help > Encryption of Projects that decrypt a project with GnuPG alone work also when the project's folder is typed with a slash at its end. When Change Over... is stopped and its copy of the old version cannot be deleted at once, for example because a virus scanner reads it, the program tries again for five seconds and otherwise names the folder that stayed.
- **hand-over-writes-first** (verified): When the hosting of an encrypted project was handed over within two seconds after a change, the word counts were written after the state had been named, the two devices had different project files, and the project did not go back by itself. The host now writes and tells everything first.
- **help-encryption-of-projects** (verified): Help > Encryption of Projects, below the guide to the NAS server, explains encryption on one page and has the button Decrypt a Project..., which makes a readable copy of an encrypted project or backup at a place the writer chooses. The writer chooses only the folder or the backup, and the device's own key, the six words of the recovery sheet, or the key file with its passphrase open it. The page and the README in every encrypted backup have the commands that decrypt a whole project with GnuPG alone, on Windows and on Linux.
- **key-for-every-project** (verified): Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups.
- **links-and-waiting-devices** (verified): A device that was updated from 0.112.0 could crash at its first start while its key was being made and the system's key store took its time; a connection stays now until its work is done, and the key is made once. The hosting of a project does not change its place while two devices compare the six digits, and a device that waits for access takes new recovery words without connecting again. One text in File > Options > Encryption is shorter.
- **live-sync-and-free-space** (verified): A device joined no shared project on a drive of which the system does not tell the free space, as if the drive were full; such a drive is used now. When a device really has too little space, the line above the text says so, and no longer that something the host sent was not right.
- **lock-asked-while-joining** (verified): A document that was asked for in the moment between greeting a host and joining the project was refused, and what was typed just then did not come into the text. The request now waits until the host has taken the device in.
- **place-kept-when-read-again** (verified): In a shared project, whoever went on writing in a document in which another device had just written, typed at the end of the document and not where the cursor was: the text is read from its file again then (emptied and filled), and the cursor, the selection, and the view did not go back to their place. They stay at the same words now, also when something was put in or taken out before them, and in both halves of a split editor. An old fault (since Live Sync is there); no text was lost by it.
- **project-keys-live-sync** (verified): A device that joins an encrypted project asks for access, and one of the devices of its owner allows it; the key goes over encrypted, at home and over the internet. Taking a device away gives the project a new key, which the others get by themselves.
- **project-keys-server** (verified): The server for a NAS is one device among others: it gets the keys only of the projects put on it, and putting one on it encrypts nothing anew. A tick on its page means that a device may open the locks, and no longer that it reads every project.
- **restore-a-backup-from-anywhere** (verified): File > Back Up > Restore From Backup... takes a backup from anywhere now (Another Backup File...), also when no project is open: a device that has nothing but the backup and the recovery sheet could not choose the file before. The project goes beside the open one, or into the folder for new projects.
- **unfinished-decrypted-copy-goes** (verified): When the program was ended in the middle of decrypting a project (the power, or Android when it needs the memory), a folder with readable texts, its name with ".part" at the end, stayed in the chosen place. It is noted in the program's work folder now, and the next start takes it away. Only a folder with the note's own mark in it is removed, and the note of a drive that is not there is kept for 90 days.

### File formats
- **change-over-old-projects** (verified): Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it.
- **key-for-every-project** (verified): Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups.

### Interfaces
- **help-encryption-of-projects** (verified): Help > Encryption of Projects, below the guide to the NAS server, explains encryption on one page and has the button Decrypt a Project..., which makes a readable copy of an encrypted project or backup at a place the writer chooses. The writer chooses only the folder or the backup, and the device's own key, the six words of the recovery sheet, or the key file with its passphrase open it. The page and the README in every encrypted backup have the commands that decrypt a whole project with GnuPG alone, on Windows and on Linux.

### Protocols
- **a-device-let-in-may-write-at-once** (verified): A device that had just been let into an encrypted project could stay read-only ("this device has no access to the encrypted project yet") until it connected again, although the project was open on it. The host said once more what the device needs at the moment in which the device joined with its new key; that word counts no longer, and a device that has its access does not get it.
- **change-over-old-projects** (verified): Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it.
- **key-for-every-project** (verified): Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups.
- **links-and-waiting-devices** (verified): A device that was updated from 0.112.0 could crash at its first start while its key was being made and the system's key store took its time; a connection stays now until its work is done, and the key is made once. The hosting of a project does not change its place while two devices compare the six digits, and a device that waits for access takes new recovery words without connecting again. One text in File > Options > Encryption is shorter.
- **problems-of-a-shared-project-in-sentences** (verified): A device whose access to a shared project was taken away showed "NO_ACCESS:" above the text; this and the other reasons for which a shared project stops are sentences now, also the one with which a host refuses a device that is too old, there even in 0.112. Put on the Server says for a project with a key of its own who can open it, and the list of devices in the window Change Over says in full what to do with a device that is not there.
- **project-keys-live-sync** (verified): A device that joins an encrypted project asks for access, and one of the devices of its owner allows it; the key goes over encrypted, at home and over the internet. Taking a device away gives the project a new key, which the others get by themselves.
- **project-keys-server** (verified): The server for a NAS is one device among others: it gets the keys only of the projects put on it, and putting one on it encrypts nothing anew. A tick on its page means that a device may open the locks, and no longer that it reads every project.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0113c, v0113d, v0113k, v0113n, v0113s, v0113u
- Changed: ls1, ls3, ls4, ls6, ls7, ls8, m13, v0106b, v0112g, v0112n, v0112t, v0940b, v0990f, verlines
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs_enc099.cpp`, `tests/crashsafe/cs_faults.cpp`, `tests/crashsafe/cs_livesync.cpp`, `tests/crashsafe/cs_sys_rest.cpp`, `tests/keys_fixture.h`, `tests/keys_here_fixture.h`, `tests/keys_window_fixture.h`, `tests/nas_fixture.h`, `tests/nas_locks_fixture.h`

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
| ls10 | passed | 193 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 299 checks |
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
| translator | passed | 114 checks |
| ui | passed | 180 checks |
| v0100a | passed | 49 checks |
| v0100b | passed | 37 checks |
| v0100c | passed | 121 checks |
| v0100d | passed | 14 checks |
| v0100e | passed | 85 checks |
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
| v0100q | passed | 13 checks |
| v0100r | passed | 22 checks |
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
| v0111i | passed | 50 checks |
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
| v0113d | passed | 121 checks |
| v0113k | passed | 121 checks |
| v0113n | passed | 112 checks |
| v0113s | passed | 269 checks |
| v0113u | passed | 63 checks |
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
| v0940b | passed | 87 checks |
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
| v0990h | passed | 117 checks |
| v0990j | passed | 161 checks |
| v0990k | passed | 82 checks |
| v0990l | passed | 215 checks |
| v0990m | passed | 39 checks |
| v0990n | passed | 131 checks |
| v0990o | passed | 63 checks |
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
- File without an entry: `src/core/Project.cpp`
- File without an entry: `src/core/Zip.h`
- File without an entry: `src/core/collab/Authority.h`
- File without an entry: `src/core/collab/PathClass.cpp`
- File without an entry: `src/core/collab/ProjectHostBackend.h`
- File without an entry: `src/core/collab/PutOnServer.h`
- File without an entry: `src/core/collab/Service.h`
- File without an entry: `src/core/collab/proto/Messages.h`
- File without an entry: `src/core/crypto/OpenPgp.h`
- File without an entry: `src/core/crypto/ProjectCrypto.h`
- File without an entry: `src/core/crypto/ProjectSwitches.h`
- File without an entry: `src/core/crypto/Vault.h`
- File without an entry: `src/ui/AccessAsk.h`
- File without an entry: `src/ui/EncryptionPage.h`
- File without an entry: `src/ui/LiveSyncControl.h`
- File without an entry: `src/ui/LiveSyncDialogs.h`
- File without an entry: `src/ui/LiveSyncServiceControl.h`
- File without an entry: `src/ui/LiveSyncStatusWindow.cpp`
- File without an entry: `src/ui/LiveSyncUi.h`
- File without an entry: `src/ui/MainWindowFormat.cpp`
- File without an entry: `src/ui/OptionsDialog.cpp`
- File without an entry: `src/ui/ProjectAccess.h`
- File without an entry: `src/ui/ProjectCryptoUi.h`
- File without an entry: `src/ui/StartDialog.h`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/Project.cpp` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/Zip.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/Authority.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/PathClass.cpp` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/ProjectHostBackend.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/PutOnServer.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/Service.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/collab/proto/Messages.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/crypto/OpenPgp.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/crypto/ProjectCrypto.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/crypto/ProjectSwitches.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/core/crypto/Vault.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/AccessAsk.h` (added): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/EncryptionPage.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/LiveSyncControl.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/LiveSyncDialogs.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/LiveSyncServiceControl.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/LiveSyncStatusWindow.cpp` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/LiveSyncUi.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/MainWindowFormat.cpp` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/OptionsDialog.cpp` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/ProjectAccess.h` (added): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/ProjectCryptoUi.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
- `src/ui/StartDialog.h` (changed): d75f4db4 What is new in 0.113.0: the points begin with whole sentences, the most important ones first [skip ci]
