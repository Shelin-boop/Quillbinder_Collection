// 0.112.0: faster backups. The files of a project are read and packed by several threads side by side, each file is opened once, and the
// ZIP file is written in the old order (Zip.cpp, addSources). Nothing of what keeps a backup safe may have changed by that:
//
//   content   the ZIP file is byte for byte the one that is written when the files are packed one after the other
//   aside     they are really read side by side, and each small file is opened once
//   memory    a slow drive does not make the packed files pile up in the memory
//   cancel    Cancel ends it at once and leaves nothing behind
//   unread    files that cannot be read, or that end too early
//   full      a drive that is full, or that breaks off, while the backup is written
//   restore   what comes back is what was there: both project formats, encrypted projects, encrypted backups
//
//   xvfb-run -a ./qb_v0112b_tests /tmp/shots        (QB_V0112B_PART=<content|aside|...>[,...] runs those parts)
// Exit code = number of failed checks.

#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/Zip.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "import/ScrivenerFormat.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMap>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QtEndian>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <sys/inotify.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace qb;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}

static QByteArray readAll(const QString &f)
{
    QFile file(f);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
static void writeAll(const QString &f, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(f).absolutePath());
    QFile file(f);
    if (file.open(QIODevice::WriteOnly))
        file.write(data);
}
static void setTime(const QString &f, const QDateTime &t)
{
    QFile file(f);
    if (file.open(QIODevice::ReadWrite))
        file.setFileTime(t, QFileDevice::FileModificationTime);
}
static void waitNextSecond()
{
    const qint64 s = QDateTime::currentSecsSinceEpoch();
    while (QDateTime::currentSecsSinceEpoch() == s)
        QTest::qWait(20);
}
static QByteArray noise(int bytes, quint32 seed)
{
    QByteArray b((bytes + 3) / 4 * 4, Qt::Uninitialized);
    QRandomGenerator r(seed);
    r.fillRange(reinterpret_cast<quint32 *>(b.data()), b.size() / 4);
    b.resize(bytes);
    return b;
}
static QByteArray prose(int bytes, quint32 seed)
{
    static const QList<QByteArray> words = {"harbor", "the", "and", "lantern", "of", "winter", "a", "she", "letter", "ship", "quiet", "was", "Größe", "rope"};
    QByteArray b;
    QRandomGenerator r(seed);
    while (b.size() < bytes)
        b += words.at(r.bounded(int(words.size()))) + (r.bounded(12) == 0 ? ".\n" : " ");
    b.resize(bytes);
    return b;
}

// ---- what is in a ZIP file, read here and not by the program's reader
struct Item {
    QString name;
    quint16 method = 0, time = 0, date = 0;
    quint64 packed = 0, size = 0;
};
static QList<Item> itemsOf(const QByteArray &z)
{
    QList<Item> out;
    const auto u16 = [&z](qsizetype p) { return qFromLittleEndian<quint16>(z.constData() + p); };
    const auto u32 = [&z](qsizetype p) { return qFromLittleEndian<quint32>(z.constData() + p); };
    const qsizetype end = z.size() - 22;
    if (end < 0 || u32(end) != 0x06054b50)
        return out;
    qsizetype p = u32(end + 16);
    for (int n = u16(end + 10); n > 0; --n) {
        if (p + 46 > z.size() || u32(p) != 0x02014b50)
            return {};
        Item i;
        i.method = u16(p + 10);
        i.time = u16(p + 12);
        i.date = u16(p + 14);
        i.packed = u32(p + 20);
        i.size = u32(p + 24);
        i.name = QString::fromUtf8(z.mid(p + 46, u16(p + 28)));
        out << i;
        p += 46 + u16(p + 28) + u16(p + 30) + u16(p + 32);
    }
    return out;
}
static QStringList namesOf(const QList<Item> &items)
{
    QStringList n;
    for (const Item &i : items)
        n << i.name;
    return n;
}

// the files of a folder in the order of a backup: a folder's own files by name, then those of its folders
static QStringList inOrder(const QString &dir)
{
    QStringList files, folders{dir};
    while (!folders.isEmpty()) {
        const QString d = folders.takeFirst();
        for (const QFileInfo &i : QDir(d).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name))
            (i.isDir() ? folders : files) << i.filePath();
    }
    return files;
}

