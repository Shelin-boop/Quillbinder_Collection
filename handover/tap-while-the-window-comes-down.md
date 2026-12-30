kind: fixed
areas: ui
files: packaging/android/package/src/io/github/shelin_boop/quillbinder/PenActivity.java, src/android/MobileRoom.cpp
suites: v0109c
state: finished

When Android had moved the window up for a field and a finger came down elsewhere, the keyboard closed and the window went back under the finger: the tap was taken for a swipe or chose the wrong thing. A touch keeps the places of the moment when it began now. An old fault, no text lost; test on a tablet with a finger: the system test's case A-W07.
