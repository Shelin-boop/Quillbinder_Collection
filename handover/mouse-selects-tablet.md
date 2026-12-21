kind: defect
areas: behavior
files: src/android/MobileTouch.cpp
suites: 
state: finished

On the tablet a mouse drag in a text selects it: Qt leaves selecting with the mouse off in the text edits of an Android program, and the touch filter, which takes the fingers itself, turns it on when a text edit is shown. The system test's A-I01 checks it.
