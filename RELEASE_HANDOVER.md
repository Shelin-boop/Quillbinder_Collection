# Quillbinder 0.111.0 beta (Linux)

| | |
|---|---|
| Version | 0.111.0 beta |
| Release | tested |
| Tag | v0.111.0-beta |
| Source commit | 30891d8262b1d42cb8664e4aec63c614c5c14e58, 2026-12-27 11:38 UTC |
| Previous release | v0.110.0-beta, 8d645c1fdd240833233fed815db4995536e5c0c1 |
| Commits | 7 |

## 1 Functionality

### Added
- **backups-of-the-leading-device** (verified): The device that hosts a shared project backs it up by itself every hour when something was changed. Beside the newest backups one of each day stays for 30 days (the tooltip of the number says so, and what 0 means), and each device deletes only its own backups, which carry its code in their names (as in "My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX"). A backup leaves 2 GB or a tenth of a drive free, and when it cannot, nothing older is deleted and the writer is warned once. Files: `src/core/Backup.cpp`, `src/core/Backup.h`, `src/core/collab/HostBackup.cpp`, `src/core/collab/HostBackup.h`, `src/core/collab/Service.cpp`, `src/core/collab/Service.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/OptionsDialog.cpp`, `src/ui/FirstStartDialog.cpp`, `src/ui/ProfileDialogs.cpp`, `translations/quillbinder_de.ts`, `translations/quillbinder_de.qm`. Suites: v0111b, v0903, v0920, v0930c, v0990f, ls8, ls9, v0950a, m13.
- **live-sync-everything-sent** (verified): The Live Sync button says "Everything sent" when what was written on this device is on another one, too, so that it can be switched off or taken away. While no other device is there, the program names the one that was active last, with the date and time. Files: `src/core/collab/StatusModel.h`, `src/core/collab/Service.*`, `src/core/collab/Registry.*`, `src/ui/LiveSyncDialogs.*`, `src/ui/LiveSyncTab.*`, `src/ui/LiveSyncUi.*`. Suites: v0111q, ls5, ls7.
- **live-sync-random-test** (verified): A random test of Live Sync: two to five devices in one process with simulated time, network and disk do a list of steps made from a number, and afterward no word may be lost, all devices must hold the same project, and nothing may hang. A failing run repeats exactly and is shortened by itself. The program itself is not changed. Files: `tests/lsprobe_tests.cpp`, `tests/lsprobe_sim.cpp`, `tests/lsprobe_sim.h`, `tests/CMakeLists.txt`, `tools/run-all-tests.sh`. Suites: lsr.
- **live-sync-without-connection** (verified): Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update. Files: `src/core/collab/`, `src/core/translation/ServerLink.cpp`, `translation-server/src/ServerCore.cpp`, `src/ui/ProjectQuestions.*`, `src/ui/QuestionsDialog.*`, `src/ui/DiffHtml.*`, `src/ui/LiveSyncTab.*`, `src/ui/LiveSyncUi.*`, `src/ui/LiveSyncDialogs.*`, `src/ui/RowMarks.*`, `src/ui/BinderPanel.*`, `src/ui/MainWindowLiveSync.*`. Suites: lsr, v0111r, v0111q, v1101l, ls1, ls4, ls5, ls6, ls7, ls9, ls10.
- **nas-server** (verified): Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over. Files: `nas-server/`, `.github/workflows/release.yml`, `tools/download-page.py`, `tools/release-notes.py`, `src/core/collab/PutOnServer.*`, `src/core/collab/Service.*`, `src/core/collab/StatusModel.h`, `src/core/collab/net/DeviceIdentity.h`, `src/core/collab/net/Pairing.*`, `src/core/collab/net/PeerStore.*`, `src/ui/PutOnServerDialog.*`, `src/ui/LiveSyncControl.h`, `src/ui/LiveSyncServiceControl.*`, `src/ui/LiveSyncUi.*`. Suites: v0111n, ls1, ls5, ls6, ls7, m13, syncserver.
- **project-fonts** (verified): Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again. Files: `src/core/FontFile.*`, `src/core/FontUse.*`, `src/core/collab/`, `src/text/ProjectFontFiles.*`, `src/text/FontFaces.*`, `src/ui/ProjectFonts.*`, `src/ui/ProjectFontsDialog.*`, `src/ui/LiveSyncTab.*`, `src/ui/LiveSyncUi.*`, `src/ui/MainWindowLiveSync.cpp`. Suites: v0111f, ls1, ls2, ls3, ls4, ls5, ls8.

