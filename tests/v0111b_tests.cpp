// 0.111.0: which backups stay, whose they are, a nearly full drive, and the backups the host of a shared project makes by itself.
//
// - The newest backups stay (File > Options > Backup), and beside them the last one of each day for 30 days (backup::namesToDelete).
// - Several devices can save into one folder: each name carries the code of the device that made it, and each device deletes only
//   its own ones and those without a code. 0.110.0 lists such names in Restore From Backup and leaves them alone.
// - A backup never takes the last room of a drive: 2 GB stay free, or a tenth of the drive when that is less. One warning.
// - The device that hosts a shared project backs it up by itself every hour when something was committed since.
//
//   xvfb-run -a ./qb_v0111b_tests /tmp/shots
// Exit code = number of failed checks.

#include "AppInfo.h"
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/Zip.h"
#include "core/collab/Clock.h"
#include "core/collab/HostBackup.h"
#include "core/collab/HostSession.h"
#include "core/collab/Service.h"
#include "core/collab/StatusModel.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/TlsLink.h"
#include "core/collab/proto/Messages.h"
#include "ui/AppSettings.h"
#include "ui/FirstStartDialog.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonDocument>
#include <QMessageBox>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <cstdio>
#include <memory>

using namespace qb;
using namespace qb::collab;
using qb::collab::proto::FileOp;
using qb::collab::proto::Unit;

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

static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    return cond();
}
static void settle(int ms) { waitFor([] { return false; }, ms); }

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
static void waitNextSecond()
{
    const qint64 s = QDateTime::currentSecsSinceEpoch();
    while (QDateTime::currentSecsSinceEpoch() == s)
        QTest::qWait(20);
}
static QStringList zipsOf(const QString &dir) { return QDir(dir).entryList({QStringLiteral("*.zip")}, QDir::Files, QDir::Name); }

static QString makeProject(const QString &parent, const QString &title, int bytes = 0)
{
    QString err;
    auto p = Project::create(parent, title, &err);
    if (!p)
        return QString();
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene"));
    QTextCursor(p->docs()->text(it->id)).insertText(QStringLiteral("The text of the scene."));
    p->save(&err);
    if (bytes > 0) { // (a file that does not pack)
        QByteArray big(bytes, 0);
        for (char &c : big)
            c = char(QRandomGenerator::global()->bounded(256));
        writeAll(p->folderPath() + QStringLiteral("/content/") + it->id + QStringLiteral("/file.bin"), big);
    }
    return p->folderPath();
}

// a day's backup name: "<start> bak <date> <time><rest>"
static QString nameOf(const QString &start, const QDate &day, const QString &time, const QString &rest = QString(), const QString &ext = QStringLiteral(".zip"))
{
    return start + QStringLiteral(" bak ") + day.toString(QStringLiteral("yyyy-MM-dd")) + QLatin1Char(' ') + time + rest + ext;
}

// how 0.110.0 knows its own backups (its expression, kept here as it was)
static bool ownFor0110(const QString &name)
{
    static const QRegularExpression own(QStringLiteral(
        "^(.+ bak \\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2})(?: \\((\\d+)\\))?( \\(incomplete(?: (\\d+))?\\))?\\.zip(?:\\.gpg)?$"));
    return own.match(name).hasMatch();
}

// the free space the suite gives in place of the system's: by the beginning of the folder's path
struct FakeDrives {
    struct Drive {
        QString under;
        std::atomic<qint64> free{0};
        qint64 total = 0;
        QString name;
    };
    std::vector<std::unique_ptr<Drive>> drives;
    Drive *add(const QString &under, qint64 free, qint64 total, const QString &name)
    {
        drives.push_back(std::make_unique<Drive>());
        Drive *d = drives.back().get();
        d->under = QDir::cleanPath(under);
        d->free = free;
        d->total = total;
        d->name = name;
        return d;
    }
    FakeDrives()
    {
        backup::setSpaceProbe([this](const QString &folder) {
            backup::Space s;
            for (const auto &d : drives)
                if (folder.startsWith(d->under)) {
                    s.free = d->free;
                    s.total = d->total;
                    s.drive = d->name;
                }
            return s;
        });
    }
    ~FakeDrives() { backup::setSpaceProbe(nullptr); }
};
constexpr qint64 GB = 1000000000;

// ---------------------------------------------------------------- names

static void nameChecks()
{
    std::printf("== the names\n");
    const QString n = QStringLiteral("My Novel #K7T2M bak 2026-12-26 10-00-00");
    const QStringList own{n + ".zip", n + " (2).zip", n + " @K7T2.zip", n + " (2) @K7T2.zip", n + " @K7T2 (incomplete).zip", n + " (3) @K7T2 (incomplete 2).zip",
                          n + " @K7T2.zip.gpg", n + " (incomplete).zip"};
    for (const QString &x : own)
        check(backup::isOwnBackupName(x), QStringLiteral("a name of the program: ") + x);
    const QStringList foreign{n + " @K7T2-MyPC-safeBackup-0001.zip", n + " @K7T2 (conflicted copy).zip", n + " @K7T2 (1).zip", n + " @K7T.zip", n + " @k7t2.zip",
                              n + " @K7T20.zip", n + " K7T2.zip", n + " @K7T2 - Copy.zip", n + " @K7TO.zip", n + " @K7T2.zip.part"};
    QStringList wrong;
    for (const QString &x : foreign)
        if (backup::isOwnBackupName(x))
            wrong << x;
    check(wrong.isEmpty(), QStringLiteral("a copy that a sync program or a person made of such a backup is no name of the program"), wrong.join(QLatin1String(" | ")));
    wrong.clear();
    for (const QString &x : own)
        if (x.contains(QLatin1Char('@')) && (ownFor0110(x) || !x.startsWith(QLatin1String("My Novel #K7T2M bak "))))
            wrong << x;
    check(wrong.isEmpty() && ownFor0110(own.first()),
          QStringLiteral("0.110.0 does not take a name with a device's code for its own (its clean-up leaves it), and its list for Restore From "
                         "Backup, which goes by the beginning of the name, holds it"),
          wrong.join(QLatin1String(" | ")));

    const QString code = backup::deviceCode();
    check(QRegularExpression(QStringLiteral("^[2-9A-HJKMNP-Z]{4}$")).match(code).hasMatch() && backup::deviceCode() == code
              && QString::fromLatin1(readAll(dataDir() + QStringLiteral("/backup-device.txt"))).trimmed() == code,
          QStringLiteral("the device has a code of four characters, kept in the program's data folder"), code);
    writeAll(dataDir() + QStringLiteral("/backup-device.txt"), "../..\n");
    const QString again = backup::deviceCode();
    check(again.size() == 4 && again != QLatin1String("../.") && backup::deviceCode() == again, QStringLiteral("a damaged file of the code gives a new code"), again);
    // several programs of the device that start together agree on one code
    QFile::remove(dataDir() + QStringLiteral("/backup-device.txt"));
    QString got[6];
    QThread *threads[6];
    for (int i = 0; i < 6; ++i) {
        threads[i] = QThread::create([&got, i] { got[i] = backup::deviceCode(); });
        threads[i]->start();
    }
    bool same = true;
    for (int i = 0; i < 6; ++i) {
        threads[i]->wait();
        delete threads[i];
        same = same && got[i].size() == 4 && got[i] == got[0];
    }
    check(same && backup::deviceCode() == got[0], QStringLiteral("programs that start together agree on one code"),
          QStringList{got[0], got[1], got[2], got[3], got[4], got[5]}.join(QLatin1Char(' ')));
}