// every file of a folder against those of another one: what differs ("" when nothing does)
static QString differences(const QString &from, const QString &to, const QStringList &leaveOut = {})
{
    QStringList bad;
    int seen = 0;
    for (const QString &f : inOrder(from)) {
        const QString rel = QDir(from).relativeFilePath(f);
        bool out = false;
        for (const QString &l : leaveOut)
            out = out || rel == l || (l.endsWith(QLatin1Char('/')) && rel.startsWith(l));
        if (out)
            continue;
        ++seen;
        if (!QFileInfo::exists(QDir(to).filePath(rel)) || readAll(f) != readAll(QDir(to).filePath(rel)))
            bad << rel;
    }
    return seen == 0 ? QStringLiteral("(no files)") : bad.join(QLatin1String(", "));
}
// what the walk of a backup leaves out on purpose
static const QStringList kNotPacked = {QStringLiteral("settings/lock"), QStringLiteral("settings/journal.json"), QStringLiteral("quillbinder.lock"),
                                       QStringLiteral("Files/quillbinder.lock")};

struct Book {
    QString folder, file, id;
};
static Book makeBook(const QString &parent, const QString &title, int scenes = 30)
{
    Book b;
    QString err;
    QDir().mkpath(parent);
    auto p = Project::create(parent, title, &err);
    if (!p) {
        check(false, QStringLiteral("(a project)"), err);
        return b;
    }
    for (int i = 0; i < scenes; ++i) {
        BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene %1").arg(i + 1));
        QTextCursor(p->docs()->text(it->id)).insertText(QString::fromUtf8(prose(3000 + i * 40, quint32(i))));
        QTextCursor(p->docs()->notes(it->id)).insertText(QStringLiteral("A note on scene %1.").arg(i + 1));
        it->synopsis = QStringLiteral("What happens in scene %1.").arg(i + 1);
        b.id = b.id.isEmpty() ? it->id : b.id;
    }
    if (!p->save(&err))
        check(false, QStringLiteral("(a project is saved)"), err);
    b.folder = p->folderPath();
    b.file = p->indexPath();
    return b;
}
static QStringList filesIn(const QString &dir) { return QDir(dir).entryList(QDir::Files | QDir::Hidden, QDir::Name); }

// ------------------------------------------------------------------------------------------------------------------ content
// a folder with every kind of file: tiny, small, just below and above the size that is packed in pieces, text, noise, pictures, encrypted
static void fill(const QString &dir)
{
    const QByteArray sealed = QByteArray("\xc1\x5e\x03", 3) + QByteArray("12345678") + '\x12'; // (how an encrypted file begins: vault::isSealedData)
    writeAll(dir + QStringLiteral("/empty.txt"), QByteArray());
    for (int n : {1, 12, 63, 64, 65, 66, 1000, 65535, 65536, 65537})
        writeAll(dir + QStringLiteral("/size/%1.md").arg(n), prose(n, quint32(n)));
    for (int i = 0; i < 260; ++i)
        writeAll(dir + QStringLiteral("/content/%1/text.md").arg(i, 4, 10, QLatin1Char('0')), prose(200 + 61 * i, quint32(i)));
    constexpr int M = 1024 * 1024;
    writeAll(dir + QStringLiteral("/large/below.txt"), prose(2 * M - 1, 1));
    writeAll(dir + QStringLiteral("/large/exact.txt"), prose(2 * M, 2));
    writeAll(dir + QStringLiteral("/large/above.txt"), prose(2 * M + 1, 3));
    writeAll(dir + QStringLiteral("/large/chapter.txt"), prose(5 * M + 17, 4));
    writeAll(dir + QStringLiteral("/large/film.mp4"), noise(3 * M, 5));
    writeAll(dir + QStringLiteral("/noise/small.bin"), noise(40000, 6)); // (does not get smaller: stored)
    writeAll(dir + QStringLiteral("/noise/picture.png"), prose(40000, 7)); // (named as a picture: stored without a try)
    writeAll(dir + QStringLiteral("/sealed/small.md"), sealed + prose(40000, 8)); // (would pack, but an encrypted file is stored)
    writeAll(dir + QStringLiteral("/sealed/large.md"), sealed + prose(3 * M, 9));
    writeAll(dir + QString::fromUtf8("/Übung/Straße 1.txt"), prose(5000, 10));
    writeAll(dir + QStringLiteral("/.hidden"), prose(500, 11));
    int n = 0;
    for (const QString &f : inOrder(dir))
        setTime(f, QDateTime(QDate(2001, 2, 3).addDays(n), QTime(4, 5, 6).addSecs(7 * n))), ++n;
    // not project data: stays out
    writeAll(dir + QStringLiteral("/settings/journal.json"), "x");
    writeAll(dir + QStringLiteral("/livesync/state.json"), "x");
}