### Changed
- **download-page-servers** (verified): The download page has one card "Servers" below the three systems, with the sync server and the translation server for Windows and for Linux. Before, the sync server had that card alone and the translation server was among the other downloads of Linux and Windows. Files: `tools/download-page.py`. Suites: syncserver, v1100t.
- **live-sync-drafts-of-everything** (verified): Recovery drafts hold mind maps, snapshots, notes, objects, labels and settings, not texts alone. Take Over puts them into the project, Keep as Copy makes documents of snapshots, and the buttons are on only where they can act. Files: `src/core/collab/Drafts.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/TakeIn.cpp`, `src/ui/LiveSyncDialogs.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/MainWindowLiveSync.cpp`. Suites: v1101l, ls9.
- **live-sync-narrow-bar** (verified): The bar that asks about two versions of a document puts its buttons below the text when there is little room beside them, so that it no longer makes the window wider than a narrow screen. Files: `src/ui/LiveSyncTab.cpp`, `src/ui/QuestionsDialog.cpp`. Suites: v0111q.
- **security-watch-llama** (verified): The daily security watch of the project shows nine old findings of the language model library llama.cpp as done, each with its reason. All of them were fixed before the version that Quillbinder brings. The program itself is unchanged. Files: `tools/security-watch.json`. Suites: secwatch.

