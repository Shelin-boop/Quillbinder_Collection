// Live Sync between two machines (1.0 process, card L): two devices in two processes, each with its own service, its own
// device key and its own folders, talking only over the network: pairing, sharing, joining and editing in both directions
// (first this device hosts and the far one joins, then the far one hosts and this one joins). It checks that two builds of
// Quillbinder, for example the Linux program and the Android app, speak the same Live Sync protocol. 1.0 (card N3): then the
// same over the internet: both online at a test relay (engines/qbwan/testrelay), each joining a project of the other by the
// other's endpoint only, edits both ways and Stop Sharing.
//
// This process is the conductor: it runs its own device, makes the checks and tells the far device what to do through a
// small control connection (one JSON object per line). The far device is this same suite started with QB_LSX_ROLE=remote:
// it runs a device and answers the conductor's orders; it checks nothing itself.
//
//   ./qb_lsx_tests /tmp/shots
//       (the Linux full test) the far device is this suite as a second process on this machine (127.0.0.1)
//   QB_LSX_ROLE=conductor ./qb_lsx_tests /tmp/shots
//       the far device is started elsewhere (packaging/android/android-lsx.sh: an emulated tablet); the switches:
//         QB_LSX_CONTROL_PORT   where this process waits for the far device's control connection (127.0.0.1)
//         QB_LSX_PORT           this device's Live Sync port (127.0.0.1)
//         QB_LSX_SELF_FOR_FAR   the address under which the far device reaches this machine (the emulator: 10.0.2.2)
//         QB_LSX_FAR_PORT       the Live Sync port the far device listens on (on its own machine)
//         QB_LSX_FAR            host:port under which this machine reaches that port (adb forward: 127.0.0.1:<port>)
//         QB_LSX_WAIT           seconds to wait for the far device's control connection (default 60; 600 for a tablet)
//         QB_WAN_TEST_RELAY     the test relay's line (as wan1); without it the Linux full test starts its own relay
//         QB_LSX_RELAY_HOST     the relay's address for this machine when the line names the far device's (10.0.2.2)
//   QB_LSX_ROLE=remote QB_LSX_CONTROL=<host>:<port> ./qb_lsx_tests /tmp/shots
//       the far device
// Exit code = number of failed checks.
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/WanEngine.h"
#include "core/collab/WanNode.h"
#include "core/collab/ClientSession.h"
#include "core/collab/HostSession.h"
#include "core/collab/Manifest.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QSysInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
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

static QString envOr(const char *name, const QString &fallback)
{
    const QString v = qEnvironmentVariable(name);
    return v.isEmpty() ? fallback : v;
}

static QString treeHash(const QString &folder)
{
    Manifest m;
    Manifest::scan(folder, QString(), {}, &m);
    return m.stateHash();
}

static QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static QString textPath(const QString &folder, const QString &docId)
{
    return folder + QStringLiteral("/content/") + docId + QStringLiteral("/text.md");
}

// ------------------------------------------------------------------------------------------------ one device

struct Win { // a window of the device's own service: a follower project and its client
    std::unique_ptr<ServiceClient> client;
    std::unique_ptr<Project> project;
    QString error;
    QStringList heard; // the files that other devices changed, as this window was told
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
        // (0.111.0) as the program's window does: a change made here counts as made after what the window has taken in
        QObject::connect(client.get(), &ServiceClient::eventApplied, client.get(),
                         [this](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths) {
                             takeIn(project.get(), client.get(), own, ops, paths);
                             if (!own)
                                 heard << paths;
                         });
        client->follower()->capture().setListener([c = client.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        return true;
    }
    bool lock(const QString &docId)
    {
        client->lock({QStringLiteral("doc:") + docId});
        return waitFor([&] { return client->holds(QStringLiteral("doc:") + docId); }, 20000);
    }
    bool setText(const QString &docId, const QString &text)
    {
        project->docs()->text(docId)->setPlainText(text);
        QString err;
        return project->save(&err);
    }
    // item 170: a writing tool's data (ToolHost::setProjectData's file, a sticky note) written or removed as the program does it
    bool setToolData(const QString &name, const QByteArray &json)
    {
        const QString path = project->folderPath() + QStringLiteral("/tooldata/sticky-notes/") + name + QStringLiteral(".json");
        QDir().mkpath(QFileInfo(path).absolutePath());
        QString err;
        const bool ok = json.isEmpty() ? safesave::removeFile(path) : safesave::writeFile(path, json, &err);
        if (!ok)
            error = err.isEmpty() ? QStringLiteral("not removed") : err;
        client->follower()->capture().flush();
        return ok;
    }
};

struct Device {
    QString name, dir;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QMap<QString, std::shared_ptr<Win>> wins; // by folder
    QString code, why;                         // the last pairing code; the pairing's end
    bool finished = false, paired = false;
    QString error;

