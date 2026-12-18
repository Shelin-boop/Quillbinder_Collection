// 1.0 (item 164, card N3): Live Sync over the internet, in one process (Linux, Windows and the Android suites' app).
// Checked:
//   - the server code (qbserver1~<host>~<fingerprint or ->~<secret>) and the server field: read, refused with a sentence
//   - the settings: WAN off by default and off again at a start unless kept on; the server's secret in the key store, never
//     in the settings file; its key fingerprint kept with its address; the official choice points at quillbinder.net
//   - WAN off: two services sync in the local network and nothing of libqbwan is loaded
//   - through a test relay (engines/qbwan/testrelay; on Android the runner starts it): two services online at it; a project
//     shared by one and joined by the other over the internet only (the suite's switch: no local addresses), its link on a
//     direct path; edits both ways; the relay stopped during the session (the sync goes on); the host's endpoint made anew
//     (a new address): the session is joined again by itself; the host's endpoint id learned from its signed presence and
//     kept in the registry
//   - a device without a direct path (the library's test switch): no sync, no project data, the help window's signal
//     names the host; a wrong key fingerprint: refused at the server with its own code
//   - the options page's group "Over the Internet" and the help window (pictures)
// (./qb_wan2_tests [shots]; exit code = number of failed checks)
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/WanEngine.h"
#include "core/collab/ClientSession.h"
#include "core/collab/Manifest.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/WanNode.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/IrohLink.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/PeerStore.h"
#include "core/crypto/KeyStore.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncPage.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrl>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int timeFactor = 1;
static QString shots;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}

static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < qint64(ms) * timeFactor) {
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

static QString treeHash(const QString &folder)
{
    Manifest m;
    Manifest::scan(folder, QString(), {}, &m);
    return m.stateHash();
}

static void shot(QWidget *w, const QString &name)
{
    if (shots.isEmpty() || !w)
        return;
    QDir().mkpath(shots);
    w->grab().save(shots + QLatin1Char('/') + name);
}

// ---------------------------------------------------------------- the test relay (as wan1)

struct Relay {
    QString url, pin, secret, host;
    int quicPort = 0, control = 0;
    QProcess *proc = nullptr;
    QString command(const QString &cmd) const
    {
        QTcpSocket s;
        s.connectToHost(host, quint16(control));
        if (!s.waitForConnected(5000 * timeFactor))
            return QStringLiteral("no control connection: ") + s.errorString();
        s.write((cmd + QLatin1Char('\n')).toUtf8());
        s.flush();
        QElapsedTimer t;
        t.start();
        while (!s.canReadLine() && t.elapsed() < 15000 * timeFactor)
            s.waitForReadyRead(200);
        return QString::fromUtf8(s.readLine()).trimmed();
    }
    WanServer server() const
    {
        WanServer s;
        s.host = QUrl(url).host();
        s.port = QUrl(url).port();
        s.pin = pin;
        s.secret = secret;
        s.quicPort = quicPort;
        return s;
    }
};

static bool parseRelay(const QByteArray &line, Relay *r)
{
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    r->url = o.value(QStringLiteral("url")).toString();
    r->pin = o.value(QStringLiteral("pin")).toString();
    r->secret = o.value(QStringLiteral("secret")).toString();
    r->quicPort = o.value(QStringLiteral("quic_port")).toInt();
    r->control = o.value(QStringLiteral("control_port")).toInt();
    r->host = QUrl(r->url).host();
    return !r->url.isEmpty() && r->pin.size() == 64 && r->control > 0;
}

static bool startRelay(Relay *r, QString *why)
{
    const QByteArray given = qgetenv("QB_WAN_TEST_RELAY");
    if (!given.isEmpty()) {
        if (!parseRelay(given, r)) {
            *why = QStringLiteral("QB_WAN_TEST_RELAY is not the relay's line: ") + QString::fromUtf8(given);
            return false;
        }
        return true;
    }
#if defined(Q_OS_ANDROID)
    *why = QStringLiteral("no QB_WAN_TEST_RELAY (the runner starts the relay on Android)");
    return false;
#else
    QString bin = qEnvironmentVariable("QB_WAN_TESTRELAY");
    if (bin.isEmpty())
        bin = QStringLiteral(QB_TEST_QBWAN_DIR "/bin/qbwan-testrelay")
#ifdef Q_OS_WIN
              + QStringLiteral(".exe")
#endif
            ;
    if (!QFileInfo::exists(bin)) {
        *why = QStringLiteral("no test relay at ") + bin + QStringLiteral(" (tools/build-qbwan.sh with QB_QBWAN_TESTRELAY=1)");
        return false;
    }
    r->proc = new QProcess();
    r->proc->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    r->proc->start(bin, {QStringLiteral("--secret"), QStringLiteral("wan2-secret-") + QString::number(QCoreApplication::applicationPid())});
    if (!r->proc->waitForStarted(10000) || !waitFor([&] { r->proc->waitForReadyRead(50); return r->proc->canReadLine(); }, 20000)) {
        *why = QStringLiteral("the test relay did not answer: ") + r->proc->errorString();
        return false;
    }
    return parseRelay(r->proc->readLine(), r) || (*why = QStringLiteral("the relay's line is not readable"), false);
#endif
}

// ---------------------------------------------------------------- devices, projects, windows (as ls5)

struct Dev {
    QString name, dir;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QByteArray wanKey;
    QString deviceId() const { return id->deviceId(); }
};

static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name, bool wanOnly)
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + QLatin1Char('/') + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    Service::Config cfg;
    cfg.dir = d->dir;
    cfg.identity = d->id.get();
    cfg.deviceName = name;
    cfg.address = QHostAddress::LocalHost;
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    cfg.wanOnly = wanOnly;
    d->svc = std::make_unique<Service>(cfg);
    QString err;
    if (!d->svc->start(&err))
        std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
    return d;
}

