// 0.100.0, package P1b (Live Sync faults, part b): the checks that need no window.
//   AU-21  the proof chain is shortened by a checkpoint, and the shorter chain is checked against what a device trusts
//   S-F01  pairing tells the other device the name chosen in the options; the discovery key goes only with "match"
//   AU-23  the id announced on the network changes every hour; a paired device still knows it; a device paired before
//          0.100.0 (no key) is not known any more
//   AU-24  the service's socket is in the user's runtime folder and only its owner may open it
//   AU-22  the snapshot titles the host makes are shown in the language of the device that shows them
// (./qb_v0100b_tests /tmp/shots; no display needed.) Exit code = number of failed checks.
#include "core/Snapshots.h"
#include "core/collab/Authority.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Membership.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/Pairing.h"
#include "core/collab/net/PeerStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;
using qb::collab::net::DeviceIdentity;
using qb::collab::net::MemLink;
using qb::collab::net::PairingSession;
using qb::collab::net::PairingWindow;
using qb::collab::net::PeerInfo;
using qb::collab::net::PeerRecord;
using qb::collab::net::PeerStore;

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

static Member memberOf(DeviceIdentity &d, const QString &name)
{
    Member m;
    m.id = d.deviceId();
    m.key = d.publicKeyDer();
    m.name = name;
    return m;
}

// ---------------------------------------------------------------- AU-21

static void testChain()
{
    auto a = DeviceIdentity::createEphemeral(QStringLiteral("A"));
    auto b = DeviceIdentity::createEphemeral(QStringLiteral("B"));
    Membership m;
    m.project = QStringLiteral("proj");
    m.version = 1;
    m.members = {memberOf(*a, QStringLiteral("A")), memberOf(*b, QStringLiteral("B"))};
    m.signWith(*a);
    // 900 steps: the founding by A and hand-overs from one to the other
    QList<Proof> full{makeFounding(m.project, 1, *a)};
    DeviceIdentity *host = a.get(), *other = b.get();
    for (int i = 2; i <= 900; ++i) {
        full << makeHandover(m.project, i - 1, i, other->deviceId(), i, QStringLiteral("h%1").arg(i), QStringLiteral("ld"), *host);
        std::swap(host, other);
    }
    const ChainResult whole = verifyChain(full, m);
    check(whole.ok && whole.epoch == 900, QStringLiteral("a chain of 900 steps verifies"), whole.why);
    DeviceIdentity &tip = *host; // the host of epoch 900
    const QList<Proof> shorter = compactedChain(full, tip, 400);
    check(shorter.size() == 401 && shorter.first().kind == Proof::Checkpoint, QStringLiteral("it is shortened to a checkpoint and the 400 newest steps"),
          QString::number(shorter.size()));
    const ChainResult r1 = verifyChain(shorter, m, full);
    check(r1.ok && r1.epoch == whole.epoch && r1.host == whole.host && r1.baseSeq == whole.baseSeq && r1.baseHash == whole.baseHash,
          QStringLiteral("the shorter chain verifies against the whole one and ends at the same host and state"), r1.why);
    const ChainResult r2 = verifyChain(full, m, shorter);
    check(r2.ok && r2.host == whole.host, QStringLiteral("the whole chain verifies against the shorter one a device keeps"), r2.why);
    const ChainResult r3 = verifyChain(shorter, m);
    check(r3.ok && r3.host == whole.host, QStringLiteral("a device that has no chain (it joins) takes the shorter one"), r3.why);
    // one more hand-over after the shortening
    QList<Proof> longer = shorter;
    longer << makeHandover(m.project, 900, 901, other->deviceId(), 901, QStringLiteral("h901"), QStringLiteral("ld"), *host);
    const ChainResult r4 = verifyChain(longer, m, shorter);
    check(r4.ok && r4.epoch == 901 && r4.host == other->deviceId(), QStringLiteral("a hand-over after the checkpoint is checked as before"), r4.why);
    // a checkpoint that does not fit what is trusted
    QList<Proof> forged = shorter;
    forged[0].locksDigest = QString(64, QLatin1Char('0'));
    forged[0] = [&] {
        Proof p = forged[0];
        p.signature = tip.sign(p.signingBytes());
        p.signer = tip.deviceId();
        return p;
    }();
    check(!verifyChain(forged, m, full).ok, QStringLiteral("a checkpoint with another history than the trusted chain is refused"));
    // a device that is behind (it knows only the first 100 steps) cannot take the shorter chain on trust
    const QList<Proof> behind = full.mid(0, 100);
    check(!verifyChain(shorter, m, behind).ok, QStringLiteral("a device whose chain ends before the checkpoint does not take it on trust"));
    check(verifyChain(full, m, behind).ok, QStringLiteral("but it takes the whole chain"));
    // a signature that does not fit
    QList<Proof> unsigned_ = shorter;
    unsigned_[0].signature = QByteArray(64, 'x');
    check(!verifyChain(unsigned_, m).ok, QStringLiteral("a checkpoint with a wrong signature is refused"));
    // a checkpoint in the middle, a chain over the limit, a chain that is not longer than the part kept
    QList<Proof> mid = shorter;
    mid.insert(5, shorter.first());
    check(!verifyChain(mid, m).ok, QStringLiteral("a checkpoint after the first step is refused"));
    check(compactedChain(full.mid(0, 400), tip, 400) == full.mid(0, 400), QStringLiteral("a chain that is not longer than the part kept stays as it is"));
    QList<Proof> tooLong = full;
    for (int i = 901; i <= 1010; ++i)
        tooLong << makeHandover(m.project, i - 1, i, other->deviceId(), i, QStringLiteral("h"), QStringLiteral("ld"), *host);
    check(!verifyChain(tooLong, m).ok, QStringLiteral("a chain of more than 1,000 steps is still refused"));
    // the checkpoint's JSON form
    Proof back;
    QString why;
    check(Proof::fromJson(shorter.first().toJson(), &back, &why) && back == shorter.first(), QStringLiteral("a checkpoint survives its JSON form"), why);
}

