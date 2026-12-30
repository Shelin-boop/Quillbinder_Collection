kind: fixed
areas: behavior, ui
files: src/core/collab/Service.cpp, src/core/collab/Service.h, src/ui/LiveSyncDialogs.cpp, src/ui/LiveSyncUi.cpp, src/ui/PutOnServerDialog.cpp, src/ui/LiveSyncServiceControl.cpp, src/ui/LiveSyncControl.h
suites: v0114a, ls5, v0112n
state: finished

After a device was set up anew, Share and Put on the Server refused a project that the same device shared before, and told the writer to delete a folder. They ask now: the window names the device and the day, and "It Is Not Shared Any More" moves what the earlier sharing left to livesync-local/earlier in the project's folder. A host that is paired with this device is never put aside.
