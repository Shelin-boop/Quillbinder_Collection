kind: fixed
areas: ui
files: src/android/MobileRoom.cpp, src/android/Mobile.h, src/android/MobileWords.cpp
suites: v0109c
state: finished

The program took the on-screen keyboard to begin lower than it does, by the height of the tablet's status bar, so the last line above it, often the one that was being written, could be hidden, and so could the end of a list of suggestions. Test: the system test's cases A-W07 and A-W11, which now measure in the screen's pixels.