static void contentPart(const QString &W)
{
    std::printf("== the ZIP file is the one it was\n");
    const QString dir = W + QStringLiteral("/content/source");
    fill(dir);
    QStringList expected;
    for (const QString &f : inOrder(dir))
        if (!f.contains(QLatin1String("/settings/")) && !f.contains(QLatin1String("/livesync/")))
            expected << f;

    // one after the other: small files from the memory, large ones in pieces
    const QString one = W + QStringLiteral("/content/one.zip"), many = W + QStringLiteral("/content/many.zip"), again = W + QStringLiteral("/content/again.zip");
    {
        ZipWriter zw(one);
        for (const QString &f : std::as_const(expected)) {
            const QString name = QStringLiteral("Book/") + QDir(dir).relativeFilePath(f);
            const bool pack = !f.endsWith(QLatin1String(".png")) && !f.endsWith(QLatin1String(".mp4")) && !f.contains(QLatin1String("/sealed/"));
            if (QFileInfo(f).size() > 2 * 1024 * 1024)
                zw.addFileFromDisk(name, f, pack);
            else
                zw.addFile(name, readAll(f), pack, QFileInfo(f).lastModified());
        }
        check(zw.close() && zw.errorString().isEmpty(), QStringLiteral("(files packed one after the other)"), zw.errorString());
    }
    std::atomic<qint64> bytes{0};
    std::atomic<bool> stop{false};
    for (const QString &to : {many, again}) {
        ZipWriter zw(to);
        if (to == many)
            zw.setProgress(&bytes, &stop);
        const bool ok = zw.addDirectory(dir, QStringLiteral("Book"));
        check(ok && zw.close() && zw.errorString().isEmpty() && zw.skipped().isEmpty(), QStringLiteral("a folder of %1 files is packed").arg(expected.size()), zw.errorString());
    }
    const QByteArray a = readAll(one), b = readAll(many);
    const QList<Item> items = itemsOf(b);
    check(!a.isEmpty() && a == b, QStringLiteral("side by side gives the same ZIP file, byte for byte, as one after the other (%1 bytes)").arg(b.size()), QString::number(a.size()));
    check(b == readAll(again), QStringLiteral("... and the same every time"));
    QStringList names;
    qint64 size = 0;
    for (const QString &f : std::as_const(expected)) {
        names << QStringLiteral("Book/") + QDir(dir).relativeFilePath(f);
        size += QFileInfo(f).size();
    }
    check(namesOf(items) == names, QStringLiteral("all files are in it, in the order of the folders"));
    check(bytes.load() == size, QStringLiteral("the progress counted every byte once"), QStringLiteral("%1 of %2").arg(bytes.load()).arg(size));
    QStringList wrong;
    const ZipReader zr(many);
    for (qsizetype i = 0; i < items.size() && i < expected.size(); ++i) {
        const QString f = expected.at(i);
        const QDateTime t = QFileInfo(f).lastModified();
        const Item &it = items.at(i);
        const bool stored = QFileInfo(f).size() <= 64 || f.contains(QLatin1String("/sealed/")) || f.contains(QLatin1String("/noise/")) || f.endsWith(QLatin1String(".mp4"));
        if (zr.fileData(it.name) != readAll(f) || it.method != (stored ? 0 : 8) || it.date != (((t.date().year() - 1980) << 9) | (t.date().month() << 5) | t.date().day())
            || it.time != ((t.time().hour() << 11) | (t.time().minute() << 5) | (t.time().second() / 2)))
            wrong << it.name;
    }
    check(items.size() == expected.size() && wrong.isEmpty(), QStringLiteral("every file has its bytes and its date; encrypted files, pictures and noise are stored as they are"), wrong.join(QLatin1String(", ")));
    QString why;
    check(ZipWriter::verify(many, &why) == expected.size(), QStringLiteral("the full check of the finished file finds nothing"), why);
    {
        // (few files: no threads are started for them)
        const QString few = W + QStringLiteral("/content/few");
        writeAll(few + QStringLiteral("/a.txt"), prose(9000, 1));
        writeAll(few + QStringLiteral("/b.txt"), prose(3000000, 2));
        const QString to = W + QStringLiteral("/content/few.zip"), none = W + QStringLiteral("/content/none.zip");
        ZipWriter zw(to), zn(none);
        QDir().mkpath(W + QStringLiteral("/content/nothing"));
        const bool ok = zw.addDirectory(few, QString()) && zw.close() && zn.addDirectory(W + QStringLiteral("/content/nothing"), QString()) && zn.close();
        check(ok && ZipReader(to).fileNames() == QStringList({"a.txt", "b.txt"}) && ZipReader(to).fileData(QStringLiteral("a.txt")) == prose(9000, 1)
                  && ZipReader(to).fileData(QStringLiteral("b.txt")) == prose(3000000, 2) && ZipReader(none).isValid() && ZipReader(none).fileNames().isEmpty(),
              QStringLiteral("two files, and a folder without any"));
    }
    {
        // another program writes on while the backup is made: each time some whole beginning of the file is in it
        const QString live = W + QStringLiteral("/content/live");
        for (int i = 0; i < 20; ++i)
            writeAll(live + QStringLiteral("/%1.txt").arg(i, 2, 10, QLatin1Char('0')), prose(2000, quint32(i)));
        const QString log = live + QStringLiteral("/10a.log");
        writeAll(log, "0000000\n");
        std::atomic<bool> end{false};
        std::unique_ptr<QThread> writer(QThread::create([&] {
            QFile f(log);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Unbuffered))
                return;
            for (int n = 1; !end && n < 400000; ++n)
                f.write(QByteArray::number(n).rightJustified(7, '0') + '\n');
        }));
        writer->start();
        int good = 0;
        qint64 last = 0;
        for (int i = 0; i < 25; ++i) {
            const QString to = W + QStringLiteral("/content/live%1.zip").arg(i);
            ZipWriter zw(to);
            if (!zw.addDirectory(live, QString()) || !zw.close() || !zw.skipped().isEmpty() || ZipWriter::verify(to) != 21)
                continue;
            const QByteArray got = ZipReader(to).fileData(QStringLiteral("10a.log"));
            if (got.size() >= last && readAll(log).startsWith(got))
                ++good;
            last = got.size();
        }
        end = true;
        writer->wait();
        check(good == 25 && last > 8, QStringLiteral("a file that grows while it is read does not harm the backup (%1 bytes at the end)").arg(last), QString::number(good));
    }
}

