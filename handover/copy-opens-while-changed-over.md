kind: added
areas: behavior
files: src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, src/core/collab/ClientSession.cpp, src/core/collab/Service.cpp
suites: v0113s
state: finished

While a shared project from before 0.113 gets a key of its own on one device, its copies on the other devices open at every moment. Opening a copy takes the device's access from the project's folder when Live Sync has not done it yet.
