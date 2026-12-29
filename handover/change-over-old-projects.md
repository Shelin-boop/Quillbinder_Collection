kind: added
areas: ui, behavior, file-format, protocol
files: src/ui/ChangeOver.cpp, src/ui/ChangeOver.h, src/core/OldVersion.cpp, src/core/OldVersion.h, src/core/collab/KeyAccess.cpp, nas-server/src/NasServer.cpp, src/core/crypto/ProjectKeys.cpp, src/core/collab/Service.cpp, src/core/collab/Authority.cpp
suites: v0113c, v0113s, v0113n, ls4, ls5
state: finished

Change Over... gives a project that was encrypted before 0.113 a key and a recovery sheet of its own. The old version is put aside as a complete copy and compared to the last byte, and stays until the writer deletes it.
