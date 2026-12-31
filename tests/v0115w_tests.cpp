// Windows 0.115.0: the program's folder is moved (another folder, a USB stick with another drive letter), and its joined projects come along (core/MovedFolder.h).
//
//   paths     which text follows, and which stays
//   joined    a device whose program lies on a stick has joined a project; words were written without a connection; the stick is somewhere else then
//   before    the same with a data folder of 0.114, which has no note of its place
//   copy      a copy of the folder, another Quillbinder at the old place, and a file that cannot be written
//   drive     the stick gets another letter (subst), and has projects beside the program
//
//   ./qb_v0115w_tests /tmp/shots          (QB_V0115W_PART=<paths|joined|...>: that part alone)
// Exit code = number of failed checks.
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MovedFolder.h"
#include "core/Project.h"
#include "core/collab/ClientSession.h"
#include "core/collab/HostSession.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "ui/SharedFolder.h"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int total = 0;
#define QS(s) QStringLiteral(s)

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    ++total;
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
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static bool copyFolder(const QString &from, const QString &to)
{
    QDirIterator it(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    bool ok = QDir().mkpath(to);
    while (it.hasNext()) {
        const QString f = it.next(), t = to + f.mid(from.size());
        ok = QDir().mkpath(QFileInfo(t).absolutePath()) && QFile::copy(f, t) && ok;
    }
    return ok;
}
static QByteArray json(const QJsonValue &v) { return v.isArray() ? QJsonDocument(v.toArray()).toJson() : QJsonDocument(v.toObject()).toJson(); }
// everything below a folder, without the notes of the place
static QMap<QString, QByteArray> below(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        if (const QString f = it.next(); !f.endsWith(QS("/place.json")) && !f.endsWith(QS("/place.lock")))
            m.insert(f.mid(folder.size()), readAll(f));
    return m;
}
static QString iniOf(const QString &data) { return data + QS("/settings/Quillbinder/Quillbinder.ini"); }

// ================================================================ which text follows

static void testPaths(const QString &tmp)
{
    std::printf("== which text follows\n");
    using portable::followedPath;
    const QString from = QS("E:/Quillbinder/data"), to = QS("F:/Writing/Quillbinder/data");
    const auto is = [&](const char *was, const char *now) { return followedPath(QString::fromUtf8(was), from, to) == QString::fromUtf8(now); };
    check(is("E:/Quillbinder/data", "F:/Writing/Quillbinder/data") && is("E:/Quillbinder/data/livesync/replicas/1/The Pier.quillbinder", "F:/Writing/Quillbinder/data/livesync/replicas/1/The Pier.quillbinder"),
          QS("the data folder, and what lies in it"));
    check(is("E:\\Quillbinder\\data\\layouts", "F:\\Writing\\Quillbinder\\data\\layouts") && is("e:/QUILLBINDER/Data/x", "F:/Writing/Quillbinder/data/x"), QS("with the other slashes, and in other capital letters"));
    check(is("1234 E:/Quillbinder/data/a", "1234 F:/Writing/Quillbinder/data/a") && is("file:///E:/Quillbinder/data/a", "file:///F:/Writing/Quillbinder/data/a"), QS("behind other words, and in an address"));
    check(is("E:/Quillbinder/data2/x", "E:/Quillbinder/data2/x") && is("E:/Quillbinder/database", "E:/Quillbinder/database") && is("C:/Novels/E:/x", "C:/Novels/E:/x") && is("", "") && is("Grüße", "Grüße"), QS("a longer name, another place, and other words stay"));
    check(is("F:/Writing/Quillbinder/data/x", "F:/Writing/Quillbinder/data/x"), QS("what followed already stays"));
    // beside the data folder
    const QString old = tmp + QS("/old/Quillbinder"), now = tmp + QS("/new/Quillbinder");
    put(now + QS("/Novels/A/A.qbx"), "a");
    put(now + QS("/Novels/B/B.qbx"), "b");
    put(old + QS("/Novels/B/B.qbx"), "b");
    const auto beside = [&](const QString &n) { return followedPath(old + n, old + QS("/data"), now + QS("/data")); };
    check(beside(QS("/Novels/A/A.qbx")) == now + QS("/Novels/A/A.qbx"), QS("a project in the program's folder that came along follows"));
    check(beside(QS("/Novels/B/B.qbx")) == old + QS("/Novels/B/B.qbx") && beside(QS("/Novels/C/C.qbx")) == old + QS("/Novels/C/C.qbx"), QS("... one that is still there stays, and one that is nowhere, too"));
}

// ================================================================ devices

struct Dev {
    QString name, dir, backups;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QStringList notices;
    QString deviceId() const { return id->deviceId(); }
    void start()
    {
        Service::Config cfg;
        cfg.dir = dir;
        cfg.identity = id.get();
        cfg.deviceName = name;
        cfg.address = QHostAddress(QHostAddress::LocalHost);
        cfg.port = port;
        cfg.discovery = false;
        cfg.localSocket = false;
        cfg.backupDir = [b = backups] { return b; };
        cfg.backupKeep = [] { return 3; };
        svc = std::make_unique<Service>(cfg);
        QObject::connect(svc.get(), &Service::notice, svc.get(), [this](const QString &t) { notices << t; });
        QString err;
        if (!svc->start(&err))
            std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
        port = svc->port();
    }
    void stop()
    {
        if (svc)
            svc->stop();
        svc.reset();
    }
    quint16 port = 0;
};
static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + QLatin1Char('/') + name;
    d->backups = tmp + QS("/backups-") + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    d->start();
    return d;
}
static bool pair(Dev &host, Dev &guest)
{
    QString ca, cb;
    QObject ctx;
    bool fh = false, fg = false, okh = false, okg = false;
    QObject::connect(host.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
    QObject::connect(guest.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
    QObject::connect(host.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fh = true; okh = ok; });
    QObject::connect(guest.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fg = true; okg = ok; });
    if (!host.svc->openPairing())
        return false;
    guest.svc->pairWith(QS("127.0.0.1"), host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); }))
        return false;
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    return okh && okg;
}

