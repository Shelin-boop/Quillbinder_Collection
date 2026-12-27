kind: fixed
areas: behavior
files: src/core/collab/Service.cpp, src/core/collab/net/PeerStore.*
suites: v0112n
state: finished

A device that is started again calls its server where it answered last, also in a network that does not carry the calls by which devices find each other. Before, a server that waits for this device to open its locks was not found there until the device was paired again.
