// 0.112.0: encrypted projects on Quillbinder Server. Checks:
//   base     nothing of an encrypted project lies on the drive as plain text in between (veiled files, the ZIP part of a backup, a transfer
//            that is not whole yet); the marker names the keys of servers, and a device uses only one that the server itself has signed
//   reseal   a project that goes to a server is encrypted once more while everybody goes on writing, and again when it leaves it
//   apart    an encrypted project that was written on two devices while they did not reach each other comes together again (apart0: a plain one)
//   home     which connections are "at home", by the interfaces that this device has
//   lockbox  the locks as a file: all of them have to be open, one gives nothing
//   keyplace the key file on another device: addresses, a web server, a real Samba server
//   vault, gone, emergency, back   the real server and a device: locks are set up on its page and an encrypted project goes there; then
//            the server starts again, the key file goes, the Emergency Opening and other locks, the project leaves the server
//   road, ownkeys, tabletsown, from0112   (0.112.1) every ticked device opens the lock and reads the projects with its own key: the PC is off and
//            the tablet writes; devices with and without a tick, one that is removed; a project made on the tablet; locks that 0.112.0 has set up
//   windows  the questions of a server in the program, and "Put on the Server" with an encrypted project; when Live Sync starts by itself
// Built without QB_NAS_SERVER (a program that comes without the server) it has the parts base, reseal, apart, apart0, home, and windows.
//   xvfb-run -a ./qb_v0112n_tests /tmp/shots        (QB_V0112N_PART=<base|reseal|...>[,...] runs those parts)
#include "nas_locks_fixture.h"

#ifdef QB_NAS_SERVER
#include "KeyPlace.h"
#include "LockBox.h"
#endif

#include "core/Backup.h"
#include "core/PathSafety.h"
#include "core/Platform.h"
#include "core/SafeSave.h"
#include "core/Zip.h"
#include "core/collab/Blobs.h"
#include "core/collab/Gate.h"
#include "core/collab/Reseal.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/ServerLocks.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"
#include "ui/LiveSyncServiceControl.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QSet>
#include <QLineEdit>
#include <QStandardPaths>
#include <QTest>
#include <QThread>

