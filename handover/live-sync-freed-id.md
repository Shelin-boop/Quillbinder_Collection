kind: fixed
areas: behavior
files: src/core/collab/Service.cpp, src/core/collab/Service.h
suites: lsr, v0111q
state: finished

Live Sync: a window of a shared project could stop sending what was written in it to the other devices until it was closed, because the answer to its last change was written with an id read from freed memory. The test scripts let glibc write over freed memory now, so that this kind of fault shows.
