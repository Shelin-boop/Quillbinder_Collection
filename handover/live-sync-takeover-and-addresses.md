kind: changed
areas: behavior
files: src/ui/MainWindowLiveSync.cpp, src/ui/MainWindowLiveSync.h, src/core/collab/Service.cpp, src/core/collab/Service.h
suites: v0105a, ls5, v0106b, ls9
state: finished

In a project shared with Live Sync, keys typed on a device after another one had taken a document over are refused at once; before, they waited, and the device could get the document back by itself while the new writer paused, so that the new writer's first keys were refused. The list of projects to join and the question to join try every known address of the other device; before, only the first was tried, so a virtual network adapter on the host could keep its projects out of the list.
