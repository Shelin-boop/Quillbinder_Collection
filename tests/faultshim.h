// The fault shim's child runs on every desktop system (Windows 0.106.0, item 301): Linux loads tests/faultshim.cpp through
// LD_PRELOAD, Windows tests/faultshim_win.cpp through QB_TEST_PRELOAD, which a test build loads first thing in main()
// (core/TestPreload.h: the suites that start such child runs call qb::testpreload::load() at the start of their main()).
#pragma once

#include "core/TestPreload.h"

#include <QDir>
#include <QString>

inline QString shimVariable()
{
    return QStringLiteral("QB_TEST_PRELOAD");
}

#ifdef QB_FAULT_SHIM
inline QString shimLibrary() { return QStringLiteral("faultshim"); }   // (the name of the shim's install function in the suites app)
#endif

// the reason Qt and the system give for a full disk (Linux "No space left on device"; Windows, in English, ERROR_DISK_FULL)
inline QString diskFullText()
{
    return QStringLiteral("No space left on device");
}