// ---------------------------------------------------------------- which ones stay

static void ruleChecks()
{
    std::printf("== the rule\n");
    const QDate today(2026, 12, 26);
    const QString s = QStringLiteral("N #K7T2M");
    const QString c = QStringLiteral(" @K7T2");
    QStringList names; // 40 days, three a day
    for (int d = 0; d < 40; ++d)
        for (const char *t : {"09-00-00", "12-00-00", "18-00-00"})
            names << nameOf(s, today.addDays(-d), QLatin1String(t), c);
    check(backup::namesToDelete(names, 0, today).isEmpty(), QStringLiteral("0: nothing is ever deleted"));
    check(backup::namesToDelete(names, 200, today).isEmpty() && backup::namesToDelete(names, 120, today).isEmpty(), QStringLiteral("fewer backups than the number: nothing is deleted"));
    auto left = [&](const QStringList &all, int keep) {
        const QStringList gone = backup::namesToDelete(all, keep, today);
        QStringList l;
        for (const QString &n : all)
            if (!gone.contains(n))
                l << n;
        l.sort();
        return l;
    };
    QStringList want;
    for (const char *t : {"09-00-00", "12-00-00", "18-00-00"})
        want << nameOf(s, today, QLatin1String(t), c);
    want << nameOf(s, today.addDays(-1), QStringLiteral("12-00-00"), c);
    for (int d = 1; d <= 30; ++d)
        want << nameOf(s, today.addDays(-d), QStringLiteral("18-00-00"), c);
    want.sort();
    QStringList l = left(names, 5);
    check(l == want, QStringLiteral("5 of 120 in 40 days: the newest five stay, and the last one of each day back to 30 days before today"),
          l.join(QLatin1String("\n      ")));
    QStringList mixed = names;
    std::reverse(mixed.begin(), mixed.end());
    l = left(mixed, 5);
    check(l == want, QStringLiteral("the order of the list makes no difference"));
    // the last one of a day, by the number of a second too
    const QStringList day{nameOf(s, today.addDays(-3), QStringLiteral("10-00-00")), nameOf(s, today.addDays(-3), QStringLiteral("10-00-00"), QStringLiteral(" (2)") + c),
                          nameOf(s, today.addDays(-3), QStringLiteral("10-00-00"), QStringLiteral(" (10)") + c), nameOf(s, today, QStringLiteral("08-00-00"), c)};
    check(left(day, 1) == QStringList({day.at(2), day.at(3)}), QStringLiteral("of several backups of one second the last one is that with the highest number"),
          left(day, 1).join(QLatin1String(" | ")));
    // midnight and the ends
    const QStringList ends{nameOf(s, today.addDays(-31), QStringLiteral("23-59-59"), c), nameOf(s, today.addDays(-30), QStringLiteral("00-00-00"), c), nameOf(s, today, QStringLiteral("08-00-00"), c)};
    check(backup::namesToDelete(ends, 1, today) == QStringList(ends.first()), QStringLiteral("a day's backup stays for 30 days, and goes after them"));
    // not counted, never deleted
    const QStringList strange{s + " bak 2026-13-45 10-00-00.zip", s + " bak 2026-01-02 25-00-00.zip", nameOf(s, today.addDays(-90), "10-00-00", c + " (incomplete)"),
                              nameOf(s, today.addDays(-90), "10-00-00", c + "-PC-safeBackup-0001"), "notes.zip", nameOf(s, today.addDays(-90), "10-00-00", " (1)")};
    const QStringList two{nameOf(s, today.addDays(-90), "09-00-00", c), nameOf(s, today, "09-00-00", c)};
    check(backup::namesToDelete(strange + two, 1, today) == QStringList(two.first()) && backup::namesToDelete(strange + two, 2, today).isEmpty(),
          QStringLiteral("an incomplete backup, a sync program's copy, another file, and a name whose date is no date are neither counted nor deleted"),
          backup::namesToDelete(strange + two, 1, today).join(QLatin1String(" | ")));
    const QStringList ahead{nameOf(s, today.addDays(400), "09-00-00", c), nameOf(s, today, "09-00-00", c), nameOf(s, today.addDays(-1), "09-00-00", c)};
    check(backup::namesToDelete(ahead, 1, today).isEmpty(), QStringLiteral("a clock that was wrong (a date ahead) deletes none of today's or of the days before"));
    const QString hard = QStringLiteral("A bak 2020-01-01 10-00-00 #K7T2M");
    const QStringList inTitle{nameOf(hard, today, "09-00-00", c), nameOf(hard, today.addDays(-1), "09-00-00", c)};
    check(backup::namesToDelete(inTitle, 1, today).isEmpty(), QStringLiteral("a title that holds a date itself: the date behind it counts"));
    // never more than before: any list, any number
    bool never = true;
    QString how;
    for (int run = 0; run < 400 && never; ++run) {
        QStringList any;
        const int count = QRandomGenerator::global()->bounded(80), keep = 1 + QRandomGenerator::global()->bounded(40);
        for (int i = 0; i < count; ++i)
            any << nameOf(s, today.addDays(-QRandomGenerator::global()->bounded(60)),
                          QStringLiteral("%1-%2-00").arg(QRandomGenerator::global()->bounded(24), 2, 10, QLatin1Char('0')).arg(QRandomGenerator::global()->bounded(60), 2, 10, QLatin1Char('0')), c);
        any.removeDuplicates();
        QStringList byAge = any;
        byAge.sort(); // (one start of the name, no numbers: the names sort by their time)
        const QStringList newest = byAge.mid(qMax<qsizetype>(0, byAge.size() - keep));
        const QStringList gone = backup::namesToDelete(any, keep, today);
        QSet<QDate> days;
        for (const QString &n : std::as_const(byAge))
            if (!gone.contains(n))
                days.insert(QDate::fromString(n.section(QStringLiteral(" bak "), -1).left(10), Qt::ISODate));
        for (const QString &n : newest)
            never = never && !gone.contains(n);
        for (const QString &n : std::as_const(byAge)) {
            const QDate d = QDate::fromString(n.section(QStringLiteral(" bak "), -1).left(10), Qt::ISODate);
            never = never && (d < today.addDays(-30) || days.contains(d));
        }
        if (!never)
            how = QStringLiteral("keep %1: %2").arg(keep).arg(any.join(QLatin1String(" | ")));
    }
    check(never, QStringLiteral("400 lists by chance: none of the newest ones (all that stayed before 0.111.0) is deleted, and no day of the last 30 loses all its backups"), how);
}

// ---------------------------------------------------------------- real folders

