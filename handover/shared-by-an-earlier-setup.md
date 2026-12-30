kind: defect
areas: behavior
files: src/core/collab/Service.cpp, src/import/ScrivenerFormat.cpp
suites: v0113n
state: unfinished

After a device was set up anew, Share and Put on the Server refuse a project that the same device shared before, and say that another device shares it from the same folder; a copy made with Save As takes the folder "livesync" along and is refused as well. No text is touched. The way around: close the program, move the folder "livesync" out of the project's folder (not "livesync-local" and not "keys"), and choose the command again.
