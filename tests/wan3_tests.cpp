// 1.0 (item 164, card N4): joining over the internet with a join code, the link and the QR code; the status icons, in one
// process (Linux, Windows and the Android suites' app). Checked:
//   - the join code (qbjoin1~...) and the link (quillbinder://join?code=...): written and read back, refused with a sentence
//     (a server code, another prefix, a part missing or broken, a broken link)
//   - QR codes (ZXing-C++): the link written as a QR code and read back, also turned, small and from a large camera frame
//   - through the test relay: a device that never paired joins a project over the internet with the code: the host's writer is
//     asked (the device's name and the project's title), lets it in as an editor; the copy equals the host's folder; both are
//     paired; the link runs over the internet; the network state (W_NET too) says so. The same code a second time: refused
//     (once); a closed invitation: refused; a changed secret: refused at the knock (the host is not asked); the host's "no":
//     JOIN_REFUSED, nothing paired, no access; no invitation without WAN
//   - the invitation window (code, link, QR code read back from its picture, the question, Allow as Reader, closing ends the
//     invitation), the Join window's code field, the status icons' states and words (pictures)
//   - the link handler: Linux's .desktop file and mimeapps.list entry made and removed (other entries kept), Windows' registry
//     keys made and removed, Android's activity alias switched on and off, and a VIEW intent that opens the Join window
// (./qb_wan3_tests [shots]; exit code = number of failed checks)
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
#include "core/collab/Clock.h"
#include "core/collab/JoinCode.h"
#include "core/collab/net/Pairing.h"
#include "ui/JoinLinks.h"
#include "ui/NetStatusIcons.h"
#include "ui/QrCode.h"
#include "ui/WinShell.h"
#include <QHBoxLayout>
#include <QPainter>
#include <QPixmap>
#include <QDesktopServices>
#include <QTransform>
#include <QTreeWidget>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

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
// ---------------------------------------------------------------- 1. the join code and the link

static JoinCode sampleCode()
{
    JoinCode c;
    c.server.host = QStringLiteral("sync.example.org");
    c.server.pin = QString(64, QLatin1Char('b'));
    c.server.secret = QStringLiteral("Zm9vYmFyYmF6cXV4cXV1eGNvcmdlZ3JhdWx0Z2FycGx5");
    c.endpoint = QString(64, QLatin1Char('c'));
    c.secret = QByteArray(32, '\x5a');
    c.uuid = Registry::newUuid();
    return c;
}

static void testCode()
{
    std::printf("---- the join code and the link\n");
    const JoinCode c = sampleCode();
    JoinCode back;
    QString why;
    check(c.text().startsWith(QStringLiteral("qbjoin1~sync.example.org~")) && !c.text().contains(QLatin1Char(' ')) &&
              parseJoinCode(c.text(), &back, &why) && back.server.host == c.server.host && back.server.pin == c.server.pin &&
              back.server.secret == c.server.secret && back.endpoint == c.endpoint && back.secret == c.secret && back.uuid == c.uuid,
          QStringLiteral("the code is one line, and it is read back whole"), c.text() + QLatin1Char(' ') + why);
    check(c.link().startsWith(QStringLiteral("quillbinder://join?code=qbjoin1~")) && isJoinLink(c.link()) && parseJoinCode(c.link(), &back, &why) &&
              back.secret == c.secret && back.uuid == c.uuid,
          QStringLiteral("the link carries the same code"), c.link() + QLatin1Char(' ') + why);
    QString wrapped = c.text();
    wrapped.insert(40, QStringLiteral("\n  "));
    check(parseJoinCode(QStringLiteral("  ") + wrapped + QStringLiteral("\n"), &back) && back.secret == c.secret,
          QStringLiteral("a code that a message wrapped is read too"));
    JoinCode v6 = c;
    v6.server.host = QStringLiteral("2001:db8::7");
    v6.server.port = 4433;
    v6.server.quicPort = 7843;
    check(parseJoinCode(v6.link(), &back) && back.server.host == "2001:db8::7" && back.server.port == 4433 && back.server.quicPort == 7843,
          QStringLiteral("an IPv6 server and a test relay's ports go through the link"), v6.link());
    QStringList sentences;
    bool allRefused = true;
    QString bad = c.text();
    const QStringList wrong = {
        QStringLiteral("qbserver1~sync.example.org~-~Zm9vYmFyYmF6cXV4cXV1eGNvcmdlZ3JhdWx0Z2FycGx5"),
        QStringLiteral("hello"),
        QString(c.text()).replace(QStringLiteral("~") + c.endpoint, QStringLiteral("~1234")),
        c.text().left(c.text().lastIndexOf(QLatin1Char('~'))),
        QString(c.text()).replace(c.uuid, QStringLiteral("../../x")),
        QString(c.text()).replace(QString::fromLatin1(c.secret.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)), QStringLiteral("short")),
        QStringLiteral("quillbinder://join?nothing=1"),
        QString(),
    };
    for (const QString &w : wrong) {
        QString s;
        const bool ok = parseJoinCode(w, nullptr, &s);
        allRefused = allRefused && !ok && !s.isEmpty();
        sentences << s;
    }
    check(allRefused, QStringLiteral("a server code, another text, a missing or broken part and a broken link are refused, each with a sentence"),
          sentences.join(QStringLiteral(" | ")));
    check(sentences.first().contains(QStringLiteral("server code")), QStringLiteral("... a server code is named as such"), sentences.first());
    // the host's proof of the secret in the pairing (Pairing.h)
    const QByteArray a(32, 'a'), b(32, 'b'), n1(32, '1'), n2(32, '2');
    check(net::joinProof(c.secret, a, b, n1, n2) == net::joinProof(c.secret, a, b, n1, n2) && net::joinProof(c.secret, a, b, n1, n2) != net::joinProof(QByteArray(32, 'x'), a, b, n1, n2) &&
              net::joinProof(c.secret, a, b, n1, n2) != net::joinProof(c.secret, b, a, n1, n2),
          QStringLiteral("the host's proof depends on the secret and on both devices' keys"));
    check(kJoinCodeMs == 10 * 60 * 1000 && Service::kMaxInvites == 5, QStringLiteral("a code is good for 10 minutes; at most 5 invitations are open"));
}

