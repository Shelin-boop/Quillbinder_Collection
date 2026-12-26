// 0.100.0, Live Sync without compatibility to 0.99.x (no display; seconds):
//   - a peer that speaks another version (the fake one sends HELLO with v=1 as 0.99.x did) is refused with PROTOCOL_VERSION by both sides
//   - the messages of a session and the discovery record carry the new version; a message of the old one is refused
//   - a pairing made by 0.99.x (file version 1, no discovery key) is not trusted, is shown as "pair again", is never announced by its
//     instance id, and pairing the two again makes it a normal record; the mark survives a save of the file
//   - the pairing's confirmation without a discovery key (what 0.99.x sends) ends it with PROTOCOL_VERSION
//   - LIVESYNC-11: a discovery key for each pairing: an id announced for each paired device, only that device finds it, unpairing one
//     retires its key alone (the other still finds the device, the removed one does not)
//   - LIVESYNC-5: a client that is not paired sees only a throwaway certificate (another one each time, none of the device's), learns
//     no key or id of the device; a forged proof of identity is refused; the pairing still works end to end over TLS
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
    check(proto::kProtocol == 3 && kHelloVersion == 3, QStringLiteral("Live Sync speaks version 3 (0.111.0)"));
    check(kTranslationHello == 2 && mdns::kDiscoveryVersion == 2, QStringLiteral("... a translation server and the search in the network stay at version 2"));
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
    rs.pin = srv->pin();
    rs.name = QStringLiteral("s");
    PeerRecord::makeKeys(rs, rc);
    srvPeers.add(rc);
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
    PeerRecord nOther;
    PeerRecord::makeKeys(n, nOther);
    check(st.add(n), QStringLiteral("a new pairing is stored"));
    PeerStore again(dir);
    int legacy = 0;
    for (const PeerRecord &r : again.peers())
        legacy += r.legacy ? 1 : 0;
    check(again.peers().size() == 2 && legacy == 1 && !again.contains(other->pin()) && again.contains(third->pin()), QStringLiteral("the mark survives a save; the new pairing is trusted"));
    PeerRecord re;
    re.pin = other->pin();
    re.name = QStringLiteral("Old laptop");
    PeerRecord reOther;
    PeerRecord::makeKeys(re, reOther);
    check(again.add(re) && again.contains(other->pin()), QStringLiteral("pairing the device again makes it a normal record"));
    PeerStore last(dir);
    legacy = 0;
    for (const PeerRecord &r : last.peers())
        legacy += r.legacy ? 1 : 0;
    check(legacy == 0, QStringLiteral("and no legacy record is left"));
}

static void testPerPeerKeys(const QString &tmp)
{
    // device D has paired with P1 and P2 (a record each side)
    PeerStore d(tmp + QStringLiteral("/d-store")), p1(tmp + QStringLiteral("/p1-store")), p2(tmp + QStringLiteral("/p2-store"));
    PeerRecord d1, p1d, d2, p2d; // d1: D's record of P1; p1d: P1's record of D
    d1.pin = QByteArray(32, '\x01');
    p1d.pin = QByteArray(32, '\x0d');
    d2.pin = QByteArray(32, '\x02');
    p2d.pin = QByteArray(32, '\x0e');
    PeerRecord::makeKeys(d1, p1d);
    PeerRecord::makeKeys(d2, p2d);
    check(d.add(d1) && d.add(d2) && p1.add(p1d) && p2.add(p2d), QStringLiteral("(D has two pairings)"));
    check(d1.myKey != d2.myKey && d1.discoveryKey != d2.discoveryKey && d1.pairSecret() != d2.pairSecret(),
          QStringLiteral("each pairing has keys of its own"));
    const qint64 hour = 123456;
    const QString id1 = d1.announcedFor(hour), id2 = d2.announcedFor(hour);
    check(id1.size() == 16 && id2.size() == 16 && id1 != id2, QStringLiteral("D announces one id for each paired device, and they differ"));
    check(p1d.announces(id1, hour) && !p1d.announces(id2, hour) && p2d.announces(id2, hour) && !p2d.announces(id1, hour),
          QStringLiteral("a device finds the id made for it and no other"));
    check(d1.announcedFor(hour + 1) != id1 && p1d.announces(d1.announcedFor(hour + 1), hour), QStringLiteral("the id changes every hour and the peer follows it"));
    // D unpairs P2: P2's record stays with P2, and D no longer announces anything P2 can know
    check(d.remove(d2.pin), QStringLiteral("(D unpairs P2)"));
    bool p2Finds = false, p1Finds = false;
    for (qint64 h = hour; h < hour + 30; ++h) {
        QStringList ids;
        for (const PeerRecord &r : d.peers())
            ids << r.announcedFor(h);
        for (const QString &id : ids) {
            p2Finds = p2Finds || p2d.announces(id, h);
            p1Finds = p1Finds || p1d.announces(id, h);
        }
    }
    check(!p2Finds, QStringLiteral("the removed device finds none of the ids D announces from now on (a day and more ahead)"));
    check(p1Finds, QStringLiteral("the other paired device still finds D (its record, offline or not, is untouched)"));
    PeerStore p1again(tmp + QStringLiteral("/p1-store"));
    PeerRecord back;
    check(p1again.find(p1d.pin, &back) && back.discoveryKey == p1d.discoveryKey && back.myKey == p1d.myKey && !back.legacy,
          QStringLiteral("P1's file did not change by it: no key had to be handed out again"));
    // a record with one key only (an earlier test build) is not used
    PeerRecord one;
    one.pin = QByteArray(32, '\x07');
    one.discoveryKey = DeviceIdentity::newDiscoveryKey();
    PeerStore s3(tmp + QStringLiteral("/one-store"));
    s3.add(one);
    PeerStore s3b(tmp + QStringLiteral("/one-store"));
    check(s3b.peers().size() == 1 && s3b.peers().first().legacy && !s3b.contains(one.pin) && s3b.peers().first().announcedFor(5).isEmpty(),
          QStringLiteral("a pairing with the one key of all devices is read as legacy: pair again"));
}

