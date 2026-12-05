// The full test on Android (Android 0.100.0): qbsuitebase, the program's libraries (qbui with qbcore) and its resources
// as one shared library of the test app, so that every suite's library uses the same copy (tests/android/suites).
extern "C" __attribute__((visibility("default"))) const char *qb_suite_base_name() { return "qbsuitebase"; }
