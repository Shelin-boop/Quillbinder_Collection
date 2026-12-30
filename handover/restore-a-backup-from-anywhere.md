kind: added
areas: ui, behavior
files: src/ui/MainWindow.cpp, src/ui/StartDialog.cpp, src/ui/RecoverySheet.cpp, src/core/crypto/ProjectKeys.cpp, src/core/Backup.cpp
suites: v0113u, v0930, v0930c, v0700, m13
state: finished

File > Back Up > Restore From Backup... takes a backup from anywhere now (Another Backup File...), also when no project is open: a device that has nothing but the backup and the recovery sheet could not choose the file before. The project goes beside the open one, or into the folder for new projects.
