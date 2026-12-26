kind: fixed
areas: behavior
files: src/core/collab/ProjectHostBackend.cpp, src/core/collab/ProjectHostBackend.h, src/core/Project.cpp, src/core/Project.h
suites: lsr, v1101l
state: finished

Live Sync: the first opening of a shared project on a new day changed the host's project file without telling the other devices, and a device that joined then never got its copy. The host tells them now.