static bool wanOn(Dev &d, const WanServer &server, int flags = 0, QString *err = nullptr)
{
    if (d.wanKey.isEmpty()) {
        d.wanKey = QByteArray(32, '\0');
        wan::Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(d.wanKey.data()));
    }
    Service::WanConfig c;
    c.on = true;
    c.key = d.wanKey;
    c.server = server;
    c.testFlags = flags;
    return d.svc->setWan(c, err);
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
    guest.svc->pairWith(QStringLiteral("127.0.0.1"), host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); }))
        return false;
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    return okh && okg;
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
    m.ch1 = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"))->id;
    m.ch2 = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"))->id;
    m.ch3 = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Three"))->id;
    p->docs()->text(m.ch1)->setPlainText(QStringLiteral("The first chapter."));
    p->docs()->text(m.ch2)->setPlainText(QStringLiteral("The second chapter."));
    p->docs()->text(m.ch3)->setPlainText(QStringLiteral("The third."));
    p->save(&err);
    m.folder = p->folderPath();
    return m;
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
    bool edit(const QString &docId, const QString &text)
    {
        client->lock({QStringLiteral("doc:") + docId});
        if (!waitFor([&] { return client->holds(QStringLiteral("doc:") + docId); }, 15000))
            return false;
        project->docs()->text(docId)->setPlainText(text);
        QString err;
        return project->save(&err);
    }
};

static bool ready(Dev &d, const QString &uuid)
{
    ClientSession *c = d.svc->clientSession(uuid);
    return c && c->state() == ClientSession::State::Ready;
}

// ---------------------------------------------------------------- 1. the server code and the settings

