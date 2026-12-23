kind: defect
areas: behavior, ui
files: src/android/MobileTouch.cpp
suites: 
state: finished

A press in a submenu reaches it, also when Qt's own list of the open menus has the first menu last: on a busy tablet a mouse click on an entry of a submenu could close the menus and do nothing. A menu that is closed keeps no keys.