// ---------------------------------------------------------------- 2. QR codes

static void testQr()
{
    std::printf("---- QR codes\n");
    check(qr::available(), QStringLiteral("this build has ZXing-C++ (QR codes)"));
    const QString link = sampleCode().link();
    const QImage img = qr::encode(link, 4);
    check(!img.isNull() && img.width() == img.height() && img.width() > 100, QStringLiteral("the link is written as a QR code"),
          QStringLiteral("%1 x %2").arg(img.width()).arg(img.height()));
    check(qr::decode(img) == link, QStringLiteral("... and read back"), qr::decode(img));
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        img.save(shots + QStringLiteral("/wan3-qr.png"));
    }
    const QImage turned = img.transformed(QTransform().rotate(90)).scaled(img.size() * 0.6);
    check(qr::decode(turned) == link, QStringLiteral("... also turned and smaller"));
    QImage frame(2400, 1800, QImage::Format_RGB32);
    frame.fill(QColor(200, 196, 190));
    {
        QPainter p(&frame);
        p.drawImage(QRect(800, 400, 900, 900), img);
    }
    check(qr::readFrame(frame) == link, QStringLiteral("... and from a large camera frame (the tablet's scanner)"));
    QImage blank(400, 400, QImage::Format_Grayscale8);
    blank.fill(255);
    check(qr::decode(blank).isEmpty() && qr::encode(QString()).isNull(), QStringLiteral("no code in a blank picture; nothing written for no text"));
}

// ---------------------------------------------------------------- 3. joining over the internet with a code

struct JoinWatch {
    QObject ctx;
    QList<QStringList> asked;   // uuid, name, title
    QList<QVariantList> ended;  // uuid, name, joined
    QList<QVariantList> done;   // ok, uuid, folderOrReason
    QStringList steps;
    void watchHost(Service *s)
    {
        QObject::connect(s, &Service::joinAsked, &ctx, [this](const QString &u, const QString &n, const QString &t) { asked << QStringList{u, n, t}; });
        QObject::connect(s, &Service::joinAskEnded, &ctx, [this](const QString &u, const QString &n, bool j) { ended << QVariantList{u, n, j}; });
    }
    void watchGuest(Service *s)
    {
        QObject::connect(s, &Service::codeJoinFinished, &ctx, [this](bool ok, const QString &u, const QString &f) { done << QVariantList{ok, u, f}; });
        QObject::connect(s, &Service::codeJoinStep, &ctx, [this](const QString &st) { steps << st; });
    }
};

static bool pairedWith(Dev &a, Dev &b)
{
    for (const net::PeerRecord &r : a.svc->peers()->peers())
        if (r.deviceId() == b.deviceId())
            return true;
    return false;
}

