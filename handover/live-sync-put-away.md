kind: changed
areas: behavior
files: src/android/MobileStart.cpp, src/ui/MainWindow.cpp, src/ui/MainWindow.h, src/core/collab/ServiceClient.cpp
suites: ls4, v0111q, v1101l
state: finished

When Android puts the app away, what was written in a shared project is not only saved but also in Live Sync's own list of what is still to be sent before Android stops the app. The wait for that needs no timers, which Android has stopped by then. Closing a shared project still waits for the host as on a computer.
