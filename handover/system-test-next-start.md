kind: changed
areas: other
files: tests/crashsafe/cs_sys_common.cpp, tests/crashsafe/cs_android.cpp, tests/crashsafe/cs_android2.cpp, tests/crashsafe/cs_new0100c.cpp
suites: relgate
state: finished

Five cases of the tablet's system test (an add-on, a real translation model, the small interface, a passphrase in the Android Keystore and a crash, each after a new start of the app) check their second half again: since 0.106.0 it ran without the first half's data and its result was not counted. Nothing changes in the app.