// a window without a face: the project opened as a window opens it
struct Win {
    std::unique_ptr<ServiceClient> link;
    std::unique_ptr<Project> p;
    QString error;
    bool open(Dev &d, const QString &folder)
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        d.svc->attachWindow(pr.a);
        link = std::make_unique<ServiceClient>(pr.b);
        if (const ServiceClient::Attached a = link->attach(folder, false); !a.ok) {
            error = QS("not attached: ") + a.code + QLatin1Char(' ') + a.text;
            return false;
        }
        p = Project::open(folder, &error, link->follower());
        link->follower()->capture().setListener([c = link.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        link->follow();
        QObject::connect(link.get(), &ServiceClient::eventApplied, link.get(), [this](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &) {
            takeIn(p.get(), link.get(), own, ops, paths);
        });
        return bool(p);
    }
    QString text(const QString &doc) { return p ? p->docs()->text(doc)->toPlainText() : QS("(not open: %1)").arg(error); }
    void adds(const QString &doc, const QString &words) // the writer goes on at the end of what the window shows
    {
        if (!p)
            return;
        QTextCursor c(p->docs()->text(doc));
        c.movePosition(QTextCursor::End);
        c.insertText(words);
        p->save(&error);
    }
    void close()
    {
        p.reset();
        link.reset();
    }
    ~Win() { close(); }
};


// a project of the desk, joined by a program that lies on a stick
struct Stick {
    std::unique_ptr<Dev> H, C;
    QString root, uuid, folderH, folderC, one;
    QString data() const { return root + QS("/Quillbinder/data"); }
    QByteArray in(const QString &folder) const { return readAll(folder + QS("/content/") + one + QS("/text.md")); }
    bool bothHave(const QByteArray &words) const { return in(folderH).contains(words) && in(folderC).contains(words); }
    bool ready() const
    {
        return waitFor([&] { const ClientSession *c = C->svc->clientSession(uuid); return c && !c->isLoopback() && c->state() == ClientSession::State::Ready; }, 30000);
    }
    // the program ends, the folder is another one, and the program starts there
    bool move(const QString &to, portable::FolderMove *m)
    {
        C->stop();
        QDir().mkpath(QFileInfo(to).absolutePath());
        if (!waitFor([&] { return QDir().rename(root, to); }, 5000))
            return false;
        const QString rel = folderC.mid(root.size());
        root = to;
        folderC = root + rel;
        *m = portable::followMovedData(data());
        C->dir = data() + QS("/livesync");
        C->start();
        return true;
    }
    QString placeIn(const char *file) const { return QString::fromUtf8(readAll(data() + QLatin1String(file))); }
};
static std::unique_ptr<Stick> makeStick(const QString &tmp, const QString &root)
{
    auto s = std::make_unique<Stick>();
    s->root = root;
    s->H = makeDev(tmp, QS("Desk"));
    s->C = std::make_unique<Dev>();
    s->C->name = QS("Stick");
    s->C->dir = s->data() + QS("/livesync");
    s->C->backups = tmp + QS("/backups-Stick");
    s->C->id = net::DeviceIdentity::createEphemeral(s->C->name);
    s->C->start();
    if (!pair(*s->H, *s->C))
        return nullptr;
    QString err;
    {
        auto p = Project::create(tmp + QS("/Harbor"), QS("Harbor"), &err);
        BinderItem *i = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("The Pier"));
        p->docs()->text(i->id)->setPlainText(QS("First."));
        s->one = i->id;
        p->save(&err);
        s->folderH = p->folderPath();
    }
    s->uuid = s->H->svc->shareProject(s->folderH, &err);
    s->H->svc->setAccess(s->uuid, s->C->deviceId(), Role::Editor);
    s->folderC = s->C->svc->joinProject(s->H->deviceId(), s->uuid, QS("Harbor"), QS("127.0.0.1"), s->H->svc->port(), &err);
    if (!s->ready() || !s->folderC.startsWith(s->data() + QS("/livesync/replicas/"))) {
        std::printf("      %s %s\n", qPrintable(s->folderC), qPrintable(err));
        return nullptr;
    }
    // what else names the folder: the settings, the keys, a cleanup, a backup that is due
    {
        QSettings ini(iniOf(s->data()), QSettings::IniFormat);
        ini.setValue(QS("recent/projects"), QStringList{s->folderC + QS("/Harbor.qbx"), QS("C:/Novels/Other/Other.qbx")});
        ini.setValue(QS("app/lastProject"), QDir::toNativeSeparators(s->folderC));
        ini.setValue(QS("livesync/syncedFolderTold"), QStringList{s->uuid + QLatin1Char(' ') + s->folderC});
        ini.setValue(QS("window/state"), QByteArray("\x00\xff\x01 state", 9));
        ini.setValue(QS("editor/width"), 720);
        ini.setValue(QS("app/name"), QS("Grüße, \"Pier\""));
    }
    put(s->data() + QS("/keyring/projects/0123456789abcdef0123456789abcdef.json"), json(QJsonObject{{QS("set"), QS("0123456789abcdef0123456789abcdef")}, {QS("folder"), s->folderC}, {QS("oldFolder"), QString()}}));
    put(s->data() + QS("/cleanups.json"), json(QJsonArray{QJsonObject{{QS("place"), tmp + QS("/backups-Stick/x")}, {QS("project"), s->folderC}, {QS("moving"), false}}}));
    put(s->data() + QS("/backups-due.txt"), (QS("C:/Novels/Other/Other.qbx\n") + s->folderC + QS("/Harbor.qbx\n")).toUtf8());
    return s;
}
// every file names the new place, and nothing else changed in it
static void checkFiles(const Stick &s, const QString &old)
{
    QStringList bad;
    for (const char *f : {"/livesync/registry.json", "/keyring/projects/0123456789abcdef0123456789abcdef.json", "/cleanups.json", "/backups-due.txt"})
        if (const QString t = s.placeIn(f); t.contains(old) || !t.contains(s.folderC))
            bad << QLatin1String(f) + QLatin1Char(' ') + t;
    check(bad.isEmpty(), QS("... the lists of the shared projects, the keys, the cleanups, and the backups that are due name the new place"), bad.join(QLatin1Char('\n')));
    QSettings ini(iniOf(s.data()), QSettings::IniFormat);
    check(ini.value(QS("recent/projects")).toStringList() == QStringList({s.folderC + QS("/Harbor.qbx"), QS("C:/Novels/Other/Other.qbx")}) && ini.value(QS("app/lastProject")).toString() == QDir::toNativeSeparators(s.folderC)
              && ini.value(QS("livesync/syncedFolderTold")).toStringList() == QStringList{s.uuid + QLatin1Char(' ') + s.folderC},
          QS("... the recent projects in the settings, too"), QString::fromUtf8(readAll(iniOf(s.data()))));
    check(ini.value(QS("window/state")).toByteArray() == QByteArray("\x00\xff\x01 state", 9) && ini.value(QS("editor/width")).toInt() == 720 && ini.value(QS("app/name")).toString() == QS("Grüße, \"Pier\""), QS("... and every other setting is as it was"));
}