static void testJoinOverRelay(const QString &tmp, Relay &relay)
{
    std::printf("---- a device that never paired joins over the internet with a code\n");
    auto H = makeDev(tmp, QStringLiteral("Desk"), true);
    auto C = makeDev(tmp, QStringLiteral("Tablet"), true);
    const Made m = makeProject(tmp, QStringLiteral("Far Novel"));
    QString err;
    const QString uuid = H->svc->shareProject(m.folder, &err);
    check(!uuid.isEmpty(), QStringLiteral("the host shares a project"), err);
    QString why;
    check(!H->svc->invite(uuid, &why).isValid() && why.contains(QStringLiteral("internet")),
          QStringLiteral("no invitation while sync over the internet is off (a sentence says so)"), why);
    QString e1, e2;
    check(wanOn(*H, relay.server(), 0, &e1) && wanOn(*C, relay.server(), 0, &e2) &&
              waitFor([&] { return H->svc->wanState().relay == QBWAN_OK && C->svc->wanState().relay == QBWAN_OK; }, 20000),
          QStringLiteral("both devices are online at the test relay"), e1 + e2);
    const JoinCode code = H->svc->invite(uuid, &why);
    check(code.isValid() && code.endpoint == H->svc->wanState().id && code.uuid == uuid && code.server.host == relay.server().host &&
              H->svc->inviteOpen(code.secret),
          QStringLiteral("the host makes an invitation: its server, its endpoint, the project, a one-time secret"), why);
    check(!pairedWith(*H, *C) && !pairedWith(*C, *H), QStringLiteral("the two devices never paired"));

    JoinWatch w;
    w.watchHost(H->svc.get());
    w.watchGuest(C->svc.get());
    JoinCode parsed;
    check(parseJoinCode(code.link(), &parsed) && C->svc->joinWithCode(parsed, &why), QStringLiteral("the other device joins with the link's code"), why);
    check(waitFor([&] { return !w.asked.isEmpty(); }, 30000) && w.asked.first().value(0) == uuid && w.asked.first().value(1) == QLatin1String("Tablet") &&
              w.asked.first().value(2) == QLatin1String("Far Novel"),
          QStringLiteral("the host's writer is asked, with the device's name and the project's title"),
          w.asked.isEmpty() ? w.done.isEmpty() ? QStringLiteral("nothing came") : w.done.first().value(2).toString() : w.asked.first().join(QLatin1Char('|')));
    // (Windows 0.106.0's proof, Android: the host was asked before the guest's own step ASKING came in on an emulated tablet; the
    // guest's step is waited for, as the host's question is)
    check(waitFor([&] { return w.steps.contains(QStringLiteral("ASKING")); }, 15000) && w.steps.contains(QStringLiteral("CONNECTING")) && w.done.isEmpty(),
          QStringLiteral("... the other device waits for the answer"), w.steps.join(QLatin1Char(' ')));
    H->svc->answerJoin(true, Role::Editor);
    check(waitFor([&] { return !w.done.isEmpty(); }, 40000) && w.done.first().value(0).toBool(), QStringLiteral("the host's yes: the join finishes"),
          w.done.isEmpty() ? QString() : w.done.first().value(2).toString());
    const QString replica = w.done.isEmpty() ? QString() : w.done.first().value(2).toString();
    check(!replica.isEmpty() && waitFor([&] { return ready(*C, uuid) && treeHash(replica) == treeHash(m.folder); }, 40000),
          QStringLiteral("... the copy is whole and equals the host's folder"), replica);
    check(pairedWith(*H, *C) && pairedWith(*C, *H), QStringLiteral("... both devices are paired now"));
    RegistryEntry he;
    check(H->svc->registry()->find(uuid, &he) && he.access.value(C->deviceId()).toString() == QLatin1String("editor"),
          QStringLiteral("... and the device has the access the writer chose (editor)"));
    check(!w.ended.isEmpty() && w.ended.first().value(2).toBool() && w.ended.first().value(1).toString() == QLatin1String("Tablet"),
          QStringLiteral("... the host's question ends with \"joined\""));
    const QString hostId = H->svc->wanState().id;
    check(C->svc->hostLinkAddress(uuid) == wanAddress(hostId), QStringLiteral("the link runs over the internet (the host's endpoint)"),
          C->svc->hostLinkAddress(uuid));
    check(!H->svc->inviteOpen(code.secret), QStringLiteral("the code is used: good no more"));
    // the network state of the status icons, here and as W_NET to a window
    check(waitFor([&] {
              const QJsonObject h = H->svc->netJson(uuid), c = C->svc->netJson(uuid);
              return h.value(QStringLiteral("host")).toBool() && h.value(QStringLiteral("connected")).toBool() && h.value(QStringLiteral("overWan")).toBool() &&
                     h.value(QStringLiteral("peers")).toInt() == 1 && h.value(QStringLiteral("online")).toBool() && c.value(QStringLiteral("client")).toBool() &&
                     c.value(QStringLiteral("connected")).toBool() && c.value(QStringLiteral("overWan")).toBool();
          }, 15000),
          QStringLiteral("the network state: host, client, connected over the internet, online at the server"),
          QString::fromUtf8(QJsonDocument(H->svc->netJson(uuid)).toJson(QJsonDocument::Compact) + " " + QJsonDocument(C->svc->netJson(uuid)).toJson(QJsonDocument::Compact)));
    {
        Win cw;
        check(cw.open(*C->svc, replica), QStringLiteral("a window on the other device"), cw.error);
        check(cw.client && waitFor([&] { return cw.client->netState().value(QStringLiteral("overWan")).toBool(); }, 10000),
              QStringLiteral("... its window gets the network state (W_NET) for the icons of another process"),
              cw.client ? QString::fromUtf8(QJsonDocument(cw.client->netState()).toJson(QJsonDocument::Compact)) : QString());
        check(cw.client && cw.edit(m.ch1, QStringLiteral("Written by a device that came with a code.")) &&
                  waitFor([&] { return readAll(m.folder + "/content/" + m.ch1 + "/text.md").contains("came with a code"); }, 20000),
              QStringLiteral("... and an edit there reaches the host"));
    }

    // 0.103.0 (item 214): a code for another project of a host that is paired already: the host's writer is asked, nothing is paired again
    {
        Made m2 = makeProject(tmp + "/second", QStringLiteral("Second"));
        QString e3;
        const QString u2 = H->svc->shareProject(m2.folder, &e3);
        const JoinCode c2 = H->svc->invite(u2, &e3);
        QStringList asked;
        QObject ctx;
        QObject::connect(H->svc.get(), &Service::accessAsked, &ctx, [&](const QString &d, const QString &, const QString &u) { asked << d + QLatin1Char('|') + u; });
        JoinWatch again;
        again.watchHost(H->svc.get());
        again.watchGuest(C->svc.get());
        const int peers = int(H->svc->peers()->peers().size());
        check(c2.isValid() && C->svc->joinWithCode(c2, &e3) && waitFor([&] { return !asked.isEmpty(); }, 30000) && asked.first() == C->deviceId() + QLatin1Char('|') + u2 && again.asked.isEmpty(),
              QStringLiteral("item 214: a join code between two devices that are paired: the host is asked for that project"), e3 + asked.join(QLatin1Char(' ')));
        H->svc->answerAccessAsk(C->deviceId(), u2, Role::Reader);
        check(waitFor([&] { return !again.done.isEmpty(); }, 30000) && again.done.first().value(0).toBool() && again.done.first().value(1).toString() == u2,
              QStringLiteral("... and lets it in"), again.done.isEmpty() ? QString() : again.done.first().value(2).toString());
        check(waitFor([&] { return ready(*C, u2); }, 40000) && C->svc->hostLinkAddress(u2) == wanAddress(hostId) && int(H->svc->peers()->peers().size()) == peers,
              QStringLiteral("... its copy comes over the internet, and nothing was paired a second time"), C->svc->hostLinkAddress(u2));
        RegistryEntry e2;
        check(H->svc->registry()->find(u2, &e2) && e2.access.value(C->deviceId()).toString() == QLatin1String("reader"), QStringLiteral("... with the access the writer chose"));
        H->svc->endInvite(c2.secret);
    }

    std::printf("---- refusals\n");
    auto D = makeDev(tmp, QStringLiteral("Phone"), true);
    check(wanOn(*D, relay.server()) && waitFor([&] { return D->svc->wanState().relay == QBWAN_OK; }, 20000), QStringLiteral("a third device is online"));
    JoinWatch w2;
    w2.watchHost(H->svc.get());
    w2.watchGuest(D->svc.get());
    check(D->svc->joinWithCode(code, &why) && waitFor([&] { return !w2.done.isEmpty(); }, 30000) && !w2.done.first().value(0).toBool() &&
              w2.done.first().value(2).toString() == QLatin1String("JOIN_EXPIRED") && w2.asked.isEmpty(),
          QStringLiteral("the same code a second time: refused (once), the host is not asked"),
          w2.done.isEmpty() ? why : w2.done.first().value(2).toString());
    w2.done.clear();
    JoinCode closed = H->svc->invite(uuid, &why);
    H->svc->endInvite(closed.secret);
    check(closed.isValid() && D->svc->joinWithCode(closed, &why) && waitFor([&] { return !w2.done.isEmpty(); }, 30000) &&
              w2.done.first().value(2).toString() == QLatin1String("JOIN_EXPIRED") && w2.asked.isEmpty(),
          QStringLiteral("a code whose invitation window was closed: refused"), w2.done.isEmpty() ? why : w2.done.first().value(2).toString());
    w2.done.clear();
    JoinCode tampered = H->svc->invite(uuid, &why);
    const QByteArray realSecret = tampered.secret;
    tampered.secret[0] = char(tampered.secret.at(0) ^ 1);
    check(D->svc->joinWithCode(tampered, &why) && waitFor([&] { return !w2.done.isEmpty(); }, 30000) &&
              w2.done.first().value(2).toString() == QLatin1String("JOIN_EXPIRED") && w2.asked.isEmpty() && H->svc->inviteOpen(realSecret),
          QStringLiteral("a changed secret is refused at the connection's first step; the host is not asked, its code stays good"),
          w2.done.isEmpty() ? why : w2.done.first().value(2).toString());
    H->svc->endInvite(realSecret);
    w2.done.clear();
    const JoinCode refusedCode = H->svc->invite(uuid, &why);
    check(D->svc->joinWithCode(refusedCode, &why) && waitFor([&] { return !w2.asked.isEmpty(); }, 30000), QStringLiteral("a new code: the host is asked"));
    H->svc->answerJoin(false);
    check(waitFor([&] { return !w2.done.isEmpty(); }, 30000) && w2.done.first().value(2).toString() == QLatin1String("JOIN_REFUSED") &&
              !pairedWith(*H, *D) && !pairedWith(*D, *H) && !(H->svc->registry()->find(uuid, &he) && he.access.contains(D->deviceId())) &&
              !w2.ended.isEmpty() && !w2.ended.last().value(2).toBool(),
          QStringLiteral("the host's no: JOIN_REFUSED, nothing paired, no access"), w2.done.isEmpty() ? QString() : w2.done.first().value(2).toString());
    check(!H->svc->inviteOpen(refusedCode.secret), QStringLiteral("... and that code is used up too"));
    QString none;
    check(!C->svc->invite(uuid, &none).isValid() && !none.isEmpty(), QStringLiteral("a device that does not host the project cannot invite"), none);
    // a code for another server than the one the host is online at: the host is not reached there
    w2.done.clear();
    w2.asked.clear();
    JoinCode other = H->svc->invite(uuid, &why);
    other.server.pin = QString(64, QLatin1Char('d'));
    check(D->svc->joinWithCode(other, &why) && waitFor([&] { return !w2.done.isEmpty(); }, 60000) && !w2.done.first().value(0).toBool() && w2.asked.isEmpty(),
          QStringLiteral("a code with another server: not joined, the host is not asked"), w2.done.isEmpty() ? why : w2.done.first().value(2).toString());
    H->svc->endInvite(other.secret);
    // the 10 minutes: a host with a clock of the suite's own
    {
        ManualClock clock;
        auto X = std::make_unique<Dev>();
        X->name = QStringLiteral("Clocked");
        X->dir = tmp + QStringLiteral("/Clocked");
        X->id = net::DeviceIdentity::createEphemeral(X->name);
        Service::Config cfg;
        cfg.dir = X->dir;
        cfg.identity = X->id.get();
        cfg.deviceName = X->name;
        cfg.address = QHostAddress::LocalHost;
        cfg.port = 0;
        cfg.discovery = false;
        cfg.localSocket = false;
        cfg.wanOnly = true;
        cfg.clock = &clock;
        X->svc = std::make_unique<Service>(cfg);
        X->svc->start(&err);
        const Made m2 = makeProject(tmp, QStringLiteral("Timed Novel"));
        const QString u2 = X->svc->shareProject(m2.folder, &err);
        check(!u2.isEmpty() && wanOn(*X, relay.server()) && waitFor([&] { return X->svc->wanState().relay == QBWAN_OK; }, 20000),
              QStringLiteral("a host with the suite's clock is online"), err);
        const JoinCode timed = X->svc->invite(u2, &why);
        clock.advance(kJoinCodeMs - 1000, 60000);
        const bool before = X->svc->inviteOpen(timed.secret);
        clock.advance(2000);
        check(timed.isValid() && before && !X->svc->inviteOpen(timed.secret), QStringLiteral("a code is good for 10 minutes, not longer"));
        w2.done.clear();
        JoinWatch w3;
        w3.watchHost(X->svc.get());
        check(D->svc->joinWithCode(timed, &why) && waitFor([&] { return !w2.done.isEmpty(); }, 30000) &&
                  w2.done.first().value(2).toString() == QLatin1String("JOIN_EXPIRED") && w3.asked.isEmpty(),
              QStringLiteral("... a code that ran out is refused"), w2.done.isEmpty() ? why : w2.done.first().value(2).toString());
        X->svc->stop();
    }
    D->svc->stop();
    C->svc->stop();
    H->svc->stop();
}