static void folderChecks(const QString &H)
{
    std::printf("== the backup folder\n");
    const QString folder = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Days"));
    const QString dir = H + QStringLiteral("/bk-days");
    QString err;
    auto p = Project::open(folder, &err);
    if (!p) {
        check(false, QStringLiteral("(a project)"), err);
        return;
    }
    const QString start = backup::nameStart(p.get()), here = backup::deviceCode();
    const QString other = here == QLatin1String("ABCD") ? QStringLiteral("EFGH") : QStringLiteral("ABCD");
    const QDate today = QDate::currentDate();
    QStringList mine, theirs, old, foreign;
    for (int d = 1; d <= 40; ++d) {
        mine << nameOf(start, today.addDays(-d), "09-00-00", " @" + here) << nameOf(start, today.addDays(-d), "18-00-00", " @" + here);
        theirs << nameOf(start, today.addDays(-d), "20-00-00", " @" + other);
    }
    old << nameOf(start, today.addDays(-20), "21-00-00") << nameOf(start, today.addDays(-60), "21-00-00"); // of a version before
    foreign << nameOf("Days #ZZZZZ", today.addDays(-50), "10-00-00", " @" + here) << nameOf("Other #K7T2M", today.addDays(-50), "10-00-00", " @" + here)
            << nameOf(start, today.addDays(-50), "10-00-00", " @" + here + "-PC-safeBackup-0001") << nameOf("Days", today.addDays(-50), "10-00-00");
    const QString early = nameOf(start, today.addDays(-45), "10-00-00", " @" + here + " (incomplete)"), late = nameOf(start, today.addDays(-10), "10-00-00", " @" + here + " (incomplete)");
    for (const QString &n : mine + theirs + old + foreign + QStringList{early, late})
        writeAll(dir + QLatin1Char('/') + n, "x");
    QString out, why;
    bool ok = backup::backupProject(p.get(), dir, 3, &out, &why);
    const QStringList now = zipsOf(dir);
    check(ok && why.isEmpty() && QFileInfo(out).fileName().endsWith(QLatin1String(" @") + here + QLatin1String(".zip")) && backup::isOwnBackupName(QFileInfo(out).fileName())
              && ZipWriter::verify(out) > 0,
          QStringLiteral("a backup carries the code of this device behind its time: ") + QFileInfo(out).fileName(), why);
    int kept = 0;
    QStringList wrong;
    for (int d = 1; d <= 40; ++d) {
        const bool m = now.contains(nameOf(start, today.addDays(-d), "09-00-00", " @" + here)), e = now.contains(nameOf(start, today.addDays(-d), "18-00-00", " @" + here));
        const bool wantE = d <= 30 && d != 20, wantM = d <= 1; // (day 20 has the later one without a code; the newest three: the new one and day 1)
        kept += m + e;
        if (m != wantM || e != wantE)
            wrong << QStringLiteral("day %1: %2 %3").arg(d).arg(m).arg(e);
    }
    check(wrong.isEmpty() && kept == 30, QStringLiteral("of this device's 80 backups the newest and the last one of each day back to 30 days stay"), wrong.join(QLatin1String(", ")));
    check(now.contains(old.at(0)) && !now.contains(old.at(1)), QStringLiteral("a backup without a code (of a version before) counts as this device's"));
    bool all = true;
    for (const QString &n : theirs)
        all = all && now.contains(n);
    check(all, QStringLiteral("the 40 backups of another device in the same folder stay, whatever their age"));
    all = true;
    for (const QString &n : foreign)
        all = all && now.contains(n);
    check(all, QStringLiteral("so do those of other projects, and a sync program's copy"));
    check(!now.contains(early) && now.contains(late), QStringLiteral("incomplete ones as before: those older than the oldest complete one that stays go, the others stay"));
    const QStringList listed = backup::backupsFor(p.get(), dir);
    int names = 0;
    for (const QString &f : listed)
        names += QFileInfo(f).fileName().contains(QLatin1Char('@') + other) || QFileInfo(f).fileName().contains(QLatin1Char('@') + here);
    check(names == 1 + 30 + 40 + 1 + 2 && listed.contains(dir + QLatin1Char('/') + old.first()),
          QStringLiteral("Restore From Backup lists them all: this device's, the other device's, and those without a code"), QString::number(names));

    // the other device's turn: the same folder, its own code
    writeAll(dataDir() + QStringLiteral("/backup-device.txt"), other.toLatin1() + '\n');
    waitNextSecond();
    ok = backup::backupProject(p.get(), dir, 3, &out, &why);
    const QStringList then = zipsOf(dir);
    int theirsLeft = 0, mineLeft = 0;
    for (const QString &n : then) {
        theirsLeft += n.contains(QLatin1Char('@') + other);
        mineLeft += n.contains(QLatin1Char('@') + here);
    }
    // (theirs: 30 days before today and the new one, without the day whose last one has no code; the first device's: 30 of the days, its
    // new one, the incomplete one, and three names that only look like it)
    check(ok && theirsLeft == 30 && mineLeft == 30 + 1 + 1 + 3, QStringLiteral("another device that saves into the folder deletes its own ones by the same rule and none of the first one's"),
          QStringLiteral("%1 %2").arg(theirsLeft).arg(mineLeft));
    writeAll(dataDir() + QStringLiteral("/backup-device.txt"), here.toLatin1() + '\n');

    // 0 = no limit
    waitNextSecond();
    ok = backup::backupProject(p.get(), dir, 0, &out, &why);
    check(ok && zipsOf(dir).size() == then.size() + 1, QStringLiteral("0: nothing is deleted"));
}

// what waits in the work folder follows the same rule
static void waitingRule(const QString &H)
{
    const QString folder = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Wait"));
    const QString dir = H + QStringLiteral("/bk-wait");
    writeAll(dir, "a file where the folder should be");
    QString err;
    auto p = Project::open(folder, &err);
    const QString start = backup::nameStart(p.get()), by = QStringLiteral(" @") + backup::deviceCode(), work = backup::workFolderFor(dir);
    const QDate today = QDate::currentDate();
    for (int d = 1; d <= 40; ++d)
        for (const char *t : {"09-00-00", "18-00-00"})
            writeAll(work + QLatin1Char('/') + nameOf(start, today.addDays(-d), QLatin1String(t), by), "x");
    QString out, why;
    bool waiting = false;
    backup::FullDrive full;
    const bool ok = backup::backupProject(p.get(), dir, 2, &out, &why, backup::Where::BackupFolder, &waiting, nullptr, nullptr, &full);
    const QStringList now = zipsOf(work);
    check(!ok && waiting && !full.full && now.size() == 31 && now.contains(QFileInfo(out).fileName()) && now.contains(nameOf(start, today.addDays(-30), "18-00-00", by))
              && !now.contains(nameOf(start, today.addDays(-31), "18-00-00", by)),
          QStringLiteral("the backups that wait in the work folder follow the same rule: the newest and one of each day"), QString::number(now.size()) + QLatin1Char(' ') + why);
    // the folder can be made now: all of them go there
    QFile::remove(dir);
    waitNextSecond();
    for (const QString &n : now) // (whole files: what is no ZIP file would be replaced, not kept)
        if (n != QFileInfo(out).fileName())
            QFile::remove(work + QLatin1Char('/') + n);
    const bool done = backup::backupProject(p.get(), dir, 2, &out, &why);
    check(done && zipsOf(dir).size() == 2 && zipsOf(work).isEmpty(), QStringLiteral("... and they are put in place with the next backup"), why);
}

