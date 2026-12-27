kind: changed
areas: other
files: packaging/android/android-system-test.sh
suites: handover
state: finished

The system test looks whether Android made the app's own folder on the emulated tablet and installs the app again when it did not. Two tablets had an app without that folder on 2026-12-27, and every case there that starts a second program failed.
