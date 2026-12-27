// 0.111.0 (Live Sync: the repairs after the random test `lsr`): the parts that test does not reach, and each of them alone. Without a
// connection: both changes of one entry of the project file in one, a refused deletion taken back, the order of what waits to be sent, the
// highest commit number outside the project folder, an empty lock file, recovery drafts of every kind. With two devices and the
// program's window: an open mind map that another device changes, a document put into the Trash while another device writes in it, the
// Recovery Drafts window for a mind map, snapshots and a text whose document is gone, and a drive that takes nothing.
//
//   xvfb-run -a ./qb_v1101l_tests /tmp/shots
// Exit code = number of failed checks.
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MindMap.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/collab/Manifest.h"
#include "core/collab/Questions.h"
#include "core/collab/Authority.h"
#include "core/collab/ChangeUnits.h"
#include "core/collab/Drafts.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/Outbox.h"
#include "core/collab/PathClass.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/TlsLink.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/MindMapDoc.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>
#include <QTreeWidget>

#include <cstdio>
#include <filesystem>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#undef far   // (words of old Windows headers that are names here)
#undef near
#undef small
#endif
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int total = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    ++total;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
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

struct Made {
    QString folder, ch1, ch2, ch3;
};

static Made makeProject(const QString &parent, const QString &name)
{
    Made m;
    QString err;
    auto p = Project::create(parent, name, &err);
    if (!p)
        return m;
    BinderModel *model = p->model();
    BinderItem *a = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    BinderItem *b = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"));
    BinderItem *c = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Three"));
    m.ch1 = a->id;
    m.ch2 = b->id;
    m.ch3 = c->id;
    p->docs()->text(a->id)->setPlainText(QStringLiteral("The first chapter has some words in it."));
    p->docs()->text(b->id)->setPlainText(QStringLiteral("The second chapter."));
    p->docs()->text(c->id)->setPlainText(QStringLiteral("The third."));
    p->save(&err);
    m.folder = p->folderPath();
    return m;
}

// ---------------------------------------------------------------- devices

struct Dev {
    QString name, dir, backups;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    Service::Config cfg;
    QString deviceId() const { return id->deviceId(); }
    bool start()
    {
        svc = std::make_unique<Service>(cfg);
        QString err;
        const bool ok = svc->start(&err);
        if (!ok)
            std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
        return ok;
    }
};

static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + "/" + name;
    d->backups = tmp + "/backups-" + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    Service::Config &cfg = d->cfg;
    cfg.dir = d->dir;
    cfg.identity = d->id.get();
    cfg.deviceName = name;
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    cfg.backupDir = [dir = d->backups] { return dir; };
    cfg.backupKeep = [] { return 3; };
    d->start();
    return d;
}

static bool pair(Dev &host, Dev &guest)
{
    QString ca, cb;
    QObject ctx;   // (the connections end with this call: a later pairing must not write into this one's variables)
    bool fh = false, fg = false, okh = false, okg = false;
    QObject::connect(host.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
    QObject::connect(guest.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
    QObject::connect(host.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fh = true; okh = ok; });
    QObject::connect(guest.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fg = true; okg = ok; });
    if (!host.svc->openPairing())
        return false;
    guest.svc->pairWith("127.0.0.1", host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); })) {
        std::printf("      no codes: '%s' '%s'\n", qPrintable(ca), qPrintable(cb));
        return false;
    }
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    return okh && okg;
}

