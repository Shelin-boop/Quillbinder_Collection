kind: changed
areas: ui, behavior
files: src/core/SyncSafety.cpp, src/core/SyncSafety.h, src/core/collab/net/DeviceIdentity.cpp, src/core/crypto/ProjectKeys.cpp, src/import/ScrivenerFormat.cpp, src/ui/AppSettings.cpp, src/ui/LiveSyncControl.cpp, src/ui/OptionsDialog.cpp
suites: v0114t
state: finished

A tablet without a name of its own is called "Android Device" and no longer "localhost", in the lists of the other devices and of the server, in lock files, and in both fields of the options. A kept "localhost" changes by itself; a name that the writer typed stays.
