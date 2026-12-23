kind: changed
areas: other
files: tools/release-gate.py, tools/ci-branch.sh, tests/test-only-files.txt, packaging/android/android-test-join.py, .github/workflows/android-system-test.yml, .github/workflows/release-android.yml
suites: relgate
state: finished

A complete test run is asked for only when the software itself changed: a test case that was wrong is corrected and runs again alone, and the release takes the APK that was tested. Nothing changes in the app.
