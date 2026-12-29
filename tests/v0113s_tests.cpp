// 0.113.0: projects with keys of their own in Live Sync (collab/KeyAccess.h). Each device is a process of its own, this program once more with a home
// folder and a key store of its own, and they talk to each other as the programs do. Checks:
//   letin    a device that may join gets nothing of the project before somebody lets it in; the question, the answer, a refusal; it opens only this
//            one project; what it writes the others read; a second project stays closed
//   away     the access is taken away: a new key, everything encrypted once more, the others go on; the device that is out reads nothing new
//   road     the host may not decide (as on a NAS): it passes the question on, both devices show the same six digits, once; a host that puts a key of its
//            own in between makes them differ; the rights of somebody else's device
//   words    the six words of the sheet let a new device in, wrong ones do not; a device that was away gets the new key when it comes back
//   askwindow, waitwindow, digits      the same in the program's windows: this process is one of the devices, with its main window
//   ./qb_v0113s_tests /tmp/shots        (QB_V0113S_PART=<letin|away|...>[,...] runs those parts)
#include "nas_fixture.h"

#include "core/collab/Authority.h"
#include "core/collab/HostSession.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/PathClass.h"
#include "core/collab/Reseal.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "ui/AccessAsk.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/ProjectAccess.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/RecoverySheet.h"

#include <QCheckBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QRadioButton>
#include <QSocketNotifier>
#include <QTreeWidget>

#include <initializer_list>
#include <map>
#include <unistd.h>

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

static int deviceMain()
{
    const QString home = qEnvironmentVariable("QB_TEST_DEVICE_HOME"), name = qEnvironmentVariable("QB_TEST_DEVICE");
    Dev dev(home, name);
    Service *s = dev.svc.get();
    KeyAccess *k = s->keyAccess();
    QStringList log;
    QObject::connect(k, &KeyAccess::asked, k, [&](const QString &, const QString &d) { log << QS("asked ") + d; });
    QObject::connect(k, &KeyAccess::decided, k, [&](const QString &, const QString &d, bool ok, const QString &why) { log << QS("decided ") + d + (ok ? QS(" yes") : QS(" no ") + why); });
    QObject::connect(k, &KeyAccess::changed, k, [&](const QString &, bool ok, const QString &why) { log << (ok ? QS("changed yes") : QS("changed no ") + why); });
    QObject::connect(k, &KeyAccess::codeEnded, k, [&](const QString &, const QString &, bool same, const QString &why) { log << (same ? QS("code same") : QS("code no ") + why); });
    QObject::connect(s, &Service::notice, s, [&](const QString &t) { log << QS("notice ") + t; });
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
        if (what == QLatin1String("share"))
            return {{QS("uuid"), s->shareProject(folder, &err)}, {QS("error"), err}};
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
            const Service::Sealing se = s->sealing(uuid);
            RegistryEntry e;
            s->registry()->find(uuid, &e);
            return {{QS("client"), cs ? int(cs->state()) : -1}, {QS("failure"), cs ? cs->failure() : QString()}, {QS("ready"), cs && cs->state() == ClientSession::State::Ready && cs->replicaReady()},
                    {QS("needs"), cs && cs->needsKey()}, {QS("pending"), cs && cs->hasPending()}, {QS("hosting"), s->isHosting(uuid)}, {QS("peers"), h ? h->joinedCount() : 0},
                    {QS("sealed"), se.complete && !se.running}, {QS("sealing"), se.running}, {QS("problem"), se.problem}, {QS("infoOk"), i.ok}, {QS("devices"), devices},
                    {QS("current"), i.current}, {QS("here"), pk::rightWord(i.here)}, {QS("asks"), asks}, {QS("waits"), waits}, {QS("codes"), codes}, {QS("log"), QJsonArray::fromStringList(log)},
                    {QS("role"), e.access.value(device).toString()}, {QS("fileMarker"), crypto::settingsOf(folder).recipients.writer}};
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
            const bool ok = w->write(doc, arg("text"));
            err = w->error;
            return said(ok);
        }
        if (what == QLatin1String("close"))
            wins.clear();
        if (what == QLatin1String("stop")) {
            wins.clear();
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

// ... as the test sees it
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
        e.insert(QS("XDG_DATA_HOME"), home + QS("/data"));
        e.insert(QS("XDG_CONFIG_HOME"), home + QS("/config"));
        e.insert(QS("QB_TEST_KEYSTORE"), QS("file:") + home + QS("/store"));
        proc.setProcessEnvironment(e);
        proc.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        proc.start(QCoreApplication::applicationFilePath(), {tmp});
        next();
        const QJsonObject o = run("hello");
        id = o.value(QS("id")).toString();
        port = o.value(QS("port")).toInt();
    }
    ~Far() { end(); }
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
static bool isIn(Far &d, const QString &uuid, int ms = 20000) { return waitFor([&] { return is(d.state(uuid), "ready"); }, ms); }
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
static void write(Far &d, const QString &folder, const QString &doc, const QString &what)
{
    const QJsonObject o = d.run("write", {{QS("folder"), folder}, {QS("doc"), doc}, {QS("text"), what}});
    check(is(o, "ok"), QS("%1 writes \"%2\"").arg(d.name, what), dump(o));
}

// ================================================================== letin

