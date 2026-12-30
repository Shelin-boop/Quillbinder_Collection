kind: fixed
areas: behavior
files: src/core/DecryptCopy.cpp, src/core/DecryptCopy.h, src/main.cpp
suites: v0113d
state: finished

When the program was ended in the middle of decrypting a project (the power, or Android when it needs the memory), a folder with readable texts, its name with ".part" at the end, stayed in the chosen place. It is noted in the program's work folder now, and the next start takes it away. Only a folder with the note's own mark in it is removed, and the note of a drive that is not there is kept for 90 days.
