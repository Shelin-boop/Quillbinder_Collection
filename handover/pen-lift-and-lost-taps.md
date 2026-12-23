kind: defect
areas: ui, behavior
files: src/android/MobileTouch.cpp
suites: 
state: finished

A pen that slips while it is lifted no longer opens the next entry's submenu instead of the tapped one, and a way up of the pen that Qt threw away (a dialog had come before the window) no longer swallows the next tap.
