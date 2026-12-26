kind: fixed
areas: behavior, protocol
files: src/core/collab/Handover.cpp, src/core/collab/Authority.h, src/core/collab/Service.cpp, src/core/collab/Registry.cpp, src/core/collab/Registry.h, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h
suites: ls5, ls6, lsr
state: finished

Live Sync: when a device was killed, or lost its power, just while the hosting went over to it or from it, two devices could each go on by themselves for good and never bring their work together again. The device that the signed list names takes the hosting now as soon as it can.
