#pragma once
// What the suites of the server's encrypted projects share besides nas_fixture.h (0.112.0): the writer's keys, and the setup page's part on the
// locks. (Out of v0112n_tests.cpp.)
#include "nas_fixture.h"

#ifdef QB_NAS_SERVER
#include "LockBox.h"
#include "Locks.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>

#include <initializer_list>
#include <unistd.h>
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

// 0.113.0: the key of its own that every device in this process has (they share one key ring)
static QString ownKey() { return crypto::projectkeys::deviceKey().fingerprint; }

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
    c.allowed = {{QStringLiteral("desk-1"), QStringLiteral("Desk"), {keys().writer, ring.exportPublicKey(keys().writer), QStringLiteral("Test Writer")},
                  {keys().recovery, ring.exportPublicKey(keys().recovery), QStringLiteral("Test Recovery")}}};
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
    // a key as the page shows it
    static QString print(const QString &fingerprint) { return fingerprint.left(4) + QLatin1Char(' ') + fingerprint.mid(4, 4) + QLatin1Char(' ') + fingerprint.mid(8, 4) + QLatin1Char(' ') + fingerprint.mid(12, 4); }
    bool knows(const QString &fingerprint) const { return live().contains(QStringLiteral("Its key: ") + print(fingerprint)); }
    // the lines with a device that can be ticked: the box's name, and whether it is ticked
    QList<QPair<QString, bool>> boxes() const
    {
        static const QRegularExpression re(QStringLiteral("id=\"(device-[^\"]+)\" name=\"[^\"]+\" value=\"1\"( checked)?>"));
        QList<QPair<QString, bool>> l;
        for (auto it = re.globalMatch(live()); it.hasNext();) {
            const auto m = it.next();
            l.append({m.captured(1), !m.captured(2).isEmpty()});
        }
        return l;
    }
    // presses the button at the end: with these devices ticked (their ids), or with all that can be ticked
    bool set(bool devices, const QString &file, bool token = false, const QStringList &ticked = {QStringLiteral("all")})
    {
        QList<QPair<QString, QString>> f{{QStringLiteral("address"), file}, {QStringLiteral("user"), QString()}, {QStringLiteral("filepassword"), QString()}};
        for (const auto &[name, on] : boxes())
            if (ticked.contains(QLatin1String("all")) || ticked.contains(name.mid(7)))
                f.append({name, QStringLiteral("1")});
        if (devices)
            f.append({QStringLiteral("devices"), QStringLiteral("1")});
        if (token)
            f.append({QStringLiteral("board"), QStringLiteral("1")});
        if (!file.isEmpty())
            f.append({QStringLiteral("file"), QStringLiteral("1")});
        return post("/locks/set", f).status == 303;
    }
};

// 0.115.0: other locks in place of open ones need a yes on a device that they allow. This one says it by itself ("yes" or "no"; "": the test answers),
// and keeps what it was asked.
struct Changes {
    QString say = QStringLiteral("yes");
    QJsonArray asked; // what every question told: the locks and the devices (LockChange)
    int over = 0;     // questions that ended
    void of(Service *svc)
    {
        QObject::connect(svc, &Service::vaultAsked, svc, [this, svc](const QString &server, const QString &, const QString &kind, const QString &) {
            if (kind != QLatin1String("change"))
                return;
            for (const Service::VaultQuestion &q : svc->vaultQuestions())
                if (q.kind == kind)
                    asked.append(q.change.toJson());
            if (!say.isEmpty())
                svc->answerVault(server, kind, say == QLatin1String("yes"));
        });
        QObject::connect(svc, &Service::vaultAskEnded, svc, [this](const QString &, const QString &kind) { over += kind == QLatin1String("change"); });
    }
};

// what the page says of the locks: "open", "closed" or ""
static QString pageSays(const Browser &b)
{
    const QString l = b.live();
    return l.contains(QLatin1String("id=\"open\"")) ? QStringLiteral("open") : l.contains(QLatin1String("id=\"closed\"")) ? QStringLiteral("closed") : QString();
}
// ---------------------------------------------------------------- a device with keys of its own (0.112.1)

