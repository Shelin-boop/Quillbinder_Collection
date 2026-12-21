#pragma once
// The test apps' second processes on Android (Android 0.106.0, items 340 to 344; test builds only). A test starts a program as
// it does on Linux, with QProcess, but the program file it names is the launcher libqbchild.so (tests/android/childlauncher.cpp,
// a small program in the app's library folder, where Android lets an app start a file): the launcher asks the test's own process
// to start one of the app's four child activities (java/ChildActivity.java) in a process of its own, hands it its arguments and
// its environment through the slot's folder, passes on what it prints and a request to end, and ends with its exit code. So a
// QProcess of the test waits for, reads and ends the child as on Linux; plat::killHard and the like reach the child itself
// through childOf().
//
// The folder of the slots: <the app's own files>/qbchild (child-<n>/args.txt, pid, rc, out.log, launcher; start-<n> asks the
// test's process to start slot n; child-<n>.lock holds the launcher that has it).
#include <QString>
#include <QtGlobal>

#include <string>
#include <vector>

namespace qbchild {

// the folder of the slots, from the app's own package name (the process's name without ":child<n>")
std::string controlDir();
// "--qb-child <n>" among the arguments: n (1 to 4); 0: the app's own first process
int slotOf(int argc, char **argv);
// (a child) the lines of its slot's args.txt, which it takes (renamed args.used: a start Android repeats later finds none); its
// process number into "pid"; its output into "out.log". False: no arguments (a stale start): the caller ends at once.
bool takeArguments(int slot, std::vector<std::string> &lines);
// (a child, after its environment was set) a home of its own (HOME other than `ownHome`, the app's own, or XDG_CONFIG_HOME,
// XDG_DATA_HOME): its settings and its data there, as Linux places them by those variables (Android's own folders do not follow
// HOME; the program reads QB_DATA_DIR in a test build, core/Paths.h). The window is the child activity's (QT_QPA_PLATFORM goes);
// a program gets the driver of real programs (QB_CS_DRIVER, when the app carries tests/crashsafe/driver.cpp).
void adoptHome(const QByteArray &ownHome, bool program);
// (a child) its exit code into "rc", then the process ends
// this process's slot once it took its arguments (0: the app's own first process)
int ownSlot();
// its exit code to the slot, then the process ends. (Android 0.109.0) [[noreturn]] belongs here: it stood over ownSlot(), so the
// compiler left qb_android_ending empty (a function that never returns cannot give a slot) and every second process crashed at
// its normal end, writing to address 0 (S-F06, S-F07, X-17, X-18 ... of the full runs of 2026-12-19)
[[noreturn]] void end(int slot, int rc);
// (the test's own process) answers the launchers' start requests, in a thread of its own (the test's thread may wait in a
// QProcess meanwhile); sets QB_CHILD_CTL and QB_CHILD_LAUNCHER for the programs it starts
void startServer();
// the launcher's file (the app's library folder); empty before startServer()
QString launcherPath();
// a launcher's child (its process number), else `pid` itself
qint64 childOf(qint64 pid);

} // namespace qbchild
