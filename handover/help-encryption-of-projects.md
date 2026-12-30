kind: added
areas: ui, behavior, interface
files: src/core/DecryptCopy.cpp, src/core/DecryptCopy.h, src/ui/DecryptCopyDialog.cpp, src/ui/DecryptCopyDialog.h, src/ui/EncryptionGuide.cpp, src/ui/EncryptionGuide.h, src/ui/MainWindow.h, src/ui/MainWindowBars.cpp, src/ui/MainWindowExtras.cpp, src/ui/RecoverySheet.cpp, src/ui/RecoverySheet.h, src/core/OldVersion.cpp, src/core/OldVersion.h, src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, docs/encryption-guide.md, docs/i18n/de/encryption-guide.md, docs/manual.md, docs/i18n/de/manual.md, resources/resources.qrc, translations/quillbinder_de.ts, translations/quillbinder_de.qm
suites: v0113d, v0113k, v0113u, v0112g, v0940b, m13, ls3
state: finished

Help > Encryption of Projects, below the guide to the NAS server, explains encryption on one page and has the button Decrypt a Project..., which makes a readable copy of an encrypted project or backup at a place the writer chooses. The writer chooses only the folder or the backup, and the device's own key, the six words of the recovery sheet, or the key file with its passphrase open it. The page and the README in every encrypted backup have the commands that decrypt a whole project with GnuPG alone, on Windows and on Linux; on a tablet the copy goes into the shared folder of the projects unless another place is chosen.