### Fixed
- **all-ai-models-of-add-ons** (verified): The window with all AI models and the line that counts them now also show the four models of the Translation Helper, with their size, the memory they need, whether they fit the computer and whether they are downloaded, and the models can be downloaded and removed there. The Translation Helper 2.2 names its models through a new optional part of the interface for tools, version 1.8. An older helper goes on working, and the window says that it has to be updated. Files: `src/tools/ToolApi.h`, `src/ui/ToolAiModels.h`, `src/ui/ToolAiModels.cpp`, `src/ui/AiModelWindow.h`, `src/ui/AiModelWindow.cpp`, `src/ui/OptionsDialog.cpp`, `src/ui/ToolHost.h`, `src/ui/ToolHost.cpp`, `addons/translation-proofreading/source/src/TranslateTool.h`, `addons/translation-proofreading/source/src/TranslateTool.cpp`, `addons/translation-proofreading/source/src/OptionsPage.h`, `addons/translation-proofreading/source/src/OptionsPage.cpp`, `addons/translation-proofreading/source/src/ModelStore.cpp`. Suites: v0111i, v0100c, v0100f, v0100j, v0100k, v0100o, v061, v0920, v0990b, v1100t, translator.
- **compare-two-versions** (verified): The compare window took two versions of one text with few words in common for two different chapters, and offered to put the document into the Trash. It compares them as one text now, for recovery drafts and for what was changed on two devices. Files: `src/import/Compare.*`, `src/ui/CompareDialog.*`, `src/ui/MainWindowLiveSync.*`. Suites: v0111q, v1101l.
- **font-list-at-the-end** (verified): The program could crash at its very end when a window was still open, because Qt empties its font list then and tells the font boxes. A window closed while a backup was running no longer stays open until the next key or click (seen without GLib only). Files: `src/ui/FontBox.cpp`, `src/core/collab/HostBackup.cpp`. Suites: v0111f, ls8.
- **full-host-keeps-changes** (verified): When the host of a shared project had no space left, a change of another device was given up after about 20 seconds and became a recovery draft. It now stays on the device and is sent again until there is space. The host also notices a full disk while the content arrives, and after about 15 seconds the other devices go on by themselves until it can save again. Files: `src/core/collab/Blobs.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/Service.cpp`. Suites: v0111n, ls5, lsr.
- **live-sync-answered-question** (verified): Live Sync: a question answered while the host did not respond, with the document written in at once, could lose the version just chosen; it stays now. A document clicked into in the very moment the device was connected again could stay without an answer whether it may be written in. Files: `src/core/collab/Service.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSettle.cpp`. Suites: lsr, v0111q, v1101l.
- **live-sync-crash-snapshot** (verified): Live Sync: the program could crash when another device took over the hosting while this one waited for a snapshot. A snapshot in that moment is refused with a sentence that says why. A host that was killed during a snapshot no longer counts the document's text as changed at its next start. Files: `src/core/collab/HostBackup.cpp`. Suites: lsr, ls8.
- **live-sync-deleting** (verified): Live Sync: a document that is deleted or put into the Trash while another device writes in it, draws in its mind map, renames it or adds to its folder stays where it was, and a note says so. What is deleted for good goes from the drives of the other devices, too. Files: `src/core/collab/ChangeUnits.cpp`, `src/core/collab/ServiceClient.cpp`, `src/core/collab/TakeIn.cpp`, `src/core/collab/HostSession.cpp`, `src/core/collab/PathClass.cpp`, `src/ui/MainWindowLiveSync.cpp`. Suites: lsr, v1101l, ls4.
- **live-sync-finding-each-other** (verified): Live Sync: a device no longer stays on "being brought up to date" for ever after two devices saved at the same moment, takes connections with a clock that was set back, and finds a new host without a pairing with it and without announcements in the network. Files: `src/core/collab/ClientSession.cpp`, `src/core/collab/Registry.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/net/RunningTime.h`, `src/core/collab/net/TlsLink.cpp`, `src/core/collab/net/Discovery.cpp`, `src/core/collab/net/Pairing.cpp`, `src/core/collab/net/Frames.cpp`. Suites: lsr, v1101l, ls1, ls10.
- **live-sync-folder-put-back** (verified): Live Sync: when a backup or a sync program put an older state of a shared project folder back, or the host ended in the middle of a save, or the hosting changed several times while a device was away, newer texts could go on all devices. What the other devices have beyond the state that was put back now comes back from them, and a note says what happened. Files: `src/core/collab/HostSession.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/Registry.cpp`, `src/core/collab/Authority.cpp`, `src/core/collab/HostBackup.cpp`, `src/core/collab/Drafts.cpp`. Suites: lsr, v1101l.
- **live-sync-freed-id** (verified): Live Sync: a window of a shared project could stop sending what was written in it to the other devices until it was closed, because the answer to its last change was written with an id read from freed memory. The test scripts let glibc write over freed memory now, so that this kind of fault shows. Files: `src/core/collab/Service.cpp`, `src/core/collab/Service.h`. Suites: lsr, v0111q.
- **live-sync-full-drive** (verified): Live Sync: with a full drive a text counted as saved and was gone when the program ended. It now stays in the window, a note and the Live Sync button say so, saving is tried again every few seconds, and closing the project asks first. Live Sync goes on by itself when there is room again. Files: `src/core/collab/Outbox.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ServiceClient.cpp`, `src/core/collab/Service.cpp`, `src/core/collab/Authority.cpp`, `src/core/collab/Handover.cpp`, `src/core/collab/Registry.cpp`, `src/core/collab/Gate.h`, `src/core/Project.cpp`, `src/ui/MainWindow.cpp`, `src/ui/MainWindowLiveSync.cpp`. Suites: lsr, v1101l.
- **live-sync-hosting-after-a-new-start** (verified): Live Sync: when the connection broke just as the host handed the hosting to another device, and that device was ended before it changed anything, no device hosted the project any more and each one worked by itself; the other device takes the hosting now after its next start. After a new start of the host, a device gets more than 64 open documents back as well. Files: `src/core/collab/Service.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/proto/Messages.h`, `src/core/collab/proto/Messages.cpp`. Suites: v1101l, ls4, lsr.
- **live-sync-large-changes** (verified): Live Sync: a save with hundreds of documents, such as an import or an emptied Trash, goes in parts and arrives; before, it could be refused as a whole or was never sent. A folder with documents that is deleted for good is no longer refused, and of a refused change only the refused part waits for the writer's answer. When much is saved at once, a device no longer copies the whole project again after every second part, and what is deleted meanwhile does not come back. Files: `src/core/collab/ChangeUnits.cpp`, `src/core/collab/ServiceClient.cpp`, `src/core/collab/TakeIn.cpp`, `src/core/collab/HostSession.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/IndexDiff.cpp`, `src/core/collab/Outbox.cpp`, `src/core/collab/Service.cpp`. Suites: v1101l, lsr.
- **live-sync-later-day** (verified): Live Sync: the first opening of a shared project on a new day changed the host's project file without telling the other devices, and a device that joined then never got its copy. The host tells them now. Files: `src/core/collab/ProjectHostBackend.cpp`, `src/core/collab/ProjectHostBackend.h`, `src/core/Project.cpp`, `src/core/Project.h`. Suites: lsr, v1101l.
- **live-sync-missed-much** (verified): Live Sync: a device that had missed hundreds of changes was cut off while the host told it of them, again and again, because a link closed after 200 messages in one second; an open window could be cut off from its own service the same way and could only be read then. The limit is 5000 now, none within one device, and a device that missed more than 500 changes compares its copy with the host's list of files. Files: `src/core/collab/net/Frames.h`, `src/core/collab/net/Frames.cpp`, `src/core/collab/net/Link.h`, `src/core/collab/net/MemLink.h`, `src/core/collab/LocalLink.h`, `src/core/collab/HostSession.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/Service.h`, `src/core/collab/Service.cpp`, `src/core/collab/ServiceClient.cpp`. Suites: v1101l, ls1, ls8, lsr.
- **live-sync-new-project-shared** (verified): Live Sync: Share This Project and Put on the Server stayed off in a project that was just made (File > New Project, the welcome project), in one imported from Scrivener, and after Save As, until it was closed and opened again; they are on at once now. For a project in Scrivener's format, which cannot be shared, both now stay off also when the program starts with it. Share This Project has both faults in the versions before 0.111.0 as well (read in their code). Files: `src/ui/MainWindow.cpp`, `src/ui/LiveSyncUi.cpp`. Suites: ls5, ls7.
- **live-sync-nobody-hosts** (verified): Live Sync: when a device was killed, or lost its power, just while the hosting went over to it or from it, two devices could each go on by themselves for good and never bring their work together again. The device that the signed list names takes the hosting now as soon as it can. Files: `src/core/collab/Handover.cpp`, `src/core/collab/Authority.h`, `src/core/collab/Service.cpp`, `src/core/collab/Registry.cpp`, `src/core/collab/Registry.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`. Suites: ls5, ls6, lsr.
- **live-sync-pair-again** (verified): Live Sync: two devices of which only one had removed the other could not always be paired again: no digits came, and after ten seconds the pairing had failed with a message about the network. It works from either device now, also when the two still share a project. Versions before 0.111.0 have the fault, too. Files: `src/core/collab/Service.cpp`, `src/core/collab/net/TlsLink.cpp`. Suites: ls10, v0111n.
- **live-sync-silent-connection** (verified): Live Sync: a connection that falls silent without being closed (the other device sleeps, its network is gone, Android has put its program away) was taken for a good one for many minutes. Both ends send a heartbeat every 3 seconds now; after 15 seconds without one (7 while the device waits for a document) the device goes on alone and connects again when the other one is back. Files: `src/core/collab/Locks.h`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSession.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/Service.cpp`, `src/core/collab/Service.h`, `src/ui/MainWindowLiveSync.cpp`. Suites: ls4, v0111q, v1101l, lsr.
- **live-sync-tab-scrolls** (verified): The Live Sync tab of the inspector scrolls when the pane is low. As the tallest tab it kept the whole inspector higher than needed, and in the upright layout the editor lost that room. Files: `src/ui/LiveSyncTab.cpp`. Suites: v0930d, ls7.
- **live-sync-the-end** (verified): Live Sync: changes that are not sent yet when the sharing ends stay in this device's project, also with a full drive, and those that are left when the computer is switched off go into the emergency copy. A copy that was left can be joined again and works as a new one. Files: `src/ui/MainWindowLiveSync.cpp`, `src/ui/MainWindow.cpp`, `src/core/collab/ServiceClient.cpp`, `src/core/Project.cpp`, `src/core/collab/Registry.cpp`. Suites: v1101l.
- **live-sync-two-devices** (verified): Live Sync: when two devices changed a shared project within the same few seconds, a new document, a title, a text, an object, a label or a mind map of one of them could go without a word. Every change now says which state it was made from; the host takes it only when nothing newer is in its place, and otherwise both are kept and the writer is asked. Files: `src/core/collab/Service.cpp`, `src/core/collab/ServiceClient.cpp`, `src/core/collab/ServiceProtocol.h`, `src/core/collab/TakeIn.cpp`, `src/core/collab/IndexDiff.cpp`, `src/core/collab/OpApply.cpp`, `src/core/collab/Capture.cpp`, `src/core/collab/Outbox.cpp`, `src/core/collab/ClientSession.cpp`, `src/core/collab/HostSession.cpp`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/MindMapDoc.cpp`. Suites: lsr, v1101l, ls4, ls5.
- **live-sync-two-that-wait** (verified): Live Sync: two devices that met the others again, each with a document open that the other one had renamed, waited for each other without end; the new titles are taken at once now. And when the network falls silent just after a question was answered, what is typed into that document gets its answer in time. Both only in builds of 0.111 that were not released. Files: `src/core/collab/HostSession.cpp`, `src/core/collab/Reconcile.cpp`, `src/core/collab/ClientSession.cpp`. Suites: lsr, v0111r.
- **live-sync-waits-for-an-answer** (verified): Live Sync, two rare cases of a project on several devices: what was typed got no answer when the host's drive was full and an earlier change to the same document was still held up there; and when two devices went on writing in the same document without a pause after they met, the question which version stays came only when one of them paused. Files: `src/core/collab/ClientSettle.cpp`, `src/core/collab/Reconcile.cpp`, `src/core/collab/Reconcile.h`. Suites: lsr, v0111r.
- **live-sync-waits-for-another-document** (verified): Live Sync: when an earlier change to a document is held up together with one to another document, in which another device is writing, the program says at once that the document cannot be edited at the moment, and on which device the writing is. Until this repair, only in builds of 0.111 that were not released, what was typed got no answer for up to a minute. Files: `src/core/collab/ClientSession.h`, `src/core/collab/ClientSession.cpp`, `src/core/collab/ClientSettle.cpp`. Suites: lsr.
- **live-sync-whole-computer-put-back** (verified): Live Sync: when a whole computer was set back (a system image), the program asks once for each document that differs. Until this repair, only in builds of 0.111 that were not released, it sent the same questions again without end, and what was written on a host after that could be replaced without a question. Files: `src/core/collab/Reconcile.h`, `src/core/collab/Reconcile.cpp`, `src/core/collab/Meeting.h`, `src/core/collab/Meeting.cpp`, `src/core/collab/HostSession.h`, `src/core/collab/HostSession.cpp`, `src/core/collab/ClientSettle.cpp`. Suites: v0111r, lsr.
- **many-shared-projects** (verified): Two devices with more than ten shared projects could lock each other out: each project has a connection of its own, only ten new connections a minute are taken from one address, and refused ones counted as well. Connections of paired devices are no longer counted, nor are the refused ones. Files: `src/core/collab/net/TlsLink.cpp`, `src/core/collab/net/TlsLink.h`. Suites: v0111n, ls1, ls8.
- **missing-font-names** (verified): A font that is not on the computer is shown by its own name with "(missing)" in every list of fonts, and the text keeps it; before, the lists showed another font and could give it to the text for good. Fonts and styles whose names hold letters like ä or é keep them when an RTF project is read. Files: `src/ui/FontBox.*`, `src/ui/FormatDialogs.cpp`, `src/ui/FormatEditor.cpp`, `src/ui/MainWindowBars.cpp`, `src/ui/MindMapUi.*`, `src/ui/OptionsDialog*`, `src/ui/PrintDialogs.*`, `src/ui/ProjectSettingsDialog.*`, `src/ui/ScriptDialogs.*`, `src/text/RtfIO.cpp`, `src/text/Script.cpp`, `src/text/DisplayFormat.cpp`. Suites: v0111f.
- **scrivener-format-lost-words** (verified): Projects in Scrivener format: words could be missing in the .scriv after an undo during the automatic save, after a save that failed half way, and when a file of the working copy could not be read for a moment (the .scriv got an empty text). When the .scriv was changed elsewhere while changes made here were not in it yet, these stayed out of it or were lost; now they go into it with the next save, and a text changed in both places is kept as a snapshot. All of these faults are in the versions before 0.111.0 as well. Files: `src/import/ScrivenerFormat.cpp`, `src/import/ScrivenerFormat.h`, `src/core/DocumentStore.cpp`, `src/ui/MainWindowFormat.cpp`. Suites: v064.
- **start-maximized-small-screen** (verified): The program could crash at its start when the window had been maximized and the screen was too small for it, because Qt applied the saved state of the toolbars after they had been put in anew. The saved state is read before the window's size now. Files: `src/ui/MainWindow.cpp`. Suites: v0911.
- **status-toolbar-follows** (verified): The Status toolbar standing upright at the side of a pane shows the status of the chosen document at once. Before, it kept the status of the document chosen before until the mouse moved over it, and a longer name could be cut off. Files: `src/ui/MainWindowProfiles.cpp`. Suites: v0106a, v0910.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **all-ai-models-of-add-ons** (verified): The window with all AI models and the line that counts them now also show the four models of the Translation Helper, with their size, the memory they need, whether they fit the computer and whether they are downloaded, and the models can be downloaded and removed there. The Translation Helper 2.2 names its models through a new optional part of the interface for tools, version 1.8. An older helper goes on working, and the window says that it has to be updated.
- **backups-of-the-leading-device** (verified): The device that hosts a shared project backs it up by itself every hour when something was changed. Beside the newest backups one of each day stays for 30 days (the tooltip of the number says so, and what 0 means), and each device deletes only its own backups, which carry its code in their names (as in "My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX"). A backup leaves 2 GB or a tenth of a drive free, and when it cannot, nothing older is deleted and the writer is warned once.
- **compare-two-versions** (verified): The compare window took two versions of one text with few words in common for two different chapters, and offered to put the document into the Trash. It compares them as one text now, for recovery drafts and for what was changed on two devices.
- **live-sync-drafts-of-everything** (verified): Recovery drafts hold mind maps, snapshots, notes, objects, labels and settings, not texts alone. Take Over puts them into the project, Keep as Copy makes documents of snapshots, and the buttons are on only where they can act.
- **live-sync-everything-sent** (verified): The Live Sync button says "Everything sent" when what was written on this device is on another one, too, so that it can be switched off or taken away. While no other device is there, the program names the one that was active last, with the date and time.
- **live-sync-full-drive** (verified): Live Sync: with a full drive a text counted as saved and was gone when the program ended. It now stays in the window, a note and the Live Sync button say so, saving is tried again every few seconds, and closing the project asks first. Live Sync goes on by itself when there is room again.
- **live-sync-narrow-bar** (verified): The bar that asks about two versions of a document puts its buttons below the text when there is little room beside them, so that it no longer makes the window wider than a narrow screen.
- **live-sync-tab-scrolls** (verified): The Live Sync tab of the inspector scrolls when the pane is low. As the tallest tab it kept the whole inspector higher than needed, and in the upright layout the editor lost that room.
- **live-sync-without-connection** (verified): Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
- **missing-font-names** (verified): A font that is not on the computer is shown by its own name with "(missing)" in every list of fonts, and the text keeps it; before, the lists showed another font and could give it to the text for good. Fonts and styles whose names hold letters like ä or é keep them when an RTF project is read.
- **nas-server** (verified): Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.
- **project-fonts** (verified): Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again.
- **start-maximized-small-screen** (verified): The program could crash at its start when the window had been maximized and the screen was too small for it, because Qt applied the saved state of the toolbars after they had been put in anew. The saved state is read before the window's size now.
- **status-toolbar-follows** (verified): The Status toolbar standing upright at the side of a pane shows the status of the chosen document at once. Before, it kept the status of the document chosen before until the mouse moved over it, and a longer name could be cut off.