static void testLetIn(const QString &tmp)
{
    std::printf("== letting a device in\n");
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    check(pairUp(desk, tablet), QS("the two devices are paired"));
    const Shared novel = shared(desk, QS("My Novel")), diary = shared(desk, QS("Diary"));
    const QString copy = join(desk, tablet, novel);
    check(asks(desk, novel.uuid, tablet.id), QS("the tablet joins, and the PC asks its writer"), [&] { return dump(desk.state(novel.uuid)) + dump(tablet.state(novel.uuid)); });
    QJsonObject a = askOf(desk, novel.uuid, tablet.id);
    check(text(a, "name") == QLatin1String("Tablet") && is(a, "paired") && is(a, "there") && !is(a, "removed") && !is(a, "mine"), QS("the question names the device"), dump(a));
    pause(700);
    QJsonObject t = tablet.state(novel.uuid, copy);
    check(is(t, "needs") && !is(t, "ready") && t.value(QS("waits")).toArray().size() == 1, QS("the tablet waits"), dump(t));
    check(!QFileInfo::exists(copy + QS("/project.qbx")) && !QFileInfo::exists(copy + QS("/encryption.json")) && !folderHas(copy, QS("lighthouse")), QS("nothing of the project is on the tablet meanwhile"),
          filesOf(copy).join(QLatin1Char(' ')));

    desk.run("refuse", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}});
    check(waitFor([&] { return tablet.state(novel.uuid).value(QS("waits")).toArray().first().toObject().value(QS("state")).toInt() == KeyAccess::Wait::Refused; }), QS("a no: the tablet says so"),
          [&] { return dump(tablet.state(novel.uuid)); });
    check(askOf(desk, novel.uuid, tablet.id).isEmpty(), QS("... and the question is gone"));
    tablet.run("again", {{QS("uuid"), novel.uuid}});
    pause(500);
    check(askOf(desk, novel.uuid, tablet.id).isEmpty(), QS("asked again at once: the no counts for a while"));

    // (the host starts again: the device asks anew)
    tablet.run("stop");
    desk.run("stop");
    desk.run("start");
    desk.port = desk.run("hello").value(QS("port")).toInt();
    tablet.run("start");
    tablet.port = tablet.run("hello").value(QS("port")).toInt();
    tablet.run("at", {{QS("device"), desk.id}, {QS("port"), desk.port}});
    desk.run("at", {{QS("device"), tablet.id}, {QS("port"), tablet.port}});
    check(asks(desk, novel.uuid, tablet.id, 30000), QS("after a new start of both programs the tablet still waits and asks"), [&] { return dump(tablet.state(novel.uuid)); });
    QJsonObject o = desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(is(o, "ok"), QS("Allow, as one of the writer's own devices"), dump(o));
    check(isIn(tablet, novel.uuid), QS("the tablet has the project by itself"), [&] { return dump(tablet.state(novel.uuid, copy)); });
    check(reads(tablet, copy, novel.doc, QS("lighthouse")), QS("... and reads it"), [&] { return dump(tablet.run("read", {{QS("folder"), copy}, {QS("doc"), novel.doc}})); });
    const QJsonObject d = desk.state(novel.uuid, novel.folder, tablet.id);
    check(d.value(QS("devices")).toObject().value(QS("Tablet")).toString() == pk::rightWord(pk::Right::Own) && d.value(QS("asks")).toArray().isEmpty(), QS("the project's list names it"), dump(d));
    check(tablet.state(novel.uuid).value(QS("waits")).toArray().isEmpty(), QS("it waits no more"));
    write(tablet, copy, novel.doc, QS("Written on the tablet."));
    check(reads(desk, novel.folder, novel.doc, QS("Written on the tablet.")), QS("the PC reads what the tablet wrote"));
    check(!folderHas(copy, QS("Written on")) && !folderHas(novel.folder, QS("Written on")), QS("nothing of it lies unencrypted on either drive"));
    check(sealedOtherwise(novel.folder).isEmpty() && sealedOtherwise(copy).isEmpty(), QS("every file is encrypted to the project's two keys"), (sealedOtherwise(novel.folder) + sealedOtherwise(copy)).join(QLatin1Char(' ')));

    // the other project of the same writer stays closed
    const QString second = join(desk, tablet, diary);
    check(asks(desk, diary.uuid, tablet.id), QS("the second project asks for itself"));
    check(is(askOf(desk, diary.uuid, tablet.id), "mine"), QS("... and says that the device is one of the writer's own already"));
    check(is(tablet.state(diary.uuid), "needs") && !QFileInfo::exists(second + QS("/project.qbx")), QS("without a yes the tablet has nothing of it"));
    // (the files of the second project, brought there by hand: the tablet cannot open them)
    QDir().mkpath(tmp + QS("/stolen"));
    QProcess::execute(QS("cp"), {QS("-r"), diary.folder, tmp + QS("/stolen/Diary.quillbinder")});
    o = tablet.run("read", {{QS("folder"), tmp + QS("/stolen/Diary.quillbinder")}, {QS("doc"), diary.doc}});
    check(text(o, "text").isEmpty() && !text(o, "error").isEmpty(), QS("a copy of the second project's folder does not open on the tablet"), dump(o));

    // the question of a paired device that wants to join: one yes is enough
    Far laptop(tmp, QS("Laptop"));
    check(pairUp(desk, laptop), QS("a laptop is paired"));
    check(is(laptop.run("askjoin", {{QS("device"), desk.id}}), "ok"), QS("it asks for a project (Join a Project...)"));
    pause(700);
    desk.run("answerjoin", {{QS("device"), laptop.id}, {QS("uuid"), novel.uuid}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(isIn(laptop, novel.uuid), QS("one yes: it joins and has access"), [&] { return dump(laptop.state(novel.uuid)) + dump(desk.state(novel.uuid)); });
    check(askOf(desk, novel.uuid, laptop.id).isEmpty(), QS("... without a second question"));
}

// ================================================================== away

static void testAway(const QString &tmp)
{
    std::printf("== taking access away\n");
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet")), laptop(tmp, QS("Laptop"));
    check(pairUp(desk, tablet) && pairUp(desk, laptop), QS("three devices"));
    const Shared novel = shared(desk, QS("My Novel"));
    const QString onTablet = join(desk, tablet, novel), onLaptop = join(desk, laptop, novel);
    for (Far *d : {&tablet, &laptop}) {
        asks(desk, novel.uuid, d->id);
        desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), d->id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
        check(isIn(*d, novel.uuid), d->name + QS(" is in"), [&] { return dump(d->state(novel.uuid)); });
    }
    const QString before = text(desk.state(novel.uuid, novel.folder), "current");
    // the laptop, which does not host, takes the tablet's access away
    QJsonObject o = laptop.run("away", {{QS("uuid"), novel.uuid}, {QS("folder"), onLaptop}, {QS("device"), tablet.id}});
    check(is(o, "ok") && waitFor([&] { return laptop.logged(novel.uuid, QS("changed yes")); }), QS("the laptop takes the tablet's access away; the PC, which hosts, does it"), [&] { return dump(o) + dump(laptop.state(novel.uuid)); });
    check(waitFor([&] { return is(desk.state(novel.uuid), "sealed"); }, 30000) && sealedOtherwise(novel.folder).isEmpty(), QS("every file is encrypted once more, to the new key"),
          [&] { return sealedOtherwise(novel.folder).join(QLatin1Char(' ')) + dump(desk.state(novel.uuid, novel.folder)); });
    QJsonObject d = desk.state(novel.uuid, novel.folder, tablet.id);
    check(text(d, "current") != before && !d.value(QS("devices")).toObject().contains(QS("Tablet")) && d.value(QS("devices")).toObject().size() == 2, QS("a new project key, for the two that stay"), dump(d));
    check(text(d, "role").isEmpty(), QS("the tablet may not join any more either"));
    check(waitFor([&] { const QJsonObject t = tablet.state(novel.uuid); return !is(t, "ready"); }), QS("the tablet's connection ends"), [&] { return dump(tablet.state(novel.uuid)); });
    write(desk, novel.folder, novel.doc, QS("Words after the tablet was taken off."));
    check(reads(laptop, onLaptop, novel.doc, QS("Words after")), QS("the laptop goes on: the new key came by itself"), [&] { return dump(laptop.state(novel.uuid, onLaptop)); });
    write(laptop, onLaptop, novel.doc2, QS("The laptop writes with the new key."));
    check(reads(desk, novel.folder, novel.doc2, QS("with the new key")), QS("... and the PC reads what it writes"));
    check(waitFor([&] { return sealedOtherwise(novel.folder).isEmpty() && sealedOtherwise(onLaptop).isEmpty(); }), QS("nothing is encrypted to the old key any more"),
          [&] { return (sealedOtherwise(novel.folder) + sealedOtherwise(onLaptop)).join(QLatin1Char(' ')); });
    check(!tablet.text(onTablet, novel.doc).contains(QS("Words after")), QS("the tablet has nothing new"));
    QDir().mkpath(tmp + QS("/stolen"));
    QProcess::execute(QS("cp"), {QS("-r"), novel.folder, tmp + QS("/stolen/New.quillbinder")});
    o = tablet.run("read", {{QS("folder"), tmp + QS("/stolen/New.quillbinder")}, {QS("doc"), novel.doc}});
    check(text(o, "text").isEmpty(), QS("the project's new files do not open on the tablet"), dump(o));

    // the writer lets it in again
    desk.run("role", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("role"), QS("editor")}});
    check(waitFor([&] { return !askOf(desk, novel.uuid, tablet.id).isEmpty(); }, 90000), QS("it may join again, and asks"), [&] { return dump(tablet.state(novel.uuid)); });
    check(is(askOf(desk, novel.uuid, tablet.id), "removed"), QS("the question says that its access was taken away before"));
    o = desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    check(is(o, "ok") && isIn(tablet, novel.uuid) && reads(tablet, onTablet, novel.doc, QS("Words after")), QS("let in once more, it reads the project"), [&] { return dump(o) + dump(tablet.state(novel.uuid, onTablet)); });
    o = tablet.run("away", {{QS("uuid"), novel.uuid}, {QS("folder"), onTablet}, {QS("device"), laptop.id}});
    check(!is(o, "ok") && !text(o, "error").isEmpty(), QS("as somebody else's device it can take nobody's access away"), dump(o));
    o = laptop.run("away", {{QS("uuid"), novel.uuid}, {QS("folder"), onLaptop}, {QS("device"), desk.id}});
    check(!is(o, "ok") && text(o, "error").contains(QS("hosts the project")), QS("the device that hosts cannot be taken off before another one hosts"), dump(o));
}

