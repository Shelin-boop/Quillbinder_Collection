kind: changed
areas: other
files: tests/v1000b_tests.cpp, packaging/android/android-tests.sh
suites: v1000b, v019
state: finished

The suite v1000b copies the app's dictionaries out of the APK before it looks for the English one. The suites' runner switches Android's own crash messages off, as the system test does, and a failed suite's log names the window that has the focus.
