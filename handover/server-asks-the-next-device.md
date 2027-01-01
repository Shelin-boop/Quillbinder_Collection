kind: fixed
areas: behavior
files: nas-server/src/NasServer.cpp, nas-server/src/NasServer.h
suites: v0116h, v0112n
state: finished

When the server is stopped, it hands each project to the next device that answers. Before, it asked only the first one in the order, so a PC that was asleep or had just been switched off kept the tablet from becoming the host.
