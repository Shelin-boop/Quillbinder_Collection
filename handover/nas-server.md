kind: added
areas: ui, behavior, interface, protocol
files: nas-server/, .github/workflows/release.yml, tools/download-page.py, tools/release-notes.py, src/core/collab/PutOnServer.*, src/core/collab/Service.*, src/core/collab/StatusModel.h, src/core/collab/net/DeviceIdentity.h, src/core/collab/net/Pairing.*, src/core/collab/net/PeerStore.*, src/ui/PutOnServerDialog.*, src/ui/LiveSyncControl.h, src/ui/LiveSyncServiceControl.*, src/ui/LiveSyncUi.*
suites: v0111n, ls1, ls5, ls6, ls7, m13
state: finished

Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups, and is set up on a page in the browser; a release makes its image as a file, tries it, and lists it with the two compose texts on the download page. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over. The server keeps the last 25 backups of each project unless another number is set, as the program does.
