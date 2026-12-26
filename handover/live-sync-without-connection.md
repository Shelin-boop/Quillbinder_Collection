kind: added
areas: behavior, protocol, file-format
files: src/core/collab/, src/core/translation/ServerLink.cpp, translation-server/src/ServerCore.cpp
suites: lsr, v0111r, ls1, ls4, ls5, ls6, ls10
state: unfinished

Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