namespace {
struct End {
    bool ready = false, closed = false;
    QString code;
    int frames = 0;
    void watch(Link *l)
    {
        QObject::connect(l, &Link::stateChanged, [this](Link::State s) { ready = ready || s == Link::State::Ready; });
        QObject::connect(l, &Link::closed, [this](const QString &c) { closed = true; code = c; });
        QObject::connect(l, &Link::frameReceived, [this](const Frame &) { ++frames; });
    }
};
} // namespace

static void testHiddenIdentity(const QString &tmp)
{
    if (!DeviceIdentity::available())
        return;
    auto srv = DeviceIdentity::createEphemeral(QStringLiteral("Server device"));
    auto cli = DeviceIdentity::createEphemeral(QStringLiteral("Client device"));
    auto stranger = DeviceIdentity::createEphemeral(QStringLiteral("Stranger"));
    PeerStore srvPeers(tmp + QStringLiteral("/h-srv")), cliPeers(tmp + QStringLiteral("/h-cli")), strPeers(tmp + QStringLiteral("/h-str"));
    PeerRecord rc, rs;
    rc.pin = cli->pin();
    rs.pin = srv->pin();
    PeerRecord::makeKeys(rs, rc);
    srvPeers.add(rc);
    cliPeers.add(rs);
    bool windowOpen = false;
    TlsServer server(srv.get(), TrustPolicy::pairedOrPairing(&srvPeers, [&] { return windowOpen; }));
    server.listen(QHostAddress::LocalHost, 0);
    End sEnd;
    QList<QPointer<TlsLink>> serverLinks;
    QObject::connect(&server, &TlsServer::newLink, [&](TlsLink *l) {
        serverLinks << l;
        sEnd = End();
        sEnd.watch(l);
    });
    const auto sees = [&](const QByteArray &cert) {
        return !cert.isEmpty() && cert != srv->certificateDer() && !cert.contains(srv->publicKeyDer()) && !cert.contains(srv->pin());
    };

    // a stranger's raw TLS client (it never knocks): it sees a throwaway certificate, another each time, and learns nothing
    QList<QByteArray> certs;
    for (int i = 0; i < 2; ++i) {
        std::unique_ptr<TlsLink> raw(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::paired(&strPeers)));
        raw->setNoKnockForTest(true);
        End e;
        e.watch(raw.get());
        check(waitFor([&] { return e.closed; }) && e.code == QLatin1String("NOT_PAIRED") && !e.ready && e.frames == 0 && raw->peer().pin.isEmpty() && raw->peer().deviceId.isEmpty() && raw->peer().publicKey.isEmpty(),
              QStringLiteral("a client that is not paired meets NOT_PAIRED and learns no key, pin or id of the device"), e.code);
        certs << raw->tlsPeerCertificate();
        check(sees(certs.last()), QStringLiteral("the certificate it saw is none of the device's, and holds neither its key nor its pin"));
    }
    check(certs.size() == 2 && certs[0] != certs[1], QStringLiteral("the certificate is another on each connection (nothing to follow from network to network)"));
    // a client that knocks with something wrong, and one that asks for pairing while the window is closed
    {
        std::unique_ptr<TlsLink> a(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::pinned(srv->pin(), &strPeers)));
        End ea;
        ea.watch(a.get());
        std::unique_ptr<TlsLink> b(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::pairing()));
        End eb;
        eb.watch(b.get());
        check(waitFor([&] { return ea.closed && eb.closed; }) && ea.code == QLatin1String("NOT_PAIRED") && eb.code == QLatin1String("NOT_PAIRED") && a->peer().pin.isEmpty() && b->peer().pin.isEmpty(),
              QStringLiteral("a wrong secret, and a pairing request with the window closed, get NOT_PAIRED and no key"), ea.code + " / " + eb.code);
    }
    // the paired device: the same throwaway certificate rule, and the device key arrives inside
    {
        End e;
        std::unique_ptr<TlsLink> ok(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), cli.get(), TrustPolicy::pinned(srv->pin(), &cliPeers)));
        e.watch(ok.get());
        check(waitFor([&] { return e.ready && sEnd.ready; }) && ok->peer().pin == srv->pin() && ok->peer().trust == PeerInfo::Trust::Paired && sEnd.ready,
              QStringLiteral("the paired device reaches Ready and learns the server's key inside the channel"));
        check(sees(ok->tlsPeerCertificate()), QStringLiteral("(its TLS handshake showed the throwaway certificate too)"));
        ok->close();
        waitFor([&] { return sEnd.closed; });
    }
    // a forged proof: the right secret, the right key, a signature that does not fit
    {
        std::unique_ptr<TlsLink> bad(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), cli.get(), TrustPolicy::pinned(srv->pin(), &cliPeers)));
        bad->setForgedProofForTest(true);
        End e;
        e.watch(bad.get());
        check(waitFor([&] { return e.closed && sEnd.closed; }) && sEnd.code == QLatin1String("IDENTITY_MISMATCH") && !e.ready && !sEnd.ready,
              QStringLiteral("a forged proof of identity is refused (IDENTITY_MISMATCH), the server never reaches Ready"), sEnd.code + " / " + e.code);
    }
    // the secret of a pairing used with another key: refused
    {
        PeerRecord stolen = rs; // (a thief who got the record's secrets, with its own key)
        stolen.pin = srv->pin();
        strPeers.add(stolen);
        std::unique_ptr<TlsLink> thief(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::pinned(srv->pin(), &strPeers)));
        End e;
        e.watch(thief.get());
        check(waitFor([&] { return e.closed && sEnd.closed; }) && !e.ready && !sEnd.ready && sEnd.code == QLatin1String("NOT_PAIRED"),
              QStringLiteral("the secret of a pairing does not let another key in"), sEnd.code + " / " + e.code);
    }
    // pairing end to end: window open, the stranger asks, both reach Ready as Pairing; the window closed again: refused
    {
        windowOpen = true;
        std::unique_ptr<TlsLink> g(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::pairing()));
        End e;
        e.watch(g.get());
        check(waitFor([&] { return e.ready && sEnd.ready; }) && g->peer().trust == PeerInfo::Trust::Pairing && g->peer().pin == srv->pin() && !serverLinks.isEmpty() &&
                  serverLinks.last()->peer().pin == stranger->pin() && serverLinks.last()->peer().trust == PeerInfo::Trust::Pairing,
              QStringLiteral("with the window open a stranger can ask for pairing: both ends learn the other's key (for the codes), marked Pairing"));
        g->close();
        waitFor([&] { return sEnd.closed; });
        windowOpen = false;
        std::unique_ptr<TlsLink> g2(TlsLink::connectTo(QStringLiteral("127.0.0.1"), server.port(), stranger.get(), TrustPolicy::pairing()));
        End e2;
        e2.watch(g2.get());
        check(waitFor([&] { return e2.closed; }) && e2.code == QLatin1String("NOT_PAIRED") && g2->peer().pin.isEmpty(), QStringLiteral("and with the window closed again it learns nothing"), e2.code);
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    QTemporaryDir tmp;
    testVersions();
    testStore(tmp.path());
    testTls(tmp.path());
    testPerPeerKeys(tmp.path());
    testHiddenIdentity(tmp.path());
    std::printf("%d failure(s)\n", failures);
    return failures;
}
