kind: fixed
areas: behavior, protocol
files: src/core/collab/HostSession.cpp, src/core/collab/Reconcile.cpp, src/core/collab/ClientSession.cpp
suites: v0111r, ls3, ls4
state: finished

Live Sync: two devices that met the others again, each with a document open that the other one had renamed, waited for each other without end; the new titles are taken at once now. And when the network falls silent just after a question was answered, what is typed into that document gets its answer in time. Both only in builds of 0.111 that were not released.
