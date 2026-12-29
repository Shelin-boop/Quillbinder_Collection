kind: fixed
areas: behavior, protocol
files: src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/KeyAccess.cpp
suites: ls4, v0113s, v0113k
state: finished

A device that had just been let into an encrypted project could stay read-only ("this device has no access to the encrypted project yet") until it connected again, although the project was open on it. The host said once more what the device needs at the moment in which the device joined with its new key; that word counts no longer, and a device that has its access does not get it.
