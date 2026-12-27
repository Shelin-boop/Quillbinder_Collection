kind: added
areas: ui, behavior, file-format, interface, protocol
files: src/core/collab/ServerKeys.*, src/core/collab/ServerLocks.*, src/core/collab/ServiceVault.cpp, src/core/collab/Reseal.*, src/core/collab/PutOnServer.*, src/core/collab/HostSession.*, src/core/collab/Service.*, src/core/collab/net/PeerStore.*, src/core/crypto/ProjectCrypto.*, src/core/crypto/OpenPgp.*, src/ui/LiveSync*, src/ui/PutOnServerDialog.*, src/ui/EncryptionPage.cpp
suites: v0112n, ls3, v0990f
state: finished

Put on the Server works with an encrypted project too, when the Quillbinder Server on the NAS (a program of the Linux version) has locks for such projects and they are open: the app encrypts the project for the server's key first. This device opens the server's lock by itself in the home network, asks the writer from elsewhere, and always asks before an Emergency Opening. A device with 0.111 is told to update before it can use such a project.