#include <atomic>
#ifdef QB_NAS_SERVER
#include <unistd.h>
#endif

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
        veil::File few(f);
        const bool ok = few.open(QIODevice::WriteOnly | QIODevice::Truncate) && few.write("few") == 3;
        check(ok && readAll(f).size() == 3, QStringLiteral("a few letters are on the drive at once: a full drive is told by the write that did not fit"), QString::number(readAll(f).size()));
        few.close();
        veil::remove(f);
    }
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
        // the ZIP file is there for a moment only, in the backups' work folder: another thread looks there and in the backup folder all the
        // time (until 2026-12-28 it looked in the backup folder alone, where only the finished file ever is)
        QStringList plain;
        int looked = 0;
        std::atomic<bool> stop{false};
        std::unique_ptr<QThread> watcher(QThread::create([&, works = backup::workDirectory()] {
            while (!stop) {
                for (const QString &folder : {works, dir})
                    for (QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
                        const QString f = it.next();
                        const QByteArray start = startOf(f, 20000); // (enough: a ZIP file begins with its sign and the first name)
                        looked += folder == works && f.endsWith(QLatin1String(".part")) && !start.isEmpty() ? 1 : 0;
                        if (start.contains(sign) || start.contains("PK\x03\x04") || start.contains("content/"))
                            plain << f;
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
        check(looked > 1 && plain.isEmpty(), QStringLiteral("... and at no moment lay on the disk as a plain ZIP file (%1 looks at what it is made of)").arg(looked), plain.join(QLatin1Char('\n')));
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
        check(!QFileInfo::exists(here.partialPath(hash)), QStringLiteral("... and of the parts nothing is left"));
        // one whose bytes are not what was promised
        QString wrong;
        QObject::connect(in.get(), &BlobHub::failed, in.get(), [&](const QString &, const QString &code) { wrong = code; });
        const QByteArray other = longText(300000, sign);
        const QString bad = there.put(other);
        {
            QFile f(there.path(bad));
            f.open(QIODevice::ReadWrite);
            f.write("x");
        }
        in->request(bad);
        check(waitFor([&] { return !wrong.isEmpty(); }) && wrong == QLatin1String("HASH_MISMATCH") && !here.has(bad) && !QFileInfo::exists(here.partialPath(bad)),
              QStringLiteral("one that is not what was promised is thrown away as a whole"), wrong);
        in.reset();
        out.reset();
    }
}

// A large file is decrypted on another thread, and the window saves and opens texts meanwhile
static void testRing(const QString &tmp)
{
    std::printf("== the key ring while a large file is decrypted\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    const QStringList to = keys().pair().owners();
    const QString plain = tmp + QStringLiteral("/plain"), sealed = tmp + QStringLiteral("/sealed");
    QFile f(plain);
    f.open(QIODevice::WriteOnly);
    const QByteArray piece = longText(8000000, "BIGFILE");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (int i = 0; i < 16; ++i) {
        f.write(piece);
        hash.addData(piece);
    }
    f.close();
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const crypto::Error made = ring.encryptFile(plain, sealed, to);
    check(made == crypto::Error::None, QStringLiteral("a file of 128 MB is encrypted"), crypto::errorText(made));
    std::atomic<bool> has{false}, done{false};
    crypto::Error e = crypto::Error::None;
    QByteArray got;
    const std::unique_ptr<QThread> work(QThread::create([&] {
        crypto::SharedRing shared;
        has = true;
        got = ring.decryptFileSha256(sealed, &e, [&] { shared.between(); });
        done = true;
    }));
    work->start();
    waitFor([&] { return has.load(); });
    int right = 0, all = 0;
    qint64 worst = 0;
    while (!done) {
        const QByteArray text = "Text " + QByteArray::number(++all);
        QElapsedTimer took;
        took.start();
        {
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            if (done)
                break;
            right += ring.decrypt(ring.encrypt(text, to)) == text;
        }
        worst = qMax(worst, took.elapsed());
        QThread::msleep(5);
    }
    work->wait();
    std::printf("INFO  %d texts meanwhile, the longest took %lld ms\n", right, static_cast<long long>(worst));
    check(right >= 2 && right >= all - 1, QStringLiteral("texts are saved and opened while it is decrypted"), QStringLiteral("%1 of %2").arg(right).arg(all));
    check(e == crypto::Error::None && got == hash.result(), QStringLiteral("... and its content is right"), crypto::errorText(e));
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
    const auto titleIn = [](Dev &d, const QString &uuid) {
        RegistryEntry e;
        d.svc->registry()->find(uuid, &e);
        return e.title;
    };
    if (encrypted) // (as the program does it: the file does not tell the title, the folder does)
        check(QFile::rename(QDir(m.folder).entryInfoList({QStringLiteral("*.qbx")}).value(0).absoluteFilePath(), m.folder + QStringLiteral("/project.qbx")), QStringLiteral("(its file is called \"project.qbx\")"));
    Dev a(tmp, QStringLiteral("Desk")), b(tmp, QStringLiteral("Tablet"));
    know(a, b);
    const QString uuid = a.svc->shareProject(m.folder, &err);
    a.svc->setAccess(uuid, b.id->deviceId(), Role::Editor);
    check(titleIn(a, uuid) == QLatin1String("Apart") && a.svc->statusModel()->project(uuid).title == QLatin1String("Apart"), QStringLiteral("the other devices see it under its name"), titleIn(a, uuid));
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
    if (encrypted) { // (an encrypted project that was shared before 0.112.0)
        RegistryEntry e;
        check(a.svc->registry()->find(uuid, &e), QStringLiteral("(it is in the list of the shared projects)"));
        e.title = QStringLiteral("project");
        a.svc->registry()->upsert(e);
    }
    check(a.svc->start(&err), QStringLiteral("they reach each other again"), err);
    check(titleIn(a, uuid) == QLatin1String("Apart"), QStringLiteral("(under its name)"), titleIn(a, uuid));
    a.svc->setPeerAddress(b.id->deviceId(), QStringLiteral("127.0.0.1"), b.svc->port());
    b.svc->setPeerAddress(a.id->deviceId(), QStringLiteral("127.0.0.1"), a.svc->port());
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 40000), QStringLiteral("both have the same again"));
    for (const QString &f : {m.folder, copy}) {
        auto p = Project::open(f, &err);
        check(p && p->docs()->text(m.ch1)->toPlainText() == QLatin1String("Written at the desk.") && p->docs()->text(m.ch2)->toPlainText() == QLatin1String("Written on the train."),
              f == copy ? QStringLiteral("... with both texts, on the second device") : QStringLiteral("... with both texts, on the first"), err);
    }
}

// A project of which one file lost its first bytes goes to a server
static void testDamaged(const QString &tmp)
{
    std::printf("== one of its files is damaged\n");
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/damaged"), QStringLiteral("Damaged"));
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("(a project is encrypted)"), err);
    const QString name = QStringLiteral("content/") + m.ch1 + QStringLiteral("/text.md"), file = m.folder + QLatin1Char('/') + name;
    QByteArray bytes = readAll(file);
    {
        const vault::Scope scope(m.folder);
        check(vault::isSealedData(bytes.left(64)) && !vault::hasDamagedStart(file, bytes.left(64)), QStringLiteral("(its file is encrypted)"));
        bytes[0] = char(bytes.at(0) ^ 0x40);
        check(vault::hasDamagedStart(file, bytes.left(64)) && !vault::hasDamagedStart(file, QByteArray()) && !vault::hasDamagedStart(tmp + QStringLiteral("/text.md"), bytes.left(64)),
              QStringLiteral("a file whose first bytes are damaged is told from an empty one, and from one that lies elsewhere"));
    }
    QFile f(file);
    f.open(QIODevice::WriteOnly);
    f.write(bytes);
    f.close();
    Dev a(tmp, QStringLiteral("Laptop"));
    const std::unique_ptr<net::DeviceIdentity> nas(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS")));
    net::PeerRecord r, other;
    r.pin = nas->pin(), r.publicKey = nas->publicKeyDer(), r.name = QStringLiteral("NAS");
    net::PeerRecord::makeKeys(r, other);
    a.svc->peers()->add(r);
    const QString uuid = a.svc->shareProject(m.folder, &err);
    check(a.svc->setServerKey(uuid, serverkeys::make(*nas, QStringLiteral("NAS"), keys().server, serverPublic()), &err) && waitFor([&] { return !a.svc->sealing(uuid).problem.isEmpty(); }, 20000)
              && !a.svc->sealing(uuid).complete && a.svc->sealing(uuid).problem.contains(name),
          QStringLiteral("the writer is told which one it is"), [&] { return err + a.svc->sealing(uuid).problem; });
    check(readAll(file) == bytes, QStringLiteral("it stays as it is, and no encryption is put around it"));
    check(recipientCounts(m.folder) == QSet<int>({0, 3}) && crypto::messageKeyIds(m.folder + QStringLiteral("/content/") + m.ch2 + QStringLiteral("/text.md")).size() == 3,
          QStringLiteral("all the others are encrypted to the server's key"));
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
    {
        HostSession *host = a.svc->hostSession(uuid);
        QStringList wrong;
        for (const ManifestEntry &e : host->manifest().entries) {
            qint64 size = 0;
            if (Manifest::fileSha256(m.folder + QLatin1Char('/') + e.path, &size) != e.sha256 || size != e.size)
                wrong << e.path;
        }
        check(wrong.isEmpty(), QStringLiteral("the host knows every file as it is now"), wrong.join(QLatin1Char(' ')));
        // another program (a folder sync, for example) writes a file after it was read, and before the new one is put in its place
        QString path, was;
        for (const ManifestEntry &e : host->manifest().entries)
            if (e.path.contains(more.at(7)))
                path = e.path, was = e.sha256;
        const QString file = m.folder + QLatin1Char('/') + path, made = m.folder + QStringLiteral("/livesync/made");
        const QByteArray content = readAll(file);
        const syncsafe::Stamp seen = syncsafe::stampOf(file);
        const QDateTime time = QFileInfo(file).lastModified();
        const auto write = [](const QString &to, const QByteArray &bytes) {
            QFile f(to);
            return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
        };
        QByteArray text;
        crypto::Error e = crypto::Error::None;
        check(vault::readFile(file, &text), QStringLiteral("(a text is read)"));
        const QByteArray anew = crypto::KeyRing::device().encrypt(text, crypto::settingsOf(m.folder).recipients.list(), &e);
        HostSession::Resealed r{path, made, was, seen, {QCryptographicHash::hash(anew, QCryptographicHash::Sha256).toHex(), was.toLatin1(), anew.size()}};
        int replaced = -1;
        ServiceScope scope; // (as Reseal does it: the writes are the service's)
        check(!path.isEmpty() && write(made, anew) && write(file, content + "more") && host->replaceSealed({r}, &replaced, &err) && replaced == 0 && readAll(file) == content + "more",
              QStringLiteral("a file that another program wrote meanwhile is left as it is"), err);
        write(file, content);
        QFile back(file);
        check(back.open(QIODevice::ReadWrite) && back.setFileTime(time, QFileDevice::FileModificationTime), QStringLiteral("(it is as it was)"));
        check(e == crypto::Error::None && host->replaceSealed({r}, &replaced, &err) && replaced == 1 && readAll(file) == anew && !QFileInfo::exists(made), QStringLiteral("... and one that nobody wrote is replaced"),
              [&] { return QStringLiteral("%1 replaced; ").arg(replaced) + crypto::errorText(e) + err; });
    }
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
        check(!last.value(QStringLiteral("text")).toString().isEmpty() && last.value(QStringLiteral("text")) == last.value(QStringLiteral("msg")), QStringLiteral("... under the name, too, that version 0.112 reads"));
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

// ================================================================ at home

// Whether a server that asks is in the same home network goes by the interfaces of this device, which each system describes in its own way.
static void testHome()
{
    std::printf("== at home, or somewhere else\n");
    using serverlocks::isAtHome;
    static const QRegularExpression made(QStringLiteral("^(tun|tap|wg|ppp|veth|docker|br-|rmnet|ccmni|wwan|wwp)"));
    int cards = 0;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces())
        for (const QNetworkAddressEntry &e : i.addressEntries()) {
            std::printf("      %s: type %d, flags %d, %s/%d\n", qPrintable(i.name()), int(i.type()), int(i.flags()), qPrintable(e.ip().toString()), e.prefixLength());
            if (e.ip().protocol() != QAbstractSocket::IPv4Protocol || e.ip().isLoopback() || !(i.flags() & QNetworkInterface::IsUp) || e.prefixLength() > 30 || made.match(i.name()).hasMatch())
                continue;
            ++cards;
            const quint32 ip = e.ip().toIPv4Address(), mask = ~quint32(0) << (32 - e.prefixLength());
            const QHostAddress neighbor((ip & mask) | (((ip & ~mask) ^ 1) & ~mask)), outside(ip ^ (quint32(1) << (32 - e.prefixLength())));
            check(isAtHome(e.ip(), neighbor) && isAtHome(QHostAddress(QStringLiteral("::ffff:") + e.ip().toString()), neighbor), QStringLiteral("%1: a device in the same network is at home").arg(i.name()),
                  neighbor.toString());
            check(!isAtHome(e.ip(), outside), QStringLiteral("... and one behind a router is not"), outside.toString());
        }
    check(cards > 0, QStringLiteral("this device has a network card or Wi-Fi"));
    const QHostAddress self(QHostAddress::LocalHost), strange(QStringLiteral("10.250.3.4"));
    check(isAtHome(self, self), QStringLiteral("a server on this very device is"));
    check(!isAtHome(self, strange) && !isAtHome(strange, strange) && !isAtHome(QHostAddress(), strange) && !isAtHome(strange, QHostAddress()), QStringLiteral("an address that no interface here has is not"));
}

// ================================================================ the locks as a file, and the key file

#ifdef QB_NAS_SERVER
static void testLockBox(const QString &tmp)
{
    std::printf("== the locks as a file\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    namespace sl = qb::collab::serverlocks;
    QString err;
    const QString path = tmp + QStringLiteral("/locks.json");
    LockBox::Secrets secrets;
    secrets.deviceKey = "the device key of the server";
    secrets.passphrase = "the passphrase of the server's key";
    secrets.fingerprint = QStringLiteral("0123456789ABCDEF");
    const QByteArray keyFile = LockBox::newKeyFile(), fileSecret = LockBox::secretOfKeyFile(keyFile);
    check(!fileSecret.isEmpty() && LockBox::newKeyFile() != keyFile, QStringLiteral("a key file is made, another one each time"), QString::fromUtf8(keyFile));
    check(LockBox::secretOfKeyFile("\xef\xbb\xbf" + QByteArray(keyFile).replace("\n", "\r\n")) == fileSecret, QStringLiteral("... and is read after an editor saved it in the Windows way"));
    QByteArray other = keyFile.trimmed();
    other.back() = other.back() == 'a' ? 'b' : 'a';
    check(LockBox::secretOfKeyFile(other).isEmpty() && LockBox::secretOfKeyFile("Hello").isEmpty() && LockBox::secretOfKeyFile("").isEmpty(), QStringLiteral("a damaged one, or another text, is no key file"));

    LockBox box(path);
    check(box.load() == LockBox::State::Missing, QStringLiteral("no file: no locks"));
    QHash<QString, QByteArray> shares;
    check(!box.make(choiceOf(false, {}), secrets, &shares, &err) && !QFileInfo::exists(path), QStringLiteral("without a lock nothing is made"));
    check(box.make(choiceOf(true, fileSecret), secrets, &shares, &err) && shares.size() == 2, QStringLiteral("two locks are made"), err);
    const QByteArray raw = readAll(path);
    check(!raw.contains(secrets.passphrase) && !raw.contains(secrets.passphrase.toBase64()) && !raw.contains(secrets.deviceKey.toBase64()) && !raw.contains(fileSecret)
              && !raw.contains(shares.value(QStringLiteral("devices")).toBase64()) && !raw.contains(shares.value(QStringLiteral("file")).toBase64()),
          QStringLiteral("neither the secrets nor a share are in the file"));
    check(!(QFile::permissions(path) & (QFileDevice::ReadGroup | QFileDevice::ReadOther)), QStringLiteral("... which only its owner reads"));
    LockBox again(path);
    check(again.load() == LockBox::State::Ok && again.has(LockBox::kDevices) && again.has(LockBox::kFile) && again.place() == choiceOf(true, fileSecret).place && again.addition() == QLatin1String("(encrypted)"),
          QStringLiteral("it is read again as it was written"));
    // a device opens its message, the key file its lock
    const QByteArray share = sl::fromText(sl::Purpose::Share, opened(again.messageForDevices()), again.id(), QStringLiteral("server-1"));
    check(!share.isEmpty() && again.fits(LockBox::kDevices, share) && !again.fits(LockBox::kDevices, "something else"), QStringLiteral("a device of the writer finds the share of its lock in the message"));
    check(sl::fromText(sl::Purpose::Share, opened(again.messageForDevices()), again.id(), QStringLiteral("server-2")).isEmpty()
              && sl::fromText(sl::Purpose::Share, opened(again.messageForEmergency()), again.id(), QStringLiteral("server-1")).isEmpty(),
          QStringLiteral("... and not for another server, nor out of the message for the emergency"));
    const QByteArray fileShare = again.shareOfFile(fileSecret);
    check(!fileShare.isEmpty() && again.shareOfFile(LockBox::secretOfKeyFile(LockBox::newKeyFile())).isEmpty(), QStringLiteral("the key file opens its lock, another key file does not"));
    const QHash<QString, QByteArray> both{{QStringLiteral("devices"), share}, {QStringLiteral("file"), fileShare}};
    const auto open = again.open(both);
    check(open && open->passphrase == secrets.passphrase && open->deviceKey == secrets.deviceKey && open->fingerprint == secrets.fingerprint, QStringLiteral("both locks open: the secrets are there"));
    check(!again.open({{QStringLiteral("devices"), share}}) && !again.open({{QStringLiteral("file"), fileShare}}) && !again.open({})
              && !again.open({{QStringLiteral("devices"), fileShare}, {QStringLiteral("file"), share}}),
          QStringLiteral("one lock alone gives nothing: both have to be open"));
    const auto emergency = again.openWithKey(sl::fromText(sl::Purpose::Emergency, opened(again.messageForEmergency()), again.id(), QStringLiteral("server-1")));
    check(emergency && emergency->passphrase == secrets.passphrase && !again.openWithKey(QByteArray(32, 'x')), QStringLiteral("the writer's key opens in an emergency"));

    // (0.112.1) two devices, each with keys of its own
    {
        crypto::KeyRing tablet;
        const QString w2 = tablet.createKey(QStringLiteral("Tablet Writer"), "the tablet's passphrase"), r2 = tablet.createKey(QStringLiteral("Tablet Recovery"), "the tablet's recovery words");
        LockBox::Choice c = choiceOf(true, {});
        c.allowed.append({QStringLiteral("tablet-1"), QStringLiteral("Tablet"), {w2, tablet.exportPublicKey(w2), QStringLiteral("Tablet Writer")}, {r2, tablet.exportPublicKey(r2), QStringLiteral("Tablet Recovery")}});
        const QString at = tmp + QStringLiteral("/two.json");
        LockBox two(at);
        check(two.make(c, secrets, &shares, &err) && two.load() == LockBox::State::Ok && two.namesDevices() && two.allows(QStringLiteral("tablet-1")) && !two.allows(QStringLiteral("phone-1")) && !two.allows(QString())
                  && two.writers() == QStringList({keys().writer, w2}),
              QStringLiteral("two devices are allowed, each with its own key"), err);
        const auto withTablet = [&](const QString &key, const char *pass, const QByteArray &message) {
            crypto::Error e = crypto::Error::None;
            tablet.unlock(key, pass);
            const QByteArray t = tablet.decrypt(message, &e, 65536);
            tablet.lock(key);
            return t;
        };
        const auto shareOf = [&](const QByteArray &text) { return sl::fromText(sl::Purpose::Share, text, two.id(), QStringLiteral("server-1")); };
        const QByteArray one = shareOf(opened(two.messageForDevices())), another = shareOf(withTablet(w2, "the tablet's passphrase", two.messageForDevices()));
        check(!one.isEmpty() && one == another && two.open({{QStringLiteral("devices"), another}}), QStringLiteral("either of them opens the lock"));
        check(withTablet(r2, "the tablet's recovery words", two.messageForDevices()).isEmpty(), QStringLiteral("... its recovery key does not"));
        const auto inNeed = [&](const QByteArray &text) { return bool(two.openWithKey(sl::fromText(sl::Purpose::Emergency, text, two.id(), QStringLiteral("server-1")))); };
        check(inNeed(opened(two.messageForEmergency())) && inNeed(withTablet(w2, "the tablet's passphrase", two.messageForEmergency())) && inNeed(withTablet(r2, "the tablet's recovery words", two.messageForEmergency())),
              QStringLiteral("in an emergency each of these keys opens"));
        // somebody who gets at the file adds a key of their own, or puts it in the place of another one
        crypto::KeyRing stranger;
        const QString w3 = stranger.createKey(QStringLiteral("Stranger"), "strange");
        const QJsonObject before = QJsonDocument::fromJson(readAll(at)).object();
        const auto withList = [&](const QJsonArray &l) {
            QJsonObject o = before;
            o.insert(QStringLiteral("allowed"), l);
            QFile f(at);
            f.open(QIODevice::WriteOnly);
            f.write(QJsonDocument(o).toJson());
            f.close();
            LockBox b(at);
            const bool opens = b.load() == LockBox::State::Ok && b.open({{QStringLiteral("devices"), one}});
            return qMakePair(opens, b.isListChanged());
        };
        const QJsonArray list = before.value(QStringLiteral("allowed")).toArray();
        const QJsonObject key{{QStringLiteral("fingerprint"), w3}, {QStringLiteral("publicKey"), QString::fromLatin1(stranger.exportPublicKey(w3))}, {QStringLiteral("name"), QStringLiteral("Tablet Writer")}};
        QJsonObject theirs = list.at(1).toObject();
        theirs.insert(QStringLiteral("writer"), key);
        QJsonArray more = list, put = list;
        more.append(theirs);
        put.replace(1, theirs);
        check(withList(more) == qMakePair(false, true) && withList(put) == qMakePair(false, true) && withList(QJsonArray()) == qMakePair(false, true), QStringLiteral("a list that somebody has changed in the file opens nothing"));
        check(withList(list) == qMakePair(true, false), QStringLiteral("(the list as it was does)"));
    }

    // changing them: the same secrets, and what opened the old locks opens nothing any more
    const QByteArray old = readAll(path);
    check(again.make(choiceOf(true, {}), secrets, &shares, &err) && shares.size() == 1 && !again.has(LockBox::kFile), QStringLiteral("the locks are changed to one"), err);
    check(!again.open(both) && again.open(shares) && again.open(shares)->passphrase == secrets.passphrase, QStringLiteral("... that one opens now, and the share of the old locks does not"));
    // damaged, and tampered with
    QJsonObject o = QJsonDocument::fromJson(old).object();
    const auto put = [&](const QByteArray &b) {
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(b);
    };
    put(old.left(old.size() / 2));
    check(LockBox(path).load() == LockBox::State::Damaged, QStringLiteral("half a file is a damaged one"));
    QJsonObject locks = o.value(QStringLiteral("locks")).toObject();
    locks.remove(QStringLiteral("file"));
    o.insert(QStringLiteral("locks"), locks);
    put(QJsonDocument(o).toJson());
    LockBox less(path);
    check(less.load() != LockBox::State::Ok || !less.open({{QStringLiteral("devices"), share}}), QStringLiteral("a lock that was taken out of the file is not opened by that"));
}

static void testKeyPlace(const QString &tmp)
{
    std::printf("== the key file on another device: addresses\n");
    using P = KeyPlace::Parts;
    const auto parts = [](const char *a) { return KeyPlace::parse(QString::fromUtf8(a)); };
    for (const char *a : {"\\\\192.168.1.1\\usb\\keys\\quillbinder-key.txt", "//192.168.1.1/usb/keys/quillbinder-key.txt", "smb://192.168.1.1/usb/keys/quillbinder-key.txt", "  SMB://192.168.1.1/usb/keys//quillbinder-key.txt "}) {
        const P p = parts(a);
        check(p.kind == P::Smb && p.host == QLatin1String("192.168.1.1") && p.share == QLatin1String("usb") && p.path == QLatin1String("keys/quillbinder-key.txt")
                  && p.address == QLatin1String("smb://192.168.1.1/usb/keys/quillbinder-key.txt") && KeyPlace::check(p) == KeyPlace::Result::Read,
              QString::fromUtf8(a).trimmed(), p.address);
    }
    check(parts("smb://fritz.box/FRITZ.NAS/My%20Stick/key.txt").path == QLatin1String("My Stick/key.txt"), QStringLiteral("a folder with a space"));
    QStringList bad;
    for (const char *a : {"", "key.txt", "/data/key.txt", "file:///data/key.txt", "https://192.168.1.1/key.txt", "ftp://192.168.1.1/key.txt", "//192.168.1.1/usb", "//192.168.1.1/usb/../key.txt", "//-host/usb/key.txt",
                          "//192.168.1.1/-share/key.txt", "//192.168.1.1/usb/a\"; del *;\"", "//192.168.1.1/usb/a\nb", "http://user:word@192.168.1.1/key.txt", "http://192.168.1.1", "test:relative"})
        if (parts(a).kind != P::None)
            bad << QString::fromUtf8(a);
    check(bad.isEmpty(), QStringLiteral("what is no address of a file, or could be taken for something else, is refused"), bad.join(QLatin1Char('\n')));
    bad.clear();
    for (const char *a : {"http://93.184.216.34/key.txt", "http://example.com/key.txt", "//8.8.8.8/usb/key.txt", "//nas.example.com/usb/key.txt"})
        if (KeyPlace::check(parts(a)) != KeyPlace::Result::NotAtHome)
            bad << QString::fromUtf8(a);
    check(bad.isEmpty(), QStringLiteral("addresses outside of the home network are refused"), bad.join(QLatin1Char('\n')));

    KeyPlace place;
    QByteArray content;
    KeyPlace::Result result = KeyPlace::Result::Failed;
    int ends = 0;
    QObject::connect(&place, &KeyPlace::done, &place, [&](KeyPlace::Result r, const QByteArray &c) {
        ++ends;
        result = r;
        content = c;
    });
    const auto read = [&](const QString &address, const QString &user = QString(), const QString &password = QString()) {
        ends = 0;
        content.clear();
        place.read({address, user, password});
        const bool later = ends == 0;
        waitFor([&] { return ends > 0; }, 40000);
        pause(30);
        return later && ends == 1 && !place.isReading() ? result : KeyPlace::Result::Failed;
    };
    const QByteArray key = LockBox::newKeyFile();

    std::printf("== ... from a web address\n");
    QTcpServer web;
    web.listen(QHostAddress::LocalHost, 0);
    QByteArray answer, asked;
    QObject::connect(&web, &QTcpServer::newConnection, &web, [&] {
        QTcpSocket *s = web.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
            asked = s->readAll();
            s->write(answer);
            s->disconnectFromHost();
        });
    });
    const QString at = QStringLiteral("http://127.0.0.1:%1/key.txt").arg(web.serverPort());
    const auto http = [](const QByteArray &status, const QByteArray &body, const QByteArray &more = QByteArray()) {
        return "HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n" + more + "\r\n" + body;
    };
    answer = http("200 OK", key);
    check(read(at) == KeyPlace::Result::Read && content == key && !asked.contains("Authorization"), QStringLiteral("it is read"));
    check(read(at, QStringLiteral("reader"), QStringLiteral("pass")) == KeyPlace::Result::Read && asked.contains("Authorization: Basic " + QByteArray("reader:pass").toBase64()), QStringLiteral("... with a name and a password"), QString::fromUtf8(asked));
    answer = http("404 Not Found", "no");
    check(read(at) == KeyPlace::Result::NoFile, QStringLiteral("not there"));
    answer = http("401 Unauthorized", "no", "WWW-Authenticate: Basic realm=\"x\"\r\n");
    check(read(at) == KeyPlace::Result::NotLetIn, QStringLiteral("not let in"));
    answer = http("302 Found", "", "Location: http://example.com/key.txt\r\n");
    check(read(at) == KeyPlace::Result::NoFile, QStringLiteral("led somewhere else: not followed"));
    answer = http("200 OK", QByteArray(100000, 'x'));
    check(read(at) == KeyPlace::Result::NoFile && content.isEmpty(), QStringLiteral("far too large: given up"));
    web.close();
    check(read(at) == KeyPlace::Result::NotReached, QStringLiteral("nobody there"));
    check(read(QStringLiteral("nonsense")) == KeyPlace::Result::NoAddress && read(QStringLiteral("//8.8.8.8/a/b")) == KeyPlace::Result::NotAtHome, QStringLiteral("a wrong address"));

    std::printf("== ... from a shared folder\n");
    if (QStandardPaths::findExecutable(QStringLiteral("smbclient")).isEmpty()) {
        check(read(QStringLiteral("//127.0.0.1/usb/key.txt")) == KeyPlace::Result::Failed, QStringLiteral("(smbclient is not installed here: that says so)"));
        return;
    }
    const quint16 port = freePort();
    qputenv("QB_TEST_NAS_SMB_PORT", QByteArray::number(port));
    check(read(QStringLiteral("//127.0.0.1/usb/key.txt")) == KeyPlace::Result::NotReached, QStringLiteral("nobody there"));
    if (QStandardPaths::findExecutable(QStringLiteral("smbd"), {QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin")}).isEmpty() || ::geteuid() != 0) {
        check(true, QStringLiteral("(no Samba server here, or not root: the checks with a real one are skipped)"));
        return;
    }
    const QString smb = tmp + QStringLiteral("/smb");
    for (const char *d : {"share/sub folder", "closed", "state", "private"})
        QDir().mkpath(smb + QLatin1Char('/') + QLatin1String(d));
    for (const QString &d : {tmp, smb, smb + QStringLiteral("/share"), smb + QStringLiteral("/share/sub folder")})
        QFile::setPermissions(d, QFile::permissions(d) | QFileDevice::ReadOther | QFileDevice::ExeOther | QFileDevice::ReadGroup | QFileDevice::ExeGroup);
    const auto write = [](const QString &path, const QByteArray &b) {
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(b);
        f.close();
        QFile::setPermissions(path, f.permissions() | QFileDevice::ReadOther);
    };
    write(smb + QStringLiteral("/share/key.txt"), key);
    write(smb + QStringLiteral("/share/sub folder/schlüssel.txt"), key);
    write(smb + QStringLiteral("/share/large.bin"), QByteArray(300000, 'x'));
    write(smb + QStringLiteral("/closed/key.txt"), key);
    write(smb + QStringLiteral("/smb.conf"), QStringLiteral("[global]\nworkgroup = TEST\nserver role = standalone server\nmap to guest = Never\npassdb backend = tdbsam:%1/private/passdb.tdb\n"
                                                           "state directory = %1/state\ncache directory = %1/state\nlock directory = %1/state\npid directory = %1/state\nprivate dir = %1/private\n"
                                                           "ncalrpc dir = %1/state/ncalrpc\nsmb ports = %2\ninterfaces = lo\nbind interfaces only = yes\nlog file = %1/log.%m\ndisable netbios = yes\n"
                                                           "load printers = no\nprinting = bsd\n[usb]\npath = %1/share\nread only = yes\n[closed]\npath = %1/closed\nvalid users = nobody\n").arg(smb).arg(port).toUtf8());
    QProcess user;
    user.start(QStringLiteral("smbpasswd"), {QStringLiteral("-c"), smb + QStringLiteral("/smb.conf"), QStringLiteral("-a"), QStringLiteral("-s"), QStringLiteral("root")});
    user.waitForStarted();
    user.write("a word; \"with\" $igns\na word; \"with\" $igns\n");
    user.closeWriteChannel();
    user.waitForFinished();
    QProcess smbd;
    smbd.setProcessChannelMode(QProcess::MergedChannels);
    smbd.setChildProcessModifier([] { ::setsid(); }); // (at its end it stops its whole process group: that must not be this suite's)
    smbd.start(QStringLiteral("/usr/sbin/smbd"), {QStringLiteral("--foreground"), QStringLiteral("--no-process-group"), QStringLiteral("--debug-stdout"), QStringLiteral("--configfile=") + smb + QStringLiteral("/smb.conf")});
    const bool up = waitFor([&] {
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, port);
        return s.waitForConnected(200);
    }, 15000);
    const QString name = QStringLiteral("root"), word = QStringLiteral("a word; \"with\" $igns"), share = QStringLiteral("//127.0.0.1/usb/");
    check(up && read(share + QStringLiteral("key.txt"), name, word) == KeyPlace::Result::Read && content == key, QStringLiteral("a real one: the file is read with a name and a password"),
          QString::fromUtf8(user.readAll() + smbd.readAll()) + QString::fromUtf8(content) + QString::number(int(result)));
    check(read(QStringLiteral("smb://127.0.0.1/usb/sub%20folder/schl%C3%BCssel.txt"), name, word) == KeyPlace::Result::Read && content == key, QStringLiteral("... in a folder with a space, under a name with an umlaut"), QString::number(int(result)));
    check(read(share + QStringLiteral("key.txt"), name, QStringLiteral("wrong")) == KeyPlace::Result::NotLetIn, QStringLiteral("a wrong password"), QString::number(int(result)));
    check(read(share + QStringLiteral("key.txt")) == KeyPlace::Result::NotLetIn, QStringLiteral("none, where one is needed"), QString::number(int(result)));
    check(read(share + QStringLiteral("other.txt"), name, word) == KeyPlace::Result::NoFile && read(share + QStringLiteral("none/key.txt"), name, word) == KeyPlace::Result::NoFile
              && read(QStringLiteral("//127.0.0.1/none/key.txt"), name, word) == KeyPlace::Result::NoFile,
          QStringLiteral("no such file, folder, or share"), QString::number(int(result)));
    check(read(share + QStringLiteral("sub folder"), name, word) == KeyPlace::Result::NoFile && read(share + QStringLiteral("large.bin"), name, word) == KeyPlace::Result::NoFile, QStringLiteral("a folder, and a far too large file"), QString::number(int(result)));
    check(read(QStringLiteral("//127.0.0.1/closed/key.txt"), name, word) == KeyPlace::Result::NotLetIn, QStringLiteral("a share for somebody else"), QString::number(int(result)));
    smbd.terminate();
    if (!smbd.waitForFinished(5000))
        smbd.kill();
    smbd.waitForFinished(5000);
    qunsetenv("QB_TEST_NAS_SMB_PORT");
}

// ================================================================ the real server

// The real server and a device; each part begins with locks that are set up and a project that was put there:
//   "vault" the server starts again, "gone" the key file goes while it runs, "emergency" the Emergency Opening and other locks,
//   "back" the project leaves the server
static void testVault(const QString &tmp, const QByteArray &part)
{
    std::printf("== a server's locks are set up\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Night Ferry"));
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("an encrypted project"), [&] { return err; });
    // (as the program does it: the file does not tell the title, the folder does)
    check(QFile::rename(QDir(m.folder).entryInfoList({QStringLiteral("*.qbx")}).value(0).absoluteFilePath(), m.folder + QStringLiteral("/project.qbx")), QStringLiteral("(its file is called \"project.qbx\")"));
    Server s(tmp + QStringLiteral("/nas"));
    const quint16 vaultPort = freePort();
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("page password")}, {QStringLiteral("QB_TEST_NAS_VAULT_PORT"), QString::number(vaultPort)},
             {QStringLiteral("QB_TEST_NAS_LOOK_MS"), QStringLiteral("300")}, {QStringLiteral("QB_TEST_NAS_GONE_MS"), QStringLiteral("2500")}};
    if (part == "back") // (what opens with the locks cannot start at the first try: a full disk, for example)
        s.env.append({QStringLiteral("QB_TEST_NAS_VAULT_FAILS"), QStringLiteral("1")});
    check(s.start(), QStringLiteral("the server runs"), s.log);
    Browser b{s.page};
    Dev desk(tmp, QStringLiteral("Desk"));
    Changes changes;
    changes.of(desk.svc.get());
    check(b.login(QStringLiteral("page password")) && letIn(b, s, desk, &err), QStringLiteral("a device is let in"), [&] { return err; });
    const QString server = desk.serverId();
    check(PutOnServer::refusal(*desk.svc, m.folder, server) == PutOnServer::Refusal::NoLocks, QStringLiteral("without locks the server takes no encrypted project, and the program says what to do"));
    check(b.live().contains(QLatin1String("href=\"/locks\"")) && pageSays(b).isEmpty(), QStringLiteral("the page leads to the locks"), [&] { return b.live(); });
    LocksForm f{b};
    check(b.get("/locks").status == 200 && waitFor([&] { return f.knows(ownKey()); }), QStringLiteral("the device tells the public part of its own key by itself"), [&] { return f.live(); });
    check((s.readLog(), !s.log.contains(QLatin1String("server's memory"))), QStringLiteral("without locks the server's memory is left alone"), s.log);
    // the key file
    const WebAnswer made = f.post("/locks/keyfile");
    const QString router = tmp + QStringLiteral("/router");
    QDir().mkpath(router);
    const QString keyFile = router + QStringLiteral("/quillbinder-key.txt"), address = QStringLiteral("test:") + keyFile;
    check(made.status == 200 && !LockBox::secretOfKeyFile(made.body).isEmpty() && made.header("Content-Disposition").contains("quillbinder-key.txt") && made.header("Cache-Control").contains("no-store"),
          QStringLiteral("a key file is downloaded"), QString::fromUtf8(made.head + "\n" + made.body));
    const auto putKey = [&](const QByteArray &content) {
        QFile k(keyFile);
        k.open(QIODevice::WriteOnly);
        k.write(content);
    };
    check(f.set(true, address) && waitFor([&] { return f.live().contains(QLatin1String("the key file is not there")); }), QStringLiteral("it is not there yet: the page says so"), [&] { return f.live(); });
    putKey("something else");
    check(f.set(true, address) && waitFor([&] { return f.live().contains(QLatin1String("not a key file of Quillbinder")); }), QStringLiteral("another file is not taken"), [&] { return f.live(); });
    check(f.set(false, QString()) && f.live().contains(QLatin1String("at least one lock")), QStringLiteral("no lock at all is not taken"));
    check(!QFileInfo::exists(s.data + QStringLiteral("/encrypted/locks.json")), QStringLiteral("nothing was set up by that"));
    putKey(made.body);
    // The keys are not to reach a drive by the swap space. Whether the server may lock its memory is the container's matter (check-image.sh looks at
    // that); here it counts that it asks before the first part of a secret arrives, and only when there are locks.
    const auto memoryBefore = [&](const char *line) {
        s.readLog();
        const qsizetype asked = s.log.indexOf(QRegularExpression(QStringLiteral("server's memory (with the keys is never written to a drive|to a drive \\(swap\\))"))), then = s.log.indexOf(QLatin1String(line));
        return asked >= 0 && asked < then;
    };
    if (part == "back") {
        check(f.set(true, address) && waitFor([&] { return s.readLog(), pageSays(b) == QLatin1String("open"); }) && s.log.contains(QLatin1String("The locks could not be set up: a test's switch")),
              QStringLiteral("both locks are set up, and what could not start at once is started a little later"), [&] { return b.live() + s.log; });
        check(!f.live().contains(QLatin1String("id=\"done\"")), QStringLiteral("(the page does not say that all went well)"), [&] { return f.live(); });
    } else {
        check(f.set(true, address) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("both locks are set up"), [&] { return f.live(); });
    }
    check(memoryBefore("The locks of the encrypted projects were set up"), QStringLiteral("the server keeps its memory off the drive before it makes the keys"), [&] { return s.log; });
    if (failures)
        return; // (nothing of what follows can work)
    check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("... and open"), [&] { return b.live(); });
    b.get("/");
    check(!f.live().contains(QLatin1String("id=\"done\"")) && b.get("/locks").text().contains(QLatin1String("Change the Locks")), QStringLiteral("back on the page of the locks they can be changed"), [&] { return f.live(); });
    check(waitFor([&] { return desk.svc->vaultOf(server).open && !desk.svc->vaultOf(server).peer.isEmpty(); }), QStringLiteral("the device learns of it by itself"));
    const QString vault = desk.svc->vaultOf(server).peer;
    check(PutOnServer::servers(*desk.svc->peers()).size() == 1 && vault != server, QStringLiteral("... and still lists one server"));

    std::printf("== an encrypted project goes to it\n");
    check(PutOnServer::refusal(*desk.svc, m.folder, server) == PutOnServer::Refusal::None && putOn(desk, m.folder, &err), QStringLiteral("\"Put on the Server\" works with it"), [&] { return err; });
    RegistryEntry e;
    desk.svc->registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid;
    const auto host = [&] {
        const Authority *a = desk.svc->authority(uuid);
        return a ? a->host() : QString();
    };
    check(host() == vault, QStringLiteral("the server hosts it, under its name for encrypted projects"));
    const QString safe = s.data + QStringLiteral("/encrypted");
    const auto copy = [&] {
        QDirIterator it(safe + QStringLiteral("/projects/") + uuid, {QStringLiteral("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    };
    check(!copy().isEmpty() && stateOf(copy()) == stateOf(m.folder) && recipientCounts(copy()) == QSet<int>{3}, QStringLiteral("it has the whole project, encrypted to three keys"));
    check(b.live().contains(QLatin1String("Night Ferry")) && b.live().contains(QLatin1String("Desk</h3><p class=\"good\">Connected")), QStringLiteral("the page lists it, and the device as connected"), [&] { return b.live(); });
    Win w;
    check(w.open(*desk.svc, m.folder) && w.write(m.ch1, QStringLiteral("The ferry left at midnight.")) && waitFor([&] { return stateOf(copy()) == stateOf(m.folder); }), QStringLiteral("what is written arrives there"), [&] { return w.error; });
    b.press("/project/backup", {{QStringLiteral("project"), uuid}});
    const auto zips = [&] {
        QStringList l;
        QDirIterator it(s.backups, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            l << it.next();
        return l;
    };
    check(waitFor([&] { return zips().size() == 1 && b.live().contains(QLatin1String("Last backup: 2")); }, 30000), QStringLiteral("a backup is made"), [&] { return zips().join(QLatin1Char('\n')) + b.live(); });
    const QList<QByteArray> secret{"ferry left at midnight", "lighthouse keeper", "second chapter"};
    check(filesWith(tmp + QStringLiteral("/nas"), secret).isEmpty(), QStringLiteral("no text of it lies anywhere on the NAS as it is"), filesWith(tmp + QStringLiteral("/nas"), secret).join(QLatin1Char('\n')));
    check(filesWith(s.data, {LockBox::secretOfKeyFile(made.body), LockBox::secretOfKeyFile(made.body).toBase64(), "BEGIN PRIVATE"}).size() <= 1, QStringLiteral("the key file's content is not there either"));

    if (part == "vault") {
        std::printf("== the server starts again\n");
        QFile::remove(keyFile);
        const qint64 took = s.stop();
        check(took >= 0 && took < 9000, QStringLiteral("it stops in time"), QString::number(took));
        check(waitFor([&] { return host() == desk.id->deviceId(); }), QStringLiteral("the device leads the project meanwhile"), [&] { return host() + s.log; });
        check(s.start(), QStringLiteral("it starts"), s.log);
        check(waitFor([&] { return memoryBefore("The locks of the encrypted projects are closed"); }), QStringLiteral("... and keeps its memory off the drive from the start on, with the locks still closed"), [&] { return s.log; });
        b.cookie.clear();
        check(b.login(QStringLiteral("page password")) && waitFor([&] { return b.live().contains(QLatin1String("Your own devices</h3><p class=\"good\">Open")); }, 20000), QStringLiteral("the device opens its lock by itself"), [&] { return b.live() + s.log; });
        pause(1500);
        check(pageSays(b) == QLatin1String("closed") && b.live().contains(QLatin1String("the key file is not there")), QStringLiteral("... but the key file is missing: both are needed, so the server stays closed"), [&] { return b.live(); });
        check(b.live().contains(QLatin1String("The encrypted projects are listed here when")) && !b.live().contains(QLatin1String("no project here yet")), QStringLiteral("the page does not say that there is no project"), [&] { return b.live(); });
        check(waitFor([&] { return desk.svc->vaultOf(server).heard && !desk.svc->vaultOf(server).open; }) && PutOnServer::refusal(*desk.svc, m.folder, server) != PutOnServer::Refusal::OnServer, QStringLiteral("the device knows that it is closed"));
        const QString before = stateOf(copy());
        check(w.write(m.ch1, QStringLiteral("The ferry came back in the morning.")), QStringLiteral("the writer goes on writing on the device"), [&] { return w.error; });
        pause(1500);
        check(stateOf(copy()) == before, QStringLiteral("the closed server does nothing with its copy"));
        putKey(made.body);
        check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("the key file is back: it opens by itself"), [&] { return b.live(); });
        check(waitFor([&] { return stateOf(copy()) == stateOf(m.folder) && stateOf(copy()) != before; }, 60000), QStringLiteral("... and catches up"));
        check(waitFor([&] { return host() == vault; }, 90000), QStringLiteral("... and leads the project again"));
    }

    if (part == "gone") {
        std::printf("== the key file goes while the server runs\n");
        QFile::remove(keyFile);
        pause(1000);
        check(pageSays(b) == QLatin1String("open") && b.live().contains(QLatin1String("When it is gone for ten minutes")), QStringLiteral("a short while nothing is closed, and the page says that it is missing"), [&] { return b.live(); });
        putKey(made.body);
        pause(3000);
        check(pageSays(b) == QLatin1String("open"), QStringLiteral("it was back in time"));
        QFile::remove(keyFile);
        check(waitFor([&] { return pageSays(b) == QLatin1String("closed"); }, 20000), QStringLiteral("gone for longer: the server closes"), [&] { return b.live(); });
        check(waitFor([&] { return host() == desk.id->deviceId(); }, 5000), QStringLiteral("it handed the project over before"), [&] { return host(); });
        desk.svc->stop();
        putKey(made.body);
        check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }), QStringLiteral("it opens again with the key file alone: the devices are asked only once after a start"), [&] { return b.live(); });
        s.stop();
        check(s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))), QStringLiteral("the server starts, and no device is there"), s.log);
        pause(2000);
        check(pageSays(b) == QLatin1String("closed") && b.live().contains(QLatin1String("waits for one of these devices: Desk.")), QStringLiteral("the key file alone does not open it after a start"), [&] { return b.live(); });

    }

    if (part == "emergency") {
        std::printf("== an Emergency Opening\n");
        desk.svc->stop();
        s.stop();
        QFile::remove(keyFile);
        check(s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))) && pageSays(b) == QLatin1String("closed"), QStringLiteral("the server starts without its key file"), [&] { return s.log; });
        qputenv("QB_TEST_AWAY", "1"); // (the device is not at home: it asks before it opens its lock)
        QStringList asked, over;
        QObject::connect(desk.svc.get(), &Service::vaultAsked, desk.svc.get(), [&](const QString &id, const QString &name, const QString &kind, const QString &needsKey) {
            asked << kind + QLatin1Char('|') + (id == server ? name : QStringLiteral("?")) + QLatin1Char('|') + needsKey;
        });
        QObject::connect(desk.svc.get(), &Service::vaultAskEnded, desk.svc.get(), [&](const QString &, const QString &kind) { over << kind; });
        check(desk.svc->start(&err) && waitFor([&] { return !asked.isEmpty(); }, 20000) && asked.value(0) == QLatin1String("open|NAS <1>|"), QStringLiteral("a device that is not at home asks the writer first"), [&] { return asked.join(QLatin1Char(' ')) + err; });
        check(waitFor([&] { return b.live().contains(QLatin1String("Desk: asks you, on its screen")); }), QStringLiteral("... and the page says so"), [&] { return b.live(); });
        desk.svc->answerVault(server, QStringLiteral("open"), false);
        check(waitFor([&] { return b.live().contains(QLatin1String("Desk: was told not to open the locks")); }) && pageSays(b) == QLatin1String("closed"), QStringLiteral("Don't Allow: the lock stays closed"), [&] { return b.live(); });
        asked.clear();
        check(b.press("/locks/emergency").status == 303 && waitFor([&] { return asked.contains(QLatin1String("emergency|NAS <1>|")); }), QStringLiteral("the Emergency Opening asks the writer on the device"), [&] { return asked.join(QLatin1Char(' ')) + b.live(); });
        check(b.live().contains(QLatin1String("id=\"emergency\"")) && pageSays(b) == QLatin1String("closed"), QStringLiteral("... and nothing opens before the answer"), [&] { return b.live(); });
        desk.svc->answerVault(server, QStringLiteral("emergency"), true);
        check(waitFor([&] { return b.live().contains(QLatin1String("Open, by an Emergency Opening")); }), QStringLiteral("Allow: the server opens without its locks"), [&] { return b.live() + s.log; });
        check(waitFor([&] { return stateOf(copy()) == stateOf(m.folder); }, 60000), QStringLiteral("the project is brought up to date"));
        qunsetenv("QB_TEST_AWAY");

        std::printf("== other locks\n");
        check(b.get("/locks").text().contains(QLatin1String("Change the Locks")) && f.set(true, QString()) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("the lost key file is taken out of the locks"), [&] { return f.live(); });
        check(waitFor([&] { return pageSays(b) == QLatin1String("open") && b.live().contains(QLatin1String("Locks: your own devices")); }), QStringLiteral("... which are open at once"), [&] { return b.live(); });
        check(s.stop() >= 0 && s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))) && waitFor([&] { return pageSays(b) == QLatin1String("open"); }, 30000), QStringLiteral("after the next start the device alone opens it"), [&] { return b.live(); });
        check(desk.svc->vaultOf(server).peer == vault, QStringLiteral("its name for encrypted projects is the same: nothing has to be paired or encrypted again"));

    }

    if (part == "back") {
        std::printf("== back from the server\n");
        check(w.write(m.ch2, QStringLiteral("A second chapter about the sea.")) && waitFor([&] { return textIn(m.folder, m.ch2).contains("about the sea") && stateOf(copy()) == stateOf(m.folder); }), QStringLiteral("(it was written again)"));
        w.project.reset(), w.client.reset();
        s.stop();
        check(waitFor([&] { return host() == desk.id->deviceId() && desk.svc->isHosting(uuid); }, 20000), QStringLiteral("(the server is off, the device leads)"));
        desk.svc->setAccess(uuid, vault, Role::None);
        check(waitFor([&] { return desk.svc->sealing(uuid).complete; }, 30000) && recipientCounts(m.folder) == QSet<int>{2}, QStringLiteral("without its access the project is encrypted for the writer's keys alone"));
        auto p = Project::open(m.folder, &err);
        check(p && p->docs()->text(m.ch1)->toPlainText() == QLatin1String("The ferry left at midnight.") && p->docs()->text(m.ch2)->toPlainText() == QLatin1String("A second chapter about the sea."),
              QStringLiteral("all that was written is there"),
              [&] { return err + (p ? p->docs()->text(m.ch1)->toPlainText() + QLatin1Char('|') + p->docs()->text(m.ch2)->toPlainText() : QString()); });
    }
}

