kind: fixed
areas: behavior
files: src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, src/core/collab/Service.cpp, src/core/collab/ClientSession.cpp
suites: v0113s, v0113k, ls4
state: finished

On a slow device the copy of a shared project did not open for some seconds while the project was changed over on another device. Opening it takes the device's access from the folder by itself now, and Live Sync tries again when it could not take it at once.