// ================================================================== road

static void testRoad(const QString &tmp)
{
    std::printf("== by way of a host that may not decide\n");
    Far desk(tmp, QS("Desk")), nas(tmp, QS("NAS")), tablet(tmp, QS("Tablet")), other(tmp, QS("Friend"));
    check(pairUp(desk, nas) && pairUp(nas, tablet) && pairUp(nas, other), QS("the PC, the tablet, and a friend are paired with the server and not with each other"));
    const Shared novel = shared(desk, QS("My Novel"));
    const QString onNas = join(desk, nas, novel);
    asks(desk, novel.uuid, nas.id);
    desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), nas.id}, {QS("right"), pk::rightWord(pk::Right::Server)}});
    check(isIn(nas, novel.uuid), QS("the server has access"), [&] { return dump(nas.state(novel.uuid)); });
    check(waitFor([&] { return is(desk.run("transfer", {{QS("uuid"), novel.uuid}, {QS("device"), nas.id}}), "ok"); }, 15000), QS("it hosts the project from now on"));
    check(waitFor([&] { return is(nas.state(novel.uuid), "hosting") && is(desk.state(novel.uuid), "ready"); }, 30000), QS("the PC is one of its devices"), [&] { return dump(nas.state(novel.uuid)) + dump(desk.state(novel.uuid)); });
    const QString onDesk = novel.folder;

    const QString onTablet = join(nas, tablet, novel);
    check(asks(desk, novel.uuid, tablet.id), QS("the tablet's question reaches the PC"), [&] { return dump(nas.state(novel.uuid)) + dump(tablet.state(novel.uuid)); });
    check(nas.state(novel.uuid).value(QS("asks")).toArray().isEmpty(), QS("the server itself is asked nothing"));
    check(!is(askOf(desk, novel.uuid, tablet.id), "paired"), QS("the PC does not know the tablet yet"));
    QJsonObject o = nas.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(!is(o, "ok"), QS("the server cannot let it in"), dump(o));

    const auto digits = [&](Far &d) { return d.state(novel.uuid).value(QS("codes")).toArray().first().toObject(); };
    o = desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(is(o, "ok") && waitFor([&] { return !digits(desk).isEmpty() && !digits(tablet).isEmpty(); }), QS("Allow: both show six digits"), [&] { return dump(o) + dump(desk.state(novel.uuid)) + dump(tablet.state(novel.uuid)); });
    const QString there = text(digits(desk), "code"), here = text(digits(tablet), "code");
    check(there.size() == 7 && there == here, QS("... the same ones"), there + QS(" / ") + here);
    check(text(digits(tablet), "name") == QLatin1String("Desk"), QS("the tablet names the PC"), dump(digits(tablet)));
    // the first time somebody says that they differ
    tablet.run("digits", {{QS("uuid"), novel.uuid}, {QS("device"), desk.id}, {QS("same"), false}});
    check(waitFor([&] { return desk.logged(novel.uuid, QS("code no")); }) && is(tablet.state(novel.uuid), "needs"), QS("\"They differ\" on one side: nobody is let in"), [&] { return dump(desk.state(novel.uuid)); });
    desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    waitFor([&] { return !digits(desk).isEmpty() && !digits(tablet).isEmpty(); });
    check(text(digits(desk), "code") != there, QS("once more: other digits"));
    desk.run("digits", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("same"), true}});
    pause(300);
    check(is(tablet.state(novel.uuid), "needs"), QS("a yes on the PC alone is not enough"));
    tablet.run("digits", {{QS("uuid"), novel.uuid}, {QS("device"), desk.id}, {QS("same"), true}});
    check(isIn(tablet, novel.uuid) && reads(tablet, onTablet, novel.doc, QS("lighthouse")), QS("both say yes: the tablet is in"), [&] { return dump(desk.state(novel.uuid)) + dump(tablet.state(novel.uuid, onTablet)); });
    write(tablet, onTablet, novel.doc, QS("From the road."));
    check(reads(desk, onDesk, novel.doc, QS("From the road.")) && reads(nas, onNas, novel.doc, QS("From the road.")), QS("what it writes reaches the server and the PC"));

    // somebody else's device, let in by the tablet; the two are not paired either
    const QString onOther = join(nas, other, novel);
    check(asks(desk, novel.uuid, other.id) && asks(tablet, novel.uuid, other.id), QS("the next question goes to both of the writer's devices"));
    o = tablet.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), other.id}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    check(waitFor([&] { return !digits(tablet).isEmpty() && !digits(other).isEmpty(); }) && text(digits(tablet), "code") == text(digits(other), "code"), QS("the tablet answers it: digits again, these two have never met"), dump(o));
    tablet.run("digits", {{QS("uuid"), novel.uuid}, {QS("device"), other.id}, {QS("same"), true}});
    other.run("digits", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("same"), true}});
    check(isIn(other, novel.uuid) && reads(other, onOther, novel.doc, QS("From the road.")), QS("the friend reads the project"), [&] { return dump(other.state(novel.uuid, onOther)); });
    check(waitFor([&] { return askOf(desk, novel.uuid, other.id).isEmpty(); }), QS("the PC's question is over with it"));
    o = other.run("right", {{QS("uuid"), novel.uuid}, {QS("folder"), onOther}, {QS("device"), other.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(!is(o, "ok"), QS("the friend's device cannot make itself one of the writer's own"), dump(o));
    for (const char *kind : {"own", "other"}) {
        o = other.run("forge", {{QS("uuid"), novel.uuid}, {QS("folder"), onOther}, {QS("device"), tablet.id}, {QS("kind"), QLatin1String(kind)}});
        check(is(o, "ok") && waitFor([&] { return other.logged(novel.uuid, QS("changed no")); }), QS("... nor by sending files that nobody signed (%1): the server refuses them").arg(QLatin1String(kind)), [&] { return dump(o) + dump(other.state(novel.uuid)); });
    }
    QJsonObject d = nas.state(novel.uuid, onNas);
    check(d.value(QS("devices")).toObject().size() == 4 && d.value(QS("devices")).toObject().value(QS("Friend")).toString() == pk::rightWord(pk::Right::Reader), QS("the list is what it was"), dump(d));

    // the permission to let in others
    o = desk.run("right", {{QS("uuid"), novel.uuid}, {QS("folder"), onDesk}, {QS("device"), other.id}, {QS("right"), pk::rightWord(pk::Right::LetsIn)}});
    check(is(o, "ok") && waitFor([&] { return other.state(novel.uuid, onOther).value(QS("here")).toString() == pk::rightWord(pk::Right::LetsIn); }), QS("the PC gives the friend the permission to let in others"), [&] { return dump(o) + dump(other.state(novel.uuid, onOther)); });
    Far more(tmp, QS("Reader"));
    check(pairUp(nas, more) && pairUp(other, more), QS("one more device, which the friend knows"));
    const QString onMore = join(nas, more, novel);
    check(asks(other, novel.uuid, more.id), QS("now the friend is asked, too"));
    o = other.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), more.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(!is(o, "ok"), QS("the friend can make nobody one of the writer's own"), dump(o));
    o = other.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), more.id}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    check(is(o, "ok") && isIn(more, novel.uuid) && reads(more, onMore, novel.doc, QS("From the road.")), QS("... and lets it in without digits, the two are paired"), [&] { return dump(o) + dump(more.state(novel.uuid)); });
}