static void testCodeAndSettings()
{
    std::printf("---- the server code and the settings\n");
    const QString fp = QString(64, QLatin1Char('a'));
    const QString secret = QStringLiteral("Zm9vYmFyYmF6cXV4cXV1eGNvcmdlZ3JhdWx0Z2FycGx5");
    WanServer s;
    QString why;
    check(parseServerCode(QStringLiteral("qbserver1~sync.example.org~%1~%2").arg(fp, secret), &s, &why) && s.host == "sync.example.org" &&
              s.pin == fp && s.secret == secret && s.relayUrl() == "https://sync.example.org",
          QStringLiteral("a server code with a domain and its key fingerprint is read"), why);
    check(parseServerCode(QStringLiteral("  qbserver1~203.0.113.5~-~%1\n").arg(secret), &s, &why) && s.host == "203.0.113.5" && s.pin.isEmpty(),
          QStringLiteral("... with an address and \"-\" (the ordinary roots), white space around it"), why);
    check(parseServerCode(QStringLiteral("qbserver1~2001:db8::7~%1~%2").arg(fp, secret), &s, &why) && s.host == "2001:db8::7" &&
              s.relayUrl() == "https://[2001:db8::7]",
          QStringLiteral("... with an IPv6 address (the server's address in brackets)"), s.relayUrl());
    const struct {
        const char *what;
        QString code;
    } bad[] = {
        {"another prefix", QStringLiteral("qbserver2~h.example~-~%1").arg(secret)},
        {"a missing part", QStringLiteral("qbserver1~h.example~%1").arg(secret)},
        {"a bad fingerprint", QStringLiteral("qbserver1~h.example~abc~%1").arg(secret)},
        {"a bad secret", QStringLiteral("qbserver1~h.example~-~sh*rt")},
        {"a bad host", QStringLiteral("qbserver1~bad host!~-~%1").arg(secret)},
    };
    bool allRefused = true;
    QStringList whys;
    for (const auto &b : bad) {
        QString w;
        if (parseServerCode(b.code, nullptr, &w) || w.isEmpty())
            allRefused = false;
        whys << QString::fromLatin1(b.what) + QStringLiteral(": ") + w;
    }
    check(allRefused, QStringLiteral("a code with another prefix, a missing part, a bad fingerprint, secret or host is refused with a sentence"),
          whys.join(QStringLiteral(" | ")));
    check(cleanServerHost(QStringLiteral("https://Sync.Example.org/")) == "sync.example.org" && cleanServerHost(QStringLiteral("[2001:db8::1]:443")) == "2001:db8::1" &&
              cleanServerHost(QStringLiteral("203.0.113.5:443")) == "203.0.113.5" && cleanServerHost(QStringLiteral("bad host!")).isEmpty(),
          QStringLiteral("the server field: a scheme, a slash, brackets and a port are taken off; a bad name gives nothing"));
    check(wanAddress(fp) == "iroh:" + fp && endpointOfAddress(wanAddress(fp)) == fp && endpointOfAddress(QStringLiteral("192.168.1.2")).isEmpty(),
          QStringLiteral("an endpoint stands among the addresses as \"iroh:<id>\""));

    // the settings
    using namespace livesync;
    check(!prefWanOn() && !prefWanKeep() && prefWanServer().isEmpty() && !programWanServer().isSet(),
          QStringLiteral("at installation: WAN off, not kept on, no server"));
    check(applyServerCode(QStringLiteral("qbserver1~sync.example.org~%1~%2").arg(fp, secret), &why), QStringLiteral("a server code is taken"), why);
    const WanServer ps = programWanServerToConnect(); // (item 198: only what connects reads the secret from the key store)
    check(programWanServer().host == ps.host && programWanServer().secret.isEmpty(), QStringLiteral("what only shows the server does not ask the key store"));
    check(ps.host == "sync.example.org" && ps.pin == fp && ps.secret == secret && prefWanServer() == "sync.example.org" && prefWanPin(ps.host) == fp,
          QStringLiteral("the field becomes its host; the fingerprint is kept with the address, the secret in the key store"));
    QSettings settings;
    settings.sync();
    const QByteArray file = readAll(settings.fileName());
    check(!file.isEmpty() && file.contains("sync.example.org") && !file.contains(secret.toLatin1()),
          QStringLiteral("the secret is in no settings file (%1)").arg(QFileInfo(settings.fileName()).fileName()));
    QByteArray kept;
    check(crypto::KeyStore::system().read(wanSecretEntry(ps.host), &kept) == crypto::KeyStore::Status::Ok && kept == secret.toUtf8(),
          QStringLiteral("... it is in the key store as \"%1\"").arg(wanSecretEntry(ps.host)));
    setPrefWanOfficial(true);
    check(programWanServer().host == "quillbinder.net" && programWanServer().secret.isEmpty() && programWanServerToConnect().secret.isEmpty(),
          QStringLiteral("\"QB official connecting server\" is quillbinder.net, a server without a secret"));
    setPrefWanOfficial(false);
    setPrefWanOn(true);
    resetWanAtStart();
    const bool offAfter = !prefWanOn();
    setPrefWanOn(true);
    setPrefWanKeep(true);
    resetWanAtStart();
    check(offAfter && prefWanOn(), QStringLiteral("at a start WAN is off again, unless \"keep it on after a restart\" is set"));
    setPrefWanOn(false);
    setPrefWanKeep(false);

    // the help window's text
    WanInfo info;
    info.on = true;
    info.server = QStringLiteral("sync.example.org");
    info.relay = QBWAN_OK;
    info.addresses = QStringLiteral("192.168.1.20:51000 100.64.3.4:51000");
    const QString h = wanHelpText(info, QStringLiteral("Tablet"));
    check(h.contains(QStringLiteral("Tablet")) && h.contains(QStringLiteral("Online at the sync server (sync.example.org)")) &&
              h.contains(QStringLiteral("192.168.1.20:51000")) && h.contains(QStringLiteral("None of them is a public IPv4 address")) &&
              h.contains(QStringLiteral("UPnP or PCP")) && h.contains(QStringLiteral("IPv6")) && h.contains(QStringLiteral("CGNAT")) &&
              h.contains(QStringLiteral("cloud folder")) && h.contains(QStringLiteral("Whether the router did is not reported")),
          QStringLiteral("the help text names the device, what is known (the server, the addresses, no public IPv4) and the steps"), h);
    QStringList sentences;
    for (int code : {QBWAN_OK, QBWAN_RELAY_CONNECTING, QBWAN_RELAY_PIN, QBWAN_RELAY_CERT, QBWAN_RELAY_NO_SECRET, QBWAN_RELAY_DENIED,
                     QBWAN_RELAY_UNREACHABLE, QBWAN_RELAY_PROTOCOL})
        sentences << wanRelaySentence(code, QStringLiteral("s.example"));
    check(QSet<QString>(sentences.begin(), sentences.end()).size() == sentences.size(),
          QStringLiteral("each state at the server has a sentence of its own"));
}