    bool start(const QString &tmp, const QString &deviceName, const QHostAddress &address, quint16 port)
    {
        name = deviceName;
        dir = tmp + QStringLiteral("/") + deviceName;
        id = net::DeviceIdentity::createEphemeral(deviceName, &error);
        if (!id)
            return false;
        Service::Config cfg;
        cfg.dir = dir;
        cfg.identity = id.get();
        cfg.deviceName = deviceName;
        cfg.address = address;
        cfg.port = port;
        cfg.discovery = false;
        cfg.localSocket = false;
        svc = std::make_unique<Service>(cfg);
        QObject::connect(svc.get(), &Service::pairingCodeReady, svc.get(), [this](const QString &c, const QString &, bool) { code = c; });
        QObject::connect(svc.get(), &Service::pairingFinished, svc.get(), [this](bool ok, const QString &r) {
            finished = true;
            paired = ok;
            why = r;
        });
        return svc->start(&error);
    }
    Win *win(const QString &folder)
    {
        auto it = wins.find(folder);
        if (it != wins.end())
            return it->get();
        auto w = std::make_shared<Win>();
        if (!w->open(*svc, folder)) {
            error = w->error;
            return nullptr;
        }
        wins.insert(folder, w);
        return w.get();
    }
    bool ready(const QString &uuid) const
    {
        ClientSession *s = svc->clientSession(uuid);
        return s && s->state() == ClientSession::State::Ready;
    }
    QString stateText(const QString &uuid) const
    {
        ClientSession *s = svc->clientSession(uuid);
        return s ? QString::number(int(s->state())) : QStringLiteral("no session");
    }
};

struct Made {
    QString folder, ch1, ch2;
};

// a project with two chapters, saved and closed
static Made makeProject(const QString &parent, const QString &name)
{
    Made m;
    QString err;
    QDir().mkpath(parent);
    auto p = Project::create(parent, name, &err);
    if (!p)
        return m;
    BinderModel *model = p->model();
    BinderItem *a = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    BinderItem *b = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"));
    m.ch1 = a->id;
    m.ch2 = b->id;
    p->docs()->text(a->id)->setPlainText(QStringLiteral("The first chapter has some words in it."));
    p->docs()->text(b->id)->setPlainText(QStringLiteral("The second chapter."));
    p->save(&err);
    m.folder = p->folderPath();
    return m;
}

// ------------------------------------------------------------------------------------------------ the far device

// one order of the conductor, answered with one object; "ok": false with "why" when it could not be done
static QJsonObject obey(Device &d, const QString &tmp, const QJsonObject &o, bool *quit)
{
    const QString cmd = o.value(QStringLiteral("cmd")).toString();
    QJsonObject r{{QStringLiteral("ok"), true}};
    auto fail = [&](const QString &why) {
        r.insert(QStringLiteral("ok"), false);
        r.insert(QStringLiteral("why"), why);
        return r;
    };
    if (cmd == QLatin1String("hello")) {
        if (!d.svc && !d.start(tmp, o.value(QStringLiteral("name")).toString(), QHostAddress::AnyIPv4, quint16(o.value(QStringLiteral("port")).toInt())))
            return fail(QStringLiteral("the service does not start: ") + d.error);
        r.insert(QStringLiteral("device"), d.id->deviceId());
        r.insert(QStringLiteral("port"), int(d.svc->port()));
        r.insert(QStringLiteral("system"), QSysInfo::productType() + QLatin1Char(' ') + QSysInfo::productVersion() + QLatin1Char(' ')
                                               + QSysInfo::currentCpuArchitecture() + QLatin1Char(' ') + QSysInfo::buildAbi());
        r.insert(QStringLiteral("tls"), net::TlsLink::available());
    } else if (!d.svc) {
        return fail(QStringLiteral("no service yet (hello first)"));
    } else if (cmd == QLatin1String("pairWith")) {
        d.code.clear();
        d.finished = d.paired = false;
        d.svc->pairWith(o.value(QStringLiteral("host")).toString(), quint16(o.value(QStringLiteral("port")).toInt()));
    } else if (cmd == QLatin1String("pairState")) {
        r.insert(QStringLiteral("code"), d.code);
        r.insert(QStringLiteral("finished"), d.finished);
        r.insert(QStringLiteral("paired"), d.paired);
        r.insert(QStringLiteral("reason"), d.why);
        r.insert(QStringLiteral("peers"), int(d.svc->peers()->peers().size()));
    } else if (cmd == QLatin1String("pairConfirm")) {
        d.svc->confirmPairing(o.value(QStringLiteral("match")).toBool());
    } else if (cmd == QLatin1String("make")) {
        const Made m = makeProject(tmp + QStringLiteral("/projects"), o.value(QStringLiteral("name")).toString());
        if (m.folder.isEmpty())
            return fail(QStringLiteral("the project could not be made"));
        r.insert(QStringLiteral("folder"), m.folder);
        r.insert(QStringLiteral("ch1"), m.ch1);
        r.insert(QStringLiteral("ch2"), m.ch2);
    } else if (cmd == QLatin1String("share")) {
        QString err;
        const QString uuid = d.svc->shareProject(o.value(QStringLiteral("folder")).toString(), &err);
        if (uuid.isEmpty())
            return fail(err);
        r.insert(QStringLiteral("uuid"), uuid);
    } else if (cmd == QLatin1String("access")) {
        d.svc->setAccess(o.value(QStringLiteral("uuid")).toString(), o.value(QStringLiteral("device")).toString(), Role::Editor);
    } else if (cmd == QLatin1String("join")) {
        QString err;
        const QString replica = d.svc->joinProject(o.value(QStringLiteral("host")).toString(), o.value(QStringLiteral("uuid")).toString(),
                                                   o.value(QStringLiteral("title")).toString(), o.value(QStringLiteral("address")).toString(),
                                                   quint16(o.value(QStringLiteral("port")).toInt()), &err);
        if (replica.isEmpty())
            return fail(err);
        r.insert(QStringLiteral("replica"), replica);
    } else if (cmd == QLatin1String("state")) {
        const QString uuid = o.value(QStringLiteral("uuid")).toString();
        r.insert(QStringLiteral("ready"), d.ready(uuid));
        r.insert(QStringLiteral("state"), d.stateText(uuid));
        r.insert(QStringLiteral("hosting"), d.svc->isHosting(uuid));
    } else if (cmd == QLatin1String("hash")) {
        r.insert(QStringLiteral("hash"), treeHash(o.value(QStringLiteral("folder")).toString()));
    } else if (cmd == QLatin1String("read")) {
        r.insert(QStringLiteral("text"), readText(o.value(QStringLiteral("path")).toString()));
    } else if (cmd == QLatin1String("write")) {
        const QString folder = o.value(QStringLiteral("folder")).toString(), doc = o.value(QStringLiteral("doc")).toString();
        Win *w = d.win(folder);
        if (!w)
            return fail(QStringLiteral("no window: ") + d.error);
        if (!w->lock(doc))
            return fail(QStringLiteral("the lock was not given"));
        if (!w->setText(doc, o.value(QStringLiteral("text")).toString()))
            return fail(QStringLiteral("the save failed"));
    } else if (cmd == QLatin1String("tooldata")) {
        Win *w = d.win(o.value(QStringLiteral("folder")).toString());
        if (!w)
            return fail(QStringLiteral("no window: ") + d.error);
        if (!w->setToolData(o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("json")).toString().toUtf8()))
            return fail(QStringLiteral("the tool's data was not written: ") + w->error);
    } else if (cmd == QLatin1String("wan")) {
        // 1.0 (card N3): over the internet through the conductor's relay (its line), with a new internet key
        if (!qEnvironmentVariableIsSet("QB_WAN_LIB"))
            qputenv("QB_WAN_LIB", QB_TEST_QBWAN_DIR "/lib/libqbwan.so");
        QString err;
        if (!wan::Engine::instance().ensureLoaded(&err))
            return fail(QStringLiteral("libqbwan: ") + err);
        const QJsonObject rl = QJsonDocument::fromJson(o.value(QStringLiteral("relay")).toString().toUtf8()).object();
        Service::WanConfig c;
        c.on = true;
        c.key = QByteArray(32, '\0');
        wan::Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(c.key.data()));
        c.server.host = QUrl(rl.value(QStringLiteral("url")).toString()).host();
        c.server.port = QUrl(rl.value(QStringLiteral("url")).toString()).port();
        c.server.pin = rl.value(QStringLiteral("pin")).toString();
        c.server.secret = rl.value(QStringLiteral("secret")).toString();
        c.server.quicPort = rl.value(QStringLiteral("quic_port")).toInt();
        if (!d.svc->setWan(c, &err))
            return fail(QStringLiteral("WAN does not start: ") + err);
        d.svc->setWanOnlyForTest(true); // (from now on only over the internet, though the two can reach each other's port)
        r.insert(QStringLiteral("id"), d.svc->wanState().id);
    } else if (cmd == QLatin1String("wanState")) {
        const Service::WanState w = d.svc->wanState();
        r.insert(QStringLiteral("relay"), w.relay);
        r.insert(QStringLiteral("text"), w.relayText);
        r.insert(QStringLiteral("link"), d.svc->hostLinkAddress(o.value(QStringLiteral("uuid")).toString()));
    } else if (cmd == QLatin1String("stopSharing")) {
        QString err;
        if (!d.svc->stopSharing(o.value(QStringLiteral("uuid")).toString(), &err))
            return fail(err);
    } else if (cmd == QLatin1String("quit")) {
        *quit = true;
    } else {
        return fail(QStringLiteral("unknown order ") + cmd);
    }
    return r;
}