// ================================================================ one device is off, the other one is on the road

// The first device put the project on the server and is switched off; the second one alone opens the locks after a start of the server, at home
// and from elsewhere, and goes on writing.
static void testRoad(const QString &tmp)
{
    std::printf("== the tablet and the server alone\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Night Ferry"));
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("an encrypted project"), [&] { return err; });
    Server s(tmp + QStringLiteral("/nas"));
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("page password")}, {QStringLiteral("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
             {QStringLiteral("QB_TEST_NAS_LOOK_MS"), QStringLiteral("300")}, {QStringLiteral("QB_TEST_NAS_GONE_MS"), QStringLiteral("2500")}};
    check(s.start(), QStringLiteral("the server runs"), s.log);
    Browser b{s.page};
    Dev desk(tmp, QStringLiteral("Desk")), tablet(tmp, QStringLiteral("Tablet"));
    check(b.login(QStringLiteral("page password")) && letIn(b, s, desk, &err) && letIn(b, s, tablet, &err), QStringLiteral("two devices are let in"), [&] { return err; });
    const QString server = desk.serverId();
    LocksForm f{b};
    check(b.get("/locks").status == 200 && waitFor([&] { return f.knows(ownKey()); }) && f.set(true, QString()) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("the lock is \"your own devices\""), [&] { return f.live(); });
    check(waitFor([&] { return desk.svc->vaultOf(server).open && tablet.svc->vaultOf(server).open; }) && putOn(desk, m.folder, &err), QStringLiteral("the project goes to the server"), [&] { return err; });
    RegistryEntry e;
    desk.svc->registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid;
    QString copy;
    tablet.svc->fetchRemoteProjects();
    check(waitFor([&] {
        for (const Service::RemoteProject &r : tablet.svc->remoteProjects())
            if (r.uuid == uuid && copy.isEmpty())
                copy = tablet.svc->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &err);
        return !copy.isEmpty() && stateOf(copy) == stateOf(m.folder);
    }, 30000), QStringLiteral("the tablet has it, too"), [&] { return err; });
    const auto onServer = [&] {
        QDirIterator it(s.data + QStringLiteral("/encrypted/projects/") + uuid, {QStringLiteral("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    };
    // (the server's copy is no project of this process: its files are read with the writer's key)
    const auto textThere = [&](const QString &doc) { return opened(readAll(onServer() + QStringLiteral("/content/") + doc + QStringLiteral("/text.md"))); };
    desk.svc->stop(); // (the PC is switched off, and stays off)
    for (const bool away : {false, true}) {
        s.stop();
        away ? qputenv("QB_TEST_AWAY", "1") : qunsetenv("QB_TEST_AWAY");
        QStringList asked;
        const auto c = QObject::connect(tablet.svc.get(), &Service::vaultAsked, tablet.svc.get(), [&](const QString &, const QString &, const QString &kind, const QString &) {
            asked << kind;
            tablet.svc->answerVault(server, kind, true);
        });
        check(s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))), QStringLiteral("the server starts again"), [&] { return s.log; });
        check(waitFor([&] { return pageSays(b) == QLatin1String("open"); }, 60000), away ? QStringLiteral("from elsewhere the tablet opens it after a tap on Allow") : QStringLiteral("at home the tablet opens it by itself, with the PC off"), [&] { return b.live() + s.log; });
        check(asked == (away ? QStringList{QStringLiteral("open")} : QStringList()), away ? QStringLiteral("... it asked once") : QStringLiteral("... without a question"), [&] { return asked.join(QLatin1Char(' ')); });
        Win w;
        const QString text = away ? QStringLiteral("Written on the road.") : QStringLiteral("Written on the sofa.");
        check(w.open(*tablet.svc, copy) && w.write(m.ch1, text), QStringLiteral("... and the writer goes on there"), [&] { return w.error; });
        check(waitFor([&] { return textThere(m.ch1).contains(text.toUtf8()); }, 60000), QStringLiteral("... what is written there arrives on the server"),
              [&] { return onServer() + QLatin1Char('\n') + QString::fromUtf8(textThere(m.ch1)) + b.live() + s.log; });
        QObject::disconnect(c);
    }
    qunsetenv("QB_TEST_AWAY");
}

