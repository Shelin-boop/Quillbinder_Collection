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
//   windows  the questions of a server in the program, and "Put on the Server" with an encrypted project; when Live Sync starts by itself
//   held     (Windows) files that another program or another thread has open: encrypted once more all the same, once only, and removed
// Built without QB_NAS_SERVER (a program that comes without the server) it has the parts base, ring, reseal, apart, apart0, home, found, windows, and held.
//   xvfb-run -a ./qb_v0112n_tests /tmp/shots        (QB_V0112N_PART=<base|reseal|...>[,...] runs those parts)
#include "nas_fixture.h"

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
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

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

// the first bytes of a file that the program is at work with. (Windows: opened so that the program can go on; a QFile that reads it would keep
// it from being replaced or removed)
static QByteArray startOf(const QString &path, qsizetype most)
{
#ifdef Q_OS_WIN
    const HANDLE h = ::CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return QByteArray();
    QByteArray b(most, Qt::Uninitialized);
    DWORD n = 0;
    b.resize(::ReadFile(h, b.data(), DWORD(most), &n, nullptr) ? qsizetype(n) : 0);
    ::CloseHandle(h);
    return b;
#else
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(most) : QByteArray();
#endif
}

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
        back.close(); // (Windows does not replace a file that is open)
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

// ================================================================ Windows: files that are open elsewhere, and the network adapters

#ifdef Q_OS_WIN
static HANDLE holdAlone(const QString &path)
{
    return ::CreateFileW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
}

