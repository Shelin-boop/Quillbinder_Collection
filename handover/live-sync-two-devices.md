kind: fixed
areas: behavior, protocol
files: src/core/collab/Service.cpp, src/core/collab/ServiceClient.cpp, src/core/collab/ServiceProtocol.h, src/core/collab/TakeIn.cpp, src/core/collab/IndexDiff.cpp, src/core/collab/OpApply.cpp, src/core/collab/Capture.cpp, src/core/collab/Outbox.cpp, src/core/collab/ClientSession.cpp, src/core/collab/HostSession.cpp, src/ui/MainWindowLiveSync.cpp, src/ui/MindMapDoc.cpp
suites: lsr, v1101l, ls4, ls5
state: finished

Live Sync: when two devices changed a shared project within the same few seconds, a new document, a title, a text, an object, a label or a mind map of one of them could go without a word. Every change now says which state it was made from; the host takes it only when nothing newer is in its place, and otherwise both are kept and the writer is asked.
