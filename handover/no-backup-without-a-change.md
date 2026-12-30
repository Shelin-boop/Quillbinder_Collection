kind: changed
areas: behavior
files: src/core/Backup.cpp, src/core/Backup.h, src/ui/MainWindow.cpp
suites: v0114b, v0111b
state: finished

When a project is closed, opened, or saved by hand, a backup is made only when something has changed since the last complete one of this device and that one is still there and whole. Back Up Now and Back Up To always make one.