static void testJoined(const QString &tmp)
{
    std::printf("== the program's folder is moved\n");
    auto s = makeStick(tmp, tmp + QS("/stick one"));
    check(bool(s), QS("a program on a stick has joined a project"));
    if (!s)
        return;
    portable::FolderMove m = portable::followMovedData(s->data());
    const QByteArray note = readAll(s->data() + QS("/place.json"));
    check(m.from.isEmpty() && m.files.isEmpty() && note.contains("\"data\""), QS("the first start notes where the data folder lies"));
    const auto was = below(s->data());
    check(portable::followMovedData(s->data()).from.isEmpty() && below(s->data()) == was && readAll(s->data() + QS("/place.json")) == note, QS("... and the next start at the same place changes nothing"));
    // words that no other device has yet
    s->H->stop();
    {
        Win w;
        check(waitFor([&] { return w.open(*s->C, s->folderC); }), QS("(a window, without the other device)"), w.error);
        waitFor([&] { const ClientSession *c = s->C->svc->clientSession(s->uuid); return c && c->isLoopback(); }, 20000);
        w.adds(s->one, QS(" Written on the road."));
        check(waitFor([&] { return s->in(s->folderC).contains("Written on the road."); }), QS("(a sentence is written on the road)"));
        w.close();
    }
    const QString old = s->root;
    check(s->move(tmp + QS("/another place/stick"), &m) && m.from == old + QS("/Quillbinder/data") && m.files.size() == 5 && m.failed.isEmpty() && !m.copy, QS("the folder is moved: the next start finds that out"),
          m.from + QLatin1Char(' ') + m.files.join(QLatin1Char(' ')) + m.failed.join(QLatin1Char(' ')));
    checkFiles(*s, old);
    RegistryEntry e;
    check(Registry(s->C->dir).findByFolder(s->folderC, &e) && e.uuid == s->uuid && !e.host && livesync::elsewhere(s->C->dir, s->folderC) == livesync::Elsewhere::No, QS("the joined project is the shared one at its new place: nothing is asked"), e.folder);
    s->H->start();
    check(s->ready() && waitFor([&] { return s->bothHave("Written on the road."); }, 30000), QS("... it is connected again, and the words from the road reach the other device"), QString::fromUtf8(s->in(s->folderH)));
    {
        Win w;
        check(w.open(*s->C, s->folderC), QS("(a window)"), w.error);
        w.adds(s->one, QS(" At the new place."));
        check(waitFor([&] { return s->bothHave("At the new place."); }, 20000), QS("... what is written there, too"));
        w.close();
    }
    check(!QFileInfo::exists(old), QS("... and nothing is made at the old place"));
    check(portable::followMovedData(s->data()).from.isEmpty() && readAll(s->data() + QS("/place.json")) != note, QS("the new place is noted"));
    s->C->stop();
    s->H->stop();
}

