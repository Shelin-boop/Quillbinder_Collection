# Quillbinder 0.108.0 rc9 (Linux)

| | |
|---|---|
| Version | 0.108.0 rc9 |
| Release | tested |
| Tag | v0.108.0-rc9 |
| Source commit | 015726757457d0ceabebe79823e593765fd86510, 2026-12-17 15:02 UTC |
| Previous release | v0.107.0-untested, 20553f77b67e7659f44b33cb5e88864035ce7d4b |
| Commits | 28 |

## 1 Functionality

### Added
- **mindmap-auto-map** (verified): Notes > Auto-Map of the Binder lays out the binder below the board's folder as linked notes and follows it: new documents appear, moved ones move, renamed ones change their name and deleted ones go. The map file keeps this setting and marks the notes the auto-map made. Files: `src/core/MindMap.cpp`, `src/core/MindMap.h`, `src/ui/MindMapController.cpp`, `src/ui/MindMapController.h`, `src/ui/MindMapDoc.cpp`, `src/ui/MindMapDoc.h`, `src/ui/MindMapScene.cpp`, `src/ui/MindMapScene.h`, `src/ui/MindMapView.cpp`. Suites: v0108a.
- **mindmap-story-logic** (verified): A mind-map note can be an event with the function AND, OR, XOR or NOT over the notes whose arrows point at it, and the writer ticks those inputs on the board. A reached event turns green and can be the input of another one; the map file stores the functions and the ticks. Files: `src/core/MindMap.cpp`, `src/core/MindMap.h`, `src/ui/MindMapController.cpp`, `src/ui/MindMapController.h`, `src/ui/MindMapScene.cpp`, `src/ui/MindMapScene.h`, `src/ui/MindMapView.cpp`. Suites: v0108a.
- **release-handover-file** (verified): Every release carries RELEASE_HANDOVER.md beside its files: the released Linux program and what changed since the previous release, from the entry files in handover/. The file is not part of the signed checksum list. Files: `tools/release-handover.py`, `tools/handover-commit.sh`, `handover/README.md`. Suites: handover.
- **story-arc-analyzer** (verified): Project > Story Arc Analyzer shows the tension of the Draft as a graph, document by document, with each document's role, corrections kept with the project, reference curves and an export as CSV and PNG. It reads English and German texts on this computer and is a built-in part that the Add-on Manager can switch off. Files: `plugins/tools/story-arc/*`, `addons/tool-story-arc/*`, `packaging/builtin-addons.txt`, `plugins/tools/CMakeLists.txt`, `src/core/Addons.cpp`, `src/ui/MainWindowTools.cpp`. Suites: storyarc.

