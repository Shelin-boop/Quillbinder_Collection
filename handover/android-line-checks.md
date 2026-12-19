kind: changed
areas: other
files: tests/version_lines_tests.py, tests/security_watch_tests.py, .github/workflows/release.yml
suites: verlines, secwatch, handover
state: finished

The checks of the version lines and of the security watch follow the Android line: Android's version leads in this code base, and its workflows start by hand only, as decided on 2026-12-17. The Linux release workflow still kept here lost an input for untested releases that no longer exist.
