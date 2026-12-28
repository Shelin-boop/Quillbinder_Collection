kind: fixed
areas: behavior, ui
files: src/core/Project.*, src/core/collab/Service.cpp, src/ui/LiveSyncServiceControl.*, src/ui/StartDialog.cpp, src/ui/MainWindow.cpp, src/ui/AppSettings.cpp
suites: v0112n, v0112r, ls5
state: finished

Encrypted projects were all called "project" on the other devices, on the server, and among the recent projects; they have their own names now. A device that knows a server with locks starts Live Sync by itself a moment after the program, so that the server can reach it.
