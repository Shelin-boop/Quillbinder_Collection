kind: changed
areas: ui, behavior
files: src/core/collab/HandToServer.cpp, src/core/collab/HandToServer.h, src/ui/MainWindowLiveSync.cpp, src/ui/MainWindow.h, src/ui/LiveSyncPage.cpp
suites: 
state: finished

Closing the last window on a device that hosts hands the hosting over to a connected Quillbinder server, with the last words typed and without a question. A small window with Cancel shows when it takes longer than a moment, also when the hosting is just moving or the server was connected a moment ago, and the question "Close and Stop Hosting" comes only when no server is connected or when it does not take over within 20 seconds. Tested by Linux's suite v0115h with the real server program; the code is the same here.
