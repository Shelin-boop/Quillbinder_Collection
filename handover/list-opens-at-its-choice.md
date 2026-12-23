kind: defect
areas: behavior, ui
files: src/android/MobileTouch.cpp, src/android/MobileCare.cpp
suites: 
state: finished

The list of a choice with many lines (the fonts, for example) opens at the line that is chosen: a pen that still moved as the list came could light another line, and the list opened there, often at its top; and Qt opens a list that was closed without a choice at the line that was lit last. The pen's moves wait until the list is shown, and each press on a choice begins at its chosen line.
