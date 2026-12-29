kind: fixed
areas: behavior
files: nas-server/src/NasServer.cpp
suites: v0112n
state: finished

The server keeps the last known address of a device that did not call between two starts. Before, it forgot it, and after the next start it did not ask that device for the lock.
