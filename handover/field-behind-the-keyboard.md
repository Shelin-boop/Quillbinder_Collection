kind: fixed
areas: ui, behavior
files: src/android/MobileRoom.cpp, src/android/Mobile.h
suites: v0109c
state: finished

A field in the lower half of a tall window (the options on a tablet held wide) stands above the on-screen keyboard as soon as the keyboard is open. Before, Android looked for the field's place too early, and the field was behind the keyboard until the first letter was typed.