### Behavior
- **backups-of-the-leading-device** (verified): The device that hosts a shared project backs it up by itself every hour when something was changed. Beside the newest backups one of each day stays for 30 days (the tooltip of the number says so, and what 0 means), and each device deletes only its own backups, which carry its code in their names (as in "My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX"). A backup leaves 2 GB or a tenth of a drive free, and when it cannot, nothing older is deleted and the writer is warned once.
- **compare-two-versions** (verified): The compare window took two versions of one text with few words in common for two different chapters, and offered to put the document into the Trash. It compares them as one text now, for recovery drafts and for what was changed on two devices.
- **font-list-at-the-end** (verified): The program could crash at its very end when a window was still open, because Qt empties its font list then and tells the font boxes. A window closed while a backup was running no longer stays open until the next key or click (seen without GLib only).
- **full-host-keeps-changes** (verified): When the host of a shared project had no space left, a change of another device was given up after about 20 seconds and became a recovery draft. It now stays on the device and is sent again until there is space. The host also notices a full disk while the content arrives, and after about 15 seconds the other devices go on by themselves until it can save again.
- **live-sync-answered-question** (verified): Live Sync: a question answered while the host did not respond, with the document written in at once, could lose the version just chosen; it stays now. A document clicked into in the very moment the device was connected again could stay without an answer whether it may be written in.
- **live-sync-crash-snapshot** (verified): Live Sync: the program could crash when another device took over the hosting while this one waited for a snapshot. A snapshot in that moment is refused with a sentence that says why. A host that was killed during a snapshot no longer counts the document's text as changed at its next start.
- **live-sync-deleting** (verified): Live Sync: a document that is deleted or put into the Trash while another device writes in it, draws in its mind map, renames it or adds to its folder stays where it was, and a note says so. What is deleted for good goes from the drives of the other devices, too.
- **live-sync-drafts-of-everything** (verified): Recovery drafts hold mind maps, snapshots, notes, objects, labels and settings, not texts alone. Take Over puts them into the project, Keep as Copy makes documents of snapshots, and the buttons are on only where they can act.
- **live-sync-finding-each-other** (verified): Live Sync: a device no longer stays on "being brought up to date" for ever after two devices saved at the same moment, takes connections with a clock that was set back, and finds a new host without a pairing with it and without announcements in the network.
- **live-sync-folder-put-back** (verified): Live Sync: when a backup or a sync program put an older state of a shared project folder back, or the host ended in the middle of a save, or the hosting changed several times while a device was away, newer texts could go on all devices. What the other devices have beyond the state that was put back now comes back from them, and a note says what happened.
- **live-sync-freed-id** (verified): Live Sync: a window of a shared project could stop sending what was written in it to the other devices until it was closed, because the answer to its last change was written with an id read from freed memory. The test scripts let glibc write over freed memory now, so that this kind of fault shows.
- **live-sync-full-drive** (verified): Live Sync: with a full drive a text counted as saved and was gone when the program ended. It now stays in the window, a note and the Live Sync button say so, saving is tried again every few seconds, and closing the project asks first. Live Sync goes on by itself when there is room again.
- **live-sync-hosting-after-a-new-start** (verified): Live Sync: when the connection broke just as the host handed the hosting to another device, and that device was ended before it changed anything, no device hosted the project any more and each one worked by itself; the other device takes the hosting now after its next start. After a new start of the host, a device gets more than 64 open documents back as well.
- **live-sync-large-changes** (verified): Live Sync: a save with hundreds of documents, such as an import or an emptied Trash, goes in parts and arrives; before, it could be refused as a whole or was never sent. A folder with documents that is deleted for good is no longer refused, and of a refused change only the refused part waits for the writer's answer. When much is saved at once, a device no longer copies the whole project again after every second part, and what is deleted meanwhile does not come back.
- **live-sync-later-day** (verified): Live Sync: the first opening of a shared project on a new day changed the host's project file without telling the other devices, and a device that joined then never got its copy. The host tells them now.
- **live-sync-missed-much** (verified): Live Sync: a device that had missed hundreds of changes was cut off while the host told it of them, again and again, because a link closed after 200 messages in one second; an open window could be cut off from its own service the same way and could only be read then. The limit is 5000 now, none within one device, and a device that missed more than 500 changes compares its copy with the host's list of files.
- **live-sync-new-project-shared** (verified): Live Sync: Share This Project and Put on the Server stayed off in a project that was just made (File > New Project, the welcome project), in one imported from Scrivener, and after Save As, until it was closed and opened again; they are on at once now. For a project in Scrivener's format, which cannot be shared, both now stay off also when the program starts with it. Share This Project has both faults in the versions before 0.111.0 as well (read in their code).
- **live-sync-nobody-hosts** (verified): Live Sync: when a device was killed, or lost its power, just while the hosting went over to it or from it, two devices could each go on by themselves for good and never bring their work together again. The device that the signed list names takes the hosting now as soon as it can.
- **live-sync-pair-again** (verified): Live Sync: two devices of which only one had removed the other could not always be paired again: no digits came, and after ten seconds the pairing had failed with a message about the network. It works from either device now, also when the two still share a project. Versions before 0.111.0 have the fault, too.
- **live-sync-silent-connection** (verified): Live Sync: a connection that falls silent without being closed (the other device sleeps, its network is gone, Android has put its program away) was taken for a good one for many minutes. Both ends send a heartbeat every 3 seconds now; after 15 seconds without one (7 while the device waits for a document) the device goes on alone and connects again when the other one is back.
- **live-sync-the-end** (verified): Live Sync: changes that are not sent yet when the sharing ends stay in this device's project, also with a full drive, and those that are left when the computer is switched off go into the emergency copy. A copy that was left can be joined again and works as a new one.
- **live-sync-two-devices** (verified): Live Sync: when two devices changed a shared project within the same few seconds, a new document, a title, a text, an object, a label or a mind map of one of them could go without a word. Every change now says which state it was made from; the host takes it only when nothing newer is in its place, and otherwise both are kept and the writer is asked.
- **live-sync-two-that-wait** (verified): Live Sync: two devices that met the others again, each with a document open that the other one had renamed, waited for each other without end; the new titles are taken at once now. And when the network falls silent just after a question was answered, what is typed into that document gets its answer in time. Both only in builds of 0.111 that were not released.
- **live-sync-waits-for-an-answer** (verified): Live Sync, two rare cases of a project on several devices: what was typed got no answer when the host's drive was full and an earlier change to the same document was still held up there; and when two devices went on writing in the same document without a pause after they met, the question which version stays came only when one of them paused.
- **live-sync-waits-for-another-document** (verified): Live Sync: when an earlier change to a document is held up together with one to another document, in which another device is writing, the program says at once that the document cannot be edited at the moment, and on which device the writing is. Until this repair, only in builds of 0.111 that were not released, what was typed got no answer for up to a minute.
- **live-sync-whole-computer-put-back** (verified): Live Sync: when a whole computer was set back (a system image), the program asks once for each document that differs. Until this repair, only in builds of 0.111 that were not released, it sent the same questions again without end, and what was written on a host after that could be replaced without a question.
- **live-sync-without-connection** (verified): Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
- **many-shared-projects** (verified): Two devices with more than ten shared projects could lock each other out: each project has a connection of its own, only ten new connections a minute are taken from one address, and refused ones counted as well. Connections of paired devices are no longer counted, nor are the refused ones.
- **nas-server** (verified): Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.
- **project-fonts** (verified): Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again.
- **scrivener-format-lost-words** (verified): Projects in Scrivener format: words could be missing in the .scriv after an undo during the automatic save, after a save that failed half way, and when a file of the working copy could not be read for a moment (the .scriv got an empty text). When the .scriv was changed elsewhere while changes made here were not in it yet, these stayed out of it or were lost; now they go into it with the next save, and a text changed in both places is kept as a snapshot. All of these faults are in the versions before 0.111.0 as well.