static void testBefore(const QString &tmp)
{
    std::printf("== a data folder of 0.114 that was moved before the update\n");
    auto s = makeStick(tmp, tmp + QS("/stick"));
    check(bool(s) && !QFileInfo::exists(s->data() + QS("/place.json")), QS("a program on a stick has joined a project, and has no note of its place"));
    if (!s)
        return;
    const QString old = s->root;
    portable::FolderMove m;
    check(s->move(tmp + QS("/moved/stick"), &m) && m.from == old + QS("/Quillbinder/data") && m.files.size() == 5, QS("its joined project tells where it was"), m.from + QLatin1Char(' ') + m.files.join(QLatin1Char(' ')));
    checkFiles(*s, old);
    check(s->ready() && QFileInfo::exists(s->data() + QS("/place.json")), QS("... and it is connected again"));
    s->C->stop();
    s->H->stop();
}

static void testCopy(const QString &tmp)
{
    std::printf("== a copy, another program, and a file that cannot be written\n");
    auto s = makeStick(tmp, tmp + QS("/stick"));
    check(bool(s), QS("(a program on a stick has joined a project)"));
    if (!s)
        return;
    s->C->stop();
    s->H->stop();
    portable::followMovedData(s->data());
    const QString copy = tmp + QS("/copy");
    check(copyFolder(s->root, copy), QS("(the stick's folder is copied by hand)"));
    const auto was = below(copy);
    const QByteArray note = readAll(copy + QS("/Quillbinder/data/place.json"));
    portable::FolderMove m = portable::followMovedData(copy + QS("/Quillbinder/data"));
    check(m.copy && m.files.isEmpty() && below(copy) == was && readAll(copy + QS("/Quillbinder/data/place.json")) == note, QS("the copy is started while the old folder is there: nothing changes (two copies of a joined project are never written under one name)"));
    // the old folder goes; another Quillbinder has its place
    check(QDir(s->root).removeRecursively() && put(s->data() + QS("/place.json"), json(QJsonObject{{QS("data"), s->data()}, {QS("id"), QS("another one")}})), QS("(the old folder goes, and another Quillbinder comes to its place)"));
    const QString old = s->root;
    s->root = copy;
    s->folderC = copy + s->folderC.mid(old.size());
    qputenv("QB_TEST_WRITE_FAILS", "5|the drive is full|cleanups.json");
    m = portable::followMovedData(s->data());
    qunsetenv("QB_TEST_WRITE_FAILS");
    check(m.failed == QStringList(s->data() + QS("/cleanups.json")) && readAll(s->data() + QS("/place.json")) == note, QS("a list cannot be written: the place is not noted, so the next start goes on"), m.failed.join(QLatin1Char(' ')));
    m = portable::followMovedData(s->data());
    check(m.from == old + QS("/Quillbinder/data") && m.files == QStringList(s->data() + QS("/cleanups.json")) && m.failed.isEmpty(), QS("... and does what was left"), m.files.join(QLatin1Char(' ')));
    checkFiles(*s, old);
}

