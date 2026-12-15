// The fault shim's child runs on every desktop system (Windows 0.106.0, item 301): Linux loads tests/faultshim.cpp through
// LD_PRELOAD, Windows tests/faultshim_win.cpp through QB_TEST_PRELOAD, which a test build loads first thing in main()
// (core/TestPreload.h: the suites that start such child runs call qb::testpreload::load() at the start of their main()).
#pragma once

#include "core/TestPreload.h"

#include <QDir>
#include <QString>

inline QString shimVariable()
{
#if defined(Q_OS_WIN) || defined(Q_OS_ANDROID)   // (Android 0.106.0: the suites app's own shim, core/TestPreload.cpp)
    return QStringLiteral("QB_TEST_PRELOAD");
#else
    return QStringLiteral("LD_PRELOAD");
#endif
}

#ifdef QB_FAULT_SHIM
#ifdef Q_OS_ANDROID
inline QString shimLibrary() { return QStringLiteral("faultshim"); }   // (the name of the shim's install function in the suites app)
#else
inline QString shimLibrary() { return QDir::toNativeSeparators(QStringLiteral(QB_FAULT_SHIM)); }
#endif
#endif

// the reason Qt and the system give for a full disk (Linux "No space left on device"; Windows, in English, ERROR_DISK_FULL)
inline QString diskFullText()
{
#ifdef Q_OS_WIN
    return QStringLiteral("There is not enough space on the disk");
#else
    return QStringLiteral("No space left on device");
#endif
}
