kind: fixed
areas: ui
files: src/ui/MainWindow.cpp
suites: v0911
state: finished

The program could crash at its start when the window had been maximized and the screen was too small for it (seen on Windows and Linux, not on a tablet), because Qt applied the saved state of the toolbars after they had been put in anew. The saved state is read before the window's size now.