static void testDrive(const QString &tmp)
{
    std::printf("== a stick gets another drive letter\n");
    QStringList letters;
    for (char l = 'Q'; l <= 'Y' && letters.size() < 2; ++l)
        if (!QFileInfo::exists(QLatin1Char(l) + QS(":/")))
            letters << QLatin1Char(l) + QS(":");
    const QString root = tmp + QS("/stick"), other = tmp + QS("/another stick");
    QDir().mkpath(other);
    put(root + QS("/Novels/The Weir/The Weir.qbx"), "x");
    const auto subst = [](const QString &letter, const QString &to) { return QProcess::execute(QS("subst"), {letter, to}) == 0; };
    check(letters.size() == 2 && subst(letters.at(0), QDir::toNativeSeparators(root)) && QFileInfo::exists(letters.at(0) + QS("/Novels")), QS("(a stick has the letter %1)").arg(letters.value(0)));
    const QString a = letters.value(0), b = letters.value(1), rel = QS("/Quillbinder/data");
    const QString replica = QS("/livesync/replicas/1/Harbor.quillbinder");
    put(a + rel + replica + QS("/Harbor.qbx"), "x");
    const QString uuid = QS("00000000-0000-0000-0000-000000000001"), own = QS("00000000-0000-0000-0000-000000000002");
    put(a + rel + QS("/livesync/registry.json"), json(QJsonObject{{QS("v"), 1}, {QS("projects"), QJsonArray{QJsonObject{{QS("uuid"), uuid}, {QS("role"), QS("client")}, {QS("folder"), a + rel + replica}},
                                                                                                         QJsonObject{{QS("uuid"), own}, {QS("role"), QS("host")}, {QS("folder"), a + QS("/Novels/The Weir")}}}}}));
    {
        QSettings ini(iniOf(a + rel), QSettings::IniFormat);
        ini.setValue(QS("recent/projects"), QStringList{a + QS("/Novels/The Weir/The Weir.qbx"), a + QS("/Novels/Gone/Gone.qbx"), tmp + QS("/x.qbx")});
    }
    check(portable::followMovedData(a + rel).from.isEmpty(), QS("(the place is noted)"));
    check(subst(a, QS("/D")) && subst(a, QDir::toNativeSeparators(other)) && subst(b, QDir::toNativeSeparators(root)), QS("(now it has the letter %1, and another stick has the old one)").arg(b));
    const portable::FolderMove m = portable::followMovedData(b + rel);
    const Registry reg(b + rel + QS("/livesync"));
    RegistryEntry e, f;
    check(m.from == a + rel && reg.find(uuid, &e) && e.folder == b + rel + replica && reg.find(own, &f) && f.folder == b + QS("/Novels/The Weir"), QS("the joined project follows, and a shared one that lies beside the program on the stick"), m.from + QLatin1Char(' ') + e.folder + QLatin1Char(' ') + f.folder);
    check(QSettings(iniOf(b + rel), QSettings::IniFormat).value(QS("recent/projects")).toStringList() == QStringList({b + QS("/Novels/The Weir/The Weir.qbx"), a + QS("/Novels/Gone/Gone.qbx"), tmp + QS("/x.qbx")}),
          QS("... the recent projects, too; one that is not on the stick stays as it was"), QSettings(iniOf(b + rel), QSettings::IniFormat).value(QS("recent/projects")).toStringList().join(QLatin1Char(' ')));
    subst(a, QS("/D"));
    subst(b, QS("/D"));
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program)
    QTemporaryDir home;
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/data/Quillbinder")).toUtf8());
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QApplication app(argc, argv);
    QTemporaryDir tmpDir;
    const QString tmp = QDir::cleanPath(QFileInfo(tmpDir.path()).canonicalFilePath());
    const QString only = qEnvironmentVariable("QB_V0115W_PART");
    const auto want = [&](const char *n) { return only.isEmpty() || only == QLatin1String(n); };
    if (want("paths"))
        testPaths(tmp + QS("/paths"));
    if (net::DeviceIdentity::available()) {
        if (want("joined"))
            testJoined(tmp + QS("/joined"));
        if (want("before"))
            testBefore(tmp + QS("/before"));
        if (want("copy"))
            testCopy(tmp + QS("/copy"));
    } else {
        check(true, QS("(this build has no Botan TLS: skipped)"));
    }
    if (want("drive"))
        testDrive(tmp + QS("/drive"));
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures);
    return failures > 100 ? 100 : failures;
}