// two backups of one project at once: the host's own one is being packed when the window closes
static void besideChecks(const QString &H)
{
    std::printf("== one backup beside another\n");
    const QString folder = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Beside"), 30000000);
    const QString dir = H + QStringLiteral("/bk-beside");
    QString err;
    auto p = Project::open(folder, &err);
    waitNextSecond();
    int shownWindows = 0;
    backup::setProgressHandler([&](const QString &, qint64, qint64, bool *) { ++shownWindows; });
    QString innerOut, innerWhy;
    bool inner = false, tried = false, busy = false;
    int shownBefore = -1;
    backup::FrozenView view;
    view.folder = folder;
    view.quiet = true;
    view.keepAlive = [&] {
        if (tried)
            return;
        tried = true;
        busy = backup::isBusy();
        shownBefore = shownWindows;
        inner = backup::backupProject(p.get(), dir, 5, &innerOut, &innerWhy);
    };
    QString out, why;
    check(!backup::isBusy(), QStringLiteral("(no backup is being made)"));
    const bool ok = backup::backupProject(p.get(), dir, 5, &out, &why, backup::Where::BackupFolder, nullptr, nullptr, &view);
    backup::setProgressHandler(nullptr);
    check(tried && busy && ok && why.isEmpty() && inner && innerWhy.isEmpty() && out != innerOut && ZipWriter::verify(out) > 0 && ZipWriter::verify(innerOut) > 0 && zipsOf(dir).size() == 2,
          QStringLiteral("two backups of one project in one second, one while the other is packed: both are made, each whole and with a name of its own"),
          out + QLatin1String(" | ") + innerOut + QLatin1String(" | ") + why + innerWhy);
    check(shownBefore == 0 && shownWindows > 0, QStringLiteral("a quiet one shows no progress window, the other one does"), QStringLiteral("%1 %2").arg(shownBefore).arg(shownWindows));
    check(zipsOf(backup::workFolderFor(dir)).isEmpty() && QDir(backup::workFolderFor(dir)).entryList({"*.part", "*.lock"}, QDir::Files).isEmpty(), QStringLiteral("nothing is left in the work folder"));
}

// ---------------------------------------------------------------- the drives

static void driveChecks(const QString &H)
{
    std::printf("== a nearly full drive\n");
    check(backup::spaceReserve(500 * GB) == 2 * GB && backup::spaceReserve(8 * GB) == 8 * GB / 10, QStringLiteral("2 GB stay free, on a small stick a tenth of it"));
    {
        const backup::Space s = backup::spaceAt(H + QStringLiteral("/not/made/yet"));
        check(s.free > 0 && s.total > s.free && s.drive == backup::spaceAt(H).drive, QStringLiteral("the free space of a folder that is not made yet is that of its drive"));
    }
    const QString folder = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Room"), 3000000);
    const QString second = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Second"));
    QString err;
    auto p = Project::open(folder, &err);
    auto q = Project::open(second, &err);
    const QString start = backup::nameStart(p.get()), by = QStringLiteral(" @") + backup::deviceCode();
    const QDate today = QDate::currentDate();
    struct Try {
        bool ok = false, waiting = false;
        backup::FullDrive full;
        QString out, why;
    };
    auto make = [](Project *project, const QString &dir, int keep, backup::Where where = backup::Where::BackupFolder) {
        Try t;
        waitNextSecond();
        t.ok = backup::backupProject(project, dir, keep, &t.out, &t.why, where, &t.waiting, nullptr, nullptr, &t.full);
        return t;
    };
    {
        // the usual case: the backup folder and the work folder are on the system's drive
        const QString dir = H + QStringLiteral("/data/one");
        FakeDrives d;
        FakeDrives::Drive *sys = d.add(H, 2 * GB + 2000000, 500 * GB, QStringLiteral("sys"));
        for (int day = 50; day < 60; ++day)
            writeAll(dir + QLatin1Char('/') + nameOf(start, today.addDays(-day), "09-00-00", by), "x");
        Try t = make(p.get(), dir, 1);
        check(!t.ok && !t.waiting && t.full.full && t.full.tell && t.full.folder == dir && zipsOf(dir).size() == 10
                  && QDir(backup::workFolderFor(dir)).entryList({"* bak *"}, QDir::Files).isEmpty(),
              QStringLiteral("a backup that would leave less than 2 GB is not made, and nothing older is deleted"), t.why);
        check(t.why.contains(QDir::toNativeSeparators(dir)) && t.why.contains(QLatin1String("Choose a backup folder on another drive")) && t.why.contains(QLatin1String("delete old backups by hand"))
                  && t.why.contains(QLatin1String("2.0 GB")) && t.why.contains(QLatin1String("your text is saved")),
              QStringLiteral("the warning names the folder and what to do"), t.why);
        std::printf("      %s\n", qPrintable(t.why));
        t = make(p.get(), dir, 1);
        check(!t.ok && t.full.full && !t.full.tell, QStringLiteral("the next time (an hour later, at closing) the writer is not told again"));
        t = make(q.get(), dir, 1);
        // (a small project: it would fit, so the drive has to be fuller for it)
        check(t.ok && !t.full.full, QStringLiteral("a small project still has room there"), t.why);
        t = make(p.get(), dir, 1);
        check(t.full.full && !t.full.tell, QStringLiteral("... which does not bring the warning about the large one back"));
        sys->free = GB;
        t = make(q.get(), dir, 1);
        check(t.full.full && t.full.tell, QStringLiteral("the small project is told when its backups have no room any more"));
        sys->free = 100 * GB;
        t = make(p.get(), dir, 1);
        check(t.ok && t.why.isEmpty() && zipsOf(dir).size() == 1 + 1, QStringLiteral("with room again the backup is made, and the clean-up works again"), t.why + zipsOf(dir).join(QLatin1String(" | ")));
        sys->free = GB;
        t = make(p.get(), dir, 1);
        check(!t.ok && t.full.tell, QStringLiteral("there was room in between: the writer is told again"));
        t = make(q.get(), dir, 1);
        check(t.full.full && !t.full.tell, QStringLiteral("one warning for the folder, not one for each project"));
    }
    {
        // a small stick, and a system that does not say how much is free
        const QString dir = H + QStringLiteral("/stick/bk");
        FakeDrives d;
        d.add(H, 100 * GB, 500 * GB, QStringLiteral("sys"));
        FakeDrives::Drive *stick = d.add(H + QStringLiteral("/stick"), GB, 8 * GB, QStringLiteral("stick"));
        Try t = make(p.get(), dir, 5);
        check(t.ok, QStringLiteral("a stick of 8 GB with 1 GB free takes the backup"), t.why);
        stick->free = -1;
        t = make(p.get(), dir, 5);
        check(t.ok, QStringLiteral("a drive that does not say how much is free is tried"), t.why);
        stick->free = 0;
        stick->total = 0;
        t = make(p.get(), dir, 5);
        check(t.ok, QStringLiteral("... and one that says 0 of 0"), t.why);
    }
    {
        // the backup folder is on a drive of its own
        const QString dir = H + QStringLiteral("/nas/bk"), next = H + QStringLiteral("/nas2/bk");
        FakeDrives d;
        FakeDrives::Drive *sys = d.add(H, 100 * GB, 500 * GB, QStringLiteral("sys"));
        FakeDrives::Drive *nas = d.add(H + QStringLiteral("/nas/"), GB, 4000 * GB, QStringLiteral("nas"));
        d.add(H + QStringLiteral("/nas2/"), 1000 * GB, 4000 * GB, QStringLiteral("nas2"));
        Try t = make(p.get(), dir, 5);
        check(!t.ok && t.waiting && t.full.full && t.full.tell && t.full.folder == dir && zipsOf(dir).isEmpty() && zipsOf(backup::workFolderFor(dir)).size() == 1
                  && t.out.startsWith(backup::workFolderFor(dir)) && t.why.contains(QDir::toNativeSeparators(dir)) && t.why.contains(QLatin1String("Choose another backup folder")),
              QStringLiteral("the drive of the backup folder is nearly full and the system's is not: no backup is put there, the new one waits in the work folder"), t.why);
        std::printf("      %s\n", qPrintable(t.why));
        t = make(p.get(), dir, 5);
        check(!t.ok && t.waiting && t.full.full && !t.full.tell && zipsOf(backup::workFolderFor(dir)).size() == 2, QStringLiteral("... the next one too, without a second warning"));
        check(backup::waitingBackupsFor(p.get(), dir).size() == 2, QStringLiteral("Restore From Backup lists those that wait"));
        sys->free = 2 * GB - 1;
        t = make(p.get(), dir, 5);
        check(!t.ok && !t.waiting && t.full.full && zipsOf(backup::workFolderFor(dir)).size() == 2 && t.why.startsWith(QLatin1String("No backup was made")),
              QStringLiteral("what waits leaves 2 GB on the system's drive as well: the new one is not kept, the older ones stay"), t.why);
        sys->free = 100 * GB;
        // the writer does as the warning says and chooses another folder
        check(backup::waitingBackupsFor(p.get(), next).size() == 2, QStringLiteral("another backup folder is chosen: Restore From Backup still lists those that wait"));
        t = make(p.get(), next, 5);
        check(t.ok && zipsOf(next).size() == 3 && zipsOf(backup::workFolderFor(dir)).isEmpty() && zipsOf(dir).isEmpty(), QStringLiteral("... and the next backup takes them into the new folder"),
              t.why + zipsOf(next).join(QLatin1String(" | ")));
        nas->free = 100 * GB;
        t = make(p.get(), dir, 5);
        check(t.ok && zipsOf(dir).size() == 1, QStringLiteral("a drive with room again takes backups again"), t.why);
        // a small system drive does not keep a large backup drive from being used
        sys->free = GB;
        t = make(p.get(), dir, 5);
        check(t.ok, QStringLiteral("the system's drive has less than 2 GB: a backup for another drive is still put together there"), t.why);
        sys->free = 50000000;
        t = make(p.get(), dir, 5);
        check(!t.ok && t.full.full && t.full.tell && t.full.folder == backup::workFolderFor(dir) && t.why.contains(QLatin1String("work folder")) && !t.why.contains(QLatin1String("Choose")),
              QStringLiteral("... but not when that drive has hardly any room: the warning names the work folder"), t.why);
        std::printf("      %s\n", qPrintable(t.why));
        // a folder that cannot be reached, and no room to wait
        const QString gone = H + QStringLiteral("/nas/file");
        writeAll(gone, "a file");
        sys->free = GB;
        t = make(p.get(), gone + QStringLiteral("/bk"), 5);
        check(!t.ok && !t.waiting && t.full.full && zipsOf(backup::workFolderFor(gone + QStringLiteral("/bk"))).isEmpty() && t.why.contains(QLatin1String("where it would wait")),
              QStringLiteral("a folder out of reach and a nearly full system drive: nothing waits there, and the text says both"), t.why);
        std::printf("      %s\n", qPrintable(t.why));
    }
    {
        // Back Up To...: only whether it fits
        const QString dir = H + QStringLiteral("/usb/x");
        FakeDrives d;
        FakeDrives::Drive *sys = d.add(H, GB, 500 * GB, QStringLiteral("sys"));
        FakeDrives::Drive *usb = d.add(H + QStringLiteral("/usb"), 4000000, 8 * GB, QStringLiteral("usb"));
        Try t = make(p.get(), dir, 0, backup::Where::AsChosen);
        check(t.ok && zipsOf(dir).size() == 1, QStringLiteral("Back Up To...: a backup that fits is made, whatever is left free"), t.why);
        usb->free = 1000000;
        t = make(p.get(), dir, 0, backup::Where::AsChosen);
        check(!t.ok && !t.waiting && !t.full.full && zipsOf(dir).size() == 1 && zipsOf(backup::workFolderFor(dir)).isEmpty() && t.why.contains(QLatin1String("does not fit into"))
                  && t.why.contains(QLatin1String("1.0 MB")),
              QStringLiteral("... one that does not fit is not begun there, and the message says the sizes"), t.why);
        std::printf("      %s\n", qPrintable(t.why));
        sys->free = 1000000;
        t = make(p.get(), dir, 0, backup::Where::AsChosen);
        check(!t.ok && t.why.contains(QLatin1String("work folder")), QStringLiteral("... nor one that cannot be put together"), t.why);
    }
}

