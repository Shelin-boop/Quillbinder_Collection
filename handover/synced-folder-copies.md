kind: fixed
areas: behavior
files: src/core/SyncSafety.cpp, src/core/SyncSafety.h, src/core/Project.cpp, src/core/DecryptCopy.cpp
suites: v0114f
state: finished

A project no longer opens with a copy of its project file that a sync program put beside it, also when that copy is the newer file. In a shared project such copies are moved to the folder settings/conflicts, and the other devices do not get them.
