kind: defect
areas: ui, behavior
files: src/android/MobileRoom.cpp
suites:
state: unfinished

On a tablet that is held wide, a field in the lower half of the options can stand behind the on-screen keyboard after the tap, until the first letter is typed; then the window goes up for it. Every letter arrives in the field. The code for it is the same as in 0.114.0; the repair is planned for 0.115.1.
