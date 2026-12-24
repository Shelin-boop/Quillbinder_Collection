kind: changed
areas: other
files: tests/crashsafe/cs_livesync.cpp, tests/crashsafe/driver.cpp
suites:
state: finished

The system test's Co-Op case S-F09 asks both tablets for their times again, for a second at most, and takes the answers that came back fastest, so its arrival times are less far off than before; the limits (1.5 s, the 0.5 s goal) are the same. It also writes down where the time goes: until the first tablet sends, and how long both programs were busy at a stretch. Nothing changes in the app.
