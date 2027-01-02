# Quillbinder 0.116.0 beta (Linux)

| | |
|---|---|
| Version | 0.116.0 beta |
| Release | tested |
| Tag | v0.116.0-beta |
| Source commit | 84a3c336e3be213ac28c0a4e507d825353d8cc3d, 2027-01-01 23:15 UTC |
| Previous release | v0.115.0-beta, 195d41343be0c2a52e5eba2cf36105dff391666c |
| Commits | 3 |

## 1 Functionality

### Added
- **plot-grid** (verified): Project > Plot Grid has a column for each plot line, a row for each scene, and a short note in each cell; a line that is dropped for long is marked until it comes back. New files in tooldata/plot-grid. Files: `src/core/StoryBoard.cpp`, `src/core/StoryBoard.h`, `src/ui/StoryWindow.cpp`, `src/ui/StoryWindow.h`, `src/ui/StoryPages.cpp`, `src/ui/StoryPages.h`, `src/ui/StoryTables.cpp`, `src/ui/StoryTables.h`, `src/ui/StoryDialogs.cpp`, `src/ui/StoryDialogs.h`, `src/ui/StoryPlotPage.cpp`, `src/core/BinderModel.cpp`, `src/ui/MainWindowBars.cpp`. Suites: v0116g, m13.
- **revision-pass** (verified): Project > Revision Pass shows the book as finished pages on which the writer marks passages with pen, mouse, or finger; every mark becomes an item on a to-do list beside the pages and in the inspector (Project > Revision To-Do List), from which the editor shows the passage. A mark stays at its passage when the text changes, and never changes the text. The marks are files of the project (tooldata/revision/), which older versions carry along and leave alone. Files: `src/compile/PageBook.h`, `src/compile/PdfExporter.cpp`, `src/compile/Compiler.cpp`, `src/compile/Compiler.h`, `src/core/RevisionMarks.cpp`, `src/core/RevisionMarks.h`, `src/core/DocumentStore.cpp`, `src/core/DocumentStore.h`, `src/core/Project.cpp`, `src/core/Project.h`, `src/ui/RevisionPages.cpp`, `src/ui/RevisionPages.h`, `src/ui/RevisionWindow.cpp`, `src/ui/RevisionWindow.h`, `src/ui/RevisionList.cpp`, `src/ui/RevisionList.h`, `src/ui/MainWindowRevision.cpp`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/TextEditor.cpp`, `src/ui/TextEditor.h`. Suites: v0116r, v062, v0641, m14, v0112r, v0112h, m13, sticky.
- **story-tables-on-all-devices** (verified): The three tables of the story travel with Live Sync, Save As, and Save a Copy. Notes written on two devices at the same time, or while the devices were apart, are joined; a question comes only when two devices named the same plot line or dated the same scene differently, and then both versions are kept. In the folder of a sync program such as OneDrive, a file that another computer changed is joined and never written over. Files: `src/core/StoryBoard.cpp`, `src/core/StoryBoard.h`, `src/core/Project.h`, `src/core/collab/Reconcile.cpp`, `src/core/collab/Questions.cpp`, `src/core/collab/TakeIn.cpp`, `src/core/collab/TakeIn.h`, `src/ui/MainWindowLiveSync.cpp`, `src/ui/MainWindowFormat.cpp`, `src/ui/ProjectQuestions.cpp`. Suites: v0116w, v0116g, v0116t, v0111r, ls5, ls9, lsx, saveas.
- **story-timeline** (verified): Project > Story Timeline shows the scenes in the order in which they happen, with counted days, real dates, or a calendar of the story, and marks looks back, gaps, and anybody who is in two places at the same time. New files in tooldata/story-timeline. Files: `src/core/StoryBoard.cpp`, `src/core/StoryBoard.h`, `src/ui/StoryWindow.cpp`, `src/ui/StoryWindow.h`, `src/ui/StoryPages.cpp`, `src/ui/StoryPages.h`, `src/ui/StoryTables.cpp`, `src/ui/StoryTables.h`, `src/ui/StoryDialogs.cpp`, `src/ui/StoryDialogs.h`, `src/core/StoryCalendar.cpp`, `src/core/StoryCalendar.h`, `src/ui/StoryTimePage.cpp`, `src/ui/MainWindowBars.cpp`. Suites: v0116t, m13.
- **the-world-of-a-series** (verified): The books of a series share their characters, places, and things: a sheet changed in one book is taken over by the others, and each book adds what is different in it. Every book keeps complete sheets of its own in its project folder (new files in tooldata/series), writes only into itself, and keeps both texts when two books changed the same field. Files: `src/core/Series.cpp`, `src/core/Series.h`, `src/core/SeriesPlaces.cpp`, `src/core/SeriesPlaces.h`, `src/core/Objects.cpp`, `src/core/Objects.h`, `src/core/Project.cpp`, `src/core/ProjectCheck.cpp`, `src/core/ProjectTemplates.cpp`, `src/core/collab/Reconcile.cpp`, `src/core/collab/TakeIn.cpp`, `src/ui/SeriesUi.cpp`, `src/ui/SeriesUi.h`, `src/ui/ObjectsUi.cpp`, `src/ui/ObjectsUi.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowExtras.cpp`, `src/ui/ManualWindow.cpp`. Suites: v0116s, v0111r, v020, v0115b, m13.
- **who-appears-where** (verified): Project > Who Appears Where shows every scene with the characters and places that its text names, found by the program, and marks who is missing for long. What it found can be corrected, and no word of the text is changed. New files in tooldata/who-appears. Files: `src/core/StoryBoard.cpp`, `src/core/StoryBoard.h`, `src/ui/StoryWindow.cpp`, `src/ui/StoryWindow.h`, `src/ui/StoryPages.cpp`, `src/ui/StoryPages.h`, `src/ui/StoryTables.cpp`, `src/ui/StoryTables.h`, `src/ui/StoryDialogs.cpp`, `src/ui/StoryDialogs.h`, `src/core/NameFinder.cpp`, `src/core/NameFinder.h`, `src/ui/StoryAppearsPage.cpp`, `src/ui/FlowLayout.h`, `src/ui/ObjectsUi.cpp`, `src/ui/ObjectsUi.h`, `src/ui/MainWindow.cpp`, `src/ui/MainWindow.h`, `src/ui/MainWindowBars.cpp`, `src/ui/MainWindowTools.cpp`, `src/ui/ManualWindow.cpp`. Suites: v0116w, v020, v0115b, m13, v0940d.

### Changed
- **example-project-with-every-function** (verified): The welcome project has a page for every function (41 instead of 22) and a small story of eight scenes to try them on. The story comes with characters, plot lines, dates, earlier versions and marks of a revision pass, and its texts name the NAS as the main server of a project put on it. An outline of a project can hold these things, too. Files: `resources/welcome/`, `src/core/OutlineProject.cpp`, `src/core/OutlineProject.h`, `docs/manual.md`. Suites: v0116e, v040, v0950g, welcdark, v0106a.
- **file-names** (verified): The files of a release are named Quillbinder, the version, the system and, for a server, what it is, on every system, without the word of the release. The address in the update file leads to the new names, and its name for the Windows setup program stays the one that earlier versions accept, so that they find the update. Files: `tools/file_names.py`, `tools/update-feed.py`, `tools/download-page.py`, `tools/release-notes.py`, `tools/release-handover.py`, `tools/sync-server-archive.sh`, `tools/get-wan-lib.sh`, `packaging/linux/build-full-appimage.sh`, `translation-server/packaging/build-appimage.sh`, `nas-server/packaging/build-image.sh`, `nas-server/packaging/check-image.sh`, `nas-server/packaging/publish-image.sh`, `packaging/server/README.md`. Suites: v0116u, verlines, syncserver, v060, v0920, v0930e, v0940b, v1100t.
- **nas-is-the-main-server** (verified): A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off. Files: `src/core/collab/Authority.cpp`, `src/core/collab/Authority.h`, `src/core/collab/Election.cpp`, `src/core/collab/Handover.cpp`, `src/core/collab/Handover.h`, `src/core/collab/Service.cpp`, `src/core/collab/Service.h`, `src/ui/LiveSyncControl.h`, `src/ui/LiveSyncDialogs.cpp`, `src/ui/LiveSyncServiceControl.cpp`, `src/ui/LiveSyncServiceControl.h`, `nas-server/src/NasServer.cpp`. Suites: ls6, v0116h, v0115h.

### Fixed
- **color-buttons-again** (verified): The colors of the two color buttons close with the next click also when the first one came right after the mouse, and colors that were opened with a pen stay open when the pen is lifted beside the button. Files: `src/ui/ColorPickButton.*`. Suites: v0115b.
- **join-window-names-the-fault** (verified): Join a Project says what is wrong with a copy that cannot be opened, also when that copy is the first line of the list and the list had the focus before. Files: `src/ui/LiveSyncDialogs.cpp`. Suites: v0115j.
- **long-status-stamp-inside-its-card** (verified): On the corkboard, the slanted stamp with the status of a scene keeps inside its card. A long status, such as the German "Überarbeiteter Entwurf", was cut off at both ends. Files: `src/ui/Corkboard.cpp`. Suites: v0116e.
- **name-in-release-text** (verified): The release text on GitHub and the lines of what is new in the window of the check for updates showed a placeholder in place of the name of the program. Files: `tools/release-notes.py`, `tools/update-feed.py`. Suites: verlines.
- **old-votes-no-longer-keep-the-hosting** (verified): A device that had tried in vain to be made the host, while the server and the other devices were away, and that hosted the project later, never gave it back to the server: neither after a minute nor when the program was closed. Its old votes no longer stand in the way, also in a project that is in that state already. A device that is alone no longer begins a vote every 15 seconds. Files: `src/core/collab/Election.cpp`, `src/core/collab/Election.h`, `src/core/collab/Handover.cpp`, `src/core/collab/Authority.cpp`, `src/core/collab/Authority.h`. Suites: ls6, v0115h.
- **printed-headers-at-600-dpi** (verified): Headers, footers and the table of contents of a compiled book were printed at half their size on printers with 600 dots per inch. The text, the footnotes and PDF files were right. Files: `src/compile/PdfExporter.cpp`. Suites: v0116r.
- **revision-pass-fingers-memory-notes** (verified): The revision pass: two fingers take an enlarged page along as far as they go, not twice as far. The pages kept as pictures take at most 144 MB at every zoom (before: up to 500 MB, four times that on a dense screen). A note at a mark is saved 1.2 seconds after the last letter, not only when its field is left. Files: `src/ui/RevisionPages.cpp`, `src/ui/RevisionPages.h`, `src/ui/RevisionWindow.cpp`, `src/ui/RevisionWindow.h`. Suites: v0116r.
- **revision-pass-narrow-window** (verified): The revision pass in a narrow window: buttons whose words have no room show only their picture, so that no word is cut off (seen in German, on a system with wide letters). In the window of a series, the two check boxes are as high as the buttons, so that a finger hits them. Files: `src/ui/RevisionWindow.cpp`, `src/ui/RevisionWindow.h`, `src/ui/SeriesUi.cpp`. Suites: v0116r, v0116s.
- **server-asks-the-next-device** (verified): When the server is stopped, it hands each project to the next device that answers. Before, it asked only the first one in the order, so a PC that was asleep or had just been switched off kept the tablet from becoming the host. Files: `nas-server/src/NasServer.cpp`, `nas-server/src/NasServer.h`. Suites: v0116h, v0112n.
- **server-page-says-host-is-away** (verified): The server's page said that a device hosts a project and that the copy is up to date, although that device was switched off. It says now that the device cannot be reached, and that the copy is as it was the last time. Files: `nas-server/src/SetupPage.cpp`, `src/core/collab/Service.h`. Suites: v0115h.

### Removed
None.

## 2 UI, behavior, file formats, interfaces, protocols

### UI
- **color-buttons-again** (verified): The colors of the two color buttons close with the next click also when the first one came right after the mouse, and colors that were opened with a pen stay open when the pen is lifted beside the button.
- **example-project-with-every-function** (verified): The welcome project has a page for every function (41 instead of 22) and a small story of eight scenes to try them on. The story comes with characters, plot lines, dates, earlier versions and marks of a revision pass, and its texts name the NAS as the main server of a project put on it. An outline of a project can hold these things, too.
- **join-window-names-the-fault** (verified): Join a Project says what is wrong with a copy that cannot be opened, also when that copy is the first line of the list and the list had the focus before.
- **name-in-release-text** (verified): The release text on GitHub and the lines of what is new in the window of the check for updates showed a placeholder in place of the name of the program.
- **nas-is-the-main-server** (verified): A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off.
- **plot-grid** (verified): Project > Plot Grid has a column for each plot line, a row for each scene, and a short note in each cell; a line that is dropped for long is marked until it comes back. New files in tooldata/plot-grid.
- **revision-pass-narrow-window** (verified): The revision pass in a narrow window: buttons whose words have no room show only their picture, so that no word is cut off (seen in German, on a system with wide letters). In the window of a series, the two check boxes are as high as the buttons, so that a finger hits them.
- **revision-pass** (verified): Project > Revision Pass shows the book as finished pages on which the writer marks passages with pen, mouse, or finger; every mark becomes an item on a to-do list beside the pages and in the inspector (Project > Revision To-Do List), from which the editor shows the passage. A mark stays at its passage when the text changes, and never changes the text. The marks are files of the project (tooldata/revision/), which older versions carry along and leave alone.
- **server-page-says-host-is-away** (verified): The server's page said that a device hosts a project and that the copy is up to date, although that device was switched off. It says now that the device cannot be reached, and that the copy is as it was the last time.
- **story-timeline** (verified): Project > Story Timeline shows the scenes in the order in which they happen, with counted days, real dates, or a calendar of the story, and marks looks back, gaps, and anybody who is in two places at the same time. New files in tooldata/story-timeline.
- **the-world-of-a-series** (verified): The books of a series share their characters, places, and things: a sheet changed in one book is taken over by the others, and each book adds what is different in it. Every book keeps complete sheets of its own in its project folder (new files in tooldata/series), writes only into itself, and keeps both texts when two books changed the same field.
- **who-appears-where** (verified): Project > Who Appears Where shows every scene with the characters and places that its text names, found by the program, and marks who is missing for long. What it found can be corrected, and no word of the text is changed. New files in tooldata/who-appears.

### Behavior
- **long-status-stamp-inside-its-card** (verified): On the corkboard, the slanted stamp with the status of a scene keeps inside its card. A long status, such as the German "Überarbeiteter Entwurf", was cut off at both ends.
- **nas-is-the-main-server** (verified): A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off.
- **old-votes-no-longer-keep-the-hosting** (verified): A device that had tried in vain to be made the host, while the server and the other devices were away, and that hosted the project later, never gave it back to the server: neither after a minute nor when the program was closed. Its old votes no longer stand in the way, also in a project that is in that state already. A device that is alone no longer begins a vote every 15 seconds.
- **plot-grid** (verified): Project > Plot Grid has a column for each plot line, a row for each scene, and a short note in each cell; a line that is dropped for long is marked until it comes back. New files in tooldata/plot-grid.
- **printed-headers-at-600-dpi** (verified): Headers, footers and the table of contents of a compiled book were printed at half their size on printers with 600 dots per inch. The text, the footnotes and PDF files were right.
- **revision-pass-fingers-memory-notes** (verified): The revision pass: two fingers take an enlarged page along as far as they go, not twice as far. The pages kept as pictures take at most 144 MB at every zoom (before: up to 500 MB, four times that on a dense screen). A note at a mark is saved 1.2 seconds after the last letter, not only when its field is left.
- **server-asks-the-next-device** (verified): When the server is stopped, it hands each project to the next device that answers. Before, it asked only the first one in the order, so a PC that was asleep or had just been switched off kept the tablet from becoming the host.
- **story-tables-on-all-devices** (verified): The three tables of the story travel with Live Sync, Save As, and Save a Copy. Notes written on two devices at the same time, or while the devices were apart, are joined; a question comes only when two devices named the same plot line or dated the same scene differently, and then both versions are kept. In the folder of a sync program such as OneDrive, a file that another computer changed is joined and never written over.
- **story-timeline** (verified): Project > Story Timeline shows the scenes in the order in which they happen, with counted days, real dates, or a calendar of the story, and marks looks back, gaps, and anybody who is in two places at the same time. New files in tooldata/story-timeline.
- **the-world-of-a-series** (verified): The books of a series share their characters, places, and things: a sheet changed in one book is taken over by the others, and each book adds what is different in it. Every book keeps complete sheets of its own in its project folder (new files in tooldata/series), writes only into itself, and keeps both texts when two books changed the same field.
- **who-appears-where** (verified): Project > Who Appears Where shows every scene with the characters and places that its text names, found by the program, and marks who is missing for long. What it found can be corrected, and no word of the text is changed. New files in tooldata/who-appears.

### File formats
- **nas-is-the-main-server** (verified): A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off.
- **plot-grid** (verified): Project > Plot Grid has a column for each plot line, a row for each scene, and a short note in each cell; a line that is dropped for long is marked until it comes back. New files in tooldata/plot-grid.
- **revision-pass** (verified): Project > Revision Pass shows the book as finished pages on which the writer marks passages with pen, mouse, or finger; every mark becomes an item on a to-do list beside the pages and in the inspector (Project > Revision To-Do List), from which the editor shows the passage. A mark stays at its passage when the text changes, and never changes the text. The marks are files of the project (tooldata/revision/), which older versions carry along and leave alone.
- **story-timeline** (verified): Project > Story Timeline shows the scenes in the order in which they happen, with counted days, real dates, or a calendar of the story, and marks looks back, gaps, and anybody who is in two places at the same time. New files in tooldata/story-timeline.
- **the-world-of-a-series** (verified): The books of a series share their characters, places, and things: a sheet changed in one book is taken over by the others, and each book adds what is different in it. Every book keeps complete sheets of its own in its project folder (new files in tooldata/series), writes only into itself, and keeps both texts when two books changed the same field.
- **who-appears-where** (verified): Project > Who Appears Where shows every scene with the characters and places that its text names, found by the program, and marks who is missing for long. What it found can be corrected, and no word of the text is changed. New files in tooldata/who-appears.

### Interfaces
- **file-names** (verified): The files of a release are named Quillbinder, the version, the system and, for a server, what it is, on every system, without the word of the release. The address in the update file leads to the new names, and its name for the Windows setup program stays the one that earlier versions accept, so that they find the update.

### Protocols
- **nas-is-the-main-server** (verified): A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off.
- **old-votes-no-longer-keep-the-hosting** (verified): A device that had tried in vain to be made the host, while the server and the other devices were away, and that hosted the project later, never gave it back to the server: neither after a minute nor when the program was closed. Its old votes no longer stand in the way, also in a project that is in that state already. A device that is alone no longer begins a vote every 15 seconds.
- **story-tables-on-all-devices** (verified): The three tables of the story travel with Live Sync, Save As, and Save a Copy. Notes written on two devices at the same time, or while the devices were apart, are joined; a question comes only when two devices named the same plot line or dated the same scene differently, and then both versions are kept. In the folder of a sync program such as OneDrive, a file that another computer changed is joined and never written over.

## 3 Dependencies

None.

## 4 Test cases

- Added: v0116e, v0116g, v0116h, v0116r, v0116s, v0116t, v0116u, v0116w
- Changed: ls3, ls6, syncserver, v0106a, v0111r, v0112n, v0115b, v0115h, v0115j, v040, v060, v0930e, v0940b, v0940d, v1100t, verlines
- Removed: none
- Other test files changed: `tests/CMakeLists.txt`, `tests/check-counts.txt`, `tests/crashsafe/cs_sys_writing.cpp`, `tests/keys_fixture.h`, `tests/nas_locks_fixture.h`, `tests/test-only-files.txt`, `tests/v0116_story.h`, `tests/v0116_two.h`, `tests/v0116s_away.h`, `tests/v0116s_clicks.h`, `tests/v0116s_files.h`, `tests/v0116s_shared.h`, `tests/v0116s_window.h`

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
| ls6 | passed | 300 checks |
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
| v0111r | passed | 97 checks |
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
| v0114f | passed | 215 checks |
| v0114l | passed | 69 checks |
| v0114o | passed | 47 checks |
| v0114r | passed | 82 checks |
| v0114s | passed | 65 checks |
| v0115a | passed | 52 checks |
| v0115b | passed | 49 checks |
| v0115h | passed | 99 checks |
| v0115j | passed | 79 checks |
| v0115k | passed | 28 checks |
| v0115n | passed | 117 checks |
| v0115t | passed | 15 checks |
| v0116e | passed | 52 checks |
| v0116g | passed | 105 checks |
| v0116h | passed | 110 checks |
| v0116r | passed | 561 checks |
| v0116s | passed | 277 checks |
| v0116t | passed | 117 checks |
| v0116u | passed | 30 checks |
| v0116w | passed | 205 checks |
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
| v1100z | passed | 49 checks |
| v1101l | passed | 203 checks |
| verlines | passed | 23 checks |
| w2 | passed | 21 checks |
| w3 | passed | 10 checks |
| w4c | passed | 5 checks |
| wan1 | passed | 32 checks |
| wan2 | passed | 60 checks |
| wan3 | passed | 83 checks |
| welcdark | passed | 6 checks |

## 6 Coverage gaps

- File without an entry: `CMakeLists.txt`
- File without an entry: `docs/i18n/de/manual.md`
- File without an entry: `docs/i18n/de/nas-guide.md`
- File without an entry: `docs/i18n/de/quick-start.md`
- File without an entry: `docs/nas-guide.md`
- File without an entry: `docs/quick-start.md`
- File without an entry: `nas-server/compose-de.yaml`
- File without an entry: `nas-server/compose.yaml`
- File without an entry: `packaging/README.md`
- File without an entry: `packaging/linux/e2e-appimage.sh`
- File without an entry: `resources/icons/README-revision-icons.md`
- File without an entry: `resources/icons/qbicons-dark/actions/16/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons-dark/actions/16/qb-revision.svg`
- File without an entry: `resources/icons/qbicons-dark/actions/22/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons-dark/actions/22/qb-revision.svg`
- File without an entry: `resources/icons/qbicons-dark/actions/32/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons-dark/actions/32/qb-revision.svg`
- File without an entry: `resources/icons/qbicons/actions/16/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons/actions/16/qb-revision.svg`
- File without an entry: `resources/icons/qbicons/actions/22/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons/actions/22/qb-revision.svg`
- File without an entry: `resources/icons/qbicons/actions/32/qb-revision-list.svg`
- File without an entry: `resources/icons/qbicons/actions/32/qb-revision.svg`
- File without an entry: `resources/resources.qrc`
- File without an entry: `translations/quillbinder_de.qm`
- File without an entry: `translations/quillbinder_de.ts`

## 7 Known defects

None.

## 8 Changes without description

- `CMakeLists.txt` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `docs/i18n/de/manual.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `docs/i18n/de/nas-guide.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `docs/i18n/de/quick-start.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `docs/nas-guide.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `docs/quick-start.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `nas-server/compose-de.yaml` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `nas-server/compose.yaml` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `packaging/README.md` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `packaging/linux/e2e-appimage.sh` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/README-revision-icons.md` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/16/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/16/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/22/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/22/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/32/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons-dark/actions/32/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/16/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/16/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/22/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/22/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/32/qb-revision-list.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/icons/qbicons/actions/32/qb-revision.svg` (added): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `resources/resources.qrc` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `translations/quillbinder_de.qm` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
- `translations/quillbinder_de.ts` (changed): 7c81f2ea System test, S-W01: the mouse goes to the menu bar before each Undo and Redo, as a hand does [skip ci]
