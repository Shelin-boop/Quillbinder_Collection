kind: defect
areas: behavior
files: src/core/Backup.cpp, src/core/Backup.h, src/ui/MainWindow.cpp
suites: v0108b
state: finished

A project folder copied outside the program gets a backup ID of its own when it is opened while the original is still on this computer, so the two no longer push out each other's backups; a moved folder keeps its ID.
