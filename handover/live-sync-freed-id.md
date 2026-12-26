kind: fixed
areas: behavior
files: src/core/collab/Service.cpp, src/core/collab/Service.h
suites: v0111q, ls5
state: finished

Live Sync: a window of a shared project could stop sending what was written in it to the other devices until it was closed, because the answer to its last change was written with an id read from freed memory.