// ---------------------------------------------------------------- the host by itself

struct HostWorld {
    std::unique_ptr<Project> proj;
    SystemClock clock;
    std::unique_ptr<HostSession> host;
    std::unique_ptr<HostBackup> jobs;
    QString dir, folder;
    std::atomic<qint64> every{400};
    HostWorld(const QString &H, const QString &title)
    {
        folder = makeProject(H + QStringLiteral("/projects"), title);
        dir = H + QStringLiteral("/bk-") + title;
        QString err;
        proj = Project::open(folder, &err);
        HostSession::Options o;
        o.folder = folder;
        o.uuid = QStringLiteral("0f0e0d0c-1111-4222-8333-444455556666");
        o.hostName = QStringLiteral("Host");
        o.clock = &clock;
        host = std::make_unique<HostSession>(o);
        if (!host->start(&err))
            std::printf("      host: %s\n", qPrintable(err));
    }
    HostBackup::Config config()
    {
        HostBackup::Config c;
        c.host = host.get();
        c.project = proj.get();
        c.backupDir = dir;
        c.keep = 50;
        c.intervalMsOf = [this] { return every.load(); };
        return c;
    }
    void commit()
    {
        static int n = 0;
        ++n;
        const QStringList docs = QDir(folder + QStringLiteral("/content")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        writeAll(folder + QStringLiteral("/content/") + docs.value(0) + QStringLiteral("/text.md"), "Change " + QByteArray::number(n) + '\n');
        QString err;
        const qint64 before = host->seq();
        if (!jobs->publishChanges(QStringLiteral("operation-%1").arg(n), QString(), &err) || host->seq() != before + 1)
            std::printf("      commit: %s\n", qPrintable(err));
    }
    int count() const { return int(zipsOf(dir).size()); }
};

static void hostChecks(const QString &H)
{
    std::printf("== the host backs up by itself\n");
    HostWorld w(H, QStringLiteral("Hourly"));
    int windows = 0;
    backup::setProgressHandler([&](const QString &, qint64, qint64, bool *) { ++windows; });
    {
        HostBackup::Config none = w.config();
        none.intervalMsOf = nullptr;
        w.jobs = std::make_unique<HostBackup>(none);
        settle(900);
        w.jobs.reset();
        w.every = 0;
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(900);
        check(w.count() == 0, QStringLiteral("without an interval, and with 0, no backup is made by itself"));
        w.jobs.reset();
        w.every = 400;
    }
    w.jobs = std::make_unique<HostBackup>(w.config());
    check(waitFor([&] { return w.count() == 1 && w.jobs->status().state == BackupStatus::Done; }), QStringLiteral("a shared project without any backup gets its first one"));
    settle(1500);
    check(w.count() == 1, QStringLiteral("nothing was committed since: no further backup, however much time goes by"), QString::number(w.count()));
    w.commit();
    const qint64 seq = w.host->seq();
    check(waitFor([&] { return w.count() == 2 && w.jobs->status().state == BackupStatus::Done; }) && w.jobs->statusSeq() == seq, QStringLiteral("something was committed: the next backup is made and holds that commit"));
    check(windows == 0, QStringLiteral("no progress window comes up for it"), QString::number(windows));
    // the interval is kept while changes go on
    {
        w.every = 3000;
        settle(500);
        w.commit();
        const QDateTime last = w.jobs->status().lastSuccess;
        const bool early = waitFor([&] { return w.count() > 2; }, 1500);
        check(!early && waitFor([&] { return w.count() == 3 && !w.jobs->running(); }) && last.msecsTo(w.jobs->status().lastSuccess) >= 3000,
              QStringLiteral("not before the time is over"), QStringLiteral("%1 %2 ms").arg(early).arg(last.msecsTo(w.jobs->status().lastSuccess)));
    }
    // a restart
    {
        w.jobs.reset();
        w.every = 400;
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(1200);
        check(w.count() == 3, QStringLiteral("after a restart the last backup and its commit are known: none is made again"));
        w.commit();
        w.jobs.reset();
        w.every = 3600000;
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(800);
        check(w.count() == 3 && w.jobs->status().lastSuccess.isValid(), QStringLiteral("... and an hour is an hour across a restart"));
    }
    // the state 0.110.0 left
    {
        w.jobs.reset();
        const QString file = w.folder + QStringLiteral("/livesync/backup-state.json");
        writeAll(file, QStringLiteral("{\"state\":\"done\",\"lastOk\":%1,\"code\":\"\",\"detail\":\"\",\"seq\":%2}").arg(QDateTime::currentMSecsSinceEpoch() - 7200000).arg(w.host->seq()).toUtf8());
        w.every = 3600000;
        const int before = w.count();
        HostBackup::Config c = w.config();
        w.jobs = std::make_unique<HostBackup>(c);
        w.every = 400;
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(1000);
        check(w.count() == before, QStringLiteral("the state that 0.110.0 wrote is read: its last backup holds the commit"));
        w.jobs.reset();
        writeAll(file, QStringLiteral("{\"state\":\"running\",\"lastOk\":0,\"code\":\"\",\"detail\":\"\",\"seq\":0,\"okSeq\":-1,\"tried\":%1}").arg(QDateTime::currentMSecsSinceEpoch() - 5000).toUtf8());
        w.every = 3600000;
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(600);
        check(w.count() == before && w.jobs->status().state == BackupStatus::Failed, QStringLiteral("a program that ended in the middle of a backup does not begin it again at once"));
    }
    // a failure waits for the next time, and is no loop
    {
        w.jobs.reset();
        QFile::remove(w.folder + QStringLiteral("/livesync/backup-state.json"));
        w.every = 1500;
        const int before = w.count();
        qputenv("QB_TEST_LS_NO_LINKS", "1");
        qputenv("QB_TEST_FAIL_COPY", "freeze-");
        w.jobs = std::make_unique<HostBackup>(w.config());
        int runs = 0;
        BackupStatus::State last = BackupStatus::None;
        QObject here; // (the connection ends with this block)
        QObject::connect(w.jobs.get(), &HostBackup::statusChanged, &here, [&] {
            if (w.jobs->status().state == BackupStatus::Running && last != BackupStatus::Running)
                ++runs;
            last = w.jobs->status().state;
        });
        settle(4000);
        qunsetenv("QB_TEST_FAIL_COPY");
        qunsetenv("QB_TEST_LS_NO_LINKS");
        check(runs >= 2 && runs <= 3 && w.count() == before && last == BackupStatus::Failed, QStringLiteral("a backup that fails is tried again after the same time, not in a loop"), QString::number(runs));
        check(waitFor([&] { return w.count() == before + 1 && w.jobs->status().state == BackupStatus::Done; }), QStringLiteral("... and it is made as soon as it can be"));
    }
    // a drive without hard links: the files are copied while the host goes on, and the backup still holds one commit
    {
        w.every = 0;
        const QString doc = QDir(w.folder + QStringLiteral("/content")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).value(0);
        const QString big = w.folder + QStringLiteral("/content/") + doc + QStringLiteral("/file.bin");
        {
            QByteArray bytes(60000000, 'x');
            for (int i = 0; i < bytes.size(); i += 7)
                bytes[i] = char(i * 31 / 13);
            writeAll(big, bytes);
        }
        w.commit(); // (the big file with it)
        qputenv("QB_TEST_LS_NO_LINKS", "1");
        const int before = w.count();
        QHash<qint64, QByteArray> texts;
        const QString textFile = w.folder + QStringLiteral("/content/") + doc + QStringLiteral("/text.md");
        texts.insert(w.host->seq(), readAll(textFile));
        int during = 0, turns = 0, replaced = 0;
        const QString next = H + QStringLiteral("/next.bin");
        writeAll(next, QByteArray(5000000, 'y'));
        QTimer t;
        t.setInterval(1);
        QObject::connect(&t, &QTimer::timeout, &t, [&] {
            if (!w.jobs->running())
                return;
            ++turns;
            // (Windows 0.111.0) the big file itself is replaced while it is read: a save must get in between
            const QString early = w.folder + QStringLiteral("/livesync/freeze-early");
            if (!replaced && QFileInfo(early + QStringLiteral("/content/") + doc + QStringLiteral("/file.bin")).size() > 0)
                replaced = savebatch::replace(next, big) ? 1 : 2;
            // (only while the files are copied: a change that comes while the copy is packed belongs into the next backup)
            if (replaced && during < 3 && QFileInfo::exists(early)) {
                w.commit();
                texts.insert(w.host->seq(), readAll(textFile));
                ++during;
            }
        });
        t.start();
        const bool began = w.jobs->requestBackup();
        const bool done = waitFor([&] { return !w.jobs->running(); }, 60000);
        t.stop();
        qunsetenv("QB_TEST_LS_NO_LINKS");
        check(began && done && w.jobs->status().state == BackupStatus::Done && w.count() == before + 1 && during > 0 && turns > 3,
              QStringLiteral("a drive without hard links: the host goes on while the files are copied (%1 changes came meanwhile)").arg(during),
              QStringLiteral("%1 %2 %3 %4").arg(began).arg(done).arg(w.count() - before).arg(turns) + w.jobs->status().detail);
        check(replaced == 1 && readAll(big) == QByteArray(5000000, 'y'), QStringLiteral("... and a file can be replaced while it is copied"), QString::number(replaced));
        const QStringList all = backup::backupsFor(w.proj.get(), w.dir);
        QString file, err;
        const QString to = backup::restore(all.isEmpty() ? QString() : all.last(), H + QStringLiteral("/restored"), &file, &err);
        const QString in = QFileInfo(file).absolutePath() + QStringLiteral("/content/") + doc;
        const qint64 seq = w.jobs->statusSeq();
        check(!to.isEmpty() && err.isEmpty() && texts.contains(seq) && readAll(in + QStringLiteral("/text.md")) == texts.value(seq) && seq == w.host->seq() && readAll(in + QStringLiteral("/file.bin")) == readAll(big),
              QStringLiteral("... and the backup holds the project as it is at one commit, the newest one"), err + QString::number(seq) + QLatin1Char(' ') + QString::fromUtf8(readAll(in + QStringLiteral("/text.md"))));
        check(QDir(w.folder + QStringLiteral("/livesync")).entryList({QStringLiteral("freeze-*")}, QDir::Dirs).isEmpty(), QStringLiteral("... and no copy is left"));
        QFile::remove(big);
        w.commit();
        w.jobs.reset();
        w.every = 400;
        w.jobs = std::make_unique<HostBackup>(w.config());
        waitFor([&] { return w.count() == before + 2 && !w.jobs->running(); });
    }
    // a nearly full drive
    {
        QStringList told;
        backup::setFullDriveHandler([&](const QString &t) { told << t; });
        FakeDrives d;
        FakeDrives::Drive *sys = d.add(H, 100 * GB, 500 * GB, QStringLiteral("sys"));
        FakeDrives::Drive *nas = d.add(w.dir, GB, 4000 * GB, QStringLiteral("nas"));
        w.every = 400;
        const int before = w.count();
        const QDateTime good = w.jobs->status().lastSuccess;
        w.commit();
        check(waitFor([&] { return w.jobs->status().state == BackupStatus::Waiting; }) && w.count() == before && w.jobs->status().lastSuccess == good
                  && w.jobs->status().detail == backupReasonText(QStringLiteral("folder-full"), QString()),
              QStringLiteral("the backup folder's drive is nearly full: the state says that the backup waits, and why"), w.jobs->status().detail);
        settle(1500);
        const QString work = backup::workFolderFor(w.dir);
        check(zipsOf(work).size() == 1, QStringLiteral("the same commit is not packed again every time while it waits"), QString::number(zipsOf(work).size()));
        sys->free = GB;
        w.commit();
        check(waitFor([&] { return w.jobs->status().state == BackupStatus::Failed; }) && w.jobs->status().detail == backupReasonText(QStringLiteral("disk-full"), QString()),
              QStringLiteral("no room on either drive: the state says that none was made, and why"), w.jobs->status().detail);
        settle(1500);
        check(told.size() == 1 && told.first().contains(QDir::toNativeSeparators(w.dir)), QStringLiteral("the window of the host is told once, not every hour"), QString::number(told.size()));
        HostJobsClient client(nullptr, QStringLiteral("0f0e0d0c-1111-4222-8333-444455556666"));
        client.handle(proto::make(QLatin1String(proto::T::BACKUP_STATUS), QStringLiteral("0f0e0d0c-1111-4222-8333-444455556666"),
                                  {{"state", "failed"}, {"lastOk", 1000.0}, {"seq", 7}, {"code", "disk-full"}, {"detail", "words of the host"}}));
        check(client.status().detail == backupReasonText(QStringLiteral("disk-full"), QString()) && client.status().detail.contains(QLatin1String("On the host")) && client.okSeq() == -1,
              QStringLiteral("the other devices show the reason in their own words"), client.status().detail);
        sys->free = 100 * GB;
        nas->free = 100 * GB;
        check(waitFor([&] { return w.jobs->status().state == BackupStatus::Done; }) && w.count() == before + 2 && zipsOf(work).isEmpty(),
              QStringLiteral("with room again the backup is made by itself, and the one that waited is put in place"), QString::number(w.count() - before));
        backup::setFullDriveHandler(nullptr);
    }
    // the hosting moved here
    {
        w.jobs.reset();
        QFile::remove(w.folder + QStringLiteral("/livesync/backup-state.json"));
        const int before = w.count();
        HostBackup::Config c = w.config();
        c.knownOk = QDateTime::currentDateTime().addSecs(-7200);
        c.knownOkSeq = w.host->seq();
        w.jobs = std::make_unique<HostBackup>(c);
        settle(1000);
        check(w.count() == before && w.jobs->status().lastSuccess == c.knownOk, QStringLiteral("the last backup of the host before counts for the new host: none is made without a change"));
        w.jobs = std::make_unique<HostBackup>(w.config());
        settle(800);
        check(w.count() == before, QStringLiteral("... after a restart too"));
        w.commit();
        check(waitFor([&] { return w.count() == before + 1; }), QStringLiteral("... and after a change one is made"));
    }
    backup::setProgressHandler(nullptr);
}

struct Dev {
    QString name, backups;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
};

static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name, std::atomic<qint64> *every)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->backups = tmp + QStringLiteral("/backups-") + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    Service::Config cfg;
    cfg.dir = tmp + QLatin1Char('/') + name;
    cfg.identity = d->id.get();
    cfg.deviceName = name;
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    cfg.backupDir = [dir = d->backups] { return dir; };
    cfg.backupKeep = [] { return 5; };
    if (every)
        cfg.backupIntervalMs = [every] { return every->load(); };
    d->svc = std::make_unique<Service>(cfg);
    QString err;
    if (!d->svc->start(&err))
        std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
    return d;
}

