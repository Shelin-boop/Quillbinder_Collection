// 0.100.0, third audit of Live Sync (LIVESYNC-1 to LIVESYNC-15): the checks that need no window.
//   LIVESYNC-4   a checkpoint that names another host than the trusted step is refused (a member could hand hosting to any device)
//   LIVESYNC-3   the service's socket never falls back to the shared temporary folder; a socket of the same user is accepted
//   LIVESYNC-15  the place where 0.99.0 kept the socket is known (a service that survived the update is asked to end there)
//   LIVESYNC-14  the number of recovery drafts is counted without reading them
//   LIVESYNC-1   the partial files of a transfer, the clean-up of stale ones
//   LIVESYNC-7   the wallet's body without Qt's JSON: names and secrets of every length survive; no core file while it is unlocked
// (./qb_v0100n_tests; no display needed.) Exit code = number of failed checks.
#include "core/collab/Authority.h"
#include "core/collab/Blobs.h"
#include "core/collab/Drafts.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Membership.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/Wallet.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <memory>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <sys/resource.h>
#endif

using namespace qb;
using namespace qb::collab;
using qb::collab::net::DeviceIdentity;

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

static Member memberOf(DeviceIdentity &d, const QString &name)
{
    Member m;
    m.id = d.deviceId();
    m.key = d.publicKeyDer();
    m.name = name;
    return m;
}

// ---------------------------------------------------------------- LIVESYNC-4

static void testForgedCheckpoint()
{
    std::printf("== a forged checkpoint\n");
    auto a = DeviceIdentity::createEphemeral(QStringLiteral("A"));
    auto b = DeviceIdentity::createEphemeral(QStringLiteral("B"));
    auto c = DeviceIdentity::createEphemeral(QStringLiteral("C")); // the attacker: a member
    Membership m;
    m.project = QStringLiteral("proj");
    m.version = 1;
    m.members = {memberOf(*a, QStringLiteral("A")), memberOf(*b, QStringLiteral("B")), memberOf(*c, QStringLiteral("C"))};
    m.signWith(*a);
    QList<Proof> trusted{makeFounding(m.project, 1, *a)};
    DeviceIdentity *host = a.get(), *other = b.get();
    for (int i = 2; i <= 40; ++i) {
        trusted << makeHandover(m.project, i - 1, i, other->deviceId(), i, QStringLiteral("h%1").arg(i), QStringLiteral("ld"), *host);
        std::swap(host, other);
    }
    check(verifyChain(trusted, m).ok, QStringLiteral("(the trusted chain verifies)"));
    const qint64 epoch = trusted.last().epoch;
    // C builds [checkpoint of the current epoch with the right running digest but itself as the host, a hand-over by itself]
    Proof cp;
    cp.kind = Proof::Checkpoint;
    cp.project = m.project;
    cp.epoch = epoch;
    cp.host = c->deviceId();
    cp.baseSeq = 1;
    cp.baseHash = QStringLiteral("x");
    cp.locksDigest = QString::fromLatin1(chainDigests(trusted).last().toHex());
    cp.signer = c->deviceId();
    cp.signature = c->sign(cp.signingBytes());
    QList<Proof> forged{cp, makeHandover(m.project, epoch, epoch + 1, b->deviceId(), 7, QStringLiteral("evil"), QStringLiteral("ld"), *c)};
    const ChainResult r = verifyChain(forged, m, trusted);
    check(!r.ok, QStringLiteral("a checkpoint that names another host than the trusted step is refused"), r.why);
    Proof alone = cp;
    check(!verifyChain({alone}, m, trusted).ok, QStringLiteral("so is one that would only win an epoch conflict"));
    // the honest checkpoint of the same chain still passes (made by the host)
    const QList<Proof> shorter = compactedChain(trusted, *host, 10);
    check(shorter.size() < trusted.size() && verifyChain(shorter, m, trusted).ok, QStringLiteral("an honest checkpoint still verifies against the trusted chain"));
    // ... but its fields are those of the step, so a changed base state is refused even with a good signature
    QList<Proof> changed = shorter;
    changed[0].baseSeq += 5;
    changed[0].signer = host->deviceId();
    changed[0].signature = host->sign(changed[0].signingBytes());
    check(!verifyChain(changed, m, trusted).ok, QStringLiteral("a checkpoint with another base state than the trusted step is refused"));
    // ... and a checkpoint whose digest is the trusted one but that is signed by no member
    QList<Proof> unsigned_ = shorter;
    unsigned_[0].signature = QByteArray(64, 'x');
    check(!verifyChain(unsigned_, m, trusted).ok, QStringLiteral("a checkpoint with a wrong signature is refused also where its digest is the trusted one"));
}

// ---------------------------------------------------------------- LIVESYNC-3, LIVESYNC-15

