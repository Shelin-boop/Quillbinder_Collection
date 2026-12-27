// 0.112.0: encrypted projects on Quillbinder Server. Checks:
//   base     nothing of an encrypted project lies on the drive as plain text in between (veiled files, the ZIP part of a backup, a transfer
//            that is not whole yet); the marker names the keys of servers, and a device uses only one that the server itself has signed
//   reseal   a project that goes to a server is encrypted once more while everybody goes on writing, and again when it leaves it
//   xvfb-run -a ./qb_v0112n_tests /tmp/shots        (QB_V0112N_PART=<base|reseal|...>[,...] runs those parts)
#include "nas_fixture.h"

#include "core/Backup.h"
#include "core/SafeSave.h"
#include "core/Zip.h"
#include "core/collab/Blobs.h"
#include "core/collab/Reseal.h"
#include "core/collab/ServerKeys.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"

#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>
#include <QThread>

#include <atomic>

namespace {
const QByteArray kWriterPass = "correct horse battery staple again", kRecoveryPass = "the recovery words are kept on paper";
struct Keys {
    QString writer, recovery, server;
    crypto::Recipients pair() const { return crypto::Recipients{writer, recovery, {}}; }
};
// the writer's keys and one of a server, all in the ring of this process
QByteArray &serverPublic()
{
    static QByteArray k;
    return k;
}
const Keys &keys()
{
    static const Keys k = [] {
        Keys n;
        crypto::KeyRing &ring = crypto::KeyRing::device();
        n.writer = ring.createKey(QStringLiteral("Test Writer"), kWriterPass);
        n.recovery = ring.createKey(QStringLiteral("Test Recovery"), kRecoveryPass);
        ring.removeKey(n.recovery, true);
        ring.unlock(n.writer, kWriterPass);
        crypto::KeyRing other;
        n.server = other.createKey(QStringLiteral("NAS"), "the server's own passphrase");
        serverPublic() = other.exportPublicKey(n.server);
        ring.save(crypto::KeyRing::deviceDir());
        crypto::keyfolder::setRoles(crypto::keyfolder::Roles{n.writer, n.recovery});
        return n;
    }();
    return k;
}
} // namespace

// every file below a folder whose bytes hold one of the words
static QStringList filesWith(const QString &folder, const QList<QByteArray> &words)
{
    QStringList out;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        const QByteArray all = readAll(f);
        for (const QByteArray &w : words)
            if (all.contains(w)) {
                out << f;
                break;
            }
    }
    return out;
}

static const QStringList words()
{
    static const QStringList w = QStringLiteral("harbor lantern keeper winter granite letter sailor thunder meadow copper river window").split(QLatin1Char(' '));
    return w;
}
// text that no compression makes small, with a word in it that nothing else has
static QByteArray longText(qint64 bytes, const QByteArray &sign)
{
    QByteArray t;
    QRandomGenerator g(7);
    while (t.size() < bytes) {
        t += words().at(g.bounded(words().size())).toLatin1() + ' ' + QByteArray::number(g.generate(), 36) + ' ';
        if (g.bounded(40) == 0)
            t += sign + '\n';
    }
    return t;
}

// ================================================================ nothing plain in between