static void testHeld(const QString &tmp)
{
    std::printf("== files that are open elsewhere\n");
    {
        const QString dir = tmp + QStringLiteral("/open/doc"), f = dir + QStringLiteral("/text.md");
        for (int tree = 0; tree < 2; ++tree) {
            QDir().mkpath(dir);
            QFile(f).open(QIODevice::WriteOnly);
            std::atomic<bool> has{false};
            const std::unique_ptr<QThread> reader(QThread::create([&] {
                QFile r(f);
                has = r.open(QIODevice::ReadOnly);
                QThread::msleep(200);
            }));
            reader->start();
            waitFor([&] { return has.load(); });
            const bool gone = tree ? pathsafety::removeTree(dir) : safesave::removeFile(f);
            check(gone && !QFileInfo::exists(tree ? dir : f), tree ? QStringLiteral("... and so does its folder") : QStringLiteral("a file that is read for a moment goes all the same"));
            reader->wait();
        }
    }
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    QString err;
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Held"));
    QHash<QString, QByteArray> want; // path -> what is in it
    {
        auto p = Project::open(m.folder, &err);
        for (int i = 0; i < 40; ++i)
            p->docs()->text(p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene %1").arg(i))->id)->setPlainText(QStringLiteral("Scene number %1 begins here.").arg(i));
        p->save(&err);
        QFile big(m.folder + QStringLiteral("/content/") + m.ch2 + QStringLiteral("/picture.png"));
        big.open(QIODevice::WriteOnly);
        big.write(longText(9000000, "BIGFILE"));
    }
    QDirIterator it(m.folder + QStringLiteral("/content"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        want.insert(f, readAll(f));
    }
    check(crypto::encryptFolder(m.folder, keys().pair(), {}, &err) && want.size() > 42, QStringLiteral("a project with 42 texts and a file of 9 MB is encrypted"), err);
    Dev a(tmp, QStringLiteral("Desk"));
    const std::unique_ptr<net::DeviceIdentity> nas(net::DeviceIdentity::createEphemeral(QStringLiteral("NAS")));
    net::PeerRecord r, other;
    r.pin = nas->pin(), r.publicKey = nas->publicKeyDer(), r.name = QStringLiteral("NAS");
    net::PeerRecord::makeKeys(r, other);
    a.svc->peers()->add(r);
    const QString uuid = a.svc->shareProject(m.folder, &err);
    waitFor([&] { return a.svc->isHosting(uuid); });
    // another program goes through the project meanwhile and has each file for itself for a moment
    std::atomic<bool> stop{false};
    std::atomic<int> held{0};
    const QStringList files = want.keys();
    const std::unique_ptr<QThread> scanner(QThread::create([&] {
        for (int i = 0; !stop; i = (i + 1) % int(files.size())) {
            const HANDLE h = holdAlone(files.at(i));
            QThread::msleep(h == INVALID_HANDLE_VALUE ? 1 : 25);
            if (h != INVALID_HANDLE_VALUE) {
                ++held;
                ::CloseHandle(h);
            }
        }
    }));
    scanner->start();
    QElapsedTimer took;
    took.start();
    check(a.svc->setServerKey(uuid, serverkeys::make(*nas, QStringLiteral("NAS"), keys().server, serverPublic()), &err), QStringLiteral("it is given to a server's key"), err);
    check(waitFor([&] { return a.svc->sealing(uuid).complete; }, 45000), QStringLiteral("it comes to an end, although another program has its files open again and again"), a.svc->sealing(uuid).problem);
    stop = true;
    scanner->wait();
    std::printf("INFO  %lld ms, %d times a file was held\n", static_cast<long long>(took.elapsed()), held.load());
    check(recipientCounts(m.folder) == QSet<int>{3}, QStringLiteral("every file is encrypted to the server's key as well"));
    QStringList wrong;
    for (auto w = want.constBegin(); w != want.constEnd(); ++w) {
        QByteArray now;
        if (!vault::readFile(w.key(), &now) || now != w.value())
            wrong << QDir(m.folder).relativeFilePath(w.key()) + (vault::isSealedData(now.left(64)) ? QStringLiteral(" (encrypted twice)") : QString());
    }
    check(wrong.isEmpty(), QStringLiteral("... once, and holds what it held"), wrong.join(QLatin1Char('\n')));
    check(QDir(m.folder + QStringLiteral("/livesync/reseal")).entryList(QDir::Files).isEmpty(), QStringLiteral("nothing is left over"));
}

// Whether a server that asks is in the same home network goes by the interfaces of this device, which each system describes in its own way.
// (Windows: their names say little, so Windows is asked twice, in two ways)
static void testHome()
{
    std::printf("== which adapters lead into the home network\n");
    using serverlocks::isAtHome;
    check(isAtHome(QHostAddress(QStringLiteral("127.0.0.1")), QHostAddress(QStringLiteral("127.0.0.1"))), QStringLiteral("a server on this computer is at home"));
    const auto powershell = [](const QString &command) {
        QProcess ps;
        ps.start(QStringLiteral("powershell"), {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), command});
        ps.waitForFinished(60000);
        return ps.readAllStandardOutput().trimmed();
    };
    // A program's adapter can have any name, as OpenVPN's "Ethernet 3" does. On GitHub's computers, and only there, the one of Hyper-V gets such a
    // name for a moment: its own begins like those that are passed over by name
    const QByteArray plain = !qEnvironmentVariableIsSet("GITHUB_ACTIONS") ? QByteArray()
        : powershell(QStringLiteral("$a = Get-NetAdapter -IncludeHidden | Where-Object { $_.Virtual -and $_.Status -eq 'Up' -and $_.Name -like 'vEthernet*' } | Select-Object -First 1; "
                                    "if ($a) { Rename-NetAdapter -Name $a.Name -NewName 'Office 2' -ErrorAction Stop; $a.Name }"));
    // what Windows says of the adapters, asked in another way
    QHash<int, QJsonObject> says;
    for (const QJsonValue &v : QJsonDocument::fromJson(powershell(QStringLiteral(
             "ConvertTo-Json -Compress @(Get-NetAdapter -IncludeHidden | Select-Object ifIndex,InterfaceDescription,Virtual,InterfaceType)"))).array())
        says.insert(v.toObject().value(QStringLiteral("ifIndex")).toInt(), v.toObject());
    int real = 0, made = 0, asked = 0;
    bool plainSeen = false;
    QStringList wrong;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const QJsonObject w = says.value(i.index());
        const bool hardware = platform::isNetworkHardware(i.index());
        std::printf("INFO  %s (type %d, %s): hardware %d, Windows says %s\n", qPrintable(i.humanReadableName()), int(i.type()), i.flags() & QNetworkInterface::IsUp ? "up" : "down", hardware,
                    QJsonDocument(w).toJson(QJsonDocument::Compact).constData());
        if (w.isEmpty())
            continue;
        ++asked;
        (hardware ? real : made) += 1;
        if (hardware && w.value(QStringLiteral("Virtual")).toBool())
            wrong << i.humanReadableName() + QStringLiteral(": a program's adapter counts as hardware");
        if (!(i.flags() & QNetworkInterface::IsUp))
            continue;
        for (const QNetworkAddressEntry &a : i.addressEntries()) {
            bool v4 = false;
            const quint32 ip = a.ip().toIPv4Address(&v4);
            if (!v4 || a.prefixLength() < 1 || a.prefixLength() > 30)
                continue;
            const QHostAddress beside(ip ^ 1), mapped(QStringLiteral("::ffff:") + a.ip().toString()), elsewhere(QStringLiteral("203.0.113.9"));
            const bool home = isAtHome(a.ip(), beside);
            if (home != hardware || isAtHome(mapped, beside) != home || isAtHome(a.ip(), elsewhere))
                wrong << i.humanReadableName() + QStringLiteral(": at home %1").arg(home);
            plainSeen = plainSeen || (i.humanReadableName() == QLatin1String("Office 2") && i.type() == QNetworkInterface::Ethernet && !hardware);
        }
    }
    if (!plain.isEmpty()) {
        powershell(QStringLiteral("Rename-NetAdapter -Name 'Office 2' -NewName '%1'").arg(QString::fromLocal8Bit(plain)));
        check(plainSeen, QStringLiteral("(one of them is a program's, with a name that says nothing)"));
    }
    check(asked > 0 && real > 0, QStringLiteral("this computer's network card counts as one (%1 adapters, %2 of them hardware)").arg(asked).arg(real));
    check(wrong.isEmpty(), QStringLiteral("only a network card or Wi-Fi leads home, and only into its own network"), wrong.join(QLatin1Char('\n')));
}
#else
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
#endif