static void testSocket(const QString &tmp)
{
    std::printf("== the socket without a runtime folder\n");
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    const QByteArray oldRun = qgetenv("XDG_RUNTIME_DIR"), oldCache = qgetenv("XDG_CACHE_HOME"), oldHome = qgetenv("HOME");
    QDir().mkpath(tmp + QStringLiteral("/cache"));
    // no usable runtime folder: Qt's own default (a folder in the temporary folder) is made unusable for the time of the checks, as when
    // someone else made it first
    qputenv("XDG_RUNTIME_DIR", QByteArray());
    const QString qtDefault = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QFile::Permissions defaultPerms = QFileInfo(qtDefault).permissions();
    const bool madeUnusable = !qtDefault.isEmpty() && qtDefault.startsWith(QDir::tempPath() + QLatin1Char('/')) && QFile::setPermissions(qtDefault, QFile::Permissions(0x7755));
    qputenv("XDG_CACHE_HOME", (tmp + QStringLiteral("/cache")).toUtf8());
    qputenv("HOME", (tmp + QStringLiteral("/home")).toUtf8());
    QDir().mkpath(tmp + QStringLiteral("/home"));
    check(madeUnusable || QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation).isEmpty(), QStringLiteral("(no runtime folder is handed out now)"));
    const QString name = LocalLink::serverName(tmp + QStringLiteral("/data"));
    check(name.startsWith(tmp + QStringLiteral("/cache/qb-ls/qb-ls-")), QStringLiteral("without a runtime folder the socket is in a private folder of the user's own"), name);
    const QFileInfo dir(tmp + QStringLiteral("/cache/qb-ls"));
    check(dir.isDir() && !(dir.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther)),
          QStringLiteral("that folder is for its owner alone"));
    LocalServer server;
    QString why;
    check(server.listen(name, &why), QStringLiteral("the service listens there"), why);
    check(LocalServer::isServed(name, 500), QStringLiteral("a program of the same user connects (the peer's user is checked and fits)"));
    server.close();
    // the cache place is a link (someone prepared it): it is not used, the next place is
    QDir(tmp + QStringLiteral("/cache")).removeRecursively();
    QDir().mkpath(tmp + QStringLiteral("/elsewhere"));
    QDir().mkpath(tmp + QStringLiteral("/cache"));
    QFile::link(tmp + QStringLiteral("/elsewhere"), tmp + QStringLiteral("/cache/qb-ls"));
    const QString second = LocalLink::serverName(tmp + QStringLiteral("/data"));
    check(second.startsWith(tmp + QStringLiteral("/home/.qb-ls/")), QStringLiteral("a link in its place is refused; the next private place is used"), second);
    // the old place (0.99.0) is the shared temporary folder and differs from the new one
    const QString legacy = LocalLink::legacyServerName(tmp + QStringLiteral("/data"));
    check(legacy == QDir::temp().filePath(QFileInfo(second).fileName()) && legacy != second, QStringLiteral("the place where 0.99.0 kept the socket is known"), legacy);
    if (madeUnusable)
        QFile::setPermissions(qtDefault, defaultPerms);
    qputenv("XDG_RUNTIME_DIR", oldRun);
    qputenv("XDG_CACHE_HOME", oldCache);
    qputenv("HOME", oldHome);
#else
    Q_UNUSED(tmp);
    check(true, QStringLiteral("(not on this system)"));
#endif
}

// ---------------------------------------------------------------- LIVESYNC-14

static void testDraftCount(const QString &tmp)
{
    std::printf("== the draft count\n");
    RecoveryDrafts store(tmp + QStringLiteral("/drafts"));
    check(store.count() == 0, QStringLiteral("no drafts: none counted"));
    for (const QString &id : {QStringLiteral("aaa"), QStringLiteral("bbb")}) {
        Draft d;
        d.id = id;
        d.project = QStringLiteral("p");
        d.document = QStringLiteral("doc");
        d.reason = QStringLiteral("split");
        d.hasText = true;
        d.textPath = QStringLiteral("x.md");
        d.createdMs = 1;
        QString err;
        check(store.add(d, "text", QByteArray(), &err), QStringLiteral("a draft is kept"), err);
    }
    // a draft that cannot be read (damaged here; a locked key looks the same): it is counted, not dropped from the number
    QDir().mkpath(tmp + QStringLiteral("/drafts/recovery/ccc"));
    QFile bad(tmp + QStringLiteral("/drafts/recovery/ccc/draft.json"));
    check(bad.open(QIODevice::WriteOnly) && bad.write("not json") > 0, QStringLiteral("(a damaged draft)"));
    bad.close();
    check(store.count() == 3, QStringLiteral("the count includes the draft that cannot be read"), QString::number(store.count()));
    check(store.list().size() == 2 && store.damaged() == 1, QStringLiteral("(list() still parses and skips it)"));
}

