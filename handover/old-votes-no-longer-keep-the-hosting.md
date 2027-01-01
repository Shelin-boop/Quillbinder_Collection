kind: fixed
areas: behavior, protocol
files: src/core/collab/Election.cpp, src/core/collab/Election.h, src/core/collab/Handover.cpp, src/core/collab/Authority.cpp, src/core/collab/Authority.h
suites: ls6, v0115h
state: finished

A device that had tried in vain to be made the host, while the server and the other devices were away, and that hosted the project later, never gave it back to the server: neither after a minute nor when the program was closed. Its old votes no longer stand in the way, also in a project that is in that state already. A device that is alone no longer begins a vote every 15 seconds.
