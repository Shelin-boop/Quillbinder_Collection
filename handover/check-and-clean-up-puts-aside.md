kind: added
areas: ui, behavior, file-format
files: src/core/ProjectCleanup.h, src/core/ProjectCleanup.cpp, src/core/OldPassages.h, src/core/OldPassages.cpp, src/core/ProjectCheck.h, src/core/ProjectCheck.cpp, src/core/BackupFonts.cpp, src/core/Snapshots.h, src/core/Snapshots.cpp, src/core/collab/Gate.h, src/core/collab/ServiceClient.h, src/core/collab/ServiceClient.cpp, src/ui/ProjectCheckDialog.h, src/ui/ProjectCheckDialog.cpp, src/ui/ProjectCheckDialogClean.cpp, src/ui/ProjectCheckParts.h, src/ui/MainWindow.h, src/ui/MainWindow.cpp, src/ui/MainWindowExtras.cpp
suites: v0114c, v0114b, ls3
state: finished

The window of Project > Check and Clean Up has a second part now that puts old copies, unused files, and backups aside, after every sentence that stands only in them was written into the project's collection of old passages and read again; one missing sentence brings everything back. The way back works for 30 days, also when the project was encrypted, decrypted, or given other keys since; what belongs to all devices of a project that was shared since stays aside while it is shared. On a tablet its buttons stand in two rows, and a tap on the date of a backup sets its tick.
