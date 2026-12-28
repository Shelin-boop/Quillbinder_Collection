// A measuring program (not part of Quillbinder): where the time of a backup goes. Uses the program's own library.
//   backup_probe make <folder> <documents> <words per document> <snapshots per document>
//   backup_probe run <project file or .scriv folder> <backup folder> <label>
#include "core/Backup.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/Snapshots.h"
#include "core/Zip.h"
#include "import/ScrivenerFormat.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLockFile>
#include <QRandomGenerator>
#include <QStorageInfo>
#include <QTextCursor>
#include <QTextDocument>
#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>
#include <zlib.h>

using namespace qb;

#ifdef _WIN32
#include "core/Platform.h"
static bool flushed(int fd) { return platform::commitFile(fd); }
#else
#include <unistd.h>
static bool flushed(int fd) { return ::fsync(fd) == 0; }
#endif

static double ms(const QElapsedTimer &t) { return t.nsecsElapsed() / 1e6; }
static void out(const QString &s)
{
    std::printf("%s\n", qPrintable(s));
    std::fflush(stdout);
}

static QString words(QRandomGenerator &r, int n)
{
    static QStringList list;
    if (list.isEmpty()) {
        const char *syl[] = {"ka", "ro", "ten", "mi", "sol", "ber", "an", "der", "lu", "vis", "pre", "hol", "ste", "ing", "er", "ma", "no", "qui", "let", "for"};
        for (int i = 0; i < 6000; ++i) {
            QString w;
            for (int k = 1 + r.bounded(4); k > 0; --k)
                w += QLatin1String(syl[r.bounded(20)]);
            list << w;
        }
    }
    QString t;
    for (int i = 0; i < n; ++i) {
        const double u = r.generateDouble();
        t += list.at(int(u * u * u * 5999)); // (some words are common, as in a language)
        t += i % 90 == 89 ? QStringLiteral(".\n") : i % 13 == 12 ? QStringLiteral(". ") : QStringLiteral(" ");
    }
    return t;
}

static int make(const QString &dir, int docs, int count, int snaps)
{
    QDir().mkpath(dir);
    QString err;
    QRandomGenerator r(20261228);
    auto p = Project::create(dir, QStringLiteral("Probe"), &err);
    if (!p) {
        out(err);
        return 1;
    }
    QStringList ids;
    BinderItem *ch = nullptr;
    for (int i = 0; i < docs; ++i) {
        if (i % 12 == 0)
            ch = p->model()->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Chapter %1").arg(i / 12 + 1));
        BinderItem *sc = p->model()->createItem(ch, -1, ItemType::Text, QStringLiteral("Scene %1").arg(i + 1));
        QTextCursor c(p->docs()->text(sc->id));
        c.insertText(words(r, count));
        sc->synopsis = words(r, 20);
        ids << sc->id;
    }
    if (!p->save(&err)) {
        out(err);
        return 1;
    }
    for (int s = 0; s < snaps; ++s)
        for (const QString &id : ids)
            snapshots::take(p.get(), id, QStringLiteral("Draft %1").arg(s + 1), &err);
    p->save(&err);
    scrivener::WriteReport rep;
    if (!scrivener::saveCopyAsScrivener(p.get(), dir + QStringLiteral("/Probe.scriv"), &rep, &err))
        out(QStringLiteral("scriv: ") + err);
    out(QStringLiteral("made ") + p->folderPath());
    return 0;
}

struct Tally {
    QStringList files;
    qint64 bytes = 0;
    int folders = 0;
};
static Tally tally(const QString &dir)
{
    Tally t;
    QDirIterator it(dir, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (it.fileInfo().isDir()) {
            ++t.folders;
        } else {
            t.files << it.filePath();
            t.bytes += it.fileInfo().size();
        }
    }
    return t;
}

