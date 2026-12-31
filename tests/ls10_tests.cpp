// Live Sync, work package 10 (0.99.0): the networking behind the writer's failover rules. Checks: direct links between the members
// of a project (a member that never paired with the host is trusted for those links only; a link of a device that is no member is
// refused; a forged presence message is ignored), device names that reach sessions that exist, the lock table that goes along with
// a planned handover (the same lease, the new epoch), the lock grace after a failover (other requests wait, the returning editor
// first), and real programs (three service processes with their own data folders on localhost): a failover with three devices, a
// partition 2:1 with the old host in the minority, then the reunion (its edits after the split become recovery drafts) and the
// handback, a new host's address that reaches a client that has no discovery, a planned hand-over while an editor holds a lock,
// and crashes at the new steps (a target right after it stored that it hosts; an old host during the reunion, after its drafts
// and after it stored the new epoch; QB_LS_KILL_AT=<step> ends a test build's service process there).
//
//   QB_SAMPLE=0 QB_SUITES=ls10 tools/run-all-tests.sh build/test-results-x11 x11       (or ./qb_ls10_tests /tmp/shots)
//   QB_LS10_PART=<mesh|names|locks|revoke|pairagain|atstart|joinpath|stopshare|failover|partition|handover|crash>[,...] runs those parts. Exit code = number of failed checks.
#include "test_program.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/collab/Authority.h"
#include "core/collab/Clock.h"
#include "core/collab/Drafts.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Manifest.h"
#include "core/collab/Questions.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/StatusModel.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QTextDocument>
#include <QJsonArray>
#include <QDateTime>
#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QNetworkInterface>
#include <QPointer>
#include <QProcess>
#include <QSslCertificate>
#include <QSslKey>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTimer>
#include <QThread>

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;
using qb::collab::net::TlsLink;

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

static bool writeAll(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    return safesave::writeFile(path, data, nullptr);
}

static QString treeHash(const QString &folder)
{
    Manifest m;
    Manifest::scan(folder, QString(), {}, &m);
    return m.stateHash();
}

// the paths whose bytes differ between two folders (replicated files only), for a failing check's detail
static QString treeDiff(const QString &a, const QString &b)
{
    Manifest ma, mb;
    Manifest::scan(a, QString(), {}, &ma);
    Manifest::scan(b, QString(), {}, &mb);
    const ManifestDiff d = compare(ma, mb);
    return QStringLiteral("fetch=[%1] remove=[%2]").arg(d.fetch.join(','), d.remove.join(','));
}

struct Made {
    QString folder, ch1, ch2, ch3;
};

// a project with three chapters, saved and closed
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

// the word count the project file of `folder` holds for an item (-1: no such item)
static int wordsOfItem(const QString &folder, const QString &id)
{
    const QString file = Project::resolveProjectFile(folder);
    QByteArray raw;
    if (file.isEmpty() || !vault::readFile(file, &raw))
        return -1;
    QDomDocument dom;
    if (!dom.setContent(raw))
        return -1;
    const QDomNodeList items = dom.elementsByTagName(QStringLiteral("Item"));
    for (int i = 0; i < items.size(); ++i) {
        const QDomElement e = items.at(i).toElement();
        if (e.attribute(QStringLiteral("id")) == id)
            return e.attribute(QStringLiteral("words"), QStringLiteral("0")).toInt();
    }
    return -1;
}

struct Dev {
    QString name, dir;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    std::unique_ptr<ManualClock> clock; // only when the test moves time itself
    QString deviceId() const { return id->deviceId(); }
};

static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name, bool localSocket = false, bool manualClock = false)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + "/" + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    Service::Config cfg;
    cfg.dir = d->dir;
    cfg.identity = d->id.get();
    cfg.deviceName = name;
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = localSocket;
    if (manualClock) {
        d->clock = std::make_unique<ManualClock>();
        cfg.clock = d->clock.get();
    }
    if (localSocket)
        cfg.localName = "qb-ls10-" + name + "-" + QString::number(QCoreApplication::applicationPid());
    d->svc = std::make_unique<Service>(cfg);
    QString err;
    if (!d->svc->start(&err))
        std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
    return d;
}

static bool pair(Dev &host, Dev &guest, QString *codeA = nullptr, QString *codeB = nullptr)
{
    QString ca, cb;
    bool fh = false, fg = false, okh = false, okg = false;
    QList<QMetaObject::Connection> cons;
    cons << QObject::connect(host.svc.get(), &Service::pairingCodeReady, host.svc.get(), [&](const QString &c, const QString &, bool) { ca = c; });
    cons << QObject::connect(guest.svc.get(), &Service::pairingCodeReady, guest.svc.get(), [&](const QString &c, const QString &, bool) { cb = c; });
    cons << QObject::connect(host.svc.get(), &Service::pairingFinished, host.svc.get(), [&](bool ok, const QString &) { fh = true; okh = ok; });
    cons << QObject::connect(guest.svc.get(), &Service::pairingFinished, guest.svc.get(), [&](bool ok, const QString &) { fg = true; okg = ok; });
    auto done = [&](bool r) {
        for (const QMetaObject::Connection &c : cons)
            QObject::disconnect(c);
        return r;
    };
    QString whyOpen;
    if (!host.svc->openPairing(&whyOpen)) {
        std::printf("      openPairing: %s\n", qPrintable(whyOpen));
        return done(false);
    }
    guest.svc->pairWith("127.0.0.1", host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); })) {
        std::printf("      no codes: '%s' '%s'\n", qPrintable(ca), qPrintable(cb));
        return done(false);
    }
    if (codeA)
        *codeA = ca;
    if (codeB)
        *codeB = cb;
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    if (!(okh && okg))
        std::printf("      finished: %d %d / %d %d\n", fh, okh, fg, okg);
    return done(okh && okg);
}

// a window of a service in this process: a follower project and its client
struct Win {
    std::unique_ptr<ServiceClient> client;
    std::unique_ptr<Project> project;
    QString error;
    QPointer<net::Link> atService; // the service's end of the connection
    void close() const
    {
        if (atService)
            atService->close();
    }
    bool open(Service &svc, const QString &folder)
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        atService = pr.a;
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


namespace {
struct ProcDev {
    QString name, xdg, lsdir, keys, id;
    quint16 port = 0;
    QByteArray spki, cert;
    QString instance;
    std::unique_ptr<QProcess> proc;
};
quint16 freePort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost, 0);
    return s.serverPort();
}
void startProc(ProcDev &d, const QString &app, int idleMs, const QString &peers, const QList<QPair<QString, QString>> &extra = {})
{
    d.proc = std::make_unique<QProcess>();
    d.proc->setProcessChannelMode(QProcess::ForwardedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    qbtest::setDataHome(env, d.xdg);
    env.insert("QB_TEST_KEYSTORE", "file:" + d.keys);
    env.insert("QT_QPA_PLATFORM", "offscreen");
    env.insert("QB_LS_PORT", QString::number(d.port));
    env.insert("QB_LS_NO_DISCOVERY", "1");
    env.insert("QB_LS_IDLE_MS", QString::number(idleMs));
    env.insert("QB_NO_UPDATE_CHECK", "1");
    env.insert("QB_LS_PEERS", peers);
    env.insert("QB_LS_BLOCK", "1");
    if (qEnvironmentVariableIsSet("QB_LS10_TRACE"))
        env.insert("QB_LS_TRACE", "1");
    for (const auto &kv : extra)
        env.insert(kv.first, kv.second);
    d.proc->setProcessEnvironment(env);
    d.proc->start(app, {"--live-sync-service"});
}
} // namespace

// ---------------------------------------------------------------- in-process: three devices on localhost

struct Trio {
    std::unique_ptr<Dev> H, B, C;
    QString uuid, folder, replicaB, replicaC;
    Made m;
};

// H hosts a shared project; B and C joined; B and C never paired with each other, only with H
static bool makeTrio(const QString &tmp, Trio &t)
{
    t.H = makeDev(tmp, "Hosty");
    t.B = makeDev(tmp, "Bee");
    t.C = makeDev(tmp, "Cee");
    const bool p1 = pair(*t.H, *t.B);
    waitFor([] { return false; }, 800);
    t.H->svc->closePairing();
    const bool p2 = p1 && pair(*t.H, *t.C);
    if (!p2) {
        std::printf("      pairing failed: first=%d second=%d running=%d,%d,%d port=%d\n", p1, p2, t.H->svc->isRunning(), t.B->svc->isRunning(), t.C->svc->isRunning(), int(t.H->svc->port()));
        return false;
    }
    t.m = makeProject(tmp + "/trioproj", "Trio");
    t.folder = t.m.folder;
    QString err;
    t.uuid = t.H->svc->shareProject(t.folder, &err);
    if (t.uuid.isEmpty()) {
        std::printf("      share failed: %s\n", qPrintable(err));
        return false;
    }
    waitFor([&] { return t.H->svc->clientSession(t.uuid) && t.H->svc->clientSession(t.uuid)->state() == ClientSession::State::Ready; });
    t.H->svc->setAccess(t.uuid, t.B->deviceId(), Role::Editor);
    t.H->svc->setAccess(t.uuid, t.C->deviceId(), Role::Editor);
    t.replicaB = t.B->svc->joinProject(t.H->deviceId(), t.uuid, "Trio", "127.0.0.1", t.H->svc->port(), &err);
    t.replicaC = t.C->svc->joinProject(t.H->deviceId(), t.uuid, "Trio", "127.0.0.1", t.H->svc->port(), &err);
    auto ready = [&](Dev &d) {
        return waitFor([&] { return d.svc->clientSession(t.uuid) && d.svc->clientSession(t.uuid)->state() == ClientSession::State::Ready && d.svc->clientSession(t.uuid)->replicaReady(); }, 30000);
    };
    const bool rb = ready(*t.B), rc = ready(*t.C);
    if (!rb || !rc)
        std::printf("      not ready: B=%d C=%d %s\n", rb, rc, qPrintable(err));
    return rb && rc;
}

