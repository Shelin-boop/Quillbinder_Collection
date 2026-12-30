kind: fixed
areas: ui, protocol
files: src/ui/LiveSyncControl.cpp, src/ui/LiveSyncTab.cpp, src/ui/LiveSyncUi.cpp, src/ui/LiveSyncServiceControl.cpp, src/ui/PutOnServerDialog.cpp, src/ui/ChangeOver.cpp, src/core/collab/proto/Messages.cpp, src/core/collab/ClientSession.cpp
suites: ls4, ls7, v0112n, v0113s, wan3, v0700
state: finished

A device whose access to a shared project was taken away showed "NO_ACCESS:" above the text; this and the other reasons for which a shared project stops are sentences now, also the one with which a host refuses a device that is too old, there even in 0.112. Put on the Server says for a project with a key of its own who can open it, and the list of devices in the window Change Over says in full what to do with a device that is not there.