static void testBase(const QString &tmp)
{
    std::printf("== files that nobody else can read\n");
    const QByteArray sign = "SECRETSIGN", text = longText(3000000, sign);
    const QString f = tmp + QStringLiteral("/between");
    {
        veil::File out(f);
        bool ok = out.open(QIODevice::WriteOnly | QIODevice::Truncate);
        for (qint64 at = 0; at < text.size(); at += 70001)
            ok = ok && out.write(text.mid(at, 70001)) == qMin<qint64>(70001, text.size() - at);
        out.close();
        check(ok && veil::sizeOf(f) == text.size() && !readAll(f).contains(sign) && !readAll(f).contains("harbor"), QStringLiteral("what is written into it is not on the drive"));
    }
    {
        veil::File in(f);
        check(in.open(QIODevice::ReadOnly) && in.readAll() == text && in.atEnd(), QStringLiteral("... and is read back as it was"));
        check(in.seek(1234567) && in.read(1000) == text.mid(1234567, 1000), QStringLiteral("... from any place"));
    }
    {
        veil::File more(f);
        bool ok = more.open(QIODevice::Append) && more.write("the end") == 7;
        more.close();
        veil::File in(f);
        ok = ok && in.open(QIODevice::ReadOnly) && in.readAll() == text + "the end";
        check(ok, QStringLiteral("it goes on where it ended"));
    }
    const QByteArray before = readAll(f);
    {
        veil::File again(f);
        again.open(QIODevice::WriteOnly | QIODevice::Truncate);
        again.write(text);
        again.close();
    }
    check(readAll(f).left(4096) != before.left(4096), QStringLiteral("a new file has a new key"));
    check(veil::remove(f) && !QFileInfo::exists(f) && veil::sizeOf(f) == 0, QStringLiteral("it goes with its key"));
    {
        QFile strange(f);
        strange.open(QIODevice::WriteOnly);
        strange.write(before);
        strange.close();
        veil::File in(f);
        check(!in.open(QIODevice::ReadOnly) && veil::sizeOf(f) == 0, QStringLiteral("one of an earlier start of the program is nothing any more"));
        veil::remove(f);
    }
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }

    std::printf("== the keys of servers in the marker\n");
    const Made m = makeProject(tmp + QStringLiteral("/marker"), QStringLiteral("Marked"));
    QString err;
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("a project is encrypted"), err);
    const std::unique_ptr<net::DeviceIdentity> nas(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS"))), other(net::DeviceIdentity::createEphemeral(QStringLiteral("Other")));
    crypto::ProjectSettings s = crypto::settingsOf(m.folder);
    check(s.recipients.servers.isEmpty() && !crypto::markerContent(s).contains("servers") && !crypto::markerContent(s).contains("PUBLIC KEY"), QStringLiteral("without a server the marker is what it was"));
    const crypto::ServerKey real = serverkeys::make(*nas, QStringLiteral("NAS"), keys().server, serverPublic());
    const auto put = [&](const crypto::ServerKey &k) {
        crypto::ProjectSettings n = s;
        n.recipients.servers = {k};
        safesave::writeFile(m.folder + QLatin1Char('/') + crypto::markerName(), crypto::markerContent(n), nullptr);
    };
    const auto keyOf = [&](const QString &d) { return d == nas->deviceId() ? nas->publicKeyDer() : d == other->deviceId() ? other->publicKeyDer() : QByteArray(); };
    QStringList missing;
    put(real);
    s = crypto::settingsOf(m.folder);
    check(s.recipients.servers.size() == 1 && s.recipients.servers.first() == real && s.recipients.servers.first().proof == real.proof && s.recipients.servers.first().publicKey == real.publicKey
              && s.recipients.owners() == QStringList({keys().writer, keys().recovery}) && s.recipients == keys().pair(),
          QStringLiteral("a marker with a server is read as it was written"));
    check(crypto::ownersKeys(m.folder).keys().size() == 2 && crypto::ownersKeys(m.folder).value(keys().writer) == crypto::KeyRing::device().exportPublicKey(keys().writer),
          QStringLiteral("... and carries the public keys that the server needs"));
    check(s.recipients.list().size() == 2, QStringLiteral("a key that this device did not take is not encrypted to"));
    crypto::ServerKey forged = real;
    forged.proof[10] = char(forged.proof[10] ^ 1);
    crypto::ServerKey stranger = serverkeys::make(*other, QStringLiteral("NAS"), keys().server, serverPublic());
    stranger.device = nas->deviceId();
    crypto::ServerKey unknown = serverkeys::make(*other, QStringLiteral("NAS"), keys().server, serverPublic());
    crypto::ServerKey swapped = real;
    {
        crypto::KeyRing thief;
        swapped.publicKey = thief.exportPublicKey(thief.createKey(QStringLiteral("Thief"), "a thief's passphrase"));
    }
    int refused = 0;
    for (const crypto::ServerKey &k : {forged, stranger, swapped}) {
        put(k);
        missing.clear();
        refused += serverkeys::take(m.folder, keyOf, &missing) && missing.size() == 1 && crypto::settingsOf(m.folder).recipients.list().size() == 2;
    }
    put(unknown);
    missing.clear();
    refused += serverkeys::take(m.folder, [&](const QString &d) { return d == nas->deviceId() ? nas->publicKeyDer() : QByteArray(); }, &missing) && missing.size() == 1;
    check(refused == 4 && !crypto::KeyRing::device().contains(keys().server), QStringLiteral("a key that the server did not sign, or that is another one, is not taken"), QString::number(refused));
    put(real);
    missing.clear();
    check(serverkeys::take(m.folder, keyOf, &missing) && missing.isEmpty() && crypto::settingsOf(m.folder).recipients.list().size() == 3, QStringLiteral("the server's own is"));
    {
        const vault::Scope scope(m.folder);
        safesave::writeFile(m.folder + QStringLiteral("/content/x.txt"), sign, nullptr);
        QByteArray back;
        check(crypto::messageKeyIds(m.folder + QStringLiteral("/content/x.txt")).size() == 3 && vault::readFile(m.folder + QStringLiteral("/content/x.txt"), &back) && back == sign,
              QStringLiteral("what is written in the project is encrypted to it, too"));
        QFile::remove(m.folder + QStringLiteral("/content/x.txt"));
    }

    std::printf("== a backup of an encrypted project\n");
    {
        const Made b = makeProject(tmp + QStringLiteral("/backup"), QStringLiteral("Kept"));
        check(crypto::encryptFolder(b.folder, keys().pair(), {}, &err), QStringLiteral("a second project"), err);
        auto p = Project::open(b.folder, &err);
        // (text that cannot be packed: a file of some megabytes, so that it is there for longer than one look)
        QByteArray noise(12000000, Qt::Uninitialized);
        QRandomGenerator::global()->fillRange(reinterpret_cast<quint32 *>(noise.data()), noise.size() / 4);
        p->docs()->text(b.ch1)->setPlainText(QString::fromLatin1(sign + '\n' + noise.toBase64()));
        check(p->save(&err), QStringLiteral("... with a long text"), err);
        const QString dir = tmp + QStringLiteral("/backups");
        QDir().mkpath(dir);
        // the ZIP part is there for a moment only: another thread looks all the time
        QStringList plain;
        int looked = 0;
        std::atomic<bool> stop{false};
        std::unique_ptr<QThread> watcher(QThread::create([&] {
            while (!stop) {
                for (const QString &n : QDir(dir).entryList(QDir::Files | QDir::Hidden)) {
                    QFile f(dir + QLatin1Char('/') + n); // (the start is enough: a ZIP file begins with its sign and the first name)
                    if (!f.open(QIODevice::ReadOnly))
                        continue;
                    const QByteArray start = f.read(20000);
                    looked += start.isEmpty() ? 0 : 1;
                    if (start.contains(sign) || start.contains("PK\x03\x04") || start.contains("content/"))
                        plain << n;
                }
                QThread::usleep(200);
            }
        }));
        watcher->start();
        QString made;
        const bool ok = backup::backupProject(p.get(), dir, 3, &made, &err);
        stop = true;
        watcher->wait();
        check(ok && made.endsWith(QLatin1String(".zip.gpg")) && crypto::isWholeMessage(made), QStringLiteral("a backup is made"), err);
        check(looked > 1 && plain.isEmpty(), QStringLiteral("... and at no moment lay in its folder as a plain ZIP file (%1 looks)").arg(looked), plain.join(QLatin1Char('\n')));
        const QString zip = tmp + QStringLiteral("/back.zip");
        check(crypto::KeyRing::device().decryptFile(made, zip) == crypto::Error::None && ZipReader(zip).isValid(), QStringLiteral("... that opens"));
    }

    std::printf("== a transfer that is not whole yet\n");
    {
        const vault::Scope scope(m.folder);
        BlobStore here(m.folder + QStringLiteral("/livesync/incoming")), there(tmp + QStringLiteral("/there"));
        const QByteArray content = longText(5000000, sign);
        const QString hash = there.put(content);
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'a'), QByteArray(32, 'b'), nullptr);
        auto in = std::make_unique<BlobHub>(pr.a, &here);
        auto out = std::make_unique<BlobHub>(pr.b, &there);
        qint64 got = 0;
        bool whole = false, dead = false, resumed = false;
        const auto wire = [&](net::MemLink *link, BlobHub *hub) {
            QObject::connect(link, &net::Link::frameReceived, hub, [&, hub](const net::Frame &f) {
                if (dead)
                    return;
                bool ok = false;
                if (f.kind == net::Frame::Json) {
                    const QJsonObject o = f.object(&ok);
                    if (hub->handleMessage(o))
                        return;
                    if (o.value(QStringLiteral("t")).toString() == QLatin1String("BLOB_GET"))
                        hub->send(o.value(QStringLiteral("hash")).toString(), o.value(QStringLiteral("id")).toString(), QString(), qint64(o.value(QStringLiteral("offset")).toDouble()));
                } else {
                    got += f.payload.size();
                    hub->handleData(f);
                    dead = !resumed && got > 1000000;
                }
            });
        };
        wire(pr.a, in.get());
        wire(pr.b, out.get());
        QObject::connect(in.get(), &BlobHub::received, in.get(), [&] { whole = true; });
        in->request(hash);
        waitFor([&] { return dead; });
        const qint64 part = here.partialSize(hash);
        pr.a->close(); // the connection is gone in the middle
        in.reset();
        out.reset();
        check(!whole && part > 0 && here.partialSize(hash) >= part && filesWith(m.folder, {sign, "harbor"}).isEmpty(),
              QStringLiteral("the part that came lies there, and nobody can read it"), QStringLiteral("%1 of %2").arg(part).arg(got));
        dead = false;
        resumed = true;
        pr = net::MemLink::createPair(QByteArray(32, 'a'), QByteArray(32, 'b'), nullptr);
        in = std::make_unique<BlobHub>(pr.a, &here);
        out = std::make_unique<BlobHub>(pr.b, &there);
        wire(pr.a, in.get());
        wire(pr.b, out.get());
        QObject::connect(in.get(), &BlobHub::received, in.get(), [&] { whole = true; });
        got = 0;
        in->request(hash);
        QByteArray back;
        const bool came = waitFor([&] { return whole; });
        check(came && got < content.size() && here.read(hash, &back) && back == content && filesWith(m.folder, {sign, "harbor"}).isEmpty(),
              QStringLiteral("... the rest follows, and the whole is encrypted"), QStringLiteral("%1 came").arg(got));
        in.reset();
        out.reset();
    }
}

