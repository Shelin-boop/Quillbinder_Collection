kind: fixed
areas: ui, behavior
files: src/ui/FontBox.cpp, src/core/collab/HostBackup.cpp
suites: v0111f, v018, ls8
state: finished

The program could crash at its very end when a window was still open, because Qt empties its font list then and tells the font boxes. A window closed while a backup was running no longer stays open until the next key or click (seen without GLib only).
