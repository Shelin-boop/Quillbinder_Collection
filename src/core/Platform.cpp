#include "core/Platform.h"

#include <QList>
#include "AppInfo.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>

#include <winsock2.h> // (before windows.h; ws2ipdef.h, the IPv6 tables, before iphlpapi.h)
#include <ws2ipdef.h>
#include <windows.h>
#include <iphlpapi.h>
#include <io.h>

namespace qb {
namespace platform {

bool processAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
    HANDLE h = ::OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
    if (!h)
        return ::GetLastError() == ERROR_ACCESS_DENIED; // there, but not ours to look at
    const bool running = ::WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    ::CloseHandle(h);
    return running;
}

QStringList libraryPatterns()
{
    return {QStringLiteral("*.dll")};
}

bool isLibraryFile(const QString &path)
{
    return path.endsWith(QLatin1String(".dll"), Qt::CaseInsensitive);
}

QString programFileName()
{
    return QStringLiteral(QB_APP_ID ".exe");
}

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

bool removeFile(const QString &path)
{
    for (int tries = 0;; ++tries) {
        if (QFile::remove(path))
            return true;
        if (tries >= 10)
            return false;
        // (why: asked once more by Windows' own function, whose error is not lost on the way)
        if (::DeleteFileW(winPath(path).c_str()))
            return true;
        if (::GetLastError() != ERROR_SHARING_VIOLATION)
            return false;
        ::Sleep(50);
    }
}

bool isLoadedFile(const QString &path)
{
    // (nothing is written: Windows refuses already to open a loaded file for writing, whatever sharing is offered)
    const HANDLE h = ::CreateFileW(winPath(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return ::GetLastError() == ERROR_SHARING_VIOLATION;
    ::CloseHandle(h);
    return false;
}

bool isNetworkHardware(int interfaceIndex)
{
    MIB_IF_ROW2 row = {};
    row.InterfaceIndex = NET_IFINDEX(interfaceIndex);
    return interfaceIndex > 0 && ::GetIfEntry2(&row) == NO_ERROR && row.InterfaceAndOperStatusFlags.HardwareInterface && row.InterfaceAndOperStatusFlags.ConnectorPresent
        && (row.Type == IF_TYPE_ETHERNET_CSMACD || row.Type == IF_TYPE_IEEE80211);
}

QString findProgram(const QString &name)
{
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
    if (name == QLatin1String("soffice") || name == QLatin1String("libreoffice") || name == QLatin1String("lowriter"))
        for (const char *var : {"ProgramFiles", "ProgramW6432", "ProgramFiles(x86)"}) {
            const QString base = qEnvironmentVariable(var);
            const QString exe = QDir::fromNativeSeparators(base) + QStringLiteral("/LibreOffice/program/soffice.exe");
            if (!base.isEmpty() && QFileInfo(exe).isExecutable())
                return exe;
        }
    return QString();
}

QString packagePlatform()
{
    return QStringLiteral("windows-x64");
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
