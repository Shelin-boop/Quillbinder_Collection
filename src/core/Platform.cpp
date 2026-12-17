#include "core/Platform.h"

#include <QList>
#include "AppInfo.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>


namespace qb {
namespace platform {

bool processAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
    return QFile::exists(QStringLiteral("/proc/") + QString::number(pid));
}

QStringList libraryPatterns()
{
    return {QStringLiteral("*.so")};
}

bool isLibraryFile(const QString &path)
{
    return path.endsWith(QLatin1String(".so"));
}

QString programFileName()
{
    return QStringLiteral(QB_APP_ID);
}


QString findProgram(const QString &name)
{
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
    return QString();
}

QString packagePlatform()
{
    return QStringLiteral("linux-x86_64");
}

} // namespace platform
} // namespace qb
