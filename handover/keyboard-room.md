kind: defect
areas: ui, behavior
files: src/android/MobileRoom.cpp, src/android/Mobile.h, src/android/MobileCare.cpp, src/android/MobileWords.cpp, CMakeLists.txt
suites: v0109c
state: finished

Since Android 15 the on-screen keyboard lies over the window, and a line in the lower half of the text was behind it while one wrote it. While the keyboard is open, the view of the text ends where the keyboard begins, in the editor, in focus mode and in every other tall text field. The window and its panes keep their size.
