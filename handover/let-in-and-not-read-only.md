kind: fixed
areas: behavior, protocol
files: src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/KeyAccess.cpp
suites: ls4, v0113k, v0113s
state: finished

A device that has just been let in can write at once. It could stay read-only until its next connection when the host said once more what it needs while the device was already coming in.