// ================================================================== words

static void testWords(const QString &tmp)
{
    std::printf("== the six words on a new device\n");
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet")), laptop(tmp, QS("Laptop"));
    check(pairUp(desk, tablet) && pairUp(desk, laptop), QS("three devices"));
    const Shared novel = shared(desk, QS("My Novel")), diary = shared(desk, QS("Diary"));
    const QString copy = join(desk, tablet, novel), onLaptop = join(desk, laptop, novel);
    asks(desk, novel.uuid, laptop.id);
    desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), laptop.id}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    check(isIn(laptop, novel.uuid), QS("the laptop is in, as somebody else's"));
    check(waitFor([&] { return is(tablet.state(novel.uuid), "needs"); }), QS("the tablet waits; nobody answers"));
    const QString sheet = tablet.state(novel.uuid).value(QS("waits")).toArray().first().toObject().value(QS("sheet")).toString();
    check(sheet.size() == 9, QS("it names the sheet with the words"), sheet);
    QJsonObject o = tablet.run("words", {{QS("uuid"), novel.uuid}, {QS("words"), diary.words}});
    check(!is(o, "ok") && !text(o, "error").isEmpty() && is(tablet.state(novel.uuid), "needs"), QS("the words of another project are refused"), dump(o));
    o = tablet.run("words", {{QS("uuid"), novel.uuid}, {QS("words"), novel.words.toUpper()}});
    check(is(o, "ok") && isIn(tablet, novel.uuid) && reads(tablet, copy, novel.doc, QS("lighthouse")), QS("the right ones let it in"), [&] { return dump(o) + dump(tablet.state(novel.uuid)) + dump(desk.state(novel.uuid)); });
    check(desk.state(novel.uuid, novel.folder).value(QS("devices")).toObject().value(QS("Tablet")).toString() == pk::rightWord(pk::Right::Own) && askOf(desk, novel.uuid, tablet.id).isEmpty(),
          QS("... as one of the writer's own, and the PC's question is over"), [&] { return dump(desk.state(novel.uuid, novel.folder)); });
    check(!QFileInfo::exists(tablet.home + QS("/Tablet/waiting/") + novel.uuid), QS("nothing is left of what the words were tried on"));

    std::printf("== a device that was away while the key was changed\n");
    tablet.run("stop");
    o = desk.run("away", {{QS("uuid"), novel.uuid}, {QS("folder"), novel.folder}, {QS("device"), laptop.id}});
    check(is(o, "ok") && waitFor([&] { return is(desk.state(novel.uuid), "sealed"); }, 30000), QS("the laptop's access is taken away while the tablet is off"), dump(o));
    write(desk, novel.folder, novel.doc, QS("Meanwhile, with a new key."));
    tablet.run("start");
    tablet.run("at", {{QS("device"), desk.id}, {QS("port"), desk.port}});
    check(isIn(tablet, novel.uuid, 40000) && reads(tablet, copy, novel.doc, QS("Meanwhile")), QS("the tablet comes back and reads what was written with the new key"), [&] { return dump(tablet.state(novel.uuid, copy)); });
    write(tablet, copy, novel.doc2, QS("The tablet again."));
    check(reads(desk, novel.folder, novel.doc2, QS("The tablet again.")) && waitFor([&] { return sealedOtherwise(novel.folder).isEmpty(); }), QS("... and writes with it"),
          [&] { return sealedOtherwise(novel.folder).join(QLatin1Char(' ')); });
}

