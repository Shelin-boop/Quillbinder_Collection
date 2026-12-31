// 0.114.0: a shared project in a folder that a sync program (OneDrive, Dropbox ...) keeps in step as well (collab/KnownFiles.h). Up to 0.113 an older
// text that such a program put there was taken for the newest one: the window showed it, and the next sentence replaced the newer text on every device.
//
//   names      which name is a sync program's copy, and which *.qbx is the project's file
//   list       the list of what Live Sync itself put into the folder: on the drive, cut off, older, unknown, and missing files
//   joined     a device that joined: an older text, an unknown one, an older project file, copies beside the files, files that are gone; the window
//              open and closed, connected and away
//   host       the same in the folder of the device that shares
//   before     the first start of this version with a project that was shared before it
//   unlike     0.115.0: another program wrote into the sharing device's folder before that device had a list: no device could take the hosting over any more
//   off        what the device's own program wrote is never moved aside: written while Live Sync was off, or not noted because the power failed
//   encrypted  an encrypted project
//   window     the program's own window: the question, and what it says
//   held       (Windows) the sync program has a file open that is to be moved or replaced, and a folder that has two names
//   cleaned    Check and Clean Up of a shared project below OneDrive (0.115.0): cleaned, undone, and everything that went brought back by the sync program, afterward or at once
//
//   xvfb-run -a ./qb_v0114f_tests /tmp/shots          (QB_V0114F_PART=<names|list|...>: that part alone)
// Exit code = number of failed checks.
#include "core/BinderItem.h"
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MindMap.h"
#include "core/Project.h"
#include "core/ProjectCheck.h"
#include "core/ProjectCleanup.h"
#include "core/SafeSave.h"
#include "core/Snapshots.h"
#include "core/SyncSafety.h"
#include "core/collab/ClientSession.h"
#include "core/collab/HostSession.h"
#include "core/collab/KnownFiles.h"
#include "core/collab/PathClass.h"
#include "core/collab/Questions.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/ProjectQuestions.h"
#include "ui/SharedFolder.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int total = 0;
static QString outDir;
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
static void settle(int ms = 150)
{
    waitFor([] { return false; }, ms);
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// what a sync program does: the bytes as they are, with a time of their own
static bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush()
        && f.setFileTime(QDateTime::currentDateTime().addSecs(-7200), QFileDevice::FileModificationTime);
}
static QString sha(const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()); }
static QByteArray plainOf(const QString &path)
{
    QByteArray b;
    vault::readFile(path, &b);
    return b;
}
static QStringList kept(const QString &folder) { return QDir(folder + QS("/settings/conflicts")).entryList(QDir::Files, QDir::Name); }
static bool keptHolds(const QString &folder, const QByteArray &words)
{
    for (const QString &n : kept(folder))
        if (plainOf(folder + QS("/settings/conflicts/") + n).contains(words))
            return true;
    return false;
}

// ================================================================ names

static void testNames(const QString &tmp)
{
    std::printf("== which file is a sync program's copy\n");
    const auto is = [](const char *n, const char *of) { return syncsafe::isCopyNameOf(QString::fromUtf8(n), QString::fromUtf8(of)); };
    check(is("text-LAPTOP.rtf", "text.rtf") && is("text (Desk's conflicted copy 2026-12-30).md", "text.md") && is("notes-LAPTOP-safeBackup-0001.rtf", "notes.rtf") && is("text_conflict.md", "text.md"),
          QS("the names that such programs give are known by their beginning"));
    check(!is("text.rtf", "text.rtf") && !is("texts.rtf", "text.rtf") && !is("text2.rtf", "text.rtf") && !is("text-LAPTOP.md", "text.rtf") && !is("notes.rtf", "text.rtf") && !is("text", "text.rtf"),
          QS("... and other files are none"));
    check(syncsafe::withoutCopies({QS("The Pier-LAPTOP.qbx"), QS("The Pier.qbx")}) == QStringList(QS("The Pier.qbx")) && syncsafe::withoutCopies({QS("One.qbx"), QS("Two.qbx")}).size() == 2,
          QS("of two project files the copy is left out"));
    const QString folder = tmp + QS("/Some Folder.quillbinder");
    put(folder + QS("/The Pier-LAPTOP.qbx"), "x");
    check(syncsafe::projectFileIn(folder) == QLatin1String("The Pier-LAPTOP.qbx"), QS("a project file with such a name that stands alone is the project's"));
    put(folder + QS("/The Pier.qbx"), "x");
    check(syncsafe::projectFileIn(folder) == QLatin1String("The Pier.qbx"), QS("beside its original it is not, though it comes first in the list"));
    QFile f(folder + QS("/The Pier.qbx"));
    f.open(QIODevice::ReadWrite);
    f.setFileTime(QDateTime::currentDateTime().addDays(-3), QFileDevice::FileModificationTime);
    f.close();
    check(QFileInfo(Project::resolveProjectFile(folder)).fileName() == QLatin1String("The Pier.qbx"), QS("... also when the copy is the newer file: the project opens with its own"));
    put(folder + QS("/Some Folder.quillbinder.qbx"), "x");
    check(syncsafe::projectFileIn(folder) == QLatin1String("Some Folder.quillbinder.qbx"), QS("the one named like the folder comes first, as at the opening"));
}

// ================================================================ the list

static void testList(const QString &tmp)
{
    std::printf("== the list of what Live Sync put into the folder\n");
    QDir().mkpath(tmp);
    const QString file = tmp + QS("/files-1"), text = QS("content/A/text.md"), notes = QS("content/A/notes.md");
    const auto of = [](const QMap<QString, QByteArray> &files) {
        Manifest m;
        for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
            ManifestEntry e;
            e.path = it.key();
            e.size = it.value().size();
            e.sha256 = sha(it.value());
            m.entries << e;
        }
        return m;
    };
    {
        KnownFiles k(file);
        check(k.isNew(), QS("a new list knows nothing"));
        k.follow(of({{text, "one"}, {notes, "n"}, {QS("encryption.json"), "keys"}}));
        k.stateIs(1, 5);
        check(!k.isNew() && k.now(text) == sha("one") && !k.knows(QS("encryption.json")), QS("it follows a list of files; the marker of an encrypted project is none of its business"));
    }
    {
        KnownFiles k(file);
        check(!k.isNew() && k.epoch() == 1 && k.seq() == 5 && k.now(text) == sha("one"), QS("the next start reads it"));
        k.comes(text, sha("two"));
        k.is(text, sha("two"));
        k.comes(text, sha("three"));
        k.write();
        check(k.isOwn(text, sha("one")) && k.isOwn(text, sha("two")) && k.isOwn(text, sha("three")) && !k.isOwn(text, sha("four")) && !k.isOwn(text, QString()),
              QS("before, now, and on its way are its own contents, another one is not"));
    }
    check(QFileInfo(file + QS(".log")).size() > 0 && QFileInfo(file + QS(".log")).size() < 1000, QS("a change is a short line on the drive"));
    {
        QFile f(file + QS(".log"));
        f.open(QIODevice::WriteOnly | QIODevice::Append);
        f.write("[\"is\",\"content/A/text.md\",\"cut o"); // (the power fails)
    }
    {
        KnownFiles k(file);
        check(k.now(text) == sha("two") && k.isOwn(text, sha("three")), QS("a line that was cut off is none"));
        const auto found = k.compare(of({{text, "three"}, {notes, "n"}}));
        check(found.isEmpty(), QS("the content that was on its way counts as Live Sync's own (the program ended before it noted the end)"));
        const auto older = k.compare(of({{text, "one"}, {QS("content/B/text.md"), "b"}}));
        check(older.older == QStringList(text) && older.gone == QStringList(notes) && older.other == QStringList(QS("content/B/text.md")), QS("older, gone, and unknown files are told apart"));
        const auto one = k.compare(of({{text, "x"}}), {text});
        check(one.other == QStringList(text) && one.gone.isEmpty(), QS("... also for one file alone"));
        for (int i = 0; i < 400; ++i)
            k.is(text, sha("v" + QByteArray::number(i)));
        k.stateIs(1, 6);
        check(k.isOwn(text, sha("v300")) && !k.isOwn(text, sha("v20")), QS("the last 150 contents of a file are kept, not all"));
        for (int i = 0; i < 4000; ++i)
            k.is(QS("content/%1/text.md").arg(i % 40), sha("w" + QByteArray::number(i)));
        k.write();
    }
    {
        KnownFiles k(file);
        check(k.now(QS("content/39/text.md")) == sha("w3999") && k.isOwn(QS("content/39/text.md"), sha("w39")) && QFileInfo(file + QS(".log")).size() < 600 * 1024,
              QS("when much has gathered the whole list is written, and says the same"), QString::number(QFileInfo(file + QS(".log")).size()));
        k.is(text, QString());
        k.write();
    }
    {
        const KnownFiles k(file);
        check(k.knows(text) && k.now(text).isEmpty() && k.compare(of({{text, "v399"}}), {text}).older == QStringList(text), QS("a file that Live Sync removed and that is back is an older one"));
    }
    KnownFiles::remove(file);
    check(QDir(tmp).entryList({QS("files-1*")}, QDir::Files).isEmpty() && KnownFiles(file).isNew(), QS("removed, it is a new one again"));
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

