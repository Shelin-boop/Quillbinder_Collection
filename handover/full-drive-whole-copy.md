kind: fixed
areas: behavior
files: src/core/collab/ClientSession.cpp, src/core/collab/ClientSession.h
suites: ls4, lsr
state: finished

A device that ended in the middle of taking in changes and started again with a full drive counted as up to date with the versions of before, so a document made then became a draft. The versions are written first now, and the next connection compares everything again when that fails.