// ---------------------------------------------------------------- pairing

static void testPairing(const QString &tmp)
{
    auto hostId = DeviceIdentity::createEphemeral(QStringLiteral("Host machine"));
    auto guestId = DeviceIdentity::createEphemeral(QStringLiteral("Guest machine"));
    const QByteArray k1 = DeviceIdentity::newDiscoveryKey(), k2 = DeviceIdentity::newDiscoveryKey();
    check(k1.size() == 16 && k2.size() == 16 && k1 != k2, QStringLiteral("a discovery key is 16 random bytes, new every time"));
    PeerStore hp(tmp + QStringLiteral("/p-h")), gp(tmp + QStringLiteral("/p-g"));
    PairingWindow win;
    win.open();
    auto pr = MemLink::createPair(hostId->pin(), guestId->pin());
    pr.a->setPeerTrust(PeerInfo::Trust::Pairing);
    pr.b->setPeerTrust(PeerInfo::Trust::Pairing);
    PairingSession host(PairingSession::Role::Host, pr.a, hostId.get(), &hp, &win, nullptr, QStringLiteral("Desk in the study"));
    PairingSession guest(PairingSession::Role::Guest, pr.b, guestId.get(), &gp, nullptr, nullptr, QStringLiteral("Laptop"));
    bool hf = false, gf = false;
    QObject::connect(&host, &PairingSession::finished, [&](bool, const QString &) { hf = true; });
    QObject::connect(&guest, &PairingSession::finished, [&](bool, const QString &) { gf = true; });
    check(waitFor([&] { return !host.code().isEmpty() && !guest.code().isEmpty(); }), QStringLiteral("both devices show a code"));
    check(host.peerName() == QLatin1String("Laptop") && guest.peerName() == QLatin1String("Desk in the study"),
          QStringLiteral("each pairing window names the other device by the name chosen in the options, not by its host name"),
          host.peerName() + QStringLiteral(" / ") + guest.peerName());
    guest.confirm(true);
    host.confirm(true);
    check(waitFor([&] { return hf && gf; }), QStringLiteral("the pairing finishes"));
    PeerRecord r1, r2;
    check(hp.find(guestId->pin(), &r1) && gp.find(hostId->pin(), &r2) && r1.name == QLatin1String("Laptop") && r2.name == QLatin1String("Desk in the study"),
          QStringLiteral("the stored names are the chosen ones"));
    check(r1.myKey.size() == 16 && r2.myKey.size() == 16 && r1.myKey == r2.discoveryKey && r2.myKey == r1.discoveryKey && r1.myKey != r1.discoveryKey,
          QStringLiteral("each side keeps the key it made for the other and the key the other made for it (LIVESYNC-11)"));
    check(!r1.pairSecret().isEmpty() && r1.pairSecret() == r2.pairSecret(), QStringLiteral("both sides come to the same secret of the pairing"));
    PeerStore reread(tmp + QStringLiteral("/p-h"));
    PeerRecord r3;
    check(reread.find(guestId->pin(), &r3) && r3.discoveryKey == r1.discoveryKey && r3.myKey == r1.myKey && !r3.legacy, QStringLiteral("both keys are kept in the file"));
    delete pr.a;
    delete pr.b;
    // "They Differ" on one side: the key of the one that said "match" is not stored
    PeerStore hp2(tmp + QStringLiteral("/p-h2")), gp2(tmp + QStringLiteral("/p-g2"));
    PairingWindow win2;
    win2.open();
    auto pr2 = MemLink::createPair(hostId->pin(), guestId->pin());
    pr2.a->setPeerTrust(PeerInfo::Trust::Pairing);
    pr2.b->setPeerTrust(PeerInfo::Trust::Pairing);
    PairingSession host2(PairingSession::Role::Host, pr2.a, hostId.get(), &hp2, &win2);
    PairingSession guest2(PairingSession::Role::Guest, pr2.b, guestId.get(), &gp2);
    waitFor([&] { return !host2.code().isEmpty() && !guest2.code().isEmpty(); });
    guest2.confirm(true);
    host2.confirm(false);
    waitFor([&] { return false; }, 200);
    check(hp2.peers().isEmpty() && gp2.peers().isEmpty(), QStringLiteral("one \"They Differ\": nothing is stored on either side"));
    delete pr2.a;
    delete pr2.b;
}

