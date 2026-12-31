kind: fixed
areas: behavior
files: src/core/collab/Service.cpp, src/core/collab/ClientSession.cpp
suites: ls4, ls10, v0113n
state: finished

A document stayed "being edited on" a device whose project was closed within a few seconds after the connection to the other devices had come back, until the program there ended. A lock that comes after the last window is closed goes back at once now.
