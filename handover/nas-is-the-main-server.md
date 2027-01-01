kind: changed
areas: behavior, protocol, file-format, ui
files: src/core/collab/Authority.cpp, src/core/collab/Authority.h, src/core/collab/Election.cpp, src/core/collab/Handover.cpp, src/core/collab/Handover.h, src/core/collab/Service.cpp, src/core/collab/Service.h, src/ui/LiveSyncControl.h, src/ui/LiveSyncDialogs.cpp, src/ui/LiveSyncServiceControl.cpp, src/ui/LiveSyncServiceControl.h, nas-server/src/NasServer.cpp
suites: ls6, v0116h, v0115h
state: finished

A project that was put on a server has it as its main host: a device that stood in gives the project back a few seconds after the server is there again and has everything, and when that device is gone without a word, the server takes the project over alone after two minutes, with a hand-over that the device signed in advance (a new optional field "back" in two messages and in livesync/authority.json, which older programs leave unread). Transfer Hosting... on a device counts for good, as on the server's page, and its window says so, also when it is chosen while the server is off.