### File formats
- **backups-of-the-leading-device** (verified): The device that hosts a shared project backs it up by itself every hour when something was changed. Beside the newest backups one of each day stays for 30 days (the tooltip of the number says so, and what 0 means), and each device deletes only its own backups, which carry its code in their names (as in "My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX"). A backup leaves 2 GB or a tenth of a drive free, and when it cannot, nothing older is deleted and the writer is warned once.
- **live-sync-folder-put-back** (verified): Live Sync: when a backup or a sync program put an older state of a shared project folder back, or the host ended in the middle of a save, or the hosting changed several times while a device was away, newer texts could go on all devices. What the other devices have beyond the state that was put back now comes back from them, and a note says what happened.
- **live-sync-whole-computer-put-back** (verified): Live Sync: when a whole computer was set back (a system image), the program asks once for each document that differs. Until this repair, only in builds of 0.111 that were not released, it sent the same questions again without end, and what was written on a host after that could be replaced without a question.
- **live-sync-without-connection** (verified): Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
- **missing-font-names** (verified): A font that is not on the computer is shown by its own name with "(missing)" in every list of fonts, and the text keeps it; before, the lists showed another font and could give it to the text for good. Fonts and styles whose names hold letters like ä or é keep them when an RTF project is read.
- **project-fonts** (verified): Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again.
- **scrivener-format-lost-words** (verified): Projects in Scrivener format: words could be missing in the .scriv after an undo during the automatic save, after a save that failed half way, and when a file of the working copy could not be read for a moment (the .scriv got an empty text). When the .scriv was changed elsewhere while changes made here were not in it yet, these stayed out of it or were lost; now they go into it with the next save, and a text changed in both places is kept as a snapshot. All of these faults are in the versions before 0.111.0 as well.