// ================================================================ encrypted once more

static QSet<int> recipientCounts(const QString &folder)
{
    QSet<int> n;
    Manifest mf;
    Manifest::scan(folder, QString(), {}, &mf);
    for (const ManifestEntry &e : mf.entries)
        if (e.path != crypto::markerName())
            n.insert(int(crypto::messageKeyIds(folder + QLatin1Char('/') + e.path).size()));
    return n;
}

// two devices that were paired, each with the other's address
static void know(Dev &x, Dev &y)
{
    net::PeerRecord rx, ry; // x's record of y, y's of x
    rx.pin = y.id->pin(), rx.publicKey = y.id->publicKeyDer(), rx.name = y.name;
    ry.pin = x.id->pin(), ry.publicKey = x.id->publicKeyDer(), ry.name = x.name;
    net::PeerRecord::makeKeys(rx, ry);
    x.svc->peers()->add(rx);
    y.svc->peers()->add(ry);
    x.svc->setPeerAddress(y.id->deviceId(), QStringLiteral("127.0.0.1"), y.svc->port());
    y.svc->setPeerAddress(x.id->deviceId(), QStringLiteral("127.0.0.1"), x.svc->port());
}

// the text of a document as its file has it, the encryption taken off
static QByteArray textIn(const QString &folder, const QString &doc)
{
    return vault::readOrEmpty(folder + QStringLiteral("/content/") + doc + QStringLiteral("/text.md"));
}

