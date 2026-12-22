kind: defect
areas: behavior, ui
files: src/android/MobileTouch.cpp
suites: 
state: finished

A pen that passes over the first of three open menus no longer closes the third one, so its tap reaches the entry it is meant for. The Styles window and Find by Formatting keep the keys when a help text comes or goes: before, the main window took them, and the style chosen in the Styles window was no longer chosen. A slow tap with a pen or a mouse on the first line in sight of a long list takes that line; the list scrolled below the pen, and a line above was chosen.
