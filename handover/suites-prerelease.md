kind: changed
areas: other
files: .github/workflows/android-system-test.yml, tests/v050_tests.cpp
suites: v050
state: finished

A suites run started by hand writes its results to the pre-release android-suites, where the release's gate reads them; until now it wrote android-st, the system test's, so no suites result could reach the gate since the workflows start by hand only. What a run does (suites or the full system test) is now chosen when it is started, in its own queue, so both can run on the same source tree, as the release's gate needs.
