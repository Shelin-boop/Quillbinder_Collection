#include "SaveBatch.h"
#include "core/Platform.h"

#include "collab/Gate.h"

#include "FailureKind.h"
#include "PathSafety.h"
#include "SafeSave.h"
#include "SyncSafety.h"
#include "TestSwitches.h"
#include "crypto/Vault.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#ifdef Q_OS_UNIX
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <io.h>
#include <windows.h>
#endif

namespace qb {
namespace savebatch {

namespace {

Batch *g_current = nullptr;

QByteArray shaOfFile(const QString &path, bool *exists = nullptr)
{
    QFile f(path);
    if (exists)
        *exists = f.exists();
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f))
        return QByteArray();
    return h.result().toHex();
}

QByteArray shaOf(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); }

// the folder's entry of a renamed or new file reaches the disk (POSIX: the rename itself is in the folder).
// 0.93.0: the result is told. "This file system cannot sync" (EINVAL, ENOTSUP, EOPNOTSUPP, ENOSYS: as for files) is no
// error; any other error of the sync (EIO and the like) is: the drive reported it. `number` gets the error number then.
// 0.102.0 (item 187): a folder that cannot be opened (gone, no permission, too many open files) is an error too, and
// so are EBADF, EACCES and EPERM: nothing says then that the files are safe. A drive that answers a folder's sync with
// one of them already when the project opens is remembered as one that cannot sync folders (probeFolderSync).
QSet<quint64> g_noFolderSync;  // devices whose folders cannot be synced (probeFolderSync)
QMutex g_noFolderSyncLock;     // read by a backup's worker thread (syncDir), written by a project that opens meanwhile
QSet<QString> g_unsynced;      // folders whose checked sync failed and has not worked since
QMutex g_unsyncedLock;         // (the autosave's writer thread and a save in the window's thread)
std::function<void()> g_writeHold; // (for the checks) Batch::setWriteHold

// Why "cannot sync" counts as success and a real error does not: docs/design-decisions.md, entry 2.
bool cannotSync(int e)
{
    return e == EINVAL || e == ENOTSUP || e == EOPNOTSUPP || e == ENOSYS;
}

bool syncFolder(const QString &dir, int *number = nullptr, bool *notOpened = nullptr)
{
#ifdef Q_OS_UNIX
    const int fd = ::open(QFile::encodeName(dir).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        const int e = errno;
        if (cannotSync(e))
            return true;
        if (number)
            *number = e;
        if (notOpened)
            *notOpened = true;
        return false;
    }
    struct stat st;
    bool noSync = false;
    if (::fstat(fd, &st) == 0) {
        QMutexLocker lock(&g_noFolderSyncLock);
        noSync = g_noFolderSync.contains(quint64(st.st_dev));
    }
    if (noSync) {
        ::close(fd);
        return true;
    }
    bool ok = true;
    errno = 0;
    if (::fsync(fd) != 0 && !cannotSync(errno)) {
        if (number)
            *number = errno;
        ok = false;
    }
    errno = 0;
    if (::close(fd) != 0 && errno == EIO && ok) {
        if (number)
            *number = errno;
        ok = false;
    }
    return ok;
#else
    Q_UNUSED(dir);
    Q_UNUSED(number);
    Q_UNUSED(notOpened);
    return true;
#endif
}

// a folder whose sync failed before and that is gone since (its document was deleted): the nearest folder that is there
QString nearestFolder(QString dir)
{
    while (!dir.isEmpty() && !QFileInfo(dir).isDir()) {
        const QString up = QFileInfo(dir).absolutePath();
        if (up == dir)
            break;
        dir = up;
    }
    return dir;
}

// `source` (0.100.0, AU-25): when not empty, the content is copied from that file in pieces instead of taken from `data`
bool writeSyncedImpl(const QString &path, const QByteArray &data, const QString &source, QString *error)
{
    // the tests' switch for 0.92.0 (the kind of a failure): "<error number>|<the system's text>|<a part of the path>"
    // makes the write of such a file fail with that number and that text (a text in any language)
    const QStringList fake = QB_TEST_ENV("QB_TEST_WRITE_FAILS").split(QLatin1Char('|'));
    if (fake.size() == 3 && !fake.at(2).isEmpty() && path.contains(fake.at(2))) {
        failure::noteErrno(fake.at(0).toInt());
        if (error)
            *error = QObject::tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(path), fake.at(1));
        return false;
    }
    QFile f(path);
    errno = 0;
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
#ifdef Q_OS_WIN
        failure::noteWindowsError(failure::lastWindowsError());   // (Windows 0.106.0: Qt sets no errno there)
#endif
        failure::noteErrno(errno);   // 0.92.0: the kind of the failure beside its text (FailureKind.h)
        if (error)
            *error = QObject::tr("Cannot write %1: %2").arg(QDir::toNativeSeparators(path), f.errorString());
        return false;
    }
    errno = 0;
    bool ok = true;
    if (source.isEmpty()) {
        ok = f.write(data) == data.size();
    } else {
        QFile in(source);
        ok = in.open(QIODevice::ReadOnly);
        while (ok && !in.atEnd()) {
            const QByteArray piece = in.read(1 << 20);
            ok = !piece.isEmpty() && f.write(piece) == piece.size();
        }
        ok = ok && in.error() == QFileDevice::NoError;
    }
    ok = ok && f.flush();
    int number = ok ? 0 : errno;