// -------------------------------------------------------------------------------------------------------------------- aside
static void asidePart(const QString &W)
{
    std::printf("== side by side, each file opened once\n");
    const QString dir = W + QStringLiteral("/aside/source");
    for (int i = 0; i < 40; ++i)
        writeAll(dir + QStringLiteral("/%1.md").arg(i), prose(3000, quint32(i)));
    writeAll(dir + QStringLiteral("/large.txt"), prose(3000000, 1));
    {
        const int fd = inotify_init1(IN_NONBLOCK);
        const bool works = fd >= 0 && inotify_add_watch(fd, QFile::encodeName(dir).constData(), IN_OPEN | IN_CLOSE) >= 0;
        ZipWriter zw(W + QStringLiteral("/aside/opened.zip"));
        const bool ok = zw.addDirectory(dir, QString()) && zw.close();
        QMap<QString, int> opened;
        alignas(inotify_event) char buf[32768];
        for (ssize_t n; works && (n = ::read(fd, buf, sizeof buf)) > 0;)
            for (ssize_t p = 0; p < n;) {
                const auto *e = reinterpret_cast<const inotify_event *>(buf + p);
                if (e->len > 0 && (e->mask & IN_OPEN) && !(e->mask & IN_ISDIR)) // (two openings without the closing between would come as one)
                    ++opened[QFile::decodeName(e->name)];
                p += ssize_t(sizeof(inotify_event)) + e->len;
            }
        if (fd >= 0)
            ::close(fd);
        int once = 0;
        for (auto it = opened.cbegin(); it != opened.cend(); ++it)
            once += it.key() != QLatin1String("large.txt") && it.value() == 1 ? 1 : 0;
        if (works)
            check(ok && once == 40 && opened.value(QStringLiteral("large.txt")) == 2,
                  QStringLiteral("each of 40 small files is opened once (a virus scanner looks into a file at each opening); a large one twice"),
                  QStringLiteral("%1 once, the large one %2 times").arg(once).arg(opened.value(QStringLiteral("large.txt"))));
        else
            std::printf("SKIP  (no inotify here)\n");
    }
    qputenv("QB_TEST_READ_DELAY", "50");
    QElapsedTimer t;
    t.start();
    ZipWriter zw(W + QStringLiteral("/aside/waited.zip"));
    const bool ok = zw.addDirectory(dir, QString()) && zw.close();
    const qint64 took = t.elapsed();
    qunsetenv("QB_TEST_READ_DELAY");
    check(ok && took < 1500, QStringLiteral("when each of 41 files makes its reader wait for 50 ms, the waiting does not add up to 2 s (%1 ms)").arg(took));
}

