kind: changed
areas: other
files: tests/, packaging/android/android-tests.sh, packaging/android/android-system-test.sh, packaging/android/host-bridge.py
suites: v0700, v0902, v0930, v0106b, v0401, m14, ls9, v0990l, v0903, v0990n, m11, v0990h, v0913, v0650, audit1, v0904, v019, m10, v0100e, v061, v0100p
state: finished

The suites check what the tablet does: its tools run on the test machine, its data folder is the one its second processes use, its windows fill the screen, and its crash report, decoding list, interface choice and program updates are Android's. The desktop's cases (a second program process, the command line, SIGTERM, a sound server) are left out with a note, and the emulated tablet has a microphone with a silent input.