// ---------------------------------------------------------------- AU-23

static void testAnnounced()
{
    const QByteArray key(16, 'k'), other(16, 'o');
    const QString now = DeviceIdentity::announcedId(key, 100000);
    check(now.size() == 16 && net::DeviceIdentity::announcedId(key, 100000) == now, QStringLiteral("the announced id is 16 hex digits and the same within an hour"));
    check(DeviceIdentity::announcedId(key, 100001) != now && DeviceIdentity::announcedId(other, 100000) != now,
          QStringLiteral("it changes with the hour and with the key: a device cannot be followed from one network to the next"));
    PeerRecord r;
    r.instanceId = QStringLiteral("0123456789abcdef");
    r.discoveryKey = key;
    check(r.announces(now, 100000) && r.announces(now, 100001) && r.announces(now, 99999), QStringLiteral("a paired device knows the id in this hour and the ones next to it"));
    check(r.announces(now, 100012) && r.announces(now, 99988) && !r.announces(now, 100013) && !r.announces(now, 99987) && !r.announces(DeviceIdentity::announcedId(other, 100000), 100000), QStringLiteral("not an id of another hour far away or of another device"));
    check(!r.announces(r.instanceId, 100000), QStringLiteral("a device with a key is not known by its stable instance id any more"));
    PeerRecord old;
    old.instanceId = QStringLiteral("0123456789abcdef");
    check(!old.announces(old.instanceId, 5) && !old.announces(now, 100000), QStringLiteral("a device without a key is not known by its instance id any more (0.100.0: no compatibility with 0.99.x)"));
}

// ---------------------------------------------------------------- AU-24

static void testSocket(const QString &tmp)
{
    const QString name = LocalLink::serverName(tmp + QStringLiteral("/data"));
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    check(!run.isEmpty() && name.startsWith(run + QLatin1Char('/')), QStringLiteral("the service's socket is named in the user's runtime folder"), name + QStringLiteral(" / ") + run);
    check(!name.startsWith(QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QLatin1Char('/')) || run.startsWith(QStandardPaths::writableLocation(QStandardPaths::TempLocation)),
          QStringLiteral("and not in the shared temporary folder"));
    LocalServer server;
    QString why;
    check(server.listen(name, &why), QStringLiteral("the service can listen there"), why);
    const QFile::Permissions perm = QFile::permissions(name);
    check(QFileInfo(name).exists() && !(perm & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther)),
          QStringLiteral("only its owner may open the socket"), QString::number(int(perm), 16));
    check(LocalServer::isServed(name, 500), QStringLiteral("a program connects to it by the same name"));
    server.close();
#else
    Q_UNUSED(run);
    check(!name.isEmpty(), QStringLiteral("the service's socket has a name"));
#endif
}

// ---------------------------------------------------------------- AU-22

static void testTitles()
{
    check(snapshots::displayTitle(QStringLiteral("Before takeover by Laptop")) == QLatin1String("Before takeover by Laptop"), QStringLiteral("the host's takeover title is shown (in English where there is no translation)"));
    check(snapshots::displayTitle(QStringLiteral("Before rolling back")) == QLatin1String("Before rolling back"), QStringLiteral("the title of the snapshot made before a rollback is shown"));
    check(snapshots::displayTitle(QStringLiteral("My own title")) == QLatin1String("My own title") && snapshots::displayTitle(QString()).isEmpty(),
          QStringLiteral("any other title is shown as it is"));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    if (!DeviceIdentity::available()) {
        std::printf("SKIP  this build has no Botan TLS pack\n");
        return 0;
    }
    QTemporaryDir tmp;
    testChain();
    testPairing(tmp.path());
    testAnnounced();
    testSocket(tmp.path());
    testTitles();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
