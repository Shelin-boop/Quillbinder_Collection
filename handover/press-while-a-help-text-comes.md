kind: defect
areas: stability, ui
files: src/android/MobileTouch.cpp
suites: 
state: finished

The program no longer ends when a pen or a mouse presses at the very moment a help text appears: Qt for Android 6.12.1 went on working with the help text's window after the press had closed it. A window that is closed while it is being shown is now closed a moment later.
