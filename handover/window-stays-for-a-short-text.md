kind: fixed
areas: ui
files: src/android/MobileRoom.cpp, src/android/MobileHandles.cpp, src/android/Mobile.h
suites: v0109c
state: finished

With the on-screen keyboard open and a text of about ten lines, a tap into the text moved the whole window up, so that the menus and the toolbars were off the screen until the keyboard was closed; in the released versions since 0.109.2, no text lost. Android moves a window for a field that is lower than the room above the keyboard, and the editor is as tall as its text; Qt is told of a tall field now while the text's view ends above the keyboard. Test on a tablet with a finger: the system test's case A-W07.
