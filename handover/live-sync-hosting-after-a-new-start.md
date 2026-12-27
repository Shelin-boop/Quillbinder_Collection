kind: fixed
areas: behavior
files: src/core/collab/Service.cpp, src/core/collab/ClientSession.cpp, src/core/collab/proto/Messages.h, src/core/collab/proto/Messages.cpp
suites: v1101l, ls4, lsr
state: finished

Live Sync: when the connection broke just as the host handed the hosting to another device, and that device was ended before it changed anything, no device hosted the project any more and each one worked by itself; the other device takes the hosting now after its next start. After a new start of the host, a device gets more than 64 open documents back as well.