// ================================================================== the windows

template <class T> static T *top(const char *name)
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && w->objectName() == QLatin1String(name))
            return qobject_cast<T *>(w);
    for (QWidget *w : QApplication::allWidgets()) // (a child of the main window is a window of its own as well)
        if (w->isWindow() && w->isVisible() && w->objectName() == QLatin1String(name))
            return qobject_cast<T *>(w);
    return nullptr;
}
template <class T> static T *in(QWidget *w, const char *name) { return w ? w->findChild<T *>(QLatin1String(name)) : nullptr; }
static void click(QWidget *w, const char *name)
{
    if (auto *b = in<QAbstractButton>(w, name); b && b->isVisible() && b->isEnabled())
        b->click();
    else
        check(false, QS("(the button %1 can be pressed)").arg(QLatin1String(name)));
}
static bool shows(QWidget *w, const char *name) { auto *x = in<QWidget>(w, name); return x && x->isVisible(); }
static QString says(QWidget *w, const char *name) { auto *l = in<QLabel>(w, name); return l ? l->text() : QString(); }
static void shot(QWidget *w, const QString &name)
{
    if (w)
        w->grab().save(outDir + QS("/v0113s-") + name + QS(".png"));
}
// this program as a device with a window
struct Here {
    Dev dev;
    livesync::ServiceControl ctl;
    MainWindow *w;
    KeyAccess *keys;
    Here(const QString &tmp, const QString &name) : dev(tmp, name), ctl(dev.svc.get()), keys(dev.svc->keyAccess())
    {
        livesync::setLiveSyncControl(&ctl);
        ui::setInProcessLiveSyncService(dev.svc.get());
        w = new MainWindow;
        w->resize(1100, 700);
        w->show();
        waitFor([&] { return w->findChild<livesync::LiveSyncUi *>() != nullptr; }, 2000);
    }
    ~Here()
    {
        w->closeProject();
        delete w;
        ui::setInProcessLiveSyncService(nullptr);
        livesync::setLiveSyncControl(nullptr);
    }
    bool pair(Far &far)
    {
        QString err;
        dev.svc->openPairing(&err);
        dev.code.clear();
        dev.answered = dev.paired = false;
        if (!is(far.run("pair", {{QS("port"), int(dev.svc->port())}}), "ok") || !waitFor([&] { return !dev.code.isEmpty(); }))
            return false;
        const bool same = text(far.run("code"), "code") == dev.code;
        dev.svc->confirmPairing(true);
        const bool ok = is(far.run("confirm"), "ok") && waitFor([&] { return dev.answered; }) && dev.paired;
        dev.svc->setPeerAddress(far.id, QS("127.0.0.1"), quint16(far.port));
        far.run("at", {{QS("device"), dev.id->deviceId()}, {QS("port"), int(dev.svc->port())}});
        return same && ok;
    }
    QAction *menu(const char *name) { return w->findChild<QAction *>(QLatin1String(name)); }
};