struct Two {
    std::unique_ptr<Dev> H, C; // the one that shares, the one that joined
    QString uuid, folderH, folderC, one, two, three;
    QString path(const QString &doc, const char *what = "text.md") const { return QS("/content/") + doc + QLatin1Char('/') + QLatin1String(what); }
    QByteArray inH(const QString &doc) const { return readAll(folderH + path(doc)); }
    QByteArray inC(const QString &doc) const { return readAll(folderC + path(doc)); }
    bool bothHave(const QString &doc, const QByteArray &words) const { return inH(doc).contains(words) && inC(doc).contains(words); }
    bool same(QString *what = nullptr) const
    {
        Manifest a, b;
        Manifest::scan(folderH, QString(), {}, &a);
        Manifest::scan(folderC, QString(), {}, &b);
        const ManifestDiff d = compare(a, b);
        if (what)
            *what = (d.fetch + d.remove).join(QLatin1Char(' '));
        return d.fetch.isEmpty() && d.remove.isEmpty() && !a.entries.isEmpty();
    }
    ClientSession *session() const { return C->svc->clientSession(uuid); }
    bool ready(int ms = 30000) const
    {
        return waitFor([&] { const ClientSession *c = session(); return c && !c->isLoopback() && c->state() == ClientSession::State::Ready; }, ms);
    }
    bool isAway() const { const ClientSession *c = session(); return c && c->isLoopback(); }
    void cut(bool on) const
    {
        for (const auto &x : {std::pair(H.get(), C.get()), std::pair(C.get(), H.get())})
            if (const QString f = x.first->dir + QS("/ls-block.txt"); on)
                put(f, x.second->deviceId().toUtf8());
            else
                QFile::remove(f);
    }
    int questions() const { return int(questionsIn(folderH).size()); }
    // both versions of the only question there is
    bool questionHolds(const QByteArray &a, const QByteArray &b, QString *what = nullptr) const
    {
        const QList<Conflict> l = questionsIn(folderH);
        if (l.size() != 1)
            return false;
        QByteArray all = inH(l.first().doc);
        vault::Scope scope(folderH);
        QDirIterator it(folderH + QS("/conflicts"), QDir::Files);
        while (it.hasNext())
            all += plainOf(it.next());
        all += plainOf(folderH + path(l.first().doc));
        if (what)
            *what = QString::fromUtf8(all);
        return all.contains(a) && all.contains(b);
    }
};
static std::unique_ptr<Two> makeTwo(const QString &tmp, const QString &name, const std::function<bool(const QString &folder)> &beforeSharing = {}, const QString &in = QString())
{
    auto s = std::make_unique<Two>();
    s->H = makeDev(tmp, name + QS(" Desk"));
    s->C = makeDev(tmp, name + QS(" Laptop"));
    if (!pair(*s->H, *s->C))
        return nullptr;
    QString err;
    {
        auto p = Project::create((in.isEmpty() ? tmp : in) + QLatin1Char('/') + name, name, &err);
        const auto make = [&](const QString &title, const QString &text) {
            BinderItem *i = p->model()->createItem(p->draft(), -1, ItemType::Text, title);
            p->docs()->text(i->id)->setPlainText(text);
            return i->id;
        };
        s->one = make(QS("The Pier"), QS("First."));
        s->two = make(QS("The Lamp"), QS("Light."));
        s->three = make(QS("The Bell"), QS("Bell."));
        p->save(&err);
        s->folderH = p->folderPath();
    }
    if (beforeSharing && !beforeSharing(s->folderH))
        return nullptr;
    s->uuid = s->H->svc->shareProject(s->folderH, &err);
    s->H->svc->setAccess(s->uuid, s->C->deviceId(), Role::Editor);
    s->folderC = s->C->svc->joinProject(s->H->deviceId(), s->uuid, name, QS("127.0.0.1"), s->H->svc->port(), &err);
    return s->ready() ? std::move(s) : nullptr;
}
static bool answered(Two &s, Dev &d, Keep keep)
{
    QString why;
    AnswerTexts texts;
    texts.kept = QS("Kept");
    texts.copy = QS("Copy");
    const bool ok = waitFor([&] { return d.svc->questions(s.uuid).size() == 1; }) && waitFor([&] { return d.svc->answerQuestion(s.uuid, d.svc->questions(s.uuid).first().id, keep, texts, &why); }, 5000)
                    && waitFor([&] { return s.questions() == 0 && questionsIn(s.folderC).isEmpty(); });
    if (!ok)
        std::printf("      %lld question(s) here, %d there: %s\n", static_cast<long long>(d.svc->questions(s.uuid).size()), s.questions(), qPrintable(why));
    return ok;
}
static bool toldOf(const Dev &d, const QString &words)
{
    return std::any_of(d.notices.begin(), d.notices.end(), [&](const QString &n) { return n.contains(words) && n.contains(QLatin1String("OneDrive")); });
}

// ================================================================ a device that joined

