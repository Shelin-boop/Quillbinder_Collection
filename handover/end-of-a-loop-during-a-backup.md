kind: fixed
areas: behavior
files: src/core/collab/HostBackup.cpp
suites: ls8
state: finished

Live Sync, the host's backup: a window that was closed while the files of a backup were being copied could stay until the next event came (Android; on other systems only without GLib). The loops further out are told to look again now.
