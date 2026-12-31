kind: added
areas: ui, behavior, interface
files: packaging/server/, src/core/collab/WanNode.*, src/ui/LiveSyncControl.*, src/ui/LiveSyncPage.*, src/ui/LiveSyncDialogs.*, src/ui/LiveSyncTab.cpp, src/ui/LiveSyncServiceControl.cpp, src/ui/SecretPlace.cpp
suites: v0115a, wan2, wan3, v0106b, syncserver
state: finished

A sync server for Live Sync over the internet can ask for a user name and a password: the set-up on the server asks who may use it, short commands add and remove people, and the Live Sync page and a project's own sync server have two fields for the login. Servers and devices with a server code go on working, and a server can still be open to everyone.