// the one who lets in: the question, the list of devices, new words
static void testAskWindow(const QString &tmp)
{
    std::printf("== the windows of the device that lets in\n");
    Here desk(tmp, QS("Desk"));
    Far tablet(tmp, QS("Tablet"));
    check(desk.pair(tablet), QS("this program and a tablet are paired"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
    QString err;
    check(made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set), QS("(an encrypted project)"), made.error + err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err);
    check(!uuid.isEmpty() && desk.w->openProject(m.folder + QS("/My Novel.qbx")) && desk.w->project()->isFollower(), QS("it is shared, and open in the window"), err);
    check(!desk.menu("lsAccess")->isVisible(), QS("no question, no entry in the menu"));

    // Join a Project... on the tablet: one yes for both
    tablet.run("askjoin", {{QS("device"), desk.dev.id->deviceId()}});
    waitFor([&] { return top<QDialog>("accessAskDialog") != nullptr; });
    QPointer<QDialog> join = top<QDialog>("accessAskDialog");
    check(join && shows(join, "whoseOwn") && shows(join, "whoseOther") && !in<QPushButton>(join, "accessAskEditor")->isEnabled(), QS("the tablet asks to join: the question asks whose device it is, too"));
    in<QRadioButton>(join, "whoseOther")->setChecked(true);
    check(in<QCheckBox>(join, "whoseLetsIn")->isEnabled() && in<QPushButton>(join, "accessAskEditor")->isEnabled(), QS("... and somebody else's may get the permission to let in others"));
    shot(join, QS("join"));
    click(join, "accessAskRefuse");
    check(waitFor([&] { return !join || !join->isVisible(); }), QS("(no)"));

    desk.dev.svc->setAccess(uuid, tablet.id, Role::Editor);
    const QString copy = text(tablet.run("join", {{QS("device"), desk.dev.id->deviceId()}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    waitFor([&] { return top<QDialog>("keyAsk") != nullptr; });
    QPointer<QDialog> d = top<QDialog>("keyAsk");
    check(d && says(d, "keyAskText").contains(QS("\"Tablet\"")) && says(d, "keyAskText").contains(QS("\"My Novel\"")) && !d->isModal(), QS("the question comes up by itself and names the device and the project"));
    if (!d)
        return;
    check(!in<QPushButton>(d, "keyAskAllow")->isEnabled() && !in<QRadioButton>(d, "whoseOwn")->isChecked() && !in<QRadioButton>(d, "whoseOther")->isChecked(), QS("nobody is let in before the writer says whose device it is"));
    shot(d, QS("ask"));
    click(d, "keyAskLater");
    check(waitFor([&] { return !top<QDialog>("keyAsk"); }) && desk.menu("lsAccess")->isVisible() && desk.menu("lsAccess")->isEnabled(), QS("Later: the question stays in the menu of the Live Sync button"));
    desk.menu("lsAccess")->trigger();
    d = top<QDialog>("keyAsk");
    check(d, QS("... and comes up again from there"));
    in<QRadioButton>(d, "whoseOwn")->setChecked(true);
    check(!in<QCheckBox>(d, "whoseLetsIn")->isEnabled(), QS("(one of the writer's own may let in others anyway)"));
    click(d, "keyAskAllow");
    check(isIn(tablet, uuid) && reads(tablet, copy, m.ch1, QS("lighthouse")), QS("Allow: the tablet has the project"), [&] { return dump(tablet.state(uuid)); });
    check(waitFor([&] { return !top<QDialog>("keyAsk"); }) && !desk.menu("lsAccess")->isVisible(), QS("the question is gone"));

    std::printf("== the list of devices of a shared project\n");
    Far friendly(tmp, QS("Friend"));
    check(desk.pair(friendly), QS("a friend's device is paired"));
    desk.dev.svc->setAccess(uuid, friendly.id, Role::Editor);
    const QString third = text(friendly.run("join", {{QS("device"), desk.dev.id->deviceId()}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    waitFor([&] { return top<QDialog>("keyAsk") != nullptr; });
    top<QDialog>("keyAsk")->close();
    bool looked = false;
    QTimer::singleShot(300, qApp, [&] {
        QDialog *list = top<QDialog>("projectAccess");
        looked = list && shows(list, "accessAnswer") && says(list, "accessWaiting").contains(QS("Friend")) && in<QTreeWidget>(list, "accessList")->topLevelItemCount() == 2;
        shot(list, QS("devices-waiting"));
        click(list, "accessAnswer");
    });
    accessui::run(desk.w);
    check(looked, QS("the list shows both devices, and that the friend's one waits"));
    waitFor([&] { return top<QDialog>("keyAsk") != nullptr; });
    d = top<QDialog>("keyAsk");
    check(d, QS("Answer... shows its question"));
    in<QRadioButton>(d, "whoseOther")->setChecked(true);
    click(d, "keyAskAllow");
    check(isIn(friendly, uuid), QS("the friend's device is in"));
    const auto select = [](QWidget *list, const QString &name) {
        auto *t = in<QTreeWidget>(list, "accessList");
        for (int i = 0; i < t->topLevelItemCount(); ++i)
            if (t->topLevelItem(i)->text(0) == name) {
                t->setCurrentItem(t->topLevelItem(i));
                return true;
            }
        return false;
    };
    looked = false;
    bool removed = false;
    QTimer::singleShot(300, qApp, [&] {
        QDialog *list = top<QDialog>("projectAccess");
        looked = select(list, QS("Friend")) && in<QCheckBox>(list, "accessLetsIn")->isEnabled();
        in<QCheckBox>(list, "accessLetsIn")->click();
        looked = looked && waitFor([&] { return friendly.state(uuid, third).value(QS("here")).toString() == pk::rightWord(pk::Right::LetsIn); });
        shot(list, QS("devices"));
        QTimer::singleShot(200, qApp, [&] {
            if (auto *box = top<QMessageBox>("accessRemoveAsk"))
                for (QAbstractButton *b : box->buttons())
                    if (box->buttonRole(b) == QMessageBox::AcceptRole) {
                        removed = true;
                        b->click();
                        return;
                    }
        });
        select(list, QS("Friend"));
        click(list, "accessRemove");
    });
    const QString key = pk::read(m.folder).current;
    accessui::run(desk.w);
    check(looked, QS("May let in others: the friend's device has the permission"));
    check(removed && waitFor([&] { return !pk::read(m.folder).byDevice(friendly.id); }) && pk::read(m.folder).current != key, QS("Remove...: it is out, and the project has a new key"));
    check(desk.w->project() && desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("lighthouse")), QS("the project stays open in the window meanwhile"));
    check(waitFor([&] { const auto se = desk.dev.svc->sealing(uuid); return se.complete && !se.running; }, 30000) && sealedOtherwise(m.folder).isEmpty(), QS("everything is encrypted to the new key"), [&] { return sealedOtherwise(m.folder).join(QLatin1Char(' ')); });
    tablet.run("write", {{QS("folder"), copy}, {QS("doc"), m.ch2}, {QS("text"), QS("The tablet goes on.")}});
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("goes on")); }), QS("the tablet goes on, and the window shows what it writes"));

    std::printf("== new recovery words for a shared project\n");
    sheetui::Sheet sheet;
    sheetui::hooks().confirm = [&](const sheetui::Sheet &x) {
        sheet = x;
        return true;
    };
    const QString before = pk::read(m.folder).sheet;
    check(ui::newRecoveryWords(desk.w, &err) && !sheet.words.isEmpty() && sheet.replaces == before, QS("New Recovery Words... works while the project is shared"), err);
    check(waitFor([&] { const pk::Kept k = pk::keptOf(made.set); return k.sheet == sheet.number && !k.confirmed.isEmpty(); }) && pk::read(m.folder).sheet == sheet.number, QS("the new sheet counts"));
    check(waitFor([&] { const auto se = desk.dev.svc->sealing(uuid); return se.complete && !se.running; }, 30000) && sealedOtherwise(m.folder).isEmpty(), QS("everything is encrypted to the new recovery key"));
    check(waitFor([&] { return tablet.state(uuid, copy).value(QS("current")).toString() == pk::read(m.folder).current; }) && reads(tablet, copy, m.ch1, QS("lighthouse")), QS("the tablet still reads the project"));
    desk.dev.svc->setAccess(uuid, friendly.id, Role::Editor);
    check(waitFor([&] { return is(friendly.state(uuid), "needs"); }, 90000), QS("the friend's device waits once more"), [&] { return dump(friendly.state(uuid)); });
    check(!is(friendly.run("words", {{QS("uuid"), uuid}, {QS("words"), made.words}}), "ok"), QS("the old words let nobody in any more"));
    const QJsonObject o = friendly.run("words", {{QS("uuid"), uuid}, {QS("words"), sheet.words}});
    check(is(o, "ok") && isIn(friendly, uuid), QS("the new ones do"), [&] { return dump(o) + dump(friendly.state(uuid)); });
}

// the one who waits
static void testWaitWindow(const QString &tmp)
{
    std::printf("== the window of the device that waits\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("this program and a PC are paired"));
    const Shared novel = shared(desk, QS("My Novel")), diary = shared(desk, QS("Diary"));
    for (const Shared &p : {novel, diary})
        desk.run("role", {{QS("uuid"), p.uuid}, {QS("device"), tablet.dev.id->deviceId()}, {QS("role"), QS("editor")}});
    // Join a Project..., as the writer does it
    tablet.menu("lsJoinProject")->setEnabled(true);
    tablet.menu("lsJoinProject")->trigger();
    auto *join = top<livesync::JoinDialog>("joinDialog");
    auto *tree = in<QTreeWidget>(join, "joinTree");
    const auto pick = [&](const QString &title) {
        return waitFor([&] {

            for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->text(0) == title) {
                    tree->setCurrentItem(tree->topLevelItem(i));
                    return true;
                }
            return false;
        });
    };
    check(pick(novel.title), QS("the Join window lists the project"));
    click(join, "joinButton");
    waitFor([&] { return top<QDialog>("keyWait") != nullptr; });
    QPointer<QDialog> d = top<QDialog>("keyWait");
    check(d && says(d, "keyWaitText").contains(QS("\"My Novel\" is encrypted with a key of its own")) && shows(d, "keyWaitWords") && !shows(d, "keyWaitAgain"), QS("a window says what this device waits for"), d ? says(d, "keyWaitText") : QString());
    check(waitFor([&] { return says(join, "joinNote").contains(QS("Waiting for one of")); }), QS("... and so does the Join window"), says(join, "joinNote"));
    shot(d, QS("wait"));
    desk.run("refuse", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.dev.id->deviceId()}});
    check(waitFor([&] { return d && says(d, "keyWaitText").contains(QS("answered with no")); }) && shows(d, "keyWaitAgain"), QS("a no is shown, with Ask Again"));
    shot(d, QS("wait-refused"));
    // the words
    int asked = 0;
    sheetui::hooks().words = [&](const QString &number) {
        check(number.size() == 9, QS("the box for the words names the sheet"), number);
        return ++asked == 1 ? diary.words : asked == 2 ? novel.words : QString();
    };
    click(d, "keyWaitWords");
    check(d && d->isVisible() && shows(d, "keyWaitWords"), QS("(the first time wrong ones)"));
    click(d, "keyWaitWords");
    check(asked == 2, QS("the words of another project are refused, the right ones are taken"), QString::number(asked));
    check(waitFor([&] { return tablet.w->project() && tablet.w->project()->title() == QLatin1String("My Novel"); }, 30000), QS("the project comes and opens by itself"));
    check(waitFor([&] { return !top<QDialog>("keyWait") && !top<QDialog>("joinDialog"); }), QS("both windows are gone"));
    check(!pk::keptOf(crypto::settingsOf(tablet.w->project()->folderPath()).keySet).set.isEmpty(), QS("the project is in this device's list of encrypted projects"));

    // closed while it waits: the project comes all the same
    tablet.menu("lsJoinProject")->setEnabled(true);
    tablet.menu("lsJoinProject")->trigger();
    join = top<livesync::JoinDialog>("joinDialog");
    tree = in<QTreeWidget>(join, "joinTree");
    pick(diary.title);
    click(join, "joinButton");
    check(waitFor([&] { return top<QDialog>("keyWait") != nullptr; }), QS("the second project asks, too"));
    join->close();
    check(asks(desk, diary.uuid, tablet.dev.id->deviceId()), QS("(the question is there)"));
    desk.run("letin", {{QS("uuid"), diary.uuid}, {QS("device"), tablet.dev.id->deviceId()}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    d = top<QDialog>("keyWait");
    check(d && waitFor([&] { return d && shows(d, "keyWaitOpen"); }, 30000), QS("the Join window is closed meanwhile: this one offers to open the project"), d ? says(d, "keyWaitText") : QString());
    shot(d, QS("wait-there"));
    click(d, "keyWaitOpen");
    check(waitFor([&] { return tablet.w->project() && tablet.w->project()->title() == QLatin1String("Diary"); }, 15000), QS("Open the Project opens it"));
}

// the six digits in the windows of both sides, over a server
static void testDigitsWindow(const QString &tmp)
{
    std::printf("== the six digits\n");
    Here desk(tmp, QS("Desk"));
    Far nas(tmp, QS("NAS")), tablet(tmp, QS("Tablet"));
    check(desk.pair(nas) && pairUp(nas, tablet), QS("this program and a tablet know the server, and not each other"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
    QString err;
    pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err);
    desk.dev.svc->setAccess(uuid, nas.id, Role::Editor);
    desk.keys->expect(uuid, nas.id, pk::Right::Server);
    nas.run("join", {{QS("device"), desk.dev.id->deviceId()}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}});
    check(isIn(nas, uuid) && waitFor([&] { return desk.dev.svc->transferHosting(uuid, nas.id, &err); }, 15000) && waitFor([&] { return is(nas.state(uuid), "hosting") && desk.keys->canChange(uuid); }, 30000),
          QS("the server hosts the project"), err);
    nas.run("role", {{QS("uuid"), uuid}, {QS("device"), tablet.id}, {QS("role"), QS("editor")}});
    tablet.run("join", {{QS("device"), nas.id}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), nas.port}});
    check(waitFor([&] { return top<QDialog>("keyAsk") != nullptr; }, 20000), QS("the question comes from the server"));
    QPointer<QDialog> d = top<QDialog>("keyAsk");
    if (!d)
        return;
    in<QRadioButton>(d, "whoseOwn")->setChecked(true);
    click(d, "keyAskAllow");
    check(waitFor([&] { return d && shows(d, "digitsCode"); }), QS("Allow: six digits, because the two have never met"));
    const auto other = [&] { return tablet.state(uuid).value(QS("codes")).toArray().first().toObject().value(QS("code")).toString(); };
    waitFor([&] { return !other().isEmpty(); });
    check(says(d, "digitsCode") == other() && other().size() == 7, QS("the same as on the tablet"), says(d, "digitsCode") + QS(" / ") + other());
    shot(d, QS("digits"));
    click(d, "digitsDiffer");
    check(waitFor([&] { return d && says(d, "keyAskNote").contains(QS("Nobody was let in")); }) && shows(d, "keyAskAllow"), QS("They Differ: nobody is let in, and it can be tried again"), says(d, "keyAskNote"));
    shot(d, QS("digits-differ"));
    click(d, "keyAskAllow");
    waitFor([&] { return d && shows(d, "digitsCode") && !other().isEmpty(); });
    click(d, "digitsSame");
    check(says(d, "digitsText").contains(QS("other device, too")), QS("Codes Match waits for the other side"));
    tablet.run("digits", {{QS("uuid"), uuid}, {QS("device"), desk.dev.id->deviceId()}, {QS("same"), true}});
    check(isIn(tablet, uuid) && waitFor([&] { return !d || !d->isVisible(); }), QS("both: the tablet is in, the window is gone"), [&] { return dump(tablet.state(uuid)); });
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool far = qEnvironmentVariableIsSet("QB_TEST_DEVICE");
    if (!far) {
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("HOME", home.path().toUtf8());
        qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
    }
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if (far)
        return deviceMain();
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available()) {
        std::printf("this build has no encryption\n0 failure(s)\n");
        return 0;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0113S_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("letin"), testLetIn}, {QS("away"), testAway}, {QS("road"), testRoad}, {QS("words"), testWords}, {QS("askwindow"), testAskWindow}, {QS("waitwindow"), testWaitWindow}, {QS("digits"), testDigitsWindow}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed, %d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
