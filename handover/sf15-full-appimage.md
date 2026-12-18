kind: defect
areas: other
files: tools/get-wan-lib.sh, tools/run-crashsafe.sh, tests/crashsafe/cs_livesync.cpp, tests/crashsafe/cs_list.cpp
suites: 
state: finished

The helper that fetches Live Sync's internet library, the voice engine and the AI engine for tests now takes them out of the full AppImage, which is the only one a release publishes since 0.108.0, so the system test case S-F15 can run again. The system test's runner no longer prints an error when a display server removes its lock while the runner reads it.