// ------------------------------------------------------------------------------------------------------------------- memory
// a drive that takes its time, and keeps nothing
class SlowDrive : public QIODevice
{
public:
    SlowDrive(int msPerMegabyte, const std::atomic<qint64> *read, qint64 *ahead) : m_ms(msPerMegabyte), m_read(read), m_ahead(ahead) {}

protected:
    qint64 readData(char *, qint64) override { return -1; }
    qint64 writeData(const char *, qint64 n) override
    {
        QThread::usleep(ulong(n * m_ms / 1000));
        m_written += n;
        *m_ahead = qMax(*m_ahead, m_read->load() - m_written); // (what was read and waits)
        return n;
    }

private:
    int m_ms;
    const std::atomic<qint64> *m_read;
    qint64 *m_ahead;
    qint64 m_written = 0;
};
static qint64 peakMemory() // KB
{
    for (const QByteArray &l : readAll(QStringLiteral("/proc/self/status")).split('\n'))
        if (l.startsWith("VmHWM:"))
            return l.mid(6).trimmed().split(' ').value(0).toLongLong();
    return 0;
}
static void memoryPart(const QString &W)
{
    std::printf("== the memory\n");
    const QString dir = W + QStringLiteral("/memory/source");
    QDir().mkpath(dir);
    for (int i = 0; i < 200; ++i) { // (files that take no room on the disk: 390 MB in all, stored as they are because of their names)
        QFile f(dir + QStringLiteral("/%1.png").arg(i));
        if (f.open(QIODevice::WriteOnly))
            f.resize(2 * 1024 * 1024 - 50000);
    }
    writeAll(QStringLiteral("/proc/self/clear_refs"), "5"); // (the highest use so far is forgotten)
    const qint64 before = peakMemory();
    std::atomic<qint64> bytes{0};
    std::atomic<bool> cancel{false};
    qint64 ahead = 0;
    ZipWriter zw(std::make_unique<SlowDrive>(5, &bytes, &ahead));
    zw.setProgress(&bytes, &cancel);
    const bool ok = zw.addDirectory(dir, QString()) && zw.close();
    const qint64 more = (peakMemory() - before) / 1024;
    check(ok && ahead < 45 * 1024 * 1024, QStringLiteral("390 MB of files on their way to a slow drive: never more than %1 MB were read and waited").arg(ahead / 1048576), zw.errorString());
    check(before > 0 && more < 100, QStringLiteral("... and the program took %1 MB more memory for it").arg(more));
}

// ------------------------------------------------------------------------------------------------------------------- cancel
static void cancelPart(const QString &W)
{
    std::printf("== Cancel\n");
    {
        const QString dir = W + QStringLiteral("/cancel/source");
        for (int i = 0; i < 400; ++i)
            writeAll(dir + QStringLiteral("/%1.md").arg(i), prose(500, quint32(i)));
        qputenv("QB_TEST_READ_DELAY", "50");
        std::atomic<qint64> bytes{0};
        std::atomic<bool> cancel{false};
        std::atomic<qint64> at{0};
        QElapsedTimer t;
        t.start();
        std::unique_ptr<QThread> writer(QThread::create([&] {
            while (bytes.load() < 5000)
                QThread::msleep(1);
            at = t.elapsed();
            cancel = true;
        }));
        writer->start();
        ZipWriter zw(W + QStringLiteral("/cancel/cut.zip"));
        zw.setProgress(&bytes, &cancel);
        const bool ok = zw.addDirectory(dir, QString());
        const qint64 took = t.elapsed();
        writer->wait();
        check(!ok && zw.cancelled() && zw.errorString().contains(QLatin1String("cancelled")) && took - at.load() < 1000,
              QStringLiteral("Cancel in the middle of 400 small files ends it (after %1 ms)").arg(took - at.load()), zw.errorString());
    }
    const Book b = makeBook(W + QStringLiteral("/cancel/projects"), QStringLiteral("Stopped"), 60);
    QString err, made, why;
    auto p = Project::open(b.file, &err);
    const QString dir = W + QStringLiteral("/cancel/backups");
    check(p && backup::backupProject(p.get(), dir, 1, &made, &err), QStringLiteral("(a first backup)"), err);
    waitNextSecond();
    const QStringList before = filesIn(dir);
    int calls = 0;
    backup::setProgressHandler([&calls](const QString &what, qint64 done, qint64, bool *stop) {
        if (!what.isEmpty() && done > 0 && ++calls == 1 && stop)
            *stop = true;
    });
    const bool ok = backup::backupProject(p.get(), dir, 1, &made, &why);
    backup::setProgressHandler(nullptr);
    qunsetenv("QB_TEST_READ_DELAY");
    const QStringList left = QDir(backup::workDirectory()).exists() ? QDir(backup::workFolderFor(dir)).entryList({QStringLiteral("*bak*")}, QDir::Files | QDir::Hidden) : QStringList();
    check(calls >= 1 && !ok && why.contains(QLatin1String("cancelled")) && filesIn(dir) == before && left.isEmpty(),
          QStringLiteral("a backup that is cancelled while its small files are packed leaves nothing behind, and the older one stays"),
          QStringLiteral("%1 | %2 | %3").arg(calls).arg(why, left.join(QLatin1String(", "))));
}

