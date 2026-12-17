kind: changed
areas: protocol
files: src/core/collab/net/Mdns.cpp
suites: ls5
state: finished

Live Sync's search for devices on the local network sets the header fields of a message before reading them, so a short or broken message cannot leave them unset.
