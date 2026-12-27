kind: added
areas: ui, behavior, file-format, protocol
files: src/core/FontFile.*, src/core/FontUse.*, src/core/collab/, src/text/ProjectFontFiles.*, src/text/FontFaces.*, src/ui/ProjectFonts.*, src/ui/ProjectFontsDialog.*, src/ui/LiveSyncTab.*, src/ui/LiveSyncUi.*, src/ui/MainWindowLiveSync.cpp
suites: v0111f, ls1, ls2, ls3, ls4, ls5, ls8
state: finished

Live Sync sends the fonts that a shared project uses to its other devices, after one question for each project that names the fonts and says that the writer is responsible for their licenses. The fonts lie in the project's folder "fonts", are known to Quillbinder only and are never installed in the system. The menu of the Live Sync button has the list Fonts of This Project, where a font can be removed again.