// A process has one key ring, so a device whose keys are others than those of this test is a process of its own: this program once more, with a home
// folder of its own. main() hands over to it when QB_TEST_DEVICE is set. It reads a command a line (JSON) and answers with a line that begins with "@@".
static int deviceMain()
{
    const QString home = qEnvironmentVariable("QB_TEST_DEVICE_HOME"), name = qEnvironmentVariable("QB_TEST_DEVICE");
    crypto::KeyRing &ring = crypto::KeyRing::device();
    crypto::keyfolder::Roles roles;
    roles.mine = ring.createKey(QStringLiteral("Quillbinder key"), kWriterPass);
    roles.recovery = ring.createKey(QStringLiteral("Quillbinder recovery key"), kRecoveryPass);
    ring.removeKey(roles.recovery, true);
    ring.unlock(roles.mine, kWriterPass);
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(roles);
    Dev dev(home, name);
    Changes changes;
    changes.of(dev.svc.get());
    QStringList asked, notices;
    QObject::connect(dev.svc.get(), &Service::vaultAsked, dev.svc.get(), [&](const QString &, const QString &, const QString &kind, const QString &) { asked << kind; });
    QObject::connect(dev.svc.get(), &Service::notice, dev.svc.get(), [&](const QString &t) { notices << t; });
    std::unique_ptr<Win> win;
    const auto answer = [&](const QJsonObject &c) -> QJsonObject {
        const QString what = c.value(QStringLiteral("do")).toString(), folder = c.value(QStringLiteral("folder")).toString(), doc = c.value(QStringLiteral("doc")).toString(),
                      uuid = c.value(QStringLiteral("uuid")).toString();
        QString err;
        if (what == QLatin1String("hello")) {
            crypto::projectkeys::readyDeviceKey();
            return {{QStringLiteral("id"), dev.id->deviceId()}, {QStringLiteral("writer"), roles.mine}, {QStringLiteral("recovery"), roles.recovery}, {QStringLiteral("own"), ownKey()}};
        }
        if (what == QLatin1String("pair")) {
            dev.code.clear();
            dev.answered = dev.paired = false;
            dev.svc->pairWith(QStringLiteral("127.0.0.1"), quint16(c.value(QStringLiteral("port")).toInt()));
            waitFor([&] { return !dev.code.isEmpty(); });
            return {{QStringLiteral("code"), dev.code}};
        }
        if (what == QLatin1String("confirm")) {
            dev.svc->confirmPairing(true);
            return {{QStringLiteral("ok"), waitFor([&] { return dev.answered; }) && dev.paired}};
        }
        if (what == QLatin1String("state")) {
            QJsonArray remote;
            for (const Service::RemoteProject &r : dev.svc->remoteProjects())
                remote.append(r.uuid);
            const Authority *a = uuid.isEmpty() ? nullptr : dev.svc->authority(uuid);
            const ClientSession *session = uuid.isEmpty() ? nullptr : dev.svc->clientSession(uuid);
            const Service::VaultInfo v = dev.svc->vaultOf(dev.serverId());
            RegistryEntry e;
            dev.svc->registry()->find(uuid, &e);
            return {{QStringLiteral("remote"), remote}, {QStringLiteral("open"), v.open}, {QStringLiteral("peer"), v.peer}, {QStringLiteral("asked"), QJsonArray::fromStringList(asked)},
                    {QStringLiteral("notices"), QJsonArray::fromStringList(notices)}, {QStringLiteral("host"), a ? a->host() : QString()}, {QStringLiteral("hosting"), dev.svc->isHosting(uuid)},
                    {QStringLiteral("hostNow"), e.hostName}, {QStringLiteral("at"), e.lastAddress + QLatin1Char(':') + QString::number(e.lastPort)}, {QStringLiteral("stopped"), e.stopped},
                    {QStringLiteral("session"), session ? int(session->state()) : -1}, {QStringLiteral("problem"), session ? session->failure() : QString()}};
        }
        if (what == QLatin1String("fetch"))
            dev.svc->fetchRemoteProjects();
        if (what == QLatin1String("join")) {
            QString f;
            for (const Service::RemoteProject &r : dev.svc->remoteProjects())
                if (r.uuid == uuid && f.isEmpty())
                    f = dev.svc->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &err);
            return {{QStringLiteral("folder"), f}, {QStringLiteral("error"), err}};
        }
        if (what == QLatin1String("access")) {
            QString fp;
            return {{QStringLiteral("access"), int(crypto::accessFor(folder, &fp))}, {QStringLiteral("key"), fp}, {QStringLiteral("recipients"), QJsonArray::fromStringList(crypto::settingsOf(folder).recipients.list())}};
        }
        if (what == QLatin1String("read")) {
            const auto p = Project::open(folder, &err);
            return {{QStringLiteral("text"), p ? p->docs()->text(doc)->toPlainText() : QString()}, {QStringLiteral("error"), err}, {QStringLiteral("state"), stateOf(folder)}};
        }
        if (what == QLatin1String("write")) {
            if (!win || win->folder != folder) {
                win = std::make_unique<Win>();
                if (!win->open(*dev.svc, folder))
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), win->error}};
            }
            return {{QStringLiteral("ok"), win->write(doc, c.value(QStringLiteral("text")).toString())}, {QStringLiteral("error"), win->error}};
        }
        if (what == QLatin1String("close"))
            win.reset();
        if (what == QLatin1String("make")) {
            const Made m = makeProject(home + QStringLiteral("/mine"), c.value(QStringLiteral("name")).toString());
            const bool ok = crypto::encryptFolder(m.folder, crypto::Recipients{roles.mine, roles.recovery, {}}, {}, &err);
            return {{QStringLiteral("ok"), ok}, {QStringLiteral("folder"), m.folder}, {QStringLiteral("doc"), m.ch1}, {QStringLiteral("error"), err}};
        }
        if (what == QLatin1String("put")) {
            const bool ok = putOn(dev, folder, &err);
            RegistryEntry e;
            dev.svc->registry()->findByFolder(folder, &e);
            return {{QStringLiteral("ok"), ok}, {QStringLiteral("uuid"), e.uuid}, {QStringLiteral("error"), err}};
        }
        if (what == QLatin1String("answer"))
            dev.svc->answerVault(dev.serverId(), c.value(QStringLiteral("kind")).toString(), c.value(QStringLiteral("allow")).toBool());
        if (what == QLatin1String("changes")) { // 0.115.0: what it says to a change of the locks, and what it was asked
            if (c.contains(QStringLiteral("say")))
                changes.say = c.value(QStringLiteral("say")).toString();
            return {{QStringLiteral("asked"), changes.asked}, {QStringLiteral("over"), changes.over}};
        }
        if (what == QLatin1String("leave"))
            return {{QStringLiteral("ok"), dev.svc->stopSharing(uuid)}};
        if (what == QLatin1String("away"))
            c.value(QStringLiteral("on")).toBool() ? qputenv("QB_TEST_AWAY", "1") : qunsetenv("QB_TEST_AWAY");
        if (what == QLatin1String("handback")) { // how long the server has to be there before this device gives it a project back (0: as always)
            const int ms = c.value(QStringLiteral("ms")).toInt();
            ms > 0 ? qputenv("QB_TEST_HANDBACK_MS", QByteArray::number(ms)) : qunsetenv("QB_TEST_HANDBACK_MS");
        }
        if (what == QLatin1String("stop"))
            dev.svc->stop();
        if (what == QLatin1String("start"))
            return {{QStringLiteral("ok"), dev.svc->start(&err)}, {QStringLiteral("error"), err}};
        return {{QStringLiteral("ok"), true}};
    };
    std::printf("@@{}\n");
    std::fflush(stdout);
    QFile in;
    in.open(0, QIODevice::ReadOnly | QIODevice::Unbuffered);
    QByteArray got;
    bool busy = false, over = false;
    QEventLoop loop;
    QSocketNotifier ready(0, QSocketNotifier::Read);
    QObject::connect(&ready, &QSocketNotifier::activated, &loop, [&] {
        char piece[4096];
        const ssize_t n = ::read(0, piece, sizeof(piece));
        if (n <= 0) { // (the test is over)
            ready.setEnabled(false);
            over = true;
            loop.quit();
            return;
        }
        got += QByteArray(piece, n);
        while (!busy && got.contains('\n')) {
            const QByteArray line = got.left(got.indexOf('\n'));
            got.remove(0, line.size() + 1);
            busy = true;
            const QByteArray a = QJsonDocument(answer(QJsonDocument::fromJson(line).object())).toJson(QJsonDocument::Compact);
            busy = false;
            std::printf("@@%s\n", a.constData());
            std::fflush(stdout);
        }
    });
    if (!over)
        loop.exec();
    win.reset();
    dev.svc->stop();
    return 0;
}

