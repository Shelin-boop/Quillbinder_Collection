kind: fixed
areas: ui
files: src/android/MobileRoom.cpp, src/android/Mobile.h
suites: v0109c
state: finished

With a tablet held wide, the document's notes in the inspector and the lower one of two editors lay behind the on-screen keyboard while one wrote in them: too tall for Android to move the window up, too low to get shorter. Such a view gets the height that fits above the keyboard now, and the window goes up for it. An old fault; no text was lost by it. Test on a tablet with a finger: the system test's case A-W07.