// ---------------------------------------------------------------- 4. the windows and the icons

static void testScreens()
{
    std::printf("---- the invitation window, the Join window, the status icons\n");
    livesync::FakeLiveSyncControl fake;
    livesync::setLiveSyncControl(&fake);
    fake.on = true;
    fake.wanOn = true;
    JoinCode c = sampleCode();
    fake.inviteCode = c;
    collab::ProjectStatus ps;
    ps.valid = true;
    ps.uuid = c.uuid;
    ps.title = QStringLiteral("Far Novel");
    ps.role = collab::ShareRole::Host;
    ps.state = collab::ShareState::UpToDate;
    fake.status.setProject(ps);
    {
        livesync::InviteDialog *d = livesync::showInviteDialog(nullptr, c.uuid);
        QTest::qWait(150);
        auto *code = d->findChild<QLineEdit *>(QStringLiteral("inviteCode"));
        auto *link = d->findChild<QLineEdit *>(QStringLiteral("inviteLink"));
        auto *qrLabel = d->findChild<QLabel *>(QStringLiteral("inviteQr"));
        auto *time = d->findChild<QLabel *>(QStringLiteral("inviteTime"));
        check(fake.calls.contains(QStringLiteral("invite:") + c.uuid) && code && code->text() == c.text() && link && link->text() == c.link(),
              QStringLiteral("the invitation window asks for a code and shows the code and the link"), fake.calls.join(QLatin1Char(' ')));
        check(qrLabel && !qrLabel->pixmap().isNull() && qr::decode(qrLabel->pixmap().toImage()) == c.link(),
              QStringLiteral("... and the QR code, which reads back as the link"));
        check(time && (time->text().contains(QStringLiteral("10:00")) || time->text().contains(QStringLiteral("9:5"))), QStringLiteral("... and how long it is good"),
              time ? time->text() : QString());
        check(!d->isModal(), QStringLiteral("... it does not block"));
        shot(d, QStringLiteral("wan3-invite.png"));
        emit fake.joinAsked(c.uuid, QStringLiteral("Tablet"), QStringLiteral("Far Novel"));
        QTest::qWaitFor([&] { return d->findChild<QLabel *>(QStringLiteral("inviteAskText")) && d->findChild<QLabel *>(QStringLiteral("inviteAskText"))->isVisible(); }, 5000); // (405: waits for the state, at most 5 s)
        auto *ask = d->findChild<QLabel *>(QStringLiteral("inviteAskText"));
        auto *reader = d->findChild<QPushButton *>(QStringLiteral("inviteAllowReader"));
        check(ask && ask->isVisible() && ask->text().contains(QStringLiteral("Tablet")) && ask->text().contains(QStringLiteral("Far Novel")),
              QStringLiteral("a device asks: the window names it and the project"), ask ? ask->text() : QString());
        shot(d, QStringLiteral("wan3-invite-ask.png"));
        if (reader)
            reader->click();
        check(fake.calls.contains(QStringLiteral("answerjoin:1:%1").arg(int(livesync::AccessEntry::Reader))), QStringLiteral("Allow as Reader answers yes, as a reader"),
              fake.calls.join(QLatin1Char(' ')));
        emit fake.joinAskEnded(c.uuid, QStringLiteral("Tablet"), true);
        QTest::qWaitFor([&] { return d->findChild<QLabel *>(QStringLiteral("inviteResult")) && d->findChild<QLabel *>(QStringLiteral("inviteResult"))->text().contains(QStringLiteral("Tablet")); }, 5000); // (405: waits for the state, at most 5 s)
        auto *result = d->findChild<QLabel *>(QStringLiteral("inviteResult"));
        check(result && result->text().contains(QStringLiteral("Tablet")) && code->text().isEmpty(),
              QStringLiteral("the end is told; the used code is no longer shown"), result ? result->text() : QString());
        auto *again = d->findChild<QPushButton *>(QStringLiteral("inviteNew"));
        if (again)
            again->click();
        check(code->text() == c.text(), QStringLiteral("New Code shows a new one"));
        d->close();
        QTest::qWaitFor([&] { return fake.calls.contains(QStringLiteral("endinvite:") + c.uuid); }, 5000); // (405: waits for the state, at most 5 s)
        check(fake.calls.contains(QStringLiteral("endinvite:") + c.uuid), QStringLiteral("closing the window ends the invitation"), fake.calls.join(QLatin1Char(' ')));
        fake.inviteError = QStringLiteral("Turn on sync over the internet first (File > Options > Live Sync).");
        livesync::InviteDialog *e = livesync::showInviteDialog(nullptr, c.uuid);
        QTest::qWaitFor([&] { return e->findChild<QLabel *>(QStringLiteral("inviteResult")) && e->findChild<QLabel *>(QStringLiteral("inviteResult"))->text() == fake.inviteError; }, 5000); // (405: waits for the state, at most 5 s)
        auto *er = e->findChild<QLabel *>(QStringLiteral("inviteResult"));
        check(er && er->text() == fake.inviteError, QStringLiteral("no invitation possible: the window says why"));
        e->close();
        fake.inviteError.clear();
    }
    {
        livesync::setPendingJoinCode(c.link());
        livesync::JoinDialog *j = livesync::showJoinDialog(nullptr);
        QTest::qWait(150);
        auto *field = j->findChild<QLineEdit *>(QStringLiteral("joinCodeField"));
        auto *button = j->findChild<QPushButton *>(QStringLiteral("joinCodeButton"));
        auto *note = j->findChild<QLabel *>(QStringLiteral("joinCodeNote"));
        check(field && field->text() == c.link() && button && button->isEnabled(), QStringLiteral("a link that was opened fills the Join window's code field"));
        check(livesync::takePendingJoinCode().isEmpty(), QStringLiteral("... and is taken once"));
        shot(j, QStringLiteral("wan3-join.png"));
        field->setText(QStringLiteral("qbserver1~sync.example.org~-~Zm9vYmFyYmF6cXV4cXV1eGNvcmdlZ3JhdWx0Z2FycGx5"));
        check(!button->isEnabled() && note && note->isVisible() && note->text().contains(QStringLiteral("server code")),
              QStringLiteral("a server code pasted: Join with Code is off, a sentence says why"), note ? note->text() : QString());
        field->setText(c.text());
        button->click();
        check(fake.calls.contains(QStringLiteral("joincode:") + c.text()), QStringLiteral("Join with Code joins with the pasted code"));
        emit fake.joinFinished(c.uuid, false, livesync::codeJoinReasonText(QStringLiteral("JOIN_REFUSED")));
        QTest::qWaitFor([&] { return j->findChild<QLabel *>(QStringLiteral("joinNote")) && j->findChild<QLabel *>(QStringLiteral("joinNote"))->text().contains(QStringLiteral("did not let this device in")); }, 5000); // (405: waits for the state, at most 5 s)
        auto *jn = j->findChild<QLabel *>(QStringLiteral("joinNote"));
        check(jn && jn->text().contains(QStringLiteral("did not let this device in")), QStringLiteral("a refusal is told in words"), jn ? jn->text() : QString());
        auto *scan = j->findChild<QPushButton *>(QStringLiteral("joinScan"));
#ifdef Q_OS_ANDROID
        check(scan && !scan->isHidden() == bool(livesync::qrScanner()), QStringLiteral("Scan QR Code... is there where a scanner is"));
#else
        check(scan && scan->isHidden(), QStringLiteral("Scan QR Code... only on the tablet (here: paste)"));
#endif
        j->close();
    }
    QStringList reasons;
    for (const QString &r : {QStringLiteral("JOIN_EXPIRED"), QStringLiteral("JOIN_REFUSED"), QStringLiteral("JOIN_PROOF"), QStringLiteral("NO_DIRECT_PATH"),
                             QStringLiteral("CONNECT_FAILED"), QStringLiteral("NO_ACCESS"), QStringLiteral("CANCELED")})
        reasons << livesync::codeJoinReasonText(r);
    check(QSet<QString>(reasons.begin(), reasons.end()).size() == reasons.size() && !reasons.join(QString()).contains(QStringLiteral("JOIN_")),
          QStringLiteral("each end of a join has a sentence of its own"));
    {
        NetStatusIcons icons;
        icons.setAllowed(true);
        QWidget holder;
        auto *lay = new QHBoxLayout(&holder);
        auto *ni = new NetStatusIcons(&holder);
        lay->addWidget(ni);
        holder.show();
        using NS = livesync::LiveSyncControl::NetState;
        NS off;
        fake.net = off;
        fake.on = false;
        ni->refresh();
        check(ni->isHidden() && ni->markCount() == 0, QStringLiteral("Live Sync off: no icons"));
        NS s;
        s.on = true;
        s.wan = false;
        fake.on = true;
        fake.net = s;
        ni->refresh();
        check(!ni->isHidden() && ni->markCount() == 1 && ni->tipOf(0).startsWith(QStringLiteral("Offline")), QStringLiteral("no shared project: the Online/Offline mark only (Offline)"),
              ni->tipOf(0));
        const struct {
            const char *name;
            NS st;
            QStringList words;
        } cases[] = {
            {"wan3-icons-host-local.png", [] { NS n; n.on = n.wan = n.online = true; n.server = QStringLiteral("sync.example.org"); n.host = true; n.connected = true; n.peers = 2; return n; }(),
             {QStringLiteral("Online at the sync server (sync.example.org)"), QStringLiteral("Local"), QStringLiteral("Host"), QStringLiteral("Connected")}},
            {"wan3-icons-client-wan-transfer.png", [] { NS n; n.on = n.wan = n.online = true; n.client = true; n.connected = true; n.overWan = true; n.transfer = true; return n; }(),
             {QStringLiteral("Online"), QStringLiteral("WAN"), QStringLiteral("Client"), QStringLiteral("Data transfer")}},
            {"wan3-icons-client-not-connected.png", [] { NS n; n.on = n.wan = true; n.client = true; return n; }(),
             {QStringLiteral("Offline"), QStringLiteral("No connection"), QStringLiteral("Client"), QStringLiteral("Not connected")}},
        };
        for (const auto &k : cases) {
            fake.nets.insert(c.uuid, k.st);
            ni->setProjectUuid(c.uuid);
            QTest::qWait(30);
            bool all = ni->markCount() == 4;
            QStringList tips;
            for (int i = 0; i < 4; ++i) {
                tips << ni->tipOf(i);
                all = all && ni->tipOf(i).startsWith(k.words.at(i));
            }
            check(all, QStringLiteral("the icons and their words: %1").arg(k.words.join(QStringLiteral(", "))), tips.join(QStringLiteral(" | ")));
            if (!shots.isEmpty()) {
                QDir().mkpath(shots);
                ni->grab().scaled(ni->size() * 4).save(shots + QLatin1Char('/') + QLatin1String(k.name));
            }
        }
        check(ni->accessibleDescription().contains(QStringLiteral("Not connected")), QStringLiteral("a screen reader hears the same words"));
    }
    livesync::setLiveSyncControl(nullptr);
}