// ---------------------------------------------------------------- 2. WAN off

static void testWanOff(const QString &tmp)
{
    std::printf("---- WAN off\n");
    auto H = makeDev(tmp + "/off", QStringLiteral("HostOff"), false);
    auto C = makeDev(tmp + "/off", QStringLiteral("ClientOff"), false);
    check(pair(*H, *C), QStringLiteral("two devices pair in the local network"));
    Made m = makeProject(tmp + "/off/proj", QStringLiteral("Local"));
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    const QString replica = C->svc->joinProject(H->deviceId(), uuid, QStringLiteral("Local"), QStringLiteral("127.0.0.1"), H->svc->port(), &err);
    check(!replica.isEmpty() && waitFor([&] { return ready(*C, uuid) && treeHash(replica) == treeHash(m.folder); }, 25000),
          QStringLiteral("with WAN off a project is shared and joined in the local network"), err);
    check(!H->svc->wanOn() && !C->svc->wanOn() && !H->svc->wanState().on && C->svc->hostLinkAddress(uuid) == "127.0.0.1",
          QStringLiteral("... over its local address; WAN is off on both"), C->svc->hostLinkAddress(uuid));
    check(!wan::Engine::instance().isLoaded(), QStringLiteral("WAN off: nothing of libqbwan is loaded by Live Sync"));
}

// ---------------------------------------------------------------- 3. through the test relay