// ================================================================ every device with a key of its own (0.112.1)

// A server with an encrypted project that "Desk" (the keys of this process) put there, and "Tablet", a process with keys of its own
struct Home {
    Server s;
    Browser b;
    LocksForm f;
    Dev desk;
    Changes changes; // (0.115.0: the desk says yes to other locks)
    FarDev tablet;
    Made m;
    QString server, uuid, err;
    explicit Home(const QString &tmp) : s(tmp + QStringLiteral("/nas")), f{b}, desk(tmp, QStringLiteral("Desk")), tablet(tmp, QStringLiteral("Tablet"))
    {
        s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("page password")}, {QStringLiteral("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
                 {QStringLiteral("QB_TEST_NAS_LOOK_MS"), QStringLiteral("300")}, {QStringLiteral("QB_TEST_NAS_GONE_MS"), QStringLiteral("2500")}};
        b.port = s.page;
        changes.of(desk.svc.get());
        m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Night Ferry"));
        check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("(an encrypted project)"), [&] { return err; });
        check(start() && letIn(b, s, desk, &err) && tablet.letIn(b, s), QStringLiteral("two devices are let in"), [&] { return err + s.log; });
        check(tablet.writer.size() == 40 && tablet.writer != keys().writer, QStringLiteral("... each with a key of its own"));
        server = desk.serverId();
    }
    bool start() { return s.start() && (b.cookie.clear(), b.login(QStringLiteral("page password"))); }
    bool again() { return s.stop() >= 0 && start(); }
    QString copy() const
    {
        QDirIterator it(s.data + QStringLiteral("/encrypted/projects/") + uuid, {QStringLiteral("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
    // (the server's copy is no project of this process: its files are read with the writer's key)
    QByteArray textThere(const QString &doc) const { return opened(readAll(copy() + QStringLiteral("/content/") + doc + QStringLiteral("/text.md"))); }
    // what the PC and the server say of the project (for a check that failed)
    QString says()
    {
        const ClientSession *c = desk.svc->clientSession(uuid);
        const Authority *au = desk.svc->authority(uuid);
        RegistryEntry e;
        desk.svc->registry()->find(uuid, &e);
        QString at;
        for (const auto &[address, port] : desk.svc->addressesOf(desk.svc->vaultOf(server).peer))
            at += QStringLiteral(" %1:%2").arg(address).arg(port);
        s.readLog();
        return QStringLiteral("the PC: host %1, session %2 %3, problem \"%4\", the server at%5, last %6:%7\n")
                   .arg(au ? au->host() : QString()).arg(c ? int(c->state()) : -1).arg(c ? c->failure() : QString(), desk.svc->statusModel()->project(uuid).problemText, at, e.lastAddress).arg(e.lastPort)
               + b.live() + QLatin1Char('\n') + QString::fromUtf8(QJsonDocument(tablet.state(uuid)).toJson(QJsonDocument::Compact)) + QLatin1Char('\n') + s.log;
    }
    bool put()
    {
        const bool ok = waitFor([&] { return desk.svc->vaultOf(server).open; }) && putOn(desk, m.folder, &err);
        RegistryEntry e;
        desk.svc->registry()->findByFolder(m.folder, &e);
        uuid = e.uuid;
        return ok;
    }
    bool done() { return waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }); }
    bool sees(FarDev &d, int ms) // the device is offered the project
    {
        return waitFor([&] {
            d.run("fetch");
            pause(200);
            return d.state().value(QStringLiteral("remote")).toArray().contains(uuid);
        }, ms);
    }
};

static void testOwnKeys(const QString &tmp)
{
    std::printf("== each device opens the locks with its own key\n");
    Home h(tmp);
    FarDev phone(tmp, QStringLiteral("Phone"));
    check(phone.letIn(h.b, h.s), QStringLiteral("a third device is let in"));
    const QString desk = h.desk.id->deviceId();
    LocksForm &f = h.f;
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 3; }) && f.knows(ownKey()) && f.knows(h.tablet.key) && f.knows(phone.key), QStringLiteral("the page lists every device with its key"), [&] { return f.live(); });
    check(f.live().contains(QLatin1String("None of them has to stay on")), QStringLiteral("... and says that none of them has to stay on"));
    const auto ticked = [&] {
        QStringList l;
        for (const auto &[name, on] : f.boxes())
            if (on)
                l << name.mid(7);
        return l;
    };
    check(ticked().isEmpty(), QStringLiteral("no device is ticked before the writer does it"), [&] { return f.live(); });
    check(f.set(true, QString(), false, {}) && f.live().contains(QLatin1String("Tick at least one of your devices")) && !QFileInfo::exists(h.s.data + QStringLiteral("/encrypted/locks.json")), QStringLiteral("without a tick nothing is set up"), [&] { return f.live(); });
    check(f.set(true, QString(), false, {desk}) && h.done() && h.put(), QStringLiteral("the desk alone is ticked, and its project goes to the server"), [&] { return f.live() + h.err; });
    check(recipientCounts(h.copy()) == QSet<int>{3}, QStringLiteral("... encrypted to three keys, as before"));
    check(!h.sees(h.tablet, 4000), QStringLiteral("a device without a tick gets nothing of it"));
    check(waitFor([&] { return h.b.live().count(QLatin1String("It cannot open the locks")) + h.b.live().count(QLatin1String("It gets no encrypted projects")) == 2; }) && h.b.live().contains(QLatin1String("Allowed devices: Desk. None of them has to stay on.")), QStringLiteral("... and the page says so"), [&] { return h.b.live(); });

    std::printf("== the tablet is ticked, too\n");
    h.b.get("/");
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 3; }) && ticked() == QStringList{desk}, QStringLiteral("the page shows who is allowed now"), [&] { return f.live(); });
    check(f.set(true, QString(), false, {desk, h.tablet.id}) && h.done(), QStringLiteral("the locks are changed"), [&] { return f.live(); });
    check(waitFor([&] { return recipientCounts(h.copy()) == QSet<int>{4}; }, 30000), QStringLiteral("the server encrypts the project to the tablet's key as well, by itself"), [&] { return h.s.log; });
    const QString folder = h.sees(h.tablet, 30000) ? h.tablet.join(h.uuid) : QString();
    check(waitFor([&] { return h.tablet.text(folder, h.m.ch1) == QLatin1String("The lighthouse keeper counted the ships."); }, 30000), QStringLiteral("the tablet reads it with its own key"),
          [&] { return QString::fromUtf8(QJsonDocument(h.tablet.run("access", {{QStringLiteral("folder"), folder}})).toJson() + QJsonDocument(h.tablet.state(h.uuid)).toJson()) + h.s.log; });
    check(h.tablet.write(folder, h.m.ch1, QStringLiteral("Written on the tablet.")) && waitFor([&] { return textIn(h.m.folder, h.m.ch1).contains("Written on the tablet."); }, 20000), QStringLiteral("what is written there arrives on the desk"));
    h.tablet.run("close");
    {
        Win w;
        check(w.open(*h.desk.svc, h.m.folder) && w.write(h.m.ch2, QStringLiteral("Written at the desk.")) && waitFor([&] { return h.tablet.text(folder, h.m.ch2) == QLatin1String("Written at the desk."); }, 20000),
              QStringLiteral("... and the other way round"), [&] { return w.error; });
    }
    check(recipientCounts(h.copy()) == QSet<int>{4} && recipientCounts(h.m.folder) == QSet<int>{4}, QStringLiteral("everything is encrypted to all of them"));
    check(!h.sees(phone, 3000), QStringLiteral("the third device still gets nothing"));
    h.b.press("/project/backup", {{QStringLiteral("project"), h.uuid}});
    QString zip;
    check(waitFor([&] {
        QDirIterator it(h.s.backups, {QStringLiteral("*.gpg")}, QDir::Files, QDirIterator::Subdirectories);
        zip = it.hasNext() ? it.next() : QString();
        return !zip.isEmpty();
    }, 30000) && waitFor([&] { return h.b.live().contains(QLatin1String("Last backup: 2")); }) && crypto::messageKeyIds(zip).size() == 4, QStringLiteral("... also the server's backup"), [&] { return zip; });

    std::printf("== the PC is off, for good\n");
    h.desk.svc->stop();
    // (found by many starts in a row: the server began to host before it knew the list of the allowed devices, took their keys out of the project and put them
    // in again, and a tablet that connected in between could not open its copy. The server ends without a stop here, so that no device takes the project over)
    const auto written = [](const QString &root) {
        QMap<QString, QDateTime> m;
        QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext())
            if (const QString f = it.next(); f.startsWith(root + QStringLiteral("/content/")) || QFileInfo(f).path() == root)
                m.insert(f.mid(root.size()), QFileInfo(f).lastModified());
        return m;
    };
    pause(1500);
    const QMap<QString, QDateTime> there = written(h.copy()), here = written(folder);
    h.s.killIt();
    pause(300);
    check(h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open") && h.b.live().contains(QLatin1String("This server hosts it. Connected devices: 1")); }, 60000), QStringLiteral("the server is back after a power failure, and hosts the project"),
          [&] { return h.b.live() + h.s.log; });
    pause(3000);
    const auto changed = [](const QMap<QString, QDateTime> &then, const QMap<QString, QDateTime> &now) {
        QStringList l;
        for (auto it = now.begin(); it != now.end(); ++it)
            if (then.value(it.key()) != it.value())
                l << it.key();
        return l.join(QLatin1Char(' '));
    };
    check(there.contains(QLatin1Char('/') + crypto::markerName()) && changed(there, written(h.copy())).isEmpty(), QStringLiteral("... without encrypting anything anew, or changing who may read it"), [&] { return changed(there, written(h.copy())); });
    check(here.contains(QLatin1Char('/') + crypto::markerName()) && changed(here, written(folder)).isEmpty(), QStringLiteral("... nor does the tablet's copy change"), [&] { return changed(here, written(folder)); });
    check(h.again() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000) && h.tablet.state().value(QStringLiteral("asked")).toArray().isEmpty(), QStringLiteral("after a start of the server the tablet opens the locks with its own key"),
          [&] { return h.b.live() + h.s.log; });
    check(h.tablet.write(folder, h.m.ch1, QStringLiteral("Written on the sofa.")) && waitFor([&] { return h.textThere(h.m.ch1).contains("Written on the sofa."); }, 60000), QStringLiteral("... and works with the server"), [&] { return h.b.live(); });
    h.tablet.run("away", {{QStringLiteral("on"), true}});
    check(h.again() && waitFor([&] { return h.tablet.state().value(QStringLiteral("asked")).toArray().contains(QStringLiteral("open")); }, 60000) && pageSays(h.b) == QLatin1String("closed"), QStringLiteral("from elsewhere it asks first"), [&] { return h.b.live(); });
    check(waitFor([&] { return h.b.live().contains(QLatin1String("one of these devices: Desk, Tablet.")); }), QStringLiteral("... and the page names the devices that it waits for"), [&] { return h.b.live(); });
    h.tablet.run("answer", {{QStringLiteral("kind"), QStringLiteral("open")}, {QStringLiteral("allow"), true}});
    check(waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }), QStringLiteral("Allow: it is open"), [&] { return h.b.live(); });
    h.tablet.run("away", {{QStringLiteral("on"), false}});
    check(h.tablet.write(folder, h.m.ch1, QStringLiteral("Written on the road.")) && waitFor([&] { return h.textThere(h.m.ch1).contains("Written on the road."); }, 60000), QStringLiteral("... and the writer goes on"), [&] { return h.b.live(); });
    check(phone.state().value(QStringLiteral("asked")).toArray().isEmpty(), QStringLiteral("the third device was never asked"));
    // (the tablet may still host the project, which it got at the last stop of the server. The two never met, and this test has no search in the network, so
    // the PC reaches the project when the server has it back: a minute after its start, Authority::kHandbackMs. 60 s of waiting were too short for that)
    check(h.desk.svc->start(&h.err) && waitFor([&] { return textIn(h.m.folder, h.m.ch1).contains("Written on the road."); }, 150000), QStringLiteral("switched on again, the PC gets all of it"), [&] { return h.err + h.says(); });

    // (while the server is off, a device hosts the project, and the server gets it back after its start. The tick goes in between: the tablet waits for a minute
    // here, as before 0.116.0. The server may have got the project back a moment ago, and hands it over only to a device whose copy it knows to be complete)
    std::printf("== the tablet's tick is taken away, while the tablet hosts the project\n");
    h.tablet.run("handback", {{QStringLiteral("ms"), 60000}});
    check(waitFor([&] { return h.b.live().contains(QStringLiteral("<option value=\"%1\">").arg(h.tablet.id)); }, 90000), QStringLiteral("(the server hosts it, and the tablet's copy is complete)"), [&] { return h.b.live(); });
    h.desk.svc->stop();
    QElapsedTimer off;
    off.start();
    check(h.s.stop() >= 0 && waitFor([&] { return h.tablet.state(h.uuid).value(QStringLiteral("hosting")).toBool(); }, 90000), QStringLiteral("the server is off, and the tablet hosts the project"),
          [&] { return QString::fromUtf8(QJsonDocument(h.tablet.state(h.uuid)).toJson()) + h.s.log; });
    std::printf("      after %lld ms\n", static_cast<long long>(off.elapsed()));
    check(h.start() && waitFor([&] { return h.b.live().contains(QLatin1String("hosts it. The copy here is up to date")); }, 60000) && h.b.live().contains(QLatin1String("&quot;Tablet&quot; hosts it")),
          QStringLiteral("after the start of the server the tablet still hosts the project"), [&] { return h.b.live(); });
    check(!h.b.live().contains(QLatin1String("does not count for this project yet")), QStringLiteral("... and there is nothing to wait for"), [&] { return h.b.live(); });
    check(h.desk.svc->start(&h.err), QStringLiteral("(the PC is on)"), [&] { return h.err; });
    h.b.get("/");
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 3; }) && f.set(true, QString(), false, {desk}) && h.done(), QStringLiteral("the locks are changed"), [&] { return f.live(); });
    check(h.b.live().contains(QLatin1String("&quot;Tablet&quot; hosts it")) && h.b.live().contains(QLatin1String("does not count for this project yet")), QStringLiteral("the page says that the server has to get the project back first"), [&] { return h.b.live(); });
    check(waitFor([&] { return recipientCounts(h.copy()) == QSet<int>{3}; }, 120000) && waitFor([&] { return recipientCounts(h.m.folder) == QSet<int>{3}; }, 30000), QStringLiteral("nothing is encrypted to the tablet's key any more"),
          [&] { return h.says(); });
    {
        Win w;
        check(w.open(*h.desk.svc, h.m.folder) && w.write(h.m.ch2, QStringLiteral("Not for the tablet.")) && waitFor([&] { return h.textThere(h.m.ch2).contains("Not for the tablet."); }, 20000), QStringLiteral("(the PC goes on writing)"), [&] { return w.error; });
    }
    pause(2000);
    check(h.b.live().contains(QLatin1String("This server hosts it")) && !h.b.live().contains(QLatin1String("does not count for this project yet")), QStringLiteral("... the server hosts it, and the page says no more of it"), [&] { return h.b.live(); });
    h.tablet.run("handback", {{QStringLiteral("ms"), 0}});
    check(h.tablet.text(folder, h.m.ch1) == QLatin1String("Written on the road.") && !h.tablet.text(folder, h.m.ch2).contains(QLatin1String("Not for")), QStringLiteral("the copy on the tablet stays as it was, and gets nothing new"),
          [&] { return h.tablet.text(folder, h.m.ch1) + QLatin1Char('|') + h.tablet.text(folder, h.m.ch2); });
    h.desk.svc->stop();
    check(h.again() && !waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 6000), QStringLiteral("after a start of the server the tablet opens nothing any more"), [&] { return h.b.live(); });
    check(h.desk.svc->start(&h.err) && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000), QStringLiteral("... and the PC does"), [&] { return h.b.live(); });

    std::printf("== the tablet is ticked once more\n");
    h.b.get("/");
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 3 && f.knows(h.tablet.key); }) && f.set(true, QString(), false, {desk, h.tablet.id}) && h.done(), QStringLiteral("(the locks are changed)"), [&] { return f.live(); });
    check(waitFor([&] { return h.tablet.text(folder, h.m.ch2) == QLatin1String("Not for the tablet."); }, 90000), QStringLiteral("its copy gets everything that was written meanwhile"), [&] { return QString::fromUtf8(QJsonDocument(h.tablet.state(h.uuid)).toJson()) + h.s.log; });

    std::printf("== an Emergency Opening on a device that was not ticked, but has one of the keys\n");
    h.b.get("/");
    h.b.get("/locks");
    // (the keys of the third device come first in the locks: the laptop, which has those of the desk, is asked for them first)
    check(waitFor([&] { return f.boxes().size() == 3 && f.knows(phone.key); }), QStringLiteral("the server still knows where the third device is, after three starts"), [&] { return f.live() + h.s.log; });
    check(f.set(true, QString(), false, {desk, phone.id}) && h.done(), QStringLiteral("(the third device is ticked)"), [&] { return f.live(); });
    Dev laptop(tmp, QStringLiteral("Laptop"));
    check(letIn(h.b, h.s, laptop, &h.err), QStringLiteral("a laptop with the PC's keys is let in"), [&] { return h.err; });
    h.desk.svc->stop();
    phone.run("stop");
    QStringList asked;
    QObject::connect(laptop.svc.get(), &Service::vaultAsked, laptop.svc.get(), [&](const QString &, const QString &, const QString &kind, const QString &) { asked << kind; });
    check(h.again() && !waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 6000) && asked.isEmpty(), QStringLiteral("it has no tick, so it opens nothing by itself"), [&] { return h.b.live(); });
    h.b.press("/locks/emergency");
    check(waitFor([&] { return asked.contains(QLatin1String("emergency")); }, 60000), QStringLiteral("in an emergency it is asked"), [&] { return h.b.live(); });
    laptop.svc->answerVault(laptop.serverId(), QStringLiteral("emergency"), true);
    check(waitFor([&] { return h.b.live().contains(QLatin1String("Open, by an Emergency Opening")); }), QStringLiteral("... and opens it"), [&] { return h.b.live(); });
}

