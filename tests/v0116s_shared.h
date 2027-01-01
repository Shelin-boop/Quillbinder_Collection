// (a part of v0116s_tests.cpp: a shared project that is a book of a series. The two devices are those of v0114f_tests.cpp)
#include "core/collab/ClientSession.h"
#include "core/collab/Questions.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"

#include <QHostAddress>

namespace sharing {
using namespace qb::collab;
static bool waitFor(const std::function<bool()> &f, int ms = 10000) { return until(f, ms); }

static void settle(int ms = 150) { waitFor([] { return false; }, ms); }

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


static bool askedNothing(const QString &folder) { return questionsIn(folder).isEmpty(); }

static QString idOf(Project *p, const QString &name)
{
    for (const Object *o : p->objects()->objects())
        if (o->name == name)
            return o->id;
    return QString();
}
static QString valueOf(Project *p, const QString &name, const QString &field)
{
    const Object *o = p->objects()->object(idOf(p, name));
    return o ? o->text(field) : QS("<no %1>").arg(name);
}
static void setValue(Project *p, const QString &name, const QString &field, const QVariant &v)
{
    if (const Object *o = p->objects()->object(idOf(p, name))) {
        Object n = *o;
        n.values.insert(field, v);
        p->objects()->update(n);
        QString err;
        p->save(&err);
    } else {
        check(false, QS("(%1 is there)").arg(name));
    }
}

static void run(const QString &W)
{
    std::printf("== a book of a series that two devices share\n");
    auto H = makeDev(W, QS("Desk")), C = makeDev(W, QS("Tablet"));
    check(pair(*H, *C), QS("(two devices)"));
    const QString index = make(W + QS("/one"), QS("The Drowned Bell")), folderH = QFileInfo(index).absolutePath();
    {
        Book a(index);
        a.st()->create(kLocs, QString(), QS("Ash Harbor"));
        a.st()->create(kChars, QString(), QS("Mara Venn"));
        a.set(QS("Mara Venn"), QS("hair"), QS("black"));
    }
    QString err;
    const QString uuid = H->svc->shareProject(folderH, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    const QString folderC = C->svc->joinProject(H->deviceId(), uuid, QS("The Drowned Bell"), QS("127.0.0.1"), H->svc->port(), &err);
    const auto session = [&] { return C->svc->clientSession(uuid); };
    const auto ready = [&] { return waitFor([&] { const ClientSession *c = session(); return c && !c->isLoopback() && c->state() == ClientSession::State::Ready; }, 30000); };
    check(ready(), QS("(the second device has the project)"), err);
    Win h, g;
    check(h.open(*H, folderH) && g.open(*C, folderC), QS("(both have it open)"), h.error + g.error);
    if (!h.p || !g.p)
        return;
    World *wh = h.p->objects()->world(), *wg = g.p->objects()->world();
    QStringList ids;
    for (const Object *o : h.p->objects()->objects())
        ids << o->id;
    wh->start(QS("The Salt Roads"), QS("The Drowned Bell"), 1, ids);
    h.p->save(&err);
    check(waitFor([&] { return wg->active() && wg->sharedCount() == 2; }) && wg->book() == wh->book(), QS("Begun on one device, the series is there on the other, as the same book"), QS("%1 %2").arg(int(wg->state())).arg(wg->sharedCount()));
    setValue(g.p.get(), QS("Mara Venn"), QS("eyes"), QS("gray"));
    check(waitFor([&] { return valueOf(h.p.get(), QS("Mara Venn"), QS("eyes")) == QS("gray"); }), QS("A change on the second device comes to the first"));
    settle(300);
    wh->setStateText(idOf(h.p.get(), QS("Mara Venn")), QS("Still whole."));
    h.p->save(&err);
    check(waitFor([&] { return wg->stateText(idOf(g.p.get(), QS("Mara Venn")), wg->book()) == QS("Still whole."); }), QS("... and what this book adds goes to the second"));
    check(wh->withTwoVersions().isEmpty() && wg->withTwoVersions().isEmpty() && askedNothing(folderH), QS("No question came of it"));

    // the second book lies on the first device only
    Book b(make(W + QS("/two"), QS("Ash and Lantern")));
    const series::Peer peer = series::readBook(folderH);
    b.w()->join(peer, QS("Ash and Lantern"), 2, {}, {}, b.w()->planJoin(peer).fresh);
    b.set(QS("Mara Venn"), QS("build"), QS("slight"));
    b.st()->create(kChars, QString(), QS("Ilse Korr"));
    b.save();
    b.x->begin(0);
    b.settle();
    series::Exchange xh(h.p.get());
    xh.begin(0);
    check(waitFor([&] { return valueOf(h.p.get(), QS("Mara Venn"), QS("build")) == QS("slight"); }), QS("The first device takes over what the second book says"));
    h.p->save(&err);
    check(waitFor([&] { return valueOf(g.p.get(), QS("Mara Venn"), QS("build")) == QS("slight") && !idOf(g.p.get(), QS("Ilse Korr")).isEmpty() && wg->books().size() == 2; }),
          QS("... and with it the second device has it, which has only one of the books"), valueOf(g.p.get(), QS("Mara Venn"), QS("build")));
    settle(300);
    check(wg->isShared(idOf(g.p.get(), QS("Ilse Korr"))) && wg->sheetOf(idOf(g.p.get(), QS("Ilse Korr"))) == wh->sheetOf(idOf(h.p.get(), QS("Ilse Korr"))), QS("... the new character as the same sheet"));
    setValue(g.p.get(), QS("Ilse Korr"), QS("role"), QS("Antagonist"));
    check(waitFor([&] { return valueOf(h.p.get(), QS("Ilse Korr"), QS("role")) == QS("Antagonist"); }), QS("(a change on the second device)"));
    settle(300);
    b.compare();
    check(b.text(QS("Ilse Korr"), QS("role")) == QS("Antagonist") && b.w()->withTwoVersions().isEmpty(), QS("What the second device writes comes into the second book through the first device"));

    std::printf("== the same character changed while the devices cannot reach each other\n");
    h.close();
    g.close();
    C->stop();
    H->stop();
    { // (each program without Live Sync, and without comparing the books: both devices are this one computer here)
        QString err;
        const std::unique_ptr<Project> oh = Project::open(index, &err), oc = Project::open(folderC + QLatin1Char('/') + QFileInfo(index).fileName(), &err);
        check(oh && oc, QS("(both open without Live Sync)"), err);
        if (!oh || !oc)
            return;
        setValue(oh.get(), QS("Mara Venn"), QS("hair"), QS("white"));
        setValue(oc.get(), QS("Mara Venn"), QS("hair"), QS("red"));
        setValue(oc.get(), QS("Mara Venn"), QS("age"), QS("31"));
    }
    H->start();
    C->start();
    check(ready(), QS("(together again)"));
    Win h2, g2;
    check(h2.open(*H, folderH) && g2.open(*C, folderC), QS("(both open)"), h2.error + g2.error);
    if (!h2.p || !g2.p)
        return;
    World *w2h = h2.p->objects()->world(), *w2g = g2.p->objects()->world();
    check(waitFor([&] { return w2h->withTwoVersions().size() == 1 && w2g->withTwoVersions().size() == 1 && valueOf(h2.p.get(), QS("Mara Venn"), QS("age")) == QS("31"); }, 15000), QS("Both versions are there on both devices, and the field that only one changed has its value"),
          QS("%1 %2 %3, questions: %4").arg(w2h->withTwoVersions().size()).arg(w2g->withTwoVersions().size()).arg(valueOf(h2.p.get(), QS("Mara Venn"), QS("age"))).arg(questionsIn(folderH).size()));
    if (qEnvironmentVariableIsSet("QB_V0116S_SHOW"))
        for (const QString &f : {folderH, folderC}) {
            QDirIterator it(f, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString n = it.next();
                if (n.contains(QS("/tooldata/series/")) || n.contains(QS("/livesync/conflicts/")) || n.contains(QS("/objects/")) || n.contains(QS("/settings/conflicts/"))) {
                    QByteArray d;
                    vault::readFile(n, &d);
                    std::printf("---- %s\n%s\n", qPrintable(n.mid(f.size())), d.left(6000).constData());
                }
            }
        }
    QStringList values;
    for (const series::Shown &x : w2g->valuesOf(idOf(g2.p.get(), QS("Mara Venn")), QS("f:hair")))
        values << x.text;
    check(values.contains(QS("white")) && values.contains(QS("red")) && askedNothing(folderH), QS("... and it is one question, beside the field, not a second one of Live Sync"), values.join(QS(", ")) + QS(" / %1").arg(questionsIn(folderH).size()));
    h2.close();
    g2.close();
    C->stop();
    H->stop();
}
} // namespace sharing

static void together(const QString &W) { sharing::run(W); }
