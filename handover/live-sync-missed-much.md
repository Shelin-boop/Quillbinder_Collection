kind: fixed
areas: behavior
files: src/core/collab/net/Frames.h, src/core/collab/net/Frames.cpp, src/core/collab/net/Link.h, src/core/collab/net/MemLink.h, src/core/collab/LocalLink.h, src/core/collab/HostSession.h, src/core/collab/HostSession.cpp, src/core/collab/Service.h, src/core/collab/Service.cpp, src/core/collab/ServiceClient.cpp
suites: v1101l, ls1, ls8, lsr
state: finished

Live Sync: a device that had missed hundreds of changes was cut off while the host told it of them, again and again, because a link closed after 200 messages in one second; an open window could be cut off from its own service the same way and could only be read then. The limit is 5000 now, none within one device, and a device that missed more than 500 changes compares its copy with the host's list of files.
