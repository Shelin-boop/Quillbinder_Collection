kind: removed
areas: other
files: tools/release-notes.py, src/ui/LiveSyncServiceControl.cpp, src/ui/LiveSyncServiceControl.h, src/core/UpdateCheck.cpp, src/core/UpdateCheck.h, src/ui/MainWindow.cpp, src/ui/MainWindow.h, tests/v060_tests.cpp, tests/v0100h_tests.cpp, tests/v0904_tests.cpp
suites: v060, v0100h, v0904
state: finished

The release text tool of the Linux and Windows lines left the Android line with its checks (the Android release writes its own text), and so did what only a computer's setup program used: Live Sync's step before a setup replaces the program, the setup download folder, and the main window's close-then-run for it.
