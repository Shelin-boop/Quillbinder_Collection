#include "core/Platform.h"

#include <QList>
#include "AppInfo.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#include <io.h>
#elif defined(Q_OS_UNIX) && !defined(Q_OS_LINUX)
#include <signal.h>
#endif

namespace qb {
namespace platform {

bool processAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
#if defined(Q_OS_LINUX)
    return QFile::exists(QStringLiteral("/proc/") + QString::number(pid));
#elif defined(Q_OS_WIN)
    HANDLE h = ::OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
    if (!h)
        return ::GetLastError() == ERROR_ACCESS_DENIED; // there, but not ours to look at
    const bool running = ::WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    ::CloseHandle(h);
    return running;
#else
    return ::kill(pid_t(pid), 0) == 0;
#endif
}

QStringList libraryPatterns()
{
#ifdef Q_OS_WIN
    return {QStringLiteral("*.dll")};
#else
    return {QStringLiteral("*.so")};
#endif
}

bool isLibraryFile(const QString &path)
{
#ifdef Q_OS_WIN
    return path.endsWith(QLatin1String(".dll"), Qt::CaseInsensitive);
#else
    return path.endsWith(QLatin1String(".so"));
#endif
}

QString programFileName()
{
#ifdef Q_OS_WIN
    return QStringLiteral(QB_APP_ID ".exe");
#else
    return QStringLiteral(QB_APP_ID);
#endif
}

#ifdef Q_OS_WIN
std::wstring winPath(const QString &path)
{
    QString p = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    if (p.startsWith(QLatin1String("\\\\?\\")) || p.startsWith(QLatin1String("\\\\.\\")))
        return p.toStdWString();
    if (p.startsWith(QLatin1String("\\\\")))
        p = QStringLiteral("\\\\?\\UNC\\") + p.mid(2);
    else
        p = QStringLiteral("\\\\?\\") + p;
    return p.toStdWString();
}

bool commitFile(int fd)
{
    if (fd < 0)
        return true;
    const HANDLE h = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    if (h == INVALID_HANDLE_VALUE)
        return false;
    if (::FlushFileBuffers(h))
        return true;
    const DWORD e = ::GetLastError();
    return e == ERROR_INVALID_FUNCTION || e == ERROR_NOT_SUPPORTED || e == ERROR_INVALID_PARAMETER || e == ERROR_CALL_NOT_IMPLEMENTED;
}
#endif

QString findProgram(const QString &name)
{
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
#ifdef Q_OS_WIN
    if (name == QLatin1String("soffice") || name == QLatin1String("libreoffice") || name == QLatin1String("lowriter"))
        for (const char *var : {"ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
            const QString base = qEnvironmentVariable(var);
            const QString exe = QDir::fromNativeSeparators(base) + QStringLiteral("/LibreOffice/program/soffice.exe");
            if (!base.isEmpty() && QFileInfo(exe).isExecutable())
                return exe;
        }
#endif
    return QString();
}

QString packagePlatform()
{
#ifdef Q_OS_WIN
    return QStringLiteral("windows-x64");
#elif defined(Q_OS_ANDROID)
    // A0 (2026-11-14): no update or add-on package is made for Android (one full APK); with a name of its own a
    // package made for Linux is refused instead of installed
#if defined(Q_PROCESSOR_X86_64)
    return QStringLiteral("android-x86_64"); // the emulated tablets of the checks (0.91.3)
#else
    return QStringLiteral("android-arm64");
#endif
#else
    return QStringLiteral("linux-x86_64");
#endif
}

QByteArray qpaWithAltGr(const QByteArray &current)
{
    if (current.isEmpty())
        return QByteArrayLiteral("windows:altgr");
    const int colon = current.indexOf(':');
    const QByteArray name = colon < 0 ? current : current.left(colon);
    if (name != "windows")
        return QByteArray();
    const QList<QByteArray> switches = colon < 0 ? QList<QByteArray>() : current.mid(colon + 1).split(',');
    if (switches.contains("altgr"))
        return QByteArray();
    if (colon < 0 || current.endsWith(':'))
        return name + ":altgr";
    return current + ",altgr";
}

} // namespace platform
} // namespace qb
