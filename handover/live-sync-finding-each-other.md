kind: fixed
areas: behavior
files: src/core/collab/ClientSession.cpp, src/core/collab/Registry.cpp, src/core/collab/Service.cpp, src/core/collab/net/RunningTime.h, src/core/collab/net/TlsLink.cpp, src/core/collab/net/Discovery.cpp, src/core/collab/net/Pairing.cpp, src/core/collab/net/Frames.cpp
suites: lsr, v1101l, ls1, ls10
state: finished

Live Sync: a device no longer stays on "being brought up to date" for ever after two devices saved at the same moment, takes connections with a clock that was set back, and finds a new host without a pairing with it and without announcements in the network.
