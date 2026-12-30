kind: added
areas: ui, behavior, file-format, protocol
files: src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, src/core/crypto/ProjectCrypto.cpp, src/core/crypto/OpenPgp.cpp, src/core/crypto/Vault.cpp, src/core/Backup.cpp, src/core/Zip.cpp, src/ui/RecoverySheet.cpp, src/ui/EncryptionPage.cpp, src/ui/ProjectCryptoUi.cpp, src/ui/ProjectAccess.cpp, src/ui/SecretPlace.cpp
suites: v0113k, v0113u, v0990f
state: finished

Every encrypted project has a key and a recovery sheet with six words of its own; the locked key lies in the project and in every backup. File > Options > Encryption lists the sheets, tests the words, and makes new ones. The key wizard and the everyday passphrase are gone from the program; keys from before stay for old projects and backups.
