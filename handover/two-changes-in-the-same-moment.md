kind: fixed
areas: behavior
files: src/core/StoryBoard.cpp, src/core/StoryBoard.h, src/core/collab/ClientSession.cpp, src/core/collab/ClientSettle.cpp, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/Reconcile.cpp
suites: v0116w, v0113s
state: finished

Two devices that save the same thing in the same moment both keep what they wrote: the change of the device that hosts could replace the other one without a question (every file without a lock, since 0.111.0), and a note in the story tables could vanish on every device. Now the writer is asked, and the tables have both notes.
