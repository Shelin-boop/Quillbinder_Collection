kind: changed
areas: ui, behavior
files: src/ui/LiveSyncUi.cpp, src/ui/LiveSyncDialogs.*, src/core/collab/ServerLocks.cpp
suites: v0112n
state: finished

A question of a Quillbinder Server about its locks opens only while the app is in front; one that comes while Android puts the app away waits and is asked at the return, once. A mobile network never counts as the home network. Tests: the system test's cases A-L02 (a tablet that is really put away) and A-W09 (the questions by finger and pen).