static void testJoined(const QString &tmp)
{
    std::printf("== a sync program writes into the folder of a device that joined\n");
    auto s = makeTwo(tmp, QS("Joined"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    const QString known = Registry(s->C->dir).knownFiles(s->uuid);
    check(waitFor([&] { return QFileInfo::exists(known + QS(".json")); }) && !known.startsWith(s->folderC), QS("the list of what Live Sync put there lies outside the project"), known);

    // 1. an older text, while no window is open
    Win w;
    check(w.open(*s->C, s->folderC) && w.text(s->one) == QLatin1String("First."), QS("(the window is open)"), w.error);
    const QByteArray first = s->inC(s->one);
    w.adds(s->one, QS(" Second."));
    check(waitFor([&] { return s->bothHave(s->one, "First. Second."); }), QS("(a sentence is written, and is on both devices)"));
    w.close();
    put(s->folderC + s->path(s->one), first);
    check(w.open(*s->C, s->folderC) && waitFor([&] { return w.text(s->one) == QLatin1String("First. Second."); }), QS("an older text was put there before the window opened: it shows the newest one"), w.error + w.text(s->one));
    check(waitFor([&] { return s->bothHave(s->one, "First. Second."); }) && s->ready(), QS("... which is in the folder again"), QString::fromUtf8(s->inC(s->one)));
    w.adds(s->one, QS(" Third."));
    check(waitFor([&] { return s->bothHave(s->one, "First. Second. Third."); }), QS("what is written next stands behind it, on both devices"), QString::fromUtf8(s->inH(s->one)));
    check(s->questions() == 0 && toldOf(*s->C, QS("They were older")) && s->C->notices.size() == 1, QS("nobody is asked; the writer is told once, in plain words"), s->C->notices.join('|'));
    check(kept(s->folderC).isEmpty(), QS("... and no copy is kept of a text that the project had before"), kept(s->folderC).join('|'));

    // 2. an older text while the window is open, in a document that it has not read yet; the writer goes on at once
    w.adds(s->two, QS(" More light."));
    check(waitFor([&] { return s->bothHave(s->two, "Light. More light."); }), QS("(the second document)"));
    w.close();
    w.open(*s->C, s->folderC);
    settle(300);
    put(s->folderC + s->path(s->two), "Light.\n");
    w.adds(s->two, QS(" At once."));
    check(waitFor([&] { return s->questions() == 1; }, 30000) && s->questionHolds("More light.", "At once.", &why), QS("the older text comes while the window is open, and is written on at once: a question holds both"), why);
    check(answered(*s, *s->C, Keep::Standing) && s->ready(), QS("(answered)"));
    settle(300);

    // 3. the window has the newest text in memory
    const QString third = w.text(s->one);
    put(s->folderC + s->path(s->one), first);
    w.adds(s->one, QS(" Fourth."));
    check(third.endsWith(QLatin1String("Third.")) && waitFor([&] { return s->bothHave(s->one, "Third. Fourth."); }) && s->questions() == 0,
          QS("the older text comes while the window has the newer one: the writer goes on as if nothing had happened"), QString::fromUtf8(s->inH(s->one)));

    // ... notes and mind maps, too
    {
        const auto map = [&](const QString &words) {
            mindmap::Board b;
            mindmap::Note n;
            n.id = 1;
            n.text = words;
            b.notes << n;
            return b.save(s->folderC + s->path(s->three, "mindmap.scap"), &why);
        };
        const auto onBoth = [&](const char *file, const QByteArray &words) {
            return readAll(s->folderH + s->path(s->three, file)).contains(words) && readAll(s->folderC + s->path(s->three, file)).contains(words);
        };
        w.p->docs()->notes(s->three)->setPlainText(QS("A note."));
        const bool made = w.p->save(&why) && map(QS("Tower"));
        check(made && waitFor([&] { return onBoth("notes.md", "A note.") && onBoth("mindmap.scap", "Tower"); }), QS("(notes and a mind map)"), why);
        const QByteArray notesThen = readAll(s->folderC + s->path(s->three, "notes.md")), mapThen = readAll(s->folderC + s->path(s->three, "mindmap.scap"));
        w.p->docs()->notes(s->three)->setPlainText(QS("A note. A longer one."));
        w.p->save(&why);
        map(QS("Tower and stairs"));
        check(waitFor([&] { return onBoth("notes.md", "longer") && onBoth("mindmap.scap", "stairs"); }), QS("(both are changed)"));
        w.close();
        w.open(*s->C, s->folderC);
        settle(300);
        put(s->folderC + s->path(s->three, "notes.md"), notesThen);
        put(s->folderC + s->path(s->three, "mindmap.scap"), mapThen);
        QTextCursor c(w.p->docs()->notes(s->three));
        c.movePosition(QTextCursor::End);
        c.insertText(QS(" On the old one."));
        w.p->save(&why);
        mindmap::Board b;
        b.load(s->folderC + s->path(s->three, "mindmap.scap"), &why);
        map(QS("Tower with a door"));
        // (each of them is a second version beside the newer one)
        const auto all = [&](const QByteArray &words) {
            QDirIterator it(s->folderH, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                if (const QString f = it.next(); !f.contains(QLatin1String("/livesync")) && readAll(f).contains(words))
                    return true;
            return false;
        };
        check(waitFor([&] { return s->questions() == 2; }, 30000) && all("A longer one.") && all("On the old one.") && all("Tower and stairs") && all("Tower with a door"),
              QS("older notes and an older mind map come while the window is open, and are written on: two questions hold everything"), QS("%1 question(s)").arg(s->questions()));
        waitFor([&] { return s->C->svc->questions(s->uuid).size() == 2; });
        for (int n = 0; n < 2 && !s->C->svc->questions(s->uuid).isEmpty(); ++n) {
            AnswerTexts texts{QS("Kept"), QS("Copy")};
            const auto left = s->C->svc->questions(s->uuid).size();
            waitFor([&] { return s->C->svc->answerQuestion(s->uuid, s->C->svc->questions(s->uuid).first().id, Keep::Standing, texts, &why); }, 5000);
            waitFor([&] { return s->C->svc->questions(s->uuid).size() < left; });
        }
        QStringList left;
        for (const Conflict &q : s->C->svc->questions(s->uuid))
            left << q.path + QLatin1Char(' ') + q.doc;
        check(waitFor([&] { return s->questions() == 0; }), QS("(answered)"), QS("%1; left: %2").arg(why, left.join(QS(", "))));
    }

    // 4. a text that nobody knows
    w.close();
    put(s->folderC + s->path(s->one), "First. Written on a third computer.\n");
    w.open(*s->C, s->folderC);
    check(waitFor([&] { return s->questions() == 1; }, 30000) && s->questionHolds("Third. Fourth.", "third computer", &why), QS("a text that nobody knows: a question shows both versions"), why);
    check(waitFor([&] { return s->bothHave(s->one, "Third. Fourth."); }) && w.text(s->one).contains(QLatin1String("Fourth")), QS("... and until it is answered the project has the one of the devices"));
    check(keptHolds(s->folderC, "third computer"), QS("... a copy is in settings/conflicts, too"), kept(s->folderC).join('|'));
    check(answered(*s, *s->C, Keep::Other) && waitFor([&] { return s->bothHave(s->one, "third computer"); }), QS("\"Other Version\": the unknown text is the project's, on both"));

    // 5. an older project file
    const QString index = s->folderC + QS("/Joined.qbx");
    const QByteArray then = readAll(index);
    const QString made = w.p->model()->createItem(w.p->draft(), -1, ItemType::Text, QS("The Rope"))->id;
    w.p->docs()->text(made)->setPlainText(QS("Rope."));
    w.p->item(s->two)->title = QS("The Lighthouse");
    w.p->markIndexDirty();
    w.p->save(&why);
    check(waitFor([&] { return readAll(index).contains("The Lighthouse") && readAll(s->folderH + QS("/Joined.qbx")).contains("The Rope") && s->bothHave(made, "Rope."); }), QS("(a title is changed, a document is new)"));
    w.close();
    settle(200);
    put(index, then);
    check(w.open(*s->C, s->folderC) && waitFor([&] { return w.p->item(made) && w.p->item(s->two)->title == QLatin1String("The Lighthouse"); }) && waitFor([&] { return s->same(&why); }) && s->questions() == 0,
          QS("an older project file: the new document and the new title come back, without a question"), why);
    check(w.p->item(made) && w.text(made) == QLatin1String("Rope."), QS("... with its text"));

    // 6. copies beside the files
    w.close();
    put(s->folderC + s->path(s->two, "text-LAPTOP.md"), "Only in the copy.\n");
    put(s->folderC + QS("/Joined-LAPTOP.qbx"), then);
    check(w.open(*s->C, s->folderC) && QFileInfo(w.p->indexPath()).fileName() == QLatin1String("Joined.qbx") && w.p->item(made), QS("copies of a sync program lie beside the text and the project file: the project opens with its own"));
    check(!QFileInfo::exists(s->folderC + s->path(s->two, "text-LAPTOP.md")) && !QFileInfo::exists(s->folderC + QS("/Joined-LAPTOP.qbx")) && keptHolds(s->folderC, "Only in the copy."),
          QS("... and they are in settings/conflicts now, with their words"), kept(s->folderC).join('|'));
    w.adds(s->two, QS(" On."));
    check(waitFor([&] { return s->inH(s->two).contains("On."); }) && !QFileInfo::exists(s->folderH + s->path(s->two, "text-LAPTOP.md")) && waitFor([&] { return s->same(&why); }), QS("... the other device never gets them"), why);

    // 7. a file is gone, and a document that the project does not have
    w.close();
    QFile::remove(s->folderC + s->path(s->three));
    put(s->folderC + QS("/content/0f0f0f0f0f/text.md"), "Of another project.\n");
    w.open(*s->C, s->folderC);
    check(waitFor([&] { return s->inC(s->three).contains("Bell."); }) && w.text(s->three) == QLatin1String("Bell."), QS("a text that is gone comes back from the other device"), w.text(s->three));
    check(!QFileInfo::exists(s->folderC + QS("/content/0f0f0f0f0f/text.md")) && keptHolds(s->folderC, "Of another project.") && !QFileInfo::exists(s->folderH + QS("/content/0f0f0f0f0f/text.md")),
          QS("a text of no document of the project is kept in settings/conflicts, and goes nowhere"));

    // 8. nobody opens the project: what comes from the other device replaces the strange file, and that is kept
    w.close();
    check(waitFor([&] { return s->same(&why); }) && s->questions() == 0, QS("(both folders are the same)"), why);
    put(s->folderC + s->path(s->three), "Bell, from a third computer.\n");
    {
        Win h;
        h.open(*s->H, s->folderH);
        h.adds(s->three, QS(" It rings."));
        check(waitFor([&] { return s->bothHave(s->three, "It rings."); }), QS("the other device writes in a document whose file here is a strange one: its text comes"));
        check(keptHolds(s->folderC, "Bell, from a third computer."), QS("... and the strange one is kept"));
    }

    // 9. away from the other device
    s->cut(true);
    check(waitFor([&] { return s->isAway(); }, 40000), QS("(the connection is gone, the device works alone)"));
    const QByteArray light = s->inC(s->two);
    put(s->folderC + s->path(s->two), "Light.\n");
    w.open(*s->C, s->folderC);
    w.adds(s->two, QS(" Far away."));
    check(waitFor([&] { return s->inC(s->two).contains("Far away."); }), QS("(away, the older text comes, and is written on)"), QString::fromUtf8(s->inC(s->two)));
    s->cut(false);
    check(s->ready(60000) && waitFor([&] { return s->questions() == 1; }) && s->questionHolds(light.trimmed(), "Far away.", &why), QS("they meet: the newer text and what was written on the older one are both in a question"), why);
    check(answered(*s, *s->C, Keep::Both) && waitFor([&] { return s->same(&why); }), QS("(answered with both; the folders are the same)"), why);
    w.close();
    // away, untouched
    s->cut(true);
    waitFor([&] { return s->isAway(); }, 40000);
    put(s->folderC + s->path(s->one), first);
    w.open(*s->C, s->folderC);
    settle(300);
    s->cut(false);
    check(s->ready(60000) && waitFor([&] { return s->bothHave(s->one, "third computer") && w.text(s->one).contains(QLatin1String("third computer")); }) && s->questions() == 0,
          QS("away, the older text comes, and nobody writes on it: the newest one comes back without a question"), QString::fromUtf8(s->inC(s->one)));
    // a restart of the program
    w.close();
    s->C->stop();
    put(s->folderC + s->path(s->one), first);
    s->C->start();
    check(s->ready() && w.open(*s->C, s->folderC) && waitFor([&] { return s->bothHave(s->one, "third computer") && w.text(s->one).contains(QLatin1String("third computer")); }) && waitFor([&] { return s->same(&why); }),
          QS("the older text comes while the program does not run: the newest one is back after the start"), why);
    w.close();
}

// ================================================================ the device that shares

static void testHost(const QString &tmp)
{
    std::printf("== a sync program writes into the folder of the device that shares\n");
    auto s = makeTwo(tmp, QS("Host"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    Win c, h;
    c.open(*s->C, s->folderC);
    c.adds(s->one, QS(" Second."));
    c.adds(s->two, QS(" More light."));
    check(waitFor([&] { return s->bothHave(s->one, "First. Second.") && s->bothHave(s->two, "More light."); }), QS("(two texts are written on the other device)"));

    // 1. an older text while the program does not run
    s->H->stop();
    put(s->folderH + s->path(s->one), "First.\n");
    s->H->start();
    check(waitFor([&] { return s->bothHave(s->one, "First. Second."); }, 60000) && s->questions() == 0, QS("an older text comes while the host does not run: the newer one comes back from the other device"),
          QString::fromUtf8(s->inH(s->one) + '|' + s->inC(s->one)));
    check(toldOf(*s->H, QS("They were older")), QS("... and the writer is told"), s->H->notices.join('|'));
    check(s->ready(60000) && waitFor([&] { return s->same(&why); }), QS("... both folders are the same"), why);

    // 2. an unknown one
    s->H->stop();
    put(s->folderH + s->path(s->one), "First. Written on a third computer.\n");
    s->H->start();
    check(waitFor([&] { return s->questions() == 1; }, 60000) && s->questionHolds("First. Second.", "third computer", &why), QS("a text that nobody knows: a question holds both"), why);
    check(s->ready(60000) && answered(*s, *s->H, Keep::Both) && waitFor([&] { return s->same(&why); }), QS("(answered with both)"), why);

    // ... an older project file
    {
        const QByteArray was = readAll(s->folderH + QS("/Host.qbx"));
        c.p->item(s->three)->title = QS("The Ship's Bell");
        c.p->markIndexDirty();
        c.p->save(&why);
        const QString made = c.p->model()->createItem(c.p->draft(), -1, ItemType::Text, QS("The Buoy"))->id;
        c.p->docs()->text(made)->setPlainText(QS("Buoy."));
        c.p->save(&why);
        check(waitFor([&] { const QByteArray i = readAll(s->folderH + QS("/Host.qbx")); return i.contains("Ship") && i.contains("The Buoy") && s->inH(made).contains("Buoy."); }), QS("(a title is changed, a document is new)"));
        s->H->stop();
        put(s->folderH + QS("/Host.qbx"), was);
        s->H->start();
        check(waitFor([&] { const QByteArray i = readAll(s->folderH + QS("/Host.qbx")); return i.contains("Ship") && i.contains("The Buoy") && s->inH(made).contains("Buoy."); }, 60000) && s->questions() == 0,
              QS("an older project file comes while the host does not run: the title and the new document come back from the other device"), QS("%1 question(s) ").arg(s->questions()) + QString::fromUtf8(readAll(s->folderH + QS("/Host.qbx"))));
        check(s->ready(60000) && waitFor([&] { return s->same(&why); }) && c.p->item(made) && c.p->item(s->three)->title == QLatin1String("The Ship's Bell"), QS("... and the other device keeps them"), why);
    }

    // 3. an older project file while the host runs
    const QByteArray then = readAll(s->folderH + QS("/Host.qbx"));
    c.p->item(s->two)->title = QS("The Lighthouse");
    c.p->markIndexDirty();
    c.p->save(&why);
    check(waitFor([&] { return readAll(s->folderH + QS("/Host.qbx")).contains("The Lighthouse"); }), QS("(a title is changed)"));
    settle(300);
    put(s->folderH + QS("/Host.qbx"), then);
    const QString made = c.p->model()->createItem(c.p->draft(), -1, ItemType::Text, QS("The Rope"))->id;
    c.p->docs()->text(made)->setPlainText(QS("Rope."));
    c.p->save(&why);
    check(waitFor([&] { const QByteArray i = readAll(s->folderH + QS("/Host.qbx")); return i.contains("The Rope") && i.contains("The Lighthouse"); }), QS("an older project file comes while the host runs: the next change keeps the title that it does not have"));
    check(waitFor([&] { return s->same(&why); }), QS("... on both devices"), why);

    // 4. a job of the host, while another document's file is an older one: it is not told as the newest
    put(s->folderH + s->path(s->two), "Light.\n");
    QString code;
    const auto taken = [&] { return c.link->snapshotJob({{QS("op"), QS("take")}, {QS("doc"), s->one}, {QS("title"), QS("Before the storm")}}, &code, &why); };
    // (the newer text comes back from the other device first, which may be told that the host did not answer in time)
    check(taken() || (waitFor([&] { return s->bothHave(s->two, "Light. More light."); }, 30000) && s->ready() && taken()), QS("a snapshot is taken by the host while an older text of another document lies there"),
          code + QLatin1Char(' ') + why);
    check(waitFor([&] { return s->bothHave(s->two, "Light. More light."); }, 60000) && s->questions() == 0, QS("... the newer text of that one stays, on both"), QString::fromUtf8(s->inH(s->two) + '|' + s->inC(s->two)));
    check(s->ready(60000) && waitFor([&] { return s->same(&why); }) && !QDir(s->folderC + QS("/snapshots/") + s->one).entryList(QDir::Files).isEmpty(), QS("... and the snapshot is there"), why);

    // 5. the host's own window
    check(h.open(*s->H, s->folderH) && h.text(s->two) == QLatin1String("Light. More light."), QS("(a window on the host)"), h.error);
    put(s->folderH + s->path(s->two), "Light.\n");
    h.adds(s->two, QS(" Night."));
    check(waitFor([&] { return s->bothHave(s->two, "Light. More light. Night."); }) && s->questions() == 0, QS("the host's window has the newer text and goes on: nothing is lost, nobody is asked"), QString::fromUtf8(s->inH(s->two)));
    put(s->folderH + s->path(s->three), "Bell, from a third computer.\n");
    check(h.text(s->three).contains(QLatin1String("third computer")) && waitFor([&] { return s->questions() == 1; }, 60000) && s->questionHolds("Bell.", "third computer", &why),
          QS("the host's window reads a text that nobody knows: a question holds both"), why);
    check(s->ready(60000) && answered(*s, *s->H, Keep::Standing) && waitFor([&] { return s->same(&why); }), QS("(answered)"), why);

    // 6. a plain restart
    const auto notices = s->H->notices.size();
    h.close();
    s->H->stop();
    s->H->start();
    check(s->ready(60000) && waitFor([&] { return s->same(&why); }) && s->questions() == 0 && s->H->notices.size() == notices, QS("a restart without a sync program: nothing is found, nothing is said"), why + s->H->notices.join('|'));
    c.close();
}

// ================================================================ a project shared before this version

static void testBefore(const QString &tmp)
{
    std::printf("== the first start of this version\n");
    auto s = makeTwo(tmp, QS("Before"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    Win w;
    w.open(*s->C, s->folderC);
    w.adds(s->one, QS(" Second."));
    check(waitFor([&] { return s->bothHave(s->one, "Second."); }), QS("(a sentence)"));
    w.close();
    const auto asBefore = [&](Dev &d) { KnownFiles::remove(Registry(d.dir).knownFiles(s->uuid)); };
    // nothing happened to the files
    for (Dev *d : {s->C.get(), s->H.get()})
        d->stop();
    asBefore(*s->C);
    asBefore(*s->H);
    s->H->start();
    s->C->start();
    check(s->ready(60000) && waitFor([&] { return s->same(&why); }) && s->questions() == 0 && s->C->notices.isEmpty() && s->H->notices.isEmpty() && kept(s->folderC).isEmpty() && kept(s->folderH).isEmpty(),
          QS("the lists are made, and nobody notices anything"), why + s->C->notices.join('|') + s->H->notices.join('|'));
    check(QFileInfo::exists(Registry(s->C->dir).knownFiles(s->uuid) + QS(".json")) && QFileInfo::exists(Registry(s->H->dir).knownFiles(s->uuid) + QS(".json")), QS("... on both devices"));
    // an older text came before the update
    s->C->stop();
    asBefore(*s->C);
    put(s->folderC + s->path(s->one), "First, as it was once.\n");
    s->C->start();
    check(waitFor([&] { return s->questions() == 1; }, 60000) && s->questionHolds("Second.", "as it was once.", &why) && waitFor([&] { return s->bothHave(s->one, "Second."); }), QS("a strange text that was there before the update becomes a question once: nobody can say how old it is"), why);
    check(s->ready(60000) && answered(*s, *s->C, Keep::Standing) && waitFor([&] { return s->same(&why); }), QS("(answered)"), why);
}

// ================================================================ 0.115.0: other files at the same number

// The PC shares a project since a version without the list; a sync program changes a file while its program is updated. The PC's first list takes the files
// as they are, so the numbers and the versions of both devices say the same, and the files do not. In 0.114.0 every handover ended with "other state" then:
// a server never got its project back.
static void testUnlike(const QString &tmp)
{
    std::printf("== a file of the sharing device is another one before its first list\n");
    auto s = makeTwo(tmp, QS("Unlike"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    Win w;
    const QString notes = s->path(s->two, "notes.md"), strange = s->path(s->two, "images/drawing.png"), index = QS("/Unlike.qbx");
    const auto unlikeBy = [&](const std::function<void()> &change) {
        w.close();
        check(waitFor([&] { return s->same(&why); }), QS("(both folders are the same)"), why);
        s->H->stop();
        KnownFiles::remove(Registry(s->H->dir).knownFiles(s->uuid));
        change();
        s->H->start();
        check(s->ready(60000) && !s->same(), QS("(the program is updated, and the two have other files without knowing it)"));
    };
    // hands the hosting over as a host does by itself each minute: the first try finds the other files, the next one goes through
    const auto handedOver = [&](Dev &from, Dev &to) {
        for (int i = 0; i < 2; ++i) {
            if (!waitFor([&] { return from.svc->transferHosting(s->uuid, to.deviceId(), &why); }, 30000))
                return false;
            const auto before = from.notices.size();
            if (waitFor([&] { return to.svc->isHosting(s->uuid) || from.notices.size() > before; }, 30000) && to.svc->isHosting(s->uuid))
                return true;
            waitFor([&] { return s->same(); }, 30000);
        }
        return false;
    };
    const auto back = [&] {
        const bool ok = handedOver(*s->C, *s->H) && s->ready(60000);
        check(ok, QS("(and back)"), s->C->notices.join('|'));
    };

    // 1. an older text on the host
    const QByteArray old = s->inH(s->one);
    w.open(*s->C, s->folderC);
    w.adds(s->one, QS(" Second."));
    check(waitFor([&] { return s->bothHave(s->one, "Second."); }), QS("(a sentence)"));
    unlikeBy([&] { put(s->folderH + s->path(s->one), old); });
    check(s->inC(s->one).contains("Second."), QS("(the other device has the newer text)"));
    check(handedOver(*s->H, *s->C), QS("an older text on the host: the other device takes the hosting over at the second try"), s->H->notices.join('|'));
    check(waitFor([&] { return s->questions() == 1; }, 30000) && s->questionHolds("First. Second.", "First.", &why), QS("... and the two texts are a question: nobody can say which one is newer"), why);
    check(answered(*s, *s->C, Keep::Both) && waitFor([&] { return s->same(&why); }), QS("(answered with both)"), why);
    back();

    // 2. a file more, and one less
    w.open(*s->C, s->folderC);
    if (w.p) {
        w.p->docs()->notes(s->two)->setPlainText(QS("Ask about the oil."));
        w.p->save(&why);
    }
    check(waitFor([&] { return readAll(s->folderH + notes).contains("oil"); }), QS("(a note)"));
    unlikeBy([&] {
        put(s->folderH + strange, "\x89PNG of nobody");
        QFile::remove(s->folderH + notes);
    });
    check(handedOver(*s->H, *s->C), QS("a file that nobody knows, and a note that is gone on the host: the hosting goes over"), s->H->notices.join('|'));
    check(waitFor([&] { return readAll(s->folderH + notes).contains("oil") && readAll(s->folderC + notes).contains("oil") && s->same(&why); }, 30000), QS("... the note is there again on both"), why);
    check(readAll(s->folderC + strange).contains("of nobody") || keptHolds(s->folderH, "of nobody"), QS("... and the file is not lost"));
    check(s->questions() == 0, QS("... and nobody is asked"));
    back();

    // 3. an older project file on the host
    const QByteArray was = readAll(s->folderH + index);
    w.open(*s->C, s->folderC);
    QString made;
    if (w.p) {
        w.p->item(s->three)->title = QS("The Ship's Bell");
        w.p->markIndexDirty();
        w.p->save(&why);
        made = w.p->model()->createItem(w.p->draft(), -1, ItemType::Text, QS("The Buoy"))->id;
        w.p->docs()->text(made)->setPlainText(QS("Buoy."));
        w.p->save(&why);
    }
    const auto whole = [&](const QString &folder) { const QByteArray i = readAll(folder + index); return i.contains("Ship") && i.contains("The Buoy") && readAll(folder + s->path(made)).contains("Buoy."); };
    check(waitFor([&] { return whole(s->folderH) && whole(s->folderC); }), QS("(a title is changed, a document is new)"));
    unlikeBy([&] { put(s->folderH + index, was); });
    check(handedOver(*s->H, *s->C), QS("an older project file on the host: the hosting goes over"), s->H->notices.join('|'));
    const auto buoy = [&](const QString &folder) { return readAll(folder + index).contains("The Buoy") && readAll(folder + s->path(made)).contains("Buoy."); };
    check(waitFor([&] { return buoy(s->folderH) && buoy(s->folderC) && s->same(&why); }, 30000), QS("... the new document is there on both"), why);
    const QList<Conflict> asked = questionsIn(s->folderH);
    check(asked.size() == 1 && asked.first().kind == Conflict::Fields && (asked.first().element + QString::fromUtf8(readAll(s->folderH + index))).contains(QLatin1String("The Ship")), QS("... and the two titles are a question"),
          [&] { QString t; for (const Conflict &q : asked) t += q.key + QLatin1Char(' ') + q.element + QLatin1Char('\n'); return t; }());
    w.open(*s->C, s->folderC);
    w.adds(s->one, QS(" Third."));
    check(waitFor([&] { return s->bothHave(s->one, "Third."); }), QS("... and both go on"));
    w.close();
}

// ================================================================ the writer's own files, which Live Sync did not note

// Nothing that this device's own program wrote may be moved aside as a sync program's file: what was written while Live Sync was off, and what the program did not
// note any more because the power failed.
static void testOff(const QString &tmp)
{
    std::printf("== written while Live Sync was off, or not noted any more\n");
    auto s = makeTwo(tmp, QS("Off"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    const QString sheet = QS("/objects/characters/7d1f3c52-0a4e-4b7e-9d0c-51c2f0a1b2c3.json"), noteA = QS("/tooldata/sticky-notes/harbor.json"), noteB = QS("/tooldata/sticky-notes/harbor-2.json"),
                  planA = QS("/settings/plan.json"), planB = QS("/settings/plan-2.json");
    const auto both = [&](const QString &path, const QByteArray &words) { return readAll(s->folderH + path).contains(words) && readAll(s->folderC + path).contains(words); };

    // 1. the device that shares has Live Sync switched off, and its program is a program as any other (MainWindow::openProject)
    s->H->stop();
    check(HostSession::recordOfflineBase(s->folderH, &why), QS("(Live Sync is switched off)"), why);
    QString made;
    {
        auto p = Project::open(s->folderH, &why);
        made = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("The Quay"))->id;
        p->docs()->text(made)->setPlainText(QS("Quay."));
        p->save(&why);
    }
    put(s->folderH + sheet, R"({"id":"7d1f3c52-0a4e-4b7e-9d0c-51c2f0a1b2c3","name":"The Pilot"})");
    put(s->folderH + noteA, R"({"text":"harbor"})");
    put(s->folderH + noteB, R"({"text":"the other side"})");
    put(s->folderH + planA, R"({"plan":"by day"})");
    put(s->folderH + planB, R"({"plan":"by night"})");
    put(s->folderH + QS("/content/") + s->one + QS("/text-LAPTOP.md"), "First, on a laptop.\n");
    s->H->start();
    check(waitFor([&] { return both(sheet, "The Pilot") && both(noteA, "harbor") && both(noteB, "the other side") && both(planA, "by day") && both(planB, "by night") && s->bothHave(made, "Quay."); }, 60000),
          QS("a character sheet, notes and settings with names alike, and a document written while Live Sync was off stay and reach the other device"), kept(s->folderH).join('|'));
    check(waitFor([&] { return s->same(&why); }) && kept(s->folderH).size() == 1 && kept(s->folderH).first().contains(QLatin1String("text-LAPTOP")) && s->questions() == 0,
          QS("... and only the copy that a sync program put beside a text is moved aside"), kept(s->folderH).join('|') + why);

    // 2. the program ends, and its last lines in the list are not on the drive (the power failed)
    for (Dev *d : {s->H.get(), s->C.get()}) {
        const bool host = d == s->H.get();
        const QString list = Registry(d->dir).knownFiles(s->uuid), who = host ? QS("the device that shares") : QS("the device that joined");
        check(s->ready(60000), QS("(connected)"));
        d->stop();
        const QByteArray all = readAll(list + QS(".json")), log = readAll(list + QS(".log"));
        d->start();
        check(s->ready(60000), QS("(connected again)"));
        const QString n = host ? QS("-h") : QS("-c"), sheet2 = QS("/objects/characters/pilot%1.json").arg(n), plan2 = QS("/settings/plan%1.json").arg(n);
        QString doc;
        {
            Win w;
            check(w.open(*s->H, s->folderH), QS("(a window)"), w.error);
            doc = w.p->model()->createItem(w.p->draft(), -1, ItemType::Text, QS("The Mole"))->id;
            w.p->docs()->text(doc)->setPlainText(QS("Mole."));
            w.p->save(&why);
            check(safesave::writeFile(s->folderH + sheet2, "{\"name\":\"The Mate\"}", &why) && safesave::writeFile(s->folderH + plan2, "{\"plan\":\"tide\"}", &why), QS("(two files are written by the program)"), why);
            w.p->save(&why);
            check(waitFor([&] { return both(sheet2, "The Mate") && both(plan2, "tide") && s->bothHave(doc, "Mole."); }, 30000), QS("(both devices have them)"));
        }
        check(s->ready(60000) && waitFor([&] { return s->same(&why); }), QS("(the same on both)"), why);
        d->stop();
        put(list + QS(".json"), all);
        if (log.isEmpty())
            QFile::remove(list + QS(".log"));
        else
            put(list + QS(".log"), log);
        d->start();
        Win w;
        check(s->ready(60000) && w.open(*d, host ? s->folderH : s->folderC), QS("(a window is opened there)"), w.error);
        check(s->ready(60000) && waitFor([&] { return s->same(&why) && both(sheet2, "The Mate") && both(plan2, "tide") && s->bothHave(doc, "Mole."); }, 60000) && s->questions() == 0,
              QS("%1 lost the last lines of its list: every file stays, or comes back").arg(who), why + QLatin1Char(' ') + kept(s->folderH).join('|') + QLatin1Char(' ') + kept(s->folderC).join('|'));
        if (host)
            check(kept(s->folderH).size() == 1, QS("... and nothing is moved aside there"), kept(s->folderH).join('|'));
        else
            check(kept(s->folderC).join('|').contains(QLatin1String("settings-plan-c.json")), QS("... also one that was taken for a sync program's copy: the host has it"), kept(s->folderC).join('|'));
    }
}

// ================================================================ encrypted

static void testEncrypted(const QString &tmp)
{
    std::printf("== an encrypted project\n");
    auto s = makeTwo(tmp, QS("Sealed"), [&](const QString &folder) {
        QString err;
        const auto made = crypto::projectkeys::create(QS("K7T2M"), QS("Sealed"));
        return made.ok && crypto::projectkeys::writeFiles(folder, made.files, &err) && crypto::encryptFolder(folder, made.recipients, {}, &err, made.set);
    });
    check(bool(s) && crypto::settingsOf(s->folderC).isEncryptedFolder(), QS("two devices share an encrypted project"));
    if (!s)
        return;
    QString why;
    const auto reads = [&](const QString &folder, const QString &doc) {
        vault::Scope scope(folder);
        return plainOf(folder + s->path(doc));
    };
    const auto bothRead = [&](const QString &doc, const QByteArray &words) { return reads(s->folderH, doc).contains(words) && reads(s->folderC, doc).contains(words); };
    Win w;
    check(w.open(*s->C, s->folderC) && w.text(s->one) == QLatin1String("First."), QS("(the window is open)"), w.error);
    const QByteArray first = s->inC(s->one);
    w.adds(s->one, QS(" Second."));
    check(waitFor([&] { return bothRead(s->one, "Second."); }) && !s->inC(s->one).contains("Second."), QS("(a sentence is written)"));
    w.close();
    put(s->folderC + s->path(s->one), first);
    check(w.open(*s->C, s->folderC) && waitFor([&] { return w.text(s->one) == QLatin1String("First. Second."); }) && s->questions() == 0, QS("an older encrypted text: the newest one comes back"), w.text(s->one));
    w.adds(s->one, QS(" Third."));
    check(waitFor([&] { return bothRead(s->one, "Second. Third."); }), QS("... and is written on"));
    w.close();
    {
        vault::Scope scope(s->folderC);
        safesave::writeFile(s->folderC + s->path(s->two), "Light, from a third computer.\n"); // (another computer with the same keys)
    }
    w.open(*s->C, s->folderC);
    check(waitFor([&] { return s->questions() == 1; }, 30000) && s->questionHolds("Light.", "third computer", &why), QS("an unknown encrypted text: a question holds both"), why);
    bool plain = false;
    for (const QString &n : kept(s->folderC))
        plain = plain || readAll(s->folderC + QS("/settings/conflicts/") + n).contains("third computer") || n.contains(QLatin1String("Lamp"));
    check(!kept(s->folderC).isEmpty() && !plain, QS("... the copy in settings/conflicts is encrypted, and its name says nothing"), kept(s->folderC).join('|'));
    check(waitFor([&] { return s->ready() && bothRead(s->two, "Light.") && w.text(s->two) == QLatin1String("Light."); }), QS("... and until it is answered the text of the devices is in the project"), QString::fromUtf8(reads(s->folderH, s->two) + '|' + reads(s->folderC, s->two)) + w.text(s->two));
    check(answered(*s, *s->C, Keep::Standing), QS("(answered)"));
    // the file of another document in its place: it is encrypted for this project, and nobody wrote it there
    w.close();
    s->C->stop();
    put(s->folderC + s->path(s->two), s->inC(s->three));
    s->C->start();
    check(s->ready() && w.open(*s->C, s->folderC), QS("(another document's file lies there after the next start)"));
    w.adds(s->one, QS(" Fourth."));
    check(waitFor([&] { return s->questions() == 1; }, 30000) && s->questionHolds("Light.", "Bell.", &why), QS("... that is a question, too"), why);
    check(waitFor([&] { return s->ready() && bothRead(s->two, "Light.") && bothRead(s->one, "Third. Fourth."); }), QS("... with the text of the devices in the project, and what was written meanwhile"), QString::fromUtf8(reads(s->folderH, s->two) + '|' + reads(s->folderC, s->two)));
    w.close();
}

// ================================================================ the program's window

static void shot(QWidget *w, const QString &name)
{
    settle(250);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}
// the next question that stops the program is answered with this button; what it said is in `said`
struct Answering {
    QTimer timer;
    QString said, title;
    bool asked = false;
    explicit Answering(const QString &button, bool never = false, const QString &picture = QString())
    {
        timer.setInterval(20);
        QObject::connect(&timer, &QTimer::timeout, &timer, [this, button, never, picture] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            timer.stop();
            asked = true;
            title = box->windowTitle();
            said = box->text() + QLatin1Char('\n') + box->informativeText();
            if (!picture.isEmpty())
                box->grab().save(outDir + QLatin1Char('/') + picture + QLatin1String(".png"));
            if (never && box->checkBox())
                box->checkBox()->setChecked(true);
            for (QAbstractButton *b : box->buttons())
                if (b->text().remove(QLatin1Char('&')) == button) {
                    b->click();
                    return;
                }
            said += QS(" (no button \"%1\")").arg(button);
            box->reject();
        });
        timer.start();
    }
};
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
// the program on one of the devices
struct Program {
    std::unique_ptr<livesync::ServiceControl> control;
    std::unique_ptr<MainWindow> w;
    explicit Program(Dev &d)
    {
        control = std::make_unique<livesync::ServiceControl>(d.svc.get());
        livesync::setLiveSyncControl(control.get());
        ui::setInProcessLiveSyncService(d.svc.get());
        w = std::make_unique<MainWindow>();
        w->resize(1300, 820);
        w->show();
        settle();
    }
    ~Program()
    {
        w.reset();
        livesync::setLiveSyncControl(nullptr);
        ui::setInProcessLiveSyncService(nullptr);
    }
    QMessageBox *told() const { return w->findChild<QMessageBox *>(QS("syncedFolder")); }
    bool isAt(const QString &folder) const { return w->project() && QFileInfo(w->project()->folderPath()) == QFileInfo(folder); }
    bool isShared() const { return w->project() && w->project()->isFollower(); }
    QString text(const QString &doc) const { return w->project()->docs()->text(doc)->toPlainText(); }
    void adds(const QString &doc, const QString &words)
    {
        QTextCursor c(w->project()->docs()->text(doc));
        c.movePosition(QTextCursor::End);
        c.insertText(words);
        QString err;
        w->project()->save(&err);
    }
};

static void testWindow(const QString &tmp)
{
    std::printf("== the program's window\n");
    using livesync::Elsewhere;
    auto s = makeTwo(tmp, QS("Harbor"), {}, tmp + QS("/OneDrive"));
    check(bool(s), QS("two devices share a project; on one of them it lies in a folder of OneDrive"));
    if (!s)
        return;
    QString why;
    // 1. a shared project in the folder of a sync program
    {
        Program pr(*s->H);
        check(pr.w->openProject(s->folderH) && pr.isShared() && !waitFor([&] { return pr.told(); }, 700), QS("it is opened there: no window warns of OneDrive (0.115.0)"), pr.told() ? pr.told()->text() : QString());
        pr.w->closeProject();
    }
    // 2. what such a program did, and the question
    {
        Win h;
        h.open(*s->H, s->folderH);
        h.adds(s->one, QS(" Second."));
        h.adds(s->two, QS(" More light."));
        check(waitFor([&] { return s->bothHave(s->one, "Second.") && s->bothHave(s->two, "More light."); }), QS("(two sentences are written)"));
        h.close();
        put(s->folderC + s->path(s->one), "First.\n");
        Program pr(*s->C);
        check(pr.w->openProject(s->folderC) && waitFor([&] { return pr.told(); }, 5000) && pr.told()->text().contains(QLatin1String("They were older")) && !pr.told()->isModal() && pr.told()->informativeText().contains(QLatin1String("The project can stay in this folder")),
              QS("an older text lay there: a window says so, and that the project can stay where it is"), pr.told() ? pr.told()->text() : QString());
        check(waitFor([&] { return pr.text(s->one) == QLatin1String("First. Second."); }), QS("... and shows the newest text"), pr.text(s->one));
        if (pr.told()) {
            shot(pr.told(), QS("folder-changed"));
            pr.told()->checkBox()->setChecked(true);
            pr.told()->button(QMessageBox::Ok)->click();
        }
        livesync::tellFolderTouched(pr.w.get(), s->folderC, s->uuid, QS("Once more."));
        check(!waitFor([&] { return pr.told() && pr.told()->isVisible(); }, 300), QS("\"Do not show this again\": it does not come again"));
        put(s->folderC + s->path(s->two), "Light, from a third computer.\n");
        pr.w->toolShowDocument(s->two);
        auto *questions = pr.w->findChild<ProjectQuestions *>();
        check(questions && waitFor([&] { return questions->list().size() == 1; }, 30000), QS("a text that nobody knows is opened: the bar above it asks which one stays"));
        settle(500);
        shot(pr.w.get(), QS("folder-question"));
        check(s->questionHolds("More light.", "third computer", &why), QS("... and holds both"), why);
        check(answered(*s, *s->C, Keep::Standing), QS("(answered)"));
        pr.w->closeProject();
    }
    // 3. the folder of a copy is moved by hand
    const QString moved = tmp + QS("/Elsewhere/Harbor.quillbinder");
    QDir().mkpath(tmp + QS("/Elsewhere"));
    s->C->stop();
    check(livesync::elsewhere(s->C->dir, s->folderC) == Elsewhere::No, QS("a folder where it should be: nothing is asked"));
    check(QDir().rename(s->folderC, moved) && livesync::elsewhere(s->C->dir, moved) == Elsewhere::Moved, QS("(the folder is moved while the program does not run)"));
    s->C->start();
    {
        Program pr(*s->C);
        {
            Answering a(QS("Cancel"));
            check(!pr.w->openProject(moved) && a.asked && !pr.w->project(), QS("it is opened at the new place: the program asks; Cancel opens nothing"), a.said);
        }
        {
            Answering a(QS("Go On Sharing From Here"), false, QS("folder-moved"));
            check(pr.w->openProject(moved) && a.said.contains(QLatin1String("\"Harbor\"")) && a.said.contains(QDir::toNativeSeparators(s->folderC)) && pr.isAt(moved) && pr.isShared(), QS("\"Go On Sharing From Here\""), a.said);
        }
        const QString old = std::exchange(s->folderC, moved);
        check(s->ready(), QS("... the device is connected again"));
        pr.adds(s->one, QS(" Third, at the new place."));
        check(waitFor([&] { return s->bothHave(s->one, "Third, at the new place."); }) && waitFor([&] { return s->same(&why); }), QS("... and what is written there reaches the other device"), why);
        check(!QFileInfo::exists(old), QS("... nothing is made at the old place"));
        pr.w->closeProject();
        Answering a(QS("Cancel"));
        check(pr.w->openProject(moved) && !a.asked, QS("the next time nothing is asked"), a.said);
        pr.w->closeProject();
    }
    // 4. a copy made by hand
    const QString copy = tmp + QS("/Elsewhere/Harbor copy.quillbinder");
    check(copyFolder(moved, copy) && livesync::elsewhere(s->C->dir, copy) == Elsewhere::Copy, QS("(the folder is copied by hand)"));
    {
        Program pr(*s->C);
        {
            Answering a(QS("Open the Shared Project"), false, QS("folder-copy"));
            check(pr.w->openProject(copy) && a.said.contains(QLatin1String("does not reach the other devices")) && pr.isAt(moved) && pr.isShared(), QS("the copy is opened: the program says so, and can open the shared one"), a.said);
        }
        pr.w->closeProject();
        {
            Answering a(QS("Open Without Live Sync"), true);
            check(pr.w->openProject(copy) && a.asked && pr.isAt(copy) && !pr.isShared(), QS("... or the copy as a project of its own"), a.said);
        }
        pr.adds(s->one, QS(" Only in the copy."));
        pr.w->closeProject();
        Answering a(QS("Cancel"));
        check(pr.w->openProject(copy) && !a.asked && pr.text(s->one).contains(QLatin1String("Only in the copy.")) && !QDir(copy + QS("/livesync-local/earlier")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(),
              QS("... \"do not ask again\" holds; Live Sync's part of it is put aside, not deleted"), a.said);
        pr.w->closeProject();
        check(!s->inH(s->one).contains("Only in the copy.") && s->same(&why), QS("... and nothing of it reached the shared project"), why);
    }
    // 5. a device that was set up anew
    const QString strange = tmp + QS("/Elsewhere/Harbor from before.quillbinder");
    check(copyFolder(moved, strange) && livesync::elsewhere(tmp + QS("/a new device"), strange) == Elsewhere::Unknown, QS("a copy that this device knows nothing of (it was set up anew)"));
    {
        QWidget parent;
        QString other;
        Answering a(QS("Open"), false, QS("folder-unknown"));
        check(livesync::askElsewhere(&parent, tmp + QS("/a new device"), strange, &other) == livesync::OpenAs::Here && a.said.contains(QLatin1String("Join a Project...")), QS("... the writer is told, and how to get back to the shared project"), a.said);
    }
    // 6. the folder of the device that shares
    s->H->stop();
    const QString movedH = tmp + QS("/Elsewhere/Harbor of the desk.quillbinder");
    check(QDir().rename(s->folderH, movedH), QS("(the folder of the device that shares is moved out of OneDrive while the program does not run)"));
    s->H->start();
    {
        Program pr(*s->H);
        Answering a(QS("Go On Sharing From Here"));
        check(pr.w->openProject(movedH) && a.asked && pr.isAt(movedH) && pr.isShared(), QS("it is opened there, and goes on sharing"), a.said);
        s->folderH = movedH;
        pr.adds(s->two, QS(" Out of the cloud."));
        check(s->ready(60000) && waitFor([&] { return s->bothHave(s->two, "Out of the cloud."); }, 30000) && waitFor([&] { return s->same(&why); }), QS("... and the other device gets what is written there"), why);
        check(!pr.told(), QS("... without a word about OneDrive"));
        pr.w->closeProject();
    }
    // 7. a project that was left
    check(s->C->svc->stopSharing(s->uuid, &why), QS("(the device that joined leaves the project)"), why);
    check(QDir().rename(moved, moved + QS("-2")) && livesync::elsewhere(s->C->dir, moved + QS("-2")) == Elsewhere::No, QS("the folder of a project that was left may be moved: nothing is asked"));
}

#ifdef Q_OS_WIN
// ================================================================ Windows: a file that the sync program has open, and one folder with two names

// what such a program does while it sends or fetches a file: others may read it, and nobody may write, move, or delete it
static HANDLE holdOpen(const QString &path)
{
    return ::CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}

static void testHeld(const QString &tmp)
{
    std::printf("== a sync program has a file open, and a folder has two names\n");
    auto s = makeTwo(tmp, QS("Held"));
    check(bool(s), QS("two devices share a project"));
    if (!s)
        return;
    QString why;
    const QString stray = s->path(s->one, "text-LAPTOP.md");
    // 1. a copy beside a text
    s->H->stop();
    put(s->folderH + stray, "Stray words.\n");
    HANDLE h = holdOpen(s->folderH + stray);
    check(h != INVALID_HANDLE_VALUE, QS("(a copy beside a text is open in another program)"));
    s->H->start();
    check(s->ready(60000), QS("the project is shared all the same"));
    settle(500);
    check(readAll(s->folderH + stray) == "Stray words.\n" && !QFileInfo::exists(s->folderC + stray), QS("the copy stays where it is as long as it is open, and it does not go to the other device"));
    ::CloseHandle(h);
    s->H->stop();
    s->H->start();
    check(s->ready(60000) && !QFileInfo::exists(s->folderH + stray) && keptHolds(s->folderH, "Stray words.") && !QFileInfo::exists(s->folderC + stray), QS("the next look puts it aside"), kept(s->folderH).join(QLatin1Char('|')));
    check(waitFor([&] { return s->same(&why); }), QS("... both folders are the same"), why);

    // 2. an older project file that cannot be put right at once
    Win c;
    check(c.open(*s->C, s->folderC), QS("(a window on the other device)"), c.error);
    const QString index = s->folderH + QS("/Held.qbx");
    const QByteArray then = readAll(index);
    c.p->item(s->two)->title = QS("The Lighthouse");
    c.p->markIndexDirty();
    c.p->save(&why);
    check(waitFor([&] { return readAll(index).contains("The Lighthouse"); }), QS("(a title is changed)"));
    settle(300);
    put(index, then);
    h = holdOpen(index);
    check(h != INVALID_HANDLE_VALUE, QS("(an older project file is there, and the sync program still has it open)"));
    std::thread later([h] {
        ::Sleep(2500);
        ::CloseHandle(h);
    });
    const QString made = c.p->model()->createItem(c.p->draft(), -1, ItemType::Text, QS("The Rope"))->id;
    c.p->docs()->text(made)->setPlainText(QS("Rope."));
    c.p->save(&why);
    const bool both = waitFor([&] { const QByteArray i = readAll(index); return i.contains("The Rope") && i.contains("The Lighthouse"); }, 20000);
    later.join();
    check(both && waitFor([&] { return s->inH(made).contains("Rope."); }), QS("the next change is made on the last project file and not on the older one: the title is still there"), QString::fromUtf8(readAll(index)));
    check(waitFor([&] { return s->same(&why); }, 30000) && s->questions() == 0, QS("... on both devices"), why);
    c.close();

    // 3. names
    check(Registry::sameFolder(s->folderH.toUpper(), s->folderH) && livesync::elsewhere(s->H->dir, s->folderH.toUpper()) == livesync::Elsewhere::No, QS("the folder in capital letters is the same folder: nothing is asked"));
    const QString link = tmp + QS("/another name");
    QString other;
    check(QProcess::execute(QS("cmd"), {QS("/c"), QS("mklink"), QS("/J"), QDir::toNativeSeparators(link), QDir::toNativeSeparators(s->folderH)}) == 0
              && livesync::askElsewhere(nullptr, s->H->dir, link, &other) == livesync::OpenAs::OtherFolder && other == s->folderH,
          QS("the folder through a link is not taken for a copy: the shared project opens, without a question"), other);
    using crypto::keyfolder::syncProgramIn;
    check(syncProgramIn(QS("C:/Users/x/iCloudDrive/Story")) == QLatin1String("iCloud") && syncProgramIn(QS("G:/Meine Ablage/Story")) == QLatin1String("Google Drive") && syncProgramIn(QS("G:/My Drive/Story")) == QLatin1String("Google Drive")
              && syncProgramIn(QS("C:/Users/x/OneDrive - Company/Documents/Story")) == QLatin1String("OneDrive"),
          QS("the folders of iCloud, Google Drive, and OneDrive are known"));
    check(syncProgramIn(QS("C:/Stories/Meine Ablage/Story")).isEmpty() && syncProgramIn(QS("C:/Users/x/Documents/Story")).isEmpty(), QS("... and an ordinary folder is none"));
    const QByteArray was = qgetenv("OneDrive");
    qputenv("OneDrive", QDir::toNativeSeparators(tmp + QS("/Cloud")).toUtf8());
    const QString named = syncProgramIn(tmp + QS("/cloud/Documents/Story")), beside = syncProgramIn(tmp + QS("/Cloudy/Story"));
    was.isNull() ? qunsetenv("OneDrive") : qputenv("OneDrive", was);
    check(named == QLatin1String("OneDrive") && beside.isEmpty(), QS("OneDrive's folder is known by what Windows says, too, whatever its name is"), named + QLatin1Char('|') + beside);
}
#endif
// ================================================================ Check and Clean Up in such a folder (0.115.0)

// A sync program at work: whatever of `files` is gone is back a moment later, with its old bytes
struct Cloud {
    QMap<QString, QByteArray> files;
    std::atomic<bool> stop{false};
    std::atomic<int> back{0};
    std::unique_ptr<QThread> t;
    Cloud(const QMap<QString, QByteArray> &f, const QString &work) : files(f)
    {
        QDir().mkpath(work);
        t.reset(QThread::create([this, work] {
            while (!stop) {
                for (auto it = files.cbegin(); it != files.cend() && !stop; ++it)
                    if (!QFileInfo::exists(it.key()) && put(work + QS("/part"), it.value()) && QFile::rename(work + QS("/part"), it.key()))
                        ++back;
                QThread::msleep(2);
            }
        }));
        t->start();
    }
    int end()
    {
        stop = true;
        t->wait();
        return back;
    }
    ~Cloud() { end(); }
};

// 0.114.0 refused a shared project by the name of its folder. Both devices have it below "OneDrive" here, and the sync program brings back everything that went
static void testCleaned(const QString &tmp)
{
    std::printf("== a shared project below OneDrive is cleaned up\n");
    auto s = makeTwo(tmp + QS("/OneDrive"), QS("Tide"));
    check(bool(s), QS("two devices share a project; on both of them it lies below OneDrive"));
    if (!s)
        return;
    QString why;
    const auto collected = [](const QString &folder, const QByteArray &words) {
        QDirIterator it(folder + QS("/tooldata/old-passages"), QDir::Files);
        while (it.hasNext())
            if (plainOf(it.next()).contains(words))
                return true;
        return false;
    };
    const auto below = [](const QString &folder) {
        QMap<QString, QByteArray> m;
        QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            m.insert(f, readAll(f));
        }
        return m;
    };
    for (const bool host : {false, true}) {
        Dev &d = host ? *s->H : *s->C;
        const QString folder = host ? s->folderH : s->folderC, who = host ? QS("the host") : QS("the joined device");
        const QByteArray mark = host ? "H" : "C";
        // a sentence that only a backup has, one that only a version kept aside has, and a sync program's copy of the project file
        Win w;
        check(w.open(d, folder), QS("(%1: a window)").arg(who), w.error);
        if (!w.p)
            return;
        w.adds(s->two, QS(" Only the backup of %1 has this.").arg(QString::fromLatin1(mark)));
        const QByteArray gone = "Only the backup of " + mark + " has this.", aside = "Only the version kept aside on " + mark + " has this.";
        check(waitFor([&] { return s->bothHave(s->two, gone); }), QS("(a sentence, on both devices)"));
        const QByteArray older = readAll(folder + s->path(s->two));
        QString zip;
        check(backup::backupProject(w.p.get(), d.backups, 0, &zip, &why), QS("(a backup)"), why);
        QTextCursor c(w.p->docs()->text(s->two));
        c.select(QTextCursor::Document);
        c.insertText(QS("Light. The newest words of %1.").arg(QString::fromLatin1(mark)));
        w.p->save(&why);
        const QByteArray newest = "The newest words of " + mark;
        check(waitFor([&] { return s->bothHave(s->two, newest) && !s->inH(s->two).contains(gone) && !s->inC(s->two).contains(gone); }), QS("(it is deleted again, on both)"));
        put(folder + QS("/settings/conflicts/content-%1-text (other version 2026-12-01 10-00-00).md").arg(s->one), aside);
        put(folder + QS("/settings/spare-copy-Workshop-safeBackup-0001.qbx"), "<QuillbinderProject/>");

        const projectcheck::Options o = projectcheck::optionsFor(w.p.get(), d.backups);
        const projectcheck::Result r = projectcheck::look(o);
        cleanup::Wanted all;
        all.areas = cleanup::areasThatMayGo(w.p.get());
        for (const projectcheck::Copy &x : r.copies)
            if (x.backup)
                all.backups << x.path;
        check(r.ok && r.syncFolder && all.backups.size() >= 1 && cleanup::whyNot(w.p.get(), r).isEmpty(), QS("%1: the folder is a sync program's, and that does not stop the cleanup").arg(who), cleanup::whyNot(w.p.get(), r) + r.error);
        const QMap<QString, QByteArray> was = below(folder), zips = below(d.backups);
        // cleaned, and undone
        cleanup::Outcome out = cleanup::cleanUp(w.p.get(), o, r, all);
        check(out.ok && out.moved.files >= 3 && !QFileInfo::exists(zip), QS("%1: it is cleaned up").arg(who), out.error);
        check(waitFor([&] { return collected(s->folderH, gone) && collected(s->folderH, aside) && collected(s->folderC, gone) && collected(s->folderC, aside); }), QS("... and both devices have every sentence in the collection"));
        check(cleanup::undo(w.p.get(), out.first).ok && readAll(zip) == zips.value(zip) && readAll(folder + QS("/settings/spare-copy-Workshop-safeBackup-0001.qbx")) == "<QuillbinderProject/>", QS("... undone: the files are back, byte for byte"));
        w.adds(s->one, QS(" After the undo on %1.").arg(QString::fromLatin1(mark)));
        check(waitFor([&] { return s->bothHave(s->one, "After the undo on " + mark) && s->same(&why); }) && s->questions() == 0, QS("... and what is written then reaches the other device"), why);
        // cleaned once more; then the sync program is switched on again: every file that went is back, and an older text with it
        const projectcheck::Result r2 = projectcheck::look(o);
        cleanup::Wanted all2 = all;
        all2.backups.clear();
        for (const projectcheck::Copy &x : r2.copies)
            if (x.backup)
                all2.backups << x.path;
        out = cleanup::cleanUp(w.p.get(), o, r2, all2);
        check(out.ok, QS("%1: it is cleaned up once more").arg(who), out.error);
        w.close();
        if (host)
            d.stop();
        int back = 0;
        for (const auto &m : {was, zips})
            for (auto it = m.cbegin(); it != m.cend(); ++it)
                if (!QFileInfo::exists(it.key()))
                    back += put(it.key(), it.value()) ? 1 : 0;
        put(folder + s->path(s->two), older);
        if (host) {
            d.start();
            check(s->ready(60000), QS("(the host is there again)"));
        }
        const QList<cleanup::Aside> asides = cleanup::asidesOf(folder, o.projectId, {d.backups});
        check(asides.size() == 1 && cleanup::cameBack(asides, folder) == back, QS("%1: the window can say how many files came back").arg(who), QStringLiteral("%1 %2 %3").arg(asides.size()).arg(cleanup::cameBack(asides, folder)).arg(back));
        check(back >= 3 && w.open(d, folder) && waitFor([&] { return w.text(s->two).contains(QString::fromLatin1(newest)); }), QS("%1: the files are back, with an older text: the newest one is shown").arg(who), QString::number(back) + w.error + w.text(s->two));
        check(waitFor([&] { return s->bothHave(s->two, newest) && s->same(&why); }, 30000) && s->questions() == 0, QS("... and stands on both devices, without a question"), why);
        check(collected(s->folderH, gone) && collected(s->folderC, gone) && collected(s->folderH, aside) && collected(s->folderC, aside), QS("... the collection is whole on both"));
        w.adds(s->one, QS(" At the end on %1.").arg(QString::fromLatin1(mark)));
        check(waitFor([&] { return s->bothHave(s->one, "At the end on " + mark) && s->bothHave(s->one, "After the undo on " + mark); }), QS("... and writing goes on"), QString::fromUtf8(s->inH(s->one)));
        const projectcheck::Result r3 = projectcheck::look(o);
        check(r3.ok && r3.findings.isEmpty() && cleanup::whyNot(w.p.get(), r3).isEmpty(), QS("... a new look finds no sentence that is not kept"), QString::number(r3.findings.size()) + r3.error);
        const cleanup::Report u = cleanup::undo(w.p.get(), out.first);
        check(u.ok && !QFileInfo::exists(out.first) && readAll(zip) == zips.value(zip) && waitFor([&] { return s->bothHave(s->two, newest); }), QS("... and an undo takes what is there already, and writes over nothing"), u.error + u.left.join('|'));
        // the sync program works at the same time: what goes is back at once
        const projectcheck::Result r4 = projectcheck::look(o);
        cleanup::Wanted all4 = all;
        all4.backups.clear();
        for (const projectcheck::Copy &x : r4.copies)
            if (x.backup)
                all4.backups << x.path;
        QMap<QString, QByteArray> going;
        for (const cleanup::Thing &t : cleanup::thingsOf(w.p.get(), r4, all4))
            going.insert(t.path, readAll(t.path));
        {
            Cloud cloud(going, tmp + QS("/cloud"));
            out = cleanup::cleanUp(w.p.get(), o, r4, all4);
            check(out.ok && out.moved.files == going.size() && going.size() >= 3 && waitFor([&] { return cloud.back >= going.size(); }), QS("%1: cleaned up while the sync program brings every file back at once").arg(who),
                  out.error + out.moved.left.join('|') + QStringLiteral(" %1 of %2, %3 back").arg(out.moved.files).arg(going.size()).arg(int(cloud.back)));
            check(cleanup::cameBack(cleanup::asidesOf(folder, o.projectId, {d.backups}), folder) == going.size() && cleanup::undo(w.p.get(), out.first).ok, QS("... and undone while it does"));
        }
        bool whole = true;
        for (auto it = going.cbegin(); it != going.cend(); ++it)
            whole = whole && readAll(it.key()) == it.value();
        check(whole && cleanup::asidesOf(folder, o.projectId, {d.backups}).isEmpty() && s->bothHave(s->two, newest) && s->questions() == 0, QS("... every file is there as it was, and nothing lies aside any more"));
        w.close();
    }
}

int main(int argc, char **argv)
{
    // (Windows 0.100.0) MSVC's C library takes _IOLBF as full buffering with a size of 2 or more: a size of 0 ended the program at
    // its first line (invalid parameter, 0xC0000409); unbuffered lines come out as they are written
    setvbuf(stdout, nullptr, _IONBF, 0);
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/data/Quillbinder")).toUtf8()); // (Windows: the program's data lie beside the program, and other suites leave a device's key there)
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_LS_BLOCK", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_WELCOME", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath();
    QDir().mkpath(outDir);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    const QString only = qEnvironmentVariable("QB_V0114F_PART");
    const auto want = [&](const char *n) { return only.isEmpty() || only == QLatin1String(n); };
    if (want("names"))
        testNames(tmp + QS("/names"));
    if (want("list"))
        testList(tmp + QS("/list"));
    if (net::DeviceIdentity::available()) {
        if (want("joined"))
            testJoined(tmp + QS("/joined"));
        if (want("host"))
            testHost(tmp + QS("/host"));
        if (want("before"))
            testBefore(tmp + QS("/before"));
        if (want("unlike"))
            testUnlike(tmp + QS("/unlike"));
        if (want("off"))
            testOff(tmp + QS("/off"));
        if (want("encrypted"))
            testEncrypted(tmp + QS("/encrypted"));
        if (want("window"))
            testWindow(tmp + QS("/window"));
#ifdef Q_OS_WIN
        if (want("held"))
            testHeld(tmp + QS("/held"));
#endif
        if (want("cleaned"))
            testCleaned(tmp + QS("/cleaned"));
    } else {
        check(true, QS("(this build has no Botan TLS: skipped)"));
    }
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures);
    return failures > 100 ? 100 : failures;
}