// An encrypted project on two devices that were apart, and were written on both
static void testApart(const QString &tmp, bool encrypted)
{
    std::printf("== %s project, written on two devices that do not reach each other\n", encrypted ? "an encrypted" : "a");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Apart"));
    check(!encrypted || crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("a project is made"), err);
    Dev a(tmp, QStringLiteral("Desk")), b(tmp, QStringLiteral("Tablet"));
    know(a, b);
    const QString uuid = a.svc->shareProject(m.folder, &err);
    a.svc->setAccess(uuid, b.id->deviceId(), Role::Editor);
    const QString copy = b.svc->joinProject(a.id->deviceId(), uuid, QStringLiteral("Apart"), QStringLiteral("127.0.0.1"), a.svc->port(), &err);
    check(waitFor([&] { return !copy.isEmpty() && stateOf(copy) == stateOf(m.folder); }, 20000), QStringLiteral("a second device has a copy"), err);
    a.svc->stop();
    {
        Win w;
        check(waitFor([&] { return b.svc->hostSession(uuid) != nullptr; }, 20000) && w.open(*b.svc, copy), QStringLiteral("the second device works by itself"), w.error);
        BinderItem *it = w.project->model()->createItem(w.project->draft(), -1, ItemType::Text, QStringLiteral("On the train"));
        check(w.write(m.ch2, QStringLiteral("Written on the train.")) && it && waitFor([&] { return textIn(copy, m.ch2).contains("Written on the train."); }), QStringLiteral("... and the writer goes on there"));
    }
    {
        // (the other one, which nobody reaches: an own service on another port would find it, so it is written without one)
        auto p = Project::open(m.folder, &err);
        p->docs()->text(m.ch1)->setPlainText(QStringLiteral("Written at the desk."));
        check(p->save(&err), QStringLiteral("the first one was written, too"), err);
    }
    check(a.svc->start(&err), QStringLiteral("they reach each other again"), err);
    a.svc->setPeerAddress(b.id->deviceId(), QStringLiteral("127.0.0.1"), b.svc->port());
    b.svc->setPeerAddress(a.id->deviceId(), QStringLiteral("127.0.0.1"), a.svc->port());
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 40000), QStringLiteral("both have the same again"));
    for (const QString &f : {m.folder, copy}) {
        auto p = Project::open(f, &err);
        check(p && p->docs()->text(m.ch1)->toPlainText() == QLatin1String("Written at the desk.") && p->docs()->text(m.ch2)->toPlainText() == QLatin1String("Written on the train."),
              f == copy ? QStringLiteral("... with both texts, on the second device") : QStringLiteral("... with both texts, on the first"), err);
    }
}

