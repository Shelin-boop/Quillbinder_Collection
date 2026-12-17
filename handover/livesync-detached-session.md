kind: changed
areas: behavior, protocol
files: src/core/collab/ClientSession.cpp
suites:
state: finished

A Live Sync session that has lost its link to the service no longer asks for a missing file through it; it waits and asks once it is connected again.