static void testMesh(const QString &tmp)
{
    std::printf("== direct links between the members of a project\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: the service checks are skipped)"));
        return;
    }
    Trio t;
    check(makeTrio(tmp + "/mesh", t), QStringLiteral("three devices share a project: the host and two that paired with the host only"));
    if (!t.H || t.uuid.isEmpty())
        return;
    // B and C find each other without discovery and without pairing: the host passes on their signed addresses
    check(waitFor([&] { return t.B->svc->directLinks(t.uuid).contains(t.C->deviceId()) && t.C->svc->directLinks(t.uuid).contains(t.B->deviceId()); }, 20000),
          QStringLiteral("the two clients get a direct link to each other (trusted through the signed list of devices)"),
          t.B->svc->directLinks(t.uuid).join(',') + " / " + t.C->svc->directLinks(t.uuid).join(','));
    check(!t.B->svc->peers()->contains(QByteArray::fromHex(t.C->id->pin().toHex())) && t.B->svc->peers()->peers().size() == 1,
          QStringLiteral("... though B never paired with C"));
    check(t.B->svc->authority(t.uuid)->membership().count() == 3 && t.C->svc->authority(t.uuid)->membership().count() == 3,
          QStringLiteral("each client holds the signed list of all three devices"));
    // the addresses come from signed presence messages
    check(waitFor([&] { return !t.B->svc->addressesOf(t.C->deviceId()).isEmpty() && t.B->svc->addressesOf(t.C->deviceId()).first().second == t.C->svc->port(); }, 8000),
          QStringLiteral("B knows C's address and port from C's signed presence message"));

    // a device that is no member: its connection is refused
    {
        auto X = makeDev(tmp + "/mesh", "Xavier");
        TlsLink *l = TlsLink::connectTo("127.0.0.1", t.C->svc->port(), X->id.get(), net::TrustPolicy::pinned(t.C->id->pin()));
        const bool ready = waitFor([&] { return l->state() == net::Link::State::Ready || l->state() == net::Link::State::Closed; }, 5000) && l->state() == net::Link::State::Ready;
        bool answered = false;
        if (ready) {
            l->send(net::Frame::json(proto::make(proto::T::PRESENCE, t.uuid, {{"rec", QJsonObject{{"device", X->deviceId()}}}})));
            waitFor([&] { return l->state() == net::Link::State::Closed; }, 3000);
            answered = l->state() == net::Link::State::Closed;
        }
        check(!ready || answered, QStringLiteral("a device that is not in the project's list gets no direct link (closed at once)"));
        check(t.C->svc->directLinks(t.uuid).size() <= 2 && !t.C->svc->directLinks(t.uuid).contains(X->deviceId()), QStringLiteral("... and is not listed among the direct links"));
        delete l;
    }
    // B (member trust at C) may not ask C for its list of projects, and a forged presence message changes nothing
    {
        TlsLink *l = TlsLink::connectTo("127.0.0.1", t.C->svc->port(), t.B->id.get(), net::TrustPolicy::pinned(t.C->id->pin()));
        QStringList got;
        QObject::connect(l, &net::Link::frameReceived, l, [&](const net::Frame &f) { bool ok = false; got << f.object(&ok).value("code").toString(); });
        waitFor([&] { return l->state() == net::Link::State::Ready; }, 5000);
        // (B has a paired record at H only: at C this link is a member's)
        l->send(net::Frame::json(proto::make(proto::T::PROJECT_LIST)));
        waitFor([&] { return !got.isEmpty() || l->state() == net::Link::State::Closed; }, 3000);
        check(got.contains(QStringLiteral("NOT_PAIRED")) || l->state() == net::Link::State::Closed, QStringLiteral("a member that is not paired with a device cannot ask it for its projects"), got.join(','));
        delete l;
    }
    {
        // a second link between two members replaces the first only at the end the tie-break favours (the receiving device's id is
        // the higher one): the forged message is sent that way, so that it is read and not dropped as a duplicate
        Dev &to = t.B->deviceId() > t.C->deviceId() ? *t.B : *t.C;
        Dev &as = &to == t.B.get() ? *t.C : *t.B;
        // the mesh first settles: a direct link that the checks above closed is dialled again, and a forged link that met
        // that dial was closed as DUPLICATE before its message was read (seen on Windows 0.100.0, and on GitHub's Linux
        // machines now and then)
        waitFor([] { return false; }, 2000);
        waitFor([&] { return to.svc->directLinks(t.uuid).contains(as.deviceId()) && as.svc->directLinks(t.uuid).contains(to.deviceId()); }, 8000);
        const auto before = to.svc->addressesOf(as.deviceId());
        QJsonObject rec{{"device", as.deviceId()}, {"name", as.name}, {"port", 9}, {"addrs", QJsonArray{"10.9.9.9"}}, {"at", double(QDateTime::currentSecsSinceEpoch() + 5000)}, {"sig", "AAAA"}};
        // even after the settling a re-dial can still meet the forged link: a forged link closed as DUPLICATE before its
        // message was read is sent again (its message was not read, so it proves nothing)
        const int tries = 4;
        TlsLink *l = nullptr;
        bool read = false;
        for (int attempt = 0; attempt < tries && !read; ++attempt) {
            if (l) {
                delete l;
                waitFor([] { return false; }, 1500);
            }
            l = TlsLink::connectTo("127.0.0.1", to.svc->port(), as.id.get(), net::TrustPolicy::pinned(to.id->pin()));
            waitFor([&] { return l->state() == net::Link::State::Ready; }, 5000);
            l->send(net::Frame::json(proto::make(proto::T::PRESENCE, t.uuid, {{"rec", rec}})));
            waitFor([] { return false; }, 1000);
            read = l->state() == net::Link::State::Ready; // (taken as the direct link: its first message was read)
        }
        const auto after = to.svc->addressesOf(as.deviceId());
        bool bogus = false;
        for (const auto &a : after)
            bogus = bogus || a.first == QLatin1String("10.9.9.9") || a.second == 9;
        check(read && !bogus && after.size() >= before.size(), QStringLiteral("a presence message with a wrong signature teaches no address"),
              QStringLiteral("read=%1 bogus=%2 addresses %3 -> %4").arg(read).arg(bogus).arg(before.size()).arg(after.size()));
        delete l;
    }
    // member trust holds for the project whose signed list names the device: C hosts a second project that only the host shares
    {
        const Made q = makeProject(tmp + "/mesh/second", "Second");
        QString err;
        const QString uq = t.C->svc->shareProject(q.folder, &err);
        check(!uq.isEmpty() && t.C->svc->hostSession(uq), QStringLiteral("(C hosts a second project, shared with the host only)"), err);
        if (!uq.isEmpty()) {
            t.C->svc->setAccess(uq, t.H->deviceId(), Role::Editor);
            auto attempt = [&](const QJsonObject &first, QStringList *seen) {
                TlsLink *l = TlsLink::connectTo("127.0.0.1", t.C->svc->port(), t.B->id.get(), net::TrustPolicy::pinned(t.C->id->pin()));
                QObject::connect(l, &net::Link::frameReceived, l, [seen](const net::Frame &f) {
                    bool ok = false;
                    const QJsonObject o = f.object(&ok);
                    *seen << o.value("t").toString() + ":" + o.value("code").toString();
                });
                waitFor([&] { return l->state() == net::Link::State::Ready || l->state() == net::Link::State::Closed; }, 5000);
                l->send(net::Frame::json(first));
                waitFor([&] { return l->state() == net::Link::State::Closed; }, 3000);
                const bool closed = l->state() == net::Link::State::Closed;
                delete l;
                return closed;
            };
            QStringList seen;
            const QJsonObject rec{{"device", t.B->deviceId()}, {"name", "Bee"}, {"port", 9}, {"addrs", QJsonArray{"127.0.0.1"}}, {"at", 1.0}};
            const bool closed = attempt(proto::make(proto::T::PRESENCE, uq, {{"rec", rec}}), &seen);
            check(closed && !t.C->svc->directLinks(uq).contains(t.B->deviceId()), QStringLiteral("a member of one project gets no direct link for another project of that device"),
                  seen.join(','));
            seen.clear();
            const bool closed2 = attempt(proto::make(proto::T::HELLO, uq, {{"protoMin", proto::kProtocol}, {"protoMax", proto::kProtocol}, {"name", "Bee"}, {"session", "s-test"}}), &seen);
            check(closed2 && !seen.join(',').contains("WELCOME"), QStringLiteral("... and cannot join it (refused before the host's greeting)"), seen.join(','));
        }
    }
    // (the test's second link with B's key replaced the first one at C, as two links between the same devices do, and is gone now)
    auto linked = [&] { return t.B->svc->directLinks(t.uuid).contains(t.C->deviceId()) && t.C->svc->directLinks(t.uuid).contains(t.B->deviceId()); };
    check(waitFor(linked, 20000), QStringLiteral("a direct link that closed is opened again"));
    // the direct links carry what votes need: with the host gone they stay
    t.H->svc->stop();
    const bool stayed = linked() && !waitFor([&] { return !linked(); }, 4000);
    check(stayed, QStringLiteral("the direct link between the clients stays when the host goes"));
}