// ================================================================ the locks as a file, and the key file

#ifdef QB_NAS_SERVER
static LockBox::Choice choiceOf(bool devices, const QByteArray &fileSecret)
{
    const crypto::KeyRing &ring = crypto::KeyRing::device();
    LockBox::Choice c;
    c.devices = devices;
    c.file = !fileSecret.isEmpty();
    c.fileSecret = fileSecret;
    c.place = {QStringLiteral("smb://router/usb/quillbinder-key.txt"), QStringLiteral("reader"), QStringLiteral("of the file")};
    c.server = QStringLiteral("server-1");
    c.writer = {keys().writer, ring.exportPublicKey(keys().writer), QStringLiteral("Test Writer")};
    c.recovery = {keys().recovery, ring.exportPublicKey(keys().recovery), QStringLiteral("Test Recovery")};
    c.addition = QStringLiteral("(encrypted)");
    return c;
}
// what a device of the writer makes of a message
static QByteArray opened(const QByteArray &message)
{
    crypto::Error e = crypto::Error::None;
    return crypto::KeyRing::device().decrypt(message, &e, 65536);
}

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

// the browser's setup page for the locks
struct LocksForm {
    Browser &b;
    QString token() const
    {
        static const QRegularExpression re(QStringLiteral("name=\"token\" value=\"([0-9a-f]+)\""));
        return re.match(b.get("/locks").text()).captured(1);
    }
    QString live() const { return b.get("/locks/live").text(); }
    WebAnswer post(const QByteArray &path, QList<QPair<QString, QString>> form = {}) const
    {
        form.append({QStringLiteral("token"), token()});
        return b.post(path, form);
    }
    QString writer() const // the key that is offered first
    {
        static const QRegularExpression re(QStringLiteral("<option value=\"([0-9A-F]+)\""));
        return re.match(live()).captured(1);
    }
    bool set(bool devices, const QString &file)
    {
        QList<QPair<QString, QString>> f{{QStringLiteral("writer"), writer()}, {QStringLiteral("address"), file}, {QStringLiteral("user"), QString()}, {QStringLiteral("filepassword"), QString()}};
        if (devices)
            f.append({QStringLiteral("devices"), QStringLiteral("1")});
        if (!file.isEmpty())
            f.append({QStringLiteral("file"), QStringLiteral("1")});
        return post("/locks/set", f).status == 303;
    }
};

// what the page says of the locks: "open", "closed" or ""
static QString pageSays(const Browser &b)
{
    const QString l = b.live();
    return l.contains(QLatin1String("id=\"open\"")) ? QStringLiteral("open") : l.contains(QLatin1String("id=\"closed\"")) ? QStringLiteral("closed") : QString();
}
static bool putOn(Dev &d, const QString &folder, QString *why)
{
    PutOnServer put(d.svc.get());
    bool ended = false, ok = false;
    QObject::connect(&put, &PutOnServer::finished, &put, [&](bool o, const QString &code) {
        ended = true;
        ok = o;
        *why = code;
    });
    return put.start(folder, d.serverId(), why) && waitFor([&] { return ended; }, 60000) && ok;
}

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
    check(b.login(QStringLiteral("page password")) && letIn(b, s, desk, &err), QStringLiteral("a device is let in"), [&] { return err; });
    const QString server = desk.serverId();
    check(PutOnServer::refusal(*desk.svc, m.folder, server) == PutOnServer::Refusal::NoLocks, QStringLiteral("without locks the server takes no encrypted project, and the program says what to do"));
    check(b.live().contains(QLatin1String("href=\"/locks\"")) && pageSays(b).isEmpty(), QStringLiteral("the page leads to the locks"), [&] { return b.live(); });
    LocksForm f{b};
    check(b.get("/locks").status == 200 && waitFor([&] { return f.writer() == keys().writer; }), QStringLiteral("the device tells the public part of the writer's key by itself"), [&] { return f.live(); });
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
    if (part == "back") {
        check(f.set(true, address) && waitFor([&] { return s.readLog(), pageSays(b) == QLatin1String("open"); }) && s.log.contains(QLatin1String("The locks could not be set up: a test's switch")),
              QStringLiteral("both locks are set up, and what could not start at once is started a little later"), [&] { return b.live() + s.log; });
        check(!f.live().contains(QLatin1String("id=\"done\"")), QStringLiteral("(the page does not say that all went well)"), [&] { return f.live(); });
    } else {
        check(f.set(true, address) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); }), QStringLiteral("both locks are set up"), [&] { return f.live(); });
    }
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
        check(pageSays(b) == QLatin1String("closed") && b.live().contains(QLatin1String("waits for one of your devices")), QStringLiteral("the key file alone does not open it after a start"), [&] { return b.live(); });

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
#endif
    if (want("home"))
        testHome();
    if (net && want("found"))
        testFound(dir("found"));
    if (net && crypto::available() && want("windows"))
        testStart(dir("start"));
    if (want("windows"))
        testWindows(dir("windows"));
#ifdef Q_OS_WIN
    if (net && want("held"))
        testHeld(dir("held"));
#endif
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
