kind: defect
areas: ui, behavior
files: src/android/MobileTouch.cpp, src/android/MobileCare.cpp, CMakeLists.txt
suites: 
state: finished

A finger works in every submenu of the tablet: a tap on an entry closed the menus and did nothing, as Qt took the menu touched before for the one in front. Second taps, lists after a longer tap, taps at the edge of a small button and a slow tap on selected text work too.