static void serviceChecks(const QString &H)
{
    std::printf("== in the service of two devices\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: the service checks are skipped)"));
        return;
    }
    const QString tmp = H + QStringLiteral("/svc");
    std::atomic<qint64> every{3600000};
    auto A = makeDev(tmp, QStringLiteral("Desk"), &every), B = makeDev(tmp, QStringLiteral("Lap"), &every);
    QString ca, cb, err;
    bool fa = false, fb = false;
    {
        QObject ctx;
        QObject::connect(A->svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
        QObject::connect(B->svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
        QObject::connect(A->svc.get(), &Service::pairingFinished, &ctx, [&](bool, const QString &) { fa = true; });
        QObject::connect(B->svc.get(), &Service::pairingFinished, &ctx, [&](bool, const QString &) { fb = true; });
        A->svc->openPairing();
        B->svc->pairWith(QStringLiteral("127.0.0.1"), A->svc->port());
        waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); });
        A->svc->confirmPairing(ca == cb);
        B->svc->confirmPairing(ca == cb);
        waitFor([&] { return fa && fb; });
    }
    const QString folder = makeProject(tmp + QStringLiteral("/proj"), QStringLiteral("Pair"));
    const QString uuid = A->svc->shareProject(folder, &err);
    waitFor([&] { return A->svc->clientSession(uuid) && A->svc->clientSession(uuid)->state() == ClientSession::State::Ready; });
    A->svc->setAccess(uuid, B->id->deviceId(), Role::Editor);
    B->svc->joinProject(A->id->deviceId(), uuid, QStringLiteral("Pair"), QStringLiteral("127.0.0.1"), A->svc->port(), &err);
    const bool ready = waitFor([&] { return B->svc->clientSession(uuid) && B->svc->clientSession(uuid)->state() == ClientSession::State::Ready && B->svc->clientSession(uuid)->replicaReady(); }, 30000);
    check(ready, QStringLiteral("two devices share a project"), err);
    if (!ready)
        return;
    // (the look for a due backup comes a minute after the start; the suite does not wait for it)
    every = 300;
    A->svc->statusActions()->requestBackup(uuid);
    check(waitFor([&] { return A->svc->statusModel()->project(uuid).backup.state == BackupStatus::Done && zipsOf(A->backups).size() == 1; }, 30000), QStringLiteral("the host has made a backup"));
    check(waitFor([&] { return B->svc->statusModel()->project(uuid).backup.lastSuccess.isValid(); }), QStringLiteral("... and the other device knows of it"));
    const QDateTime last = A->svc->statusModel()->project(uuid).backup.lastSuccess;
    QString why;
    A->svc->transferHosting(uuid, B->id->deviceId(), &why);
    check(waitFor([&] { return B->svc->isHosting(uuid) && !A->svc->isHosting(uuid); }, 40000), QStringLiteral("the hosting moves to the other device"), why);
    settle(1500);
    check(zipsOf(B->backups).isEmpty() && B->svc->statusModel()->project(uuid).backup.lastSuccess.toMSecsSinceEpoch() == last.toMSecsSinceEpoch(),
          QStringLiteral("the new host knows the last backup and makes none without a change"),
          QStringLiteral("%1 %2").arg(zipsOf(B->backups).size()).arg(B->svc->statusModel()->project(uuid).backup.lastSuccess.toString(Qt::ISODateWithMs)));
    // a change of this device, committed by its host
    waitFor([&] { return B->svc->clientSession(uuid) && B->svc->clientSession(uuid)->state() == ClientSession::State::Ready; }, 20000);
    const qint64 seq = B->svc->hostSession(uuid)->seq();
    QHash<QString, QByteArray> blobs;
    ClientSession *c = B->svc->clientSession(uuid);
    const QString doc = [&] {
        const QStringList dirs = QDir(B->svc->statusModel()->project(uuid).folder + QStringLiteral("/content")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        return dirs.value(0);
    }();
    c->lock({QStringLiteral("doc:") + doc});
    waitFor([&] { return c->holds(QStringLiteral("doc:") + doc); });
    Unit u;
    u.name = QStringLiteral("doc:") + doc;
    const QByteArray text = "A new line on the second device.\n";
    FileOp f;
    f.path = QStringLiteral("content/%1/text.md").arg(doc);
    f.hash = sha256Hex(text);
    f.size = text.size();
    u.files << f;
    blobs.insert(f.hash, text);
    c->submit({u}, blobs);
    check(waitFor([&] { return B->svc->hostSession(uuid)->seq() > seq; }), QStringLiteral("(a change is committed at the new host)"));
    check(waitFor([&] { return zipsOf(B->backups).size() == 1; }, 90000), QStringLiteral("... and it backs the project up by itself, in its own backup folder, without a window"),
          B->svc->statusModel()->project(uuid).backup.detail);
    check(zipsOf(A->backups).size() == 1, QStringLiteral("the device that hosted before makes none any more"));
    A->svc->stop();
    B->svc->stop();
}

