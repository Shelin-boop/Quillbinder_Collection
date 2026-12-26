kind: fixed
areas: behavior, file-format, protocol
files: src/core/collab/HostSession.cpp, src/core/collab/ClientSession.cpp, src/core/collab/Service.cpp, src/core/collab/Registry.cpp, src/core/collab/Authority.cpp, src/core/collab/HostBackup.cpp, src/core/collab/Drafts.cpp
suites: lsr, v1101l
state: finished

Live Sync: when a backup or a sync program put an older state of a shared project folder back, or the host ended in the middle of a save, or the hosting changed several times while a device was away, newer texts could go on all devices. What the other devices have beyond the state that was put back now comes back from them, and a note says what happened.