// A project that was encrypted on the tablet, with the tablet's keys: the PC reads it only because it is ticked. What becomes of the PC's copy when the
// server is no longer in between?
static void testTabletsProject(const QString &tmp)
{
    std::printf("== a project of the tablet\n");
    Home h(tmp);
    LocksForm &f = h.f;
    const QString desk = h.desk.id->deviceId();
    h.b.get("/locks");
    check(waitFor([&] { return f.knows(ownKey()) && f.knows(h.tablet.key); }) && f.set(true, QString(), false, {desk, h.tablet.id}) && h.done() && waitFor([&] { return h.tablet.state().value(QStringLiteral("open")).toBool(); }),
          QStringLiteral("(both are ticked)"), [&] { return f.live(); });
    const QJsonObject made = h.tablet.run("make", {{QStringLiteral("name"), QStringLiteral("Salt Road")}});
    const QString mine = made.value(QStringLiteral("folder")).toString(), doc = made.value(QStringLiteral("doc")).toString();
    check(crypto::accessFor(mine) == crypto::Access::NoSecretKey, QStringLiteral("a project that the PC cannot open"));
    const QJsonObject put = h.tablet.run("put", {{QStringLiteral("folder"), mine}});
    h.uuid = put.value(QStringLiteral("uuid")).toString();
    QString copy;
    check(put.value(QStringLiteral("ok")).toBool() && waitFor([&] { return recipientCounts(h.copy()) == QSet<int>{4}; }, 30000), QStringLiteral("the tablet puts it on the server, and the server encrypts it to the PC's key as well"), [&] { return put.value(QStringLiteral("error")).toString() + h.s.log; });
    h.desk.svc->fetchRemoteProjects();
    check(waitFor([&] {
        for (const Service::RemoteProject &r : h.desk.svc->remoteProjects())
            if (r.uuid == h.uuid && copy.isEmpty())
                copy = h.desk.svc->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &h.err);
        return !copy.isEmpty() && crypto::accessFor(copy) == crypto::Access::Ready && !textIn(copy, doc).isEmpty();
    }, 30000), QStringLiteral("the PC reads it with its own key"), [&] { return h.err + h.s.log; });
    {
        Win w;
        check(w.open(*h.desk.svc, copy) && w.write(doc, QStringLiteral("Written on the PC.")) && waitFor([&] { return h.tablet.text(mine, doc) == QLatin1String("Written on the PC."); }, 20000), QStringLiteral("what the PC writes arrives on the tablet"), [&] { return w.error; });
    }

    std::printf("== the server is off, and the PC takes the project from it\n");
    h.tablet.run("stop");
    h.s.stop();
    check(waitFor([&] { return h.desk.svc->isHosting(h.uuid); }, 30000), QStringLiteral("(the PC leads)"));
    h.desk.svc->setAccess(h.uuid, h.desk.svc->vaultOf(h.server).peer, Role::None);
    check(waitFor([&] { return h.desk.svc->sealing(h.uuid).complete && recipientCounts(copy) == QSet<int>{3}; }, 30000), QStringLiteral("the server's key goes from its files, that of the PC stays"));
    check(crypto::settingsOf(copy).recipients.list().contains(keys().writer) && !textIn(copy, doc).isEmpty(), QStringLiteral("... so the PC still reads it"));
    {
        Win w;
        check(w.open(*h.desk.svc, copy) && w.write(doc, QStringLiteral("Written without the server.")) && waitFor([&] { return textIn(copy, doc).contains("Written without the server."); }), QStringLiteral("(it writes)"), [&] { return w.error; });
    }
    check(h.desk.svc->stopSharing(h.uuid, &h.err) && crypto::accessFor(copy) == crypto::Access::Ready, QStringLiteral("sharing ends"), [&] { return h.err; });
    {
        auto p = Project::open(copy, &h.err);
        const bool ok = p && p->docs()->text(doc)->toPlainText() == QLatin1String("Written without the server.");
        check(ok, QStringLiteral("... and the copy is a project of its own that the PC opens"), [&] { return h.err + (p ? p->docs()->text(doc)->toPlainText() : QString()); });
        if (p) {
            p->docs()->text(doc)->setPlainText(QStringLiteral("Later. Written without the server."));
            check(p->save(&h.err), QStringLiteral("(it is saved)"), [&] { return h.err; });
        }
    }
    const QString file = copy + QStringLiteral("/content/") + doc + QStringLiteral("/text.md");
    check(opened(readAll(file)).contains("Later. ") && crypto::messageKeyIds(file).size() == 3, QStringLiteral("... writes, and reads again"));

    std::printf("== the tablet ends its copy\n");
    check(h.tablet.run("start").value(QStringLiteral("ok")).toBool() && h.tablet.run("leave", {{QStringLiteral("uuid"), h.uuid}}).value(QStringLiteral("ok")).toBool(), QStringLiteral("(sharing ends there)"));
    check(crypto::settingsOf(mine).recipients.servers.isEmpty() && h.tablet.text(mine, doc) == QLatin1String("Written on the PC."), QStringLiteral("the tablet's project is encrypted to its own two keys alone, and it reads it"),
          [&] { return crypto::settingsOf(mine).recipients.list().join(QLatin1Char(' ')); });
}

