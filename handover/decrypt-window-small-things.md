kind: fixed
areas: ui
files: src/core/Backup.cpp, src/core/Backup.h, src/ui/DecryptCopyDialog.cpp, src/ui/EncryptionGuide.cpp, src/ui/EncryptionGuide.h, src/ui/MainWindow.cpp, src/ui/MainWindowExtras.cpp
suites: v0113d, v0113u
state: finished

Open the Copy, at the end of Decrypt a Project..., closes the page Help > Encryption of Projects, which lay over the opened project. The windows that ask for a backup file begin in the writer's documents while the folder for backups is not there yet, as on a new device.
