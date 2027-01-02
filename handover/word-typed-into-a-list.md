kind: fixed
areas: ui, behavior
files: src/android/MobileWords.cpp, src/android/Mobile.h, src/android/MobileCare.cpp
suites: v0116a, v0116t
state: finished

A list one can also write in (the time of a scene, a choice in the sheet of a character, a font) adds the end of a word while one writes. Qt for Android left that end unmarked, and the next letters came before it, so that "Evening" typed letter by letter became a mixture of both. Now the end is marked and the next letter takes its place, as on a computer.
