#pragma once
// What the suites of the server's encrypted projects share besides nas_fixture.h (0.112.0): the writer's keys, and the setup page's part on the
// locks. (Out of v0112n_tests.cpp.)
#include "nas_fixture.h"

#ifdef QB_NAS_SERVER
#include "LockBox.h"
#include "Locks.h"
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

// the first bytes of a file that the program is at work with
static QByteArray startOf(const QString &path, qsizetype most)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(most) : QByteArray();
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
    bool set(bool devices, const QString &file, bool token = false)
    {
        QList<QPair<QString, QString>> f{{QStringLiteral("writer"), writer()}, {QStringLiteral("address"), file}, {QStringLiteral("user"), QString()}, {QStringLiteral("filepassword"), QString()}};
        if (devices)
            f.append({QStringLiteral("devices"), QStringLiteral("1")});
        if (token)
            f.append({QStringLiteral("board"), QStringLiteral("1")});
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
#endif // QB_NAS_SERVER
