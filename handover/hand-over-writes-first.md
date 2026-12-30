kind: fixed
areas: behavior
files: src/core/collab/HostSession.cpp, src/core/collab/ProjectHostBackend.cpp, src/core/collab/Handover.cpp, src/core/collab/Service.cpp
suites: ls8, ls6, v0113n
state: finished

When the hosting of an encrypted project was handed over within two seconds after a change, the word counts were written after the state had been named, the two devices had different project files, and the project did not go back by itself. The host now writes and tells everything first.
