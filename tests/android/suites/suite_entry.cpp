// The full test on Android (Android 0.100.0): a suite's entry in its library of the test app (tests/android/suites).
// The suite's main() is compiled as qb_suite_main (CMakeLists.txt); the app's launcher finds this C name.
int qb_suite_main(int argc, char **argv);

extern "C" __attribute__((visibility("default"))) int qb_suite_run(int argc, char **argv)
{
    return qb_suite_main(argc, argv);
}