// Locks that a server of 0.112.0 has made: they know one key and no devices
static void testFrom0112(const QString &tmp)
{
    std::printf("== the locks of 0.112.0\n");
    Home h(tmp);
    LocksForm &f = h.f;
    const QString keyFile = tmp + QStringLiteral("/quillbinder-key.txt"), address = QStringLiteral("test:") + keyFile, desk = h.desk.id->deviceId(), box = h.s.data + QStringLiteral("/encrypted/locks.json");
    {
        QFile k(keyFile);
        k.open(QIODevice::WriteOnly);
        k.write(LockBox::newKeyFile());
    }
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 2; }) && f.set(false, address, false, {desk}) && h.done() && h.put(), QStringLiteral("(a key file is the only lock, and a project is on the server)"), [&] { return f.live() + h.err; });
    h.s.stop();
    QJsonObject o = QJsonDocument::fromJson(readAll(box)).object();
    check(o.contains(QStringLiteral("allowed")) && !o.value(QStringLiteral("writer")).toObject().isEmpty(), QStringLiteral("(the file has the list of devices)"));
    o.remove(QStringLiteral("allowed")); // (what 0.112.0 wrote is the same without it)
    {
        QFile k(box);
        k.open(QIODevice::WriteOnly);
        k.write(QJsonDocument(o).toJson());
    }
    check(h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }), QStringLiteral("they open as before"), [&] { return h.b.live() + h.s.log; });
    check(h.b.live().contains(QLatin1String("New: you can allow each of your devices with its own key")) && !h.b.live().contains(QLatin1String("It gets no encrypted projects")) && !h.b.live().contains(QLatin1String("It cannot open the locks")), QStringLiteral("... and the page says what is new"), [&] { return h.b.live(); });
    // (the PC went on with the project while the server was not there: the server hosts it again after a while, and only then lets the tablet in)
    check(waitFor([&] { return h.b.live().contains(QLatin1String("This server hosts it")); }, 120000), QStringLiteral("(the server hosts the project again)"), [&] { return h.b.live(); });
    QString folder = h.sees(h.tablet, 30000) ? h.tablet.join(h.uuid) : QString();
    check(waitFor([&] { return QFileInfo::exists(folder + QStringLiteral("/content/") + h.m.ch1 + QStringLiteral("/text.md")); }, 30000), QStringLiteral("a tablet with another key has a copy"),
          [&] { return folder + QString::fromUtf8(QJsonDocument(h.tablet.state(h.uuid)).toJson()) + h.b.live() + h.s.log; });
    check(h.tablet.run("access", {{QStringLiteral("folder"), folder}}).value(QStringLiteral("access")).toInt() == int(crypto::Access::NoSecretKey), QStringLiteral("... that it cannot open"));
    check(recipientCounts(h.copy()) == QSet<int>{3}, QStringLiteral("nothing is encrypted to more keys before the writer says so"));

    std::printf("== the writer ticks the tablet, with the PC off\n");
    h.desk.svc->stop();
    check(h.again() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }), QStringLiteral("(the server is started anew: it has not heard of the PC's key)"), [&] { return h.b.live(); });
    h.b.get("/locks");
    check(waitFor([&] { return f.knows(h.tablet.key); }) && f.boxes().contains({QStringLiteral("device-key-") + keys().writer, true}) && f.boxes().contains({QStringLiteral("device-") + h.tablet.id, false}),
          QStringLiteral("the page has the key of the locks, ticked, and the tablet without a tick"), [&] { return f.live(); });
    // (0.115.0: the PC has to say yes to it, so it is needed for a moment)
    check(f.set(false, address) && waitFor([&] { return f.live().contains(QLatin1String("<li>Desk: has not answered yet")); }), QStringLiteral("both are ticked: the server waits for a yes on the PC"), [&] { return f.live(); });
    check(h.desk.svc->start(&h.err) && h.done(), QStringLiteral("... the PC is switched on and says yes"), [&] { return f.live() + h.err; });
    check(waitFor([&] { return h.b.live().contains(QLatin1String("Allowed devices: Tablet, Desk.")); }), QStringLiteral("the page names both"), [&] { return h.b.live(); });
    h.desk.svc->stop();
    // Its copy knows neither the public parts of the PC's keys nor a way to them. (0.115.0: the server gives them to it, and it goes on in that copy; a
    // program of before it could not be brought up to date, so the server ended the copy and offered the project anew.)
    if (qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM")) {
        check(h.sees(h.tablet, 90000), QStringLiteral("the server ends the tablet's copy that could not be read, and offers the project anew"), [&] { return h.s.log; });
        check(h.tablet.state().value(QStringLiteral("notices")).toArray().last().toString().contains(QLatin1String("no longer shared with this device")), QStringLiteral("... the tablet says so"));
        const QString before = folder;
        folder = h.tablet.join(h.uuid);
        check(folder != before, QStringLiteral("... and joins it once more"));
    }
    check(waitFor([&] { return h.tablet.text(folder, h.m.ch1) == QLatin1String("The lighthouse keeper counted the ships."); }, 90000), QStringLiteral("the tablet reads it"),
          [&] { return QString::fromUtf8(QJsonDocument(h.tablet.run("access", {{QStringLiteral("folder"), folder}})).toJson() + QJsonDocument(h.tablet.state(h.uuid)).toJson()) + h.s.log; });
    check(h.tablet.write(folder, h.m.ch1, QStringLiteral("Written on the tablet.")) && waitFor([&] { return h.textThere(h.m.ch1).contains("Written on the tablet."); }, 60000), QStringLiteral("... and writes in it"), [&] { return h.b.live(); });
    check(h.desk.svc->start(&h.err) && waitFor([&] { return textIn(h.m.folder, h.m.ch1).contains("Written on the tablet."); }, 60000), QStringLiteral("the PC is let in by its key, and gets it"), [&] { return h.b.live() + h.s.log; });
    check(waitFor([&] { return h.b.live().contains(QLatin1String("Allowed devices: Tablet, Desk.")); }), QStringLiteral("... and the page has its name"), [&] { return h.b.live(); });
    h.b.get("/");
    h.b.get("/locks");
    check(waitFor([&] { return f.boxes().size() == 2 && f.boxes().contains({QStringLiteral("device-") + desk, true}); }), QStringLiteral("... and the page shows it under its name"), [&] { return f.live(); });
    check(h.b.press("/device/remove", {{QStringLiteral("device"), h.tablet.id}}).status == 303 && waitFor([&] { return h.b.live().contains(QLatin1String("the locks still know its key: Tablet.")); }),
          QStringLiteral("a device that is removed: the page says that its key still counts"), [&] { return h.b.live(); });
}

