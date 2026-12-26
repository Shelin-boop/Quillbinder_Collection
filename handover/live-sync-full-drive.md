kind: fixed
areas: behavior, ui
files: src/core/collab/Outbox.cpp, src/core/collab/ClientSession.cpp, src/core/collab/ServiceClient.cpp, src/core/collab/Service.cpp, src/core/collab/Authority.cpp, src/core/collab/Handover.cpp, src/core/collab/Registry.cpp, src/core/collab/Gate.h, src/core/Project.cpp, src/ui/MainWindow.cpp, src/ui/MainWindowLiveSync.cpp
suites: lsr, v1101l
state: finished

Live Sync: with a full drive a text counted as saved and was gone when the program ended. It now stays in the window, a note and the Live Sync button say so, saving is tried again every few seconds, and closing the project asks first. Live Sync goes on by itself when there is room again.