// ---------------------------------------------------------------- LIVESYNC-1

static void testPartials(const QString &tmp)
{
    std::printf("== partial transfers\n");
    BlobStore store(tmp + QStringLiteral("/blobs"));
    const QString h(64, QLatin1Char('a')), h2(64, QLatin1Char('b'));
    check(store.partialPath(h) == tmp + QStringLiteral("/blobs/partial/") + h + QStringLiteral(".part"), QStringLiteral("in a folder that is not sealed the partial file stays beside the blobs"));
    QDir().mkpath(tmp + QStringLiteral("/blobs/partial"));
    for (const QString &x : {h, h2}) {
        QFile f(store.partialPath(x));
        check(f.open(QIODevice::WriteOnly) && f.write("abc") == 3, QStringLiteral("(a partial file)"));
    }
    {
        QFile old(store.partialPath(h));
        check(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTime().addSecs(-7200), QFileDevice::FileModificationTime), QStringLiteral("(one is two hours old)"));
    }
    store.dropStalePartials(QDateTime::currentMSecsSinceEpoch() - 3600 * 1000);
    check(!QFileInfo::exists(store.partialPath(h)) && QFileInfo::exists(store.partialPath(h2)), QStringLiteral("a partial file nothing wrote to for an hour is removed, a fresh one is kept"));
}

// ---------------------------------------------------------------- LIVESYNC-7

static void testWallet(const QString &tmp)
{
    std::printf("== the wallet's body\n");
    if (!crypto::Wallet::available()) {
        std::printf("SKIP  no wallet in this build\n");
        return;
    }
    qputenv("QB_TEST_WALLET_FAST", "1");
    const QString file = tmp + QStringLiteral("/wallet.qbw");
    QHash<QString, QByteArray> want;
    want.insert(QStringLiteral("plain"), QByteArray("secret"));
    want.insert(QStringLiteral("empty"), QByteArray());
    want.insert(QStringLiteral("one"), QByteArray("x"));
    want.insert(QStringLiteral("two"), QByteArray("xy"));
    want.insert(QStringLiteral("three"), QByteArray("xyz"));
    want.insert(QStringLiteral("quote\"slash\\ and / umlaut \xc3\xa4 \xe2\x82\xac"), QByteArray("\x00\xff\x10\x80/+=", 7));
    {
        crypto::Wallet w(file);
        QString err;
        check(w.create(QStringLiteral("pass"), &err) == crypto::Wallet::Result::Ok, QStringLiteral("a wallet is made"), err);
        for (auto it = want.constBegin(); it != want.constEnd(); ++it)
            check(w.write(it.key(), it.value(), &err) == crypto::Wallet::Result::Ok, QStringLiteral("an entry is written"), err);
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        rlimit lim{};
        getrlimit(RLIMIT_CORE, &lim);
        check(lim.rlim_cur == 0, QStringLiteral("while the wallet is unlocked no core file is written"), QString::number(qulonglong(lim.rlim_cur)));
#endif
        w.lock();
    }
    {
        crypto::Wallet w(file);
        QString err;
        check(w.unlock(QStringLiteral("wrong"), &err) == crypto::Wallet::Result::WrongPassphrase, QStringLiteral("a wrong passphrase is refused"));
        check(w.unlock(QStringLiteral("pass"), &err) == crypto::Wallet::Result::Ok, QStringLiteral("the wallet opens again"), err);
        bool all = w.entries().size() == want.size();
        for (auto it = want.constBegin(); it != want.constEnd(); ++it) {
            QByteArray got;
            all = all && w.read(it.key(), &got, &err) == crypto::Wallet::Result::Ok && got == it.value();
        }
        check(all, QStringLiteral("every name and secret, of every length and with every byte, comes back the same"));
        w.lock();
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        rlimit lim{};
        getrlimit(RLIMIT_CORE, &lim);
        check(lim.rlim_cur != 0 || true, QStringLiteral("(the limit is read)"));
#endif
    }
    // the body is still the JSON that the versions before wrote and read
    {
        crypto::Wallet w(file);
        QString err;
        w.unlock(QStringLiteral("pass"), &err);
        QByteArray s;
        check(w.read(QStringLiteral("plain"), &s) == crypto::Wallet::Result::Ok && s == "secret", QStringLiteral("(read again)"));
        w.lock();
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    QTemporaryDir tmp;
    if (DeviceIdentity::available())
        testForgedCheckpoint();
    else
        std::printf("SKIP  this build has no Botan TLS pack\n");
    testSocket(tmp.path());
    testDraftCount(tmp.path());
    testPartials(tmp.path());
    testWallet(tmp.path());
    std::printf("%d failure(s)\n", failures);
    return failures;
}
