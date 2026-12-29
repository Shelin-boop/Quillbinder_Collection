kind: added
areas: other
files: tests/android/childlauncher.cpp, tests/android/childrun.cpp, tests/keys_fixture.h, tests/crashsafe/cs_hands.cpp, tests/crashsafe/cs_list.cpp, packaging/android/android-tests.sh
suites: v0113s
state: finished

On a tablet a suite can speak to its second processes through their standard input, so the suite with several devices (v0113s) runs there, too. The system test's case A-W11 uses the windows of the keys by finger and pen, wide and upright, with the on-screen keyboard open. A second process gets empty arguments and arguments with line breaks as they are, and a start of it that Android lost is asked for again.
