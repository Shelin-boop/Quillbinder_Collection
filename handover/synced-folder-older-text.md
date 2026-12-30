kind: fixed
areas: behavior, protocol
files: src/core/collab/KnownFiles.cpp, src/core/collab/KnownFiles.h, src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h, src/core/collab/ClientSettle.cpp, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/HostBackup.cpp, src/core/collab/Versions.cpp, src/core/collab/Versions.h, src/core/collab/Service.cpp, src/core/collab/Service.h, src/core/collab/ServiceClient.cpp, src/core/collab/ServiceClient.h, src/core/collab/ServiceProtocol.h, src/core/collab/Gate.cpp, src/core/collab/Gate.h, src/core/collab/Registry.cpp, src/core/collab/Registry.h, src/core/collab/Questions.cpp, src/core/collab/Authority.h, src/core/collab/Handover.cpp, src/core/SaveBatch.cpp, src/core/SaveBatch.h, src/core/DocumentStore.cpp, src/core/MindMap.cpp
suites: v0114f, v0113n, ls4, ls5, v0111q
state: finished

An older text that a sync program such as OneDrive put into the folder of a shared project was taken for the newest one, and the next sentence replaced the newer text on every device. Live Sync now knows which files it wrote itself: the newest text stays or comes back, and a text that it does not know becomes a question with both versions.
