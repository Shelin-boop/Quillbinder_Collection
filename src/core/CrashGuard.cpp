#include "core/CrashGuard.h"
// Linux (signals, backtraces, /proc). Windows: core/CrashGuardWin.cpp; other systems: core/CrashGuardOther.cpp;
// the list of reports and their headers: core/CrashGuardCommon.cpp.
// Android (A0, 2026-11-14) counts as "other" for now: Qt defines Q_OS_LINUX there too, but its C library has no
// <execinfo.h> before Android 13.
