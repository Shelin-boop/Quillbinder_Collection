kind: fixed
areas: behavior
files: src/ui/RevisionPages.cpp, src/ui/RevisionPages.h, src/ui/RevisionWindow.cpp, src/ui/RevisionWindow.h
suites: v0116r
state: finished

The revision pass: two fingers take an enlarged page along as far as they go, not twice as far. The pages kept as pictures take at most 144 MB at every zoom (before: up to 500 MB, four times that on a dense screen). A note at a mark is saved 1.2 seconds after the last letter, not only when its field is left.
