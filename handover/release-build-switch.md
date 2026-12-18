kind: defect
areas: other
files: src/core/TestSwitches.h
suites: audit1
state: finished

The program built for release (without the test switches) compiles again: a test-only switch read with no place for its "ok"
answer did not compile there, which stopped the release build of 0.109.0 rc10. A check now compiles every form of the test
switches as a release build has them.