// ------------------------------------------------------------------------------------------------------------------- unread
static void unreadPart(const QString &W)
{
    std::printf("== files that cannot be read, or not to their end\n");
    const Book b = makeBook(W + QStringLiteral("/unread/projects"), QStringLiteral("Torn"));
    const QString dir = W + QStringLiteral("/unread/backups");
    QString err, first;
    auto p = Project::open(b.file, &err);
    check(p && backup::backupProject(p.get(), dir, 1, &first, &err) && err.isEmpty(), QStringLiteral("(a first backup)"), err);
    const QString text = QStringLiteral("content/") + b.id + QStringLiteral("/text.md");
    const QByteArray place = b.id.toLatin1() + "/text.md";
    struct Case {
        const char *name;
        QByteArray value;
        const char *what;
    };
    for (const Case &c : {Case{"QB_TEST_UNREADABLE", place, "a file that cannot be opened"}, Case{"QB_TEST_READ_ENDS", place + "|100|error", "a file whose reading fails in the middle"},
                          Case{"QB_TEST_READ_ENDS", place + "|0|error", "a file that can be opened and not read (a synced folder's file that is not here)"},
                          Case{"QB_TEST_READ_ENDS", place + "|100", "a file that ends too early, without an error"}}) {
        waitNextSecond();
        qputenv(c.name, c.value);
        QString made, why;
        const bool ok = backup::backupProject(p.get(), dir, 1, &made, &why);
        qunsetenv(c.name);
        const ZipReader zr(made);
        const QString root = QFileInfo(b.folder).fileName() + QLatin1Char('/');
        const QStringList names = zr.fileNames();
        QStringList rest = ZipReader(first).fileNames();
        rest.removeOne(root + text);
        check(ok && QFileInfo(made).fileName().endsWith(QLatin1String(" (incomplete).zip")) && why.contains(text) && names == rest && ZipWriter::verify(made) == names.size() && QFile::exists(first),
              QStringLiteral("%1: the rest is saved, the backup is named \"(incomplete)\", the message names the file, the older backup stays").arg(QLatin1String(c.what)),
              QStringLiteral("%1 | %2 | %3 | %4 files, %5 expected").arg(ok).arg(made, why).arg(names.size()).arg(rest.size()));
    }
    waitNextSecond();
    QString made, why;
    check(backup::backupProject(p.get(), dir, 1, &made, &why) && why.isEmpty() && filesIn(dir) == QStringList(QFileInfo(made).fileName()),
          QStringLiteral("when the file can be read again, a complete backup takes the place of the older ones"), why + filesIn(dir).join(QLatin1String(" | ")));

    // a large file is packed in pieces: when it breaks off, there is no backup, and the older one stays
    writeAll(b.folder + QStringLiteral("/content/") + b.id + QStringLiteral("/film.mp4"), noise(5000000, 1));
    const QString older = made;
    for (const Case &c : {Case{"QB_TEST_READ_ENDS", "/film.mp4|3000000|error", "breaks off with an error"}, Case{"QB_TEST_READ_ENDS", "/film.mp4|3000000", "ends too early, without an error"}}) {
        waitNextSecond();
        qputenv(c.name, c.value);
        QString out, reason;
        const bool ok = backup::backupProject(p.get(), dir, 1, &out, &reason);
        qunsetenv(c.name);
        const QStringList left = QDir(backup::workFolderFor(dir)).entryList({QStringLiteral("*bak*")}, QDir::Files | QDir::Hidden);
        check(!ok && reason.contains(QLatin1String("film.mp4")) && filesIn(dir) == QStringList(QFileInfo(older).fileName()) && left.isEmpty(),
              QStringLiteral("a large file that %1: the message names it, nothing half is left, the older backup stays").arg(QLatin1String(c.what)),
              reason + QLatin1String(" | ") + filesIn(dir).join(QLatin1String(" | ")) + left.join(QLatin1String(" | ")));
    }
}