// ---------------------------------------------------------------- 5. the link handler

static void testHandler()
{
    std::printf("---- the link handler\n");
    QObject ctx;
    int opened = 0;
    QObject::connect(&joinlink::Notifier::instance(), &joinlink::Notifier::linkOpened, &ctx, [&] { ++opened; });
    joinlink::open(sampleCode().link());
    check(opened == 1 && isJoinLink(livesync::takePendingJoinCode()), QStringLiteral("a link that reaches the program is kept for the Join window, and told"));
    check(joinlink::answer() == joinlink::Answer::Unasked, QStringLiteral("not asked yet: no handler"));
    joinlink::follow(true);
    check(!joinlink::isRegistered(), QStringLiteral("WAN on without the writer's yes: nothing is registered"));
#if defined(Q_OS_ANDROID)
    QString why;
    check(joinlink::registerHandler(&why) && joinlink::isRegistered(), QStringLiteral("Android: the activity alias for quillbinder:// links is switched on"), why);
    // a VIEW intent with a link, as a browser or a message app sends it: Qt hands it to the program's URL handler
    QDesktopServices::setUrlHandler(QStringLiteral("quillbinder"), &joinlink::Notifier::instance(), "openUrl");
    opened = 0;
    const QString link = sampleCode().link();
    const QJniObject ctxj(QNativeInterface::QAndroidApplication::context());
    QJniObject uri = QJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
                                                        QJniObject::fromString(link).object<jstring>());
    QJniObject intent("android/content/Intent", "(Ljava/lang/String;Landroid/net/Uri;)V",
                      QJniObject::fromString(QStringLiteral("android.intent.action.VIEW")).object<jstring>(), uri.object());
    intent.callObjectMethod("setPackage", "(Ljava/lang/String;)Landroid/content/Intent;",
                            ctxj.callObjectMethod("getPackageName", "()Ljava/lang/String;").object<jstring>());
    intent.callObjectMethod("addFlags", "(I)Landroid/content/Intent;", jint(0x10000000 | 0x20000000)); // NEW_TASK | SINGLE_TOP
    ctxj.callMethod<void>("startActivity", "(Landroid/content/Intent;)V", intent.object());
    check(waitFor([&] { return opened > 0; }, 15000) && livesync::takePendingJoinCode() == link,
          QStringLiteral("Android: a VIEW intent with a quillbinder:// link reaches the Join window's code"));
    check(joinlink::unregisterHandler(&why) && !joinlink::isRegistered(), QStringLiteral("Android: switched off again"), why);
