kind: changed
areas: other
files: tests/android/, tests/crashsafe/, packaging/android/android-system-test.sh
suites:
state: unfinished

The system test on the tablet tells a started program by its window and a kill by Android's record of it, since a tablet keeps no session markers, and gives the mouse's events to the window's own views, since Android 16 refuses an app's injected pointer events. Cases that expected a desktop's behavior on the tablet are corrected, and each case keeps the backtrace of a crash. The crash at a program's close and some Live Sync cases are still open.
