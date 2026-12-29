kind: added
areas: ui, behavior, file-format, protocol
files: src/ui/ChangeOver.cpp, src/ui/ChangeOver.h, src/core/OldVersion.cpp, src/core/OldVersion.h, src/core/collab/KeyAccess.cpp
suites: v0113c
state: finished

Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it; a copy on another device opens at every moment meanwhile.
