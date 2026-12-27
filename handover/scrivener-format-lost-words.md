kind: fixed
areas: behavior, file-format
files: src/import/ScrivenerFormat.cpp, src/import/ScrivenerFormat.h, src/core/DocumentStore.cpp, src/ui/MainWindowFormat.cpp
suites: v064
state: finished

Projects in Scrivener format: words could be missing in the .scriv after an undo during the automatic save, after a save that failed half way, and when a file of the working copy could not be read for a moment (the .scriv got an empty text). When the .scriv was changed elsewhere while changes made here were not in it yet, these stayed out of it or were lost; now they go into it with the next save, and a text changed in both places is kept as a snapshot. All of these faults are in the versions before 0.111.0 as well.