static void testOverRelay(const QString &tmp, Relay &relay)
{
    std::printf("---- over the internet, through the test relay\n");
    auto H = makeDev(tmp + "/wan", QStringLiteral("Host"), true);
    auto C = makeDev(tmp + "/wan", QStringLiteral("Client"), true);
    check(pair(*H, *C), QStringLiteral("two devices pair (in the local network, as before)"));
    QString e1, e2;
    const bool on = wanOn(*H, relay.server(), 0, &e1) && wanOn(*C, relay.server(), 0, &e2);
    check(on && H->svc->wanOn() && C->svc->wanOn(), QStringLiteral("WAN switched on in both services"), e1 + e2);
    check(waitFor([&] { return H->svc->wanState().relay == QBWAN_OK && C->svc->wanState().relay == QBWAN_OK; }, 20000),
          QStringLiteral("both are online at the sync server (%1)").arg(relay.url),
          QStringLiteral("%1 %2 / %3 %4").arg(H->svc->wanState().relay).arg(H->svc->wanState().relayText).arg(C->svc->wanState().relay).arg(C->svc->wanState().relayText));
    const QString hostId = H->svc->wanState().id;
    check(hostId.size() == 64 && hostId == wan::endpointIdOf(H->wanKey), QStringLiteral("the host's endpoint id is that of its internet key"));

    Made m = makeProject(tmp + "/wan/proj", QStringLiteral("Internet"));
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    H->svc->setAccess(uuid, C->deviceId(), Role::Editor);
    // the client knows the host only by its endpoint (the suite's switch: no local address is dialed)
    const QString replica = C->svc->joinProject(H->deviceId(), uuid, QStringLiteral("Internet"), wanAddress(hostId), 1, &err);
    const bool joined = !replica.isEmpty() && waitFor([&] { return ready(*C, uuid); }, 30000);
    check(joined, QStringLiteral("the other device joins over the internet only"), err);
    check(joined && waitFor([&] { return treeHash(replica) == treeHash(m.folder); }, 20000), QStringLiteral("... and its replica equals the host's folder"));
    check(C->svc->hostLinkAddress(uuid) == wanAddress(hostId), QStringLiteral("its link to the host runs over the host's endpoint"),
          C->svc->hostLinkAddress(uuid));
    check(waitFor([&] { return C->svc->wanIdOf(H->deviceId()) == hostId; }, 10000),
          QStringLiteral("the host's signed presence names its endpoint"));
    RegistryEntry re;
    check(waitFor([&] { return C->svc->registry()->find(uuid, &re) && re.hostWan == hostId; }, 10000),
          QStringLiteral("... and the client keeps it in its registry (the host is found after a restart)"), re.hostWan);

    Win hw, cw;
    check(hw.open(*H->svc, m.folder) && cw.open(*C->svc, replica), QStringLiteral("a window on each device"), hw.error + cw.error);
    if (!hw.project || !cw.project)
        return;
    check(cw.edit(m.ch1, QStringLiteral("Written far away, over the internet.")) &&
              waitFor([&] { return readAll(m.folder + "/content/" + m.ch1 + "/text.md").contains("far away"); }, 20000),
          QStringLiteral("the other device's edit reaches the host"));
    check(hw.edit(m.ch2, QStringLiteral("The host's answer.")) &&
              waitFor([&] { return readAll(replica + "/content/" + m.ch2 + "/text.md").contains("host's answer"); }, 20000),
          QStringLiteral("the host's edit reaches the other device"));

    // the relay goes away: the direct path carries on
    const QString stopped = relay.command(QStringLiteral("stop"));
    QTest::qWait(1500 * timeFactor);
    check(stopped == QLatin1String("stopped") && cw.edit(m.ch3, QStringLiteral("Still here without the server.")) &&
              waitFor([&] { return readAll(m.folder + "/content/" + m.ch3 + "/text.md").contains("without the server"); }, 20000) &&
              ready(*C, uuid),
          QStringLiteral("the sync server stopped during the session: the sync goes on"), stopped);
    check(relay.command(QStringLiteral("start")) == QLatin1String("started") &&
              waitFor([&] { return H->svc->wanState().relay == QBWAN_OK && C->svc->wanState().relay == QBWAN_OK; }, 30000),
          QStringLiteral("the server back: both online again"));

    // the host's endpoint is made anew (as after an address change): the client joins again by itself
    Service::WanConfig off;
    off.on = false;
    H->svc->setWan(off);
    check(waitFor([&] { return !ready(*C, uuid); }, 20000), QStringLiteral("the host's WAN off: the other device is not connected"));
    check(wanOn(*H, relay.server()) && waitFor([&] { return ready(*C, uuid) && C->svc->hostLinkAddress(uuid) == wanAddress(hostId); }, 45000),
          QStringLiteral("the host's WAN on again (a new address): the session is joined again by itself"));
    check(hw.edit(m.ch2, QStringLiteral("After the rejoin.")) &&
              waitFor([&] { return readAll(replica + "/content/" + m.ch2 + "/text.md").contains("After the rejoin"); }, 20000),
          QStringLiteral("... and an edit passes again"));

    // a device without a direct path: no sync, no project data, the help window's signal
    std::printf("---- no direct path\n");
    auto N = makeDev(tmp + "/wan", QStringLiteral("Hotel"), true);
    check(pair(*H, *N), QStringLiteral("a third device pairs"));
    H->svc->setAccess(uuid, N->deviceId(), Role::Editor);
    QSignalSpy help(N->svc.get(), &Service::wanNoDirectPath);
    check(wanOn(*N, relay.server(), QBWAN_TEST_NO_DIRECT) && waitFor([&] { return N->svc->wanState().relay == QBWAN_OK; }, 20000),
          QStringLiteral("it is online at the server, but without a direct path (the library's test switch)"));
    const QString nrep = N->svc->joinProject(H->deviceId(), uuid, QStringLiteral("Internet"), wanAddress(hostId), 1, &err);
    check(waitFor([&] { return help.size() > 0; }, 30000) && help.first().value(0).toString() == QLatin1String("Host"),
          QStringLiteral("no direct path: the help window is asked for, naming the host"),
          QStringLiteral("%1 signal(s); state: %2").arg(help.size()).arg(N->svc->wanState().noDirect));
    check(!ready(*N, uuid) && Project::resolveProjectFile(nrep).isEmpty() && N->svc->wanState().noDirect == QLatin1String("Host"),
          QStringLiteral("... no sync: the replica has no project data; the state names the device"));
    QTest::qWait(3000 * timeFactor);
    check(help.size() == 1, QStringLiteral("... the help window is asked for once, not at every try"), QString::number(help.size()));

    // a wrong key fingerprint: refused at the server with its own code
    auto P = makeDev(tmp + "/wan", QStringLiteral("Pinned"), true);
    WanServer wrong = relay.server();
    wrong.pin = QString(64, QLatin1Char('0'));
    check(wanOn(*P, wrong) && waitFor([&] { return P->svc->wanState().relay == QBWAN_RELAY_PIN; }, 20000),
          QStringLiteral("a wrong key fingerprint: the server is refused (%1)").arg(livesync::wanRelaySentence(P->svc->wanState().relay, wrong.host)));

    // WAN off: its links end, nothing stays
    H->svc->setWan(off);
    C->svc->setWan(off);
    check(!H->svc->wanOn() && !H->svc->wanState().on && waitFor([&] { return !ready(*C, uuid); }, 20000),
          QStringLiteral("WAN off on both: the internet link ends"));
    hw.client.reset();
    cw.client.reset();
}

