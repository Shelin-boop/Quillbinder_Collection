kind: added
areas: ui, behavior, protocol
files: src/core/collab/KeyAccess.cpp, src/core/collab/KeyAccess.h, src/core/collab/HostSession.cpp, src/core/collab/ClientSession.cpp, src/core/collab/Service.cpp, src/ui/AccessAsk.cpp, src/ui/LiveSyncDialogs.cpp, src/ui/LiveSyncUi.cpp
suites: v0113s, ls3, ls4
state: finished

A device that joins an encrypted project asks for access, and one of the devices of its owner allows it; the key goes over encrypted, at home and over the internet. Taking a device away gives the project a new key, which the others get by themselves.
