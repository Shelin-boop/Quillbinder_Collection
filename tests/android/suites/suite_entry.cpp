// The full test on Android (Android 0.100.0): a suite's entry in its library of the test app (tests/android/suites).
// The suite's main() is compiled as qb_suite_main (CMakeLists.txt); the app's launcher finds this C name.
#include <QCoreApplication>

int qb_suite_main(int argc, char **argv);

extern "C" __attribute__((visibility("default"))) int qb_suite_run(int argc, char **argv)
{
    // as the program's main() and the system test's on Android: Qt's own dialogs (message boxes, file windows) and the menu
    // bar as a part of the window. Without them Qt hands both to Android, whose windows the suites cannot answer or see:
    // the first full run on the emulated tablet hung in 26 suites at a question, and the menu checks found no menus
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
    return qb_suite_main(argc, argv);
}