#elif defined(Q_OS_WIN)
    qputenv("QB_TEST_SHELL_CLASSES", QStringLiteral("HKEY_CURRENT_USER\\Software\\QuillbinderTest%1\\Classes").arg(QCoreApplication::applicationPid()).toUtf8());
    QString why;
    check(joinlink::registerHandler(&why) && joinlink::isRegistered(), QStringLiteral("Windows: the registry keys for quillbinder:// links are made"), why);
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    check(reg.childGroups().contains(QStringLiteral("quillbinder")) && reg.contains(QStringLiteral("quillbinder/URL Protocol")) &&
              reg.value(QStringLiteral("quillbinder/shell/open/command/Default")).toString().endsWith(QStringLiteral("\"%1\"")),
          QStringLiteral("... with \"URL Protocol\" and the command with the link"));
    check(joinlink::unregisterHandler(&why) && !joinlink::isRegistered() && !QSettings(winshell::classesKey(), QSettings::NativeFormat).childGroups().contains(QStringLiteral("quillbinder")),
          QStringLiteral("Windows: removed again"), why);
    QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software"), QSettings::NativeFormat).remove(QStringLiteral("QuillbinderTest%1").arg(QCoreApplication::applicationPid()));
#else
    const QString mime = joinlink::mimeAppsFile();
    QDir().mkpath(QFileInfo(mime).absolutePath());
    {
        QFile f(mime);
        f.open(QIODevice::WriteOnly);
        f.write("[Default Applications]\ntext/html=firefox.desktop;\n\n[Added Associations]\nimage/png=gimp.desktop;\n");
    }
    QString why;
    check(joinlink::registerHandler(&why) && joinlink::isRegistered(), QStringLiteral("Linux: the link handler is made"), why);
    const QString desk = QString::fromUtf8(readAll(joinlink::desktopFile()));
    const QString apps = QString::fromUtf8(readAll(mime));
    check(desk.contains(QStringLiteral("MimeType=x-scheme-handler/quillbinder;")) && desk.contains(QStringLiteral("Exec=") + joinlink::openCommand()) &&
              joinlink::openCommand().endsWith(QStringLiteral(" %u")) && desk.contains(QStringLiteral("NoDisplay=true")),
          QStringLiteral("... the .desktop file in the user's applications folder (Exec with the link, no menu entry)"), desk);
    check(apps.contains(QStringLiteral("x-scheme-handler/quillbinder=quillbinder-join.desktop;")) && apps.contains(QStringLiteral("text/html=firefox.desktop;")) &&
              apps.contains(QStringLiteral("image/png=gimp.desktop;")),
          QStringLiteral("... and the default in mimeapps.list; the other entries stay"), apps);
    joinlink::setAnswer(joinlink::Answer::Yes);
    joinlink::follow(false);
    const QString after = QString::fromUtf8(readAll(mime));
    check(!QFileInfo::exists(joinlink::desktopFile()) && !after.contains(QStringLiteral("quillbinder")) && after.contains(QStringLiteral("text/html=firefox.desktop;")) &&
              !joinlink::isRegistered(),
          QStringLiteral("WAN off: the handler is removed, the other entries stay"), after);
    joinlink::follow(true);
    check(joinlink::isRegistered(), QStringLiteral("WAN on with the writer's yes: made again"));
    joinlink::setAnswer(joinlink::Answer::No);
    joinlink::follow(true);
    check(!joinlink::isRegistered(), QStringLiteral("the writer's no: removed"));
#endif
    joinlink::setAnswer(joinlink::Answer::Unasked);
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderWan3Test"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderWan3Test"));
    QApplication app(argc, argv);
    if (argc > 1)
        shots = QString::fromLocal8Bit(argv[1]);
    timeFactor = qBound(1, qEnvironmentVariableIntValue("QB_ST_TIME_FACTOR"), 10);
    AppSettings::instance().load();
    theme::apply();
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();

    testCode();
    testQr();
    testScreens();
    testHandler();
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        check(true, QStringLiteral("(this build has no Botan TLS: the service checks are skipped)"));
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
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
        testJoinOverRelay(tmp, relay);
    }
    if (relay.proc) {
        relay.command(QStringLiteral("quit"));
        relay.proc->waitForFinished(5000);
        delete relay.proc;
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