#ifdef Q_OS_WIN
    unsigned long winError = ok ? 0 : failure::lastWindowsError();   // (Windows 0.106.0: right after the write that failed)
#endif
#ifdef Q_OS_UNIX
    if (ok && ::fsync(f.handle()) != 0 && errno != EINVAL && errno != ENOTSUP && errno != EOPNOTSUPP && errno != ENOSYS) {
        number = errno;
        ok = false;
    }
    if (ok) {
        const int copy = ::dup(f.handle());
        if (copy >= 0 && ::close(copy) != 0 && errno != EINTR) {
            number = errno;
            ok = false;
        }
    }
#elif defined(Q_OS_WIN)
    if (ok && !platform::commitFile(f.handle())) {
        winError = failure::lastWindowsError();
        ok = false;
    }
#endif
    const QString why = f.errorString();
    f.close();
    if (!ok || f.error() != QFileDevice::NoError) {
#ifdef Q_OS_WIN
        failure::noteWindowsError(winError);
#endif
        failure::noteErrno(number);
        if (failure::last() == failure::Kind::None && f.error() == QFileDevice::ResourceError)
            failure::note(failure::Kind::DiskFull);   // Qt's own kind for "no space left"
        QFile::remove(path);
        if (error)
            *error = QObject::tr("Cannot write %1: %2")
                         .arg(QDir::toNativeSeparators(path),
                              why.isEmpty() || why == QLatin1String("Unknown error") ? QObject::tr("the disk may be full") : why);
        return false;
    }
    return true;
}

// the journal written in the writer thread: replaced in one step and synced, as safesave::writeFile does for a file that is
// neither captured nor encrypted (the save checked both in the window's thread before it started the writer)
bool writeJournalPlain(const QString &path, const QByteArray &data, QString *error)
{
    QSaveFile f(path);
    errno = 0;
    bool ok = f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush();
    int number = ok ? 0 : errno;
#ifdef Q_OS_UNIX
    if (ok && ::fsync(f.handle()) != 0 && errno != EINVAL && errno != ENOTSUP && errno != EOPNOTSUPP && errno != ENOSYS) {
        number = errno;
        ok = false;
    }
#elif defined(Q_OS_WIN)
    if (ok && !platform::commitFile(f.handle()))
        ok = false;
#endif
    if (!ok) {
        failure::noteErrno(number);
        if (error)
            *error = f.errorString();
        f.cancelWriting();
        return false;
    }
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

QStringList g_keptAside; // temporary files of earlier saves that Batch::stage moved aside (told by the save)

// a file moved, or copied and removed (another file system)
bool moveAside(const QString &from, const QString &to)
{
    if (QFile::rename(from, to))
        return true;
    if (!QFile::copy(from, to))
        return false;
    if (QFile::remove(from))
        return true;
    QFile::remove(to);
    return false;
}

QString relativeTo(const QString &folder, const QString &path) { return QDir(folder).relativeFilePath(path); }

} // namespace

bool probeFolderSync(const QString &folder)
{
#ifdef Q_OS_UNIX
    int number = 0;
    bool notOpened = false;
    if (syncFolder(folder, &number, &notOpened))
        return true;
    if (notOpened)
        return false; // (item 187) that says nothing about what the drive can do
    struct stat st;
    if (::stat(QFile::encodeName(folder).constData(), &st) == 0) {
        QMutexLocker lock(&g_noFolderSyncLock);
        g_noFolderSync.insert(quint64(st.st_dev));
    }
    std::fprintf(stderr, "%s: the file system of %s answers a folder's sync with an error (%s); folder syncs there are not checked\n",
                 "Quillbinder", QFile::encodeName(folder).constData(), std::strerror(number));
    return false;
#else
    Q_UNUSED(folder);
    return true;
#endif
}

void syncDir(const QString &dir) { syncFolder(dir); }

bool syncDirChecked(const QString &dir, int *number) { return syncFolder(dir, number); }

QStringList takeKeptAside()
{
    const QStringList l = g_keptAside;
    g_keptAside.clear();
    return l;
}

bool isStaged(const QString &fileName) { return fileName.endsWith(QLatin1String(kStageSuffix)); }

int removeSaveLeftovers(const QString &folder, int minAge)
{
    static const QRegularExpression re(
        QStringLiteral("\\.(json|md|rtf|txt|html|xml|plist|comments|styles|indexes|scrivx|qbx)\\.[A-Za-z0-9]{6}$"),
        QRegularExpression::CaseInsensitiveOption);
    int removed = 0;
    const QDateTime limit = QDateTime::currentDateTime().addSecs(-minAge);
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        if (!re.match(fi.fileName()).hasMatch() || fi.lastModified() > limit)
            continue;
        if (QFile::remove(path))
            ++removed;
    }
    return removed;
}

