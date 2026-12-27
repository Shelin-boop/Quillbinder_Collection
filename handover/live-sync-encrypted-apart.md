kind: fixed
areas: behavior
files: src/core/collab/Blobs.*, src/core/collab/Meeting.cpp, src/core/collab/ClientSession.cpp
suites: v0112n
state: finished

Shared encrypted projects: a device that had been away from the host could not read the host's project file, so two devices that were both changed did not come together again (in 0.111.0; no text was lost). They come together now as projects without encryption do.
