kind: fixed
areas: behavior, file-format
files: src/core/collab/Reconcile.h, src/core/collab/Reconcile.cpp, src/core/collab/Meeting.h, src/core/collab/Meeting.cpp, src/core/collab/HostSession.h, src/core/collab/HostSession.cpp, src/core/collab/ClientSettle.cpp
suites: v0111r, lsr
state: finished

Live Sync: when a whole computer was set back (a system image), the program asks once for each document that differs. Until this repair, only in builds of 0.111 that were not released, it sent the same questions again without end, and what was written on a host after that could be replaced without a question.
