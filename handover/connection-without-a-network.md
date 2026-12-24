kind: changed
areas: behavior
files: src/core/collab/net/TlsLink.cpp, src/core/collab/net/TlsLink.h
suites: ls1, v1100t, ls5
state: finished

When a device has no way at all to another one (its network is off), the failed attempt of Live Sync and of the translation server's connection is noticed at once; before, the attempt never came to an end by itself, and the next one waited for it.
