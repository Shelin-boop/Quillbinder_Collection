kind: fixed
areas: behavior, protocol
files: src/core/StoryBoard.cpp, src/core/StoryBoard.h, src/core/collab/ClientSession.cpp, src/core/collab/ClientSettle.cpp, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/Reconcile.cpp
suites: v0116w, v0116g, v0116t, v0111q, v0114f
state: finished

When two devices changed the plot notes, the date, or the marks of the same scene, or the same character sheet, within the same moment, the change of one device could push out the other one without a question. Both changes stay now, and where two versions do not fit together, the writer is asked. The texts of documents were not affected.
