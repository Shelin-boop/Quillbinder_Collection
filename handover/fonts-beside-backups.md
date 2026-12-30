kind: changed
areas: file-format, behavior
files: src/core/BackupFonts.cpp, src/core/BackupFonts.h, src/core/Backup.cpp, src/core/Backup.h, src/core/Zip.cpp, src/core/Zip.h, src/core/DecryptCopy.cpp, src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, src/ui/MainWindow.cpp
suites: v0114b, v0111f, v0111b, v0113d
state: finished

The fonts of a project lie once in the backup folder, in the folder Quillbinder fonts with the project's ID, and no longer in every backup. Restore From Backup and Decrypt a Project put them back; Back Up To and a backup that waits have them inside. Version 0.113 opens such a backup with every text and without the fonts.
