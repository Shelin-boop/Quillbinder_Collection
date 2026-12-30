kind: fixed
areas: ui, behavior
files: src/android/MobileTouch.cpp
suites: v0109c
state: finished

A submenu could close by itself about a second after it had opened, just when the pen or the mouse passed beside the menus or over the next entry; the tap then did nothing or chose from the next entry's submenu. The second now begins when the pointer has really left the submenu, and a pen beside the menus closes nothing. An old fault, no text touched; test on a tablet with a pen: Change Icon > TV, waiting a second before going into the submenu.
