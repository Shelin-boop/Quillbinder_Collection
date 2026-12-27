kind: fixed
areas: behavior
files: src/core/collab/net/TlsLink.cpp, src/core/collab/net/TlsLink.h
suites: v0111n, ls1, ls8
state: finished

Two devices with more than ten shared projects could lock each other out: each project has a connection of its own, only ten new connections a minute are taken from one address, and refused ones counted as well. Connections of paired devices are no longer counted, nor are the refused ones.