// --------------------------------------------------------------------------------------------------------------------- full
// a drive with room for so many bytes
class SmallDrive : public QIODevice
{
public:
    explicit SmallDrive(qint64 room) : m_room(room) {}

protected:
    qint64 readData(char *, qint64) override { return -1; }
    qint64 writeData(const char *, qint64 n) override
    {
        if (m_room < n) {
            setErrorString(QStringLiteral("No space left on device"));
            return -1;
        }
        m_room -= n;
        return n;
    }

private:
    qint64 m_room;
};
static void fullPart(const QString &W)
{
    std::printf("== a full drive\n");
    const QString dir = W + QStringLiteral("/full/source");
    for (int i = 0; i < 300; ++i)
        writeAll(dir + QStringLiteral("/%1.md").arg(i, 3, 10, QLatin1Char('0')), noise(20000, quint32(i)));
    {
        std::atomic<qint64> bytes{0};
        std::atomic<bool> cancel{false};
        ZipWriter zw(std::make_unique<SmallDrive>(500000));
        zw.setProgress(&bytes, &cancel);
        const bool ok = zw.addDirectory(dir, QString());
        check(!ok && zw.errorString().contains(QLatin1String("No space left")) && !zw.cancelled() && bytes.load() < 2000000,
              QStringLiteral("the first write that fails ends it, with its reason, and the other files are not read any more"), QStringLiteral("%1 | %2").arg(zw.errorString()).arg(bytes.load()));
    }
    const Book b = makeBook(W + QStringLiteral("/full/projects"), QStringLiteral("Tight"));
    for (int i = 0; i < 100; ++i)
        writeAll(b.folder + QStringLiteral("/content/") + b.id + QStringLiteral("/extra%1.bin").arg(i), noise(20000, quint32(i)));
    const QString backups = W + QStringLiteral("/full/backups");
    QString err, first, made, why;
    auto p = Project::open(b.file, &err);
    check(p && backup::backupProject(p.get(), backups, 1, &first, &err), QStringLiteral("(a first backup)"), err);
    waitNextSecond();
    // no file can get larger than 1 MB: the system refuses to write on, as on a full drive
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit was{};
    getrlimit(RLIMIT_FSIZE, &was);
    rlimit tight = was;
    tight.rlim_cur = 1000000;
    setrlimit(RLIMIT_FSIZE, &tight);
    const bool ok = backup::backupProject(p.get(), backups, 1, &made, &why);
    setrlimit(RLIMIT_FSIZE, &was);
    const QStringList left = QDir(backup::workFolderFor(backups)).entryList({QStringLiteral("*bak*")}, QDir::Files | QDir::Hidden);
    check(!ok && why.contains(QString::fromLocal8Bit(std::strerror(EFBIG))) && filesIn(backups) == QStringList(QFileInfo(first).fileName()) && left.isEmpty(),
          QStringLiteral("a backup that the system does not let write on: the reason is told, nothing half is left, the older backup stays"), why + left.join(QLatin1String(" | ")));
    {
        // ... and when only the very last bytes do not fit (they wait in the memory until the file is closed)
        const QString one = W + QStringLiteral("/full/one"), to = W + QStringLiteral("/full/one.zip");
        writeAll(one + QStringLiteral("/a.txt"), prose(3000, 1));
        tight.rlim_cur = 100;
        ZipWriter zw(to);
        const bool added = zw.addDirectory(one, QString());
        setrlimit(RLIMIT_FSIZE, &tight);
        const bool closed = zw.close();
        setrlimit(RLIMIT_FSIZE, &was);
        check(added && !closed && zw.errorString().contains(QString::fromLocal8Bit(std::strerror(EFBIG))), QStringLiteral("a drive that is full at the last bytes: the reason is told, too"), zw.errorString());
    }
    check(backup::backupProject(p.get(), backups, 1, &made, &why) && filesIn(backups) == QStringList(QFileInfo(made).fileName()), QStringLiteral("with room again the next backup is made"), why);
}