static int runRemote(const QString &tmp)
{
    const QString control = qEnvironmentVariable("QB_LSX_CONTROL");
    const int colon = control.lastIndexOf(QLatin1Char(':'));
    if (colon < 1) {
        std::printf("FAIL  the far device needs QB_LSX_CONTROL=<host>:<port>\n");
        return 1;
    }
    std::printf("far device: %s %s %s, control %s\n", qPrintable(QSysInfo::productType()), qPrintable(QSysInfo::productVersion()),
                qPrintable(QSysInfo::currentCpuArchitecture()), qPrintable(control));
    std::fflush(stdout);
    Device d;
    QTcpSocket sock;
    // the conductor may start a little after this process (a tablet starts its app first): try for two minutes
    QElapsedTimer t;
    t.start();
    while (sock.state() != QAbstractSocket::ConnectedState && t.elapsed() < 120000) {
        sock.abort();
        sock.connectToHost(control.left(colon), quint16(control.mid(colon + 1).toUInt()));
        if (!sock.waitForConnected(3000))
            waitFor([] { return false; }, 1000);
    }
    if (sock.state() != QAbstractSocket::ConnectedState) {
        std::printf("FAIL  no control connection to %s: %s\n", qPrintable(control), qPrintable(sock.errorString()));
        return 1;
    }
    bool quit = false, lost = false;
    QByteArray buf;
    QObject::connect(&sock, &QTcpSocket::disconnected, &sock, [&] { lost = true; });
    int orders = 0;
    while (!quit && !lost) {
        waitFor([&] { return sock.canReadLine() || lost; }, 1000);
        while (sock.canReadLine() && !quit) {
            const QJsonObject o = QJsonDocument::fromJson(sock.readLine()).object();
            const QJsonObject r = obey(d, tmp, o, &quit);
            ++orders;
            if (!r.value(QStringLiteral("ok")).toBool())
                std::printf("  order %s: %s\n", qPrintable(o.value(QStringLiteral("cmd")).toString()), qPrintable(r.value(QStringLiteral("why")).toString()));
            sock.write(QJsonDocument(r).toJson(QJsonDocument::Compact) + '\n');
            sock.flush();
        }
    }
    sock.waitForBytesWritten(2000);
    std::printf("far device: %d orders, %s\n", orders, quit ? "told to end" : "the control connection ended");
    d.wins.clear();
    if (d.svc)
        d.svc->stop();
    std::printf("\n%d failure(s)\n", quit ? 0 : 1);
    return quit ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------ the conductor

struct Far {
    QTcpSocket *sock = nullptr;
    QString lastError;
    QJsonObject call(const QJsonObject &o, int ms = 60000)
    {
        if (!sock || sock->state() != QAbstractSocket::ConnectedState) {
            lastError = QStringLiteral("no control connection");
            return {};
        }
        sock->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
        sock->flush();
        if (!waitFor([&] { return sock->canReadLine() || sock->state() != QAbstractSocket::ConnectedState; }, ms) || !sock->canReadLine()) {
            lastError = QStringLiteral("no answer to ") + o.value(QStringLiteral("cmd")).toString();
            return {};
        }
        const QJsonObject r = QJsonDocument::fromJson(sock->readLine()).object();
        lastError = r.value(QStringLiteral("why")).toString();
        return r;
    }
    bool ok(const QJsonObject &o, int ms = 60000) { return call(o, ms).value(QStringLiteral("ok")).toBool(); }
};

static QJsonObject order(const char *cmd, std::initializer_list<QPair<QString, QJsonValue>> args = {})
{
    QJsonObject o{{QStringLiteral("cmd"), QString::fromLatin1(cmd)}};
    for (const auto &a : args)
        o.insert(a.first, a.second);
    return o;
}

static int runConductor(const QString &tmp, bool local)
{
    const quint16 controlPort = quint16(envOr("QB_LSX_CONTROL_PORT", QStringLiteral("0")).toUInt());
    const quint16 ownPort = quint16(envOr("QB_LSX_PORT", QStringLiteral("0")).toUInt());
    const QString selfForFar = envOr("QB_LSX_SELF_FOR_FAR", QStringLiteral("127.0.0.1"));
    const int farListen = envOr("QB_LSX_FAR_PORT", QStringLiteral("0")).toInt();
    const int waitS = envOr("QB_LSX_WAIT", local ? QStringLiteral("60") : QStringLiteral("600")).toInt();

    std::printf("== the two devices\n");
    QTcpServer control;
    check(control.listen(QHostAddress::LocalHost, controlPort), QStringLiteral("the control port is open"), control.errorString());
    std::unique_ptr<QProcess> child;
    if (local) {
        child = std::make_unique<QProcess>();
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QB_LSX_ROLE"), QStringLiteral("remote"));
        env.insert(QStringLiteral("QB_LSX_CONTROL"), QStringLiteral("127.0.0.1:") + QString::number(control.serverPort()));
        child->setProcessEnvironment(env);
        child->setProcessChannelMode(QProcess::MergedChannels);
        QObject::connect(child.get(), &QProcess::readyRead, child.get(), [c = child.get()] {
            while (c->canReadLine())
                std::printf("    far| %s", c->readLine().constData());
            std::fflush(stdout);
        });
        child->start(QCoreApplication::applicationFilePath(), {tmp + QStringLiteral("/far-shots")});
        check(child->waitForStarted(10000), QStringLiteral("the far device starts as a second process of this suite"), child->errorString());
    } else {
        std::printf("      waiting up to %d s for the far device on port %d\n", waitS, int(control.serverPort()));
        std::fflush(stdout);
    }
    QTcpSocket *sock = nullptr;
    waitFor([&] {
        if (control.hasPendingConnections())
            sock = control.nextPendingConnection();
        return sock != nullptr;
    }, waitS * 1000);
    check(sock != nullptr, QStringLiteral("the far device connects to the control port"));
    if (!sock)
        return failures;
    Far far{sock, {}};

    Device me;
    check(me.start(tmp, QStringLiteral("Near"), QHostAddress::LocalHost, ownPort) && me.svc->port() != 0,
          QStringLiteral("this device's service runs and listens"), me.error);
    const QJsonObject hello = far.call(order("hello", {{QStringLiteral("name"), QStringLiteral("Far")}, {QStringLiteral("port"), farListen}}));
    const QString farId = hello.value(QStringLiteral("device")).toString();
    const quint16 farPortThere = quint16(hello.value(QStringLiteral("port")).toInt());
    check(hello.value(QStringLiteral("ok")).toBool() && !farId.isEmpty() && farPortThere != 0,
          QStringLiteral("the far device's service runs and listens"), far.lastError);
    std::printf("      this device: %s %s %s; the far device: %s\n", qPrintable(QSysInfo::productType()), qPrintable(QSysInfo::productVersion()),
                qPrintable(QSysInfo::currentCpuArchitecture()), qPrintable(hello.value(QStringLiteral("system")).toString()));
    check(net::TlsLink::available() && hello.value(QStringLiteral("tls")).toBool(), QStringLiteral("both builds have the TLS link"));
    QString farHost = QStringLiteral("127.0.0.1");
    quint16 farPort = farPortThere;
    const QString farEnv = qEnvironmentVariable("QB_LSX_FAR");
    if (!farEnv.isEmpty() && farEnv.contains(QLatin1Char(':'))) {
        farHost = farEnv.left(farEnv.lastIndexOf(QLatin1Char(':')));
        farPort = quint16(farEnv.mid(farEnv.lastIndexOf(QLatin1Char(':')) + 1).toUInt());
    }
    if (farId.isEmpty() || !me.svc)
        return failures;
    const int slow = local ? 1 : 3; // an emulated tablet is slower: longer waits, the same checks

    // ---- 1. pairing: this device opens the window, the far one asks (its TLS client to this device's server)
    std::printf("== pairing (the far device asks this one)\n");
    QString whyOpen;
    check(me.svc->openPairing(&whyOpen), QStringLiteral("this device opens its pairing window"), whyOpen);
    check(far.ok(order("pairWith", {{QStringLiteral("host"), selfForFar}, {QStringLiteral("port"), int(me.svc->port())}})),
          QStringLiteral("the far device asks to pair"), far.lastError);
    QString farCode;
    waitFor([&] {
        farCode = far.call(order("pairState")).value(QStringLiteral("code")).toString();
        return !me.code.isEmpty() && !farCode.isEmpty();
    }, 30000 * slow);
    check(!me.code.isEmpty() && me.code == farCode && me.code.size() == 7, QStringLiteral("both show the same six-digit code"),
          me.code + QStringLiteral(" / ") + farCode);
    me.svc->confirmPairing(me.code == farCode);
    far.ok(order("pairConfirm", {{QStringLiteral("match"), me.code == farCode}}));
    QJsonObject ps;
    waitFor([&] {
        ps = far.call(order("pairState"));
        return me.finished && ps.value(QStringLiteral("finished")).toBool();
    }, 20000 * slow);
    check(me.paired && ps.value(QStringLiteral("paired")).toBool(), QStringLiteral("after both confirm the two devices are paired"),
          QStringLiteral("here: %1 %2; far: %3").arg(me.paired).arg(me.why, ps.value(QStringLiteral("reason")).toString()));
    check(me.svc->peers()->peers().size() == 1 && ps.value(QStringLiteral("peers")).toInt() == 1, QStringLiteral("each stores the other"));
    if (!me.paired)
        return failures;

    // ---- 2. this device hosts, the far one joins and edits
    std::printf("== this device hosts, the far device joins\n");
    const Made m = makeProject(tmp + QStringLiteral("/projects"), QStringLiteral("Shared Here"));
    QString err;
    const QString uuid = me.svc->shareProject(m.folder, &err);
    check(!uuid.isEmpty() && me.svc->isHosting(uuid), QStringLiteral("this device shares a project"), err);
    me.svc->setAccess(uuid, farId, Role::Editor);
    const QJsonObject joined = far.call(order("join", {{QStringLiteral("host"), me.id->deviceId()}, {QStringLiteral("uuid"), uuid},
                                                         {QStringLiteral("title"), QStringLiteral("Shared Here")},
                                                         {QStringLiteral("address"), selfForFar}, {QStringLiteral("port"), int(me.svc->port())}}));
    const QString farReplica = joined.value(QStringLiteral("replica")).toString();
    check(!farReplica.isEmpty(), QStringLiteral("the far device joins (its replica's folder is made)"), far.lastError);
    QJsonObject st;
    waitFor([&] {
        st = far.call(order("state", {{QStringLiteral("uuid"), uuid}}));
        return st.value(QStringLiteral("ready")).toBool();
    }, 40000 * slow);
    check(st.value(QStringLiteral("ready")).toBool(), QStringLiteral("the far device's replica comes up"),
          QStringLiteral("state ") + st.value(QStringLiteral("state")).toString());
    const QString hereHash = treeHash(m.folder);
    QString farHash;
    waitFor([&] {
        farHash = far.call(order("hash", {{QStringLiteral("folder"), farReplica}})).value(QStringLiteral("hash")).toString();
        return farHash == hereHash;
    }, 20000 * slow);
    check(!hereHash.isEmpty() && farHash == hereHash, QStringLiteral("the replica equals the host's folder, file for file"), hereHash + " / " + farHash);

    const QString farText = QStringLiteral("Written on the far device, one two three four five.");
    check(far.ok(order("write", {{QStringLiteral("folder"), farReplica}, {QStringLiteral("doc"), m.ch1}, {QStringLiteral("text"), farText}}), 60000 * slow),
          QStringLiteral("a window of the far device takes the lock of chapter one and saves new text"), far.lastError);
    check(waitFor([&] { return readText(textPath(m.folder, m.ch1)).contains(QStringLiteral("three four five")); }, 30000 * slow),
          QStringLiteral("the far device's text reaches the host's folder"), readText(textPath(m.folder, m.ch1)).left(200));
    Win *mine = me.win(m.folder);
    check(mine != nullptr, QStringLiteral("a window of this device opens the hosted project"), me.error);
    if (mine) {
        check(mine->lock(m.ch2) && mine->setText(m.ch2, QStringLiteral("Written here, six seven eight.")),
              QStringLiteral("this device's window takes the lock of chapter two and saves new text"));
        QString got;
        check(waitFor([&] {
                  got = far.call(order("read", {{QStringLiteral("path"), textPath(farReplica, m.ch2)}})).value(QStringLiteral("text")).toString();
                  return got.contains(QStringLiteral("six seven eight"));
              }, 30000 * slow),
              QStringLiteral("this device's text reaches the far device's replica"), got.left(200));
        // item 170: a sticky note (a writing tool's data in the project) goes both ways, and so does its removal
        const QString note = QStringLiteral("0a1b2c3d-4e5f-6789-abcd-ef0123456789");
        const QString notePath = QStringLiteral("/tooldata/sticky-notes/") + note + QStringLiteral(".json");
        check(far.ok(order("tooldata", {{QStringLiteral("folder"), farReplica}, {QStringLiteral("name"), note},
                                        {QStringLiteral("json"), QStringLiteral("{\"text\":\"a note from far away\"}")}}), 60000 * slow),
              QStringLiteral("a window of the far device writes a sticky note"), far.lastError);
        check(waitFor([&] { return readText(m.folder + notePath).contains(QStringLiteral("from far away")); }, 30000 * slow),
              QStringLiteral("the far device's sticky note reaches the host's folder"), readText(m.folder + notePath).left(200));
        // (0.111.0) the file is there a moment before the window hears of it; a change in that moment would be made on both at once: a question
        check(waitFor([&] { return mine->heard.contains(notePath.mid(1)); }, 30000 * slow), QStringLiteral("... and this device's window"), mine->heard.join(QLatin1Char(' ')));
        check(mine->setToolData(note, "{\"text\":\"changed here\"}"), QStringLiteral("this device's window changes the note"), mine->error);
        QString seen;
        check(waitFor([&] {
                  seen = far.call(order("read", {{QStringLiteral("path"), farReplica + notePath}})).value(QStringLiteral("text")).toString();
                  return seen.contains(QStringLiteral("changed here"));
              }, 30000 * slow),
              QStringLiteral("the change reaches the far device's replica"), seen.left(200));
        check(far.ok(order("tooldata", {{QStringLiteral("folder"), farReplica}, {QStringLiteral("name"), note}, {QStringLiteral("json"), QString()}}),
                     60000 * slow),
              QStringLiteral("a window of the far device removes the note"), far.lastError);
        check(waitFor([&] { return !QFileInfo::exists(m.folder + notePath); }, 30000 * slow),
              QStringLiteral("the removal reaches the host's folder"));
    }

    // ---- 3. the far device hosts, this one joins (this device's TLS client to the far device's server) and edits
    std::printf("== the far device hosts, this device joins\n");
    const QJsonObject made = far.call(order("make", {{QStringLiteral("name"), QStringLiteral("Shared There")}}));
    const QString farFolder = made.value(QStringLiteral("folder")).toString();
    const QString ch1 = made.value(QStringLiteral("ch1")).toString(), ch2 = made.value(QStringLiteral("ch2")).toString();
    const QJsonObject shared = far.call(order("share", {{QStringLiteral("folder"), farFolder}}));
    const QString uuid2 = shared.value(QStringLiteral("uuid")).toString();
    check(!farFolder.isEmpty() && !uuid2.isEmpty(), QStringLiteral("the far device shares a project"), far.lastError);
    far.ok(order("access", {{QStringLiteral("uuid"), uuid2}, {QStringLiteral("device"), me.id->deviceId()}}));
    const QString replica = me.svc->joinProject(farId, uuid2, QStringLiteral("Shared There"), farHost, farPort, &err);
    check(!replica.isEmpty(), QStringLiteral("this device joins (its replica's folder is made)"), err);
    check(waitFor([&] { return me.ready(uuid2); }, 40000 * slow), QStringLiteral("this device's replica comes up"),
          QStringLiteral("state ") + me.stateText(uuid2) + QStringLiteral(" (address ") + farHost + QLatin1Char(':') + QString::number(farPort) + QLatin1Char(')'));
    QString hostHash, replicaHash;
    waitFor([&] {
        hostHash = far.call(order("hash", {{QStringLiteral("folder"), farFolder}})).value(QStringLiteral("hash")).toString();
        replicaHash = treeHash(replica);
        return !hostHash.isEmpty() && hostHash == replicaHash;
    }, 20000 * slow);
    check(!hostHash.isEmpty() && hostHash == replicaHash, QStringLiteral("this replica equals the far host's folder, file for file"), hostHash + " / " + replicaHash);
    Win *rw = me.ready(uuid2) ? me.win(replica) : nullptr;
    check(rw != nullptr, QStringLiteral("a window of this device opens the replica"), me.error);
    if (rw) {
        check(rw->lock(ch1) && rw->setText(ch1, QStringLiteral("Written here for the far host, nine ten eleven.")),
              QStringLiteral("this device's window takes the lock of chapter one and saves new text"));
        QString got;
        check(waitFor([&] {
                  got = far.call(order("read", {{QStringLiteral("path"), textPath(farFolder, ch1)}})).value(QStringLiteral("text")).toString();
                  return got.contains(QStringLiteral("nine ten eleven"));
              }, 30000 * slow),
              QStringLiteral("the text reaches the far host's folder"), got.left(200));
    }
    check(far.ok(order("write", {{QStringLiteral("folder"), farFolder}, {QStringLiteral("doc"), ch2}, {QStringLiteral("text"), QStringLiteral("The far host writes twelve thirteen.")}}), 60000 * slow),
          QStringLiteral("a window of the far host takes the lock of chapter two and saves new text"), far.lastError);
    check(waitFor([&] { return readText(textPath(replica, ch2)).contains(QStringLiteral("twelve thirteen")); }, 30000 * slow),
          QStringLiteral("the far host's text reaches this device's replica"), readText(textPath(replica, ch2)).left(200));

    // ---- 4. 1.0 (card N3): over the internet, both ways, through a test relay
    std::printf("== over the internet\n");
    QByteArray relayLine = qgetenv("QB_WAN_TEST_RELAY");
    std::unique_ptr<QProcess> relayProc;
    if (!qEnvironmentVariableIsSet("QB_WAN_LIB"))
        qputenv("QB_WAN_LIB", QB_TEST_QBWAN_DIR "/lib/libqbwan.so");
    if (relayLine.isEmpty() && local) {
        relayProc = std::make_unique<QProcess>();
        relayProc->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        relayProc->start(QStringLiteral(QB_TEST_QBWAN_DIR "/bin/qbwan-testrelay"), {QStringLiteral("--secret"), QStringLiteral("lsx-") + QString::number(QCoreApplication::applicationPid())});
        if (relayProc->waitForStarted(10000) && waitFor([&] { relayProc->waitForReadyRead(50); return relayProc->canReadLine(); }, 20000))
            relayLine = relayProc->readLine().trimmed();
    }
    const QJsonObject rl = QJsonDocument::fromJson(relayLine).object();
    check(!rl.value(QStringLiteral("url")).toString().isEmpty(), QStringLiteral("a test relay runs (%1)").arg(rl.value(QStringLiteral("url")).toString()),
          QStringLiteral("QB_WAN_TEST_RELAY or the build's relay (tools/build-qbwan.sh with QB_QBWAN_TESTRELAY=1)"));
    QString werr;
    const bool loaded = wan::Engine::instance().ensureLoaded(&werr);
    check(loaded, QStringLiteral("libqbwan loads here (%1)").arg(wan::libraryPath()), werr);
    if (loaded && !rl.isEmpty()) {
        Service::WanConfig wc;
        wc.on = true;
        wc.key = QByteArray(32, '\0');
        wan::Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(wc.key.data()));
        const QString relayHost = qEnvironmentVariable("QB_LSX_RELAY_HOST");
        wc.server.host = relayHost.isEmpty() ? QUrl(rl.value(QStringLiteral("url")).toString()).host() : relayHost;
        wc.server.port = QUrl(rl.value(QStringLiteral("url")).toString()).port();
        wc.server.pin = rl.value(QStringLiteral("pin")).toString();
        wc.server.secret = rl.value(QStringLiteral("secret")).toString();
        wc.server.quicPort = rl.value(QStringLiteral("quic_port")).toInt();
        check(me.svc->setWan(wc, &werr), QStringLiteral("this device switches WAN on"), werr);
        me.svc->setWanOnlyForTest(true); // (from now on only over the internet, though the two can reach each other's port)
        const QJsonObject fw = far.call(order("wan", {{QStringLiteral("relay"), QString::fromUtf8(relayLine)}}));
        const QString farWan = fw.value(QStringLiteral("id")).toString(), myWan = me.svc->wanState().id;
        check(fw.value(QStringLiteral("ok")).toBool() && farWan.size() == 64, QStringLiteral("the far device switches WAN on"), far.lastError);
        QJsonObject fws;
        check(waitFor([&] {
                  fws = far.call(order("wanState"));
                  return me.svc->wanState().relay == 0 && fws.value(QStringLiteral("relay")).toInt(-1) == 0;
              }, 30000 * slow),
              QStringLiteral("both are online at the relay"),
              QStringLiteral("here %1 %2; far %3 %4").arg(me.svc->wanState().relay).arg(me.svc->wanState().relayText)
                  .arg(fws.value(QStringLiteral("relay")).toInt()).arg(fws.value(QStringLiteral("text")).toString()));

        // this device hosts, the far one joins by this device's endpoint only
        const Made w = makeProject(tmp + QStringLiteral("/projects"), QStringLiteral("Over the Internet"));
        const QString u3 = me.svc->shareProject(w.folder, &err);
        me.svc->setAccess(u3, farId, Role::Editor);
        const QJsonObject j3 = far.call(order("join", {{QStringLiteral("host"), me.id->deviceId()}, {QStringLiteral("uuid"), u3},
                                                        {QStringLiteral("title"), QStringLiteral("Over the Internet")},
                                                        {QStringLiteral("address"), wanAddress(myWan)}, {QStringLiteral("port"), 1}}));
        const QString farRep3 = j3.value(QStringLiteral("replica")).toString();
        QJsonObject s3;
        waitFor([&] {
            s3 = far.call(order("state", {{QStringLiteral("uuid"), u3}}));
            return s3.value(QStringLiteral("ready")).toBool();
        }, 60000 * slow);
        const QString link3 = far.call(order("wanState", {{QStringLiteral("uuid"), u3}})).value(QStringLiteral("link")).toString();
        check(!farRep3.isEmpty() && s3.value(QStringLiteral("ready")).toBool() && link3 == wanAddress(myWan),
              QStringLiteral("the far device joins this device's project over the internet (by its endpoint)"),
              QStringLiteral("%1; state %2; link %3").arg(far.lastError, s3.value(QStringLiteral("state")).toString(), link3));
        check(far.ok(order("write", {{QStringLiteral("folder"), farRep3}, {QStringLiteral("doc"), w.ch1}, {QStringLiteral("text"), QStringLiteral("Across the internet, fourteen.")}}), 60000 * slow) &&
                  waitFor([&] { return readText(textPath(w.folder, w.ch1)).contains(QStringLiteral("fourteen")); }, 30000 * slow),
              QStringLiteral("the far device's edit reaches this host over the internet"), far.lastError);
        Win *w3 = me.win(w.folder);
        QString got3;
        check(w3 && w3->lock(w.ch2) && w3->setText(w.ch2, QStringLiteral("Back across, fifteen.")) && waitFor([&] {
                  got3 = far.call(order("read", {{QStringLiteral("path"), textPath(farRep3, w.ch2)}})).value(QStringLiteral("text")).toString();
                  return got3.contains(QStringLiteral("fifteen"));
              }, 30000 * slow),
              QStringLiteral("this host's edit reaches the far device over the internet"), got3.left(200));
        me.wins.remove(w.folder);
        check(me.svc->stopSharing(u3, &err) && waitFor([&] { return !far.call(order("state", {{QStringLiteral("uuid"), u3}})).value(QStringLiteral("ready")).toBool(); }, 30000 * slow),
              QStringLiteral("Stop Sharing here: the far device is no longer joined"), err);

        // the far device hosts, this one joins by the far device's endpoint only
        const QJsonObject m4 = far.call(order("make", {{QStringLiteral("name"), QStringLiteral("From Far Away")}}));
        const QString f4 = m4.value(QStringLiteral("folder")).toString(), c41 = m4.value(QStringLiteral("ch1")).toString(), c42 = m4.value(QStringLiteral("ch2")).toString();
        const QString u4 = far.call(order("share", {{QStringLiteral("folder"), f4}})).value(QStringLiteral("uuid")).toString();
        far.ok(order("access", {{QStringLiteral("uuid"), u4}, {QStringLiteral("device"), me.id->deviceId()}}));
        const QString rep4 = me.svc->joinProject(farId, u4, QStringLiteral("From Far Away"), wanAddress(farWan), 1, &err);
        check(!rep4.isEmpty() && waitFor([&] { return me.ready(u4); }, 60000 * slow) && me.svc->hostLinkAddress(u4) == wanAddress(farWan),
              QStringLiteral("this device joins the far device's project over the internet (by its endpoint)"),
              QStringLiteral("%1; state %2; link %3").arg(err, me.stateText(u4), me.svc->hostLinkAddress(u4)));
        Win *r4 = me.ready(u4) ? me.win(rep4) : nullptr;
        QString got4;
        check(r4 && r4->lock(c41) && r4->setText(c41, QStringLiteral("To the far host, sixteen.")) && waitFor([&] {
                  got4 = far.call(order("read", {{QStringLiteral("path"), textPath(f4, c41)}})).value(QStringLiteral("text")).toString();
                  return got4.contains(QStringLiteral("sixteen"));
              }, 30000 * slow),
              QStringLiteral("this device's edit reaches the far host over the internet"), got4.left(200));
        check(far.ok(order("write", {{QStringLiteral("folder"), f4}, {QStringLiteral("doc"), c42}, {QStringLiteral("text"), QStringLiteral("From the far host, seventeen.")}}), 60000 * slow) &&
                  waitFor([&] { return readText(textPath(rep4, c42)).contains(QStringLiteral("seventeen")); }, 30000 * slow),
              QStringLiteral("the far host's edit reaches this device over the internet"), far.lastError);
        me.wins.remove(rep4);
        check(far.ok(order("stopSharing", {{QStringLiteral("uuid"), u4}})) && waitFor([&] { return !me.ready(u4); }, 30000 * slow),
              QStringLiteral("Stop Sharing on the far device: this device is no longer joined"), far.lastError);
        Service::WanConfig off;
        me.svc->setWan(off);
    }

    // ---- the end
    far.ok(order("quit"), 10000);
    if (child) {
        // (N2, item 172) waitForFinished() answers false at once for a process that has already ended (Qt's documentation):
        // the far device ends within a few milliseconds of "quit", and far.ok()'s event loop often takes in its end before
        // this line, which then reported "still running after 20 s, exit 0" for a device that had ended cleanly
        const bool ended = child->state() == QProcess::NotRunning || child->waitForFinished(20000);
        // (S1: it failed once on GitHub with no word of why: the detail now says how it ended and its last lines)
        QStringList tail;
        while (child->canReadLine())
            tail << QString::fromLocal8Bit(child->readLine()).trimmed();
        check(ended && child->exitStatus() == QProcess::NormalExit && child->exitCode() == 0, QStringLiteral("the far device ends cleanly"),
              QStringLiteral("%1, exit %2; last lines: %3")
                  .arg(!ended ? QStringLiteral("still running after 20 s")
                              : child->exitStatus() == QProcess::CrashExit ? QStringLiteral("crashed") : QStringLiteral("ended"))
                  .arg(child->exitCode())
                  .arg(tail.mid(qMax(0, int(tail.size()) - 6)).join(QLatin1String(" | "))));
        for (const QString &l : std::as_const(tail))
            std::printf("    far| %s\n", qPrintable(l));
    }
    me.wins.clear();
    me.svc->stop();
    if (relayProc) {
        relayProc->kill();
        relayProc->waitForFinished(5000);
    }
    return failures;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    QGuiApplication app(argc, argv);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    const QString role = qEnvironmentVariable("QB_LSX_ROLE");
    if (role == QLatin1String("remote"))
        return runRemote(tmp);
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no TLS link: nothing to check)"));
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
    runConductor(tmp, role != QLatin1String("conductor"));
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
