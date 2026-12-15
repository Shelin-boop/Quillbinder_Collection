#pragma once
// Windows 0.106.0 (items 302, 303): the test build's stand-in for LD_PRELOAD on Windows. A test build (QB_TEST_SWITCHES) of
// the program and the system test's program load the libraries that QB_TEST_PRELOAD names (full paths, ";" between them) first
// thing in main(), and call each one's exported "qb_preload_init" when it has one: the driver of real programs (qbdriver.dll,
// tests/crashsafe/driver.cpp) and the file-fault hooks (qbfault.dll, tests/crashsafe/faultinject_win.cpp). The variable is
// passed on to the programs a program starts, as LD_PRELOAD is on Linux. A release build has no such code (Linux and Android:
// nothing at all; LD_PRELOAD does it there).

namespace qb {
namespace testpreload {

// loads what QB_TEST_PRELOAD names; nothing in a release build or on Linux and Android
void load();

} // namespace testpreload
} // namespace qb
