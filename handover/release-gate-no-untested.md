kind: removed
areas: other
files: .github/workflows/release-android.yml, .github/workflows/android-system-test.yml, tools/release-gate.py, packaging/android/android-system-test.sh
suites: relgate, v050
state: finished

The Android release can no longer be published untested: its "untested" switch is gone. Its gate asks for a full run of the suites and of the system test on Android 16 on the same source, and counts a case or suite that failed there as passed when it passed again alone on the same source, so that a few failing cases need no full run again.
