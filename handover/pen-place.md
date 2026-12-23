kind: defect
areas: ui, behavior
files: src/android/MobileTouch.cpp, CMakeLists.txt
suites: 
state: finished

A pen is where it points in windows that do not start at the corner of the screen (a fault of Qt 6.12.1 for Android is put right before Qt handles the event), a menu opened with its side button stays open, and it can choose the colors of a menu.
