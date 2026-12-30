kind: changed
areas: ui, behavior, protocol
files: nas-server/src/, src/core/collab/PutOnServer.cpp, src/core/collab/ServiceVault.cpp, src/core/collab/ServerLocks.h
suites: v0113n, v0112n, v0112t
state: finished

The server for a NAS is one device among others: it gets the keys only of the projects put on it, and putting one on it encrypts nothing anew. A tick on its page means that a device may open the locks, and no longer that it reads every project.
