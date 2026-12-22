kind: defect
areas: behavior
files: src/core/collab/ServiceClient.cpp, src/core/collab/ServiceClient.h
suites: v0105a
state: finished

In a project joined with Live Sync, words typed while the connection was broken for a moment no longer disappear when it is back: the host tells the window's last change again, and the window took the host's older text for the document. A change that waited to be sent when the program was closed is read into the open document when it arrives after the next start.
