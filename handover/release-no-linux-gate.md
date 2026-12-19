kind: changed
areas: other
files: .github/workflows/release-android.yml, tests/v050_tests.cpp
suites: v050
state: finished

The Android release no longer needs a published Linux release of the same first two numbers: Linux is the master line and Android follows it, started by hand. The release text names no Linux release; it says that a tablet and a computer share a project when the first two numbers of their versions match.