// ================================================================ the windows in the program
#endif // QB_NAS_SERVER

// A device that was started again finds its server where it was, also in a network that does not carry the calls by which devices find each
// other: a server that waits for this device to open its locks waits for good otherwise
static void testFound(const QString &tmp)
{
    std::printf("== a server is found where it was\n");
    Dev desk(tmp, QStringLiteral("Desk")), nas(tmp, QStringLiteral("NAS"));
    know(desk, nas);
    net::PeerRecord r;
    desk.svc->peers()->find(nas.id->pin(), &r);
    r.server = true;
    desk.svc->peers()->add(r);
    int called = 0;
    QObject::connect(nas.svc.get(), &Service::projectListAsked, nas.svc.get(), [&] { ++called; });
    check(waitFor([&] { return called > 0 && !desk.svc->remoteHosts().isEmpty(); }, 20000), QStringLiteral("(a device calls its server)"));
    desk.svc.reset();
    called = 0;
    Service::Config c;
    c.dir = tmp + QStringLiteral("/Desk");
    c.identity = desk.id.get();
    c.deviceName = desk.name;
    c.address = QHostAddress::LocalHost;
    c.port = 0;
    c.discovery = false;
    c.localSocket = false;
    desk.svc = std::make_unique<Service>(c);
    QString err;
    check(desk.svc->start(&err) && waitFor([&] { return called > 0; }, 20000), QStringLiteral("started again, it calls it where it was last"), [&] { return err; });
}

