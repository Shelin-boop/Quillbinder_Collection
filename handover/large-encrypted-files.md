kind: fixed
areas: behavior
files: src/core/Backup.cpp, src/core/SaveBatch.*, src/core/collab/Reseal.cpp, src/core/collab/HostSession.*, src/core/collab/Blobs.cpp, src/core/crypto/OpenPgp.*, src/core/crypto/ProjectCrypto.*, src/core/crypto/Vault.*, src/core/crypto/Veil.cpp
suites: v0112n, v0111b, v0990f, ls3
state: finished

While a very large encrypted file or backup is decrypted, the window goes on saving (it could stand still for seconds). A project that is encrypted for a server's key passes over a file that another program wrote meanwhile, and leaves a damaged file as it is and names it.
