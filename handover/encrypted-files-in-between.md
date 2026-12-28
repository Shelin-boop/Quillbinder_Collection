kind: changed
areas: behavior
files: src/core/crypto/Veil.*, src/core/crypto/Vault.*, src/core/Backup.cpp, src/core/Zip.*, src/core/collab/Blobs.*
suites: v0112n, v0990f
state: finished

What an encrypted project needs on a disk for a while (a transfer of Live Sync that is not whole yet, the file an encrypted backup is made of) is encrypted with a key that only the running program knows. Until 0.111 it was plain text in the private folder of the system for that time.