// Live Sync waits until it is used, but not on a device that a server with locks may ask
static void testStart(const QString &tmp)
{
    std::printf("== the program starts, and a server may need this device\n");
    using namespace qb::livesync;
    const bool was = prefEnabled();
    setPrefEnabled(true);
    for (const bool locks : {false, true}) {
        Service::Config c;
        c.dir = tmp + (locks ? QStringLiteral("/with") : QStringLiteral("/without"));
        c.discovery = false;
        c.address = QHostAddress(QHostAddress::LocalHost);
        c.port = 0;
        QDir().mkpath(c.dir);
        {
            const std::unique_ptr<net::DeviceIdentity> nas(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS"))), second(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS")));
            net::PeerStore store(c.dir);
            for (const net::DeviceIdentity *id : {nas.get(), second.get()}) {
                net::PeerRecord r, other;
                r.pin = id->pin(), r.publicKey = id->publicKeyDer(), r.name = QStringLiteral("NAS"), r.server = true;
                net::PeerRecord::makeKeys(r, other);
                if (id == second.get()) {
                    r.vaultOf = nas->deviceId();
                    r.vaultFingerprint = keys().server;
                    r.vaultKey = serverPublic();
                    r.vaultProof = "signed";
                }
                if (id == nas.get() || locks)
                    store.add(r);
            }
        }
        Service svc(c);
        ServiceControl ctl(&svc);
        ctl.startIfEnabled();
        check(ctl.waiting() && !svc.isRunning(), locks ? QStringLiteral("nothing starts together with the program") : QStringLiteral("(Live Sync is on and waits)"));
        const bool runs = waitFor([&] { return svc.isRunning(); }, ServiceControl::kServerWakeMs + (locks ? 8000 : 1000));
        check(runs == locks && ctl.waiting() != locks, locks ? QStringLiteral("... but with a server that has locks it does a moment later") : QStringLiteral("without a server that has locks it goes on waiting"), ctl.unavailableReason());
        svc.stop();
    }
    setPrefEnabled(was);
}

static void testWindows(const QString &tmp)
{
    std::printf("== the windows in the program\n");
    using namespace qb::livesync;
    FakeLiveSyncControl fake;
    fake.on = true;
    setLiveSyncControl(&fake);
    QString err;
    const Made m = makeProject(tmp, QStringLiteral("Night Ferry"));
    auto project = Project::open(m.folder, &err);
    QMainWindow win;
    win.resize(900, 600);
    win.show();
    const auto shot = [&](QWidget *w, const QString &name) {
        w->adjustSize();
        pause(80);
        w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
    };
    const auto ask = [&] {
        VaultAskDialog *open = nullptr;
        for (VaultAskDialog *d : win.findChildren<VaultAskDialog *>(QStringLiteral("vaultAskDialog")))
            if (d->isVisible())
                open = d;
        return open;
    };
    const auto text = [](QWidget *w, const char *name) {
        const auto *l = w->findChild<QLabel *>(QLatin1String(name));
        return l ? l->text() : QString();
    };
    const auto press = [](QWidget *w, const char *name) { w->findChild<QPushButton *>(QLatin1String(name))->click(); };
    // a question that came before the window was there
    fake.vaultQuestionList = {{QStringLiteral("s1"), QStringLiteral("NAS <1>"), QStringLiteral("open"), QString()}};
    LiveSyncUi ui(&win);
    ui.setProject(project.get());
    check(waitFor([&] { return ask() != nullptr; }, 3000) && !ask()->isModal() && text(ask(), "vaultAskText").contains(QLatin1String("NAS <1>")) && text(ask(), "vaultAskWhy").contains(QLatin1String("not in the server's home network")),
          QStringLiteral("a server that asks from elsewhere: the writer is asked, in a window that does not block the program"));
    if (!ask())
        return;
    shot(ask(), QStringLiteral("v0112n-ask-open"));
    press(ask(), "vaultAskAllow");
    check(!ask() && fake.calls.last() == QLatin1String("vault:s1:open:1"), QStringLiteral("Allow"), fake.calls.join(QLatin1Char('\n')));
    emit fake.vaultAsked({QStringLiteral("s1"), QStringLiteral("NAS"), QStringLiteral("emergency"), QString()});
    check(ask() && ask()->windowTitle() == QLatin1String("Emergency Opening") && text(ask(), "vaultAskWhy").contains(QLatin1String("yourself")), QStringLiteral("the Emergency Opening"));
    shot(ask(), QStringLiteral("v0112n-ask-emergency"));
    fake.calls.clear();
    QTest::keyClick(ask(), Qt::Key_Return);
    check(ask() && fake.calls.isEmpty(), QStringLiteral("the Enter key alone allows nothing"));
    ask()->close();
    check(!ask() && fake.calls == QStringList{QStringLiteral("vault:s1:emergency:0")}, QStringLiteral("closing the window is a no"), fake.calls.join(QLatin1Char('\n')));
    emit fake.vaultAsked({QStringLiteral("s1"), QStringLiteral("NAS"), QStringLiteral("emergency"), QString()});
    fake.calls.clear();
    emit fake.vaultAskEnded(QStringLiteral("s1"), QStringLiteral("open"));
    const bool stays = ask();
    emit fake.vaultAskEnded(QStringLiteral("s1"), QStringLiteral("emergency"));
    check(stays && !ask() && fake.calls.isEmpty(), QStringLiteral("answered on another device: the question goes without an answer"));
    // a key that is locked here
    if (crypto::available()) {
        crypto::KeyRing::device().lock(keys().writer);
        emit fake.vaultAsked({QStringLiteral("s1"), QStringLiteral("NAS"), QStringLiteral("open"), keys().writer});
        check(ask() && text(ask(), "vaultAskWhy").contains(QLatin1String("passphrase")), QStringLiteral("a locked key: the question says that its passphrase is needed"));
        shot(ask(), QStringLiteral("v0112n-ask-key"));
        const auto unlock = [&](const char *pass) { // the passphrase window, which stays in front until it is closed
            QTimer::singleShot(200, &win, [pass] {
                auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!d)
                    return;
                if (!pass)
                    return d->reject();
                d->findChild<QLineEdit *>(QStringLiteral("unlockPassphrase"))->setText(QString::fromLatin1(pass));
                d->accept();
                for (QPushButton *b : d->findChildren<QPushButton *>())
                    if (b->text() == QLatin1String("Unlock"))
                        b->click();
            });
        };
        unlock(nullptr);
        press(ask(), "vaultAskAllow");
        check(ask() && fake.calls.isEmpty(), QStringLiteral("... closed without it: the question stays"));
        crypto::KeyRing::device().unlock(keys().writer, kWriterPass);
        press(ask(), "vaultAskAllow");
        check(!ask() && fake.calls == QStringList{QStringLiteral("vault:s1:open:1")}, QStringLiteral("... with it the answer is yes"), fake.calls.join(QLatin1Char('\n')));
    }

    std::printf("== \"Put on the Server\" with an encrypted project\n");
    fake.serverList = {{QStringLiteral("s1"), QStringLiteral("NAS")}};
    PutOnServerDialog *d = showPutOnServerDialog(&win, m.folder, QStringLiteral("Night Ferry"));
    check(!text(d, "putWho").contains(QLatin1String("encrypted")), QStringLiteral("a project that is not encrypted: as before"));
    d->close();
    pause(50);
    project.reset();
    if (crypto::available())
        check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err), QStringLiteral("(the project is encrypted)"), err);
    d = showPutOnServerDialog(&win, m.folder, QStringLiteral("Night Ferry"));
    check(!crypto::available() || text(d, "putWho").contains(QLatin1String("only while its locks are open")), QStringLiteral("an encrypted one: the window says when the server can read it"), text(d, "putWho"));
    shot(d, QStringLiteral("v0112n-put-1"));
    fake.putting = QStringLiteral("u1");
    fake.putStep = 3;
    fake.putFiles = {12, 62};
    emit fake.putOnServerStep(3);
    auto *bar = d->findChild<QProgressBar *>(QStringLiteral("putProgress"));
    check(bar->isVisible() && bar->maximum() == 62 && bar->value() == 12 && text(d, "putState").contains(QLatin1String("being encrypted")), QStringLiteral("it shows how many files are done"), text(d, "putState"));
    shot(d, QStringLiteral("v0112n-put-2"));
    fake.putStep = 1;
    emit fake.putOnServerStep(1);
    check(bar->maximum() == 0 && text(d, "putState").contains(QLatin1String("copying")), QStringLiteral("... and then goes on as with any project"));
    fake.putting.clear();
    for (const auto &[r, name] : {std::pair{PutOnServer::Refusal::NoLocks, "v0112n-put-nolocks"}, {PutOnServer::Refusal::LocksClosed, "v0112n-put-closed"}}) {
        fake.serverRefusal = PutOnServer::refusalText(r);
        d->close();
        pause(50);
        d = showPutOnServerDialog(&win, m.folder, QStringLiteral("Night Ferry"));
        check(text(d, "putState") == fake.serverRefusal && fake.serverRefusal.contains(QLatin1String("server's page")) && !d->findChild<QPushButton *>(QStringLiteral("putButton"))->isEnabled(), QStringLiteral("a server that cannot take it: the window says what to do"));
        shot(d, QLatin1String(name));
    }
    d->close();
    QTranslator german;
    if (german.load(QStringLiteral(":/translations/quillbinder_de.qm"))) {
        qApp->installTranslator(&german);
        for (const auto &[kind, key] : {std::pair{"open", ""}, {"emergency", "x"}}) {
            emit fake.vaultAsked({QStringLiteral("s1"), QStringLiteral("NAS"), QLatin1String(kind), QLatin1String(key)});
            QString all;
            for (const QLabel *l : ask()->findChildren<QLabel *>())
                all += l->text() + QLatin1Char('\n');
            for (const QPushButton *b : ask()->findChildren<QPushButton *>())
                all += b->text() + QLatin1Char('\n');
            check(!all.contains(QLatin1String("The ")) && !all.contains(QLatin1String("This ")) && !all.contains(QLatin1String("Allow")), QStringLiteral("in German"), all);
            shot(ask(), QStringLiteral("v0112n-ask-%1-de").arg(QLatin1String(kind)));
            ask()->close();
        }
        qApp->removeTranslator(&german);
    }
    setLiveSyncControl(nullptr);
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

#ifdef QB_NAS_SERVER
    if (!qEnvironmentVariableIsEmpty("QB_TEST_DEVICE"))
        return deviceMain();
#endif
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
    if (want("base"))
        testRing(dir("ring"));
    if (net && want("apart"))
        testApart(dir("apart"), true);
    if (net && want("apart0"))
        testApart(dir("apart0"), false);
    if (net && want("reseal"))
        testReseal(dir("reseal"));
    if (net && crypto::available() && want("reseal"))
        testDamaged(dir("reseal"));
#ifdef QB_NAS_SERVER
    if (net && want("lockbox"))
        testLockBox(dir("lockbox"));
    if (net && want("keyplace"))
        testKeyPlace(dir("keyplace"));
    for (const char *p : {"vault", "gone", "emergency", "back"})
        if (net && want(p))
            testVault(dir(p), p);
    if (net && want("road"))
        testRoad(dir("road"));
    if (net && crypto::available() && want("ownkeys"))
        testOwnKeys(dir("ownkeys"));
    if (net && crypto::available() && want("tabletsown"))
        testTabletsProject(dir("tabletsown"));
    if (net && crypto::available() && want("from0112"))
        testFrom0112(dir("from0112"));
#endif
    if (want("home"))
        testHome();
    if (net && want("found"))
        testFound(dir("found"));
    if (net && crypto::available() && want("windows"))
        testStart(dir("start"));
    if (want("windows"))
        testWindows(dir("windows"));
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
