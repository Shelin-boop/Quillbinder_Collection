kind: changed
areas: other
files: packaging/android/android-tests.sh
suites: relgate
state: finished

A suite that fails on an emulated tablet now keeps Android's log of its own run and its screenshots beside its log, on the run's ci/android-suites branch, so a failure that happens once (v018, item 291) can be looked into later. Android's log is emptied before each suite starts. Nothing changes in the app.
