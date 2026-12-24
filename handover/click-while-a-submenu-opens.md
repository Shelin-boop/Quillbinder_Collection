kind: defect
areas: behavior, ui
files: src/android/MobileTouch.cpp
suites:
state: finished

A click, a touch or Escape at the very moment a submenu opens could end the app on a busy tablet, because Qt went on with a submenu that had just been closed. What comes in the middle of a window's opening now waits until the window is there. The system test's case A-I01 makes that moment on purpose.
