kind: fixed
areas: behavior, ui
files: src/core/collab/Blobs.cpp, src/core/collab/HostSession.cpp, src/ui/LiveSyncControl.cpp, translations/quillbinder_de.ts, translations/quillbinder_de.qm
suites: ls4, ls7
state: finished

A device joined no shared project on a drive of which the system does not tell the free space, as if the drive were full; such a drive is used now. When a device really has too little space, the line above the text says so, and no longer that something the host sent was not right.
