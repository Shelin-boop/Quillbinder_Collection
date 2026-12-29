# Quillbinder 0.112.0 beta (Linux)

| | |
|---|---|
| Version | 0.112.0 beta |
| Release | tested |
| Tag | v0.112.0-beta |
| Source commit | 932e2f51d1e28b195d48b825215dc33807006398, 2026-12-28 21:56 UTC |
| Previous release | v0.111.0-beta, 30891d8262b1d42cb8664e4aec63c614c5c14e58 |
| Commits | 71 |

## 1 Functionality

### Added
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project. Files: `nas-server/`, `src/core/collab/ServerKeys.*`, `src/core/collab/ServerLocks.*`, `src/core/collab/ServiceVault.cpp`, `src/core/collab/Reseal.*`, `src/core/collab/PutOnServer.*`, `src/core/collab/HostSession.*`, `src/core/collab/Service.*`, `src/core/collab/net/PeerStore.*`, `src/core/crypto/ProjectCrypto.*`, `src/core/crypto/OpenPgp.*`, `src/ui/LiveSync*`, `src/ui/PutOnServerDialog.*`, `src/ui/EncryptionPage.cpp`. Suites: v0112n, v0112t, v0111n, ls3, v0990f.
- **nas-guide-in-help** (verified): Help > NAS Server and Encryption Guide opens a step-by-step guide in English or German: the server on the NAS, the keys, encrypted projects, the three locks and the token. Links in its text copy or save the compose text and the sketch of the token, which the program carries from the folder nas-server. The welcome project has two new pages (A Server on Your NAS, Paper and Compile) and corrections on six others. Files: `src/ui/NasGuide.*`, `src/ui/ManualWindow.*`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowExtras.cpp`, `docs/nas-guide.md`, `docs/i18n/de/nas-guide.md`, `docs/quick-start.md`, `docs/i18n/de/quick-start.md`, `resources/resources.qrc`, `resources/welcome/*`, `tools/gen-resources.py`, `translations/quillbinder_de.*`. Suites: v0112g, v040, v0950f, v0950g, m13.
- **nas-token** (verified): A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE; at its first start it opens a Wi-Fi of its own with a page that asks for the home Wi-Fi (off after that, again after five seconds on its button). It is paired by its button on the server's page, and spare tokens are possible. Files: `nas-server/src/Token.*`, `nas-server/src/LockBox.*`, `nas-server/src/Locks.*`, `nas-server/src/LocksPage.cpp`, `nas-server/token/quillbinder-token/quillbinder-token.ino`. Suites: v0112t, v0112n.

### Changed
- **compile-page-numbers** (verified): Compile begins with page 1 on the first page of the text: front matter, title page and table of contents are not counted, or have numbers of their own (i, ii, iii), or are counted as before. Headers and footers can be mirrored (inside and outside). Compile format files have two new entries, and the exporter interface is 1.5. Files: `src/compile/`, `src/ui/FormatEditor.cpp`. Suites: v0112h, qb_tests, m13, m14, v018.
- **encrypted-files-in-between** (verified): What an encrypted project needs on a disk for a while (a transfer of Live Sync that is not whole yet, the file an encrypted backup is made of) is encrypted with a key that only the running program knows. Until 0.111 it was plain text in the private folder of the system for that time. Files: `src/core/crypto/Veil.*`, `src/core/crypto/Vault.*`, `src/core/Backup.cpp`, `src/core/Zip.*`, `src/core/collab/Blobs.*`. Suites: v0112n, v0990f.
- **faster-backups** (verified): A backup is made faster, above all on a computer with a virus scanner: several files are read and packed at the same time, and each is opened once. Every check of the finished backup is as before. Files: `src/core/Zip.cpp`, `src/core/Zip.h`. Suites: v0112b, v0650, v0903, v0111b.
- **papers-of-a-project** (verified): The pages on the screen, compiled files and the printer keep a paper each, set in their own places (the options of the main editor, the compile window, the print settings), and File > Paper Size and Margins shows all three with "Same paper for all three"; a new project asks for the paper and sets all three. The project file has new attributes in its Compile settings (paper, sheet, sheetWidth, sheetHeight, sheetLandscape), which an earlier version ignores: it compiles on the paper of the compile format; the program's settings have a new key, newPapers. Existing projects look, print and compile as before until the writer changes something. Files: `src/core/ProjectPapers.*`, `src/core/PageSetup.*`, `src/core/PrintSettings.*`, `src/core/ProjectTypes.h`, `src/core/Project.cpp`, `src/core/SettingsFile.cpp`, `src/compile/CompileFormat.*`, `src/compile/Compiler.cpp`, `src/ui/PageDialogs.*`, `src/ui/PrintDialogs.*`, `src/ui/CompileDialog.*`, `src/ui/StartDialog.*`, `src/ui/FormatEditor.cpp`, `src/ui/OptionsDialog.*`, `src/ui/OptionsDialogStorage.cpp`, `src/ui/AppSettings.*`, `src/ui/Profiles.cpp`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowBars.cpp`, `src/ui/ManualWindow.cpp`, `translations/quillbinder_de.*`. Suites: v0112p, m6, m14, v0111f, v0901.
- **translation-helper-symbol** (verified): The Translation Helper (now version 2.3) has a new symbol, two speech bubbles with an A and a Chinese character, in place of a speech bubble with a check mark, which stood for proofreading. The menu shows the same symbol while the add-on is switched off. Files: `addons/translation-proofreading/`, `src/ui/MainWindowTools.cpp`, `resources/resources.qrc`, `tools/gen-resources.py`. Suites: v0940e, v0920, v0100k.

### Fixed
- **back-sooner-after-a-break** (verified): After a break in Live Sync a device is called first at the address that worked last. Before, it could be another of its addresses that leads nowhere, and the connection came back only after ten seconds or more; no text was lost. Files: `src/core/collab/Service.cpp`. Suites: ls10.
- **backup-file-breaks-off** (verified): A small file that could be opened but not read to its end, and a file that another program was writing on, kept the whole backup from being made. Now a file that cannot be read whole is left out, the backup is named incomplete, the message names the file, and older backups stay; a file that grows meanwhile is saved as it was read. When a drive gets full in the middle of a backup, the message says so. Files: `src/core/Zip.cpp`. Suites: v0112b.
- **compile-headers-in-margins** (verified): Headers and footers of a compiled Word file stay in the margins and no longer move the text when the margins are small, and they have the size the format says. The table of contents of a Word file has a page of its own. Placeholders in the left and right footer are filled in. Files: `src/compile/DocxWriter.cpp`, `src/compile/PdfExporter.cpp`, `src/compile/Compiler.cpp`, `src/compile/Look.cpp`. Suites: v0112h, qb_tests.
- **format-window-room** (verified): The window of a compile format had an empty strip beside its list. On a tablet held upright, the German Page page was a little too wide for its window because of it (found by Android's system test). Files: `src/ui/FormatEditor.cpp`. Suites: v0112h.
- **large-encrypted-files** (verified): While a very large encrypted file or backup is decrypted, the window goes on saving (it could stand still for seconds). A project that is encrypted for a server's key passes over a file that another program wrote meanwhile, and leaves a damaged file as it is and names it. Files: `src/core/Backup.cpp`, `src/core/SaveBatch.*`, `src/core/collab/Reseal.cpp`, `src/core/collab/HostSession.*`, `src/core/collab/Blobs.cpp`, `src/core/crypto/OpenPgp.*`, `src/core/crypto/ProjectCrypto.*`, `src/core/crypto/Vault.*`, `src/core/crypto/Veil.cpp`. Suites: v0112n, v0111b, v0990f, ls3.
- **live-sync-encrypted-apart** (verified): Shared encrypted projects: a device that had been away from the host could not read the host's project file, so two devices that were both changed did not come together again (in 0.111.0; no text was lost). They come together now as projects without encryption do. Files: `src/core/collab/Blobs.*`, `src/core/collab/Meeting.cpp`, `src/core/collab/ClientSession.cpp`. Suites: v0112n.
- **live-sync-encrypted-names** (verified): Encrypted projects were all called "project" on the other devices, on the server, and among the recent projects; they have their own names now. A device that knows a server with locks starts Live Sync by itself a moment after the program, so that the server can reach it. Files: `src/core/Project.*`, `src/core/collab/Service.cpp`, `src/ui/LiveSyncServiceControl.*`, `src/ui/StartDialog.cpp`, `src/ui/MainWindow.cpp`, `src/ui/AppSettings.cpp`. Suites: v0112n, v0112r, ls5.
- **no-encryption-switch-while-shared** (verified): "Encrypted project" in File > Options > Encryption is refused while Live Sync shares the project, also with Live Sync turned off, and the message names Stop Sharing (on the hosting device) or Leave (on a joined one). Before, the files were converted while the service went on with the files it knew: text written afterwards on the hosting device was lost, and a joined device's copy could not be opened any more. Files: `src/ui/ProjectCryptoUi.cpp`, `src/ui/MainWindow.h`, `translations/quillbinder_de.*`. Suites: ls9.
- **pdf-picture-line-spacing** (verified): A compiled PDF left empty space below a picture when the line spacing was more than one line, because the space was taken of the picture's height, too. The picture's line gets the same space as a line of text now, as in the Word file. Files: `src/compile/PdfExporter.cpp`. Suites: v0112r, m14, v062.
- **server-finds-moved-device** (verified): The part of Quillbinder Server for encrypted projects finds a device again whose address changed while the locks were closed. Before, it could go on calling at the old address and did not get the lead of the project back; no text was lost. Files: `src/core/collab/Service.cpp`. Suites: v0112t, v0112n, ls5.
- **word-file-unreadable** (verified): Every compiled Word file made Word say that it had found unreadable content, because the definition of the numbered lists had values Word cannot read; numbered lists also showed 720 in place of 1. A web link or a picture in a footnote, and a comment whose words have a footnote in the middle, were written in a way Word does not read either. Files: `src/compile/DocxWriter.cpp`. Suites: qb_tests.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **compile-page-numbers** (verified): Compile begins with page 1 on the first page of the text: front matter, title page and table of contents are not counted, or have numbers of their own (i, ii, iii), or are counted as before. Headers and footers can be mirrored (inside and outside). Compile format files have two new entries, and the exporter interface is 1.5.
- **format-window-room** (verified): The window of a compile format had an empty strip beside its list. On a tablet held upright, the German Page page was a little too wide for its window because of it (found by Android's system test).
- **live-sync-encrypted-names** (verified): Encrypted projects were all called "project" on the other devices, on the server, and among the recent projects; they have their own names now. A device that knows a server with locks starts Live Sync by itself a moment after the program, so that the server can reach it.
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.
- **nas-guide-in-help** (verified): Help > NAS Server and Encryption Guide opens a step-by-step guide in English or German: the server on the NAS, the keys, encrypted projects, the three locks and the token. Links in its text copy or save the compose text and the sketch of the token, which the program carries from the folder nas-server. The welcome project has two new pages (A Server on Your NAS, Paper and Compile) and corrections on six others.
- **nas-token** (verified): A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE; at its first start it opens a Wi-Fi of its own with a page that asks for the home Wi-Fi (off after that, again after five seconds on its button). It is paired by its button on the server's page, and spare tokens are possible.
- **no-encryption-switch-while-shared** (verified): "Encrypted project" in File > Options > Encryption is refused while Live Sync shares the project, also with Live Sync turned off, and the message names Stop Sharing (on the hosting device) or Leave (on a joined one). Before, the files were converted while the service went on with the files it knew: text written afterwards on the hosting device was lost, and a joined device's copy could not be opened any more.
- **papers-of-a-project** (verified): The pages on the screen, compiled files and the printer keep a paper each, set in their own places (the options of the main editor, the compile window, the print settings), and File > Paper Size and Margins shows all three with "Same paper for all three"; a new project asks for the paper and sets all three. The project file has new attributes in its Compile settings (paper, sheet, sheetWidth, sheetHeight, sheetLandscape), which an earlier version ignores: it compiles on the paper of the compile format; the program's settings have a new key, newPapers. Existing projects look, print and compile as before until the writer changes something.
- **translation-helper-symbol** (verified): The Translation Helper (now version 2.3) has a new symbol, two speech bubbles with an A and a Chinese character, in place of a speech bubble with a check mark, which stood for proofreading. The menu shows the same symbol while the add-on is switched off.

### Behavior
- **back-sooner-after-a-break** (verified): After a break in Live Sync a device is called first at the address that worked last. Before, it could be another of its addresses that leads nowhere, and the connection came back only after ten seconds or more; no text was lost.
- **backup-file-breaks-off** (verified): A small file that could be opened but not read to its end, and a file that another program was writing on, kept the whole backup from being made. Now a file that cannot be read whole is left out, the backup is named incomplete, the message names the file, and older backups stay; a file that grows meanwhile is saved as it was read. When a drive gets full in the middle of a backup, the message says so.
- **compile-headers-in-margins** (verified): Headers and footers of a compiled Word file stay in the margins and no longer move the text when the margins are small, and they have the size the format says. The table of contents of a Word file has a page of its own. Placeholders in the left and right footer are filled in.
- **compile-page-numbers** (verified): Compile begins with page 1 on the first page of the text: front matter, title page and table of contents are not counted, or have numbers of their own (i, ii, iii), or are counted as before. Headers and footers can be mirrored (inside and outside). Compile format files have two new entries, and the exporter interface is 1.5.
- **encrypted-files-in-between** (verified): What an encrypted project needs on a disk for a while (a transfer of Live Sync that is not whole yet, the file an encrypted backup is made of) is encrypted with a key that only the running program knows. Until 0.111 it was plain text in the private folder of the system for that time.
- **faster-backups** (verified): A backup is made faster, above all on a computer with a virus scanner: several files are read and packed at the same time, and each is opened once. Every check of the finished backup is as before.
- **large-encrypted-files** (verified): While a very large encrypted file or backup is decrypted, the window goes on saving (it could stand still for seconds). A project that is encrypted for a server's key passes over a file that another program wrote meanwhile, and leaves a damaged file as it is and names it.
- **live-sync-encrypted-apart** (verified): Shared encrypted projects: a device that had been away from the host could not read the host's project file, so two devices that were both changed did not come together again (in 0.111.0; no text was lost). They come together now as projects without encryption do.
- **live-sync-encrypted-names** (verified): Encrypted projects were all called "project" on the other devices, on the server, and among the recent projects; they have their own names now. A device that knows a server with locks starts Live Sync by itself a moment after the program, so that the server can reach it.
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.
- **nas-guide-in-help** (verified): Help > NAS Server and Encryption Guide opens a step-by-step guide in English or German: the server on the NAS, the keys, encrypted projects, the three locks and the token. Links in its text copy or save the compose text and the sketch of the token, which the program carries from the folder nas-server. The welcome project has two new pages (A Server on Your NAS, Paper and Compile) and corrections on six others.
- **nas-token** (verified): A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE; at its first start it opens a Wi-Fi of its own with a page that asks for the home Wi-Fi (off after that, again after five seconds on its button). It is paired by its button on the server's page, and spare tokens are possible.
- **no-encryption-switch-while-shared** (verified): "Encrypted project" in File > Options > Encryption is refused while Live Sync shares the project, also with Live Sync turned off, and the message names Stop Sharing (on the hosting device) or Leave (on a joined one). Before, the files were converted while the service went on with the files it knew: text written afterwards on the hosting device was lost, and a joined device's copy could not be opened any more.
- **papers-of-a-project** (verified): The pages on the screen, compiled files and the printer keep a paper each, set in their own places (the options of the main editor, the compile window, the print settings), and File > Paper Size and Margins shows all three with "Same paper for all three"; a new project asks for the paper and sets all three. The project file has new attributes in its Compile settings (paper, sheet, sheetWidth, sheetHeight, sheetLandscape), which an earlier version ignores: it compiles on the paper of the compile format; the program's settings have a new key, newPapers. Existing projects look, print and compile as before until the writer changes something.
- **pdf-picture-line-spacing** (verified): A compiled PDF left empty space below a picture when the line spacing was more than one line, because the space was taken of the picture's height, too. The picture's line gets the same space as a line of text now, as in the Word file.
- **server-finds-moved-device** (verified): The part of Quillbinder Server for encrypted projects finds a device again whose address changed while the locks were closed. Before, it could go on calling at the old address and did not get the lead of the project back; no text was lost.

### File formats
- **compile-page-numbers** (verified): Compile begins with page 1 on the first page of the text: front matter, title page and table of contents are not counted, or have numbers of their own (i, ii, iii), or are counted as before. Headers and footers can be mirrored (inside and outside). Compile format files have two new entries, and the exporter interface is 1.5.
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.
- **nas-token** (verified): A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE; at its first start it opens a Wi-Fi of its own with a page that asks for the home Wi-Fi (off after that, again after five seconds on its button). It is paired by its button on the server's page, and spare tokens are possible.
- **papers-of-a-project** (verified): The pages on the screen, compiled files and the printer keep a paper each, set in their own places (the options of the main editor, the compile window, the print settings), and File > Paper Size and Margins shows all three with "Same paper for all three"; a new project asks for the paper and sets all three. The project file has new attributes in its Compile settings (paper, sheet, sheetWidth, sheetHeight, sheetLandscape), which an earlier version ignores: it compiles on the paper of the compile format; the program's settings have a new key, newPapers. Existing projects look, print and compile as before until the writer changes something.
- **word-file-unreadable** (verified): Every compiled Word file made Word say that it had found unreadable content, because the definition of the numbered lists had values Word cannot read; numbered lists also showed 720 in place of 1. A web link or a picture in a footnote, and a comment whose words have a footnote in the middle, were written in a way Word does not read either.

### Interfaces
- **compile-page-numbers** (verified): Compile begins with page 1 on the first page of the text: front matter, title page and table of contents are not counted, or have numbers of their own (i, ii, iii), or are counted as before. Headers and footers can be mirrored (inside and outside). Compile format files have two new entries, and the exporter interface is 1.5.
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.

### Protocols
- **nas-encrypted-projects** (verified): Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.
- **nas-token** (verified): A token can be a lock of the encrypted projects on Quillbinder Server: a small ESP32-C3 board in the home network, which the server asks once a minute. Its program is one sketch for the Arduino IDE; at its first start it opens a Wi-Fi of its own with a page that asks for the home Wi-Fi (off after that, again after five seconds on its button). It is paired by its button on the server's page, and spare tokens are possible.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0112b, v0112g, v0112h, v0112n, v0112p, v0112r, v0112t
- Changed: addonentry, audit1, handover, ls10, ls3, ls9, m14, m6, qb_tests, syncserver, v0100k, v0111f, v0111n, v018, v040, v0920, v0940b, v0940e, wan1, wan2, wan3
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs_sys_rest.cpp`, `tests/crashsafe/cs_sys_views.cpp`, `tests/nas_fixture.h`, `tests/nas_locks_fixture.h`, `tests/token_board/DNSServer.h`, `tests/token_board/Preferences.h`, `tests/token_board/WebServer.h`, `tests/token_board/WiFi.h`, `tests/token_board/WiFiUdp.h`, `tests/token_board/board.h`, `tests/token_board/sodium.h`, `tests/token_board/token_board.cpp`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 69 checks |
| deps | passed | 79 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 15 checks |
| handover | passed | 47 checks |
| ls1 | passed | 172 checks |
| ls10 | passed | 193 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 290 checks |
| ls5 | passed | 289 checks |
| ls6 | passed | 223 checks |
| ls7 | passed | 230 checks |
| ls8 | passed | 151 checks |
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
| syncserver | passed | 56 checks, passed when run again |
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
| v0106b | passed | 83 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 71 checks |
| v0108b | passed | 42 checks |
| v0109a | passed | 30 checks |
| v0109b | passed | 34 checks |
| v0111b | passed | 110 checks |
| v0111f | passed | 147 checks |
| v0111i | passed | 50 checks |
| v0111n | passed | 150 checks |
| v0111q | passed | 82 checks |
| v0111r | passed | 76 checks |
| v0112b | passed | 42 checks |
| v0112g | passed | 54 checks |
| v0112h | passed | 76 checks |
| v0112n | passed | 302 checks |
| v0112p | passed | 63 checks |
| v0112r | passed | 17 checks |
| v0112t | passed | 116 checks |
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
| v0990f | passed | 238 checks |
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
| verlines | passed | 20 checks |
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
- File without an entry: `docs/developer-guide.md`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/manual.md`
- File without an entry: `src/core/collab/ProjectHostBackend.cpp`
- File without an entry: `src/core/collab/ProjectHostBackend.h`
- File without an entry: `src/core/collab/StatusModel.h`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 06632f91 Compiled Word files open in Word without "unreadable content"; ca16aad3 Quillbinder Server 0.112.0: the container reads the key file and keeps its keys off the drive; its page looked at; small notes from the Windows line [skip ci]
- `THIRD-PARTY.md` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 5165d563 0.112.0: manual, list of changes, handover entries, notes [skip ci]
- `docs/developer-guide.md` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 6cd00dc3 Compile: page 1 is the first page of the text, headers and footers stay in the margins and can be mirrored
- `docs/i18n/de/manual.md` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 5a6d224e Manual: Word's question about the fields of a compiled file, and which answer is right [skip ci]; 609d559d The guide follows the token's finished setup page; e6e70d6e A guide for the NAS server and encryption under Help; the welcome project for 0.112; 71ebcdd6 The token's own Wi-Fi with a page for its setup; a96fcdaa Faster backups: files are read and packed side by side, each opened once [skip ci]; 01fde1b0 Three papers of a project, each set in its own place, and one window for all; e09be283 Manual: the image file goes onto the NAS before the Docker app can import it [skip ci]; 3a0b62e9 The token: which board package, and the port of its answers [skip ci]; 5479d5eb The token as a lock: manual in English and German, notes, handover entries [skip ci]; 022b4d5a Translation Helper 2.3: a new symbol, two speech bubbles with an A and a Chinese character [skip ci]; 6cd00dc3 Compile: page 1 is the first page of the text, headers and footers stay in the margins and can be mirrored; 78933096 One paper for the whole project: page view, printing and compiling; 84da5198 Repairs from the Windows and Android lines, names of encrypted projects, Live Sync starts for a server with locks [skip ci]; ee0bb761 The server's page names the address that the pairing list shows [skip ci]; 931efa5a 0.112.0: the German manual, the audit's list, the suite also builds without the server [skip ci]
- `docs/manual.md` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 5a6d224e Manual: Word's question about the fields of a compiled file, and which answer is right [skip ci]; 609d559d The guide follows the token's finished setup page; e6e70d6e A guide for the NAS server and encryption under Help; the welcome project for 0.112; 71ebcdd6 The token's own Wi-Fi with a page for its setup; a96fcdaa Faster backups: files are read and packed side by side, each opened once [skip ci]; 01fde1b0 Three papers of a project, each set in its own place, and one window for all; e09be283 Manual: the image file goes onto the NAS before the Docker app can import it [skip ci]; 3a0b62e9 The token: which board package, and the port of its answers [skip ci]; 5479d5eb The token as a lock: manual in English and German, notes, handover entries [skip ci]; 022b4d5a Translation Helper 2.3: a new symbol, two speech bubbles with an A and a Chinese character [skip ci]; 6cd00dc3 Compile: page 1 is the first page of the text, headers and footers stay in the margins and can be mirrored; 78933096 One paper for the whole project: page view, printing and compiling; fb78f562 The pairing text says who is let in: the device [skip ci]; 84da5198 Repairs from the Windows and Android lines, names of encrypted projects, Live Sync starts for a server with locks [skip ci]; ee0bb761 The server's page names the address that the pairing list shows [skip ci]; 5165d563 0.112.0: manual, list of changes, handover entries, notes [skip ci]
- `src/core/collab/ProjectHostBackend.cpp` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 49d8fc38 Live Sync: an encrypted project can go to a server that has a key of its own
- `src/core/collab/ProjectHostBackend.h` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; 49d8fc38 Live Sync: an encrypted project can go to a server that has a key of its own
- `src/core/collab/StatusModel.h` (changed): 3c29a2e4 Test syncserver: the status linux/full counts the code check, too [skip ci]; fb6ee53b Encrypted projects on the server: the windows in the program, German texts, checks [skip ci]
