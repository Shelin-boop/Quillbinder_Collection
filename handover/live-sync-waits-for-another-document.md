kind: fixed
areas: behavior
files: src/core/collab/ClientSession.h, src/core/collab/ClientSession.cpp, src/core/collab/ClientSettle.cpp
suites: lsr
state: finished

Live Sync: when an earlier change to a document is held up together with one to another document, in which another device is writing, the program says at once that the document cannot be edited at the moment, and on which device the writing is. Until this repair, only in builds of 0.111 that were not released, what was typed got no answer for up to a minute.