// ---------------------------------------------------------------- the window

static void windowChecks(const QString &H, const QString &shots)
{
    std::printf("== the window\n");
    const QString folder = makeProject(H + QStringLiteral("/projects"), QStringLiteral("Window"), 200000);
    const QString dir = H + QStringLiteral("/bk-window");
    AppSettings &as = AppSettings::instance();
    as.backupDir = dir;
    as.backupKeep = 5;
    as.backupOnOpen = true;
    as.backupOnClose = true;
    as.backupOnManualSave = false;
    as.save();
    FakeDrives d;
    FakeDrives::Drive *sys = d.add(H, GB, 500 * GB, QStringLiteral("sys"));
    MainWindow w;
    w.resize(1300, 850);
    w.show();
    settle(200);
    w.openProject(folder);
    settle(500);
    auto notices = [&w] { return w.findChildren<QMessageBox *>(QStringLiteral("backupDriveFullNotice")); };
    check(w.project() && w.backupDriveFullTold() == 1 && notices().size() == 1 && w.lastBackupProblem().contains(QDir::toNativeSeparators(dir)),
          QStringLiteral("a nearly full drive at opening: one warning beside the text"), w.lastBackupProblem());
    if (!notices().isEmpty()) {
        notices().first()->grab().save(shots + QStringLiteral("/v0111b-warning.png"));
        check(!notices().first()->isModal(), QStringLiteral("... that does not take the keyboard"));
        notices().first()->close();
        settle(100);
    }
    check(w.closeProject() && !w.project() && w.backupDriveFullTold() == 1, QStringLiteral("closing goes on, without a second warning"));
    settle(100);
    w.openProject(folder);
    settle(300);
    as.backupOnManualSave = true;
    as.save();
    check(w.project() && w.manualSave() && w.backupDriveFullTold() == 1 && notices().isEmpty() && w.statusNote().contains(QLatin1String("nearly full")),
          QStringLiteral("opening again and saving by hand: no further warning, only the short line"), w.statusNote());
    sys->free = 100 * GB;
    waitNextSecond();
    check(w.manualSave() && zipsOf(dir).size() == 1, QStringLiteral("with room again the backup is made"));
    sys->free = GB;
    waitNextSecond();
    w.project()->draft()->children.first()->synopsis = QStringLiteral("Something new"); // (0.114.0: without a change no backup is due)
    w.project()->markIndexDirty();
    check(w.closeProject() && w.backupDriveFullTold() == 2 && zipsOf(dir).size() == 1, QStringLiteral("... and a warning comes again when the drive is nearly full again"));
    // the backup the host makes by itself reaches the window through the same words
    backup::tellFullDrive(QStringLiteral("words"));
    settle(100);
    check(w.backupDriveFullTold() == 3 && notices().size() == 1, QStringLiteral("the host's own backup warns through the window"));
    for (QMessageBox *b : notices())
        b->close();

    auto tips = [&](const QString &shot) {
        OptionsDialog dlg(&w, OptionsDialog::Backup);
        dlg.show();
        settle(300);
        dlg.grab().save(shots + QLatin1Char('/') + shot);
        const QSpinBox *keep = dlg.findChild<QSpinBox *>(QStringLiteral("optBackupKeep"));
        return keep ? keep->toolTip() + QLatin1Char('|') + keep->parentWidget()->toolTip() : QString();
    };
    const QString en = tips(QStringLiteral("v0111b-options.png"));
    // (the field's own tooltip goes on with where the setting is kept, as every setting's)
    check(en.startsWith(QLatin1String("0 = no limit\n\n")) && en.contains(QLatin1String("the last backup of each day stays for 30 days"))
              && en.section(QLatin1Char('|'), 0, 0).startsWith(en.section(QLatin1Char('|'), 1)),
          QStringLiteral("File > Options > Backup: the number says what 0 means and that one backup a day stays for 30 days"), en);
    {
        FirstStartDialog first;
        const QSpinBox *keep = first.findChild<QSpinBox *>(QStringLiteral("firstBackupKeep"));
        check(keep && keep->minimum() == 1 && keep->maximum() == 100 && keep->toolTip().contains(QLatin1String("30 days")) && !keep->toolTip().contains(QLatin1String("0 = ")),
              QStringLiteral("the page of the first start keeps its 1 to 100 and says the same, without the 0"), keep ? keep->toolTip() : QString());
    }
    qputenv("QB_LANGUAGE", "de");
    language::install();
    const QString de = tips(QStringLiteral("v0111b-options-de.png"));
    check(de.startsWith(QLatin1String("0 = keine Begrenzung\n\n")) && de.contains(QStringLiteral("30 Tage lang")), QStringLiteral("... in German: 0 = keine Begrenzung"), de);
    const QString reason = backupReasonText(QStringLiteral("disk-full"), QString());
    check(reason.startsWith(QStringLiteral("Das Laufwerk für die Sicherungen")), QStringLiteral("... and the reason that other devices show"), reason);
    qunsetenv("QB_LANGUAGE");
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const QString H = home.path();
    qputenv("HOME", H.toUtf8());
    qputenv("XDG_CONFIG_HOME", (H + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (H + QLatin1String("/data")).toUtf8());
    // (Windows 0.111.0) the work folder too lies below H, whose drive the suite gives sizes to (the test run names another drive's folder)
    qputenv("QB_DATA_DIR", (H + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (H + QLatin1String("/run")).toUtf8());
    QDir().mkpath(H + QLatin1String("/run"));
    QFile::setPermissions(H + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    const QString shots = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(shots);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    AppSettings::instance().load();
    QDir().mkpath(H + QStringLiteral("/projects"));

    nameChecks();
    ruleChecks();
    folderChecks(H);
    waitingRule(H);
    besideChecks(H);
    driveChecks(H);
    hostChecks(H);
    serviceChecks(H);
    windowChecks(H, shots);

    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/..");
    const QString manual = QString::fromUtf8(readAll(src + QStringLiteral("/docs/manual.md")));
    check(manual.contains(QLatin1String("one backup of each day")) && manual.contains(QLatin1String("nearly full")) && !manual.contains(QLatin1String("Only the host makes backups")),
          QStringLiteral("the manual says which backups stay, what a nearly full drive does, and who backs up a shared project"));
    check(QString::fromUtf8(readAll(src + QStringLiteral("/docs/CHANGES.md"))).contains(QLatin1String("## Windows 0.111.0")), QStringLiteral("docs/CHANGES.md has the entry of Windows 0.111.0"));

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
