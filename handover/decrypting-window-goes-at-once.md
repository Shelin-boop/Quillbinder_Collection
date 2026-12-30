kind: fixed
areas: ui
files: src/ui/MainWindow.cpp
suites: v0113c
state: finished

While a backup is decrypted for longer than 0.7 s, its progress window has its text and a moving bar, and the program goes on; before, the window stayed empty and the program stood still. The window goes as soon as that is done, and no longer stands before the other windows until the whole job is over (Change Over, whose Cancel was behind it).
