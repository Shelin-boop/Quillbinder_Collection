kind: fixed
areas: behavior, protocol
files: src/core/collab/Locks.h, src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/Service.cpp, src/core/collab/Service.h, src/core/collab/ServiceClient.cpp, src/ui/MainWindowLiveSync.cpp
suites: ls4, v0111q, v1101l
state: finished

Live Sync: a connection that falls silent without being closed (the other device sleeps, its network is gone, Android has put its program away) was taken for a good one for many minutes. Both ends send a heartbeat every 3 seconds now; after 15 seconds without one (7 while the device waits for a document) the device goes on alone and connects again when the other one is back.