// the parts of ZipWriter's work on each file, one by one
static void parts(const QStringList &files, const QString &label)
{
    QElapsedTimer t;
    auto each = [&](const char *what, auto &&f) {
        t.start();
        for (const QString &p : files)
            f(p);
        const double all = ms(t);
        out(QStringLiteral("  part  %1  %2 ms  (%3 ms a file)  [%4]").arg(QLatin1String(what), -44).arg(all, 8, 'f', 1).arg(all / qMax<qsizetype>(1, files.size()), 0, 'f', 3).arg(label));
    };
    each("open and close", [](const QString &p) { QFile f(p); (void)f.open(QIODevice::ReadOnly); });
    each("open, read 64 bytes, close (the look)", [](const QString &p) { QFile f(p); if (f.open(QIODevice::ReadOnly)) (void)f.read(64); });
    each("open, readAll, close", [](const QString &p) { QFile f(p); if (f.open(QIODevice::ReadOnly)) (void)f.readAll(); });
    each("open, read into a new 1 MB buffer, close", [](const QString &p) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly))
            return;
        QByteArray buf(1 << 20, Qt::Uninitialized);
        (void)f.read(buf.data(), buf.size());
    });
    QByteArray one(1 << 20, Qt::Uninitialized);
    each("open, read into one 1 MB buffer, close", [&one](const QString &p) { QFile f(p); if (f.open(QIODevice::ReadOnly)) (void)f.read(one.data(), one.size()); });
    each("QFileInfo lastModified", [](const QString &p) { (void)QFileInfo(p).lastModified().time(); });
    QByteArray o(1 << 20, Qt::Uninitialized);
    each("open, read, deflate", [&](const QString &p) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const qint64 n = f.read(one.data(), one.size());
        z_stream zs{};
        if (n <= 0 || deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
            return;
        zs.next_in = reinterpret_cast<Bytef *>(one.data());
        zs.avail_in = uInt(n);
        zs.next_out = reinterpret_cast<Bytef *>(o.data());
        zs.avail_out = uInt(o.size());
        deflate(&zs, Z_FINISH);
        deflateEnd(&zs);
    });
}

// other ways to pack the same files: each file opened once and read whole; the same by several threads (reading and packing side by side,
// written in order by one)
static void ways(const QStringList &files, const QString &backups, const QString &label)
{
    QElapsedTimer t;
    static const QStringList stored = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("zip")};
    for (int round = 1; round <= 2; ++round) {
        const QString one = backups + QStringLiteral("/in/once %1 %2.zip").arg(label).arg(round);
        t.start();
        {
            ZipWriter zw(one);
            for (const QString &p : files) {
                QFile f(p);
                if (!f.open(QIODevice::ReadOnly))
                    continue;
                zw.addFile(p.mid(3), f.readAll(), !stored.contains(QFileInfo(p).suffix().toLower()), f.fileTime(QFileDevice::FileModificationTime));
            }
            zw.close();
        }
        out(QStringLiteral("  way %1: each file opened once: %2 ms").arg(round).arg(ms(t), 0, 'f', 0));
        for (int threads : {2, 4, 8}) {
            t.start();
            std::atomic<int> next{0};
            struct Packed { QByteArray bytes; };
            std::vector<Packed> packed(size_t(files.size()));
            std::vector<std::thread> pool;
            for (int k = 0; k < threads; ++k)
                pool.emplace_back([&] {
                    for (int i = next++; i < files.size(); i = next++) {
                        QFile f(files.at(i));
                        if (f.open(QIODevice::ReadOnly))
                            packed[size_t(i)].bytes = qCompress(f.readAll(), 6);
                    }
                });
            for (std::thread &w : pool)
                w.join();
            QFile z(backups + QStringLiteral("/in/threads.bin"));
            (void)z.open(QIODevice::WriteOnly | QIODevice::Truncate);
            for (const Packed &q : packed)
                z.write(q.bytes);
            z.close();
            out(QStringLiteral("  way %1: read and packed by %2 threads (no ZIP, for the time only): %3 ms").arg(round).arg(threads).arg(ms(t), 0, 'f', 0));
        }
    }
}

