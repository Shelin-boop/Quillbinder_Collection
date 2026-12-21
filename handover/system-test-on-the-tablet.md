kind: changed
areas: other
files: tests/android/, tests/crashsafe/, tests/m10_tests.cpp, packaging/android/android-system-test.sh, .github/workflows/android-system-test.yml
suites: m10
state: unfinished

The system test on the tablet tells a started program by its window and a kill by Android's record of it, since a tablet keeps no session markers, and sends keys and the mouse from inside the program whose window is in front, since Android 16 refuses the test app's input into another program and its injected mouse events. A misplaced mark in the test app made every second program crash at its normal end; that is fixed, and each case keeps the backtrace of a crash. Cases that expected a desktop's behavior on the tablet are corrected; some Live Sync cases are still open.