struct FarDev {
    QProcess proc;
    QByteArray got;
    QString name, id, writer, recovery;
    QString key; // the one that opens the locks: its own (0.113.0), or the writer's on it
    FarDev(const QString &tmp, const QString &n) : name(n)
    {
        const QString home = tmp + QLatin1Char('/') + n + QStringLiteral("-home");
        QDir().mkpath(home);
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QStringLiteral("QB_TEST_DEVICE"), n);
        e.insert(QStringLiteral("QB_TEST_DEVICE_HOME"), home);
        e.remove(QStringLiteral("QB_TEST_AWAY"));
        proc.setProcessEnvironment(e);
        proc.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        // (QB_TEST_DEVICE_PROGRAM: this program, built from an earlier version: do the devices that are out there work with the server?)
        proc.start(qEnvironmentVariable("QB_TEST_DEVICE_PROGRAM", QCoreApplication::applicationFilePath()), {tmp});
        next(); // (it is there)
        const QJsonObject o = ask({{QStringLiteral("do"), QStringLiteral("hello")}});
        id = o.value(QStringLiteral("id")).toString();
        writer = o.value(QStringLiteral("writer")).toString();
        recovery = o.value(QStringLiteral("recovery")).toString();
        key = o.value(QStringLiteral("own")).toString(writer);
    }
    ~FarDev()
    {
        proc.closeWriteChannel();
        if (!proc.waitForFinished(15000))
            proc.kill(), proc.waitForFinished(3000);
    }
    QJsonObject next()
    {
        QJsonObject o;
        waitFor([&] {
            got += proc.readAllStandardOutput();
            while (got.contains('\n')) {
                const QByteArray line = got.left(got.indexOf('\n'));
                got.remove(0, line.size() + 1);
                if (line.startsWith("@@")) {
                    o = QJsonDocument::fromJson(line.mid(2)).object();
                    return true;
                }
            }
            return proc.state() == QProcess::NotRunning;
        }, 90000);
        return o;
    }
    QJsonObject ask(const QJsonObject &command)
    {
        proc.write(QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n');
        return next();
    }
    // (a command with pairs of names and values)
    QJsonObject run(const char *what, std::initializer_list<QPair<QString, QJsonValue>> with = {})
    {
        QJsonObject o(with);
        o.insert(QStringLiteral("do"), QLatin1String(what));
        return ask(o);
    }
    bool letIn(Browser &b, Server &s)
    {
        if (b.press("/pair").status != 303)
            return false;
        const QString code = run("pair", {{QStringLiteral("port"), int(s.port)}}).value(QStringLiteral("code")).toString();
        QString shown;
        waitFor([&] {
            static const QRegularExpression re(QStringLiteral("id=\"code\">([0-9 ]+)<"));
            shown = re.match(b.live()).captured(1);
            return !shown.isEmpty();
        }, 3000);
        if (code.isEmpty() || shown != code)
            return false;
        b.press("/pair/yes", {{QStringLiteral("code"), shown}});
        return run("confirm").value(QStringLiteral("ok")).toBool();
    }
    // the server's project comes to this device: the folder, empty when it did not
    QString join(const QString &uuid, int ms = 30000)
    {
        run("fetch");
        QString folder;
        waitFor([&] { return !(folder = run("join", {{QStringLiteral("uuid"), uuid}}).value(QStringLiteral("folder")).toString()).isEmpty(); }, ms);
        return folder;
    }
    QString text(const QString &folder, const QString &doc) { return run("read", {{QStringLiteral("folder"), folder}, {QStringLiteral("doc"), doc}}).value(QStringLiteral("text")).toString(); }
    bool write(const QString &folder, const QString &doc, const QString &text)
    {
        return run("write", {{QStringLiteral("folder"), folder}, {QStringLiteral("doc"), doc}, {QStringLiteral("text"), text}}).value(QStringLiteral("ok")).toBool();
    }
    QJsonObject state(const QString &uuid = QString()) { return run("state", {{QStringLiteral("uuid"), uuid}}); }
};
#endif // QB_NAS_SERVER