// ------------------------------------------------------------------------------------------------------------------ restore
static void restorePart(const QString &W)
{
    std::printf("== what comes back\n");
    const Book b = makeBook(W + QStringLiteral("/restore/projects"), QStringLiteral("Kept"), 60);
    const QString backups = W + QStringLiteral("/restore/backups");
    QString err, made, file;
    {
        auto p = Project::open(b.file, &err);
        writeAll(b.folder + QStringLiteral("/content/") + b.id + QStringLiteral("/film.mp4"), noise(5000000, 1));
        check(p && backup::backupProject(p.get(), backups, 5, &made, &err) && err.isEmpty(), QStringLiteral("a backup of a project"), err);
        const QString out = W + QStringLiteral("/restore/unpacked");
        check(ZipReader(made).extractAll(out), QStringLiteral("... is unpacked"));
        const QString bad = differences(b.folder, out + QLatin1Char('/') + QFileInfo(b.folder).fileName(), kNotPacked);
        check(bad.isEmpty(), QStringLiteral("... and every file is the one of the project"), bad);
        const QString back = backup::restore(made, W + QStringLiteral("/restore/back"), &file, &err);
        auto r = Project::open(file, &err);
        check(!back.isEmpty() && r && r->docs()->text(b.id)->toPlainText() == p->docs()->text(b.id)->toPlainText() && !r->docs()->text(b.id)->isEmpty(),
              QStringLiteral("Restore From Backup gives a project that opens, with its text"), err);
    }
    {
        // the .scriv and its working copy go into one backup
        auto p = Project::open(b.file, &err);
        auto s = p ? scrivener::convertToScrivener(p.get(), W + QStringLiteral("/restore/Kept.scriv"), &err) : nullptr;
        check(s && !s->scrivenerPath.isEmpty(), QStringLiteral("(the project in Scrivener format)"), err);
        waitNextSecond();
        const QString out = W + QStringLiteral("/restore/unpacked-scriv");
        if (s && backup::backupProject(s.get(), backups, 5, &made, &err) && ZipReader(made).extractAll(out)) {
            const QString bad = differences(s->displayFolder(), out + QStringLiteral("/Kept.scriv"), kNotPacked);
            QString copy;
            for (const QString &f : inOrder(out))
                if (f.endsWith(QLatin1Char('/') + QFileInfo(s->indexPath()).fileName()))
                    copy = QFileInfo(f).absolutePath();
            const QString badCopy = copy.isEmpty() ? QStringLiteral("(no working copy)") : differences(s->folderPath(), copy, kNotPacked);
            check(bad.isEmpty() && badCopy.isEmpty(), QStringLiteral("a project in Scrivener format: every file of the .scriv and of the working copy is there, unchanged"),
                  bad + QLatin1String(" | ") + badCopy);
        } else {
            check(false, QStringLiteral("a project in Scrivener format is backed up"), err);
        }
    }
    if (!crypto::available()) {
        std::printf("SKIP  (this build has no encryption)\n");
        return;
    }
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const crypto::Recipients mine{ring.createKey(QStringLiteral("Test Writer"), "a passphrase of the writer"), ring.createKey(QStringLiteral("Test Recovery"), "a passphrase of the recovery"), {}};
    ring.unlock(mine.writer, "a passphrase of the writer");
    const Book e = makeBook(W + QStringLiteral("/restore/projects"), QStringLiteral("Locked"), 60);
    check(crypto::encryptFolder(e.folder, mine, {}, &err), QStringLiteral("(an encrypted project)"), err);
    auto p = Project::open(e.file, &err);
    waitNextSecond();
    const QString dir = W + QStringLiteral("/restore/locked"), zip = W + QStringLiteral("/restore/locked.zip"), out = W + QStringLiteral("/restore/unpacked-locked");
    if (!p || !backup::backupProject(p.get(), dir, 5, &made, &err)) {
        check(false, QStringLiteral("a backup of an encrypted project"), err);
        return;
    }
    check(made.endsWith(QLatin1String(".zip.gpg")) && ring.decryptFile(made, zip) == crypto::Error::None && ZipReader(zip).extractAll(out), QStringLiteral("a backup of an encrypted project opens with the key"));
    const QString bad = differences(e.folder, out + QLatin1Char('/') + QFileInfo(e.folder).fileName(), kNotPacked);
    int sealed = 0, packed = 0;
    for (const Item &i : itemsOf(readAll(zip)))
        if (i.name.endsWith(QLatin1String("/text.md"))) {
            ++sealed;
            packed += i.method != 0 ? 1 : 0;
        }
    check(bad.isEmpty() && sealed == 60 && packed == 0, QStringLiteral("... every file in it is the encrypted one of the project, and none was packed in vain"), QStringLiteral("%1 | %2 of %3").arg(bad).arg(packed).arg(sealed));
    // a torn file of an encrypted project counts as in a plain one
    waitNextSecond();
    qputenv("QB_TEST_READ_ENDS", e.id.toLatin1() + "/text.md|100");
    QString why;
    const bool ok = backup::backupProject(p.get(), dir, 5, &made, &why);
    qunsetenv("QB_TEST_READ_ENDS");
    check(ok && QFileInfo(made).fileName().endsWith(QLatin1String(" (incomplete).zip.gpg")) && why.contains(e.id), QStringLiteral("... and one that ends too early makes this backup incomplete as well"), made + QLatin1String(" | ") + why);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const QString H = home.path();
    qputenv("HOME", H.toUtf8());
    qputenv("XDG_CONFIG_HOME", (H + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (H + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (H + QLatin1String("/run")).toUtf8());
    QDir().mkpath(H + QLatin1String("/run"));
    QFile::setPermissions(H + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QGuiApplication app(argc, argv);

    const QStringList parts = qEnvironmentVariable("QB_V0112B_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto want = [&](const char *p) { return parts.isEmpty() || parts.contains(QLatin1String(p)); };
    if (want("content"))
        contentPart(H);
    if (want("aside"))
        asidePart(H);
    if (want("memory"))
        memoryPart(H);
    if (want("cancel"))
        cancelPart(H);
    if (want("unread"))
        unreadPart(H);
    if (want("full"))
        fullPart(H);
    if (want("restore"))
        restorePart(H);

    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/..");
    check(QString::fromUtf8(readAll(src + QStringLiteral("/docs/manual.md"))).contains(QLatin1String("several files at the same time"))
              && QString::fromUtf8(readAll(src + QStringLiteral("/docs/i18n/de/manual.md"))).contains(QLatin1String("mehrere Dateien gleichzeitig"))
              && QString::fromUtf8(readAll(src + QStringLiteral("/docs/CHANGES.md"))).contains(QLatin1String("**Backups are faster")),
          QStringLiteral("both manuals and docs/CHANGES.md tell of it"));

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
