kind: added
areas: ui, behavior, protocol
files: src/core/collab/PutOnServer.*, src/core/collab/Service.*, src/core/collab/StatusModel.h, src/core/collab/net/DeviceIdentity.h, src/core/collab/net/Pairing.*, src/core/collab/net/PeerStore.*, src/ui/PutOnServerDialog.*, src/ui/LiveSyncControl.h, src/ui/LiveSyncServiceControl.*, src/ui/LiveSyncUi.*
suites: ls1, ls5, ls6, ls7, m13
state: finished

The menu of the Live Sync button has the new command Put on the Server..., which gives a shared project to a Quillbinder Server (a program of the Linux version for a Docker container on a NAS) that is paired with this device; the server then hosts the project and makes its backups. The pairing and the presence messages of Live Sync tell in new fields that a device is a server, where it listens and whether its copy is complete; older versions pass them over.