// ---------------------------------------------------------------- 3b. direct links and a new host over the internet

static void testMeshAndFailover(const QString &tmp, Relay &relay)
{
    std::printf("---- direct links and a new host over the internet\n");
    auto A = makeDev(tmp + "/fo", QStringLiteral("Alpha"), true);
    auto B = makeDev(tmp + "/fo", QStringLiteral("Bravo"), true);
    auto D = makeDev(tmp + "/fo", QStringLiteral("Delta"), true);
    check(pair(*A, *B) && pair(*A, *D), QStringLiteral("two devices pair with a third (not with each other)"));
    const bool on = wanOn(*A, relay.server()) && wanOn(*B, relay.server()) && wanOn(*D, relay.server());
    check(on && waitFor([&] { return A->svc->wanState().relay == QBWAN_OK && B->svc->wanState().relay == QBWAN_OK && D->svc->wanState().relay == QBWAN_OK; }, 20000),
          QStringLiteral("all three online at the server"));
    Made m = makeProject(tmp + "/fo/proj", QStringLiteral("Three"));
    QString err;
    const QString uuid = A->svc->shareProject(m.folder, &err);
    A->svc->setAccess(uuid, B->deviceId(), Role::Editor);
    A->svc->setAccess(uuid, D->deviceId(), Role::Editor);
    const QString aId = A->svc->wanState().id, bId = B->svc->wanState().id, dId = D->svc->wanState().id;
    const QString rb = B->svc->joinProject(A->deviceId(), uuid, QStringLiteral("Three"), wanAddress(aId), 1, &err);
    const QString rd = D->svc->joinProject(A->deviceId(), uuid, QStringLiteral("Three"), wanAddress(aId), 1, &err);
    check(!rb.isEmpty() && !rd.isEmpty() && waitFor([&] { return ready(*B, uuid) && ready(*D, uuid); }, 40000),
          QStringLiteral("both join over the internet"), err);
    // the two clients never paired: each learns the other's endpoint from the host's presence, and they link directly
    check(waitFor([&] { return B->svc->directLinks(uuid).contains(D->deviceId()) && D->svc->directLinks(uuid).contains(B->deviceId()); }, 40000),
          QStringLiteral("the two clients link directly over the internet (they never paired)"),
          QStringLiteral("B: %1; D: %2").arg(B->svc->directLinks(uuid).join(' '), D->svc->directLinks(uuid).join(' ')));
    // the host is gone: the other two elect a new host, and the other device joins it over the internet
    A->svc->stop();
    const auto newHost = [&] {
        return (B->svc->isHosting(uuid) && ready(*D, uuid) && D->svc->hostLinkAddress(uuid) == wanAddress(bId)) ||
               (D->svc->isHosting(uuid) && ready(*B, uuid) && B->svc->hostLinkAddress(uuid) == wanAddress(dId));
    };
    check(waitFor(newHost, 150000), QStringLiteral("the host is gone: a new host is elected, and the other device joins it over the internet"),
          QStringLiteral("B hosts %1, ready %2, link %3; D hosts %4, ready %5, link %6")
              .arg(B->svc->isHosting(uuid)).arg(ready(*B, uuid)).arg(B->svc->hostLinkAddress(uuid))
              .arg(D->svc->isHosting(uuid)).arg(ready(*D, uuid)).arg(D->svc->hostLinkAddress(uuid)));
    Dev &h = B->svc->isHosting(uuid) ? *B : *D;
    Dev &c = B->svc->isHosting(uuid) ? *D : *B;
    const QString hf = &h == B.get() ? rb : rd, cf = &c == B.get() ? rb : rd;
    Win hw, cw;
    check(hw.open(*h.svc, hf) && cw.open(*c.svc, cf) && cw.edit(m.ch1, QStringLiteral("After the failover, over the internet.")) &&
              waitFor([&] { return readAll(hf + "/content/" + m.ch1 + "/text.md").contains("After the failover"); }, 30000),
          QStringLiteral("... and an edit reaches the new host"), hw.error + cw.error);
}

