kind: added
areas: behavior, file-format, ui
files: src/core/Backup.cpp, src/core/Backup.h, src/core/collab/HostBackup.cpp, src/core/collab/HostBackup.h, src/core/collab/Service.cpp, src/core/collab/Service.h, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/ui/OptionsDialog.cpp, src/ui/FirstStartDialog.cpp, src/ui/ProfileDialogs.cpp, translations/quillbinder_de.ts, translations/quillbinder_de.qm
suites: v0111b, v0903, v0920, v0930c, v0990f, ls8, ls9, v0950a, m13
state: finished

The device that hosts a shared project backs it up by itself every hour when something was changed. Beside the newest backups one of each day stays for 30 days (the tooltip of the number says so, and what 0 means), and each device deletes only its own backups, which carry its code in their names (as in "My Novel #K7T2M bak 2026-12-26 15-40-00 @R4PX"). A backup leaves 2 GB or a tenth of a drive free, and when it cannot, nothing older is deleted and the writer is warned once.
