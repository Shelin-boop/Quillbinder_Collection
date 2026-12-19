kind: removed
areas: other
files: tests/crashsafe/wl_fake_input.cpp, tests/crashsafe/wl_fake_input.h, tests/crashsafe/cs_livesync.cpp, tests/crashsafe/cs_list.cpp
suites:
state: finished

The system test's two cases with a mouse and keys from outside the program (X-17, X-18) are the tablet's alone: their Linux path through KWin's virtual Wayland session and its fake input is gone, and they keep running on the tablet through the app's own test input.
