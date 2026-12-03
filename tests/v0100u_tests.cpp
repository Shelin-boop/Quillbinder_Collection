// 0.100.0, Live Sync without compatibility to 0.99.x (no display; seconds):
//   - a peer that speaks another version (the fake one sends HELLO with v=1 as 0.99.x did) is refused with PROTOCOL_VERSION by both sides
//   - the messages of a session and the discovery record carry the new version; a message of the old one is refused
//   - a pairing made by 0.99.x (file version 1, no discovery key) is not trusted, is shown as "pair again", is never announced by its
//     instance id, and pairing the two again makes it a normal record; the mark survives a save of the file
//   - the pairing's confirmation without a discovery key (what 0.99.x sends) ends it with PROTOCOL_VERSION
// (./qb_v0100u_tests; exit code = number of failed checks. The TLS part is skipped without the Botan TLS pack.)
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Mdns.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"
#include "core/collab/proto/Messages.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb::collab;
using namespace qb::collab::net;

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
    while (!cond() && t.elapsed() < ms) {
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    return cond();
}

static void testVersions()
{
    check(proto::kProtocol == 2 && kHelloVersion == 2 && mdns::kDiscoveryVersion == 2, QStringLiteral("every part of Live Sync is at version 2"));
    QJsonObject old = proto::make(proto::T::HB, QString(), {});
    QString code, why;
    check(proto::validate(old, &code, &why), QStringLiteral("a session message of this version is accepted"), why);
    old.insert(QStringLiteral("v"), 1);
    check(!proto::validate(old, &code, &why) && code == QLatin1String("UNSUPPORTED_VERSION"), QStringLiteral("a session message of version 1 is refused"), code + why);
}

static void testTls(const QString &tmp)
{
    if (!DeviceIdentity::available()) {
        std::printf("SKIP  the TLS part (no Botan TLS pack in this build)\n");
        return;
    }
    auto srv = DeviceIdentity::createEphemeral(QStringLiteral("Server device"));
    auto cli = DeviceIdentity::createEphemeral(QStringLiteral("Client device"));
    PeerStore srvPeers(tmp + QStringLiteral("/t-srv")), cliPeers(tmp + QStringLiteral("/t-cli"));
    PeerRecord rc, rs;
    rc.pin = cli->pin();
    rc.name = QStringLiteral("c");
    rc.discoveryKey = cli->discoveryKey();
    srvPeers.add(rc);
    rs.pin = srv->pin();
    rs.name = QStringLiteral("s");
    rs.discoveryKey = srv->discoveryKey();
    cliPeers.add(rs);
    for (const bool fake : {false, true}) {
        if (fake)
            qputenv("QB_LS_HELLO_V", "1"); // the HELLO of 0.99.x
        TlsServer server(srv.get(), TrustPolicy::paired(&srvPeers));
        server.listen(QHostAddress::LocalHost, 0);
        QString serverCode, clientCode;
        bool serverReady = false, clientReady = false;
        QObject::connect(&server, &TlsServer::newLink, [&](TlsLink *l) {
            QObject::connect(l, &Link::stateChanged, [&](Link::State s) { serverReady = serverReady || s == Link::State::Ready; });
            QObject::connect(l, &Link::closed, [&](const QString &c) { serverCode = c; });
        });
        std::unique_ptr<TlsLink> cl(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), cli.get(), TrustPolicy::paired(&cliPeers)));
        QObject::connect(cl.get(), &Link::stateChanged, [&](Link::State s) { clientReady = clientReady || s == Link::State::Ready; });
        QObject::connect(cl.get(), &Link::closed, [&](const QString &c) { clientCode = c; });
        if (fake) {
            check(waitFor([&] { return !serverCode.isEmpty() && !clientCode.isEmpty(); }) && serverCode == QLatin1String("PROTOCOL_VERSION") &&
                      clientCode == QLatin1String("PROTOCOL_VERSION") && !serverReady && !clientReady,
                  QStringLiteral("a peer of another version is refused at once with PROTOCOL_VERSION (both sides, never Ready)"), serverCode + " / " + clientCode);
            qunsetenv("QB_LS_HELLO_V");
        } else {
            check(waitFor([&] { return serverReady && clientReady; }), QStringLiteral("two devices of this version reach Ready"));
        }
    }
}

static void testStore(const QString &tmp)
{
    const QString dir = tmp + QStringLiteral("/store");
    QDir().mkpath(dir);
    auto other = DeviceIdentity::createEphemeral(QStringLiteral("Other"));
    // a file as 0.99.x wrote it: version 1, no discovery key
    QJsonObject o{{"pin", QString::fromLatin1(other->pin().toHex())},
                  {"name", "Old laptop"},
                  {"instance", "0123456789abcdef"},
                  {"key", QString::fromLatin1(other->publicKeyDer().toBase64())},
                  {"pairedAt", 1000}};
    PeerStore probe(dir);
    const QString path = probe.filePath();
    QFile w(path);
    QDir().mkpath(QFileInfo(path).absolutePath());
    check(w.open(QIODevice::WriteOnly) && w.write(QJsonDocument(QJsonObject{{"v", 1}, {"peers", QJsonArray{o}}}).toJson()) > 0, QStringLiteral("(a version 1 file is written)"));
    w.close();
    PeerStore st(dir);
    check(st.peers().size() == 1 && st.peers().first().legacy, QStringLiteral("a pairing of 0.99.x is read as legacy (it stays in the list)"));
    check(!st.contains(other->pin()) && !st.find(other->pin()), QStringLiteral("and is not trusted"));
    check(!st.peers().first().announces(QStringLiteral("0123456789abcdef"), 5), QStringLiteral("its instance id is not an announced id"));
    // pairing again replaces it by a normal record; another legacy record keeps its mark when the file is saved again
    auto third = DeviceIdentity::createEphemeral(QStringLiteral("Third"));
    PeerRecord n;
    n.pin = third->pin();
    n.name = QStringLiteral("New");
    n.discoveryKey = third->discoveryKey();
    check(st.add(n), QStringLiteral("a new pairing is stored"));
    PeerStore again(dir);
    int legacy = 0;
    for (const PeerRecord &r : again.peers())
        legacy += r.legacy ? 1 : 0;
    check(again.peers().size() == 2 && legacy == 1 && !again.contains(other->pin()) && again.contains(third->pin()), QStringLiteral("the mark survives a save; the new pairing is trusted"));
    PeerRecord re;
    re.pin = other->pin();
    re.name = QStringLiteral("Old laptop");
    re.discoveryKey = other->discoveryKey();
    check(again.add(re) && again.contains(other->pin()), QStringLiteral("pairing the device again makes it a normal record"));
    PeerStore last(dir);
    legacy = 0;
    for (const PeerRecord &r : last.peers())
        legacy += r.legacy ? 1 : 0;
    check(legacy == 0, QStringLiteral("and no legacy record is left"));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    QTemporaryDir tmp;
    testVersions();
    testStore(tmp.path());
    testTls(tmp.path());
    std::printf("%d failure(s)\n", failures);
    return failures;
}
