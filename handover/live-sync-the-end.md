kind: fixed
areas: behavior
files: src/ui/MainWindowLiveSync.cpp, src/ui/MainWindow.cpp, src/core/collab/ServiceClient.cpp, src/core/Project.cpp, src/core/collab/Registry.cpp
suites: v1101l
state: finished

Live Sync: changes that are not sent yet when the sharing ends stay in this device's project, also with a full drive, and those that are left when the computer is switched off go into the emergency copy. A copy that was left can be joined again and works as a new one.
