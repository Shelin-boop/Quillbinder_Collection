// 1.0 (item 164, card N2): libqbwan, the WAN library of Live Sync over the internet, through the program's side
// (core/WanEngine.h), on Linux, Windows and the Android suites' app. Checked:
//   - WAN off: a started main window has loaded nothing of the library (no module in the process); only WanEngine.cpp
//     opens it
//   - the library's table and version (iroh 1.x); the device's internet key in the key store (made once, kept)
//   - a test relay (engines/qbwan/testrelay: iroh-relay's server with a self-signed certificate, a secret and the sync
//     server's limits): on Linux and Windows the suite starts it; on Android the runner does (QB_WAN_TEST_RELAY, the
//     emulator reaches the runner as 10.0.2.2)
//   - two endpoints connect through it by their ids (under 5 s, the relay's limits as the install script sets them) and
//     get a direct path; data both ways, intact; the relay stopped during the direct connection: the stream goes on
//   - a test switch without IP transports: the path stays "relayed"
//   - a wrong pin, no secret, a wrong secret: refused, each with its own code; bad arguments refused
//   - a clean close: the other side reads everything, then the end
// (./qb_wan1_tests [shots]; exit code = number of failed checks)
#include "core/WanEngine.h"
#include "core/crypto/KeyStore.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <cstdio>
#include <functional>
#include <map>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace qb;

static int failures = 0;
static int timeFactor = 1;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    if (ok) {
        std::printf("PASS %s\n", qPrintable(what));
    } else {
        ++failures;
        std::printf("FAIL %s%s%s\n", qPrintable(what), detail.isEmpty() ? "" : " -- ", qPrintable(detail.left(600)));
    }
    std::fflush(stdout);
}

static bool waitFor(const std::function<bool()> &cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > qint64(ms) * timeFactor)
            return false;
        QTest::qWait(20);
    }
    return true;
}

static bool libraryMapped()
{
#if defined(Q_OS_WIN)
    return GetModuleHandleW(L"qbwan.dll") != nullptr;
#else
    QFile maps(QStringLiteral("/proc/self/maps"));
    return maps.open(QIODevice::ReadOnly) && maps.readAll().contains("libqbwan");
#endif
}

// a thread of the library's runtime (its worker threads are named "qbwan")
static bool libraryThreads()
{
#if defined(Q_OS_WIN)
    return false;   // (Windows: the module check above covers it: no module, no thread)
#else
    QDirIterator it(QStringLiteral("/proc/self/task"), QDir::Dirs | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        QFile comm(it.next() + QStringLiteral("/comm"));
        if (comm.open(QIODevice::ReadOnly) && comm.readAll().startsWith("qbwan"))
            return true;
    }
    return false;
#endif
}

// ---- the test relay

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
    r->proc->start(bin, {QStringLiteral("--secret"), QStringLiteral("wan1-secret-") + QString::number(QCoreApplication::applicationPid())});
    if (!r->proc->waitForStarted(10000) || !waitFor([&] { r->proc->waitForReadyRead(50); return r->proc->canReadLine(); }, 20000)) {
        *why = QStringLiteral("the test relay did not answer: ") + r->proc->errorString();
        return false;
    }
    return parseRelay(r->proc->readLine(), r) || (*why = QStringLiteral("the relay's line is not readable"), false);
#endif
}

// ---- an endpoint with what came in

struct Side {
    std::unique_ptr<wan::Endpoint> ep;
    std::map<quint64, QByteArray> got;
    std::map<quint64, bool> ended;
    std::map<quint64, int> paths;
    quint64 incoming = 0;
    QString incomingPeer;
    int connectStatus = 1;
    QString connectText;
    int closedStatus = 1;
    QString closedText;

    void drainReads(quint64 c)
    {
        char buf[65536];
        for (;;) {
            const qint64 n = ep->read(c, buf, sizeof(buf));
            if (n > 0) {
                got[c].append(buf, int(n));
                continue;
            }
            if (n == QBWAN_CLOSED)
                ended[c] = true;
            break;
        }
    }
    void wire()
    {
        QObject::connect(ep.get(), &wan::Endpoint::incoming, ep.get(), [this](quint64 c, const QString &peer) {
            incoming = c;
            incomingPeer = peer;
        });
        QObject::connect(ep.get(), &wan::Endpoint::connected, ep.get(), [this](quint64, int st, const QString &t) {
            connectStatus = st;
            connectText = t;
        });
        QObject::connect(ep.get(), &wan::Endpoint::readable, ep.get(), [this](quint64 c) { drainReads(c); });
        QObject::connect(ep.get(), &wan::Endpoint::pathChanged, ep.get(), [this](quint64 c, int p, const QString &) { paths[c] = p; });
        QObject::connect(ep.get(), &wan::Endpoint::closed, ep.get(), [this](quint64 c, int st, const QString &t) {
            closedStatus = st;
            closedText = t;
            drainReads(c);
        });
    }
};

