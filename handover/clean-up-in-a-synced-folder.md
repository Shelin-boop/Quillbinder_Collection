kind: fixed
areas: behavior, ui
files: src/core/ProjectCleanup.cpp, src/core/ProjectCleanup.h, src/ui/ProjectCheckDialog.cpp, src/ui/SharedFolder.cpp, src/ui/SharedFolder.h, src/ui/LiveSyncUi.cpp, src/ui/PutOnServerDialog.cpp, src/core/collab/Service.cpp
suites: v0114f, v0114c
state: finished

Check and Clean Up works for a shared project that lies in the folder of OneDrive or another sync program; 0.114 refused it by the name of the folder. The Overview says how many files of an earlier cleanup such a program brought back. Sharing a project or putting it on the server from such a folder no longer asks first, and no window advises to move the project.
