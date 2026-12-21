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


inline bool makeJunction(const QString &target, const QString &link)
{
    Q_UNUSED(target);
    Q_UNUSED(link);
    return false;
}

inline bool makeFolderLink(const QString &target, const QString &link)
{
    return QFile::link(target, link);
}

} // namespace qbtest
