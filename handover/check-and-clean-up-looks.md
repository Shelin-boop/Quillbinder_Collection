kind: added
areas: ui, behavior
files: src/core/ProjectCheck.h, src/core/ProjectCheck.cpp, src/ui/ProjectCheckDialog.h, src/ui/ProjectCheckDialog.cpp, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/ui/MainWindowBars.cpp, src/ui/MainWindowExtras.cpp
suites: v0114c, m13
state: unfinished

Project > Check and Clean Up... looks through the project, its snapshots, everything put aside, and its backups, and lists the sentences that stand only in an old copy, what takes up space, and files that cannot be read. It only looks and changes nothing; the part that puts files aside is not in it yet.
