kind: added
areas: ui, behavior, interface, protocol
files: nas-server/, .github/workflows/release.yml, tools/download-page.py, tools/release-notes.py, src/core/collab/PutOnServer.*, src/core/collab/Service.*, src/core/collab/StatusModel.h, src/core/collab/net/DeviceIdentity.h, src/core/collab/net/Pairing.*, src/core/collab/net/PeerStore.*, src/ui/PutOnServerDialog.*, src/ui/LiveSyncControl.h, src/ui/LiveSyncServiceControl.*, src/ui/LiveSyncUi.*
suites: v0111n, ls1, ls5, ls6, ls7, m13, syncserver
state: finished

Quillbinder Server is a new small program for a Docker container on a NAS (x86-64): it hosts the projects that are put on it, makes their backups (the last 25 unless another number is set, as in the program), and is set up on a page in the browser; a release makes its image, tries it, lists it as a file with the two compose texts on the download page, and puts it into GitHub's container registry, from where a NAS fetches it by itself. The menu of the Live Sync button has the new command Put on the Server..., which is on when a server is paired with this device. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.
