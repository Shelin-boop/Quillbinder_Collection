#pragma once
#include "AppInfo.h"
#ifdef Q_OS_WIN
#include "core/Launcher.h"
#endif
#if defined(Q_OS_WIN) || defined(Q_OS_ANDROID)
#include "core/TestSwitches.h"
#endif

#include <QDir>
#include <QStandardPaths>
#include <QString>
#ifdef Q_OS_ANDROID
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace qb {

// Per-user data folder: ~/.local/share/<AppName> (plugins, backups,
// templates, compile formats, dictionaries).
// Windows (port, W4b, 2026-11-12): portable, the folder "data" inside the program folder (the folder the writer unpacked
// the program into; an installed update runs from data\core\<version> and still names the built-in program's folder),
// so nothing lasting is written outside it. Test builds: QB_DATA_DIR points elsewhere, and Qt's test mode keeps the
// folder of the tests written before W4b (w3).
inline QString dataDir()
{
#ifdef Q_OS_WIN
    const QString forced = QB_TEST_ENV("QB_DATA_DIR");
    if (!forced.isEmpty())
        return QDir::cleanPath(QDir(QDir::fromNativeSeparators(forced)).absolutePath()); // compared with "/" and absolute
    if (!QStandardPaths::isTestModeEnabled())
        return launcher::appDir() + QLatin1String("/data");
#endif
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, items 341 to 344) a test build: QB_DATA_DIR, as on Windows; the system test's second processes have a data
    // folder each (a fresh home, a device of the Live Sync cases: tests/android/st_android.cpp). Nothing in a release build.
    const QString forced = QB_TEST_ENV("QB_DATA_DIR");
    if (!forced.isEmpty())
        return QDir::cleanPath(QDir(forced).absolutePath());
    // (Android 0.100.0, audit ANDROIDCODE-1, -2, -4) Android 9 and 10: Qt's "generic data" is the top of the shared storage,
    // which other apps with the storage permission can read and which this app can write only once the writer allowed
    // the access; the program's data (keys, the wallet, crash reports, the standard backups, the parts' markers) go to the
    // app's own private folder there, as Linux keeps them in the user's own folder. Android 11 and later: the app's own
    // folder in Android/data, as before (android/MobileFiles.cpp moves an Android 9 or 10 tablet's old folder once).
    if (QNativeInterface::QAndroidApplication::sdkVersion() < 30)
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QLatin1String("/" QB_APP_NAME);
#endif
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/" QB_APP_NAME);
}

} // namespace qb