// ---------------------------------------------------------------- 4. the options page and the help window

static void testScreens()
{
    std::printf("---- the options page and the help window\n");
    livesync::FakeLiveSyncControl fake;
    livesync::setLiveSyncControl(&fake);
    fake.on = false;
    {
        livesync::LiveSyncPage page;
        page.resize(620, 900);
        page.show();
        QTest::qWait(100);
        auto *wan = page.findChild<QCheckBox *>(QStringLiteral("liveSyncWanOn"));
        check(wan && !wan->isEnabled() && !wan->isChecked(), QStringLiteral("Live Sync off: the WAN switch is off and cannot be used"));
        fake.on = true;
        page.refresh();
        check(wan && wan->isEnabled(), QStringLiteral("Live Sync on: the WAN switch can be used"));
        if (wan)
            wan->click();
        check(fake.calls.contains(QStringLiteral("wan:1")) && fake.wanOn, QStringLiteral("it switches WAN on"), fake.calls.join(' '));
        auto *official = page.findChild<QRadioButton *>(QStringLiteral("liveSyncWanOfficial"));
        auto *field = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"));
        livesync::setPrefWanServer(QStringLiteral("sync.example.org"));
        page.refresh();
        check(field && field->text() == "sync.example.org" && field->isEnabled(), QStringLiteral("the server field shows the server"));
        if (official)
            official->click();
        check(official && official->isChecked() && field && field->text().isEmpty() && !field->isEnabled() && livesync::prefWanOfficial() &&
                  official->toolTip().contains(QStringLiteral("quillbinder.net")),
              QStringLiteral("\"QB official connecting server\" blanks the field; its tool tip names the server"));
        fake.wan.on = true;
        fake.wan.server = QStringLiteral("sync.example.org");
        fake.wan.relay = QBWAN_OK;
        livesync::setPrefWanOfficial(false);
        page.refresh();
        auto *state = page.findChild<QLabel *>(QStringLiteral("liveSyncWanState"));
        check(state && state->text().contains(QStringLiteral("Online at the sync server")), QStringLiteral("the state line"), state ? state->text() : QString());
        shot(&page, QStringLiteral("wan2-options.png"));
    }
    {
        fake.wan.addresses = QStringLiteral("192.168.1.20:51000");
        livesync::WanHelpDialog *d = livesync::showWanHelp(nullptr, QStringLiteral("Tablet"));
        QTest::qWaitFor([&] { return d->isVisible() && d->findChild<QLabel *>(QStringLiteral("liveSyncWanHelpText")) && d->findChild<QLabel *>(QStringLiteral("liveSyncWanHelpText"))->text().contains(QStringLiteral("Tablet")); }, 5000); // (405: waits for the state, at most 5 s)
        auto *text = d->findChild<QLabel *>(QStringLiteral("liveSyncWanHelpText"));
        check(d->isVisible() && !d->isModal() && text && text->text().contains(QStringLiteral("Tablet")),
              QStringLiteral("the help window opens, does not block, and names the device"));
        check(livesync::showWanHelp(nullptr, QStringLiteral("Phone")) == d, QStringLiteral("... one window of its kind"));
        shot(d, QStringLiteral("wan2-help.png"));
        d->close();
    }
    livesync::setLiveSyncControl(nullptr);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderWan2Test"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderWan2Test"));
    QApplication app(argc, argv);
    if (argc > 1)
        shots = QString::fromLocal8Bit(argv[1]);
    timeFactor = qBound(1, qEnvironmentVariableIntValue("QB_ST_TIME_FACTOR"), 10);
    AppSettings::instance().load();
    theme::apply();
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();

    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: the service checks are skipped)"));
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
    testCodeAndSettings();
    testWanOff(tmp);
    testScreens();

#if defined(Q_OS_ANDROID)
    qputenv("QB_WAN_LIB", "qbwan");
#else
    qputenv("QB_WAN_LIB", QB_TEST_QBWAN_DIR "/lib/"
#ifdef Q_OS_WIN
                          QBWAN_LIBRARY_WINDOWS
#else
                          QBWAN_LIBRARY_LINUX
#endif
    );
#endif
    QString err;
    const bool loaded = wan::Engine::instance().ensureLoaded(&err);
    check(loaded, QStringLiteral("libqbwan loads (%1)").arg(wan::libraryPath()), err);
    Relay relay;
    QString why;
    const bool haveRelay = loaded && startRelay(&relay, &why);
    check(haveRelay, QStringLiteral("the test relay runs (%1)").arg(relay.url), why);
    if (haveRelay) {
        net::IrohStream::setDirectWaitForTest(6000 * timeFactor);
        testOverRelay(tmp, relay);
        testMeshAndFailover(tmp, relay);
    }
    if (relay.proc) {
        relay.command(QStringLiteral("quit"));
        relay.proc->waitForFinished(5000);
        delete relay.proc;
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
