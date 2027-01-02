#pragma once
// What the suites of the projects with keys of their own share (0.113.0): devices as processes of their own, each with its own key ring, key store and home
// folder, and what they do with a shared project. main() hands over to keyDeviceMain() when QB_TEST_DEVICE is set. (Out of v0113s_tests.cpp.)
#include "nas_fixture.h"
#include "qbtest_child.h"
#include "test_program.h"

#include "core/Backup.h"
#include "core/collab/Authority.h"
#include "core/collab/HostSession.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/PathClass.h"
#include "core/collab/Reseal.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/RevisionMarks.h"
#include "core/crypto/Vault.h"
#include "import/ScrivenerFormat.h"

#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>

#include <initializer_list>
#include <map>
#include <unistd.h>
#include <QtCore/qcoreapplication_platform.h>

namespace pk = crypto::projectkeys;
#define QS(x) QStringLiteral(x)

static pk::Right rightOf(const QString &w)
{
    for (pk::Right r : {pk::Right::Reader, pk::Right::LetsIn, pk::Right::Own, pk::Right::Server})
        if (pk::rightWord(r) == w)
            return r;
    return pk::Right::None;
}

// ================================================================== a device

static int keyDeviceMain()
{
    const QString home = qEnvironmentVariable("QB_TEST_DEVICE_HOME"), name = qEnvironmentVariable("QB_TEST_DEVICE");
    // (a device that is started again is the same one: its identity lies in its home and its key store, as the program has it)
    Dev dev(home, name, net::DeviceIdentity::loadOrCreate(home + QS("/identity"), crypto::KeyStore::system()));
    Service *s = dev.svc.get();
    KeyAccess *k = s->keyAccess();
    QStringList log;
    QObject::connect(k, &KeyAccess::asked, k, [&](const QString &, const QString &d) { log << QS("asked ") + d; });
    QObject::connect(k, &KeyAccess::decided, k, [&](const QString &, const QString &d, bool ok, const QString &why) { log << QS("decided ") + d + (ok ? QS(" yes") : QS(" no ") + why); });
    QObject::connect(k, &KeyAccess::changed, k, [&](const QString &, bool ok, const QString &why) { log << (ok ? QS("changed yes") : QS("changed no ") + why); });
    QObject::connect(k, &KeyAccess::codeEnded, k, [&](const QString &, const QString &, bool same, const QString &why) { log << (same ? QS("code same") : QS("code no ") + why); });
    QObject::connect(s, &Service::notice, s, [&](const QString &t) { log << QS("notice ") + t; });
    QObject::connect(s, &Service::vaultAsked, s, [&, s](const QString &server, const QString &, const QString &kind, const QString &) {
        log << QS("server ") + kind;
        if (kind == QLatin1String("change")) // (0.115.0: other locks need a yes)
            s->answerVault(server, kind, true);
    });
    std::map<QString, std::unique_ptr<Win>> wins;
    const auto answer = [&](const QJsonObject &c) -> QJsonObject {
        const auto arg = [&](const char *n) { return c.value(QLatin1String(n)).toString(); };
        const QString what = arg("do"), folder = arg("folder"), doc = arg("doc"), uuid = arg("uuid"), device = arg("device");
        QString err;
        const auto said = [&](bool ok) { return QJsonObject{{QS("ok"), ok}, {QS("error"), err}}; };
        if (what == QLatin1String("hello"))
            return {{QS("id"), dev.id->deviceId()}, {QS("port"), int(s->port())}};
        if (what == QLatin1String("window"))
            return said(s->openPairing(&err));
        if (what == QLatin1String("pair")) {
            dev.code.clear();
            dev.answered = dev.paired = false;
            s->pairWith(QS("127.0.0.1"), quint16(c.value(QS("port")).toInt()));
            return said(waitFor([&] { return !dev.code.isEmpty(); }));
        }
        if (what == QLatin1String("code"))
            return {{QS("code"), dev.code}};
        if (what == QLatin1String("confirm")) {
            s->confirmPairing(true);
            return said(waitFor([&] { return dev.answered; }) && dev.paired);
        }
        if (what == QLatin1String("at"))
            s->setPeerAddress(device, QS("127.0.0.1"), quint16(c.value(QS("port")).toInt()));
        if (what == QLatin1String("make")) { // a project, encrypted with keys of its own
            const Made m = makeProject(home + QS("/mine"), arg("name"));
            const pk::Created made = pk::create(QS("K7T2M"), arg("name"));
            err = made.error;
            const bool ok = made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set);
            return {{QS("ok"), ok}, {QS("folder"), m.folder}, {QS("doc"), m.ch1}, {QS("doc2"), m.ch2}, {QS("words"), made.words}, {QS("error"), err}};
        }
        if (what == QLatin1String("plain")) { // a project without encryption
            const Made m = makeProject(home + QS("/mine"), arg("name"));
            return {{QS("ok"), !m.folder.isEmpty()}, {QS("folder"), m.folder}, {QS("doc"), m.ch1}, {QS("doc2"), m.ch2}};
        }
        if (what == QLatin1String("old")) { // a project as before 0.113: encrypted with the writer's keys, which this device gets now
            static const crypto::Recipients r = [] {
                crypto::KeyRing &ring = crypto::KeyRing::device();
                crypto::Recipients n{ring.createKey(QS("Quillbinder key"), "the writer's passphrase"), ring.createKey(QS("Quillbinder recovery key"), "the recovery words"), {}};
                ring.removeKey(n.recovery, true);
                ring.unlockToSign(n.writer, "the writer's passphrase");
                ring.save(crypto::KeyRing::deviceDir());
                crypto::keyfolder::setRoles(crypto::keyfolder::Roles{n.writer, n.recovery});
                return n;
            }();
            const Made m = makeProject(home + QS("/mine"), arg("name"));
            const bool ok = crypto::encryptFolder(m.folder, r, {}, &err);
            return {{QS("ok"), ok}, {QS("folder"), m.folder}, {QS("doc"), m.ch1}, {QS("doc2"), m.ch2}, {QS("error"), err}};
        }
        if (what == QLatin1String("usb")) { // the writer's keys of before 0.113, brought here on a USB stick
            QFile f(arg("file"));
            f.open(QIODevice::ReadOnly);
            crypto::KeyRing &ring = crypto::KeyRing::device();
            const crypto::ImportReport r = ring.importKeys(f.readAll());
            for (const QString &x : r.imported)
                if (ring.hasSecret(x)) {
                    const QByteArray pass = arg("passphrase").toUtf8();
                    const bool ok = ring.unlock(x, pass) == crypto::Error::None && crypto::KeyStore::system().write(crypto::KeyStore::passphraseEntry(x), pass) == crypto::KeyStore::Status::Ok;
                    ring.save(crypto::KeyRing::deviceDir());
                    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{x, QString()});
                    return said(ok);
                }
            return said(false);
        }
        // ---- a Quillbinder server
        if (what == QLatin1String("fetch"))
            s->fetchRemoteProjects();
        if (what == QLatin1String("server")) {
            const Service::VaultInfo v = s->vaultOf(dev.serverId());
            QJsonObject remote;
            for (const Service::RemoteProject &r : s->remoteProjects())
                remote.insert(r.uuid, r.title);
            return {{QS("id"), dev.serverId()}, {QS("peer"), v.peer}, {QS("open"), v.open}, {QS("ticked"), v.ticked}, {QS("remote"), remote}, {QS("own"), pk::deviceKey().fingerprint},
                    {QS("refusal"), folder.isEmpty() ? 0 : int(PutOnServer::refusal(*s, folder, dev.serverId()))}, {QS("log"), QJsonArray::fromStringList(log)}};
        }
        if (what == QLatin1String("put")) {
            const bool ok = putOn(dev, folder, &err);
            RegistryEntry e;
            s->registry()->findByFolder(folder, &e);
            return {{QS("ok"), ok}, {QS("uuid"), e.uuid}, {QS("error"), err}};
        }
        if (what == QLatin1String("take")) { // joins a project that is offered
            for (const Service::RemoteProject &r : s->remoteProjects())
                if (r.uuid == uuid)
                    return {{QS("folder"), s->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &err)}, {QS("error"), err}};
            return said(false);
        }
        if (what == QLatin1String("answer"))
            s->answerVault(dev.serverId(), arg("kind"), c.value(QS("allow")).toBool());
        if (what == QLatin1String("elsewhere"))
            c.value(QS("on")).toBool() ? qputenv("QB_TEST_AWAY", "1") : qunsetenv("QB_TEST_AWAY");
        if (what == QLatin1String("share"))
            return {{QS("uuid"), s->shareProject(folder, &err)}, {QS("error"), err}};
        if (what == QLatin1String("earlier")) { // what an earlier sharing left in the folder (0.114.0)
            const Service::EarlierSharing e = s->earlierSharing(folder);
            return {{QS("there"), e.there}, {QS("locked"), e.locked}, {QS("paired"), e.paired}, {QS("sameName"), e.sameName}, {QS("host"), e.hostId}, {QS("name"), e.hostName}, {QS("last"), double(e.last.toMSecsSinceEpoch())}};
        }
        if (what == QLatin1String("aside")) // "It Is Not Shared Any More"
            return said(s->putEarlierSharingAside(folder, &err));
        if (what == QLatin1String("role"))
            s->setAccess(uuid, device, arg("role") == QLatin1String("editor") ? Role::Editor : arg("role") == QLatin1String("reader") ? Role::Reader : Role::None);
        if (what == QLatin1String("join"))
            return {{QS("folder"), s->joinProject(device, uuid, arg("title"), QS("127.0.0.1"), quint16(c.value(QS("port")).toInt()), &err)}, {QS("error"), err}};
        if (what == QLatin1String("askjoin"))
            return said(s->askToJoin(device, &err));
        if (what == QLatin1String("answerjoin"))
            s->answerAccessAsk(device, uuid, Role::Editor, rightOf(arg("right")));
        if (what == QLatin1String("state")) {
            const ClientSession *cs = s->clientSession(uuid);
            const HostSession *h = s->hostSession(uuid);
            const pk::Info i = folder.isEmpty() ? pk::Info() : pk::read(folder);
            QJsonObject devices;
            for (const pk::Device &d : i.devices)
                devices.insert(d.card.name, pk::rightWord(d.right));
            QJsonArray asks, waits, codes;
            for (const KeyAccess::Ask &a : k->asks())
                asks.append(QJsonObject{{QS("uuid"), a.uuid}, {QS("device"), a.device}, {QS("name"), a.name}, {QS("paired"), a.paired}, {QS("there"), a.there}, {QS("removed"), a.removed}, {QS("mine"), a.mine}});
            for (const KeyAccess::Wait &w : k->waits())
                waits.append(QJsonObject{{QS("uuid"), w.uuid}, {QS("state"), int(w.state)}, {QS("text"), w.text}, {QS("sheet"), w.sheet}});
            for (const KeyAccess::Code &x : k->codes())
                codes.append(QJsonObject{{QS("device"), x.device}, {QS("name"), x.name}, {QS("code"), x.code}, {QS("asked"), x.asked}});
            QJsonArray questions;
            for (const Conflict &q : s->questions(uuid))
                questions.append(q.path + QS(": standing ") + q.standing.device.left(4) + QLatin1Char(' ') + QString::number(q.standing.at) + QS(", other ") + q.other.device.left(4) + QLatin1Char(' ') + QString::number(q.other.at));
            const Service::Sealing se = s->sealing(uuid);
            RegistryEntry e;
            s->registry()->find(uuid, &e);
            return {{QS("client"), cs ? int(cs->state()) : -1}, {QS("failure"), cs ? cs->failure() : QString()}, {QS("ready"), cs && cs->state() == ClientSession::State::Ready && cs->replicaReady()},
                    {QS("needs"), cs && cs->needsKey()}, {QS("pending"), cs && cs->hasPending()}, {QS("hosting"), s->isHosting(uuid)}, {QS("peers"), h ? h->joinedCount() : 0},
                    {QS("sealed"), se.complete && !se.running}, {QS("sealing"), se.running}, {QS("problem"), se.problem}, {QS("infoOk"), i.ok}, {QS("devices"), devices},
                    {QS("current"), i.current}, {QS("here"), pk::rightWord(i.here)}, {QS("asks"), asks}, {QS("waits"), waits}, {QS("codes"), codes}, {QS("questions"), questions}, {QS("log"), QJsonArray::fromStringList(log)},
                    {QS("role"), e.access.value(device).toString()}, {QS("trouble"), s->statusModel()->project(uuid).problemText}, {QS("fileMarker"), crypto::settingsOf(folder).recipients.writer}};
        }
        if (what == QLatin1String("letin"))
            return said(k->letIn(uuid, device, rightOf(arg("right")), &err));
        if (what == QLatin1String("refuse"))
            k->refuse(uuid, device);
        if (what == QLatin1String("again"))
            k->askAgain(uuid);
        if (what == QLatin1String("digits"))
            k->answerCode(uuid, device, c.value(QS("same")).toBool());
        if (what == QLatin1String("words"))
            return said(k->typeWords(uuid, arg("words"), &err));
        if (what == QLatin1String("away") || what == QLatin1String("right")) {
            const pk::Info i = pk::read(folder);
            const pk::Device *d = i.byDevice(device);
            if (!d)
                return {{QS("ok"), false}, {QS("error"), QS("no such device")}};
            const QString f = d->card.fingerprint;
            return said(what == QLatin1String("away") ? k->takeAway(uuid, {f}, &err) : k->setRight(uuid, f, rightOf(arg("right")), &err));
        }
        if (what == QLatin1String("openwords")) { // the project is opened with the six words of its sheet
            const pk::Opened o = pk::openWithWords(folder, arg("words"));
            err = o.error;
            return said(o.ok && pk::writeFiles(folder, o.files, &err));
        }
        if (what == QLatin1String("copy")) { // Export > Quillbinder Project (as File > Save As): the copy gets keys of its own (ui::ownKeysForCopy)
            auto p = Project::open(folder, &err);
            auto copy = p ? scrivener::copyAsQuillbinder(p.get(), home + QS("/mine"), arg("name"), &err) : nullptr;
            const QString to = copy ? copy->folderPath() : QString();
            copy.reset();
            const pk::Created made = pk::create(QS("M4N8P"), arg("name"));
            const bool ok = !to.isEmpty() && made.ok && crypto::changeKeys(to, made.recipients, made.files, {}, &err, made.set);
            return {{QS("ok"), ok}, {QS("folder"), to}, {QS("error"), err}};
        }
        if (what == QLatin1String("restore")) { // Back Up To..., and Restore From Backup...
            auto p = Project::open(folder, &err);
            QString zip, file;
            const bool made = p && backup::backupProject(p.get(), home + QS("/backups"), 0, &zip, &err);
            p.reset();
            const bool ok = made && !backup::restore(zip, home + QS("/restored"), &file, &err).isEmpty();
            return {{QS("ok"), ok}, {QS("folder"), QFileInfo(file).absolutePath()}, {QS("error"), err}};
        }
        if (what == QLatin1String("newwords")) { // New Recovery Words...
            const pk::Changed made = pk::newWords(folder, &err);
            if (!made.ok)
                return said(false);
            const bool ok = k->put(uuid, made.files, &made.recipients, &err);
            return {{QS("ok"), ok}, {QS("words"), made.words}, {QS("sheet"), made.sheet}, {QS("error"), err}};
        }
        if (what == QLatin1String("late")) { // Live Sync does not come to taking this device's access after a project was changed over
            c.value(QS("on")).toBool() ? qputenv("QB_TEST_KEYS_LATE", "1") : qunsetenv("QB_TEST_KEYS_LATE");
            return {{QS("ok"), true}};
        }
        if (what == QLatin1String("handback")) { // how long the first device in the list has to be there before it hosts again
            const int ms = c.value(QS("ms")).toInt();
            ms > 0 ? qputenv("QB_TEST_HANDBACK_MS", QByteArray::number(ms)) : qunsetenv("QB_TEST_HANDBACK_MS");
            return {{QS("ok"), true}};
        }
        if (what == QLatin1String("transfer"))
            return said(s->transferHosting(uuid, device, &err));
        if (what == QLatin1String("read")) {
            const auto p = Project::open(folder, &err);
            return {{QS("text"), p ? p->docs()->text(doc)->toPlainText() : QString()}, {QS("error"), err}};
        }
        if (what == QLatin1String("write")) {
            std::unique_ptr<Win> &w = wins[folder];
            if (!w) {
                w = std::make_unique<Win>();
                if (!w->open(*s, folder)) {
                    err = w->error;
                    wins.erase(folder);
                    return said(false);
                }
            }
            // (a hosting that moves to another device just then gives no document out for a moment: the writer types on, and the program asks again)
            bool ok = false;
            for (int i = 0; i < 4 && !ok; ++i) {
                w->error.clear();
                ok = w->write(doc, arg("text"));
                if (!w->error.contains(QLatin1String("HOST_BUSY")))
                    break;
            }
            err = w->error;
            return said(ok);
        }
        if (what == QLatin1String("mark") || what == QLatin1String("unmark")) { // (0.116.0) a mark of the revision pass, made or removed in a window there
            std::unique_ptr<Win> &w = wins[folder];
            if (!w) {
                w = std::make_unique<Win>();
                if (!w->open(*s, folder)) {
                    err = w->error;
                    wins.erase(folder);
                    return said(false);
                }
            }
            revision::Marks *marks = w->project->revisionMarks();
            marks->readAgain();
            QString id = arg("id");
            if (what == QLatin1String("unmark")) {
                marks->remove({id});
            } else {
                const QString all = w->project->docs()->plainText(doc), words = arg("text");
                const int at = int(all.indexOf(words));
                revision::Mark m;
                m.document = doc;
                m.note = arg("note");
                m.at = revision::anchorAt(all, at, at + int(words.size()));
                if (!id.isEmpty())
                    marks->change(id, [&](revision::Mark &x) { x.note = m.note; }, QS("Note"));
                else if (at >= 0)
                    id = marks->add({m}).value(0);
            }
            const bool ok = !id.isEmpty() && marks->flush(&err);
            w->client->follower()->capture().flush();
            return {{QS("ok"), ok}, {QS("id"), id}, {QS("error"), err}};
        }
        if (what == QLatin1String("close") || what == QLatin1String("stop")) {
            bool ok = true;
            for (auto &w : wins)
                ok = w.second->close(&err) && ok;
            wins.clear();
            if (what == QLatin1String("close"))
                return said(ok);
            s->stop();
        }
        if (what == QLatin1String("start"))
            return said(s->start(&err));
        if (what == QLatin1String("forge")) { // a device that sends the host what it has no right to
            pk::Files files;
            const pk::Info i = pk::read(folder);
            const pk::Device *d = i.byDevice(device);
            const QString kind = arg("kind");
            QByteArray own = pk::accessFile(folder, pk::deviceKey().fingerprint);
            if (kind == QLatin1String("own")) // more rights for itself
                own.replace("\"right\": \"" + pk::rightWord(i.here).toLatin1() + '"', "\"right\": \"" + pk::rightWord(pk::Right::Own).toLatin1() + '"');
            const QString rel = pk::deviceFileName(kind == QLatin1String("other") && d ? d->card.fingerprint : pk::deviceKey().fingerprint);
            const QByteArray content = kind == QLatin1String("other") ? QByteArray() : own; // (or: somebody else's file goes)
            files.insert(rel, content);
            files.insert(QS("keys/copy/") + rel.mid(5), content);
            const crypto::Recipients marker{i.current, i.recovery, {}};
            return said(k->put(uuid, files, kind == QLatin1String("marker") ? &marker : nullptr, &err));
        }
        return said(true);
    };
    std::printf("@@{}\n");
    std::fflush(stdout);
    QByteArray got;
    bool busy = false;
    QEventLoop loop;
    QSocketNotifier ready(0, QSocketNotifier::Read);
    bool over = false;
    QObject::connect(&ready, &QSocketNotifier::activated, &loop, [&] {
        char piece[4096];
        const ssize_t n = ::read(0, piece, sizeof(piece));
        if (n <= 0) {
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
    wins.clear();
    s->stop();
    return 0;
}

// (Android) the second process that was started last has the screen: this one, when it has windows of its own, comes in front again. The others go on
// behind it (tests/android/TestPackage.cmake; the test's script switches the freezer of cached apps off).
static void hereInFront()
{
    const QWidgetList all = QApplication::topLevelWidgets();
    if (std::none_of(all.begin(), all.end(), [](const QWidget *w) { return w->isVisible(); }))
        return;
    pause(300);
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ChildActivity", "toFront", "(Landroid/app/Activity;)Z", activity.object());
    if (!waitFor([] { return QGuiApplication::applicationState() == Qt::ApplicationActive; }))
        std::printf("      (this program did not come in front again)\n");
    pause(500);
}

// ... as the test sees it. (Android: a second process of the test app, behind its launcher: tests/android/childrun.h. There are four of them at a time.)
struct Far {
    QProcess proc;
    QByteArray got;
    QString name, id, home;
    int port = 0;
    Far(const QString &tmp, const QString &n) : name(n), home(tmp + QLatin1Char('/') + n + QS("-home"))
    {
        QDir().mkpath(home + QS("/data"));
        QDir().mkpath(home + QS("/config"));
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert(QS("QB_TEST_DEVICE"), n);
        e.insert(QS("QB_TEST_DEVICE_HOME"), home);
        e.insert(QS("HOME"), home);
        qbtest::setDataHome(e, home + QS("/data"));
        e.insert(QS("XDG_CONFIG_HOME"), home + QS("/config"));
        e.insert(QS("QB_TEST_KEYSTORE"), QS("file:") + home + QS("/store"));
        proc.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        e.insert(QS("QB_CHILD_STDIN"), QS("1"));
        proc.setProcessEnvironment(e);
        proc.setProgram(qbtest::selfProgram());
        proc.setArguments(qbtest::selfArgs({tmp}));
        start();
    }
    ~Far() { end(); }
    void start()
    {
        got.clear();
        proc.start();
        next();
        const QJsonObject o = run("hello");
        id = o.value(QS("id")).toString();
        port = o.value(QS("port")).toInt();
        hereInFront();
    }
    void again() // the program ends and is started once more: what it knows is what lies on its drive and in its key store
    {
        end();
        start();
    }
    void end()
    {
        proc.closeWriteChannel();
        if (proc.state() != QProcess::NotRunning && !proc.waitForFinished(15000))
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
                if (qEnvironmentVariableIsSet("QB_TEST_LOUD"))
                    std::printf("      [%s] %s\n", qPrintable(name), line.constData());
            }
            return proc.state() == QProcess::NotRunning;
        }, 90000);
        return o;
    }
    QJsonObject run(const char *what, std::initializer_list<QPair<QString, QJsonValue>> with = {})
    {
        QJsonObject o(with);
        o.insert(QS("do"), QLatin1String(what));
        proc.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
        return next();
    }
    QJsonObject state(const QString &uuid, const QString &folder = QString(), const QString &device = QString())
    {
        return run("state", {{QS("uuid"), uuid}, {QS("folder"), folder}, {QS("device"), device}});
    }
    QString text(const QString &folder, const QString &doc) { return run("read", {{QS("folder"), folder}, {QS("doc"), doc}}).value(QS("text")).toString(); }
    bool logged(const QString &uuid, const QString &begin)
    {
        const QJsonArray l = state(uuid).value(QS("log")).toArray();
        return std::any_of(l.begin(), l.end(), [&](const QJsonValue &v) { return v.toString().startsWith(begin); });
    }
};
static bool is(const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toBool(); }
static QString text(const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toString(); }
static QString dump(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

static bool pairUp(Far &host, Far &guest)
{
    if (!is(host.run("window"), "ok") || !is(guest.run("pair", {{QS("port"), host.port}}), "ok"))
        return false;
    QString a, b;
    waitFor([&] { return !(a = text(host.run("code"), "code")).isEmpty(); });
    b = text(guest.run("code"), "code");
    if (a.isEmpty() || a != b)
        return false;
    host.proc.write("{\"do\":\"confirm\"}\n");
    const bool ok = is(guest.run("confirm"), "ok");
    const bool there = is(host.next(), "ok");
    host.run("at", {{QS("device"), guest.id}, {QS("port"), guest.port}});
    guest.run("at", {{QS("device"), host.id}, {QS("port"), host.port}});
    return ok && there;
}

struct Shared {
    QString folder, doc, doc2, uuid, words, title;
};
static Shared shared(Far &d, const QString &name)
{
    const QJsonObject m = d.run("make", {{QS("name"), name}});
    Shared p{text(m, "folder"), text(m, "doc"), text(m, "doc2"), {}, text(m, "words"), name};
    const QJsonObject s = d.run("share", {{QS("folder"), p.folder}});
    p.uuid = text(s, "uuid");
    check(is(m, "ok") && !p.uuid.isEmpty(), QS("%1: \"%2\" is encrypted with keys of its own, and shared").arg(d.name, name), dump(m) + dump(s));
    return p;
}
// gives the role and joins; the folder of the copy
static QString join(Far &host, Far &d, const Shared &p)
{
    host.run("role", {{QS("uuid"), p.uuid}, {QS("device"), d.id}, {QS("role"), QS("editor")}});
    return text(d.run("join", {{QS("device"), host.id}, {QS("uuid"), p.uuid}, {QS("title"), p.title}, {QS("port"), host.port}}), "folder");
}
static QJsonObject askOf(Far &d, const QString &uuid, const QString &device)
{
    for (const QJsonValue &v : d.state(uuid).value(QS("asks")).toArray())
        if (v.toObject().value(QS("device")).toString() == device && v.toObject().value(QS("uuid")).toString() == uuid)
            return v.toObject();
    return {};
}
static bool asks(Far &d, const QString &uuid, const QString &device, int ms = 10000) { return waitFor([&] { return !askOf(d, uuid, device).isEmpty(); }, ms); }
// (ready, and not read-only: a device that was let in kept the mark "needs a key" when the host's word came at the wrong moment)
static bool isIn(Far &d, const QString &uuid, int ms = 20000) { return waitFor([&] { const QJsonObject o = d.state(uuid); return is(o, "ready") && !is(o, "needs"); }, ms); }
static bool reads(Far &d, const QString &folder, const QString &doc, const QString &what, int ms = 15000)
{
    return waitFor([&] { return d.text(folder, doc).contains(what); }, ms);
}
static QStringList filesOf(const QString &folder)
{
    QStringList l;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        l << it.next().mid(folder.size() + 1);
    return l;
}
// the encrypted files of the project that another key than `writer` opens as well, or that this one does not open
static QStringList sealedOtherwise(const QString &folder)
{
    const crypto::Recipients r = crypto::settingsOf(folder).recipients;
    QStringList first, l;
    // (which key ids belong to the two keys: those of the project file, which is always written anew)
    first = crypto::messageKeyIds(folder + QLatin1Char('/') + QDir(folder).entryList({QS("*.qbx")}, QDir::Files).value(0));
    first.sort();
    if (first.size() != 2)
        l << QS("(the project file has %1 keys)").arg(first.size());
    for (const QString &f : filesOf(folder)) {
        // (what belongs to this device alone, as its spare copy of the project file, stays as it is until it is written the next time: it never leaves it)
        const PathKind kind = classify(f).kind;
        if (kind == PathKind::DeviceLocal || kind == PathKind::Internal || kind == PathKind::Marker || f.startsWith(QLatin1String("livesync")))
            continue;
        QStringList ids = crypto::messageKeyIds(folder + QLatin1Char('/') + f);
        ids.sort();
        if (!ids.isEmpty() && ids != first)
            l << f;
    }
    return l;
}
static void copyTree(const QString &from, const QString &to)
{
    for (const QString &f : filesOf(from)) {
        QDir().mkpath(QFileInfo(to + QLatin1Char('/') + f).path());
        check(QFile::copy(from + QLatin1Char('/') + f, to + QLatin1Char('/') + f), QS("(%1 is copied)").arg(f));
    }
}
static void write(Far &d, const QString &folder, const QString &doc, const QString &what)
{
    const QJsonObject o = d.run("write", {{QS("folder"), folder}, {QS("doc"), doc}, {QS("text"), what}});
    check(is(o, "ok"), QS("%1 writes \"%2\"").arg(d.name, what), dump(o));
}
// a file as a sync program writes it, a document's text file, and how many questions a project has (out of v0113n_tests.cpp)
static int questionsOf(const QString &folder) { return int(QDir(folder + QS("/conflicts")).entryList({QS("*.json")}, QDir::Files).size()); }
static bool putFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush() && f.setFileTime(QDateTime::currentDateTime().addSecs(-7200), QFileDevice::FileModificationTime);
}
static QString fileOf(const QString &folder, const QString &doc) { return folder + QS("/content/") + doc + QS("/text.md"); }