static void testNames(const QString &tmp)
{
    std::printf("== device names reach sessions that exist\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    Trio t;
    if (!makeTrio(tmp + "/names", t)) {
        check(false, QStringLiteral("three devices share a project"));
        return;
    }
    t.B->svc->clientSession(t.uuid)->lock({"doc:" + t.m.ch1});
    check(waitFor([&] { return t.B->svc->clientSession(t.uuid)->heldLocks().contains("doc:" + t.m.ch1); }), QStringLiteral("B holds a lock"));
    check(waitFor([&] { return t.C->svc->statusModel()->lockInfo(t.uuid, "doc:" + t.m.ch1).holderName == "Bee"; }, 6000), QStringLiteral("C sees the lock held by Bee"));
    t.B->svc->setDeviceName(QStringLiteral("Bumblebee"));
    check(waitFor([&] {
              for (const HostSession::PeerSummary &s : t.H->svc->hostSession(t.uuid)->joinedPeers())
                  if (s.deviceId == t.B->deviceId())
                      return s.name == "Bumblebee";
              return false;
          }, 8000),
          QStringLiteral("the host's open session of B shows the new name"));
    check(waitFor([&] { return t.C->svc->statusModel()->lockInfo(t.uuid, "doc:" + t.m.ch1).holderName == "Bumblebee"; }, 8000),
          QStringLiteral("the lock B holds shows the new name on C without a reconnect"));
    check(waitFor([&] {
              const Member *mb = t.C->svc->authority(t.uuid)->membership().find(t.B->deviceId());
              return mb && mb->name == "Bumblebee";
          }, 8000),
          QStringLiteral("the signed list of devices carries it to C"));
    t.B->svc->setDeviceName(QStringLiteral("Bee\nline\x01two"));
    check(waitFor([&] { return t.C->svc->statusModel()->lockInfo(t.uuid, "doc:" + t.m.ch1).holderName == "Beelinetwo"; }, 8000),
          QStringLiteral("a name with control characters reaches the others without them"), t.C->svc->statusModel()->lockInfo(t.uuid, "doc:" + t.m.ch1).holderName.toUtf8().toHex());
    t.H->svc->setDeviceName(QStringLiteral("Hostess"));
    check(waitFor([&] { return t.C->svc->statusModel()->project(t.uuid).hostName == "Hostess"; }, 8000), QStringLiteral("the host's new name reaches a client's session"));
    check(waitFor([&] { return t.B->svc->statusModel()->project(t.uuid).hostName == "Hostess"; }, 8000), QStringLiteral("... and the other client's"));
}

static void testLocks(const QString &tmp)
{
    std::printf("== locks across a hand-over and a failover\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    Trio t;
    if (!makeTrio(tmp + "/locks", t)) {
        check(false, QStringLiteral("three devices share a project"));
        return;
    }
    check(waitFor([&] { return t.B->svc->directLinks(t.uuid).contains(t.C->deviceId()) && t.C->svc->directLinks(t.uuid).contains(t.B->deviceId()); }, 20000),
          QStringLiteral("the clients have found each other"),
          QStringLiteral("B links [%1], C links [%2]").arg(t.B->svc->directLinks(t.uuid).join(QLatin1Char(' ')), t.C->svc->directLinks(t.uuid).join(QLatin1Char(' '))));
    ClientSession *cb = t.B->svc->clientSession(t.uuid), *cc = t.C->svc->clientSession(t.uuid), *ch = t.H->svc->clientSession(t.uuid);
    cb->lock({"doc:" + t.m.ch1});
    cc->lock({"doc:" + t.m.ch2});
    ch->lock({"doc:" + t.m.ch3});
    check(waitFor([&] { return cb->holds("doc:" + t.m.ch1) && cc->holds("doc:" + t.m.ch2) && ch->holds("doc:" + t.m.ch3); }), QStringLiteral("the host's device and both clients hold a lock each"));
    const QString lb = cb->token("doc:" + t.m.ch1).lease, lc = cc->token("doc:" + t.m.ch2).lease, lh = ch->token("doc:" + t.m.ch3).lease;
    QString why;
    check(t.H->svc->transferHosting(t.uuid, t.C->deviceId(), &why), QStringLiteral("the host starts a planned hand-over to C"), why);
    check(waitFor([&] { return t.C->svc->isHosting(t.uuid) && !t.H->svc->isHosting(t.uuid) && t.C->svc->authority(t.uuid)->epoch() == 2; }, 40000), QStringLiteral("C hosts in epoch 2"));
    check(waitFor([&] {
              ClientSession *b = t.B->svc->clientSession(t.uuid), *h = t.H->svc->clientSession(t.uuid);
              return b && h && t.C->svc->clientSession(t.uuid) && b->state() == ClientSession::State::Ready && h->state() == ClientSession::State::Ready && b->epoch() == 2 && h->epoch() == 2;
          }, 40000),
          QStringLiteral("the other devices follow the new host"),
          QStringLiteral("B state=%1 epoch=%2 host=%3 problem=%4 direct=%5").arg(int(t.B->svc->clientSession(t.uuid) ? t.B->svc->clientSession(t.uuid)->state() : ClientSession::State::Failed)).arg(t.B->svc->clientSession(t.uuid) ? t.B->svc->clientSession(t.uuid)->epoch() : -1).arg(t.B->svc->statusModel()->project(t.uuid).hostName, t.B->svc->statusModel()->project(t.uuid).problemText, t.B->svc->directLinks(t.uuid).join(',')));
    cb = t.B->svc->clientSession(t.uuid);
    ch = t.H->svc->clientSession(t.uuid);
    cc = t.C->svc->clientSession(t.uuid);
    HostSession *hs = t.C->svc->hostSession(t.uuid);
    const Lock *k1 = hs ? hs->locks().find("doc:" + t.m.ch1) : nullptr;
    const Lock *k2 = hs ? hs->locks().find("doc:" + t.m.ch2) : nullptr;
    const Lock *k3 = hs ? hs->locks().find("doc:" + t.m.ch3) : nullptr;
    check(k1 && k2 && k3, QStringLiteral("the new host's lock table holds all three locks"));
    check(k1 && k1->lease == lb && k1->epoch == 2 && k1->owner.device == t.B->deviceId(), QStringLiteral("B's lock: same lease, epoch 2, still B's"));
    check(k2 && k2->lease == lc && k2->owner.device == t.C->deviceId(), QStringLiteral("the lock of the device that became the host: same lease"));
    check(k3 && k3->lease == lh && k3->owner.device == t.H->deviceId(), QStringLiteral("the old host's own lock: same lease, now its lock as a client"));
    check(waitFor([&] { return cb->holds("doc:" + t.m.ch1) && cb->token("doc:" + t.m.ch1).lease == lb && cb->token("doc:" + t.m.ch1).epoch == 2; }, 8000),
          QStringLiteral("B's session holds the lock with the new epoch's token (no new request was needed)"));
    check(waitFor([&] { return ch->holds("doc:" + t.m.ch3) && ch->token("doc:" + t.m.ch3).lease == lh; }, 8000), QStringLiteral("the old host's session too"));

    // after a failover the table starts empty; the first lock request of a device that was not editing waits for the ones coming back
    HostSession *host = t.C->svc->hostSession(t.uuid);
    host->setLockGrace(4000);
    QStringList denied;
    QObject::connect(cb, &ClientSession::lockDenied, cb, [&](const QString &r, const QString &, const QString &reason) { denied << r + "|" + reason; });
    QElapsedTimer graceT;
    graceT.start();
    cb->lock({"settings"});
    waitFor([] { return false; }, 1500);
    check(!cb->holds("settings") && denied.isEmpty() && host->waitingForGrace() == 1, QStringLiteral("in the grace time a new lock request waits (not granted, not refused)"),
          denied.join(",") + " waiting=" + QString::number(host->waitingForGrace()));
    check(waitFor([&] { return cb->holds("settings"); }, 9000) && graceT.elapsed() >= 3500 && denied.isEmpty(),
          QStringLiteral("... and is granted when the grace time is over, without asking again"), QString::number(graceT.elapsed()) + " " + denied.join(","));
    // in the grace, the document of a device that comes back: the other device's request waits, the holder's own one is taken at once
    cc->unlock({"doc:" + t.m.ch2});
    check(waitFor([&] { return !cc->holds("doc:" + t.m.ch2) && !hs->locks().find("doc:" + t.m.ch2); }, 5000), QStringLiteral("(C gave its lock up)"));
    host->setLockGrace(4000);
    denied.clear();
    QStringList deniedH;
    QObject::connect(ch, &ClientSession::lockDenied, ch, [&](const QString &r, const QString &, const QString &reason) { deniedH << r + "|" + reason; });
    ch->lock({"doc:" + t.m.ch2});
    waitFor([] { return false; }, 500);
    // (as after a reconnect: the request names the revision it was based on)
    cc->sendMessage(proto::make(proto::T::LOCK_REQUEST, t.uuid,
                                {{"resources", QJsonArray{"doc:" + t.m.ch2}}, {"bases", QJsonObject{{"doc:" + t.m.ch2, double(cc->revOf("doc:" + t.m.ch2))}}}}));
    check(waitFor([&] { return cc->holds("doc:" + t.m.ch2); }, 2500) && !ch->holds("doc:" + t.m.ch2),
          QStringLiteral("a device that asks for its lock again in the grace time gets it at once, before a request that came earlier"));
    check(waitFor([&] { return !deniedH.isEmpty(); }, 9000) && deniedH.first().endsWith("LOCK_HELD") && !ch->holds("doc:" + t.m.ch2),
          QStringLiteral("... and the waiting request is refused when the grace is over (the document is held)"), deniedH.join(","));
    // after a failover the new host knows what was locked (its copy saw the old table): only a request that clashes with that waits
    ch->unlock({"doc:" + t.m.ch3});
    check(waitFor([&] { return !hs->locks().find("doc:" + t.m.ch3); }, 5000), QStringLiteral("(the old host's device gave chapter three up)"));
    host->setLockGrace(4000, {"doc:" + t.m.ch1});
    ch->lock({"doc:" + t.m.ch3});
    check(waitFor([&] { return ch->holds("doc:" + t.m.ch3); }, 1500) && host->inLockGrace(),
          QStringLiteral("in a failover's grace a document nobody held is granted at once"), QString::number(host->waitingForGrace()));
    ch->lock({"project"});
    waitFor([] { return false; }, 500);
    check(!ch->holds("project") && host->waitingForGrace() == 1, QStringLiteral("... while a request that clashes with a lock held before waits"),
          QString::number(host->waitingForGrace()));
    waitFor([&] { return !host->inLockGrace() && host->waitingForGrace() == 0; }, 8000);
    host->setLockGrace(4000, {});
    check(!host->inLockGrace(), QStringLiteral("a failover where nothing was locked has no grace"));
    // a host that restarts has lost its lock table too: the editors get the same grace
    t.C->svc->stop();
    QString err2;
    const bool again = t.C->svc->start(&err2) && waitFor([&] { return t.C->svc->hostSession(t.uuid) != nullptr; }, 10000);
    check(again, QStringLiteral("(the new host's service starts again)"), err2);
    check(again && t.C->svc->isHosting(t.uuid) && t.C->svc->hostSession(t.uuid)->inLockGrace(),
          QStringLiteral("a host that restarts gives the editors the grace again (its lock table was in memory only)"));
}

// ---------------------------------------------------------------- 0.114.0: a lock that comes when the last window is closed

// (found on Windows by v0113n: the document was "being edited on ..." for every other device until the program ended)
static void testLeftWindow(const QString &tmp)
{
    std::printf("== the last window is closed before the answer to its request is here\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    Trio t;
    if (!makeTrio(tmp + "/left", t)) {
        check(false, QStringLiteral("three devices share a project (left)"));
        return;
    }
    const QString one = "doc:" + t.m.ch1;
    auto atHost = [&](const QString &device) {
        HostSession *hs = t.H->svc->hostSession(t.uuid);
        const Lock *l = hs ? hs->locks().find(one) : nullptr;
        return l && l->owner.device == device;
    };
    auto free = [&] {
        HostSession *hs = t.H->svc->hostSession(t.uuid);
        return hs && !hs->locks().find(one) && !t.B->svc->clientSession(t.uuid)->holds(one);
    };
    auto otherWrites = [&] {
        ClientSession *c = t.C->svc->clientSession(t.uuid);
        c->lock({one});
        const bool ok = waitFor([&] { return c->holds(one); }, 5000);
        c->unlock({one});
        return waitFor([&] { return !atHost(t.C->deviceId()); }, 5000) && ok;
    };
    auto window = [&](Win &w) { return w.open(*t.B->svc, t.replicaB) && waitFor([&] { return t.B->svc->clientSession(t.uuid)->state() == ClientSession::State::Ready; }); };
    // the host has granted the lock, and the window is closed before this device hears of it
    {
        Win w;
        check(window(w), QStringLiteral("(a window on B)"), w.error);
        bool before = false;
        const auto c = QObject::connect(t.H->svc->hostSession(t.uuid), &HostSession::locksChanged, [&] {
            if (before || !atHost(t.B->deviceId()))
                return;
            before = !t.B->svc->clientSession(t.uuid)->holds(one);
            w.close();
        });
        w.client->lock({one});
        waitFor([&] { return before; }, 5000);
        QObject::disconnect(c);
        waitFor([] { return false; }, 1000);
        check(before && free(), QStringLiteral("a lock that is granted when the last window is closed already goes back"),
              QStringLiteral("before=%1 host=%2 here=%3").arg(before).arg(atHost(t.B->deviceId())).arg(t.B->svc->clientSession(t.uuid)->heldLocks().join(QLatin1Char(' '))));
        check(otherWrites(), QStringLiteral("... and another device writes there"));
    }
    // the same with a document that is asked for while another device writes in it: that one gives it to the closed window
    {
        ClientSession *c = t.C->svc->clientSession(t.uuid);
        c->lock({one});
        Win w;
        check(waitFor([&] { return c->holds(one); }) && window(w), QStringLiteral("(C writes there, B has a window)"), w.error);
        bool asked = false;
        const auto k = QObject::connect(c, &ClientSession::editAsked, c, [&] { asked = true; });
        w.client->askToEdit(one);
        const bool there = waitFor([&] { return asked; }, 5000);
        QObject::disconnect(k);
        w.close();
        c->answerEdit(one, true);
        waitFor([] { return false; }, 1000);
        check(there && free(), QStringLiteral("a document that is handed over to a closed window goes back"),
              QStringLiteral("asked=%1 host=%2 here=%3").arg(there).arg(atHost(t.B->deviceId())).arg(t.B->svc->clientSession(t.uuid)->heldLocks().join(QLatin1Char(' '))));
        check(otherWrites(), QStringLiteral("... and another device writes there"));
    }
    // the connection ends before the answer is here, and the window is closed then: the host keeps the lock for this device
    {
        Win w;
        check(window(w), QStringLiteral("(a window on B)"), w.error);
        bool cut = false;
        const auto c = QObject::connect(t.H->svc->hostSession(t.uuid), &HostSession::locksChanged, [&] {
            if (cut || !atHost(t.B->deviceId()))
                return;
            cut = true;
            t.B->svc->clientSession(t.uuid)->detach();
            w.close();
        });
        w.client->lock({one});
        waitFor([&] { return cut; }, 5000);
        QObject::disconnect(c);
        const bool again = waitFor([&] { return t.B->svc->clientSession(t.uuid)->state() == ClientSession::State::Ready; }, 30000);
        waitFor([] { return false; }, 1000);
        check(cut && again && free(), QStringLiteral("a lock whose answer was lost with the connection goes back, too"),
              QStringLiteral("cut=%1 again=%2 host=%3 here=%4").arg(cut).arg(again).arg(atHost(t.B->deviceId())).arg(t.B->svc->clientSession(t.uuid)->heldLocks().join(QLatin1Char(' '))));
    }
    // a window that is opened again has its lock as always
    {
        Win w;
        check(window(w) && w.lock(t.m.ch1), QStringLiteral("a new window writes there"), w.error);
        waitFor([] { return false; }, 1000);
        check(w.client->holds(one) && atHost(t.B->deviceId()), QStringLiteral("... and keeps the document"));
        w.close();
        check(waitFor(free, 5000), QStringLiteral("... until it is closed"));
    }
}

// ---------------------------------------------------------------- Remove and access None take effect at once (second audit, AU-11)

static bool joinedAt(Dev &host, const QString &uuid, const QString &device, Role *role = nullptr)
{
    HostSession *hs = host.svc->hostSession(uuid);
    if (!hs)
        return false;
    for (const HostSession::PeerSummary &s : hs->joinedPeers())
        if (s.deviceId == device) {
            if (role)
                *role = s.role;
            return true;
        }
    return false;
}

static bool lockOf(Dev &host, const QString &uuid, const QString &resource, const QString &device)
{
    HostSession *hs = host.svc->hostSession(uuid);
    const Lock *l = hs ? hs->locks().find(resource) : nullptr;
    return l && l->owner.device == device;
}

static void testRevoke(const QString &tmp)
{
    std::printf("== Remove and access None take a device's access away at once\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    {
        Trio t;
        if (!makeTrio(tmp + "/revoke", t)) {
            check(false, QStringLiteral("three devices share a project"));
            return;
        }
        const QString B = t.B->deviceId();
        t.H->svc->closePairing(); // (makeTrio left the window open: while it is open any key is taken for a pairing attempt)
        t.B->svc->clientSession(t.uuid)->lock({"doc:" + t.m.ch1});
        check(waitFor([&] { return lockOf(*t.H, t.uuid, "doc:" + t.m.ch1, B); }), QStringLiteral("(B is joined and holds a lock)"));
        t.H->svc->removeDevice(B);
        check(!t.H->svc->peers()->contains(t.B->id->pin()), QStringLiteral("Remove: the pairing is gone"));
        check(!t.H->svc->authority(t.uuid)->membership().isMember(B) && t.H->svc->authority(t.uuid)->membership().isMember(t.C->deviceId()),
              QStringLiteral("... the host's signed list of devices no longer names B (C stays)"));
        const QByteArray onDisk = readAll(t.folder + "/livesync/membership.json");
        check(!onDisk.isEmpty() && !onDisk.contains(B.toUtf8()), QStringLiteral("... nor does membership.json"));
        RegistryEntry e;
        Registry reg(t.H->dir);
        check(reg.find(t.uuid, &e) && !e.access.contains(B), QStringLiteral("... B is out of the project's access list"));
        check(waitFor([&] { return !joinedAt(*t.H, t.uuid, B); }, 3000), QStringLiteral("... B's connection is closed at once"));
        check(!lockOf(*t.H, t.uuid, "doc:" + t.m.ch1, B), QStringLiteral("... and its lock is gone"));
        check(waitFor([&] { return !t.C->svc->authority(t.uuid)->membership().isMember(B); }, 5000), QStringLiteral("the other member gets the list without B"));
        // B tries again (its service reconnects at once and after two seconds): it is not let in
        const bool stayedOut = !waitFor([&] { return joinedAt(*t.H, t.uuid, B); }, 3500);
        check(stayedOut && t.B->svc->clientSession(t.uuid) && t.B->svc->clientSession(t.uuid)->state() != ClientSession::State::Ready,
              QStringLiteral("B cannot join again"));
        // a removed device may pair again (before, it was still a member and got no pairing session); it left the project first, so
        // that its own attempts to reconnect do not take the open window's turns
        t.B->svc->stopSharing(t.uuid);
        waitFor([] { return false; }, 300);
        const bool again = pair(*t.H, *t.B);
        t.H->svc->closePairing();
        check(again && t.H->svc->peers()->contains(t.B->id->pin()), QStringLiteral("the removed device can pair again"));
        t.B->svc->stop();
    }
    {
        Trio t;
        if (!makeTrio(tmp + "/access", t)) {
            check(false, QStringLiteral("three devices share a project (access)"));
            return;
        }
        const QString C = t.C->deviceId();
        t.H->svc->closePairing();
        t.C->svc->clientSession(t.uuid)->lock({"doc:" + t.m.ch2});
        check(waitFor([&] { return lockOf(*t.H, t.uuid, "doc:" + t.m.ch2, C); }), QStringLiteral("(C is joined as an editor and holds a lock)"));
        t.H->svc->setAccess(t.uuid, C, Role::Reader);
        check(!lockOf(*t.H, t.uuid, "doc:" + t.m.ch2, C), QStringLiteral("access Reader: the editor's lock is revoked at once"));
        Role r = Role::None;
        check(waitFor([&] {
                  ClientSession *c = t.C->svc->clientSession(t.uuid);
                  return joinedAt(*t.H, t.uuid, C, &r) && r == Role::Reader && c && c->state() == ClientSession::State::Ready && c->role() == QLatin1String("reader");
              }, 8000),
              QStringLiteral("... and the joined device works on as a reader (it joined again and knows its role)"),
              QStringLiteral("host role %1, client role %2").arg(int(r)).arg(t.C->svc->clientSession(t.uuid) ? t.C->svc->clientSession(t.uuid)->role() : QString()));
        t.H->svc->setAccess(t.uuid, C, Role::None);
        check(waitFor([&] { return !joinedAt(*t.H, t.uuid, C); }, 3000), QStringLiteral("access None: the joined device's connection is closed at once"));
        check(!t.H->svc->authority(t.uuid)->membership().isMember(C), QStringLiteral("... it is out of the signed list of devices"));
        const bool out = !waitFor([&] { return joinedAt(*t.H, t.uuid, C); }, 3500);
        check(out && t.C->svc->clientSession(t.uuid) && t.C->svc->clientSession(t.uuid)->state() != ClientSession::State::Ready,
              QStringLiteral("... and its next JOIN is refused"),
              t.C->svc->clientSession(t.uuid) ? t.C->svc->clientSession(t.uuid)->failure() : QString());
    }
}

// ---------------------------------------------------------------- the first call after a break (0.112.0)

// A device knows several addresses of another one (its network, a VPN, a container's network), and from where it is, most of them can lead
// nowhere. A call there ends only after seconds: after a break the address that worked last comes first, not one of the others.
static void testFirstCall(const QString &tmp)
{
    std::printf("== after a break the host is called at the address that worked last\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    Trio t;
    if (!makeTrio(tmp + "/firstcall", t)) {
        check(false, QStringLiteral("three devices share a project (first call)"));
        return;
    }
    t.H->svc->closePairing();
    const QString H = t.H->deviceId(), C = t.C->deviceId();
    QTcpServer silent; // (takes a call and never answers)
    silent.listen(QHostAddress::LocalHost, 0);
    t.C->svc->stop();
    RegistryEntry e;
    {
        Registry reg(t.C->dir);
        check(reg.find(t.uuid, &e), QStringLiteral("(C knows the project)"));
        e.addresses.insert(H, QJsonArray{QStringLiteral("127.0.0.1"), int(silent.serverPort())});
        reg.upsert(e);
    }
    QString err;
    t.C->svc->start(&err);
    auto joinedAs = [&](Role want, int ms) {
        return waitFor([&] {
            Role r = Role::None;
            ClientSession *c = t.C->svc->clientSession(t.uuid);
            return joinedAt(*t.H, t.uuid, C, &r) && r == want && c && c->state() == ClientSession::State::Ready;
        }, ms);
    };
    check(joinedAs(Role::Editor, 30000), QStringLiteral("(C is joined again after its restart)"), err);
    bool known = false;
    for (const auto &a : t.C->svc->addressesOf(H))
        known = known || a.second == silent.serverPort();
    check(known, QStringLiteral("(C knows an address of the host where nobody answers)"));
    for (const Role r : {Role::Reader, Role::Editor}) { // (a new role: the host closes the connection, and the device joins again)
        QElapsedTimer took;
        took.start();
        t.H->svc->setAccess(t.uuid, C, r);
        check(joinedAs(r, 8000), r == Role::Reader ? QStringLiteral("after a break C is back at once, not after a call to where nobody answers")
                                                   : QStringLiteral("... and after the next break, too"),
              QStringLiteral("%1 ms").arg(took.elapsed()));
        std::printf("      back after %lld ms\n", static_cast<long long>(took.elapsed()));
    }
}

// ---------------------------------------------------------------- a project id from another device is no path (second audit, AU-14)

static void testJoinPath(const QString &tmp)
{
    std::printf("== a project id from a paired device never becomes a path\n");
    check(Registry::isUuid(Registry::newUuid()) && !Registry::isUuid("../../../../Documents") && !Registry::isUuid(QString()) &&
              !Registry::isUuid("11111111-2222-3333-4444-55555555555/") && !Registry::isUuid("11111111-2222-3333-4444-5555555555555"),
          QStringLiteral("only the form of a project id counts as one"));
    {
        const QString dir = tmp + "/joinpath/reg";
        QDir().mkpath(dir);
        const QString good = Registry::newUuid();
        writeAll(dir + "/registry.json", QJsonDocument(QJsonObject{{"v", 1}, {"projects", QJsonArray{
            QJsonObject{{"uuid", "../../elsewhere"}, {"role", "client"}, {"folder", tmp + "/joinpath/elsewhere"}},
            QJsonObject{{"uuid", good}, {"role", "client"}, {"folder", tmp + "/joinpath/fine"}}}}}).toJson());
        Registry reg(dir);
        check(reg.entries().size() == 1 && reg.entries().first().uuid == good, QStringLiteral("the registry does not use an entry whose id is no project id"));
        RegistryEntry bad;
        bad.uuid = "../x";
        bad.folder = tmp + "/joinpath/x";
        check(!reg.upsert(bad) && !reg.find("../x"), QStringLiteral("... and takes none"));
    }
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    auto F = makeDev(tmp + "/joinpath", "Fakehost");
    auto B = makeDev(tmp + "/joinpath", "Bee");
    if (!pair(*F, *B)) {
        check(false, QStringLiteral("(B pairs with a device)"));
        return;
    }
    F->svc->stop();
    // the paired device answers the list of projects with a path for an id
    net::TrustPolicy trust;
    const QByteArray pinB = B->id->pin();
    trust.decide = [pinB](const QByteArray &pin, bool) { return pin == pinB ? net::PeerInfo::Trust::Paired : net::PeerInfo::Trust::Unknown; };
    net::TlsServer fake(F->id.get(), trust);
    fake.listen(QHostAddress::LocalHost, 0);
    const QString good = Registry::newUuid();
    QObject::connect(&fake, &net::TlsServer::newLink, &fake, [&](TlsLink *l) {
        QObject::connect(l, &net::Link::frameReceived, l, [l, good](const net::Frame &f) {
            bool ok = false;
            const QJsonObject m = f.object(&ok);
            if (ok && m.value("t").toString() == QLatin1String(proto::T::PROJECT_LIST))
                l->send(net::Frame::json(proto::replyTo(m, QLatin1String(proto::T::PROJECTS), QJsonObject{{"projects", QJsonArray{
                    QJsonObject{{"p", "../../../../../victim"}, {"title", "Victim"}}, QJsonObject{{"p", good}, {"title", "Fine"}}}}})));
        });
    });
    B->svc->setPeerAddress(F->deviceId(), "127.0.0.1", fake.port());
    bool listed = false;
    QObject::connect(B->svc.get(), &Service::remoteProjectsChanged, B->svc.get(), [&] { listed = listed || !B->svc->remoteProjects().isEmpty(); });
    B->svc->fetchRemoteProjects();
    waitFor([&] { return listed; }, 8000);
    QStringList ids;
    for (const Service::RemoteProject &r : B->svc->remoteProjects())
        ids << r.uuid;
    check(ids == QStringList{good}, QStringLiteral("a listed project whose id is a path is left out of the list to join"), ids.join(','));
    // joining with such an id: refused, and nothing is made outside the copies' folder
    const QString victim = tmp + "/joinpath/victim/Victim.quillbinder";
    writeAll(victim + "/keep.txt", "a project of the writer's own");
    const QString relative = QDir(B->dir + "/replicas/x").relativeFilePath(tmp + "/joinpath/victim");
    QString err;
    const QString got = B->svc->joinProject(F->deviceId(), relative, "Victim", "127.0.0.1", fake.port(), &err);
    check(got.isEmpty() && !err.isEmpty() && readAll(victim + "/keep.txt") == "a project of the writer's own",
          QStringLiteral("joining a project whose id is a path is refused; the folder it names is not touched"), got + " | " + err);
    // a copy's folder that holds something already (an earlier copy kept as a project of its own) is never taken for a new copy
    const QString used = B->dir + "/replicas/" + good + "/Fine.quillbinder";
    writeAll(used + "/kept.txt", "an earlier copy");
    const QString got2 = B->svc->joinProject(F->deviceId(), good, "Fine", "127.0.0.1", fake.port(), &err);
    check(!got2.isEmpty() && QDir::cleanPath(got2) != QDir::cleanPath(used) && got2.startsWith(B->dir + "/replicas/") && readAll(used + "/kept.txt") == "an earlier copy",
          QStringLiteral("a copy is made in a new folder beside a folder that holds something"), got2);
    B->svc->stopSharing(good);
}

// ---------------------------------------------------------------- Stop Sharing on the host (second audit, AU-17)

static void testStopShare(const QString &tmp)
{
    std::printf("== Stop Sharing on the host ends the sharing for the others\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    Trio t;
    if (!makeTrio(tmp + "/stopshare", t)) {
        check(false, QStringLiteral("three devices share a project"));
        return;
    }
    t.H->svc->closePairing();
    QStringList notesB;
    QObject::connect(t.B->svc.get(), &Service::notice, t.B->svc.get(), [&](const QString &n) { notesB << n; });
    // LIVESYNC-2: a change of B that the host did not confirm (it sits in B's outbox) is not lost when the sharing ends
    {
        ClientSession *cs = t.B->svc->clientSession(t.uuid);
        QString oerr;
        check(cs && !cs->outbox().add(QJsonArray{QJsonObject{{"x", 1}}}, {}, 1, &oerr).isEmpty(), QStringLiteral("(B has a change that is not confirmed yet)"), oerr);
    }
    check(t.H->svc->stopSharing(t.uuid), QStringLiteral("the host stops sharing"));
    auto endedAt = [&](Dev &d) {
        RegistryEntry e;
        Registry reg(d.dir);
        return !d.svc->clientSession(t.uuid) && !d.svc->isHosting(t.uuid) && reg.find(t.uuid, &e) && e.stopped;
    };
    auto stateOf = [&](Dev &d) {
        RegistryEntry e;
        Registry reg(d.dir);
        const bool found = reg.find(t.uuid, &e);
        return QStringLiteral("session %1 hosting %2 entry %3 stopped %4").arg(int(d.svc->clientSession(t.uuid) != nullptr)).arg(int(d.svc->isHosting(t.uuid))).arg(int(found)).arg(int(found && e.stopped));
    };
    check(waitFor([&] { return endedAt(*t.B) && endedAt(*t.C); }, 8000),
          QStringLiteral("both other devices end their part at once: no session, the registry marks the project as stopped"),
          QStringLiteral("B: %1; C: %2; B's notices [%3]").arg(stateOf(*t.B), stateOf(*t.C), notesB.join(QLatin1String("; "))));
    check(!Project::resolveProjectFile(t.replicaB).isEmpty() && !Project::resolveProjectFile(t.replicaC).isEmpty(),
          QStringLiteral("... and keep their copies as projects of their own"));
    {
        const QList<Service::DraftEntry> kept = t.B->svc->drafts(t.uuid);
        check(kept.size() == 1 && kept.first().id.startsWith(QLatin1String("outbox:")) && !kept.first().reason.isEmpty() && t.B->svc->drafts(QString()).size() == 1,
              QStringLiteral("... B's change that was not confirmed is a recovery draft, listed although the sharing has ended (LIVESYNC-2)"), QString::number(kept.size()));
        check(!kept.isEmpty() && t.B->svc->deleteDraft(kept.first().id) && t.B->svc->drafts(t.uuid).isEmpty(), QStringLiteral("... and it can be deleted"));
        check(t.C->svc->drafts(t.uuid).isEmpty(), QStringLiteral("... C had nothing unconfirmed: no draft"));
    }
    check(notesB.join('|').contains(QStringLiteral("no longer shared")), QStringLiteral("... and say so"), notesB.join('|'));
    // (with the authority's 30 s without the host, a device that may host would have taken over)
    const bool noneHosts = !waitFor([&] { return t.B->svc->isHosting(t.uuid) || t.C->svc->isHosting(t.uuid); }, 3000);
    check(noneHosts && !t.B->svc->authority(t.uuid) && !t.C->svc->authority(t.uuid), QStringLiteral("none of them is left to take over hosting"));
    // item 183 (0.102.0): the project is shared again, also with files of the sharing before in its folder (a sync program put them back)
    {
        auto put = [&](const QString &rel, const QByteArray &b) {
            QDir().mkpath(QFileInfo(t.folder + rel).absolutePath());
            QFile f(t.folder + rel);
            if (f.open(QIODevice::WriteOnly))
                f.write(b);
        };
        check(!QFile::exists(t.folder + QStringLiteral("/livesync/state.json")) && !QFile::exists(t.folder + QStringLiteral("/livesync/authority.json"))
                  && !QFile::exists(t.folder + QStringLiteral("/livesync-local/loopback.json")),
              QStringLiteral("Stop Sharing leaves none of the sharing's own files in the project folder"));
        put(QStringLiteral("/livesync/state.json"), QByteArray("{\"v\":1,\"p\":\"") + t.uuid.toUtf8() + "\",\"epoch\":1,\"seq\":3,\"revs\":{}}");
        put(QStringLiteral("/livesync-local/loopback.json"), QByteArray("{\"p\":\"") + t.uuid.toUtf8() + "\"}");
        QString serr;
        const QString again = t.H->svc->shareProject(t.folder, &serr);
        check(!again.isEmpty() && again != t.uuid && t.H->svc->isHosting(again), QStringLiteral("... and the project can be shared again, whatever the old sharing left there"), serr);
        check(t.H->svc->stopSharing(again, &serr), QStringLiteral("(stopped again)"), serr);
        // a folder that another device reaches too and shares as its host is never taken over
        put(QStringLiteral("/livesync/authority.json"), QByteArray("{\"v\":1,\"p\":\"some-project\",\"host\":\"another-device\"}"));
        const QString other = t.H->svc->shareProject(t.folder, &serr);
        check(other.isEmpty() && serr.contains(QStringLiteral("Another device")) && QFile::exists(t.folder + QStringLiteral("/livesync/authority.json")),
              QStringLiteral("a folder that another device shares is not shared a second time, and its files stay"), serr);
        QFile::remove(t.folder + QStringLiteral("/livesync/authority.json"));
    }
}

// ---------------------------------------------------------------- processes

struct Cluster {
    QString tmp, app;
    std::vector<std::unique_ptr<ProcDev>> dev; // A (host), B, C ...
    Made m;
    QString uuid, replicaB, replicaC;
    ProcDev &operator[](int i) { return *dev[i]; }
    QString replicaOf(int i) { return i == 1 ? replicaB : replicaC; }
};

static QString nameOf(const ProcDev &d) { return LocalLink::serverName(d.lsdir); }

static void identity(ProcDev &d, const QString &app)
{
    startProc(d, app, 300, QString());
    d.proc->waitForFinished(30000);
    QFile f(d.lsdir + "/device.json");
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    d.cert = QByteArray::fromBase64(o.value("cert").toString().toLatin1());
    d.instance = o.value("instance").toString();
    d.name = o.value("name").toString().isEmpty() ? d.name : o.value("name").toString();
    d.spki = QSslCertificate(d.cert, QSsl::Der).publicKey().toDer();
    d.id = net::DeviceIdentity::deviceIdOfPin(net::DeviceIdentity::pinOfPublicKey(d.spki));
}

// three programs: A hosts, B and C joined; they paired with A only. No address is given to anyone except A's, which B and C have
static bool makeCluster(const QString &tmp, const QString &app, const QString &title, Cluster &c, const QList<QPair<QString, QString>> &envA = {})
{
    c.tmp = tmp;
    c.app = app;
    const char *names[] = {"ProcA", "ProcB", "ProcC"};
    for (int i = 0; i < 3; ++i) {
        auto d = std::make_unique<ProcDev>();
        d->name = names[i];
        d->xdg = tmp + "/xdg-" + d->name;
        d->lsdir = d->xdg + "/Quillbinder/livesync";
        d->keys = tmp + "/xdg-" + d->name + "-keys.json";
        QDir().mkpath(d->lsdir);
        d->port = freePort();
        identity(*d, app);
        c.dev.push_back(std::move(d));
    }
    ProcDev &A = c[0];
    if (A.id.isEmpty() || c[1].id.isEmpty() || c[2].id.isEmpty())
        return false;
    for (int i = 0; i < 3; ++i) {
        net::PeerStore ps(c[i].lsdir);
        for (int j = 0; j < 3; ++j) {
            if (i == j || (i != 0 && j != 0)) // (the hub: A knows B and C, B and C know A)
                continue;
            net::PeerRecord r;
            r.pin = net::DeviceIdentity::pinOfPublicKey(c[j].spki);
            r.publicKey = c[j].spki;
            r.name = c[j].name;
            r.instanceId = c[j].instance;
            r.pairedAt = 1700000000 + j;
            // the two keys of the pairing of i and j (the same on both sides, by the order of the pair)
            const auto key = [](int from, int to) {
                return QCryptographicHash::hash(QByteArray("ls10-key-") + QByteArray::number(from) + '>' + QByteArray::number(to), QCryptographicHash::Sha256).left(16);
            };
            r.myKey = key(i, j);
            r.discoveryKey = key(j, i);
            ps.add(r);
        }
    }
    c.m = makeProject(tmp + "/proj", title);
    c.uuid = Registry::newUuid();
    c.replicaB = tmp + "/replica-b/" + title + ".quillbinder";
    c.replicaC = tmp + "/replica-c/" + title + ".quillbinder";
    QDir().mkpath(c.replicaB);
    QDir().mkpath(c.replicaC);
    {
        Registry ra(A.lsdir);
        RegistryEntry e;
        e.uuid = c.uuid;
        e.folder = c.m.folder;
        e.title = title;
        e.host = true;
        e.hostDeviceId = A.id;
        e.hostName = A.name;
        e.epoch = 1;
        e.access.insert(c[1].id, "editor");
        e.access.insert(c[2].id, "editor");
        ra.upsert(e);
        for (int i = 1; i < 3; ++i) {
            Registry rb(c[i].lsdir);
            RegistryEntry r;
            r.uuid = c.uuid;
            r.folder = c.replicaOf(i);
            r.title = title;
            r.host = false;
            r.hostDeviceId = A.id;
            r.hostName = A.name;
            r.lastAddress = "127.0.0.1";
            r.lastPort = A.port;
            rb.upsert(r);
        }
    }
    for (int i = 0; i < 3; ++i)
        startProc(c[i], app, 600000, QString(), i == 0 ? envA : QList<QPair<QString, QString>>());
    for (int i = 0; i < 3; ++i)
        if (!waitFor([&, i] { return LocalServer::isServed(nameOf(c[i]), 100); }, 30000))
            return false;
    return true;
}

static void stopCluster(Cluster &c)
{
    for (auto &d : c.dev)
        if (d->proc && d->proc->state() != QProcess::NotRunning) {
            d->proc->kill();
            d->proc->waitForFinished(5000);
        }
}

struct Win10 {
    LocalLink *link = nullptr;
    std::unique_ptr<ServiceClient> c;
    QString how; // how the opening went (for a check that failed)
    bool open(ProcDev &d, const QString &folder, ServiceClient::Attached *at = nullptr)
    {
        QElapsedTimer t;
        t.start();
        QString closed;
        link = LocalLink::connectTo(nameOf(d));
        const auto told = QObject::connect(link, &net::Link::closed, link, [&closed](const QString &code) { closed = QStringLiteral("closed %1").arg(code); });
        const int first = int(link->state());
        waitFor([&] { return link->state() == net::Link::State::Ready; }, 3000);
        const qint64 ready = t.elapsed();
        const int then = int(link->state());
        c = std::make_unique<ServiceClient>(link);
        const ServiceClient::Attached a = c->attach(folder, false);
        QObject::disconnect(told);
        if (at)
            *at = a;
        how = QStringLiteral("state at once %1, after %2 ms %3; attached %4 '%5' '%6' after %7 ms %8").arg(first).arg(ready).arg(then).arg(a.ok).arg(a.code, a.text).arg(t.elapsed()).arg(closed);
        return a.ok;
    }
};

// what a device did not send, or keeps as drafts (for a check that failed)
static QString waitingAt(const QString &folder)
{
    QString all;
    for (const char *sub : {"outbox", "drafts"}) {
        const QDir d(folder + "/livesync-local/" + sub);
        for (const QString &n : d.entryList({"*.json"}, QDir::Files))
            all += QLatin1String(sub) + "/" + n + ": " + QString::fromUtf8(readAll(d.filePath(n))) + "\n";
    }
    return all + "state: " + QString::fromUtf8(readAll(folder + "/livesync-replica.json"));
}

// a window of device `w` types `text` into a document of its folder, under a lock
static bool typeInto(Win10 &w, const QString &folder, const QString &docId, const QString &text)
{
    QString err;
    auto p = Project::open(folder, &err, w.c->follower());
    if (!p) {
        std::printf("      (the project does not open: %s)\n", qPrintable(err));
        return false;
    }
    w.c->lock({"doc:" + docId});
    if (!waitFor([&] { return w.c->holds("doc:" + docId); }, 15000))
        return false;
    w.c->follower()->capture().setListener([c = w.c.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
    p->docs()->text(docId)->setPlainText(text);
    const bool ok = p->save(&err);
    if (!ok)
        std::printf("      (the text is not saved: %s)\n", qPrintable(err));
    waitFor([&] { return !w.c->busy(); }, 15000);
    return ok;
}

static void testFailover(const QString &tmp, const QString &app)
{
    std::printf("== three programs: the host is killed\n");
    if (app.isEmpty() || !QFileInfo::exists(app) || !net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(the program's file or the TLS pack is not here: the process checks are skipped)"));
        return;
    }
    Cluster c;
    check(makeCluster(tmp + "/fo", app, "Failover", c), QStringLiteral("three service processes run, each with its own data folder"));
    if (c.dev.size() < 3)
        return;
    ProcDev &A = c[0], &B = c[1], &C = c[2];
    Win10 wa, wb, wc;
    ServiceClient::Attached aa, ab, ac;
    check(wa.open(A, c.m.folder, &aa) && wb.open(B, c.replicaB, &ab) && wc.open(C, c.replicaC, &ac) && aa.host && !ab.host && !ac.host,
          QStringLiteral("a window of each: one hosts, two hold copies"), aa.code + ab.code + ac.code);
    check(waitFor([&] { return wb.c->replicaReady() && wc.c->replicaReady() && treeHash(c.replicaB) == treeHash(c.m.folder) && treeHash(c.replicaC) == treeHash(c.m.folder); }, 60000),
          QStringLiteral("both copies are complete"));
    // the clients do not know B's address; they have no discovery
    {
        Registry rc(C.lsdir);
        RegistryEntry e;
        rc.find(c.uuid, &e);
        check(e.lastPort == A.port, QStringLiteral("C knows only the host's address"));
    }
    wc.c->lock({"doc:" + c.m.ch1});
    check(waitFor([&] { return wc.c->holds("doc:" + c.m.ch1); }, 10000), QStringLiteral("C holds a lock when the host dies"));
    const QString lease0 = wc.c->heldLease("doc:" + c.m.ch1);
    waitFor([] { return false; }, 12000); // (the signed addresses pass round)
    wa.c->detach();
    wa.link->close();
    A.proc->kill();
    A.proc->waitForFinished(5000);
    QElapsedTimer since;
    since.start();
    check(waitFor([&] { return wb.c->isHost() && wb.c->epoch() == 2; }, 100000), QStringLiteral("the device next by priority hosts in epoch 2: it got the vote of the third device (no connection through the lost host)"),
          QStringLiteral("B host=%1 epoch=%2; C host=%3 epoch=%4 hostId=%5").arg(wb.c->isHost()).arg(wb.c->epoch()).arg(wc.c->isHost()).arg(wc.c->epoch()).arg(wc.c->hostDeviceId()));
    check(since.elapsed() >= 24000, QStringLiteral("... not before the host was out of contact for about half a minute"), QString::number(since.elapsed()));
    check(waitFor([&] { return wc.c->hostDeviceId() == B.id && wc.c->epoch() == 2 && wc.c->replicaReady() && wc.c->stateCode() == int(ShareState::UpToDate); }, 60000),
          QStringLiteral("the third device follows the new host"), QStringLiteral("host=%1 epoch=%2 state=%3").arg(wc.c->hostDeviceId()).arg(wc.c->epoch()).arg(wc.c->stateCode()));
    {
        Registry rc(C.lsdir);
        RegistryEntry e;
        rc.find(c.uuid, &e);
        // (every address of this computer is in B's message; which of them answers first is chance)
        const bool here = QHostAddress(e.lastAddress).isLoopback() || QNetworkInterface::allAddresses().contains(QHostAddress(e.lastAddress));
        check(here && e.lastPort == B.port, QStringLiteral("it found the new host by the address in the signed presence message (no discovery, no address given)"),
              QStringLiteral("%1:%2, B has %3").arg(e.lastAddress).arg(e.lastPort).arg(B.port));
    }
    check(waitFor([&] { return wc.c->holds("doc:" + c.m.ch1) && wc.c->heldEpoch("doc:" + c.m.ch1) == 2; }, 40000), QStringLiteral("C asked the new host for its lock again and holds it in epoch 2"));
    check(wc.c->heldLease("doc:" + c.m.ch1) != lease0, QStringLiteral("(a new lock: the table of a failover starts empty)"));
    check(typeInto(wc, c.replicaC, c.m.ch1, QStringLiteral("Written on the third device after the failover.")) &&
              waitFor([&] { return readAll(c.replicaB + "/content/" + c.m.ch1 + "/text.md").contains("after the failover"); }, 20000),
          QStringLiteral("a text typed under that lock reaches the new host's folder"));
    stopCluster(c);
}

static void testPartition(const QString &tmp, const QString &app)
{
    std::printf("== three programs: a partition with the old host alone, then the reunion and the handback\n");
    if (app.isEmpty() || !QFileInfo::exists(app) || !net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(the program's file or the TLS pack is not here: the process checks are skipped)"));
        return;
    }
    Cluster c;
    check(makeCluster(tmp + "/pa", app, "Partition", c), QStringLiteral("three service processes run"));
    if (c.dev.size() < 3)
        return;
    ProcDev &A = c[0], &B = c[1], &C = c[2];
    Win10 wa, wb, wc;
    check(wa.open(A, c.m.folder) && wb.open(B, c.replicaB) && wc.open(C, c.replicaC), QStringLiteral("a window of each"));
    check(waitFor([&] { return wb.c->replicaReady() && wc.c->replicaReady() && treeHash(c.replicaB) == treeHash(c.m.folder) && treeHash(c.replicaC) == treeHash(c.m.folder); }, 60000),
          QStringLiteral("both copies are complete"));
    waitFor([] { return false; }, 12000);
    auto block = [&](bool on) {
        const QStringList forA = {B.id + "\n" + C.id + "\n", A.id + "\n"};
        for (int i = 0; i < 3; ++i) {
            QFile f(c[i].lsdir + "/ls-block.txt");
            if (on && f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(forA.at(i == 0 ? 0 : 1).toUtf8());
            else if (!on)
                QFile::remove(f.fileName());
        }
    };
    block(true);
    QElapsedTimer since;
    since.start();
    // the old host keeps hosting its side; its window edits after the split
    check(waitFor([&] { return wa.c->isHost() && wb.c->stateCode() != int(ShareState::UpToDate) && wc.c->stateCode() != int(ShareState::UpToDate); }, 20000),
          QStringLiteral("the cut: A still hosts, B and C are not connected to it"));
    check(typeInto(wa, c.m.folder, c.m.ch2, QStringLiteral("Typed on the old host after the split.")) &&
              waitFor([&] { return readAll(c.m.folder + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"); }, 20000),
          QStringLiteral("the old host still accepts its own window's edit"));
    check(typeInto(wa, c.m.folder, c.m.ch1, QStringLiteral("Chapter one as the old host has it.")), QStringLiteral("... and one in a text that the other side changes, too"));
    wa.c->unlock({"doc:" + c.m.ch1, "doc:" + c.m.ch2}); // (as a window does when the writer goes elsewhere: what somebody writes in is waited for)
    check(waitFor([&] { return wb.c->isHost() && wb.c->epoch() == 2; }, 100000), QStringLiteral("the majority (B and C) elects B: epoch 2"));
    check(since.elapsed() >= 24000, QStringLiteral("... after about half a minute"), QString::number(since.elapsed()));
    check(waitFor([&] { return wc.c->hostDeviceId() == B.id && wc.c->epoch() == 2 && wc.c->replicaReady(); }, 60000), QStringLiteral("C follows B"));
    check(wa.c->isHost() && wa.c->epoch() == 1, QStringLiteral("the old host in the minority still hosts epoch 1 (it cannot reach a majority)"));
    check(typeInto(wc, c.replicaC, c.m.ch3, QStringLiteral("Typed on the third device in the new epoch.")) &&
              waitFor([&] { return readAll(c.replicaB + "/content/" + c.m.ch3 + "/text.md").contains("new epoch"); }, 20000),
          QStringLiteral("the new side works"), QStringLiteral("C holds=%1 host=%2 epoch=%3 state=%4").arg(wc.c->holds("doc:" + c.m.ch3)).arg(wc.c->hostDeviceId().left(4)).arg(wc.c->epoch()).arg(wc.c->stateCode()));
    check(typeInto(wc, c.replicaC, c.m.ch1, QStringLiteral("Chapter one as the third device has it.")) &&
              waitFor([&] { return readAll(c.replicaB + "/content/" + c.m.ch1 + "/text.md").contains("third device has it"); }, 20000),
          QStringLiteral("... also in the text that the old host changed"));
    wc.c->unlock({"doc:" + c.m.ch1, "doc:" + c.m.ch3});
    // the network is whole again
    block(false);
    QElapsedTimer healed;
    healed.start();
    check(waitFor([&] { return !wa.c->isHost() && wa.c->epoch() == 2 && wa.c->hostDeviceId() == B.id; }, 90000), QStringLiteral("reunion: the old host meets the newer epoch, stops hosting and follows"),
          QStringLiteral("A host=%1 epoch=%2").arg(wa.c->isHost()).arg(wa.c->epoch()));
    check(waitFor([&] { return treeHash(c.m.folder) == treeHash(c.replicaB) && treeHash(c.replicaC) == treeHash(c.replicaB); }, 60000), QStringLiteral("all three folders are equal again"),
          "A-B " + treeDiff(c.m.folder, c.replicaB) + " C-B " + treeDiff(c.replicaC, c.replicaB) + QStringLiteral(" A state=%1 ready=%2").arg(wa.c->stateCode()).arg(wa.c->replicaReady()));
    // (0.111.0: what only one side changed is taken over; before, all that the old host had written since the split became recovery drafts)
    check(readAll(c.replicaB + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"), QStringLiteral("what only the old host changed is in the project"));
    check(readAll(c.m.folder + "/content/" + c.m.ch3 + "/text.md").contains("new epoch"), QStringLiteral("and the old host has the new side's edit"));
    const QList<Conflict> asked = questionsIn(c.replicaC);
    QByteArray other;
    check(asked.size() == 1 && asked.value(0).doc == c.m.ch1 && readOther(c.replicaC, asked.value(0), &other), QStringLiteral("one question, about the text that both sides changed"),
          QString::number(asked.size()));
    const QByteArray stands = readAll(c.replicaC + "/content/" + c.m.ch1 + "/text.md");
    check((stands + other).contains("old host has it") && (stands + other).contains("third device has it") && stands != other,
          QStringLiteral("... and it has both versions, one of them stands in the project"), QString::fromUtf8(stands + " / " + other));
    check(RecoveryDrafts(c.m.folder + "/livesync-local").list().isEmpty(), QStringLiteral("no recovery draft was made"));
    // the handback to the highest priority device after a minute in step
    check(waitFor([&] { return wa.c->isHost() && wa.c->epoch() == 3; }, 150000), QStringLiteral("the original host takes its hosting back (epoch 3)"),
          QStringLiteral("A host=%1 epoch=%2 state=%3; B host=%4 epoch=%5").arg(wa.c->isHost()).arg(wa.c->epoch()).arg(wa.c->stateCode()).arg(wb.c->isHost()).arg(wb.c->epoch()));
    check(healed.elapsed() >= 55000, QStringLiteral("... not before it had been in step for a minute"), QString::number(healed.elapsed()));
    check(waitFor([&] { return wb.c->hostDeviceId() == A.id && wc.c->hostDeviceId() == A.id && wb.c->epoch() == 3 && wc.c->epoch() == 3; }, 60000), QStringLiteral("the other two follow it"));
    stopCluster(c);
}

// a device's program is started again (after a crash or to give it a test switch); false when it does not come up
static bool restartProc(Cluster &c, ProcDev &d, const QList<QPair<QString, QString>> &extra = {})
{
    if (d.proc && d.proc->state() != QProcess::NotRunning) {
        d.proc->kill();
        d.proc->waitForFinished(5000);
    }
    startProc(d, c.app, 600000, QString(), extra);
    return waitFor([&] { return LocalServer::isServed(nameOf(d), 100); }, 30000);
}

static bool died(ProcDev &d, int ms)
{
    return waitFor([&] { return d.proc->state() == QProcess::NotRunning; }, ms);
}

static void testHandover(const QString &tmp, const QString &app)
{
    std::printf("== three programs: a planned hand-over while an editor holds a lock, then the next target crashes\n");
    if (app.isEmpty() || !QFileInfo::exists(app) || !net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(the program's file or the TLS pack is not here: the process checks are skipped)"));
        return;
    }
    Cluster c;
    check(makeCluster(tmp + "/ho", app, "Handover", c), QStringLiteral("three service processes run"));
    if (c.dev.size() < 3)
        return;
    ProcDev &A = c[0], &B = c[1], &C = c[2];
    const QString r1 = "doc:" + c.m.ch1;
    Win10 wa, wb, wc;
    check(wa.open(A, c.m.folder) && wb.open(B, c.replicaB) && wc.open(C, c.replicaC), QStringLiteral("a window of each"));
    check(waitFor([&] { return wb.c->replicaReady() && wc.c->replicaReady() && treeHash(c.replicaB) == treeHash(c.m.folder) && treeHash(c.replicaC) == treeHash(c.m.folder); }, 60000),
          QStringLiteral("both copies are complete"));
    wc.c->lock({r1});
    check(waitFor([&] { return wc.c->holds(r1); }, 10000), QStringLiteral("C's window holds the lock of chapter one"));
    const QString lease1 = wc.c->heldLease(r1);
    waitFor([] { return false; }, 8000); // (the signed addresses pass round)
    wa.c->transferHosting(B.id);
    check(waitFor([&] { return wb.c->isHost() && wb.c->epoch() == 2 && !wa.c->isHost(); }, 40000), QStringLiteral("the host hands over to B: B hosts epoch 2"),
          QStringLiteral("A host=%1 epoch=%2; B host=%3 epoch=%4").arg(wa.c->isHost()).arg(wa.c->epoch()).arg(wb.c->isHost()).arg(wb.c->epoch()));
    check(waitFor([&] { return wc.c->hostDeviceId() == B.id && wc.c->epoch() == 2 && wc.c->stateCode() == int(ShareState::UpToDate); }, 40000),
          QStringLiteral("C follows the new host"));
    check(waitFor([&] { return wc.c->holds(r1) && wc.c->heldEpoch(r1) == 2; }, 20000) && wc.c->heldLease(r1) == lease1,
          QStringLiteral("C's lock went along: the same lease, now in epoch 2 (no new request)"),
          QStringLiteral("holds=%1 epoch=%2 lease %3 / %4").arg(wc.c->holds(r1)).arg(wc.c->heldEpoch(r1)).arg(wc.c->heldLease(r1), lease1));
    QStringList deniedA;
    QObject::connect(wa.c.get(), &ServiceClient::lockDenied, wa.c.get(), [&](const QString &r, const QString &, const QString &reason) { deniedA << r + "|" + reason; });
    waitFor([&] { return wa.c->hostDeviceId() == B.id && wa.c->stateCode() == int(ShareState::UpToDate); }, 30000);
    wa.c->lock({r1});
    check(waitFor([&] { return !deniedA.isEmpty(); }, 10000) && deniedA.first().contains("LOCK_HELD") && !wa.c->holds(r1),
          QStringLiteral("the old host's window cannot take that document: it is held"), deniedA.join(','));
    check(typeInto(wc, c.replicaC, c.m.ch1, QStringLiteral("Typed under the lock that went along.")) &&
              waitFor([&] { return readAll(c.replicaB + "/content/" + c.m.ch1 + "/text.md").contains("lock that went along"); }, 20000),
          QStringLiteral("what C types under that lock reaches the new host's folder"), waitingAt(c.replicaC) + QStringLiteral(" window: busy %1 refused %2 unsent %3 error '%4' holds %5").arg(wc.c->busy()).arg(wc.c->isRefused()).arg(wc.c->follower()->hasUnsent()).arg(wc.c->lastError()).arg(wc.c->holds(r1)));

    // the next hand-over (back to A): A dies right after it stored that it hosts, before it started hosting
    wa.c->detach();
    wa.link->close();
    check(restartProc(c, A, {{"QB_LS_KILL_AT", "target-active-persisted"}}), QStringLiteral("(A's program is started again with a crash switch)"));
    Win10 wa2;
    check(wa2.open(A, c.m.folder) &&
              waitFor([&] { return wa2.c->hostDeviceId() == B.id && wa2.c->epoch() == 2 && wa2.c->replicaReady() && wa2.c->stateCode() == int(ShareState::UpToDate); }, 40000),
          QStringLiteral("A follows B again"));
    waitFor([] { return false; }, 4000);
    wa2.link->close();
    wb.c->transferHosting(A.id);
    check(died(A, 40000), QStringLiteral("the target crashes after it stored that it hosts epoch 3"));
    check(restartProc(c, A), QStringLiteral("(A's program is started again)"));
    Win10 wa3;
    const bool opened3 = wa3.open(A, c.m.folder); // (before the check: its detail reads the window)
    check(opened3 && waitFor([&] { return wa3.c->isHost() && wa3.c->epoch() == 3; }, 30000), QStringLiteral("restarted, it hosts epoch 3 (its stored proof holds)"),
          QStringLiteral("A host=%1 epoch=%2").arg(wa3.c->isHost()).arg(wa3.c->epoch()));
    check(waitFor([&] { return wb.c->hostDeviceId() == A.id && wc.c->hostDeviceId() == A.id && wb.c->epoch() == 3 && wc.c->epoch() == 3 && wc.c->stateCode() == int(ShareState::UpToDate); }, 60000),
          QStringLiteral("the other two follow it"));
    check(waitFor([&] { return wc.c->holds(r1) && wc.c->heldEpoch(r1) == 3; }, 30000),
          QStringLiteral("the lock table was lost with the crash: C asked for its lock again and holds it in epoch 3"),
          QStringLiteral("holds=%1 epoch=%2").arg(wc.c->holds(r1)).arg(wc.c->heldEpoch(r1)));
    check(typeInto(wc, c.replicaC, c.m.ch1, QStringLiteral("Typed after the crash of the target.")) &&
              waitFor([&] { return readAll(c.m.folder + "/content/" + c.m.ch1 + "/text.md").contains("crash of the target"); }, 20000),
          QStringLiteral("what C types then reaches the restarted host's folder"));
    check(waitFor([&] { return treeHash(c.m.folder) == treeHash(c.replicaB) && treeHash(c.replicaC) == treeHash(c.m.folder); }, 30000), QStringLiteral("all three folders are equal"),
          "A-B " + treeDiff(c.m.folder, c.replicaB) + " A-C " + treeDiff(c.m.folder, c.replicaC));
    stopCluster(c);
}

static void testReunionCrash(const QString &tmp, const QString &app)
{
    std::printf("== three programs: the old host crashes during the reunion (before and after it stored the new epoch)\n");
    if (app.isEmpty() || !QFileInfo::exists(app) || !net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(the program's file or the TLS pack is not here: the process checks are skipped)"));
        return;
    }
    Cluster c;
    check(makeCluster(tmp + "/rc", app, "Reunion", c, {{"QB_LS_KILL_AT", "adopt-drafted"}}), QStringLiteral("three service processes run (the host's with a crash switch)"));
    if (c.dev.size() < 3)
        return;
    ProcDev &A = c[0], &B = c[1], &C = c[2];
    Win10 wa, wb, wc;
    check(wa.open(A, c.m.folder) && wb.open(B, c.replicaB) && wc.open(C, c.replicaC), QStringLiteral("a window of each"));
    check(waitFor([&] { return wb.c->replicaReady() && wc.c->replicaReady() && treeHash(c.replicaB) == treeHash(c.m.folder) && treeHash(c.replicaC) == treeHash(c.m.folder); }, 60000),
          QStringLiteral("both copies are complete"));
    waitFor([] { return false; }, 12000);
    auto block = [&](bool on) {
        const QStringList forA = {B.id + "\n" + C.id + "\n", A.id + "\n"};
        for (int i = 0; i < 3; ++i) {
            QFile f(c[i].lsdir + "/ls-block.txt");
            if (on && f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                f.write(forA.at(i == 0 ? 0 : 1).toUtf8());
            else if (!on)
                QFile::remove(f.fileName());
        }
    };
    block(true);
    // (the cut takes effect at the services' next turn: only then is an edit one made after the split)
    check(waitFor([&] { return wa.c->isHost() && wb.c->stateCode() != int(ShareState::UpToDate) && wc.c->stateCode() != int(ShareState::UpToDate); }, 20000),
          QStringLiteral("the cut: A still hosts, B and C are not connected to it"));
    check(typeInto(wa, c.m.folder, c.m.ch2, QStringLiteral("Typed on the old host after the split.")) &&
              waitFor([&] { return readAll(c.m.folder + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"); }, 20000),
          QStringLiteral("the old host accepts its own window's edit after the split"));
    check(waitFor([&] { return wb.c->isHost() && wb.c->epoch() == 2 && wc.c->hostDeviceId() == B.id && wc.c->epoch() == 2; }, 100000), QStringLiteral("B and C elect B (epoch 2)"));
    wa.c->detach();
    wa.link->close();
    block(false);
    check(died(A, 60000), QStringLiteral("at the reunion the old host crashes before it stored the new epoch"));
    check(readAll(c.m.folder + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"), QStringLiteral("its folder has the edit"));
    check(restartProc(c, A, {{"QB_LS_KILL_AT", "adopt-persisted"}}) && died(A, 60000),
          QStringLiteral("restarted, it hosts epoch 1 again until it meets the newer epoch, and crashes after it stored it"));
    check(readAll(c.m.folder + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"), QStringLiteral("... and has it still"));
    check(restartProc(c, A), QStringLiteral("(A's program is started again)"));
    Win10 wa2;
    const bool opened2 = wa2.open(A, c.m.folder);
    check(opened2 && waitFor([&] { return !wa2.c->isHost() && wa2.c->epoch() == 2 && wa2.c->hostDeviceId() == B.id; }, 30000),
          QStringLiteral("restarted again, it follows the new host and never hosts epoch 1 again"),
          QStringLiteral("A host=%1 epoch=%2").arg(wa2.c->isHost()).arg(wa2.c->epoch()) + " " + wa2.how);
    check(waitFor([&] { return wa2.c->replicaReady() && treeHash(c.m.folder) == treeHash(c.replicaB); }, 60000), QStringLiteral("both folders are equal"),
          "A-B " + treeDiff(c.m.folder, c.replicaB));
    check(waitFor([&] { return readAll(c.replicaB + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split")
                               && readAll(c.m.folder + "/content/" + c.m.ch2 + "/text.md").contains("old host after the split"); }, 30000),
          QStringLiteral("the edit after the split is in the project of both"));
    check(questionsIn(c.replicaB).isEmpty() && RecoveryDrafts(c.m.folder + "/livesync-local").list().isEmpty(), QStringLiteral("... without a question and without a draft"));
    stopCluster(c);
}

// 0.111.0: a device was removed on one side only, and the two are paired again: from either side, with or without a project that they
// share. (Before, the side that still knew the other one took it for the paired device, or the member of the project, that it had
// been: no digits came, and after ten seconds the pairing had failed.)
static void testPairAgain(const QString &tmp)
{
    std::printf("== a pairing that was removed on one device only\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    int n = 0;
    for (const bool shared : {false, true})
        for (const char *removedBy : {"the host", "the other device", "both", "nobody"})
            for (const bool hostDials : {true, false}) {
                const QString dir = tmp + "/again" + QString::number(++n), by = QLatin1String(removedBy);
                const QString what = QStringLiteral("%1, removed by %2, paired again from %3")
                                         .arg(shared ? QStringLiteral("a shared project") : QStringLiteral("no project"), by,
                                              hostDials ? QStringLiteral("the host") : QStringLiteral("the other device"));
                auto H = makeDev(dir, "Hosty"), B = makeDev(dir, "Bee");
                if (!pair(*H, *B)) {
                    check(false, QStringLiteral("(two devices are paired)"), what);
                    continue;
                }
                H->svc->closePairing();
                QString uuid, err;
                auto together = [&] {
                    ClientSession *c = B->svc->clientSession(uuid);
                    return joinedAt(*H, uuid, B->deviceId()) && c && c->state() == ClientSession::State::Ready && c->replicaReady();
                };
                if (shared) {
                    uuid = H->svc->shareProject(makeProject(dir + "/proj", "Again").folder, &err);
                    waitFor([&] { return H->svc->clientSession(uuid) && H->svc->clientSession(uuid)->state() == ClientSession::State::Ready; });
                    H->svc->setAccess(uuid, B->deviceId(), Role::Editor);
                    B->svc->joinProject(H->deviceId(), uuid, "Again", "127.0.0.1", H->svc->port(), &err);
                    if (!waitFor(together)) {
                        check(false, QStringLiteral("(the project is shared)"), what + ": " + err);
                        continue;
                    }
                }
                const QByteArray oldKey = H->svc->peers()->peers().value(0).discoveryKey;
                if (by == QLatin1String("the host") || by == QLatin1String("both"))
                    H->svc->removeDevice(B->deviceId());
                if (by == QLatin1String("the other device") || by == QLatin1String("both"))
                    B->svc->removeDevice(H->deviceId());
                waitFor([] { return false; }, 300);
                Dev &window = hostDials ? *B : *H, &dials = hostDials ? *H : *B;
                const bool again = pair(window, dials);
                window.svc->closePairing();
                const QList<net::PeerRecord> atH = H->svc->peers()->peers(), atB = B->svc->peers()->peers();
                check(again && atH.size() == 1 && atB.size() == 1 && atH.first().pin == B->id->pin() && atB.first().pin == H->id->pin(), what);
                check(again && atH.first().discoveryKey != oldKey && atH.first().discoveryKey == atB.first().myKey && atH.first().myKey == atB.first().discoveryKey,
                      QStringLiteral("... with new keys, the same on both"));
                if (shared) {
                    if (H->svc->peers()->contains(B->id->pin()))
                        H->svc->setAccess(uuid, B->deviceId(), Role::Editor); // (removing it on the host took its access away)
                    check(waitFor(together, 20000), QStringLiteral("... and the shared project is connected again"));
                }
                H->svc->stop();
                B->svc->stop();
            }
    // the window is what lets a device in: without it, a device that is still known gets no pairing either
    {
        auto H = makeDev(tmp + "/shut", "Hosty"), B = makeDev(tmp + "/shut", "Bee");
        const bool first = pair(*H, *B);
        H->svc->closePairing();
        B->svc->removeDevice(H->deviceId());
        bool ended = false, ok = true;
        QObject::connect(B->svc.get(), &Service::pairingFinished, B->svc.get(), [&](bool good, const QString &) { ended = true; ok = good; });
        B->svc->pairWith("127.0.0.1", H->svc->port());
        check(first && waitFor([&] { return ended; }, 12000) && !ok && B->svc->peers()->peers().isEmpty(),
              QStringLiteral("with the window closed a device that is still known gets no new pairing"));
    }
}

// 0.111.0: a window that connects in the moment in which the service begins to listen gets its answer. (On Windows QLocalServer::listen takes
// such a connection in and tells of it itself; the service heard that only when it had returned, and the window waited in vain.)
static void testAtStart(const QString &tmp)
{
    std::printf("== a window that connects while the service starts\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        return;
    auto answered = [](const QString &name, const std::function<void()> &begin) {
        std::atomic<bool> connected{false}, answer{false}, up{false};
        std::unique_ptr<QThread> window(QThread::create([&, name] {
            QLocalSocket s;
            QElapsedTimer t;
            t.start();
            up = true;
            while (t.elapsed() < 15000 && s.state() != QLocalSocket::ConnectedState) { // (without a pause: the first moment is the one that counts)
                s.connectToServer(name);
                if (s.state() != QLocalSocket::ConnectedState)
                    s.waitForConnected(1);
            }
            connected = s.state() == QLocalSocket::ConnectedState;
            s.write(net::encodeFrame(net::Frame::json(local::msg(local::ATTACH, {{"id", "at-start"}, {"folder", "/no/such/project"}}))));
            s.flush();
            net::FrameReader reader;
            t.restart();
            while (connected && !answer && t.elapsed() < 5000 && s.state() == QLocalSocket::ConnectedState) {
                s.waitForReadyRead(50);
                for (const net::Frame &f : reader.feed(s.readAll()))
                    if (f.object().value(QStringLiteral("re")).toString() == QLatin1String("at-start"))
                        answer = true;
            }
        }));
        window->start();
        waitFor([&] { return bool(up); }, 5000);
        begin();
        waitFor([&] { return window->isFinished(); }, 25000);
        window->wait();
        return QStringLiteral("%1%2").arg(connected ? QString() : QStringLiteral("not connected ")).arg(answer ? QStringLiteral("answered") : QStringLiteral("no answer"));
    };
    QStringList got;
    for (int i = 0; i < 10; ++i) {
        const QString name = QStringLiteral("Start%1").arg(i);
        std::unique_ptr<Dev> d;
        got << answered("qb-ls10-" + name + "-" + QString::number(QCoreApplication::applicationPid()), [&] { d = makeDev(tmp + "/start", name, true); });
    }
    check(got.count(QStringLiteral("answered")) == 10, QStringLiteral("a window that connects in that moment is answered (10 starts)"), got.join(", "));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1"); // (AU-15) a service process ends at once with the switch off; these suites have no settings of their own
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QGuiApplication app(argc, argv);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    const QString program = qbtest::program();
    const QStringList only = qEnvironmentVariable("QB_LS10_PART").split(QLatin1Char(','), Qt::SkipEmptyParts); // (one part or several)
    auto want = [&](const char *n) { return only.isEmpty() || only.contains(QLatin1String(n)); };
    if (want("mesh"))
        testMesh(tmp);
    if (want("names"))
        testNames(tmp);
    if (want("locks"))
        testLocks(tmp);
    if (want("left"))
        testLeftWindow(tmp);
    if (want("revoke"))
        testRevoke(tmp);
    if (want("firstcall"))
        testFirstCall(tmp);
    if (want("pairagain"))
        testPairAgain(tmp);
    if (want("atstart"))
        testAtStart(tmp);
    if (want("joinpath"))
        testJoinPath(tmp);
    if (want("stopshare"))
        testStopShare(tmp);
    if (want("failover"))
        testFailover(tmp, program);
    if (want("partition"))
        testPartition(tmp, program);
    if (want("handover"))
        testHandover(tmp, program);
    if (want("crash"))
        testReunionCrash(tmp, program);
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures); // (the runner reads a line that starts with "<n> failure(s)")
    return failures;
}
