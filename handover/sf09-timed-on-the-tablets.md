kind: changed
areas: other
files: tests/crashsafe/driver.cpp, tests/crashsafe/cs_livesync.cpp
suites: 
state: finished

The system test's Co-Op case S-F09 now times the live text on the tablets themselves: the test driver notes when each key was typed and when a word first showed in the other device's editor, on each program's own clock, so the case's own questions over the network no longer count as arrival time, and "1 s after Desk's last key" counts from the real last key. The first device now types a little more during the two "not your turn" steps, so they happen while it writes; the limits (1.5 s, the 0.5 s goal, the token after 5 s) are the same. Nothing changes in the app.
