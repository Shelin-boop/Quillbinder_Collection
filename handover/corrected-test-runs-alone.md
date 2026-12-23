kind: changed
areas: other
files: tools/release-gate.py, tools/ci-branch.sh, tests/test-only-files.txt, .github/workflows/linux.yml, .github/workflows/system-test.yml, .github/workflows/release.yml
suites: relgate
state: finished

A complete test run is asked for only when the software itself changed: a test case that was wrong is corrected and runs again alone. Nothing changes in the program.