static void testReseal(const QString &tmp)
{
    std::printf("== a project goes to a server and leaves it\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Secret"));
    QStringList more;
    {
        auto p = Project::open(m.folder, &err);
        for (int i = 0; i < 60; ++i) {
            BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene %1").arg(i));
            more << it->id;
            p->docs()->text(it->id)->setPlainText(QStringLiteral("Scene number %1 begins here.").arg(i));
        }
        p->save(&err);
        QFile big(m.folder + QStringLiteral("/content/") + m.ch2 + QStringLiteral("/picture.png"));
        big.open(QIODevice::WriteOnly);
        big.write(longText(9000000, "BIGFILE"));
    }
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("a project with 62 texts and a file of 9 MB is encrypted"), err);
    Dev a(tmp, QStringLiteral("Desk")), b(tmp, QStringLiteral("Tablet"));
    know(a, b);
    const std::unique_ptr<net::DeviceIdentity> nas(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS")));
    const crypto::ServerKey key = serverkeys::make(*nas, QStringLiteral("NAS"), keys().server, serverPublic());
    const QString uuid = a.svc->shareProject(m.folder, &err);
    a.svc->setAccess(uuid, b.id->deviceId(), Role::Editor);
    const QString copy = b.svc->joinProject(a.id->deviceId(), uuid, QStringLiteral("Secret"), QStringLiteral("127.0.0.1"), a.svc->port(), &err);
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 20000), QStringLiteral("a second device has a copy"), err);
    check(recipientCounts(m.folder) == QSet<int>{2}, QStringLiteral("all is encrypted to two keys"));
    check(!a.svc->setServerKey(uuid, key, &err) && recipientCounts(m.folder) == QSet<int>{2}, QStringLiteral("the key of a server that the device does not know is refused"), err);
    {
        net::PeerRecord r;
        r.pin = nas->pin(), r.publicKey = nas->publicKeyDer(), r.name = QStringLiteral("NAS");
        net::PeerRecord other;
        net::PeerRecord::makeKeys(r, other);
        a.svc->peers()->add(r);
        b.svc->peers()->add(r);
    }
    Win wa, wb;
    check(wa.open(*a.svc, m.folder) && wb.open(*b.svc, copy), QStringLiteral("both have it open"), wa.error + wb.error);
    int told = 0;
    QObject::connect(wb.client.get(), &ServiceClient::eventApplied, wb.client.get(),
                     [&](qint64, const QString &, const QString &, bool, const QJsonArray &, const QStringList &paths, const QJsonObject &) {
                         for (const QString &p : paths)
                             told += p.contains(QLatin1String("Scene")) || (p.startsWith(QLatin1String("content/")) && !p.contains(m.ch1) && !p.contains(m.ch2));
                     });
    const QHash<QString, qint64> revs = a.svc->hostSession(uuid)->revs();
    const QJsonObject versions = a.svc->hostSession(uuid)->versions().all().toJson(a.svc->hostSession(uuid)->versions().all().keys());
    check(!a.svc->sealing(uuid).complete && a.svc->setServerKey(uuid, key, &err), QStringLiteral("the project is given to the server's key"), err);
    check(a.svc->sealing(uuid).running, QStringLiteral("... which takes a while"));
    // both go on writing meanwhile
    check(wa.write(m.ch1, QStringLiteral("Written at the desk meanwhile.")) && wb.write(m.ch2, QStringLiteral("Written on the tablet meanwhile.")), QStringLiteral("the writer goes on, on both devices"));
    check(waitFor([&] { return a.svc->sealing(uuid).complete; }, 60000), QStringLiteral("it comes to an end"), a.svc->sealing(uuid).problem);
    check(recipientCounts(m.folder) == QSet<int>{3}, QStringLiteral("every file is encrypted to the server's key as well"));
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 20000) && recipientCounts(copy) == QSet<int>{3}, QStringLiteral("... on the other device, too"));
    check(told == 0 && !wb.stale, QStringLiteral("no window was told to read its texts again"), QString::number(told));
    {
        const QHash<QString, qint64> now = a.svc->hostSession(uuid)->revs();
        const QJsonObject then = a.svc->hostSession(uuid)->versions().all().toJson(a.svc->hostSession(uuid)->versions().all().keys());
        QStringList counted;
        for (auto it = now.constBegin(); it != now.constEnd(); ++it)
            if (it.value() != revs.value(it.key()))
                counted << it.key();
        for (const QString &k : then.keys())
            if (then.value(k) != versions.value(k))
                counted << k;
        counted.removeIf([&](const QString &k) { return k.contains(m.ch1) || k.contains(m.ch2) || k == QLatin1String("structure") || k == QLatin1String("index"); });
        check(counted.isEmpty(), QStringLiteral("nothing counts as changed but what was written"), counted.join(QLatin1Char(' ')));
    }
    check(QDir(m.folder + QStringLiteral("/livesync/reseal")).entryList(QDir::Files).isEmpty() && filesWith(m.folder, {"BIGFILE", "begins here"}).isEmpty(), QStringLiteral("nothing is left over, nothing lies there as plain text"));
    wa.client->unlock({"doc:" + m.ch1});
    check(wb.write(m.ch1, QStringLiteral("Written later.")) && waitFor([&] { return textIn(m.folder, m.ch1).contains("Written later.") && stateOf(copy) == stateOf(m.folder); }) && recipientCounts(m.folder) == QSet<int>{3},
          QStringLiteral("what is written later is encrypted to all three"));
    check(waitFor([&] { return textIn(m.folder, m.ch1).contains("Written later.") && textIn(copy, m.ch1).contains("Written later."); }), QStringLiteral("... and arrives"));

    std::printf("== a device that does not know servers for encrypted projects\n");
    {
        net::MemLink::Pair pr = net::MemLink::createPair(a.id->pin(), b.id->pin(), nullptr);
        a.svc->hostSession(uuid)->addLink(pr.a);
        QJsonObject last;
        QObject::connect(pr.b, &net::Link::frameReceived, pr.b, [&](const net::Frame &f) {
            bool ok = false;
            if (const QJsonObject o = f.object(&ok); o.value(QStringLiteral("t")).toString() == QLatin1String("ERROR"))
                last = o;
        });
        pr.b->send(net::Frame::json(proto::make(QStringLiteral("HELLO"), uuid, QJsonObject{{QStringLiteral("protoMin"), 3}, {QStringLiteral("protoMax"), 3}, {QStringLiteral("name"), QStringLiteral("Old")},
                                                                                          {QStringLiteral("session"), QStringLiteral("old")}, {QStringLiteral("caps"), QJsonArray{QStringLiteral("live")}}})));
        pr.b->send(net::Frame::json(proto::make(QStringLiteral("JOIN"), uuid, QJsonObject{{QStringLiteral("epoch"), 0}, {QStringLiteral("seq"), 0}})));
        const bool told = waitFor([&] { return !last.isEmpty(); });
        check(told && last.value(QStringLiteral("code")).toString() == QLatin1String("UNSUPPORTED_VERSION") && last.value(QStringLiteral("msg")).toString().contains(QLatin1String("0.112")),
              QStringLiteral("does not get in, and hears why"), QString::fromUtf8(QJsonDocument(last).toJson()));
        pr.b->close();
    }

    std::printf("== it leaves the server, and the program ends in the middle\n");
    wa.project.reset(), wa.client.reset();
    wb.project.reset(), wb.client.reset();
    a.svc->setAccess(uuid, nas->deviceId(), Role::Editor);
    a.svc->setAccess(uuid, nas->deviceId(), Role::None);
    check(a.svc->sealing(uuid).running && a.svc->sealing(uuid).servers.isEmpty(), QStringLiteral("without its access the server's key goes"));
    waitFor([&] { return a.svc->sealing(uuid).done >= 16 || a.svc->sealing(uuid).complete; });
    const bool cut = !a.svc->sealing(uuid).complete;
    a.svc->stop();
    check(cut && recipientCounts(m.folder) == QSet<int>({2, 3}), QStringLiteral("(it was cut off in the middle)"));
    check(a.svc->start(&err) && waitFor([&] { return a.svc->sealing(uuid).complete; }, 60000) && recipientCounts(m.folder) == QSet<int>{2}, QStringLiteral("at the next start it goes on until all is done"), err + a.svc->sealing(uuid).problem);
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 20000) && recipientCounts(copy) == QSet<int>{2}, QStringLiteral("... on both devices"));
    a.svc->stop();
    check(a.svc->start(&err) && waitFor([&] { return a.svc->isHosting(uuid); }) && !a.svc->sealing(uuid).running, QStringLiteral("after that nothing is looked through any more"));
    auto p = Project::open(copy, &err);
    check(p && p->docs()->text(m.ch1)->toPlainText() == QLatin1String("Written later.") && p->docs()->text(more.at(33))->toPlainText() == QLatin1String("Scene number 33 begins here."),
          QStringLiteral("all texts are there"), err);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("HOME", home.path().toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0112nTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0112nTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();

    const QStringList parts = qEnvironmentVariable("QB_V0112N_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto want = [&](const char *p) { return parts.isEmpty() || parts.contains(QLatin1String(p)); };
    QTemporaryDir work;
    const auto dir = [&](const char *p) {
        const QString d = work.path() + QLatin1Char('/') + QLatin1String(p);
        QDir().mkpath(d);
        return d;
    };
    const bool net = net::DeviceIdentity::available() && net::TlsLink::available();
    if (!net)
        check(true, QStringLiteral("(this build has no Botan TLS: the checks with connections are skipped)"));
    if (net && want("base"))
        testBase(dir("base"));
    if (net && want("apart"))
        testApart(dir("apart"), true);
    if (net && want("apart0"))
        testApart(dir("apart0"), false);
    if (net && want("reseal"))
        testReseal(dir("reseal"));
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
