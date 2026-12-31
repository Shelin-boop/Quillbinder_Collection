#include "core/PathSafety.h"
#include "core/Platform.h"

#include "core/collab/Gate.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <windows.h>

namespace qb {
namespace pathsafety {

bool isSafeId(const QString &id)
{
    if (id.isEmpty() || id.size() > 80)
        return false;
    for (const QChar c : id) {
        const ushort u = c.unicode();
        const bool ok = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '-' || u == '_';
        if (!ok)
            return false;
    }
    return true;
}

bool isSafeExtension(const QString &ext)
{
    if (ext.isEmpty() || ext.size() > 12)
        return false;
    for (const QChar c : ext) {
        const ushort u = c.unicode();
        if (!((u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')))
            return false;
    }
    return true;
}

bool isSafeRelative(const QString &rel)
{
    if (rel.isEmpty() || rel.startsWith(QLatin1Char('/')) || rel.contains(QLatin1Char('\\')) || rel.contains(QLatin1Char(':')))
        return false;
    for (const QChar c : rel)
        if (c.unicode() < 0x20)
            return false;
    const QStringList parts = rel.split(QLatin1Char('/'));
    for (int i = 0; i < parts.size(); ++i) {
        const QString &part = parts.at(i);
        // a folder entry of an archive ends with '/': its last part is empty
        if (part.isEmpty() && i == parts.size() - 1 && i > 0)
            continue;
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return false;
    }
    return true;
}

namespace {
// the absolute, clean path with the longest existing part's links resolved
QString resolved(const QString &path)
{
    QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    QString head = abs, tail;
    while (!head.isEmpty() && !QFileInfo::exists(head)) {
        const int slash = int(head.lastIndexOf(QLatin1Char('/')));
        if (slash <= 0)
            return abs;
        tail = head.mid(slash) + tail;
        head = head.left(slash);
    }
    const QString canon = QFileInfo(head).canonicalFilePath();
    return QDir::cleanPath((canon.isEmpty() ? head : canon) + tail);
}
} // namespace

bool isInside(const QString &path, const QString &folder)
{
    if (path.isEmpty() || folder.isEmpty())
        return false;
    const QString p = resolved(path), f = resolved(folder);
    return p == f || p.startsWith(f.endsWith(QLatin1Char('/')) ? f : f + QLatin1Char('/'));
}

bool removeTreeInside(const QString &dir, const QString &root)
{
    // 0.99.0 (Live Sync): a folder of a follower's project is not removed here: the removal is captured (collab/Gate.h)
    if (collab::gate().active()) {
        switch (collab::gate().removeTree(dir)) {
        case collab::Verdict::Captured:
            return true;
        case collab::Verdict::Refused:
            return false;
        case collab::Verdict::Pass:
            break;
        }
    }
    const QFileInfo fi(dir);
    if (isLink(fi))
        return removeLink(dir); // the link only (Windows 0.106.0, item 319: a junction too)
    if (!fi.exists())
        return true;
    if (!isInside(dir, root) || QDir::cleanPath(fi.absoluteFilePath()) == QDir::cleanPath(QFileInfo(root).absoluteFilePath()))
        return false;
    return removeTree(dir);
}

bool isLink(const QFileInfo &fi)
{
    return fi.isSymLink() || fi.isJunction();
}

bool removeLink(const QString &path)
{
    // a link to a folder (a junction, a folder's symbolic link) goes with RemoveDirectory, which takes the link and leaves
    // its folder; DeleteFile refuses it
    const std::wstring native = platform::winPath(path);   // (also past 260 characters)
    const DWORD attr = ::GetFileAttributesW(native.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
        return ::RemoveDirectoryW(native.c_str()) != 0;
    return QFile::remove(path);
}

QString realPath(const QString &path)
{
    const std::wstring native = platform::winPath(path);
    // (no access is asked for: a file that another program has open is no hindrance, and one that is only online is not fetched)
    const HANDLE h = ::CreateFileW(native.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        std::wstring name(32768, L'\0');
        const DWORD n = ::GetFinalPathNameByHandleW(h, name.data(), DWORD(name.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        ::CloseHandle(h);
        if (n > 0 && n < name.size())
            return QDir::fromNativeSeparators(QString::fromWCharArray(name.data(), int(n)));
    }
    return QFileInfo(path).canonicalFilePath();
}

bool removeTree(const QString &dir)
{
    const QFileInfo top(dir);
    if (isLink(top))
        return removeLink(dir);
    // (as QDir::removeRecursively: a path that is no folder, also a file, is left as it is, and that counts as done; found by
    // v0650, whose file in the way of an add-on's new folder must stay)
    if (!top.exists() || !top.isDir())
        return true;
    bool ok = true;
    const QFileInfoList entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &e : entries) {
        const QString p = e.absoluteFilePath();
        bool done;
        if (isLink(e)) {
            done = removeLink(p);
        } else if (e.isDir()) {
            done = removeTree(p);
        } else {
            done = platform::removeFile(p); // (Windows 0.112.0: also one that is being read at that moment)
            if (!done && !e.isWritable()) { // a read-only file (Windows refuses to delete it), as QDir::removeRecursively does
                QFile::setPermissions(p, e.permissions() | QFileDevice::WriteOwner | QFileDevice::WriteUser);
                done = QFile::remove(p);
            }
        }
        ok = ok && done;
    }
    return ok && QDir().rmdir(top.absoluteFilePath());
}

} // namespace pathsafety
} // namespace qb