bool replace(const QString &from, const QString &to)
{
#ifdef Q_OS_WIN
    // Windows 0.106.0 (the system test's S-F02): a file that a reader holds open for a moment (a QFile reading it, which shares
    // no deleting; the virus scanner looking at a new file) cannot be replaced then (ERROR_ACCESS_DENIED, ERROR_SHARING_VIOLATION):
    // a Live Sync follower's save stopped there. Tried again for up to 3 s; what still fails is noted with Windows' error.
    // (C-34: and with the \\?\ prefix, so that a path past 260 characters works, as Qt's file functions do it)
    const std::wstring f = platform::winPath(from), t = platform::winPath(to);
    DWORD e = 0;
    for (int n = 0; n < 60; ++n) {
        if (::MoveFileExW(f.c_str(), t.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        e = ::GetLastError();
        if (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION)
            break;
        ::Sleep(50);
    }
    qWarning("SaveBatch: %s was not put in place (Windows error %lu)", qPrintable(QDir::toNativeSeparators(to)), static_cast<unsigned long>(e));
    return false;
#else
    return ::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0;
#endif
}

// ------------------------------------------------------------------ batch

Batch::Batch(const QString &folder, const QString &journal) : m_folder(folder), m_journal(journal) {}

Batch::~Batch()
{
    if (!m_done)
        drop();
}

bool Batch::contains(const QString &target) const
{
    for (const collab::FileChange &c : m_captured)
        if (QDir::cleanPath(m_folder + QLatin1Char('/') + c.path) == QDir::cleanPath(target))
            return true;
    for (const Item &i : m_items)
        if (i.target == target)
            return true;
    return false;
}

bool Batch::stage(const QString &target, const QByteArray &data, const QString &title, const QString &place,
                  QString *error)
{
    return stageImpl(target, data, QString(), title, place, error, false);
}

// 0.100.0 (AU-25): a big file that is already on disk (Live Sync's received media) is copied in pieces, never held whole in memory;
// where the content has to pass through memory anyway (a shared project's capture, an encrypted folder) it is read whole as before
bool Batch::stageFile(const QString &target, const QString &source, const QString &title, const QString &place, QString *error,
                      bool asStored)
{
    // LIVESYNC-8: decided per path, not per process: inside the service's own work (ServiceScope) the gate passes, so a received
    // file is streamed also while a window of a shared project is open
    if (collab::gate().active() && collab::gate().decide(target).verdict != collab::Verdict::Pass) {
        QByteArray bytes;
        if (!vault::readFile(source, &bytes, error))
            return false;
        return stageImpl(target, bytes, QString(), title, place, error, asStored);
    }
    if (vault::seals(source)) {
        QByteArray bytes;
        if (!vault::readFile(source, &bytes, error))
            return false;
        return stageImpl(target, bytes, QString(), title, place, error, asStored);
    }
    // LIVESYNC-8: a plain file for an encrypted place is encrypted in pieces into the waiting file (stageImpl, sealFromFile)
    if (!asStored && vault::seals(target))
        return stageImpl(target, QByteArray(), source, title, place, error, false, true);
    return stageImpl(target, QByteArray(), source, title, place, error, true);
}

bool Batch::stageImpl(const QString &target, const QByteArray &data, const QString &source, const QString &title, const QString &place,
                      QString *error, bool asStored, bool sealFromFile)
{
    // 0.99.0 (Live Sync): a file of a follower's folder is kept as it is (plain), before any encryption, and handed to the
    // follower's capture by the commit; nothing waits on disk for it
    if (collab::gate().active()) {
        const collab::Gate::Decision d = collab::gate().decide(target);
        if (d.verdict == collab::Verdict::Refused) {
            collab::gate().write(target, data); // (counts it; aborts in strict mode)
            if (error)
                *error = QObject::tr("%1 is not part of a shared project's files and was not written.")
                             .arg(QDir::toNativeSeparators(target));
            return false;
        }
        if (d.verdict == collab::Verdict::Captured) {
            collab::FileChange c;
            c.kind = collab::FileChange::Put;
            c.path = d.relative;
            c.data = data;
            c.sha256 = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
            c.info = d.info;
            m_follower = d.follower;
            for (collab::FileChange &o : m_captured)
                if (o.path == c.path) {
                    o = c; // staged again in the same save: the newer content counts
                    return true;
                }
            m_captured << c;
            return true;
        }
    }
    // 0.99.0: a file of an encrypted project waits encrypted (core/crypto/Vault.h); the journal names the bytes on disk
    QByteArray onDisk = data;
    if (!asStored && source.isEmpty() && !vault::seal(target, onDisk, error))
        return false;
    Item item;
    item.target = target;
    item.staged = target + QLatin1String(kStageSuffix);
    item.title = title;
    item.place = place;
    // (a file encrypted from `source` is hashed after it was written: the waiting file holds the encrypted bytes)
    item.sha = source.isEmpty() ? shaOf(onDisk) : sealFromFile ? QByteArray() : shaOfFile(source);
    item.size = source.isEmpty() ? onDisk.size() : sealFromFile ? 0 : QFileInfo(source).size();
    bool exists = false;
    item.before = shaOfFile(target, &exists);
    QDir().mkpath(QFileInfo(target).absolutePath());
    // 0.93.0: a temporary file that is not this save's own (left by a journal that could not be set aside) is moved aside,
    // never written over or deleted
    if (!contains(target) && QFileInfo(item.staged).isFile()) {
        // 0.93.0: into settings/conflicts (the other kept versions' place), told once by the save (takeKeptAside)
        const QString dir = QFileInfo(m_journal).absolutePath() + QStringLiteral("/conflicts");
        QString rel = relativeTo(m_folder, target);
        rel.replace(QLatin1Char('/'), QLatin1String(" - "));
        QString aside = dir + QLatin1Char('/') + rel + QStringLiteral(" (temporary file of an earlier save ")
                        + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss")) + QLatin1Char(')');
        for (int n = 2; QFileInfo::exists(aside); ++n)
            aside = dir + QLatin1Char('/') + rel + QStringLiteral(" (temporary file of an earlier save %1)").arg(n);
        if (!QDir().mkpath(dir) || !moveAside(item.staged, aside)) {
            if (error)
                *error = QObject::tr("The file %1 of an earlier save is in the way and could not be moved aside.")
                             .arg(QDir::toNativeSeparators(item.staged));
            return false;
        }
        g_keptAside << aside;
    }
    if (sealFromFile) {
        // LIVESYNC-8: the encryption runs from file to file (the OpenPGP stream), never through a copy of the whole file in memory
        bool handled = false;
        if (!vault::sealFile(source, target, item.staged, error, &handled))
            return false;
        if (!handled) {
            if (error)
                *error = QObject::tr("%1 could not be encrypted.").arg(QDir::toNativeSeparators(target));
            return false;
        }
        item.sha = shaOfFile(item.staged);
        item.size = QFileInfo(item.staged).size();
    } else if (m_inMemory && source.isEmpty()) {
        // (the autosave: written by writeFiles(), in the writer thread)
        item.data = onDisk;
        item.pending = true;
        item.existed = exists;
        if (exists)
            item.perms = QFile::permissions(target);
    } else if (!writeSyncedImpl(item.staged, onDisk, source, error)) {
        return false;
    }
    if (exists && !item.pending)
        QFile::setPermissions(item.staged, QFile::permissions(target));
    for (Item &i : m_items)
        if (i.target == target) {
            i = item; // staged again in the same save: the newer content counts
            return true;
        }
    m_items << item;
    return true;
}

void Batch::after(std::function<void()> done)
{
    if (done)
        m_after << std::move(done);
}

void Batch::afterPlaced(std::function<void()> placed)
{
    if (placed)
        m_placedSteps << std::move(placed);
}

bool Batch::commit(QString *error)
{
    writeFiles();
    return finishCommit(error);
}

void Batch::setWriteHold(std::function<void()> hold) { g_writeHold = std::move(hold); }

// Everything here touches files only: it runs in the window's thread (commit) or in the autosave's writer thread
// (design decision 10). Its result goes to finishCommit() through the members.
void Batch::writeFiles()
{
    m_wrote = true;
    m_writeOk = false;
    m_writeError.clear();
    auto failed = [this](const QString &why) {
        m_writeError = why;
        m_writeKind = failure::last();
    };
    if (m_done) {
        m_writeOk = true;
        return;
    }
    if (g_writeHold)
        g_writeHold();
    // the waiting files kept in memory (setInMemory) are written and synced first
    for (Item &i : m_items) {
        if (!i.pending)
            continue;
        QString why;
        QDir().mkpath(QFileInfo(i.target).absolutePath());
        if (!writeSyncedImpl(i.staged, i.data, QString(), &why)) {
            drop();
            failed(why);
            return;
        }
        if (i.existed)
            QFile::setPermissions(i.staged, i.perms);
        i.pending = false;
        i.data = QByteArray();
    }
    bool journal = false;
    if (m_items.size() >= 2) {
        QJsonArray files;
        for (const Item &i : std::as_const(m_items)) {
            QJsonObject o;
            o.insert(QStringLiteral("file"), relativeTo(m_folder, i.target));
            o.insert(QStringLiteral("staged"), relativeTo(m_folder, i.staged));
            o.insert(QStringLiteral("sha256"), QString::fromLatin1(i.sha));
            o.insert(QStringLiteral("replaces"), QString::fromLatin1(i.before));
            o.insert(QStringLiteral("size"), double(i.size));
            if (!i.title.isEmpty())
                o.insert(QStringLiteral("title"), i.title);
            if (!i.place.isEmpty())
                o.insert(QStringLiteral("place"), i.place);
            files.append(o);
        }
        QJsonObject root;
        root.insert(QStringLiteral("what"), QStringLiteral("A save of Quillbinder in progress: the files below are written "
                                                         "beside their targets and then put in place. If this file is "
                                                         "still here, the next opening finishes the save."));
        root.insert(QStringLiteral("version"), 1);
        root.insert(QStringLiteral("device"), syncsafe::deviceName());
        root.insert(QStringLiteral("key"), syncsafe::machineKey());
        root.insert(QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        root.insert(QStringLiteral("files"), files);
        QDir().mkpath(QFileInfo(m_journal).absolutePath());
        // 0.70.0 (audit A U-10): the folders of the staged files reach the disk before the journal names them
        {
            QSet<QString> staged;
            for (const Item &i : std::as_const(m_items))
                staged.insert(QFileInfo(i.staged).absolutePath());
            for (const QString &d : std::as_const(staged)) {
                int n = 0;
                if (!syncFolder(d, &n)) { // 0.93.0: nothing is replaced yet: a clean failure
                    failure::noteErrno(n);
                    drop();
                    failed(QObject::tr("The drive reported an error when the folder %1 was synced (%2). Nothing was "
                                       "changed.")
                               .arg(QDir::toNativeSeparators(d), QString::fromLocal8Bit(std::strerror(n))));
                    return;
                }
            }
        }
        QString why;
        // (in the writer thread: no capture and no encryption apply to the journal, which the save checked)
        const QByteArray journalBytes = QJsonDocument(root).toJson();
        if (!(m_inMemory ? writeJournalPlain(m_journal, journalBytes, &why) : safesave::writeFile(m_journal, journalBytes, &why))) {
            drop();
            failed(QObject::tr("The save could not be started (its journal was not written): %1").arg(why));
            return;
        }
        {
            int n = 0;
            if (!syncFolder(QFileInfo(m_journal).absolutePath(), &n)) {
                QFile::remove(m_journal);
                failure::noteErrno(n);
                drop();
                failed(QObject::tr("The drive reported an error when the folder %1 was synced (%2). Nothing was "
                                   "changed.")
                           .arg(QDir::toNativeSeparators(QFileInfo(m_journal).absolutePath()), QString::fromLocal8Bit(std::strerror(n))));
                return;
            }
        }
        journal = true;
        m_journalWritten = true;
    }
    QSet<QString> dirs;
    for (const Item &i : std::as_const(m_items)) {
        if (!replace(i.staged, i.target)) {
            const QString why = journal ? QObject::tr("%1 could not be put in place; the journal of the save keeps it, and the "
                                                      "next save or opening finishes it.")
                                              .arg(QDir::toNativeSeparators(i.target))
                                        : QObject::tr("%1 could not be put in place.").arg(QDir::toNativeSeparators(i.target));
            if (!journal)
                drop();
            else
                m_done = true; // the temporary files stay for recover()
            failed(why);
            return;
        }
        dirs.insert(QFileInfo(i.target).absolutePath());
    }
    // 0.93.0: every file is in place: what records that (stamps, what was read, sha) runs in finishCommit(), whatever
    // the sync says
    m_placedAll = true;
    // 0.93.0: a folder that the drive could not sync (EIO and the like) keeps the journal: the files are in place, but
    // the drive has not said that they are safe. The save counts as failed (the changes stay marked as not saved) and
    // the next save or opening finishes it from the journal. Folders whose sync failed before are synced again at every
    // commit, also one with nothing to write: no "saved" without a checked sync.
    QSet<QString> toSync = dirs;
    const QString root = QDir::cleanPath(QFileInfo(m_folder).absoluteFilePath());
    {
        QMutexLocker lock(&g_unsyncedLock);
        const QSet<QString> before = g_unsynced;
        for (const QString &d : before) {
            if (!(QDir::cleanPath(d) == root || QDir::cleanPath(d).startsWith(root + QLatin1Char('/'))))
                continue;
            if (QFileInfo(d).isDir()) {
                toSync.insert(d);
                continue;
            }
            g_unsynced.remove(d); // the folder is gone: the folder above holds that
            toSync.insert(nearestFolder(d));
        }
    }
    int syncNumber = 0;
    QString syncedFolder;
    for (const QString &d : std::as_const(toSync)) {
        int n = 0;
        const bool synced = syncFolder(d, &n);
        QMutexLocker lock(&g_unsyncedLock);
        if (synced) {
            g_unsynced.remove(d);
        } else {
            g_unsynced.insert(d);
            if (syncedFolder.isEmpty()) {
                syncedFolder = d;
                syncNumber = n;
            }
        }
    }
    if (!syncedFolder.isEmpty()) {
        failure::noteErrno(syncNumber);
        m_done = true; // the journal (if any) and nothing else stays
        failed(QObject::tr("The drive reported an error when the folder %1 was synced (%2). The files of this save may "
                           "not have reached the disk safely.%3")
                   .arg(QDir::toNativeSeparators(syncedFolder), QString::fromLocal8Bit(std::strerror(syncNumber)),
                        journal ? QLatin1Char(' ') + QObject::tr("The journal of the save is kept, and the next save or "
                                                                 "opening finishes it.")
                                : QString()));
        return;
    }
    if (journal) {
        QFile::remove(m_journal);
        syncFolder(QFileInfo(m_journal).absolutePath());
        m_journalWritten = false;
    }
    m_done = true;
    m_writeOk = true;
    m_writeKind = failure::last();
}

bool Batch::finishCommit(QString *error, bool counts)
{
    if (!m_wrote)
        writeFiles();
    m_wrote = false;
    failure::note(m_writeKind); // (the kind the writer thread noted, for the save that tells the failure)
    // 0.99.0 (Live Sync): the files captured for a follower become one change set now that the save is complete
    // (closed when this commit ends, after the follow-up steps, which may remove a file of the other storage format)
    struct CloseSet {
        collab::Follower *f;
        ~CloseSet()
        {
            if (f)
                f->capture().flush();
        }
    } closeSet{nullptr};
    if (m_placedAll && m_follower && !m_captured.isEmpty()) {
        const QList<collab::FileChange> files = m_captured;
        m_captured.clear();
        m_follower->capture().add(files);
        closeSet.f = m_follower;
    }
    // 0.93.0: every file is in place: what records that (stamps, what was read, sha) runs now, whatever the sync said
    if (m_placedAll) {
        const auto steps = m_placedSteps;
        m_placedSteps.clear();
        for (const auto &f : steps)
            f();
    }
    if (!m_writeOk) {
        if (error)
            *error = m_writeError;
        m_after.clear();
        return false;
    }
    const auto steps = m_after;
    m_after.clear();
    if (counts)
        for (const auto &f : steps)
            f();
    return true;
}

void Batch::drop()
{
    if (!m_journalWritten) // else the journal names them: the next save or opening finishes them
        for (const Item &i : std::as_const(m_items))
            QFile::remove(i.staged);
    m_items.clear();
    m_captured.clear();
    m_after.clear();
    m_placedSteps.clear();
    m_done = true;
}

Batch *current() { return g_current; }

namespace {
struct Writer {
    const void *key;
    QString folder;
    std::function<void()> wait;
};
QList<Writer> g_writers; // (window's thread only)
} // namespace

void addWriter(const void *key, const QString &folder, std::function<void()> wait)
{
    removeWriter(key);
    g_writers << Writer{key, QDir::cleanPath(QFileInfo(folder).absoluteFilePath()), std::move(wait)};
}

void removeWriter(const void *key)
{
    for (int i = g_writers.size() - 1; i >= 0; --i)
        if (g_writers.at(i).key == key)
            g_writers.removeAt(i);
}

void waitForWrites(const QString &path)
{
    if (g_writers.isEmpty())
        return;
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QList<Writer> now = g_writers;
    for (const Writer &w : now)
        if (p == w.folder || p.startsWith(w.folder + QLatin1Char('/')))
            w.wait(); // (finishes that save; it removes itself)
}

Scope::Scope(Batch *b) : m_prev(g_current) { g_current = b; }
Scope::~Scope() { g_current = m_prev; }

bool put(const QString &path, const QByteArray &data, QString *error, const QString &title, const QString &place,
         std::function<void()> done, std::function<void()> placed)
{
    // a file of another project (a second window's save started from this one) is not this batch's
    Batch *b = current();
    if (b && !QDir::cleanPath(QFileInfo(path).absoluteFilePath()).startsWith(QDir::cleanPath(QFileInfo(b->folder()).absoluteFilePath()) + QLatin1Char('/')))
        b = nullptr;
    if (b) {
        if (!b->stage(path, data, title, place, error))
            return false;
        b->afterPlaced(std::move(placed));
        b->after(std::move(done));
        return true;
    }
    // a file of a project whose automatic save writes in its own thread now: that write ends first, so that this newer
    // content is not put in place before the older one
    waitForWrites(path);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QString why;
    if (!safesave::writeFile(path, data, &why)) {
        if (error)
            *error = QObject::tr("Cannot write %1").arg(why);
        return false;
    }
    if (placed)
        placed();
    if (done)
        done();
    return true;
}

// ------------------------------------------------------------------ recovery

QString Recovery::text() const
{
    QStringList parts;
    if (!finished.isEmpty())
        parts << QObject::tr("The last save of this project was cut off (the program ended, or the computer stopped). It "
                             "was finished now; these files were put in place:\n%1")
                     .arg(finished.join(QLatin1Char('\n')));
    if (!kept.isEmpty())
        parts << QObject::tr("These files had changed elsewhere since that save began, so they were not replaced; the "
                             "versions of the interrupted save are kept in settings/conflicts of the project folder:\n%1")
                     .arg(kept.join(QLatin1Char('\n')));
    if (!lost.isEmpty())
        parts << QObject::tr("These files of the interrupted save were not complete and are at their state before it:\n%1")
                     .arg(lost.join(QLatin1Char('\n')));
    if (dropped > 0 && finished.isEmpty() && kept.isEmpty() && lost.isEmpty())
        parts << QObject::tr("The last save of this project was cut off before it was complete. The project is as it was "
                             "at the save before; changes made after that save are not in it.");
    // 0.81.1 (audit of 0.81.0, F-03): told by what was found
    if (!unreadable.isEmpty()) {
        QString s = QObject::tr("The last save of this project was cut off, and its journal (the list of the files that save "
                                "was putting in place) cannot be read: %1. So it is not known which of its files were "
                                "already in place; none of them was put in place or deleted now.")
                        .arg(unreadable);
        if (keptFailed) {
            s += QLatin1Char(' ') + QObject::tr("The journal and the files of that save could not all be moved aside; what "
                                                "stayed is left in the project folder (the journal, and files whose names "
                                                "end in .qbstage).");
            if (keptFiles > 0)
                s += QLatin1Char(' ') + QObject::tr("%n file(s) of that save (was|were) moved into:\n%1", nullptr, keptFiles)
                                            .arg(QDir::toNativeSeparators(keptIn));
        }
        else
            s += QLatin1Char(' ') + QObject::tr("The journal and the %n file(s) that save had written beside their targets "
                                                "are kept in:\n%1", nullptr, keptFiles)
                                        .arg(QDir::toNativeSeparators(keptIn));
        s += QStringLiteral("\n\n") + QObject::tr("The documents are as they are on disk: some may be from that save and some "
                                                  "from the save before. Look at the documents you changed last; the kept "
                                                  "files hold the texts of that save and open in a text editor.");
        parts << s;
    }
    if (!syncFailed.isEmpty())
        parts << QObject::tr("The last save of this project was put in place, but the drive has not confirmed it: %1 The "
                             "journal of that save is kept; the program saves again once the drive answers.")
                     .arg(syncFailed);
    if (waiting()) {
        const QString who = otherDevice.isEmpty() ? QObject::tr("Another computer") : otherDevice;
        parts << QObject::tr("%1 began a save of this project at %2 that has not ended yet, or whose files are still "
                             "arriving through the sync folder. Nothing of that save was changed here, and this computer "
                             "does not save the project until that save is complete (it tries again by itself); your "
                             "changes stay in memory meanwhile. If %1 stopped during that save, this computer finishes it "
                             "15 minutes after it began.")
                     .arg(who, otherSince);
    }
    return parts.join(QStringLiteral("\n\n"));
}

namespace {

// a file moved, or copied and removed (another file system); false when it is still where it was
bool moveFile(const QString &from, const QString &to)
{
    // (tests: QB_TEST_FAIL_MOVE holds a part of the source's path: that move fails)
    const QString fake = QB_TEST_ENV("QB_TEST_FAIL_MOVE");
    if (!fake.isEmpty() && from.contains(fake))
        return false;
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (QFile::rename(from, to))
        return true;
    if (!QFile::copy(from, to))
        return false;
    if (QFile::remove(from))
        return true;
    QFile::remove(to);
    return false;
}

// 0.81.1 (F-03): a journal that cannot be read is kept, with every staged file of the project (under its target's
// name), in a folder of settings/conflicts; nothing is put in place and nothing is deleted
void keepUnreadable(Recovery &r, const QString &folder, const QString &journal, const QString &settingsDir)
{
    const QString when = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    const QString base = settingsDir + QStringLiteral("/conflicts/") + QObject::tr("unreadable save journal %1").arg(when);
    QString dir = base;
    for (int n = 2; QFileInfo::exists(dir); ++n)
        dir = base + QStringLiteral(" %1").arg(n);
    // the journal first: while it is there, its staged files are not taken for those of a save without a journal
    if (!QDir().mkpath(dir) || !moveFile(journal, dir + QStringLiteral("/journal.json"))) {
        r.keptFailed = true;
        return;
    }
    r.keptIn = dir;
    QStringList staged;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (isStaged(p) && !QDir::cleanPath(p).startsWith(QDir::cleanPath(dir) + QLatin1Char('/')))
            staged << p;
    }
    for (const QString &p : std::as_const(staged)) {
        QString rel = relativeTo(folder, p);
        rel.chop(int(qstrlen(kStageSuffix)));
        if (moveFile(p, dir + QLatin1Char('/') + rel))
            ++r.keptFiles;
        else
            r.keptFailed = true;
    }
    // 0.93.0: the journal goes back when a temporary file stayed behind: journal and files are then in one place, and no
    // save writes over them (the files are told by their names)
    // The folder stays (named in the notice) only when some files were moved into it; else it goes, so that every retry does
    // not add an empty one.
    if (r.keptFailed) {
        moveFile(dir + QStringLiteral("/journal.json"), journal);
        if (r.keptFiles == 0) {
            QDir().rmdir(dir);
            r.keptIn.clear();
        }
    }
    syncFolder(QFileInfo(journal).absolutePath());
}

} // namespace

Recovery recover(const QString &folder, const QString &journal, const QString &settingsDir)
{
    Recovery r;
    QSet<QString> handled;
    if (QFile::exists(journal)) {
        QFile f(journal);
        QJsonObject root;
        // 0.81.1 (audit of 0.81.0, F-03): a journal that cannot be read is not taken for an empty one (before, it was
        // deleted with every staged file of its save, and the notice said the project was as at the save before)
        QString unreadable;
        if (!f.open(QIODevice::ReadOnly)) {
            unreadable = f.errorString();
        } else {
            QJsonParseError pe;
            QByteArray bytes = f.readAll();
            // 0.99.0: the journal of an encrypted project is encrypted too
            QString sealWhy;
            const bool opened = f.error() == QFileDevice::NoError && vault::unseal(journal, bytes, &sealWhy);
            const QJsonDocument d = QJsonDocument::fromJson(bytes, &pe);
            if (f.error() != QFileDevice::NoError)
                unreadable = f.errorString();
            else if (!opened)
                unreadable = sealWhy;
            else if (pe.error != QJsonParseError::NoError)
                unreadable = QObject::tr("it is not complete or damaged (%1)").arg(pe.errorString());
            else if (!d.isObject() || !d.object().value(QStringLiteral("files")).isArray())
                unreadable = QObject::tr("it lists no files");
            else
                root = d.object();
        }
        f.close();
        if (!unreadable.isEmpty()) {
            r.unreadable = unreadable;
            keepUnreadable(r, folder, journal, settingsDir);
            return r;
        }
        // 0.81.1 (F-03): the journal of another computer (seen through a sync folder) is left alone while its save may
        // still be running there or its files arriving here; after kOtherSaveWait it is finished like one of this computer
        const QString key = root.value(QStringLiteral("key")).toString();
        const QString ours = syncsafe::machineKey();
        if (!key.isEmpty() && !ours.isEmpty() && key != ours) {
            QDateTime began = QDateTime::fromString(root.value(QStringLiteral("time")).toString(), Qt::ISODate);
            if (!began.isValid())
                began = QFileInfo(journal).lastModified();
            if (began.secsTo(QDateTime::currentDateTimeUtc()) < kOtherSaveWait) { // also when that computer's clock is ahead
                r.otherDevice = root.value(QStringLiteral("device")).toString();
                r.otherSince = began.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
                return r; // nothing touched, not even staged files without a journal: they may be that save's
            }
        }
        const QString when = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
        for (const QJsonValue &v : root.value(QStringLiteral("files")).toArray()) {
            const QJsonObject o = v.toObject();
            const QString rel = o.value(QStringLiteral("file")).toString();
            const QString stagedRel = o.value(QStringLiteral("staged")).toString();
            // a journal is data from the project folder: only files inside it, and only their own temporary name
            if (!pathsafety::isSafeRelative(rel) || stagedRel != rel + QLatin1String(kStageSuffix))
                continue;
            const QString target = QDir(folder).filePath(rel);
            const QString staged = QDir(folder).filePath(stagedRel);
            if (!pathsafety::isInside(target, folder))
                continue;
            handled.insert(QFileInfo(staged).absoluteFilePath());
            const QByteArray sha = o.value(QStringLiteral("sha256")).toString().toLatin1();
            const QByteArray before = o.value(QStringLiteral("replaces")).toString().toLatin1();
            QString name = o.value(QStringLiteral("title")).toString();
            const QString place = o.value(QStringLiteral("place")).toString();
            const QString label = (name.isEmpty() ? rel : name) + QStringLiteral(" (%1)").arg(place.isEmpty() ? rel : place);
            bool exists = false;
            const QByteArray now = shaOfFile(target, &exists);
            if (exists && now == sha) { // already in place before the cut
                QFile::remove(staged);
                continue;
            }
            if (!QFile::exists(staged) || shaOfFile(staged) != sha) {
                const bool gone = !QFile::exists(staged);
                QFile::remove(staged);
                // 0.93.0: a file that is gone and whose target is neither the old nor the new content was replaced
                // later (by something else): nothing of this save is lost then
                if (!gone || !exists || now == before)
                    r.lost << label;
                continue;
            }
            if (!exists || now == before) {
                if (replace(staged, target))
                    r.finished << label;
                else
                    r.lost << label;
                continue;
            }
            // the target changed since the save began (another computer through a sync folder): both stay
            const QString dir = settingsDir + QStringLiteral("/conflicts");
            QDir().mkpath(dir);
            // 0.99.0: in an encrypted project the copy is named by the file's place (the document's number), not by its title
            QString base = vault::placeOf(target).reads() ? QString(rel).replace(QLatin1Char('/'), QLatin1Char('-')).left(rel.lastIndexOf(QLatin1Char('.')))
                                                          : (name.isEmpty() ? QFileInfo(rel).completeBaseName() : name);
            for (const QChar c : {QLatin1Char('/'), QLatin1Char('\\'), QLatin1Char(':'), QLatin1Char('*'), QLatin1Char('?'),
                                  QLatin1Char('"'), QLatin1Char('<'), QLatin1Char('>'), QLatin1Char('|')})
                base.replace(c, QLatin1Char('-'));
            const QString ext = QFileInfo(rel).suffix();
            QString copy = dir + QLatin1Char('/') + base + QStringLiteral(" (interrupted save %1)").arg(when)
                           + (ext.isEmpty() ? QString() : QLatin1Char('.') + ext);
            for (int n = 2; QFileInfo::exists(copy); ++n)
                copy = dir + QLatin1Char('/') + base + QStringLiteral(" (interrupted save %1 %2)").arg(when).arg(n)
                       + (ext.isEmpty() ? QString() : QLatin1Char('.') + ext);
            if (QFile::rename(staged, copy) || (QFile::copy(staged, copy) && QFile::remove(staged)))
                r.kept << label;
            else
                r.lost << label;
        }
        // 0.93.0: while a folder still fails the checked sync, the journal stays (the files are in place, not yet safe)
        {
            const QString rootDir = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
            QSet<QString> unsynced;
            {
                QMutexLocker lock(&g_unsyncedLock);
                unsynced = g_unsynced;
            }
            for (const QString &d : std::as_const(unsynced)) {
                if (!(QDir::cleanPath(d) == rootDir || QDir::cleanPath(d).startsWith(rootDir + QLatin1Char('/'))))
                    continue;
                int n = 0;
                if (syncFolder(nearestFolder(d), &n)) {
                    QMutexLocker lock(&g_unsyncedLock);
                    g_unsynced.remove(d);
                } else {
                    r.syncFailed = QObject::tr("The drive still reports an error for the folder %1 (%2).")
                                       .arg(QDir::toNativeSeparators(d), QString::fromLocal8Bit(std::strerror(n)));
                    return r;
                }
            }
        }
        QFile::remove(journal);
        syncFolder(QFileInfo(journal).absolutePath());
    }
    // temporary files of a save without a journal: that save never began to land
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (!isStaged(p) || handled.contains(QFileInfo(p).absoluteFilePath()))
            continue;
        if (QFile::remove(p))
            ++r.dropped;
    }
    return r;
}

} // namespace savebatch
} // namespace qb