### Changed
- **checks-and-security-watch** (verified): The suite v0106c runs with every full test run, so the loudness checks of Read Aloud run on every push. The daily security watch follows the parts of the Linux program only. Files: `tools/run-all-tests.sh`, `tools/security-watch.json`. Suites: v0106c, secwatch.
- **german-texts** (verified): The German interface texts cover the Story Arc Analyzer and the new language and dictionary texts. Texts no longer used are gone from the catalog. Files: `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`, `addons/translation-proofreading/source/translations/tp_de.ts`, `addons/translation-proofreading/source/translations/tp_de.qm`. Suites: v0950f.
- **handwriting-button-toolbars** (verified): Putting the Handwriting button on a toolbar switches View > Toolbars > Handwriting Button on, and taking it off every bar switches it off. Files: `src/ui/MainWindowBars.cpp`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`. Suites: v0990j.
- **livesync-detached-session** (untested): A Live Sync session that has lost its link to the service no longer asks for a missing file through it; it waits and asks once it is connected again. Files: `src/core/collab/ClientSession.cpp`. Suites: none.
- **livesync-discovery-header** (verified): Live Sync's search for devices on the local network sets the header fields of a message before reading them, so a short or broken message cannot leave them unset. Files: `src/core/collab/net/Mdns.cpp`. Suites: ls5.
- **manuals-and-welcome-project** (verified): The manual, the quick start and the welcome project describe the Linux program in English and German, with a new section on the Story Arc Analyzer. Files: `docs/manual.md`, `docs/i18n/de/*`, `resources/welcome/docs/*`. Suites: v0950f.
- **mindmap-linked-notes** (verified): A mind-map note linked to a document or chapter shows that item's label color, icon and name and follows them when they change. The map file stores the linked item of each note. Files: `src/core/MindMap.cpp`, `src/core/MindMap.h`, `src/ui/MindMapDoc.cpp`, `src/ui/MindMapDoc.h`, `src/ui/MindMapScene.cpp`, `src/ui/MindMapScene.h`. Suites: v0108a.
- **project-search-hit-by-hit** (verified): The project search has Previous Hit and Next Hit (F3 and Shift+F3 while the find bar is closed), and each opens its result at the hit, marked stronger than the other matches in the editor. A search that runs again, after an edit or by the search field's own timer, keeps the hit the writer is at. Files: `src/ui/BinderPanel.cpp`, `src/ui/BinderPanel.h`, `src/ui/MainWindowSearch.cpp`, `src/ui/EditorPane.cpp`, `src/ui/EditorPane.h`, `src/ui/TextEditor.cpp`, `src/ui/TextEditor.h`. Suites: v0108a, m8.
- **read-aloud-loudness** (verified): Read Aloud measures each sentence while reading and brings it to -21 LUFS, changing it by 6 dB at most, so voices that read louder or softer from run to run sound even. Files: `src/core/ReadAloudAudio.cpp`, `src/core/ReadAloudAudio.h`, `src/core/ReadAloud.cpp`. Suites: v0106c.
- **regex-jit-off** (verified): Regular expressions run without the just-in-time compiler of PCRE2 10.49 inside Qt 6.12.1, which has two out-of-bounds writes. The program's self-test fails when that compiler is on. Files: `src/main.cpp`. Suites: v019.
- **relay-port-message** (verified): When another program holds port 80, 443 or 7842, the sync server's set-up names the address and the program that holds it. Files: `packaging/server/install-relay.sh`. Suites: syncserver.
- **release-files** (verified): The version is 0.108.0 rc9, and the AppStream description names it. The full AppImage is built without dictionary add-ons of other languages and without the Kokoro package. Files: `packaging/linux/quillbinder.metainfo.xml`, `packaging/linux/build-full-appimage.sh`, `packaging/linux/build-addons.sh`, `CMakeLists.txt`. Suites: v050, v0100h.
- **speech-languages-english-german** (verified): Speech Transcription, Read Aloud and Handwriting offer English and German only, and a stored other language falls back to English. Voice and style packs of other languages are refused. Files: `plugins/tools/speech-transcription/*`, `src/core/ReadAloud.cpp`, `src/ui/ReadAloudPage.cpp`, `src/ui/ReadAloudPage.h`, `src/ui/handwriting/*`, `resources/ai/models.json`. Suites: v0950g, v0100s.
- **tool-interface-1-6** (verified): The tool interface 1.6 gives a tool the whole Draft as its scope, including the documents not marked for compile. Files: `src/tools/ToolApi.h`, `src/ui/ToolHost.cpp`, `src/ui/ToolHost.h`. Suites: storyarc.
- **translation-helper-english-german** (verified): Translation Helper works between English and German and has interface texts in these two languages only. Its package is built for Linux alone. Files: `addons/translation-proofreading/*`. Suites: v0100q, addonentry.
- **update-check-full-appimage** (verified): The check for updates offers the full AppImage of a new version and add-on updates, and reads only the Linux block of the update file. Files: `src/core/UpdateCheck.cpp`, `src/core/UpdateCheck.h`, `src/ui/UpdateChecker.cpp`, `src/ui/UpdateChecker.h`. Suites: v0920.

### Removed
- **kokoro-leftovers-removed** (verified): The engine package of Kokoro, unused since 0.102.0, and its build of espeak-ng are gone from the source and the release. Read Aloud's small voices stay Pocket TTS and Phonon. Files: `engines/kokoro/*`, `addons/kokoro-engine/*`, `src/tools/QbKokoro.h`, `THIRD-PARTY.md`, `packaging/linux/build-addons.sh`. Suites: deps.
- **languages-english-german** (verified): The program speaks English and German only: the nine other interface languages, their manuals, quick starts, welcome projects and Qt texts are gone. A stored interface language other than these two opens the program in English. Files: `translations/*`, `docs/i18n/*`, `resources/welcome/*`, `resources/resources.qrc`, `src/ui/Language.cpp`, `src/ui/Language.h`, `src/ui/FirstStartDialog.cpp`, `src/ui/FirstStartDialog.h`, `src/ui/OptionsDialog.cpp`, `src/ui/OptionsDialog.h`, `src/ui/AppSettings.cpp`, `src/ui/AppSettings.h`, `src/text/TextUtil.cpp`, `src/text/TextUtil.h`, `src/ui/PronunciationDialog.cpp`, `src/ui/AiDownloads.cpp`, `src/ui/AddonDialogs.cpp`. Suites: v0950f, v0950g, welcdark.
- **other-systems-code-removed** (verified): Code that only the Windows and Android programs used is gone from the Linux program: the portable mode, the setup and APK updates, the Android services and the other systems' branches of saving, Live Sync, keys, media and crash handling. None of it ran on Linux, and the Transcription Model add-on now names Linux as its only system. Files: `engines/qbai/*`, `plugins/importers/web/WebImporter.cpp`, `plugins/importers/word97/Word97Importer.cpp`, `plugins/media/*`, `src/compile/PdfExporter.cpp`, `src/compile/PluginManager.cpp`, `src/compile/PluginManager.h`, `src/core/AiCatalog.cpp`, `src/core/AiEngine.cpp`, `src/core/AudioBackend.h`, `src/core/Backup.cpp`, `src/core/CrashGuard.cpp`, `src/core/CrashGuardOther.cpp`, `src/core/FailureKind.cpp`, `src/core/Launcher.cpp`, `src/core/ModelMemory.cpp`, `src/core/PathSafety.cpp`, `src/core/Paths.h`, `src/core/Platform.cpp`, `src/core/Platform.h`, `src/core/Power.cpp`, `src/core/SafeSave.h`, `src/core/SaveBatch.cpp`, `src/core/TestPreload.cpp`, `src/core/VoiceEngine.cpp`, `src/core/WanEngine.cpp`, `src/core/WebArchive.cpp`, `src/core/Zip.cpp`, `src/core/collab/HostBackup.cpp`, `src/core/collab/LocalLink.cpp`, `src/core/collab/PathClass.cpp`, `src/core/collab/Service.cpp`, `src/core/crypto/KeyStore.cpp`, `src/core/crypto/Vault.cpp`, `src/core/crypto/Wallet.cpp`, `src/text/FontFaces.cpp`, `src/ui/AiModelForm.cpp`, `src/ui/AppMenuEntry.cpp`, `src/ui/BatteryWarning.cpp`, `src/ui/CrashDialogs.cpp`, `src/ui/FontInstall.cpp`, `src/ui/FullInstallWindow.cpp`, `src/ui/JoinLinks.cpp`, `src/ui/KeyboardLayoutSystem.cpp`, `src/ui/LicensesDialog.cpp`, `src/ui/LinkOpen.cpp`, `src/ui/LiveSyncStatusWindow.cpp`, `src/ui/MainWindowExtras.cpp`, `src/ui/MainWindowFormat.cpp`, `src/ui/MainWindowProfiles.cpp`, `src/ui/MainWindowSmall.cpp`, `src/ui/MainWindowSync.cpp`, `src/ui/MediaView.cpp`, `src/ui/MindMapOverview.cpp`, `src/ui/OptionsDialogStorage.cpp`, `src/ui/OwnClipboard.cpp`, `src/ui/Profiles.cpp`, `src/ui/Theme.cpp`, `src/ui/UninstallDialog.cpp`, `src/ui/Zoom.cpp`, `src/core/Portable.cpp`, `src/core/Portable.h`, `src/ui/PortableSetup.cpp`, `src/ui/PortableSetup.h`, `addons/transcription-model/manifest.json`, `plugins/tools/transcription-model/*`, `src/core/AsrCheck.cpp`, `src/core/AsrCheck.h`, `src/core/Uninstall.cpp`, `src/core/Uninstall.h`, `src/tools/QbAi.h`, `src/tools/QbVoice.h`, `src/tools/QbWan.h`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/LiveSyncServiceControl.h`. Suites: v0100x, v0100g, v0104a, m13.
- **spelling-dictionaries-system** (verified): The spelling check works in English and German with the system's dictionaries, and no dictionary download is offered any more. Dictionary add-ons of other languages that are installed are removed at the next start. Files: `src/core/Dictionaries.cpp`, `src/core/Dictionaries.h`, `src/ui/DictionaryOffer.cpp`, `src/ui/DictionaryOffer.h`, `addons/dictionary-*`, `src/core/Addons.cpp`, `src/core/Addons.h`, `src/main.cpp`, `src/ui/SpellChecker.cpp`. Suites: v0950g.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **german-texts** (verified): The German interface texts cover the Story Arc Analyzer and the new language and dictionary texts. Texts no longer used are gone from the catalog.
- **handwriting-button-toolbars** (verified): Putting the Handwriting button on a toolbar switches View > Toolbars > Handwriting Button on, and taking it off every bar switches it off.
- **languages-english-german** (verified): The program speaks English and German only: the nine other interface languages, their manuals, quick starts, welcome projects and Qt texts are gone. A stored interface language other than these two opens the program in English.
- **manuals-and-welcome-project** (verified): The manual, the quick start and the welcome project describe the Linux program in English and German, with a new section on the Story Arc Analyzer.
- **mindmap-auto-map** (verified): Notes > Auto-Map of the Binder lays out the binder below the board's folder as linked notes and follows it: new documents appear, moved ones move, renamed ones change their name and deleted ones go. The map file keeps this setting and marks the notes the auto-map made.
- **mindmap-linked-notes** (verified): A mind-map note linked to a document or chapter shows that item's label color, icon and name and follows them when they change. The map file stores the linked item of each note.
- **mindmap-story-logic** (verified): A mind-map note can be an event with the function AND, OR, XOR or NOT over the notes whose arrows point at it, and the writer ticks those inputs on the board. A reached event turns green and can be the input of another one; the map file stores the functions and the ticks.
- **project-search-hit-by-hit** (verified): The project search has Previous Hit and Next Hit (F3 and Shift+F3 while the find bar is closed), and each opens its result at the hit, marked stronger than the other matches in the editor. A search that runs again, after an edit or by the search field's own timer, keeps the hit the writer is at.
- **speech-languages-english-german** (verified): Speech Transcription, Read Aloud and Handwriting offer English and German only, and a stored other language falls back to English. Voice and style packs of other languages are refused.
- **story-arc-analyzer** (verified): Project > Story Arc Analyzer shows the tension of the Draft as a graph, document by document, with each document's role, corrections kept with the project, reference curves and an export as CSV and PNG. It reads English and German texts on this computer and is a built-in part that the Add-on Manager can switch off.
- **translation-helper-english-german** (verified): Translation Helper works between English and German and has interface texts in these two languages only. Its package is built for Linux alone.

### Behavior
- **languages-english-german** (verified): The program speaks English and German only: the nine other interface languages, their manuals, quick starts, welcome projects and Qt texts are gone. A stored interface language other than these two opens the program in English.
- **livesync-detached-session** (untested): A Live Sync session that has lost its link to the service no longer asks for a missing file through it; it waits and asks once it is connected again.
- **mindmap-auto-map** (verified): Notes > Auto-Map of the Binder lays out the binder below the board's folder as linked notes and follows it: new documents appear, moved ones move, renamed ones change their name and deleted ones go. The map file keeps this setting and marks the notes the auto-map made.
- **mindmap-story-logic** (verified): A mind-map note can be an event with the function AND, OR, XOR or NOT over the notes whose arrows point at it, and the writer ticks those inputs on the board. A reached event turns green and can be the input of another one; the map file stores the functions and the ticks.
- **project-search-hit-by-hit** (verified): The project search has Previous Hit and Next Hit (F3 and Shift+F3 while the find bar is closed), and each opens its result at the hit, marked stronger than the other matches in the editor. A search that runs again, after an edit or by the search field's own timer, keeps the hit the writer is at.
- **read-aloud-loudness** (verified): Read Aloud measures each sentence while reading and brings it to -21 LUFS, changing it by 6 dB at most, so voices that read louder or softer from run to run sound even.
- **regex-jit-off** (verified): Regular expressions run without the just-in-time compiler of PCRE2 10.49 inside Qt 6.12.1, which has two out-of-bounds writes. The program's self-test fails when that compiler is on.
- **speech-languages-english-german** (verified): Speech Transcription, Read Aloud and Handwriting offer English and German only, and a stored other language falls back to English. Voice and style packs of other languages are refused.
- **spelling-dictionaries-system** (verified): The spelling check works in English and German with the system's dictionaries, and no dictionary download is offered any more. Dictionary add-ons of other languages that are installed are removed at the next start.
- **story-arc-analyzer** (verified): Project > Story Arc Analyzer shows the tension of the Draft as a graph, document by document, with each document's role, corrections kept with the project, reference curves and an export as CSV and PNG. It reads English and German texts on this computer and is a built-in part that the Add-on Manager can switch off.
- **translation-helper-english-german** (verified): Translation Helper works between English and German and has interface texts in these two languages only. Its package is built for Linux alone.
- **update-check-full-appimage** (verified): The check for updates offers the full AppImage of a new version and add-on updates, and reads only the Linux block of the update file.

### File formats
- **mindmap-auto-map** (verified): Notes > Auto-Map of the Binder lays out the binder below the board's folder as linked notes and follows it: new documents appear, moved ones move, renamed ones change their name and deleted ones go. The map file keeps this setting and marks the notes the auto-map made.
- **mindmap-linked-notes** (verified): A mind-map note linked to a document or chapter shows that item's label color, icon and name and follows them when they change. The map file stores the linked item of each note.
- **mindmap-story-logic** (verified): A mind-map note can be an event with the function AND, OR, XOR or NOT over the notes whose arrows point at it, and the writer ticks those inputs on the board. A reached event turns green and can be the input of another one; the map file stores the functions and the ticks.

### Interfaces
- **tool-interface-1-6** (verified): The tool interface 1.6 gives a tool the whole Draft as its scope, including the documents not marked for compile.

### Protocols
- **livesync-detached-session** (untested): A Live Sync session that has lost its link to the service no longer asks for a missing file through it; it waits and asks once it is connected again.
- **livesync-discovery-header** (verified): Live Sync's search for devices on the local network sets the header fields of a message before reading them, so a short or broken message cannot leave them unset.
- **update-check-full-appimage** (verified): The check for updates offers the full AppImage of a new version and add-on updates, and reads only the Linux block of the update file.

## 3 Dependencies

- Removed: espeak-ng 1.51 (tools/get-espeak.sh)

## 4 Test cases

- Added: handover, storyarc, v0106c, v0108a
- Changed: addonentry, audit1, deps, ls1, ls2, ls3, ls8, lsx, m10, m11, m12, m13, m14, m6, m7, m8, mmoverview, models5, models6, qb_tests, saveas, secwatch, sticky, stshard, syncserver, ui, v0100b, v0100c, v0100e, v0100f, v0100g, v0100h, v0100i, v0100j, v0100k, v0100l, v0100n, v0100o, v0100p, v0100q, v0100r, v0100s, v0100t, v0100x, v0102a, v0103a, v0104a, v0105a, v0105b, v0106a, v0106b, v0106w, v019, v020, v021, v040, v0401, v0402, v050, v060, v0605, v061, v062, v0650, v0700, v0810, v0811, v0813, v0901, v0902, v0903, v0904, v0911, v0913, v0920, v0930e, v0931, v0940a, v0940b, v0940c, v0940d, v0940e, v0950b, v0950c, v0950f, v0950g, v0990b, v0990c, v0990d, v0990e, v0990f, v0990h, v0990j, v0990l, v0990n, verlines, w2, w3, w4c, wan1, wan2, wan3, welcdark
- Removed: w4
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs.h`, `tests/crashsafe/cs_android2.cpp`, `tests/crashsafe/cs_audit.cpp`, `tests/crashsafe/cs_cases.cpp`, `tests/crashsafe/cs_common.cpp`, `tests/crashsafe/cs_component2.cpp`, `tests/crashsafe/cs_component3.cpp`, `tests/crashsafe/cs_faults.cpp`, `tests/crashsafe/cs_list.cpp`, `tests/crashsafe/cs_livesync.cpp`, `tests/crashsafe/cs_new0100b.cpp`, `tests/crashsafe/cs_new090.cpp`, `tests/crashsafe/cs_new099.cpp`, `tests/crashsafe/cs_plat.cpp`, `tests/crashsafe/cs_plat.h`, `tests/crashsafe/cs_process.cpp`, `tests/crashsafe/cs_sync.cpp`, `tests/crashsafe/cs_sys_common.cpp`, `tests/crashsafe/cs_sys_more.cpp`, `tests/crashsafe/cs_sys_rest.cpp`, `tests/crashsafe/cs_sys_writing2.cpp`, `tests/crashsafe/cs_usability.cpp`, `tests/crashsafe/cs_win0100.cpp`, `tests/crashsafe/cs_win0106.cpp`, `tests/crashsafe/faultinject_win.cpp`, `tests/crashsafe/sender_win.py`, `tests/crashsafe/tp-standin/CMakeLists.txt`, `tests/crashsafe/tp-standin/standin.cpp`, `tests/crashsafe/wl_fake_input.cpp`, `tests/crashsafe_tests.cpp`, `tests/engine_names.h`, `tests/fakeqbai/FakeQbAi.cpp`, `tests/fakeqbvoice/FakeQbVoice.cpp`, `tests/faultshim.h`, `tests/faultshim_win.cpp`, `tests/mobile_fit_tests.cpp`, `tests/mobile_tests.cpp`, `tests/server/relay-run.sh`, `tests/test_links.h`

## 5 Test results


| Suite | Result | Note |
|---|---|---|
| addonentry | passed | 25 checks |
| audit1 | passed | 67 checks |
| deps | passed | 78 checks |
| fixes | passed | 35 checks |
| fuzz | passed | 12 checks |
| handover | passed | 48 checks |
| ls1 | passed | 165 checks |
| ls10 | passed | 143 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 261 checks |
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
| stshard | passed | 33 checks |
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
| v0102a | passed | 47 checks |
| v0103a | passed | 57 checks |
| v0104a | passed | 40 checks |
| v0105a | passed | 69 checks |
| v0105b | passed | 29 checks |
| v0106a | passed | 86 checks |
| v0106b | passed | 82 checks |
| v0106c | passed | 9 checks |
| v0106w | passed | 34 checks |
| v0108a | passed | 66 checks |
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
| v0902 | passed | 58 checks |
| v0903 | passed | 39 checks |
| v0904 | passed | 12 checks |
| v0910 | passed | 41 checks |
| v0911 | passed | 42 checks |
| v0913 | passed | 26 checks |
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
| v0990f | passed | 237 checks |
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

- Entry livesync-detached-session: untested

## 7 Known defects

None.

## 8 Changes without description

None.
