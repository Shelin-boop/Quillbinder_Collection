kind: fixed
areas: behavior, protocol
files: src/core/collab/Service.cpp, src/core/collab/net/TlsLink.cpp
suites: ls10, v0111n
state: finished

Live Sync: two devices of which only one had removed the other could not always be paired again: no digits came, and after ten seconds the pairing had failed with a message about the network. It works from either device now, also when the two still share a project. Versions before 0.111.0 have the fault, too.
