// A link to a folder for the suites' checks of links on the way (Windows 0.100.0).
//
// On Linux QFile::link makes a symbolic link. On Windows it makes a shortcut (.lnk file), which leads nowhere for the file
// system; there makeFolderLink makes a symbolic link to the folder (allowed for administrators, as on the build machines,
// and with Developer Mode) and, where that is not allowed, a junction, which leads to the folder in the same way.
// makeJunction makes a junction on Windows (no right needed) and is false elsewhere.
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QString>

namespace qbtest {

#ifdef Q_OS_WIN
// cmd's mklink: /D a symbolic link to a folder, /J a junction (no Windows header in the suites)
inline bool mklink(const char *kind, const QString &target, const QString &link)
{
    QProcess p;
    p.setProgram(QStringLiteral("cmd.exe"));
    p.setNativeArguments(QStringLiteral("/c mklink %1 \"%2\" \"%3\"").arg(QLatin1String(kind), QDir::toNativeSeparators(link), QDir::toNativeSeparators(target)));
    p.start();
    return p.waitForFinished(20000) && p.exitCode() == 0 && QFileInfo::exists(link);
}
#endif

inline bool makeJunction(const QString &target, const QString &link)
{
#ifdef Q_OS_WIN
    return mklink("/J", target, link) && QFileInfo(link).isJunction();
#else
    Q_UNUSED(target);
    Q_UNUSED(link);
    return false;
#endif
}

inline bool makeFolderLink(const QString &target, const QString &link)
{
#ifdef Q_OS_WIN
    if (mklink("/D", target, link) && QFileInfo(link).isSymLink())
        return true;
    return makeJunction(target, link);
#else
    return QFile::link(target, link);
#endif
}

} // namespace qbtest
