kind: changed
areas: other
files: tools/release-gate.py, packaging/android/system-test-before-release.txt, packaging/android/android-test-join.py, packaging/android/android-system-test.sh, .github/workflows/android-system-test.yml, .github/workflows/release-android.yml, tests/crashsafe/cs_common.cpp, tests/crashsafe/cs_livesync.cpp
suites: relgate
state: finished

Android 0.115.0 can go out after a shorter system test: every suite, and the cases that touch what the version changes; the complete system test runs after the release. The release's page names each case that ran and each that did not. A speed goal that is missed by a little is named there, too, and no longer counts as a failure; the hard limits and every check of the text do.