### Interfaces
- **all-ai-models-of-add-ons** (verified): The window with all AI models and the line that counts them now also show the four models of the Translation Helper, with their size, the memory they need, whether they fit the computer and whether they are downloaded, and the models can be downloaded and removed there. The Translation Helper 2.2 names its models through a new optional part of the interface for tools, version 1.8. An older helper goes on working, and the window says that it has to be updated.
- **nas-server** (verified): Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.

### Protocols
- **live-sync-folder-put-back** (verified): Live Sync: when a backup or a sync program put an older state of a shared project folder back, or the host ended in the middle of a save, or the hosting changed several times while a device was away, newer texts could go on all devices. What the other devices have beyond the state that was put back now comes back from them, and a note says what happened.
- **live-sync-large-changes** (verified): Live Sync: a save with hundreds of documents, such as an import or an emptied Trash, goes in parts and arrives; before, it could be refused as a whole or was never sent. A folder with documents that is deleted for good is no longer refused, and of a refused change only the refused part waits for the writer's answer. When much is saved at once, a device no longer copies the whole project again after every second part, and what is deleted meanwhile does not come back.
- **live-sync-nobody-hosts** (verified): Live Sync: when a device was killed, or lost its power, just while the hosting went over to it or from it, two devices could each go on by themselves for good and never bring their work together again. The device that the signed list names takes the hosting now as soon as it can.
- **live-sync-pair-again** (verified): Live Sync: two devices of which only one had removed the other could not always be paired again: no digits came, and after ten seconds the pairing had failed with a message about the network. It works from either device now, also when the two still share a project. Versions before 0.111.0 have the fault, too.
- **live-sync-silent-connection** (verified): Live Sync: a connection that falls silent without being closed (the other device sleeps, its network is gone, Android has put its program away) was taken for a good one for many minutes. Both ends send a heartbeat every 3 seconds now; after 15 seconds without one (7 while the device waits for a document) the device goes on alone and connects again when the other one is back.
- **live-sync-two-devices** (verified): Live Sync: when two devices changed a shared project within the same few seconds, a new document, a title, a text, an object, a label or a mind map of one of them could go without a word. Every change now says which state it was made from; the host takes it only when nothing newer is in its place, and otherwise both are kept and the writer is asked.
- **live-sync-two-that-wait** (verified): Live Sync: two devices that met the others again, each with a document open that the other one had renamed, waited for each other without end; the new titles are taken at once now. And when the network falls silent just after a question was answered, what is typed into that document gets its answer in time. Both only in builds of 0.111 that were not released.
- **live-sync-without-connection** (verified): Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
- **nas-server** (verified): Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.
- **project-fonts** (verified): Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again.