// A trial of a faster packing: `threads` read and pack the files side by side, each file opened once and with buffers of the thread's own;
// one writes them in order, header and content in one go. Large files would go the old way (none here). The ZIP file is flushed, then
// checked by the program's own full check, as today.
static void le(QByteArray &b, quint64 v, int n) { for (int i = 0; i < n; ++i) b.append(char((v >> (8 * i)) & 0xff)); }
static QByteArray packTrial(const QList<QPair<QString, QString>> &roots, const QString &part, int threads, int *count)
{
    struct Job { QString path; QByteArray name; bool store = false; QByteArray data; quint32 crc = 0; quint64 size = 0; quint16 method = 0, time = 0, date = 0; bool ok = false; };
    std::vector<Job> jobs;
    for (const auto &r : roots) {
        const QDir base(r.first);
        for (const QString &f : tally(r.first).files) {
            const QString rel = base.relativeFilePath(f), suffix = QFileInfo(f).suffix().toLower();
            if (rel == QLatin1String("settings/lock") || rel.endsWith(QLatin1String("quillbinder.lock")))
                continue;
            Job j;
            j.path = f;
            j.name = (r.second + QLatin1Char('/') + rel).toUtf8();
            j.store = suffix == QLatin1String("png") || suffix == QLatin1String("jpg") || suffix == QLatin1String("zip");
            jobs.push_back(j);
        }
    }
    std::atomic<size_t> next{0};
    auto worker = [&] {
        QByteArray outBuf;
        z_stream zs{};
        deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        for (size_t i = next++; i < jobs.size(); i = next++) {
            Job &j = jobs[i];
            QFile f(j.path);
            if (!f.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
                continue;
            const qint64 told = f.size();
            QByteArray in = f.readAll();
            j.ok = f.error() == QFileDevice::NoError && in.size() == told;
            const QDateTime when = f.fileTime(QFileDevice::FileModificationTime);
            const QTime t = when.time();
            const QDate d = when.date();
            j.time = quint16((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
            j.date = quint16(((qMax(1980, d.year()) - 1980) << 9) | (d.month() << 5) | d.day());
            j.crc = quint32(crc32(crc32(0L, Z_NULL, 0), reinterpret_cast<const Bytef *>(in.constData()), uInt(in.size())));
            j.size = quint64(in.size());
            if (!j.store && in.size() > 64) {
                deflateReset(&zs);
                const qsizetype bound = qsizetype(deflateBound(&zs, uLong(in.size())));
                if (outBuf.size() < bound)
                    outBuf.resize(bound);
                zs.next_in = reinterpret_cast<Bytef *>(in.data());
                zs.avail_in = uInt(in.size());
                zs.next_out = reinterpret_cast<Bytef *>(outBuf.data());
                zs.avail_out = uInt(outBuf.size());
                if (deflate(&zs, Z_FINISH) == Z_STREAM_END) {
                    j.method = 8;
                    j.data = QByteArray(outBuf.constData(), qsizetype(zs.total_out));
                }
            }
            if (j.method == 0)
                j.data = in;
        }
        deflateEnd(&zs);
    };
    std::vector<std::thread> pool;
    for (int k = 0; k < threads; ++k)
        pool.emplace_back(worker);
    for (std::thread &t : pool)
        t.join();
    QFile z(part);
    if (!z.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return "not opened";
    QByteArray cd;
    qint64 at = 0;
    for (const Job &j : jobs) {
        if (!j.ok)
            return "a file could not be read";
        QByteArray common;
        le(common, 0x0800, 2); le(common, j.method, 2); le(common, j.time, 2); le(common, j.date, 2); le(common, j.crc, 4);
        le(common, quint64(j.data.size()), 4); le(common, j.size, 4); le(common, quint64(j.name.size()), 2); le(common, 0, 2);
        QByteArray h;
        le(h, 0x04034b50, 4); le(h, 20, 2);
        h += common + j.name;
        le(cd, 0x02014b50, 4); le(cd, 20, 2); le(cd, 20, 2);
        cd += common;
        le(cd, 0, 2); le(cd, 0, 2); le(cd, 0, 2); le(cd, 0, 4); le(cd, quint64(at), 4);
        cd += j.name;
        if (z.write(h) != h.size() || z.write(j.data) != j.data.size())
            return "not written";
        at += h.size() + j.data.size();
    }
    QByteArray end;
    le(end, 0x06054b50, 4); le(end, 0, 4); le(end, jobs.size(), 2); le(end, jobs.size(), 2); le(end, quint64(cd.size()), 4); le(end, quint64(at), 4); le(end, 0, 2);
    if (z.write(cd) != cd.size() || z.write(end) != end.size() || !z.flush() || !flushed(z.handle()))
        return "not written";
    *count = int(jobs.size());
    return QByteArray();
}

static void trial(const QString &display, const QString &working, const QString &backups, const QString &label)
{
    QList<QPair<QString, QString>> roots{{display, QStringLiteral("p")}};
    if (!working.isEmpty())
        roots.append({working, QStringLiteral("w")});
    for (int threads : {1, 2, 4}) {
        for (int round = 1; round <= 2; ++round) {
            QElapsedTimer t;
            const QString part = backups + QStringLiteral("/work/trial.zip.part"), staged = part.chopped(5);
            const QString target = backups + QStringLiteral("/in/trial %1 %2 %3.zip").arg(label).arg(threads).arg(round);
            int count = 0;
            t.start();
            const QByteArray bad = packTrial(roots, part, threads, &count);
            const double tPack = ms(t);
            QString err;
            const qint64 entries = bad.isEmpty() ? ZipWriter::verify(part, &err) : -1;
            const double tVerify = ms(t) - tPack;
            const bool moved = entries >= 0 && savebatch::replace(part, staged) && savebatch::replace(staged, target);
            const double all = ms(t);
            // (not timed) every file of the project against what came back out of the ZIP file
            int differ = 0;
            {
                ZipReader zr(target);
                for (const auto &r : roots)
                    for (const QString &f : tally(r.first).files) {
                        const QString rel = QDir(r.first).relativeFilePath(f);
                        if (rel == QLatin1String("settings/lock") || rel.endsWith(QLatin1String("quillbinder.lock")))
                            continue;
                        QFile in(f);
                        if (!in.open(QIODevice::ReadOnly) || in.readAll() != zr.fileData(r.second + QLatin1Char('/') + rel))
                            ++differ;
                    }
            }
            out(QStringLiteral("  TRIAL %1 thread(s), round %2: pack and flush %3, full check %4, all %5 ms; %6 entries, %7 MB, %8 file(s) differ %9%10")
                    .arg(threads).arg(round).arg(tPack, 0, 'f', 0).arg(tVerify, 0, 'f', 0).arg(all, 0, 'f', 0).arg(entries).arg(QFileInfo(target).size() / 1e6, 0, 'f', 2)
                    .arg(differ).arg(QString::fromLatin1(bad), moved ? QString() : QStringLiteral(" NOT MOVED")));
        }
    }
}

static int run(const QString &what, const QString &backups, const QString &label)
{
    QElapsedTimer t;
    QString err;
    std::unique_ptr<Project> p;
    t.start();
    if (scrivener::isScrivenerPath(what))
        p = std::move(scrivener::open(what, &err).project);
    else
        p = Project::open(what, &err);
    if (!p) {
        out(QStringLiteral("not opened: ") + err);
        return 1;
    }
    out(QStringLiteral("== %1: opened in %2 ms").arg(label).arg(ms(t), 0, 'f', 0));
    const QString display = p->displayFolder();
    const QString working = p->scrivenerPath.isEmpty() ? QString() : p->folderPath();
    if (label.startsWith(QLatin1String("cold"))) { // files the scanner has not seen: the first backup, then the next ones; nothing else first
        for (int n = 1; n <= 3; ++n) {
            QString made, e;
            t.start();
            const bool ok = backup::backupProject(p.get(), backups + QStringLiteral("/real"), 5, &made, &e);
            out(QStringLiteral("  the program's whole backup, number %1: %2 ms %3").arg(n).arg(ms(t), 0, 'f', 0).arg(ok ? QString() : e));
        }
        return 0;
    }
    Tally a = tally(display), b = working.isEmpty() ? Tally() : tally(working);
    out(QStringLiteral("  project: %1 files, %2 folders, %3 MB; working copy: %4 files, %5 folders, %6 MB")
            .arg(a.files.size()).arg(a.folders).arg(a.bytes / 1e6, 0, 'f', 1).arg(b.files.size()).arg(b.folders).arg(b.bytes / 1e6, 0, 'f', 1));
    for (int round = 1; round <= 3; ++round) {
        // the pieces, in the order of backupProject
        const QString work = backups + QStringLiteral("/work");
        QDir().mkpath(work);
        QDir().mkpath(backups + QStringLiteral("/in"));
        const QString part = work + QStringLiteral("/probe %1.zip.part").arg(round);
        double tSave, tWalk, tSpace, tLock, tPack, tClose, tVerify, tMove1, tMove2;
        t.start();
        p->save(&err);
        tSave = ms(t);
        t.start();
        (void)tally(display);
        if (!working.isEmpty())
            (void)tally(working);
        tWalk = ms(t);
        t.start();
        (void)backup::spaceAt(work);
        (void)backup::spaceAt(backups);
        tSpace = ms(t);
        t.start();
        {
            QLockFile l(work + QStringLiteral("/put.lock"));
            l.setStaleLockTime(0);
            l.tryLock(50);
            tLock = ms(t);
        }
        std::atomic<qint64> done{0};
        std::atomic<bool> cancel{false};
        {
            ZipWriter zw(part);
            zw.setProgress(&done, &cancel);
            t.start();
            zw.addDirectory(display, QStringLiteral("p"));
            if (!working.isEmpty())
                zw.addDirectory(working, QStringLiteral("w"));
            tPack = ms(t);
            t.start();
            zw.close();
            tClose = ms(t);
        }
        t.start();
        const qint64 entries = ZipWriter::verify(part, &err);
        tVerify = ms(t);
        const QString staged = part.chopped(5), target = backups + QStringLiteral("/in/probe %1 %2.zip").arg(label).arg(round);
        t.start();
        const bool m1 = savebatch::replace(part, staged);
        tMove1 = ms(t);
        t.start();
        const bool m2 = savebatch::replace(staged, target);
        tMove2 = ms(t);
        out(QStringLiteral("  round %1: save %2, walk %3, space %4, lock %5, PACK %6, close and flush %7, VERIFY %8, rename %9, put in place %10 ms; %11 entries, %12 MB%13")
                .arg(round).arg(tSave, 0, 'f', 1).arg(tWalk, 0, 'f', 1).arg(tSpace, 0, 'f', 1).arg(tLock, 0, 'f', 1).arg(tPack, 0, 'f', 0).arg(tClose, 0, 'f', 1)
                .arg(tVerify, 0, 'f', 0).arg(tMove1, 0, 'f', 1).arg(tMove2, 0, 'f', 1).arg(entries).arg(QFileInfo(target).size() / 1e6, 0, 'f', 2)
                .arg(m1 && m2 ? QString() : QStringLiteral(" (A MOVE FAILED)")));
        QString made, e;
        t.start();
        const bool ok = backup::backupProject(p.get(), backups + QStringLiteral("/real"), 5, &made, &e);
        out(QStringLiteral("  round %1: the program's whole backup: %2 ms %3 %4").arg(round).arg(ms(t), 0, 'f', 0).arg(ok ? QString() : QStringLiteral("FAILED"), e));
    }
    parts(a.files + b.files, label);
    ways(a.files + b.files, backups, label);
    trial(display, working, backups, label);
    return 0;
}

// one backup in a program that was just started, after one document was changed: today's way or the trial
static int once(const QString &what, const QString &backups, const QString &way)
{
    QString err;
    auto p = scrivener::isScrivenerPath(what) ? std::move(scrivener::open(what, &err).project) : Project::open(what, &err);
    if (!p)
        return 1;
    for (BinderItem *it : p->allItems())
        if (it->type == ItemType::Text) {
            QTextCursor c(p->docs()->text(it->id));
            c.insertText(QStringLiteral("One more word. "));
            break;
        }
    p->save(&err);
    QElapsedTimer t;
    t.start();
    bool ok = false;
    if (way == QLatin1String("now")) {
        QString made;
        ok = backup::backupProject(p.get(), backups + QStringLiteral("/real"), 5, &made, &err);
    } else {
        const QString display = p->displayFolder(), working = p->scrivenerPath.isEmpty() ? QString() : p->folderPath();
        const QString part = backups + QStringLiteral("/work/once.zip.part"), staged = part.chopped(5);
        QDir().mkpath(backups + QStringLiteral("/work"));
        QDir().mkpath(backups + QStringLiteral("/in"));
        QList<QPair<QString, QString>> roots{{display, QStringLiteral("p")}};
        if (!working.isEmpty())
            roots.append({working, QStringLiteral("w")});
        p->save(&err);
        int count = 0;
        const QByteArray bad = packTrial(roots, part, 4, &count);
        ok = bad.isEmpty() && ZipWriter::verify(part, &err) == count && savebatch::replace(part, staged)
             && savebatch::replace(staged, backups + QStringLiteral("/in/once.zip"));
    }
    out(QStringLiteral("  %1 %2 ms%3").arg(way).arg(ms(t), 0, 'f', 0).arg(ok ? QString() : QStringLiteral(" FAILED ") + err));
    return 0;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() == 6 && a.at(1) == QLatin1String("make"))
        return make(a.at(2), a.at(3).toInt(), a.at(4).toInt(), a.at(5).toInt());
    if (a.size() == 5 && a.at(1) == QLatin1String("run"))
        return run(a.at(2), a.at(3), a.at(4));
    if (a.size() == 5 && a.at(1) == QLatin1String("once"))
        return once(a.at(2), a.at(3), a.at(4));
    return 2;
}
