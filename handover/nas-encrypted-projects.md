kind: added
areas: ui, behavior, file-format, interface, protocol
files: nas-server/, src/core/collab/ServerKeys.*, src/core/collab/ServerLocks.*, src/core/collab/ServiceVault.cpp, src/core/collab/Reseal.*, src/core/collab/PutOnServer.*, src/core/collab/HostSession.*, src/core/collab/Service.*, src/core/collab/net/PeerStore.*, src/core/crypto/ProjectCrypto.*, src/core/crypto/OpenPgp.*, src/ui/LiveSync*, src/ui/PutOnServerDialog.*, src/ui/EncryptionPage.cpp
suites: v0112n, v0112t, v0111n, ls3, v0990f
state: finished

Quillbinder Server hosts encrypted projects too: it can read them only while its locks are open, and the writer chooses the locks on the server's page (the own devices, a key file on another device of the home network, a token, or any of them together). Put on the Server encrypts the project for the server's key first, and an Emergency Opening on one of the writer's devices helps when a lock is lost. A device with 0.111 is told to update before it can use such a project.