## 3 Dependencies

None.

## 4 Test cases

- Added: lsr, v0111b, v0111f, v0111i, v0111n, v0111q, v0111r, v1101l
- Changed: addonentry, ls1, ls10, ls3, ls4, ls5, ls6, ls7, ls8, ls9, lsx, secwatch, syncserver, v0100k, v0100u, v0106a, v061, v064, v0903, v0911, v0920, v0930d, v0990b, v1100t
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs.h`, `tests/crashsafe/cs_component2.cpp`, `tests/crashsafe/cs_list.cpp`, `tests/crashsafe/cs_livesync.cpp`, `tests/faultshim.cpp`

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
| ls10 | passed | 187 checks |
| ls2 | passed | 90 checks |
| ls3 | passed | 139 checks |
| ls4 | passed | 290 checks |
| ls5 | passed | 289 checks |
| ls6 | passed | 223 checks |
| ls7 | passed | 230 checks |
| ls8 | passed | 151 checks |
| ls9 | passed | 97 checks |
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
| qb_tests | passed | 392 checks |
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
| v0111n | passed | 142 checks |
| v0111q | passed | 82 checks |
| v0111r | passed | 76 checks |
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
- File without an entry: `NOTICE`
- File without an entry: `THIRD-PARTY.md`
- File without an entry: `addons/translation-proofreading/manifest.json`
- File without an entry: `addons/translation-proofreading/source/CMakeLists.txt`
- File without an entry: `addons/translation-proofreading/source/DEVELOPING.md`
- File without an entry: `addons/translation-proofreading/source/packaging/manifest.json`
- File without an entry: `addons/translation-proofreading/source/third_party/quillbinder/README.md`
- File without an entry: `addons/translation-proofreading/source/third_party/quillbinder/ToolApi.h`
- File without an entry: `addons/translation-proofreading/source/translations/tp_de.qm`
- File without an entry: `addons/translation-proofreading/source/translations/tp_de.ts`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/manual.md`
- File without an entry: `packaging/README.md`
- File without an entry: `src/core/DocumentStore.h`
- File without an entry: `src/core/Objects.cpp`
- File without an entry: `src/core/Objects.h`
- File without an entry: `src/ui/Inspector.cpp`
- File without an entry: `src/ui/MindMapDoc.h`

## 7 Known defects

- Issue #104: Liste aller KI-Modelle (Menü->Allgemein->KI-Modelle) beinhaltet keine Übersetzungs-Modelle
- Issue #102: The "Status" Toolbar updates what is shown only after mouse-hover-over or making it active

## 8 Changes without description

- `CMakeLists.txt` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `NOTICE` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `THIRD-PARTY.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/manifest.json` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/CMakeLists.txt` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/DEVELOPING.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/packaging/manifest.json` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/third_party/quillbinder/README.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/third_party/quillbinder/ToolApi.h` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/translations/tp_de.qm` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `addons/translation-proofreading/source/translations/tp_de.ts` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `docs/i18n/de/manual.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `docs/manual.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `packaging/README.md` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `src/core/DocumentStore.h` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `src/core/Objects.cpp` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `src/core/Objects.h` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `src/ui/Inspector.cpp` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
- `src/ui/MindMapDoc.h` (changed): f4d260e3 Scrivener format: words that did not get into the .scriv, or were lost at a re-read