static QByteArray pattern(int size, char seed)
{
    QByteArray b(size, '\0');
    for (int i = 0; i < size; ++i)
        b[i] = char((i * 31 + seed) & 0xff);
    return b;
}

// writes all of `data`, waiting for room as the program will (the writable signal)
static bool writeAll(wan::Endpoint *ep, quint64 conn, const QByteArray &data, int ms)
{
    qint64 off = 0;
    QElapsedTimer t;
    t.start();
    while (off < data.size()) {
        const qint64 n = ep->write(conn, data.constData() + off, data.size() - off);
        if (n > 0)
            off += n;
        else if (n != QBWAN_WOULD_BLOCK)
            return false;
        if (t.elapsed() > qint64(ms) * timeFactor)
            return false;
        if (off < data.size())
            QTest::qWait(10);
    }
    return true;
}

static std::unique_ptr<Side> makeSide(const Relay &r, const QString &pin, const QString &secret, int flags, QString *err)
{
    auto s = std::make_unique<Side>();
    QByteArray key(32, '\0');
    wan::Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(key.data()));
    wan::Endpoint::Settings st;
    st.key = key;
    st.relayUrl = r.url;
    st.pin = pin;
    st.secret = secret;
    st.quicPort = r.quicPort;
    st.testFlags = flags;
    s->ep = wan::Endpoint::create(st, err);
    if (!s->ep)
        return nullptr;
    s->wire();
    return s;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderWan1Test"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderWan1Test"));
    QApplication app(argc, argv);
    timeFactor = qBound(1, qEnvironmentVariableIntValue("QB_ST_TIME_FACTOR"), 10);
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = false;
    as.backupOnOpen = false;
    theme::apply();

    // ---------------------------------------------------------------- WAN off
    std::printf("---- WAN off\n");
    {
        MainWindow w;
        w.show();
        QTest::qWait(800);
#if defined(Q_OS_ANDROID)
        // (Android: the APK's libraries may be mapped by the app's own loader; what counts is that nothing of it runs)
        std::printf("INFO libqbwan mapped into the app at its start: %s\n", libraryMapped() ? "yes" : "no");
        check(!wan::Engine::instance().isLoaded() && !libraryThreads(),
              QStringLiteral("WAN off: a started main window has opened nothing of libqbwan (no table, no thread of it)"));
#else
        check(!wan::Engine::instance().isLoaded() && !libraryMapped() && !libraryThreads(),
              QStringLiteral("WAN off: a started main window has loaded nothing of libqbwan (no module, no thread in the process)"));
#endif
        // the source: only WanEngine.cpp opens the library
        QStringList openers;
        QDirIterator it(QStringLiteral(QB_TEST_SOURCE_DIR "/src"), {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            if (f.endsWith(QLatin1String("/tools/QbWan.h")))
                continue;
            QFile file(f);
            if (file.open(QIODevice::ReadOnly)) {
                const QByteArray t = file.readAll();
                if (t.contains("qbwan_get_api") || t.contains("QBWAN_LIBRARY_"))
                    openers << QFileInfo(f).fileName();
            }
        }
        check(openers == QStringList{QStringLiteral("WanEngine.cpp")}, QStringLiteral("only core/WanEngine.cpp opens the library"),
              openers.join(QLatin1Char(' ')));
    }

    // ---------------------------------------------------------------- the library
    std::printf("---- the library and the key\n");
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
    if (!loaded) {
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }
    const QString version = wan::Engine::instance().version();
    check(version.startsWith(QLatin1String("qbwan ")) && version.contains(QLatin1String("iroh 1.")),
          QStringLiteral("its version names iroh 1.x: %1").arg(version));
    check(wan::Engine::instance().api()->version == QBWAN_API_VERSION, QStringLiteral("its table is version %1").arg(QBWAN_API_VERSION));
    {
        auto store = crypto::KeyStore::memory();
        QByteArray k1, k2;
        QString e1, e2;
        const bool made = wan::deviceKey(*store, &k1, &e1);
        const bool kept = wan::deviceKey(*store, &k2, &e2);
        QByteArray raw;
        const bool entry = store->read(wan::keyEntry(), &raw) == crypto::KeyStore::Status::Ok;
        check(made && kept && k1.size() == 32 && k1 == k2 && entry,
              QStringLiteral("the device's internet key: made once in the key store (\"%1\"), the same afterwards").arg(wan::keyEntry()), e1 + e2);
        const QString id = wan::endpointIdOf(k1);
        check(id.size() == 64 && QByteArray::fromHex(id.toLatin1()).size() == 32, QStringLiteral("its endpoint id: 64 hex digits"), id);
        store->write(wan::keyEntry(), "not-a-key");
        QByteArray k3;
        check(!wan::deviceKey(*store, &k3, &e1) && !e1.isEmpty(), QStringLiteral("a damaged key entry is refused, never replaced"), e1);
    }

    // ---------------------------------------------------------------- the relay
    std::printf("---- through the test relay\n");
    Relay relay;
    QString why;
    const bool haveRelay = startRelay(&relay, &why);
    check(haveRelay, QStringLiteral("the test relay runs (%1)").arg(relay.url), why);
    if (!haveRelay) {
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }

    {
        QString ea, eb;
        auto a = makeSide(relay, relay.pin, relay.secret, 0, &ea);
        auto b = makeSide(relay, relay.pin, relay.secret, 0, &eb);
        check(a && b, QStringLiteral("two endpoints start"), ea + eb);
        if (!a || !b) {
            std::printf("\n%d failure(s)\n", failures);
            return failures;
        }
        const bool online = waitFor([&] { return a->ep->relayStatus() == QBWAN_OK && b->ep->relayStatus() == QBWAN_OK; }, 15000);
#if !defined(Q_OS_WIN)
        check(libraryThreads(), QStringLiteral("with endpoints the library's threads run (the WAN-off check above can see them)"));
#endif
        check(online, QStringLiteral("both are online at the relay (with the pin and the secret)"),
              QStringLiteral("%1 %2 / %3 %4").arg(a->ep->relayStatus()).arg(a->ep->relayText()).arg(b->ep->relayStatus()).arg(b->ep->relayText()));
        const qbwan_endpoint_info ia = a->ep->info();
        check(QString::fromLatin1(ia.id) == a->ep->id() && ia.addresses[0] && ia.port_mapping == 1,
              QStringLiteral("its info: the id, its addresses (%1), the port mapping asked for").arg(QString::fromLatin1(ia.addresses)));

        QElapsedTimer t;
        t.start();
        QString cerr;
        const quint64 cb = b->ep->connectTo(a->ep->id(), &cerr);
        const bool up = cb != 0 && waitFor([&] { return b->connectStatus != 1 && a->incoming != 0; }, 15000);
        const qint64 ms = t.elapsed();
        check(up && b->connectStatus == QBWAN_OK && a->incomingPeer == b->ep->id(),
              QStringLiteral("B connects to A by its id; A sees B's id"), cerr + b->connectText);
        check(up && ms < 5000 * timeFactor, QStringLiteral("the set-up through the relay with the sync server's limits: %1 ms (under 5 s)").arg(ms));
        const quint64 ca = a->incoming;
        const bool direct = waitFor([&] { return b->ep->path(cb) == QBWAN_PATH_DIRECT && a->ep->path(ca) == QBWAN_PATH_DIRECT; }, 15000);
        QString addrA, addrB;
        b->ep->path(cb, &addrB);
        a->ep->path(ca, &addrA);
        check(direct, QStringLiteral("the path becomes direct on both sides (%1, %2)").arg(addrB, addrA));
        check(b->ep->peerId(cb) == a->ep->id(), QStringLiteral("the connection names its peer"));

        const QByteArray toA = pattern(1 << 20, 7), toB = pattern(256 * 1024, 3);
        const bool w1 = writeAll(b->ep.get(), cb, toA, 30000), w2 = writeAll(a->ep.get(), ca, toB, 30000);
        const bool both = waitFor([&] { return a->got[ca].size() >= toA.size() && b->got[cb].size() >= toB.size(); }, 30000);
        check(w1 && w2 && both && a->got[ca] == toA && b->got[cb] == toB,
              QStringLiteral("1 MiB from B to A and 256 KiB from A to B, intact"),
              QStringLiteral("%1 of %2, %3 of %4").arg(a->got[ca].size()).arg(toA.size()).arg(b->got[cb].size()).arg(toB.size()));

        // the relay goes away during the direct connection: the stream goes on
        const QString stopped = relay.command(QStringLiteral("stop"));
        QTest::qWait(1500);
        a->got[ca].clear();
        const QByteArray more = pattern(64 * 1024, 11);
        const bool w3 = writeAll(b->ep.get(), cb, more, 20000);
        const bool after = waitFor([&] { return a->got[ca].size() >= more.size(); }, 20000);
        check(stopped == QLatin1String("stopped") && w3 && after && a->got[ca] == more && b->ep->path(cb) == QBWAN_PATH_DIRECT,
              QStringLiteral("the relay stopped during the direct connection: 64 KiB still arrive, the path stays direct"),
              stopped + QStringLiteral(" / %1").arg(a->got[ca].size()));
        const bool noticed = waitFor([&] { return b->ep->relayStatus() != QBWAN_OK; }, 20000);
        check(noticed, QStringLiteral("... and the endpoint reports the relay as gone (%1: %2)").arg(b->ep->relayStatus()).arg(b->ep->relayText()));
        const QString started = relay.command(QStringLiteral("start"));
        const bool back = waitFor([&] { return b->ep->relayStatus() == QBWAN_OK; }, 30000);
        check(started == QLatin1String("started") && back, QStringLiteral("the relay back on the same ports: online again"), started);

        // a clean close as Live Sync makes it: B ends its stream; A reads everything, then the end, and closes its side too
        a->got[ca].clear();
        const QByteArray last = pattern(100000, 5);
        writeAll(b->ep.get(), cb, last, 20000);
        b->ep->close(cb);
        const bool end = waitFor([&] { return a->ended[ca]; }, 20000);
        check(end && a->got[ca] == last, QStringLiteral("a clean close: the other side reads everything, then the end"),
              QStringLiteral("%1 of %2").arg(a->got[ca].size()).arg(last.size()));
        a->ep->close(ca);
        QElapsedTimer tc;
        tc.start();
        const bool clean = waitFor([&] { return a->closedStatus == QBWAN_OK && b->closedStatus == QBWAN_OK; }, 15000);
        check(clean, QStringLiteral("... and the connection ends cleanly on both sides (%1 ms after the end was read)").arg(tc.elapsed()),
              QStringLiteral("A: %1 %2; B: %3 %4").arg(a->closedStatus).arg(a->closedText).arg(b->closedStatus).arg(b->closedText));
        a->ep->release(ca);
        b->ep->release(cb);
        check(a->ep->read(ca, nullptr, 0) == QBWAN_UNKNOWN, QStringLiteral("a released connection is unknown afterwards"));

        // through the relay only (the test switch: no IP transports)
        QString ec;
        auto c = makeSide(relay, relay.pin, relay.secret, QBWAN_TEST_NO_DIRECT, &ec);
        const bool cOnline = c && waitFor([&] { return c->ep->relayStatus() == QBWAN_OK; }, 15000);
        check(cOnline, QStringLiteral("an endpoint without IP transports is online at the relay"), ec);
        if (cOnline) {
            a->incoming = 0;
            const quint64 cc = c->ep->connectTo(a->ep->id());
            const bool cup = waitFor([&] { return c->connectStatus != 1 && a->incoming != 0; }, 15000);
            QTest::qWait(3000);
            QString via;
            const int p = c->ep->path(cc, &via);
            check(cup && c->connectStatus == QBWAN_OK && p == QBWAN_PATH_RELAYED,
                  QStringLiteral("its connection to A: the path is \"relayed\" (%1) and stays so").arg(via), c->connectText);
            const QByteArray small = pattern(4096, 9);
            const quint64 cin = a->incoming;
            writeAll(c->ep.get(), cc, small, 10000);
            check(waitFor([&] { return a->got[cin].size() >= small.size(); }, 15000) && a->got[cin] == small,
                  QStringLiteral("... 4 KiB pass through the relay"));
        }
    }

    // ---------------------------------------------------------------- refusals
    std::printf("---- refusals\n");
    {
        const struct {
            const char *what;
            QString pin, secret;
            int code;
        } cases[] = {
            {"a wrong pin", QString(64, QLatin1Char('0')), relay.secret, QBWAN_RELAY_PIN},
            {"no secret", relay.pin, QString(), QBWAN_RELAY_NO_SECRET},
            {"a wrong secret", relay.pin, QStringLiteral("not-the-secret"), QBWAN_RELAY_DENIED},
        };
        for (const auto &k : cases) {
            QString e;
            auto s = makeSide(relay, k.pin, k.secret, 0, &e);
            const bool refused = s && waitFor([&] { return s->ep->relayStatus() == k.code; }, 20000);
            check(refused, QStringLiteral("%1: refused with its own code %2 (%3)")
                               .arg(QString::fromLatin1(k.what)).arg(k.code).arg(s ? s->ep->relayText() : e),
                  s ? QStringLiteral("status %1").arg(s->ep->relayStatus()) : e);
        }
        QString e;
        auto bad = makeSide(relay, QStringLiteral("abc"), relay.secret, 0, &e);
        check(!bad && !e.isEmpty(), QStringLiteral("a malformed pin is refused when the endpoint is made"), e);
        auto ok = makeSide(relay, relay.pin, relay.secret, 0, &e);
        QString cerr;
        check(ok && ok->ep->connectTo(QStringLiteral("not an id"), &cerr) == 0 && !cerr.isEmpty(),
              QStringLiteral("a connection to something that is no endpoint id is refused"), cerr);
    }

    if (relay.proc) {
        relay.command(QStringLiteral("quit"));
        relay.proc->waitForFinished(5000);
        delete relay.proc;
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
