kind: defect
areas: behavior, ui
files: src/android/MobileTouch.cpp
suites: 
state: finished

A pen that passes over the arrow of a choice's long list on its way down to the first line no longer scrolls the list, so its tap takes the line it is meant for. A pen that rests on the arrow scrolls as before.
