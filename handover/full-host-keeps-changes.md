kind: fixed
areas: behavior
files: src/core/collab/Blobs.cpp, src/core/collab/ClientSession.cpp
suites: v0111n, ls5
state: finished

When the host of a shared project had no space left, a change of another device was given up after about 20 seconds and became a recovery draft. It now stays on the device and is sent again until there is space. The host also notices a full disk while the content arrives, not only at its end.