struct Win {
    std::unique_ptr<ServiceClient> client;
    std::unique_ptr<Project> project;
    QString error;
    bool open(Service &svc, const QString &folder)
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        svc.attachWindow(pr.a);
        client = std::make_unique<ServiceClient>(pr.b);
        const ServiceClient::Attached a = client->attach(folder, false);
        if (!a.ok) {
            error = a.code;
            return false;
        }
        project = Project::open(folder, &error, client->follower());
        if (!project)
            return false;
        client->follower()->capture().setListener([c = client.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        return true;
    }
    bool lock(const QString &docId)
    {
        client->lock({"doc:" + docId});
        return waitFor([&] { return client->holds("doc:" + docId); });
    }
    bool setText(const QString &docId, const QString &text)
    {
        project->docs()->text(docId)->setPlainText(text);
        QString err;
        return project->save(&err);
    }
};

static BinderItem *byTitle(Project *p, const QString &title)
{
    std::function<BinderItem *(BinderItem *)> in = [&](BinderItem *i) -> BinderItem * {
        if (i->title == title)
            return i;
        for (const auto &c : i->children)
            if (BinderItem *f = in(&*c))
                return f;
        return nullptr;
    };
    return p ? in(p->root()) : nullptr;
}

// ---------------------------------------------------------------- 1. the parts alone

static void testParts(const QString &tmp)
{
    std::printf("== two changes of one entry\n");
    const QString base = QStringLiteral("<Item id=\"a\" label=\"1\"><Title>One</Title><Synopsis>s</Synopsis><Keywords><Keyword id=\"1\"/></Keywords></Item>");
    auto with = [&](const QString &from, const QString &to) { return QString(base).replace(from, to); };
    QString out;
    check(mergeParts(base, with("One", "Mine"), with("label=\"1\"", "label=\"2\""), &out) && out.contains("Mine") && out.contains("label=\"2\""),
          QStringLiteral("a title changed here and a label changed there are both kept"), out);
    check(mergeParts(base, with("<Synopsis>s<", "<Synopsis>mine<"), with("One", "Theirs"), &out) && out.contains("mine") && out.contains("Theirs"),
          QStringLiteral("a synopsis and a title, too"), out);
    check(!mergeParts(base, with("One", "Mine"), with("One", "Theirs"), &out), QStringLiteral("the same title changed twice is not put together"), out);
    check(mergeParts(base, with("One", "Same"), with("One", "Same"), &out) && out.contains("Same"), QStringLiteral("... unless both say the same"), out);
    check(mergeParts(base, base, with("One", "Theirs"), &out) && out.contains("Theirs"), QStringLiteral("what was not changed here takes the other one's change"), out);

    std::printf("== a refused deletion\n");
    {
        WindowChange h;
        Op title;
        title.kind = Op::ItemFields;
        title.id = "b";
        title.element = "<Item id=\"b\"><Title>New</Title></Item>";
        Op gone;
        gone.kind = Op::ItemDelete;
        gone.id = "a";
        h.ops << title << gone;
        proto::FileOp tree;
        tree.kind = proto::FileOp::RemoveTree;
        tree.path = "content/a";
        h.files << tree;
        QJsonArray units;
        for (const proto::Unit &u : unitsOf(h))
            units.append(proto::toJson(u));
        QJsonArray rest;
        QStringList items;
        check(withoutRemovals(units, QJsonArray{QJsonObject{{"code", "LOCK_HELD"}, {"detail", "doc:a"}}}, &rest, &items) && items == QStringList{"a"},
              QStringLiteral("a deletion refused because the document is written in elsewhere is taken out of the request"), items.join(' '));
        const QByteArray left = QJsonDocument(rest).toJson(QJsonDocument::Compact);
        check(left.contains("New") && !left.contains("item.delete") && !left.contains("content/a"), QStringLiteral("... with its files, and the other change stays"), QString::fromUtf8(left));
        check(!withoutRemovals(units, QJsonArray{QJsonObject{{"code", "NO_SPACE"}, {"detail", ""}}}, &rest, &items), QStringLiteral("a request refused for another reason is not changed"));
    }

    std::printf("== what waits to be sent\n");
    {
        const QString root = tmp + "/outbox";
        Outbox o(root);
        QString err;
        o.load(&err);
        auto unit = [](const QString &name) { return QJsonObject{{"name", name}, {"bases", QJsonObject()}, {"ops", QJsonArray()}, {"files", QJsonArray()}}; };
        const QString first = o.add(QJsonArray{unit("doc:a"), unit("doc:b")}, {}, 1, &err);
        const QString second = o.add(QJsonArray{unit("doc:a")}, {}, 2, &err);
        QString other;
        check(o.split(first, {"doc:b"}, &other, &err) && o.pending().size() == 3, QStringLiteral("a request is divided"), err);
        check(o.pending().size() == 3 && !other.isEmpty() && other != first && o.pending().at(1).opId == other, QStringLiteral("... and says which request holds the other part"));
        auto order = [](const Outbox &x) {
            QStringList l;
            for (const OutboxEntry &e : x.pending())
                for (const QJsonValue &v : e.units)
                    l << v.toObject().value("name").toString();
            return l.join(' ');
        };
        check(order(o) == "doc:b doc:a doc:a" && o.pending().last().opId == second, QStringLiteral("its two parts stay before the request made after it"), order(o));
        Outbox again(root);
        again.load(&err);
        check(again.pending().size() == 3 && again.pending().last().opId == second, QStringLiteral("... after a new start, too"), order(again));
        check(o.split(second, {"doc:a"}, &other, &err) && o.pending().size() == 3, QStringLiteral("nothing to divide: nothing happens"));
    }

    std::printf("== an entry that cannot be read just now\n");
    {
        const QString root = tmp + "/unread";
        QHash<QString, QByteArray> blobs;
        const QByteArray words = "words that wait";
        blobs.insert(QString::fromLatin1(QCryptographicHash::hash(words, QCryptographicHash::Sha256).toHex()), words);
        const QJsonArray units{QJsonObject{{"name", "doc:X"}, {"bases", QJsonObject()}, {"ops", QJsonArray()}, {"files", QJsonArray()}}};
        QString id;
        {
            Outbox o(root);
            o.load();
            QString err;
            id = o.add(units, blobs, 1, &err);
            check(!id.isEmpty(), QStringLiteral("a change waits"), err);
        }
        const QString file = root + "/outbox/" + QDir(root + "/outbox").entryList({"*.json"}, QDir::Files).value(0);
        QFile::rename(file, root + "/aside");
#ifdef Q_OS_WIN
        // (a file that opens and cannot be read: another handle keeps its content locked)
        QFile::copy(root + "/aside", file);
        const HANDLE keeper = ::CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ | GENERIC_WRITE,
                                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        OVERLAPPED whole = {};
        check(keeper != INVALID_HANDLE_VALUE && ::LockFileEx(keeper, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, 0, &whole),
              QStringLiteral("(its file opens and cannot be read)"));
#else
        QFile::link("/proc/self/mem", file); // (a file that opens and cannot be read)
#endif
        {
            Outbox o(root);
            o.load();
            check(o.pending().isEmpty() && QFileInfo::exists(file) && QDir(root + "/drafts").entryList(QDir::Files).isEmpty(),
                  QStringLiteral("the drive reports an error: it stays where it is"));
            check(o.referenced(blobs.constBegin().key()), QStringLiteral("... and its text is not taken for one that nobody needs"));
            QString err;
            const QString next = o.add(units, {}, 2, &err);
            check(!next.isEmpty() && QDir(root + "/outbox").entryList({"*.json"}, QDir::Files, QDir::Name).value(1).contains(next),
                  QStringLiteral("... and what comes now is numbered after it"), err);
            o.done(next);
        }
#ifdef Q_OS_WIN
        ::CloseHandle(keeper);
#endif
        QFile::remove(file);
        QFile::rename(root + "/aside", file);
        Outbox o(root);
        o.load();
        check(o.pending().size() == 1 && o.pending().first().opId == id, QStringLiteral("the next time it can be read, and waits as before"));
        QFile f(file);
        f.open(QIODevice::WriteOnly);
        f.write("no JSON");
        f.close();
        Outbox d(root);
        d.load();
        check(d.pending().isEmpty() && !QFileInfo::exists(file) && QDir(root + "/drafts").entryList(QDir::Files).size() == 1, QStringLiteral("a damaged one is set aside among the drafts"));
    }
    std::printf("== outside the project folder\n");
    {
        const QString uuid = "11111111-2222-3333-4444-555555555555";
        const QString dir = tmp + "/registry";
        QDir().mkpath(dir);
        Registry r(dir);
        qint64 epoch = 0, seq = 0;
        check(!r.lastCount(uuid, &epoch, &seq), QStringLiteral("no commit number is known at first"));
        r.noteCount(uuid, 2, 41);
        r.noteCount(uuid, 2, 42);
        Registry other(dir);
        check(other.lastCount(uuid, &epoch, &seq) && epoch == 2 && seq == 42, QStringLiteral("the highest commit number is kept in the program's data folder"), QStringLiteral("%1 %2").arg(epoch).arg(seq));
        RegistryEntry e;
        e.uuid = uuid;
        e.addresses = QJsonObject{{"device", QJsonArray{"192.168.1.5:4242"}}};
        QString err;
        check(r.upsert(e, &err) && RegistryEntry::fromJson(e.toJson()).addresses == e.addresses, QStringLiteral("the addresses of the project's devices are remembered"), err);
        // a lock file without a content: the computer lost its power while it was written
        const QString lock = dir + "/host-" + uuid + ".lock";
        QFile f(lock);
        f.open(QIODevice::WriteOnly);
        f.close();
        check(!r.lockHost(uuid, &err), QStringLiteral("a lock file that names nobody counts at first (it may be just being written)"));
        check(waitFor([&] { return r.lockHost(uuid, &err); }, 9000), QStringLiteral("... and is nobody's after some seconds"), err);
        Registry second(dir);
        check(!second.lockHost(uuid, &err), QStringLiteral("a lock that somebody holds stays")); 
        check(r.remove(uuid, &err) && !r.lastCount(uuid, &epoch, &seq), QStringLiteral("a project that is no longer shared leaves no number behind"), err);
    }

    std::printf("== a change that is made from nothing the host has\n");
    {
        proto::Unit u;
        const QJsonObject o{{"name", "doc:a"}, {"bases", QJsonObject{{"doc:a", double(proto::kNotRead)}}}, {"ops", QJsonArray()}, {"files", QJsonArray()}};
        check(proto::fromJson(o, &u) && u.bases.value("doc:a") == proto::kNotRead, QStringLiteral("it is read back from the list of what waits (its draft is shown then)"));
        QJsonObject far = o;
        far.insert("bases", QJsonObject{{"doc:a", double(proto::kNoSuchRevision)}});
        check(proto::fromJson(far, &u) && u.bases.value("doc:a") > 1000000000, QStringLiteral("and what the host is told is a number that a host of 0.110.0 can read, too"));
    }

    std::printf("== recovery drafts of every kind\n");
    {
        const QString folder = tmp + "/kinds", local = tmp + "/kinds-local";
        auto put = [&](const QString &path, const QByteArray &data) {
            QDir().mkpath(QFileInfo(folder + "/" + path).absolutePath());
            QFile f(folder + "/" + path);
            f.open(QIODevice::WriteOnly);
            f.write(data);
        };
        AuthoredCommit c;
        c.seq = 7;
        c.epoch = 1;
        c.paths = QStringList{"content/doc-1/text.md", "content/doc-1/notes.md", "content/doc-1/mindmap.scap", "snapshots/doc-1/20260102-030405.md", "objects/characters/obj-1.json"};
        QStringList known;
        for (const QString &p : std::as_const(c.paths))
            if (!classify(p).resource.isEmpty()) {
                put(p, "of " + p.toUtf8());
                known << p;
            }
        Op label;
        label.kind = Op::Section;
        label.name = "Labels";
        label.element = "<Labels/>";
        c.ops = QJsonArray{proto::toJson(label)};
        RecoveryDrafts store(local);
        QString err;
        const int made = makeSplitDrafts(store, folder, "p", "me", {c}, 1, 5, "split", 1, &err);
        QSet<QString> resources;
        bool mindMap = false;
        for (const Draft &d : store.list()) {
            resources << d.resource;
            for (int i = 0; i < d.files.size(); ++i)
                mindMap = mindMap || (d.files.at(i).endsWith("mindmap.scap") && store.file(d.id, i) == "of content/doc-1/mindmap.scap");
        }
        check(known.size() == 5 && made == 5 && resources.contains("doc:doc-1") && resources.contains("mindmap:doc-1") && resources.contains("snapshots:doc-1"),
              QStringLiteral("a text with its notes, a mind map, snapshots, an object and the labels: five drafts"), QStringLiteral("%1 files, %2: ").arg(known.size()).arg(made) + QStringList(resources.values()).join(' ') + err);
        check(mindMap, QStringLiteral("... each with its files"));
        check(makeSplitDrafts(store, folder, "p", "me", {c}, 1, 5, "split", 2, &err) == 5 && store.list().size() == 5, QStringLiteral("the step done twice makes no draft twice"), QString::number(store.list().size()));
        CommitLedger ledger(tmp + "/ledger.json");
        ledger.load();
        check(ledger.add(c) && ledger.add(c) && ledger.size() == 1 && ledger.has(7, 1) && !ledger.has(8, 1), QStringLiteral("a commit told twice is in the ledger once"), QString::number(ledger.size()));
    }
}

// ---------------------------------------------------------------- 2. two devices, one with the program's window

struct Shared {
    std::unique_ptr<Dev> H, C;
    Made m;
    QString uuid, replica;
    std::unique_ptr<livesync::ServiceControl> control;
    std::unique_ptr<MainWindow> w;
    Win far;
    ~Shared()
    {
        w.reset();
        far.project.reset();
        far.client.reset();
        livesync::dialogHooks().confirm = nullptr;
        livesync::setLiveSyncControl(nullptr);
        ui::setInProcessLiveSyncService(nullptr);
    }
};

// the program's window is on the device that joined; the host's window is a plain one
static std::unique_ptr<Shared> share(const QString &tmp, const QString &name)
{
    auto s = std::make_unique<Shared>();
    s->H = makeDev(tmp, name + "H");
    s->C = makeDev(tmp, name + "C");
    if (!pair(*s->H, *s->C))
        return nullptr;
    s->m = makeProject(tmp + "/" + name, name);
    QString err;
    s->uuid = s->H->svc->shareProject(s->m.folder, &err);
    s->H->svc->setAccess(s->uuid, s->C->deviceId(), Role::Editor);
    s->replica = s->C->svc->joinProject(s->H->deviceId(), s->uuid, name, "127.0.0.1", s->H->svc->port(), &err);
    if (!waitFor([&] { return s->C->svc->clientSession(s->uuid) && s->C->svc->clientSession(s->uuid)->state() == ClientSession::State::Ready; }, 25000)
        || !s->far.open(*s->H->svc, s->m.folder))
        return nullptr;
    s->far.client->follow();
    s->control = std::make_unique<livesync::ServiceControl>(s->C->svc.get());
    livesync::setLiveSyncControl(s->control.get());
    ui::setInProcessLiveSyncService(s->C->svc.get());
    s->w = std::make_unique<MainWindow>();
    s->w->resize(1300, 800);
    s->w->show();
    waitFor([&] { return s->w->findChild<livesync::LiveSyncUi *>() != nullptr; }, 2000);
    if (!s->w->openProject(Project::resolveProjectFile(s->replica)) || !s->w->project() || !s->w->project()->isFollower())
        return nullptr;
    return s;
}

static QByteArray boardWith(const QString &text)
{
    mindmap::Board b;
    mindmap::Note n;
    n.id = 1;
    n.text = text;
    b.notes << n;
    return b.toXml();
}

static QStringList notesOf(MindMapDoc *d)
{
    QStringList l;
    for (const mindmap::Note &n : std::as_const(d->board.notes))
        l << n.text;
    return l;
}

static void testWindow(const QString &tmp, const QString &shots)
{
    std::printf("== two devices, one with the program's window\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = share(tmp, "Win");
    check(bool(s), QStringLiteral("two devices share a project, and the program's window has it open"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    Project *p = w.project();
    QString err;

    std::printf("-- an open mind map\n");
    const QString mapPath = "content/" + s->m.ch1 + "/mindmap.scap";
    MindMapDoc *map = mindmaps::docFor(p, s->m.ch1);
    check(map && notesOf(map).isEmpty(), QStringLiteral("the mind map of a chapter is open and empty"));
    s->far.client->putFiles({{mapPath, boardWith("From the other device")}});
    check(waitFor([&] { return notesOf(map).contains("From the other device"); }), QStringLiteral("another device's change shows in the open mind map"), notesOf(map).join(" | "));
    check(!map->isDirty(), QStringLiteral("... and counts as saved"));
    map->change("Add", [&] {
        mindmap::Note n;
        n.id = 77;
        n.text = "Mine, not saved yet";
        map->board.notes << n;
    });
    s->far.client->putFiles({{mapPath, boardWith("The other device again")}});
    // (0.111.0: a question; before, a recovery draft)
    const auto there = [&](const QString &folder) {
        QByteArray all = readAll(folder + "/" + mapPath);
        for (const Conflict &q : questionsIn(folder)) {
            QByteArray other;
            if (q.doc == s->m.ch1 && readOther(folder, q, &other))
                all += other;
        }
        return all.contains("Mine, not saved yet") && all.contains("The other device again");
    };
    check(waitFor([&] { return there(s->m.folder) && there(s->replica); }, 80000),
          QStringLiteral("changed on both sides at once: one stands in the project, a question has the other one, on both devices"),
          QStringLiteral("%1 and %2 question(s)").arg(questionsIn(s->m.folder).size()).arg(questionsIn(s->replica).size()));

    std::printf("-- the Trash and a writer elsewhere\n");
    check(s->far.lock(s->m.ch2), QStringLiteral("the other device writes in chapter two"));
    BinderItem *ch2 = p->item(s->m.ch2);
    p->model()->moveToTrash({ch2});
    p->save(&err);
    check(waitFor([&] { return p->item(s->m.ch2) && p->item(s->m.ch2)->parent == p->draft(); }), QStringLiteral("a document put into the Trash meanwhile comes back to its place"));
    check(w.statusNote().contains("Chapter Two"), QStringLiteral("... and a note says so"), w.statusNote());
    w.grab().save(shots + "/v1101l-stays.png");
    check(s->far.setText(s->m.ch2, "Written on while the other one threw it away.") && waitFor([&] { return readAll(s->replica + "/content/" + s->m.ch2 + "/text.md").contains("threw it away"); }),
          QStringLiteral("the writer's text goes on"));
    s->far.client->unlock({"doc:" + s->m.ch2});
}

// a window that came to the service while the copy was still being made, and opened the project then
static void testEarlyWindow(const QString &tmp)
{
    std::printf("== a window that is there before the copy is whole\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto H = makeDev(tmp, "EarlyH"), C = makeDev(tmp, "EarlyC");
    check(pair(*H, *C), QStringLiteral("the devices pair"));
    const Made m = makeProject(tmp + "/Early", "Early");
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    const QString replica = C->svc->joinProject(H->deviceId(), uuid, "Early", "127.0.0.1", H->svc->port(), &err);
    net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
    C->svc->attachWindow(pr.a);
    ServiceClient client(pr.b);
    int replaced = 0;
    QObject::connect(&client, &ServiceClient::replicaReplaced, &client, [&] { ++replaced; });
    const bool early = client.attach(replica, false).ok && !client.replicaReady();
    check(early && waitFor([&] { return client.replicaReady() && replaced > 0; }, 25000), QStringLiteral("the window waits until the copy is whole"), QStringLiteral("early %1, told %2").arg(early).arg(replaced));
    auto p = Project::open(replica, &err, client.follower());
    check(bool(p), QStringLiteral("then it opens the project"), err);
    if (!p)
        return;
    int told = 0;
    QObject::connect(&client, &ServiceClient::eventApplied, &client, [&] { ++told; });
    client.follow();
    client.lock({"doc:" + m.ch1});
    waitFor([&] { return client.holds("doc:" + m.ch1); });
    p->docs()->text(m.ch1)->setPlainText("Written in the early window.");
    p->save(&err);
    check(waitFor([&] { return readAll(m.folder + "/content/" + m.ch1 + "/text.md").contains("Written in the early window."); }, 10000),
          QStringLiteral("what is written in it reaches the host, and is no draft"), QString::number(C->svc->drafts(uuid).size()));
    check(waitFor([&] { return told > 0; }), QStringLiteral("and the window is told of every commit"));
    p.reset();
}

static void testDraftsWindow(const QString &tmp, const QString &shots)
{
    std::printf("== the Recovery Drafts window\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = share(tmp, "Dra");
    check(bool(s), QStringLiteral("two devices share a project, and the program's window has it open"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    RecoveryDrafts &store = s->C->svc->authority(s->uuid)->drafts();
    QString err;
    int n = 0;
    auto add = [&](const QString &resource, const QString &doc, const QString &title, const QString &textPath, const QByteArray &text, const QStringList &files, const QList<QByteArray> &bytes) {
        Draft d;
        d.project = s->uuid;
        d.resource = resource;
        d.document = doc;
        d.title = title;
        d.reason = "split";
        d.author = s->C->deviceId();
        d.forkEpoch = 1;
        d.forkSeq = ++n;
        d.createdMs = 1700000000000 + n;
        d.hasText = !textPath.isEmpty();
        d.textPath = textPath;
        d.files = files;
        d.id = RecoveryDrafts::idFor(s->uuid, 1, n, resource, d.author);
        return store.add(d, text, QByteArray(), &err, bytes);
    };
    const QString map = "content/" + s->m.ch1 + "/mindmap.scap";
    check(add("mindmap:" + s->m.ch1, s->m.ch1, "", "", {}, {map}, {boardWith("The board of the draft")})
              && add("snapshots:" + s->m.ch2, s->m.ch2, "", "", {}, {"snapshots/" + s->m.ch2 + "/20260102-030405.md"}, {"An earlier text."})
              && add("doc:NOT-THERE", "NOT-THERE", "A lost chapter", "content/NOT-THERE/text.md", "The text of a chapter that is gone.", {}, {}),
          QStringLiteral("three drafts: a mind map, snapshots, a text whose document is gone"), err);
    livesync::dialogHooks().confirm = [](QWidget *, const QString &, const QString &, const QString &) { return true; };
    livesync::DraftsDialog *dlg = livesync::showDraftsDialog(&w, s->uuid);
    auto *tree = dlg->findChild<QTreeWidget *>("draftsTree");
    auto *note = dlg->findChild<QLabel *>("draftNote");
    auto select = [&](const QString &title) {
        for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->text(1) == title) {
                tree->setCurrentItem(tree->topLevelItem(i));
                return true;
            }
        return false;
    };
    auto on = [&](const char *name) { return dlg->findChild<QPushButton *>(name)->isEnabled(); };
    auto buttons = [&] { return QStringLiteral("%1%2%3%4").arg(on("draftCompare")).arg(on("draftKeep")).arg(on("draftTake")).arg(on("draftDelete")); };
    QStringList titles;
    for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
        titles << tree->topLevelItem(i)->text(1);
    check(select("Chapter One (mind map)") && buttons() == "0011", QStringLiteral("a mind map can be taken over, not compared"), titles.join(" | ") + " " + buttons());
    dlg->grab().save(shots + "/v1101l-drafts.png");
    dlg->findChild<QPushButton *>("draftTake")->click();
    check(waitFor([&] { return readAll(s->m.folder + "/" + map).contains("The board of the draft") && notesOf(mindmaps::docFor(w.project(), s->m.ch1)).contains("The board of the draft"); }, 10000),
          QStringLiteral("... and is the project's then, on the host too"), note->text());
    check(select("Chapter Two (snapshots)") && buttons() == "0101", QStringLiteral("snapshots can be kept as copies"), buttons());
    dlg->findChild<QPushButton *>("draftKeep")->click();
    BinderItem *copy = nullptr;
    for (const auto &c : w.project()->draft()->children)
        if ((&*c)->title.startsWith("Chapter Two (snapshot of"))
            copy = &*c;
    check(copy && w.project()->docs()->text(copy->id)->toPlainText() == "An earlier text.", QStringLiteral("... each as a document with its text"), note->text());
    check(select("A lost chapter") && buttons() == "1111", QStringLiteral("a text whose document is gone has all four"), buttons());
    dlg->findChild<QPushButton *>("draftTake")->click();
    check(waitFor([&] {
              BinderItem *i = byTitle(w.project(), "A lost chapter");
              return i && w.project()->docs()->text(i->id)->toPlainText() == "The text of a chapter that is gone.";
          }, 10000),
          QStringLiteral("... and is a document of the project again after Take Over"), note->text());
    check(tree->topLevelItemCount() == 3, QStringLiteral("no draft goes by itself"), QString::number(tree->topLevelItemCount()));
    dlg->close();
}

static void testFullDrive(const QString &tmp, const QString &shots)
{
    std::printf("== a drive that takes nothing\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = share(tmp, "Full");
    check(bool(s), QStringLiteral("two devices share a project, and the program's window has it open"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    Project *p = w.project();
    QString err;
    w.findChild<LiveSyncGlue *>()->client()->lock({"doc:" + s->m.ch1});
    check(waitFor([&] { return w.findChild<LiveSyncGlue *>()->client()->holds("doc:" + s->m.ch1); }), QStringLiteral("the window may write in chapter one"));
    // (a file where the folder of the waiting changes stood: nothing can be written there, for a program that runs as root neither)
    const QString outbox = s->replica + "/livesync-local/outbox";
    check(QDir().rename(outbox, outbox + "-away"), QStringLiteral("(the folder of the waiting changes is taken away)"));
    QFile block(outbox);
    block.open(QIODevice::WriteOnly);
    block.close();
    p->docs()->text(s->m.ch1)->setPlainText("Written on a full drive.");
    p->save(&err);
    check(waitFor([&] { return w.statusNote().contains("not saved"); }), QStringLiteral("a note says that the last changes are not saved"), w.statusNote());
    w.grab().save(shots + "/v1101l-full.png");
    check(waitFor([&] { return s->C->svc->statusModel()->project(s->uuid).state == ShareState::Problem; }, 3000), QStringLiteral("... and the Live Sync button says Problem"),
          s->C->svc->statusModel()->project(s->uuid).problemText);
    check(p->needsEmergencyCopy(), QStringLiteral("the emergency copy counts them"));
    const QString away = tmp + "/away";
    QDir().mkpath(away);
    const EmergencyReport rep = p->makeEmergencyCopy(away);
    bool inCopy = false;
    QDirIterator it(away, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        inCopy = readAll(it.next()).contains("Written on a full drive.") || inCopy;
    check(inCopy, QStringLiteral("... and holds them"));
    Q_UNUSED(rep);
    bool asked = false;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()); box && box->objectName() == "closeUnsavedQuestion") {
            asked = true;
            box->reject(); // Keep Open
        }
    });
    answer.start(100);
    check(!w.closeProject() && asked && w.project(), QStringLiteral("closing the project asks first, and Keep Open keeps it open"), QStringLiteral("asked %1").arg(asked));
    answer.stop();
    QFile::remove(outbox);
    QDir().rename(outbox + "-away", outbox);
    check(waitFor([&] { return readAll(s->m.folder + "/content/" + s->m.ch1 + "/text.md").contains("Written on a full drive."); }, 20000),
          QStringLiteral("with room again the text goes to the host by itself"), w.statusNote());
    check(waitFor([&] { return w.statusNote().contains("could write again"); }, 5000), QStringLiteral("... and a note says so"), w.statusNote());
    check(waitFor([&] { return s->C->svc->statusModel()->project(s->uuid).state == ShareState::UpToDate; }, 5000), QStringLiteral("... and the button Up to date"),
          s->C->svc->statusModel()->project(s->uuid).problemText);
    check(w.closeProject(), QStringLiteral("then the project closes without a question"));
}

// ---------------------------------------------------------------- a folder set back, a copy left and joined again

static bool copyTree(const QString &from, const QString &to)
{
    std::error_code ec;
    std::filesystem::remove_all(to.toStdString(), ec);
    std::filesystem::copy(from.toStdString(), to.toStdString(), std::filesystem::copy_options::recursive, ec);
    return !ec;
}

static bool isReady(Dev &d, const QString &uuid)
{
    waitFor([] { return false; }, 300); // (a connection that has just ended is noticed first)
    return waitFor([&] { return d.svc->clientSession(uuid) && d.svc->clientSession(uuid)->state() == ClientSession::State::Ready; }, 25000);
}

// a window that opens, writes one document, waits until the text is in `there`, and closes
static bool writeOnce(Dev &d, const QString &folder, const QString &doc, const QString &text, const QString &there)
{
    Win w;
    if (!w.open(*d.svc, folder)) {
        std::printf("      %s: %s\n", qPrintable(d.name), qPrintable(w.error));
        return false;
    }
    w.client->follow();
    waitFor([&] { return !w.client->readOnly(); }, 15000);
    const bool ok = w.lock(doc) && w.setText(doc, text)
                    && waitFor([&] { return readAll(there + "/content/" + doc + "/text.md").contains(text.toUtf8()); }, 10000) && w.client->flush(5000);
    w.client->detach();
    w.project.reset();
    w.client.reset();
    waitFor([] { return false; }, 100);
    return ok;
}

static bool inDrafts(Dev &d, const QString &uuid, const QByteArray &text)
{
    if (!d.svc->authority(uuid))
        return false;
    QDirIterator it(d.svc->authority(uuid)->drafts().root(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        if (readAll(it.next()).contains(text))
            return true;
    return false;
}

static void testSetBack(const QString &tmp, bool handOver)
{
    std::printf("== the host's folder is set back, and %s before a device comes back that was away\n",
                handOver ? "another device takes over the hosting" : "it writes and starts again");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    const QString n = handOver ? QStringLiteral("SbO") : QStringLiteral("SbR");
    auto H = makeDev(tmp, n + "H"), B = makeDev(tmp, n + "B"), C = makeDev(tmp, n + "C");
    check(pair(*H, *B) && pair(*H, *C) && pair(*B, *C), QStringLiteral("three devices pair"));
    H->cfg.port = H->svc->port(); // (they find each other again after a restart)
    B->cfg.port = B->svc->port();
    const Made m = makeProject(tmp + "/" + n, n);
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    QStringList replicas;
    for (Dev *d : {B.get(), C.get()}) {
        H->svc->setAccess(uuid, d->deviceId(), Role::Editor);
        replicas << d->svc->joinProject(H->deviceId(), uuid, n, "127.0.0.1", H->svc->port(), &err);
        check(isReady(*d, uuid), d->name + QStringLiteral(" has a copy"));
    }
    check(writeOnce(*H, m.folder, m.ch2, "An early change.", m.folder), QStringLiteral("the host writes"));
    B->svc.reset(); // (it takes no part in what the folder loses)
    H->svc.reset();
    check(copyTree(m.folder, tmp + "/" + n + "-backup"), QStringLiteral("(a backup of the folder)"));
    check(H->start(), QStringLiteral("the host starts again"));
    check(isReady(*C, uuid) && writeOnce(*C, replicas.at(1), m.ch1, "Written after the backup was made.", m.folder), QStringLiteral("C writes, and the host has it"));
    C->svc.reset();
    H->svc.reset();
    check(copyTree(tmp + "/" + n + "-backup", m.folder), QStringLiteral("(the backup is put back in the place of the folder)"));
    check(H->start() && !readAll(m.folder + "/content/" + m.ch1 + "/text.md").contains("after the backup"), QStringLiteral("the host starts with the older folder"));
    if (handOver) {
        check(B->start() && isReady(*B, uuid), QStringLiteral("B comes back"));
        check(H->svc->transferHosting(uuid, B->deviceId(), &err) && waitFor([&] { return B->svc->isHosting(uuid); }, 15000), QStringLiteral("... and takes over the hosting"), err);
        check(isReady(*H, uuid), QStringLiteral("... the host before follows it"));
        check(writeOnce(*B, replicas.at(0), m.ch3, "Written by the new host.", replicas.at(0)), QStringLiteral("... and it writes"));
    } else {
        check(writeOnce(*H, m.folder, m.ch3, "Written after the folder was set back.", m.folder)
                  && writeOnce(*H, m.folder, m.ch2, "And once more.", m.folder), QStringLiteral("it writes"));
        H->svc.reset();
        check(H->start(), QStringLiteral("... and starts again"));
    }
    check(C->start(), QStringLiteral("C comes back"));
    if (handOver)
        C->svc->setPeerAddress(B->deviceId(), "127.0.0.1", B->svc->port()); // (what its call in the network would tell)
    const QString hostFolder = handOver ? replicas.at(0) : m.folder;
    const bool same = waitFor([&] {
        return C->svc->clientSession(uuid) && C->svc->clientSession(uuid)->state() == ClientSession::State::Ready
               && readAll(replicas.at(1) + "/content/" + m.ch1 + "/text.md") == readAll(hostFolder + "/content/" + m.ch1 + "/text.md")
               && readAll(replicas.at(1) + "/content/" + m.ch3 + "/text.md") == readAll(hostFolder + "/content/" + m.ch3 + "/text.md");
    }, 25000);
    check(same, QStringLiteral("it has the project of the host again"),
          QStringLiteral("state %1, host %2 (B is %3), ch1 '%4' and '%5', ch3 '%6' and '%7'").arg(C->svc->clientSession(uuid) ? int(C->svc->clientSession(uuid)->state()) : -1)
              .arg(C->svc->authority(uuid) ? C->svc->authority(uuid)->host().left(8) : QString(), B->deviceId().left(8),
                   QString::fromUtf8(readAll(replicas.at(1) + "/content/" + m.ch1 + "/text.md")), QString::fromUtf8(readAll(hostFolder + "/content/" + m.ch1 + "/text.md")),
                   QString::fromUtf8(readAll(replicas.at(1) + "/content/" + m.ch3 + "/text.md")), QString::fromUtf8(readAll(hostFolder + "/content/" + m.ch3 + "/text.md"))));
    // (0.111.0: it goes back into the project; before, it became a recovery draft)
    check(waitFor([&] { return readAll(replicas.at(1) + "/content/" + m.ch1 + "/text.md").contains("Written after the backup was made.")
                               && readAll(hostFolder + "/content/" + m.ch1 + "/text.md").contains("Written after the backup was made."); }, 20000),
          QStringLiteral("... and the host has the newer text again that it had lost"), QStringLiteral("draft %1, questions %2").arg(inDrafts(*C, uuid, "Written after the backup was made.")).arg(questionsIn(hostFolder).size()));
    check(questionsIn(hostFolder).isEmpty(), QStringLiteral("... without a question"));
}

static void testJoinAgain(const QString &tmp)
{
    std::printf("== a copy is left and joined again\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto H = makeDev(tmp, "AgH"), C = makeDev(tmp, "AgC");
    check(pair(*H, *C), QStringLiteral("the devices pair"));
    const Made m = makeProject(tmp + "/Ag", "Ag");
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    C->svc->joinProject(H->deviceId(), uuid, "Ag", "127.0.0.1", H->svc->port(), &err);
    check(isReady(*C, uuid), QStringLiteral("C has a copy"));
    auto notes = [&] {
        QStringList l;
        QDirIterator it(C->dir, {"count-*", "authority-*"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            l << QFileInfo(it.next()).fileName();
        return l;
    };
    // (as a copy leaves them that hosted for a while: a count, and an authority of a later epoch)
    const QStringList before = notes();
    check(!before.isEmpty(), QStringLiteral("notes about it lie beside the list of projects"), before.join(", "));
    QString dir;
    {
        QDirIterator it(C->dir, {"authority-*"}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext())
            dir = QFileInfo(it.next()).absolutePath();
    }
    QFile count(dir + "/count-" + uuid + ".json");
    count.open(QIODevice::WriteOnly);
    count.write("{\"epoch\":9,\"seq\":5000}");
    count.close();
    C->svc->stopSharing(uuid, &err);
    check(notes().isEmpty(), QStringLiteral("they go when the copy is left"), notes().join(", "));
    const QString again = C->svc->joinProject(H->deviceId(), uuid, "Ag", "127.0.0.1", H->svc->port(), &err);
    check(isReady(*C, uuid) && writeOnce(*C, again, m.ch1, "Written in the second copy.", m.folder), QStringLiteral("joined again it works as a new copy"), err);
}

// ---------------------------------------------------------------- what the host's project writes by itself

static void testNewDay(const QString &tmp)
{
    std::printf("== the host opens a project that was used on another day\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto H = makeDev(tmp, "NdH"), B = makeDev(tmp, "NdB"), C = makeDev(tmp, "NdC");
    check(pair(*H, *B) && pair(*H, *C), QStringLiteral("three devices pair"));
    const Made m = makeProject(tmp + "/Nd", "Nd");
    QString index;
    {
        const QStringList l = QDir(m.folder).entryList({"*.qbx"}, QDir::Files);
        index = l.value(0);
    }
    QByteArray bytes = readAll(m.folder + "/" + index);
    const QByteArray key = "sessionStart=\"";
    const int at = int(bytes.indexOf(key)) + int(key.size());
    check(at > key.size() && bytes.mid(at, 4).toInt() > 2000, QStringLiteral("(the project file names the start of the writing session)"));
    bytes.replace(at, 4, "2020");
    {
        QFile f(m.folder + "/" + index);
        f.open(QIODevice::WriteOnly);
        f.write(bytes);
    }
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    H->svc->setAccess(uuid, B->deviceId(), Role::Editor);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    const QString first = B->svc->joinProject(H->deviceId(), uuid, "Nd", "127.0.0.1", H->svc->port(), &err);
    check(isReady(*B, uuid), QStringLiteral("B has a copy"), err);
    const bool written = waitFor([&] { return !readAll(m.folder + "/" + index).contains("sessionStart=\"2020"); }, 15000);
    check(written, QStringLiteral("the host starts a new writing session and saves it"));
    waitFor([] { return false; }, 300);
    qint64 size = 0;
    const QString sha = Manifest::fileSha256(m.folder + "/" + index, &size);
    const Manifest told = H->svc->hostSession(uuid) ? H->svc->hostSession(uuid)->manifest() : Manifest();
    check(told.find(index) && told.find(index)->sha256 == sha, QStringLiteral("... it offers the project file as it is on the disk"));
    check(waitFor([&] { return readAll(first + "/" + index) == readAll(m.folder + "/" + index); }, 5000), QStringLiteral("... and a connected device gets it"));
    const QString second = C->svc->joinProject(H->deviceId(), uuid, "Nd", "127.0.0.1", H->svc->port(), &err);
    check(isReady(*C, uuid) && readAll(second + "/" + index) == readAll(m.folder + "/" + index), QStringLiteral("a device that joins now gets its copy"), err);
}

// ---------------------------------------------------------------- what a device missed while it was away

// (0.111.0) An evening of writing makes hundreds of small changes. A device that comes back takes them in at once, whichever of the two wrote
// them, and the open window stays connected. More than 200 messages in a second closed the link before: with 2500 missed changes the
// device never came to the end, and a window was only read from then on.
static void testMissed(const QString &tmp)
{
    std::printf("== much missed\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = std::make_unique<Shared>();
    s->H = makeDev(tmp, "MissH");
    s->C = makeDev(tmp, "MissC");
    check(pair(*s->H, *s->C), QStringLiteral("two devices pair"));
    s->m = makeProject(tmp + "/Miss", "Miss");
    QString err;
    const QString uuid = s->H->svc->shareProject(s->m.folder, &err);
    s->H->svc->setAccess(uuid, s->C->deviceId(), Role::Editor);
    s->replica = s->C->svc->joinProject(s->H->deviceId(), uuid, "Miss", "127.0.0.1", s->H->svc->port(), &err);
    check(isReady(*s->C, uuid), QStringLiteral("the second one has a copy"));
    const quint16 port = s->H->svc->port(), portC = s->C->svc->port();
    auto text = [](const QString &folder, const QString &doc) { return readAll(folder + "/content/" + doc + "/text.md"); };
    // one change after the other, as the automatic save makes them
    auto write = [&](Win &w, const QString &doc, const QString &what, int many) {
        if (!w.lock(doc))
            return false;
        for (int i = 1; i <= many; ++i)
            if (!w.setText(doc, what.arg(i)) || !w.client->handOver(nullptr, 10000)) // (at once: a save waits a moment for the next one)
                return false;
        return true;
    };
    QElapsedTimer t;
    t.start();
    for (int many : {400, 600}) { // the second one is switched off (more than HostSession.h, kReplayMost: it compares the files)
        s->C->svc.reset();
        Win desk;
        check(desk.open(*s->H->svc, s->m.folder), QStringLiteral("the first one has a window"), desk.error);
        QObject::connect(desk.client.get(), &ServiceClient::eventApplied, desk.client.get(), [] {}); // (the window listens)
        desk.client->follow();
        const qint64 before = s->H->svc->hostSession(uuid)->seq();
        check(write(desk, s->m.ch1, "Number %1 of the evening.", many) && waitFor([&] { return desk.client->flush(10); }, 30000), QStringLiteral("%1 changes are made there").arg(many));
        const qint64 made = s->H->svc->hostSession(uuid)->seq() - before;
        std::printf("      %lld changes in %lld ms\n", (long long)made, (long long)t.restart());
        s->C->cfg.port = portC;
        check(s->C->start() && made >= many && s->far.open(*s->C->svc, s->replica), QStringLiteral("... and the second one comes back, with a window"), s->far.error);
        QObject::connect(s->far.client.get(), &ServiceClient::eventApplied, s->far.client.get(), [] {});
        s->far.client->follow();
        const bool there = waitFor([&] { return text(s->replica, s->m.ch1).contains(QStringLiteral("Number %1 of").arg(many).toUtf8()); }, 30000) && isReady(*s->C, uuid);
        ClientSession *c = s->C->svc->clientSession(uuid);
        check(there && s->far.client->linkAlive(), QStringLiteral("it has all of them, and the window is still connected"), QStringLiteral("window %4, state %1, at %2 of %3").arg(c ? int(c->state()) : -1).arg(c ? c->seq() : -1).arg(s->H->svc->hostSession(uuid)->seq()).arg(s->far.client->linkAlive()));
        std::printf("      taken in after %lld ms\n", (long long)t.restart());
        desk.client->detach();
        s->far.client->detach();
        s->far = Win();
    }
    { // the second one is on its way, with an open window
        const int many = 400;
        check(s->far.open(*s->C->svc, s->replica), QStringLiteral("the second one has a window"), s->far.error);
        QObject::connect(s->far.client.get(), &ServiceClient::eventApplied, s->far.client.get(), [] {}); // (the window listens)
        s->far.client->follow();
        s->H->svc.reset();
        check(waitFor([&] { return s->C->svc->clientSession(uuid) && s->C->svc->clientSession(uuid)->isLoopback() && !s->far.client->readOnly(); }, 20000),
              QStringLiteral("... and goes away with it"));
        t.restart();
        check(write(s->far, s->m.ch2, "Number %1 on the way.", many) && waitFor([&] { return s->far.client->flush(10); }, 30000), QStringLiteral("%1 changes are made on the way").arg(many));
        std::printf("      in %lld ms\n", (long long)t.restart());
        s->H->cfg.port = port;
        check(s->H->start(), QStringLiteral("the first one is there again"));
        // (the suite's devices are reached at 127.0.0.1 alone. When the second one was elected as the host meanwhile and had heard which address the
        // first one announces, it knows that one only)
        s->C->svc->setPeerAddress(s->H->deviceId(), "127.0.0.1", port);
        check(waitFor([&] { return text(s->m.folder, s->m.ch2).contains(QStringLiteral("Number %1 on").arg(many).toUtf8()); }, 30000) && isReady(*s->C, uuid) && s->far.client->linkAlive(),
              QStringLiteral("it has all of them, and the window is still connected"), QStringLiteral("window %1").arg(s->far.client->linkAlive()));
        std::printf("      taken in after %lld ms\n", (long long)t.restart());
    }
    { // the window asks for hundreds of documents one after the other, without a pause, and changes all of them
        Project *p = s->far.project.get();
        QStringList ids, locks;
        for (int i = 0; i < 300; ++i) {
            ids << p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Document %1").arg(i))->id;
            locks << "doc:" + ids.last();
        }
        p->save(&err);
        check(waitFor([&] { return s->far.client->flush(10) && readAll(Project::resolveProjectFile(s->m.folder)).contains(ids.last().toUtf8()); }, 30000),
              QStringLiteral("%1 new documents").arg(ids.size()));
        t.restart();
        for (const QString &r : std::as_const(locks))
            s->far.client->lock({r});
        auto held = [&] { return std::count_if(locks.begin(), locks.end(), [&](const QString &r) { return s->far.client->holds(r); }); };
        const bool all = waitFor([&] { return held() == locks.size(); }, 20000);
        ClientSession *c = s->C->svc->clientSession(uuid);
        check(all && s->far.client->linkAlive() && c && c->state() == ClientSession::State::Ready, QStringLiteral("... are all asked for and given"),
              QStringLiteral("%1 of them, window %2, state %3").arg(held()).arg(s->far.client->linkAlive()).arg(c ? int(c->state()) : -1));
        std::printf("      in %lld ms\n", (long long)t.restart());
        for (const QString &id : std::as_const(ids))
            p->docs()->text(id)->setPlainText("The new name.");
        p->save(&err);
        auto texts = [&] { return std::count_if(ids.begin(), ids.end(), [&](const QString &id) { return text(s->m.folder, id).contains("The new name."); }); };
        const bool there = waitFor([&] { return s->far.client->flush(10) && texts() == ids.size(); }, 60000);
        check(there && s->far.client->linkAlive() && s->C->svc->drafts(uuid).isEmpty(), QStringLiteral("... and what is written into all of them reaches the first one"),
              QStringLiteral("%1 of them, window %2").arg(texts()).arg(s->far.client->linkAlive()));
        std::printf("      in %lld ms\n", (long long)t.restart());
    }
    { // the second one works by itself, and ends without a change: it knows afterwards which state of the host's it goes on from (found by the
      // random test: it refused the hosting that was signed for it, and nobody hosted for good)
        s->far.client->detach();
        s->far = Win();
        // (a slow computer needs more than 20 s for the 400 changes on the way: the second one was elected as the host meanwhile, and it is the
        // first one that works by itself now)
        const ClientSession *first = s->H->svc->clientSession(uuid);
        const bool elected = first && !first->isLoopback();
        Dev &host = elected ? *s->C : *s->H, &alone = elected ? *s->H : *s->C;
        std::printf("      the host is the %s one\n", elected ? "second" : "first");
        host.svc.reset();
        const QString own = (elected ? s->m.folder : s->replica) + "/livesync/state.json";
        check(waitFor([&] { return alone.svc->clientSession(uuid) && alone.svc->clientSession(uuid)->isLoopback(); }, 20000), QStringLiteral("the other one works by itself"));
        const auto solo = [&] { return QJsonDocument::fromJson(readAll(own)).object().value(QStringLiteral("solo")).toBool(); };
        check(solo(), QStringLiteral("... and that is written down before it changes anything"), QString::fromUtf8(readAll(own).left(200)));
    }
}

// ---------------------------------------------------------------- much at once

static void testMuchAtOnce(const QString &tmp)
{
    std::printf("== much at once\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = std::make_unique<Shared>();
    s->H = makeDev(tmp, "MuchH");
    s->C = makeDev(tmp, "MuchC");
    check(pair(*s->H, *s->C), QStringLiteral("two devices pair"));
    s->m = makeProject(tmp + "/Much", "Much");
    QString err;
    const QString uuid = s->H->svc->shareProject(s->m.folder, &err);
    s->H->svc->setAccess(uuid, s->C->deviceId(), Role::Editor);
    s->replica = s->C->svc->joinProject(s->H->deviceId(), uuid, "Much", "127.0.0.1", s->H->svc->port(), &err);
    check(isReady(*s->C, uuid) && s->far.open(*s->C->svc, s->replica), QStringLiteral("the second one has a copy"), s->far.error);
    QObject::connect(s->far.client.get(), &ServiceClient::eventApplied, s->far.client.get(), [] {}); // (the window listens)
    s->far.client->follow();
    Project *p = s->far.project.get();
    auto hostIndex = [&] { return readAll(Project::resolveProjectFile(s->m.folder)); };
    {
        BinderItem *f = p->model()->createItem(p->draft(), -1, ItemType::Folder, "A small folder");
        const QString id = f->id;
        const QString in = p->model()->createItem(f, -1, ItemType::Text, "One in it")->id;
        p->docs()->text(in)->setPlainText("Its text.");
        p->save(&err);
        check(waitFor([&] { return hostIndex().contains(in.toUtf8()); }), QStringLiteral("a folder with a document goes to the host"));
        int refused = 0;
        const auto c = QObject::connect(s->far.client.get(), &ServiceClient::notRemoved, s->far.client.get(), [&] { ++refused; });
        p->model()->deletePermanently(p->item(id));
        p->save(&err);
        check(waitFor([&] { return !hostIndex().contains(id.toUtf8()) && !QFileInfo::exists(s->m.folder + "/content/" + in + "/text.md"); }) && refused == 0,
              QStringLiteral("... and deleted for good it goes there, too, with the text"), QStringLiteral("refused %1").arg(refused));
        QObject::disconnect(c);
    }
    const int many = 2500;
    // an import: a folder with folders with documents, all of it in one save
    QElapsedTimer t;
    t.start();
    BinderItem *top = p->model()->createItem(p->draft(), -1, ItemType::Folder, "The import");
    const QString topId = top->id;
    QStringList ids;
    BinderItem *part = nullptr;
    for (int i = 0; i < many; ++i) {
        if (i % 50 == 0)
            part = p->model()->createItem(top, -1, ItemType::Folder, QStringLiteral("Part %1").arg(i / 50 + 1));
        BinderItem *d = p->model()->createItem(part, -1, ItemType::Text, QStringLiteral("Imported %1, a title that is as long as titles are").arg(i));
        d->synopsis = QStringLiteral("What happens in number %1. ").arg(i).repeated(6);
        ids << d->id;
        if (i % 5 == 0)
            p->docs()->text(d->id)->setPlainText(QStringLiteral("Text %1.").arg(i));
    }
    p->save(&err);
    const bool there = waitFor([&] { return s->far.client->flush(10) && hostIndex().contains(ids.last().toUtf8()); }, 120000);
    int texts = 0;
    for (int i = 0; i < many; i += 5)
        texts += readAll(s->m.folder + "/content/" + ids.at(i) + "/text.md").contains(QStringLiteral("Text %1.").arg(i).toUtf8()) ? 1 : 0;
    check(there && texts == many / 5 && s->C->svc->drafts(uuid).isEmpty(), QStringLiteral("%1 documents that come with one save reach the host, no draft is made").arg(many),
          QStringLiteral("%1 of %2 texts, %3 drafts").arg(texts).arg(many / 5).arg(s->C->svc->drafts(uuid).size()));
    std::printf("      (%lld ms)\n", (long long)t.restart());
    const int copies = s->C->svc->clientSession(uuid)->fullSyncCount();
    // the other device writes in one of them, and the whole folder is deleted for good
    Win other;
    check(other.open(*s->H->svc, s->m.folder), QStringLiteral("the host has a window, too"), other.error);
    other.client->follow();
    const QString kept = ids.at(777);
    check(other.lock(kept), QStringLiteral("... and writes in one of the documents"));
    QStringList back;
    QObject::connect(s->far.client.get(), &ServiceClient::notRemoved, s->far.client.get(), [&](const QStringList &items) { back << takeBack(p, s->far.client.get(), items); });
    p->model()->deletePermanently(p->item(topId));
    check(p->item(kept) == nullptr && p->save(&err), QStringLiteral("the folder with all of them is deleted for good"), err);
    const bool came = waitFor([&] { return s->far.client->flush(10) && p->item(kept); }, 30000);
    auto left = [&](const QByteArray &index) {
        int n = 0;
        for (const QString &id : std::as_const(ids))
            n += index.contains(id.toUtf8()) ? 1 : 0;
        return n;
    };
    check(came, QStringLiteral("the document in use comes back"), QStringLiteral("back: %1; %2 left on the host, %3 here, the folder %4 and %5").arg(back.join(" | "))
              .arg(left(hostIndex())).arg(left(p->indexBytes())).arg(hostIndex().contains(topId.toUtf8())).arg(p->item(topId) != nullptr));
    waitFor([] { return false; }, 1500);
    const QByteArray now = hostIndex();
    // (what goes in one request stays with it: at most the two hundred around it, and as many right below the folder)
    check(now.contains(kept.toUtf8()) && !now.contains(ids.last().toUtf8()) && left(now) <= 400 && left(now) == left(p->indexBytes()),
          QStringLiteral("... and the others are gone, for the host too"), QStringLiteral("%1 on the host, %2 here").arg(left(now)).arg(left(p->indexBytes())));
    std::printf("      (%lld ms)\n", (long long)t.restart());
    check(other.setText(kept, "Written while the folder was deleted.") && waitFor([&] { return readAll(s->replica + "/content/" + kept + "/text.md").contains("while the folder"); }, 10000),
          QStringLiteral("... and what is written in it reaches this device"));
    check(s->C->svc->drafts(uuid).isEmpty() && s->H->svc->drafts(uuid).isEmpty(), QStringLiteral("no draft was made"));
    other.project.reset();
    other.client.reset();
    // the Trash with many items is emptied
    BinderItem *tr = p->trash();
    QStringList trashed;
    for (int i = 0; i < many; ++i)
        trashed << p->model()->createItem(tr, -1, ItemType::Text, QStringLiteral("Old %1").arg(i))->id;
    p->save(&err);
    check(waitFor([&] { return s->far.client->flush(10) && hostIndex().contains(trashed.last().toUtf8()); }, 120000), QStringLiteral("%1 items lie in the Trash").arg(many));
    t.restart();
    p->model()->emptyTrash();
    p->save(&err);
    check(waitFor([&] { return s->far.client->flush(10) && !hostIndex().contains(trashed.first().toUtf8()) && !hostIndex().contains(trashed.last().toUtf8()); }, 120000),
          QStringLiteral("the Trash is emptied for the host, too"));
    check(left(hostIndex()) == left(p->indexBytes()) && s->C->svc->clientSession(uuid)->fullSyncCount() == copies,
          QStringLiteral("... and the copy was never made again for all of that"), QStringLiteral("%1, %2 before").arg(s->C->svc->clientSession(uuid)->fullSyncCount()).arg(copies));
    std::printf("      (%lld ms)\n", (long long)t.restart());
    check(s->C->svc->drafts(uuid).isEmpty(), QStringLiteral("no draft was made"));
}

// ---------------------------------------------------------------- the end of the program, the end of the sharing

// A change of the host's own window in a document that another device writes in waits for a minute at most. When Live Sync is switched off or
// the sharing ends in that minute, it has to be in the project by then: nothing looks for it afterwards.
// A window with a service that this test plays itself: what a window makes of what it is told, step by step.
struct PlayedService {
    struct Asked {
        QString id, opId;
        QJsonArray ops, files;
        bool has(const char *kind, const QString &item) const
        {
            return std::any_of(ops.begin(), ops.end(), [&](const QJsonValue &v) {
                return v.toObject().value("k").toString() == QLatin1String(kind) && v.toObject().value("id").toString() == item;
            });
        }
    };
    QString folder;
    QList<Asked> asked;
    QHash<QByteArray, QByteArray> bytes; // by transfer
    net::MemLink *link;
    int events = 0;
    PlayedService(net::MemLink *l, const QString &f, const QStringList &mine) : folder(f), link(l)
    {
        QObject::connect(l, &net::Link::frameReceived, l, [this, mine](const net::Frame &frame) {
            QByteArray transfer, part;
            quint64 offset = 0;
            if (frame.kind == net::Frame::Data && frame.dataParts(&transfer, &offset, &part)) {
                bytes[transfer] += part;
                return;
            }
            const QJsonObject m = frame.object();
            if (local::typeOf(m) == QLatin1String(local::ATTACH)) {
                tell(local::ATTACHED, {{"re", m.value("id")}, {"ok", true}, {"title", "Played"}, {"ready", true}, {"state", 4}, {"mine", QJsonArray::fromStringList(mine)}});
            } else if (local::typeOf(m) == QLatin1String(local::SUBMIT)) {
                Asked a{m.value("id").toString(), QStringLiteral("op-%1").arg(asked.size() + 1), {}, {}};
                for (const QJsonValue &u : m.value("units").toArray()) {
                    for (const QJsonValue &op : u.toObject().value("ops").toArray())
                        a.ops.append(op);
                    for (const QJsonValue &file : u.toObject().value("files").toArray())
                        a.files.append(file);
                }
                asked << a;
                tell(local::SUBMITTED, {{"re", a.id}, {"ok", true}, {"opId", a.opId}});
            }
        });
    }
    void tell(const char *type, QJsonObject m)
    {
        m.insert("uuid", "played");
        link->send(net::Frame::json(local::msg(type, m)));
    }
    void result(const QString &opId, const char *kind) { tell(local::RESULT, {{"opId", opId}, {"kind", kind}}); }
    void event(const QString &opId, const QJsonArray &ops, const QStringList &paths = {}, const QStringList &with = {})
    {
        tell(local::EVENT, {{"seq", double(++events)}, {"n", double(events)}, {"opId", opId}, {"own", false}, {"ops", ops}, {"paths", QJsonArray::fromStringList(paths)},
                            {"with", QJsonArray::fromStringList(with)}});
    }
    // the files of a request as the service puts them into the folder
    QStringList place(const Asked &a)
    {
        QStringList paths;
        for (const QJsonValue &v : a.files)
            if (const QJsonObject f = v.toObject(); f.value("kind").toString() == QLatin1String("put")) {
                paths << f.value("path").toString();
                QFile file(folder + "/" + paths.last());
                QDir().mkpath(QFileInfo(file).path());
                if (file.open(QIODevice::WriteOnly))
                    file.write(bytes.value(local::transferOfHash(f.value("hash").toString())));
            }
        return paths;
    }
};

static void testPlayed(const QString &tmp)
{
    std::printf("== what a window counts as its own while a change waits, and when the copy is made again\n");
    const Made m = makeProject(tmp + "/Played", "Played");
    const net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
    PlayedService service(pr.a, m.folder, {"doc:" + m.ch1});
    ServiceClient client(pr.b);
    QString err;
    auto p = client.attach(m.folder, false).ok ? Project::open(m.folder, &err, client.follower()) : nullptr;
    check(bool(p), QStringLiteral("a window has a project open"), err);
    if (!p)
        return;
    QObject::connect(&client, &ServiceClient::eventApplied, &client,
                     [&](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths) { takeIn(p.get(), &client, own, ops, paths); });
    client.follow();
    const auto quiet = [] { waitFor([] { return false; }, 400); };
    // the newest request with this operation
    const auto asks = [&](const char *kind, const QString &id) {
        PlayedService::Asked a;
        waitFor([&] {
            for (const PlayedService::Asked &x : std::as_const(service.asked))
                if (x.has(kind, id))
                    a = x;
            return !a.opId.isEmpty();
        }, 3000);
        return a;
    };
    const auto opsSince = [&](const PlayedService::Asked &a) {
        QJsonArray ops;
        bool since = false;
        for (const PlayedService::Asked &x : std::as_const(service.asked)) {
            for (const QJsonValue &op : since ? x.ops : QJsonArray())
                ops.append(op);
            since = since || x.opId == a.opId;
        }
        return QString::fromUtf8(QJsonDocument(ops).toJson(QJsonDocument::Compact));
    };

    // ---- a change is set aside, and the item that it made is deleted
    const QString item = p->model()->createItem(p->trash(), -1, ItemType::Text, QStringLiteral("Soon gone"))->id;
    p->save(&err);
    const PlayedService::Asked created = asks("item.create", item);
    check(!created.opId.isEmpty(), QStringLiteral("a new item goes to the service"));
    service.result(created.opId, "aside");
    quiet();
    p->model()->emptyTrash();
    p->save(&err);
    const PlayedService::Asked deleted = asks("item.delete", item);
    check(!deleted.opId.isEmpty(), QStringLiteral("deleted while its creation waits for another device's change, its deletion goes there, too"));
    service.event("op-of-the-service", created.ops);
    service.result(created.opId, "settled");
    quiet();
    check(!p->item(item), QStringLiteral("... and it does not come back when the creation is in the project"));
    service.result(deleted.opId, "committed");
    service.event(deleted.opId, deleted.ops);
    quiet();
    p->save(&err);
    quiet();
    check(!p->item(item) && opsSince(deleted) == QLatin1String("[]"), QStringLiteral("... nor with the next save"), opsSince(deleted));

    // ---- the copy was made again with a change of this window in it, which has gone on since
    p->item(m.ch1)->title = QStringLiteral("First name");
    p->markIndexDirty();
    p->docs()->text(m.ch1)->setPlainText(QStringLiteral("The first words."));
    p->save(&err);
    const PlayedService::Asked first = asks("item.fields", m.ch1);
    check(!first.opId.isEmpty(), QStringLiteral("a title and a text go to the service"));
    service.result(first.opId, "committed");
    quiet();
    p->item(m.ch1)->title = QStringLiteral("Second name");
    p->markIndexDirty();
    p->docs()->text(m.ch1)->setPlainText(QStringLiteral("The first words. And more."));
    p->save(&err);
    quiet();
    const PlayedService::Asked second = asks("item.fields", m.ch1);
    check(second.opId != first.opId, QStringLiteral("... and the next ones"));
    const QStringList paths = service.place(first);
    check(readAll(m.folder + "/content/" + m.ch1 + "/text.md").contains("The first words.") && !paths.isEmpty(), QStringLiteral("(the first ones are in the copy)"), paths.join(' '));
    service.event(QString(), first.ops, paths, {first.opId});
    quiet();
    check(p->item(m.ch1)->title == QLatin1String("Second name") && p->docs()->text(m.ch1)->toPlainText().contains(QLatin1String("And more.")),
          QStringLiteral("the copy with the first ones does not put the window back to them"), p->item(m.ch1)->title + " / " + p->docs()->text(m.ch1)->toPlainText());
    service.result(second.opId, "committed");
    service.place(second);
    service.event(second.opId, second.ops, paths);
    quiet();
    p->markIndexDirty();
    p->save(&err);
    quiet();
    check(opsSince(second) == QLatin1String("[]"), QStringLiteral("... and afterwards nothing is sent again"), opsSince(second));
    p.reset();
}

// 0.111.0 (S-F02): the document was handed over to another device while this one still had a change to it on its way; it is asked for again at
// once (the writer types on). The answer is "no", now: an answer that waits for the change comes seconds later, when the other device, which
// writes nothing yet, has given the document up, and the document jumps back.
static void testAskedAfterHandOver(const QString &tmp)
{
    std::printf("== asked for again after it was handed over\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = std::make_unique<Shared>();
    s->H = makeDev(tmp, "TakenH");
    s->C = makeDev(tmp, "TakenC");
    check(pair(*s->H, *s->C), QStringLiteral("two devices pair"));
    s->m = makeProject(tmp + "/Taken", "Taken");
    QString err;
    const QString uuid = s->H->svc->shareProject(s->m.folder, &err);
    s->H->svc->setAccess(uuid, s->C->deviceId(), Role::Editor);
    s->replica = s->C->svc->joinProject(s->H->deviceId(), uuid, "Taken", "127.0.0.1", s->H->svc->port(), &err);
    Win desk;
    check(isReady(*s->C, uuid) && s->far.open(*s->C->svc, s->replica) && desk.open(*s->H->svc, s->m.folder), QStringLiteral("both have a window"), s->far.error + desk.error);
    s->far.client->follow();
    desk.client->follow();
    const QString doc = s->m.ch1, res = "doc:" + doc;
    check(desk.lock(doc) && desk.setText(doc, "Written on the first device."), QStringLiteral("the first one writes"));
    waitFor([&] { return desk.client->flush(10); });
    // the first one's writer goes on: the text is saved and the document asked for, as the program does it when the lock is gone
    int denied = 0, granted = 0;
    qint64 after = -1;
    QElapsedTimer t;
    QObject::connect(desk.client.get(), &ServiceClient::lockRevoked, desk.client.get(), [&](const QString &r) {
        if (r != res)
            return;
        t.start();
        QTimer::singleShot(0, desk.client.get(), [&] {
            desk.setText(doc, "Written on the first device. And some words more.");
            QTimer::singleShot(50, desk.client.get(), [&] { desk.client->lock({res}); });
        });
    });
    QObject::connect(desk.client.get(), &ServiceClient::lockDenied, desk.client.get(), [&](const QString &r) {
        denied += r == res ? 1 : 0;
        after = after < 0 && r == res ? t.elapsed() : after;
    });
    QObject::connect(desk.client.get(), &ServiceClient::lockGranted, desk.client.get(), [&](const QString &r) { granted += r == res ? 1 : 0; });
    QObject::connect(desk.client.get(), &ServiceClient::editAsked, desk.client.get(), [&](const QString &r) { desk.client->answerEdit(r, true); });
    s->far.client->askToEdit(res);
    check(waitFor([&] { return s->far.client->holds(res) && t.isValid(); }, 10000), QStringLiteral("the second one asks and gets the document"));
    check(waitFor([&] { return denied + granted > 0; }, 3000) && denied == 1 && granted == 0, QStringLiteral("the first one asks again and is refused at once"),
          QStringLiteral("refused %1, given %2, after %3 ms").arg(denied).arg(granted).arg(after));
    waitFor([] { return false; }, 1500);
    s->far.client->unlock({res});
    waitFor([] { return false; }, 2500);
    check(!desk.client->holds(res) && granted == 0, QStringLiteral("... and does not get it later by itself, when the second one gives it up"));
}

// 0.111.0 (S-F16): a document that a window asks for just as the connection goes, or comes back. The answer comes in any case, and soon:
// what the writer types waits for it, and is let go after 12 s without one.
static void testAskedOnTheWay(const QString &tmp)
{
    std::printf("== asked for on the way\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto s = std::make_unique<Shared>();
    s->H = makeDev(tmp, "WayH");
    s->C = makeDev(tmp, "WayC");
    check(pair(*s->H, *s->C), QStringLiteral("two devices pair"));
    s->m = makeProject(tmp + "/Way", "Way");
    QString err;
    const QString uuid = s->H->svc->shareProject(s->m.folder, &err);
    s->H->svc->setAccess(uuid, s->C->deviceId(), Role::Editor);
    s->replica = s->C->svc->joinProject(s->H->deviceId(), uuid, "Way", "127.0.0.1", s->H->svc->port(), &err);
    check(isReady(*s->C, uuid) && s->far.open(*s->C->svc, s->replica), QStringLiteral("the second one has a copy"), s->far.error);
    s->far.client->follow();
    Project *p = s->far.project.get();
    QStringList docs, many;
    for (int i = 0; i < 3; ++i)
        docs << p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Way %1").arg(i))->id;
    for (int i = 0; i < 2000; ++i)
        many << p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Home %1").arg(i))->id;
    p->save(&err);
    check(waitFor([&] { return s->far.client->flush(10) && readAll(Project::resolveProjectFile(s->m.folder)).contains(many.last().toUtf8()); }, 30000),
          QStringLiteral("... and makes documents"));

    auto session = [&] { return s->C->svc->clientSession(uuid); };
    auto away = [&] { return session() && session()->isLoopback(); };
    auto ask = [&](const QString &doc) { s->far.client->lock({"doc:" + doc}); };
    auto has = [&](const QString &doc) { return s->far.client->holds("doc:" + doc); };
    // away: the first one is asked for as the link breaks, the others while the device looks for the host
    const quint16 port = s->H->svc->port();
    s->H->svc.reset();
    check(waitFor([&] { return session() && session()->state() != ClientSession::State::Ready; }), QStringLiteral("the host is gone"));
    ask(docs.at(0));
    waitFor([] { return false; }, 1200);
    check(!away(), QStringLiteral("... and the device does not work by itself yet"));
    ask(docs.at(1));
    ask(docs.at(2));
    s->far.client->unlock({"doc:" + docs.at(2)});
    check(waitFor([&] { return has(docs.at(0)) && has(docs.at(1)); }, 9000) && away(), QStringLiteral("what was asked for before that is given as soon as it does"),
          QStringLiteral("%1 %2 away %3").arg(has(docs.at(0))).arg(has(docs.at(1))).arg(away()));
    waitFor([] { return false; }, 300);
    check(!has(docs.at(2)), QStringLiteral("... but not what was given back meanwhile"));
    check(s->far.setText(docs.at(0), "Written on the way."), QStringLiteral("... and the text is written"));
    // home again: one is asked for in every turn until the device follows the host again
    s->H->cfg.port = port;
    check(s->H->start(), QStringLiteral("the host is there again"));
    QSet<QString> answered;
    QObject::connect(s->far.client.get(), &ServiceClient::lockGranted, s->far.client.get(), [&](const QString &r) { answered.insert(r.mid(4)); });
    QObject::connect(s->far.client.get(), &ServiceClient::lockDenied, s->far.client.get(), [&](const QString &r) { answered.insert(r.mid(4)); });
    QStringList asked;
    QElapsedTimer t;
    t.start();
    while (away() && t.elapsed() < 30000 && asked.size() < many.size()) {
        asked << many.at(asked.size());
        ask(asked.last());
        waitFor([&] { return !away(); }, 7);
    }
    auto open = [&] {
        QStringList l;
        for (const QString &id : std::as_const(asked))
            if (!answered.contains(id))
                l << QString::number(asked.indexOf(id));
        return l;
    };
    check(!away() && asked.size() < many.size() && waitFor([&] { return open().isEmpty(); }, 9000), QStringLiteral("a document asked for as it comes home gets its answer, too"),
          QStringLiteral("away %1, %2 asked for in %3 ms, without an answer: %4").arg(away()).arg(asked.size()).arg(t.elapsed()).arg(open().join(QLatin1Char(' '))));
    check(waitFor([&] { return readAll(s->m.folder + "/content/" + docs.at(0) + "/text.md").contains("Written on the way."); }, 20000),
          QStringLiteral("... and what was written on the way is at home"));
}

static void testWaitingAtTheEnd(const QString &tmp)
{
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    for (const bool sharing : {false, true}) {
        std::printf("== a change waits for another device's document, and %s\n", sharing ? "the sharing ends" : "Live Sync is switched off");
        const QString n = sharing ? QStringLiteral("WaitB") : QStringLiteral("WaitA");
        auto H = makeDev(tmp, n + "H"), C = makeDev(tmp, n + "C");
        check(pair(*H, *C), QStringLiteral("two devices pair"));
        const Made m = makeProject(tmp + "/" + n, n);
        QString err;
        const QString uuid = H->svc->shareProject(m.folder, &err);
        H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
        const QString replica = C->svc->joinProject(H->deviceId(), uuid, n, "127.0.0.1", H->svc->port(), &err);
        check(waitFor([&] { return isReady(*C, uuid); }, 25000), QStringLiteral("... and share a project"), err);
        Win here, there;
        check(here.open(*H->svc, m.folder) && there.open(*C->svc, replica), QStringLiteral("each has it open in a window"), here.error + there.error);
        here.client->follow();
        there.client->follow();
        const QString file = m.folder + "/content/" + m.ch1 + "/text.md";
        check(there.lock(m.ch1) && there.setText(m.ch1, "Written on the laptop.") && waitFor([&] { return readAll(file).contains("Written on the laptop."); }),
              QStringLiteral("the other device writes in chapter one, and holds it"));
        here.setText(m.ch1, "Written on the desk at the same time.");
        const auto aside = [&] {
            const ClientSession *c = H->svc->clientSession(uuid);
            const QList<OutboxEntry> l = c ? c->outbox().pending() : QList<OutboxEntry>();
            return std::any_of(l.begin(), l.end(), [](const OutboxEntry &e) { return e.aside; });
        };
        check(waitFor(aside), QStringLiteral("a change of the host's own window in it waits"), readAll(file));
        waitFor([] { return false; }, 1500);
        check(aside() && QDir(m.folder + "/conflicts").entryList(QDir::Files).isEmpty(), QStringLiteral("... and is no question as long as the other one writes"));
        QElapsedTimer t;
        t.start();
        if (sharing)
            H->svc->stopSharing(uuid, &err);
        else
            H->svc->stop();
        check(t.elapsed() < 1400, QStringLiteral("the end takes no longer than it has to"), QString::number(t.elapsed()));
        bool kept = false;
        for (const QString &f : QDir(m.folder + "/conflicts").entryList(QDir::Files))
            kept = kept || readAll(m.folder + "/conflicts/" + f).contains("Written on the desk at the same time.");
        check(kept && readAll(file).contains("Written on the laptop."), QStringLiteral("both versions are in the project now, as a question"),
              QDir(m.folder + "/conflicts").entryList(QDir::Files).join(','));
        for (Win *w : {&here, &there}) {
            w->project.reset();
            w->client.reset();
        }
    }
}

static void testEnds(const QString &tmp)
{
    std::printf("== the program is ended while something is on its way\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        return;
    }
    auto inFolder = [](const QString &dir, const QByteArray &text) {
        QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            if (readAll(it.next()).contains(text))
                return true;
        return false;
    };
    {
        auto s = share(tmp, "Term");
        check(bool(s), QStringLiteral("two devices share a project, and the program's window has it open"));
        if (!s)
            return;
        MainWindow &w = *s->w;
        ServiceClient *c = w.findChild<LiveSyncGlue *>()->client();
        c->lock({"doc:" + s->m.ch1});
        check(waitFor([&] { return c->holds("doc:" + s->m.ch1); }), QStringLiteral("the window may write in chapter one"));
        w.project()->docs()->text(s->m.ch1)->setPlainText("Typed right before the log out.");
        w.saveForTermination();
        check(inFolder(s->replica, "Typed right before the log out."), QStringLiteral("the text is on the disk when the program goes"));
        const QString outbox = s->replica + "/livesync-local/outbox", emergency = dataDir() + "/Emergency";
        waitFor([&] { return !c->busy(); });
        QDir().rename(outbox, outbox + "-away");
        QFile block(outbox);
        block.open(QIODevice::WriteOnly);
        block.close();
        w.project()->docs()->text(s->m.ch1)->setPlainText("Typed before the log out, on a full drive.");
        w.saveForTermination();
        check(inFolder(emergency, "Typed before the log out, on a full drive."), QStringLiteral("... and in the emergency folder when the service cannot keep it"));
        QFile::remove(outbox);
        QDir().rename(outbox + "-away", outbox);
        check(waitFor([&] { return readAll(s->m.folder + "/content/" + s->m.ch1 + "/text.md").contains("on a full drive."); }, 20000), QStringLiteral("(with room again it goes to the host)"));
    }
    std::printf("== the sharing ends on a full drive\n");
    auto s = share(tmp, "Endf");
    check(bool(s), QStringLiteral("two devices share a project, and the program's window has it open"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    ServiceClient *c = w.findChild<LiveSyncGlue *>()->client();
    c->lock({"doc:" + s->m.ch1});
    check(waitFor([&] { return c->holds("doc:" + s->m.ch1); }), QStringLiteral("the window may write in chapter one"));
    QString err;
    const QString folder = s->replica + "/content/" + s->m.ch1;
    QDir().rename(folder, folder + "-away");
    QFile block(folder);
    block.open(QIODevice::WriteOnly);
    block.close();
    check(QFileInfo(folder).isFile(), QStringLiteral("(its folder is taken away)"));
    w.project()->docs()->text(s->m.ch1)->setPlainText("Typed right before the sharing ended.");
    w.project()->save(&err);
    const QPointer<Project> was = w.project();
    s->C->svc->stopSharing(s->uuid, &err); // (before the service heard of the text)
    check(waitFor([&] { return w.statusNote().contains("not saved"); }), QStringLiteral("a note says that the last changes are not saved"), w.statusNote());
    waitFor([] { return false; }, 500);
    check(was && w.project() == was && was->needsEmergencyCopy(), QStringLiteral("... and the window stays open with them"));
    int asked = 0;
    bool second = true;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || box->objectName() != "closeUnsavedQuestion")
            return;
        if (++asked == 1)
            second = w.closeProject(); // (as the service's word for it could do while the question is open)
        box->reject();
    });
    answer.start(100);
    check(!w.closeProject() && asked == 1 && !second && w.project() == was, QStringLiteral("closing it asks once, and a second closing meanwhile does nothing"),
          QStringLiteral("asked %1, second %2").arg(asked).arg(second));
    answer.stop();
    QFile::remove(folder);
    QDir().rename(folder + "-away", folder);
    check(waitFor([&] { return readAll(folder + "/text.md").contains("Typed right before the sharing ended."); }, 12000), QStringLiteral("with room again the text goes into the folder by itself"));
    check(waitFor([&] { return w.project() && w.project() != was && !w.project()->isFollower(); }, 12000)
              && w.project()->docs()->text(s->m.ch1)->toPlainText() == "Typed right before the sharing ended.", QStringLiteral("... and the project opens as one of this device's own"));
}

// ---------------------------------------------------------------- main

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_TEST_KEYSTORE", ("file:" + home.path() + "/keys.json").toUtf8());
    qputenv("QB_NO_WELCOME", "1");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QApplication app(argc, argv);
    const QString shots = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath();
    QDir().mkpath(shots);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    const QString only = qEnvironmentVariable("QB_V1101L_PART");
    auto want = [&](const char *n) { return only.isEmpty() || only == QLatin1String(n); };
    if (want("parts"))
        testParts(tmp);
    if (want("early"))
        testEarlyWindow(tmp);
    if (want("window"))
        testWindow(tmp, shots);
    if (want("drafts"))
        testDraftsWindow(tmp, shots);
    if (want("drive"))
        testFullDrive(tmp, shots);
    if (want("setback"))
        testSetBack(tmp, false);
    if (want("setback2"))
        testSetBack(tmp, true);
    if (want("again"))
        testJoinAgain(tmp);
    if (want("newday"))
        testNewDay(tmp);
    if (want("missed"))
        testMissed(tmp);
    if (want("much"))
        testMuchAtOnce(tmp);
    if (want("played"))
        testPlayed(tmp);
    if (want("handed"))
        testAskedAfterHandOver(tmp);
    if (want("way"))
        testAskedOnTheWay(tmp);
    if (want("ends"))
        testEnds(tmp);
    if (want("waiting"))
        testWaitingAtTheEnd(tmp);
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures); // (the runner reads a line that starts with "<n> failure(s)")
    return failures;
}
