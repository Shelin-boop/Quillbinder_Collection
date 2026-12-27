kind: fixed
areas: behavior, ui
files: src/core/collab/Service.cpp, src/ui/LiveSyncServiceControl.*
suites: v0112n, ls5
state: finished

Shared encrypted projects were all called "project" on the other devices and on the server; they have their own names now. A device that knows a server with locks starts Live Sync by itself a moment after the program, so that the server can reach it.
