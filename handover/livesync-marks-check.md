kind: changed
areas: other
files: tests/crashsafe/cs_livesync.cpp
suites: 
state: finished

The system test's Live Sync case S-F01 waits up to half a minute for the marks in both binders ("Being edited on ..."): on a slow emulated tablet the connection was away at the one moment it looked, and came back by itself.
