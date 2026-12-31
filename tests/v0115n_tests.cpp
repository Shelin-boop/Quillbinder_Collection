// 0.115.0: other locks for the encrypted projects on Quillbinder Server need a yes on one of the devices that they allow so far. Checks:
//   yes      the page's password alone changes nothing: a device of a stranger that is let in and ticked there gets nothing; a no, a yes, the button that takes
//            the question back, which devices are asked and what they are told
//   ends     what ends the question without a yes: time, a stop of the server, locks that close, other choices, a device that was removed meanwhile
//   over     no allowed device is left: the projects and their locks are set aside whole, new locks, the projects go to the server again; from open and from
//            closed locks; a project that no device has any more comes back out of its backup
//   old      devices with an earlier version (only with QB_V0115N_OLD: qb_v0112n_tests of that version, which is then a device of this test)
//   keys     a tablet that joined a project before the locks named it: its copy lacks the public parts of the owner's keys, and it goes on in that copy as soon
//            as it may, instead of being taken out and joining once more
//   windows  the question in the program, in English and German
//   xvfb-run -a ./qb_v0115n_tests /tmp/shots        (QB_V0115N_PART=<yes|ends|...>[,...] runs those parts)
#include "v0115_home.h"

#include "core/PathSafety.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/ServerLocks.h"
#include "ui/LiveSyncServiceControl.h"

#include <QTest>

#ifdef QB_NAS_SERVER
// ================================================================== the yes and the no

static void testYes(const QString &tmp)
{
    std::printf("== the page's password alone changes no locks\n");
    Home h(tmp);
    check(h.choose({h.id()}) && h.done() && h.changes.asked.isEmpty(), QS("the first locks are set up without a question"), [&] { return h.says(); });
    check(h.put(), QS("an encrypted project is on the server"), [&] { return h.err; });
    h.b.get("/");
    check(h.b.get("/locks").text().contains(QLatin1String("A change needs a yes")), QS("the page of the locks says that a change needs a yes"));
    // somebody who knows the page's password: a device of theirs is let in, and ticked
    FarDev thief(tmp, QS("Stranger"));
    thief.run("changes", {{QS("say"), QS("yes")}});
    check(thief.letIn(h.b, h.s), QS("(somebody with the page's password lets a device of theirs in)"));
    const QByteArray before = h.box();
    check(h.choose({h.id(), thief.id}) && h.asks(), QS("... and ticks it: the page asks for a yes on an allowed device"), [&] { return h.says(); });
    check(h.b.live().contains(QLatin1String("<li>Desk: ")) && h.b.live().contains(QLatin1String("New devices that could open the locks then: Stranger")) && !h.b.live().contains(QLatin1String("<li>Tablet: ")),
          QS("... and says which devices can give it, and what is new"), [&] { return h.b.live(); });
    check(h.f.live().contains(QLatin1String("id=\"change\"")), QS("... on the page of the locks, too"), [&] { return h.f.live(); });
    check(waitFor([&] { return h.changes.asked.size() == 1; }, 20000), QS("the PC is asked"), [&] { return h.says(); });
    {
        const auto c = serverlocks::LockChange::fromJson(h.changes.asked.at(0).toObject());
        check(c.added == QStringList{QS("Stranger")} && c.devices == QStringList{QS("Desk")} && c.removed.isEmpty() && c.locks == QStringList{QS("devices")}, QS("... and told what would change"), [&] { return h.says(); });
    }
    check(waitFor([&] { return h.b.live().contains(QLatin1String("<li>Desk: asks you, on its screen")); }), QS("... the page says that the PC asks"), [&] { return h.b.live(); });
    h.keepPage(QS("asks"));
    h.keepPage(QS("asks-locks"), "/locks");
    check(!h.sees(thief, 5000) && askedOf(thief).isEmpty() && askedOf(h.tablet).isEmpty(), QS("a device without a tick so far is not asked, and gets nothing"));
    check(h.box() == before && pageSays(h.b) == QLatin1String("open"), QS("nothing is changed before the answer, and the locks are open"));
    h.desk.svc->answerVault(h.server, QS("change"), false);
    check(waitFor([&] { return h.f.live().contains(QLatin1String("&quot;Desk&quot; said no")); }), QS("a no: the page says who said it"), [&] { return h.f.live(); });
    check(h.b.live().contains(QLatin1String("Somebody wanted to change the locks")) && h.b.live().contains(QLatin1String("set another one")), QS("... and whoever looks at it later learns of it"), [&] { return h.b.live(); });
    check(h.logged("The change of the locks was refused on \"Desk\""), QS("... the log, too"), [&] { return h.s.log; });
    check(h.box() == before && !h.b.live().contains(QLatin1String("id=\"change\"")) && !h.sees(thief, 3000), QS("... and nothing was changed"), [&] { return h.says(); });

    std::printf("== the question is taken back\n");
    check(h.choose({h.id(), h.tablet.id}) && h.asks() && waitFor([&] { return h.changes.asked.size() == 2; }, 20000), QS("a new choice is a new question, also after a no"), [&] { return h.says(); });
    const int over = h.changes.over;
    check(h.b.press("/locks/change/stop").status == 303 && waitFor([&] { return h.changes.over == over + 1; }, 20000), QS("Do Not Change the Locks: the window on the PC goes"), [&] { return h.says(); });
    h.desk.svc->answerVault(h.server, QS("change"), true); // (a yes that comes too late)
    pause(1000);
    check(h.box() == before && !h.b.live().contains(QLatin1String("id=\"change\"")), QS("... and a yes that comes after it changes nothing"), [&] { return h.says(); });

    std::printf("== a yes\n");
    check(h.choose({h.id(), h.tablet.id}) && waitFor([&] { return h.changes.asked.size() == 3; }, 20000), QS("the tablet is ticked"), [&] { return h.says(); });
    h.desk.svc->answerVault(h.server, QS("change"), true);
    check(h.done() && h.box() != before, QS("the PC says yes: the locks are changed"), [&] { return h.says(); });
    check(h.logged("The change of the locks was allowed on \"Desk\""), QS("... and the log says who said it"), [&] { return h.s.log; });
    const QString folder = h.sees(h.tablet, 60000) ? h.tablet.join(h.uuid) : QString();
    check(waitFor([&] { return h.tablet.text(folder, h.m.ch1) == QLatin1String("The lighthouse keeper counted the ships."); }, 30000), QS("the tablet has the project"), [&] { return h.says(); });

    std::printf("== every allowed device can say it, and the first yes counts\n");
    // (the last change was a long time ago for the PC: its question is over)
    check(h.choose({h.tablet.id}) && waitFor([&] { return h.changes.asked.size() == 4 && askedOf(h.tablet).size() == 1; }, 30000), QS("both allowed devices are asked"), [&] { return h.says(); });
    {
        const auto c = serverlocks::LockChange::fromJson(askedOf(h.tablet).at(0).toObject());
        check(c.removed == QStringList{QS("Desk")} && c.devices == QStringList{QS("Tablet")} && c.added.isEmpty(), QS("... and told that the PC could not open them any more"), [&] { return h.says(); });
    }
    const int overNow = h.changes.over;
    h.tablet.run("answer", {{QS("kind"), QS("change")}, {QS("allow"), true}});
    check(h.done(), QS("the tablet says yes: the locks are changed"), [&] { return h.says(); });
    check(waitFor([&] { return h.changes.over == overNow + 1; }, 20000), QS("... and the window on the PC goes by itself"), [&] { return h.says(); });
    h.desk.svc->stop();
    check(h.s.stop() >= 0 && h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000), QS("after a start the tablet opens them alone"), [&] { return h.says(); });
}

// ================================================================== what ends the question

static void testEnds(const QString &tmp)
{
    std::printf("== nobody answers\n");
    Home h(tmp, {{QS("QB_TEST_NAS_ASK_MS"), QS("6000")}});
    const QString keyFile = tmp + QS("/quillbinder-key.txt"), address = QS("test:") + keyFile;
    check(h.choose({h.id()}), QS("(the page)"));
    const QByteArray made = h.f.post("/locks/keyfile").body;
    const auto putKey = [&] {
        QFile k(keyFile);
        k.open(QIODevice::WriteOnly);
        k.write(made);
    };
    putKey();
    check(h.done() && h.put(), QS("the locks and a project on the server"), [&] { return h.says(); });
    const QByteArray before = h.box();
    check(h.choose({h.id(), h.tablet.id}, address) && h.asks() && waitFor([&] { return h.changes.asked.size() == 1; }), QS("another lock and a new device: the PC is asked"), [&] { return h.says(); });
    {
        const auto c = serverlocks::LockChange::fromJson(h.changes.asked.at(0).toObject());
        check(c.locks == QStringList({QS("devices"), QS("file")}) && c.added == QStringList{QS("Tablet")}, QS("... it is told the kinds of the locks"), [&] { return h.says(); });
    }
    check(waitFor([&] { return h.f.live().contains(QLatin1String("None of the allowed devices has said yes in time")); }, 20000) && h.box() == before, QS("after a while without an answer nothing was changed, and the page says so"),
          [&] { return h.says(); });
    check(waitFor([&] { return h.changes.over == 1; }), QS("... and the window on the PC goes"));

    std::printf("== the server stops while it asks\n");
    check(h.choose({h.id(), h.tablet.id}, address) && waitFor([&] { return h.changes.asked.size() == 2; }), QS("the PC is asked"), [&] { return h.says(); });
    check(h.s.stop() >= 0 && h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000), QS("the server starts again"), [&] { return h.says(); });
    check(h.box() == before && !h.b.live().contains(QLatin1String("id=\"change\"")) && waitFor([&] { return h.changes.over == 2; }, 30000), QS("... the question is over, and nothing was changed"), [&] { return h.says(); });

    std::printf("== the allowed device is removed while it is asked\n");
    check(h.choose({h.id(), h.tablet.id}, address) && waitFor([&] { return h.changes.asked.size() == 3; }), QS("the PC is asked"), [&] { return h.says(); });
    h.desk.svc->answerVault(h.server, QS("change"), true);
    check(h.done() && h.box() != before, QS("(it says yes)"), [&] { return h.says(); });
    const QByteArray two = h.box();
    check(waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }) && h.choose({h.tablet.id}, address) && waitFor([&] { return h.changes.asked.size() == 4 && askedOf(h.tablet).size() == 1; }, 30000), QS("the tablet alone, from now on"), [&] { return h.says(); });
    h.b.press("/device/remove", {{QS("device"), h.tablet.id}});
    check(waitFor([&] { return !h.b.live().contains(QLatin1String("<h3>Tablet")); }), QS("the tablet is removed from the server meanwhile"), [&] { return h.b.live(); });
    h.desk.svc->answerVault(h.server, QS("change"), true);
    check(waitFor([&] { return !h.b.live().contains(QLatin1String("id=\"change\"")); }) && h.box() == two, QS("... a yes does not make locks that no device can open"), [&] { return h.says(); });

    std::printf("== the locks close while the server asks\n");
    check(h.choose({h.id()}, address) && waitFor([&] { return h.changes.asked.size() == 5; }, 30000), QS("the PC is asked"), [&] { return h.says(); });
    QFile::remove(keyFile);
    check(waitFor([&] { return pageSays(h.b) == QLatin1String("closed"); }, 20000) && !h.b.live().contains(QLatin1String("id=\"change\"")) && h.box() == two, QS("the key file is gone for too long: the locks close, and nothing was changed"), [&] { return h.says(); });
    h.desk.svc->answerVault(h.server, QS("change"), true);
    pause(1000);
    check(h.box() == two, QS("... also with a yes that comes now"));
    putKey();
    check(waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 30000), QS("the key file is back: they open as before"), [&] { return h.says(); });
}

// ================================================================== no allowed device is left

static void testOver(const QString &tmp, bool closed)
{
    std::printf("== no allowed device is left (%s)\n", closed ? "the locks are closed" : "the locks are open");
    Home h(tmp);
    check(h.choose({h.tablet.id}) && h.done(), QS("the tablet alone is ticked"), [&] { return h.says(); });
    // (its project is the writer's of the tablet)
    const QJsonObject made = h.tablet.run("make", {{QS("name"), QS("Old Harbor")}});
    const QString folder = made.value(QS("folder")).toString(), doc = made.value(QS("doc")).toString();
    QString uuid;
    check(waitFor([&] { return h.tablet.state().value(QS("open")).toBool(); }, 20000) && !(uuid = h.tablet.run("put", {{QS("folder"), folder}}).value(QS("uuid")).toString()).isEmpty() && waitFor([&] { return !h.copy(uuid).isEmpty(); }, 30000),
          QS("a project of the tablet is on the server"), [&] { return h.says(); });
    h.b.press("/project/backup", {{QS("project"), uuid}});
    check(waitFor([&] { return QDirIterator(h.s.backups, {QS("*.gpg")}, QDir::Files, QDirIterator::Subdirectories).hasNext() && h.b.live().contains(QLatin1String("Last backup: 2")); }, 30000), QS("... with a backup"), [&] { return h.says(); });
    h.tablet.run("stop"); // (it is lost)
    if (closed) {
        check(h.s.stop() >= 0 && h.start() && !waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 4000), QS("the tablet is gone, and the server starts anew: it stays closed"), [&] { return h.says(); });
    } else {
        h.b.press("/device/remove", {{QS("device"), h.tablet.id}});
        check(waitFor([&] { return !h.b.live().contains(QLatin1String("<h3>Tablet")); }, 20000), QS("the tablet is gone, and is removed from the server"), [&] { return h.b.live(); });
        check(h.choose({h.id()}) && waitFor([&] { return h.f.live().contains(QLatin1String("none of them is paired with this server any more")); }), QS("other locks: nobody is there who could say yes, and the page says what helps"), [&] { return h.says(); });
    }
    const QMap<QString, QByteArray> before = [&] {
        QMap<QString, QByteArray> l;
        const QString root = h.s.data + QS("/encrypted/projects");
        for (QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next();
            if (f.contains(QLatin1String("/content/")))
                l.insert(f.mid(root.size()), readAll(f));
        }
        return l;
    }();
    const QByteArray box = h.box();
    h.b.get("/");
    h.keepPage(closed ? QS("over-closed") : QS("over"));
    check(h.b.live().contains(QLatin1String("id=\"startover\"")) && h.b.live().contains(QLatin1String("Nothing is deleted")), QS("the page offers to set the projects aside"), [&] { return h.b.live(); });
    check(h.b.press("/locks/startover").status == 303 && waitFor([&] { return pageSays(h.b).isEmpty() && h.b.live().contains(QLatin1String("Set Up Locks...")); }, 30000), QS("they are set aside: the server has no locks"), [&] { return h.says(); });
    const QStringList aside = QDir(h.s.data).entryList({QS("encrypted 2*")}, QDir::Dirs);
    h.keepPage(closed ? QS("aside-closed") : QS("aside"));
    check(aside.size() == 1 && h.b.live().contains(aside.value(0)) && h.b.live().contains(QLatin1String("whole and still encrypted")), QS("... the page names the folder"), [&] { return aside.join(QLatin1Char('|')) + h.b.live(); });
    const QString there = h.s.data + QLatin1Char('/') + aside.value(0);
    int same = 0;
    for (auto it = before.begin(); it != before.end(); ++it)
        same += readAll(there + QS("/projects") + it.key()) == it.value();
    check(readAll(there + QS("/locks.json")) == box && !before.isEmpty() && same == before.size(), QS("... everything lies there as it was, with its locks"), QS("%1 of %2").arg(same).arg(before.size()));
    check(filesWith(h.s.data, {"lighthouse keeper"}).isEmpty(), QS("... and nobody can read it there"));

    std::printf("== new locks\n");
    check(h.choose({h.id()}) && h.done(20000) && h.changes.asked.isEmpty(), QS("the PC is ticked: new locks, without a question, for nothing is behind them"), [&] { return h.says(); });
    if (!closed)
        check(waitFor([&] { return h.desk.svc->vaultOf(h.server).open; }), QS("(the PC sees them open)"));
    // the writer does what the page says: the server goes from the devices, and is paired again
    h.desk.svc->removeDevice(h.server);
    pause(500);
    check(letIn(h.b, h.s, h.desk, &h.err), QS("the PC pairs the server again"), [&] { return h.err + h.says(); });
    if (!h.choose({h.desk.id->deviceId()}) || !waitFor([&] { return h.f.live().contains(QLatin1String("id=\"done\"")) || h.asks(100); }))
        check(false, QS("(the locks)"), h.says());
    if (h.asks(500)) // (it is the device that they allow already)
        h.desk.svc->answerVault(h.desk.serverId(), QS("change"), true);
    check(h.put(), QS("a project goes to the server, with the new locks"), [&] { return h.err + h.says(); });
    check(waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }) && h.s.stop() >= 0 && h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000), QS("... which open by themselves after a start"), [&] { return h.says(); });
    check(QDir(h.s.data).entryList({QS("encrypted 2*")}, QDir::Dirs) == aside, QS("... and what was set aside stays"));
}

// ================================================================== devices with an earlier version

static void testOld(const QString &tmp)
{
    const QString old = qEnvironmentVariable("QB_V0115N_OLD");
    if (old.isEmpty()) {
        std::printf("INFO  devices of an earlier version: not without QB_V0115N_OLD\n");
        return;
    }
    std::printf("== a device with an earlier version\n");
    qputenv("QB_TEST_DEVICE_PROGRAM", old.toUtf8());
    FarDev phone(tmp, QS("Phone")); // (the earlier version)
    qunsetenv("QB_TEST_DEVICE_PROGRAM");
    Home h(tmp);
    check(phone.letIn(h.b, h.s), QS("it is let in"), [&] { return h.says(); });
    check(h.choose({phone.id}) && h.done(), QS("it alone is ticked in the first locks"), [&] { return h.says(); });
    check(h.s.stop() >= 0 && h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }, 60000), QS("it opens the locks as before"), [&] { return h.says(); });
    const QByteArray before = h.box();
    check(h.choose({phone.id, h.id()}) && h.asks() && waitFor([&] { return h.b.live().contains(QLatin1String("Phone: has a version of Quillbinder that does not know this question")); }, 30000), QS("other locks: the page says that this device cannot be asked"), [&] { return h.says(); });
    check(h.box() == before && phone.state().value(QS("asked")).toArray().isEmpty(), QS("... nothing is changed, and the device is not disturbed"), [&] { return h.says(); });
    h.b.press("/locks/change/stop");
    // the way out that the page names: this device gets the new version. Here: another one with it is allowed as well
    std::printf("== ... and one with this version beside it\n");
    qputenv("QB_TEST_DEVICE_PROGRAM", old.toUtf8());
    QDir().mkpath(tmp + QS("/two"));
    FarDev phoneTwo(tmp + QS("/two"), QS("Phone"));
    qunsetenv("QB_TEST_DEVICE_PROGRAM");
    Home two(tmp + QS("/two"));
    check(phoneTwo.letIn(two.b, two.s) && two.choose({phoneTwo.id, two.id()}) && two.done(), QS("both are ticked in the first locks"), [&] { return two.says(); });
    check(two.choose({phoneTwo.id, two.id(), two.tablet.id}) && waitFor([&] { return two.changes.asked.size() == 1; }, 20000), QS("other locks: the new one is asked"), [&] { return two.says(); });
    two.desk.svc->answerVault(two.server, QS("change"), true);
    check(two.done(), QS("... and its yes counts"), [&] { return two.says(); });
    check(two.put() && two.sees(phoneTwo, 90000), QS("the old one gets an encrypted project of the server"), [&] { return two.says(); });
}

// ================================================================== a copy without the public parts of the owner's keys

static void testKeys(const QString &tmp)
{
    std::printf("== a copy without the public parts of the owner's keys\n");
    Home h(tmp);
    h.changes.say = QS("yes");
    const QString keyFile = tmp + QS("/quillbinder-key.txt"), address = QS("test:") + keyFile, box = h.s.data + QS("/encrypted/locks.json");
    {
        QFile k(keyFile);
        check(k.open(QIODevice::WriteOnly) && k.write(LockBox::newKeyFile()) > 0, QS("(a key file)"));
    }
    h.b.get("/locks");
    check(waitFor([&] { return h.f.boxes().size() == 2; }) && h.f.set(false, address, false, {h.id()}) && h.done() && h.put(), QS("a project with the everyday key of before 0.113 is on a server whose locks 0.112.0 has set up"), [&] { return h.says(); });
    h.s.stop();
    QJsonObject o = QJsonDocument::fromJson(readAll(box)).object();
    o.remove(QS("allowed")); // (what 0.112.0 wrote is the same without it)
    {
        QFile k(box);
        check(k.open(QIODevice::WriteOnly) && k.write(QJsonDocument(o).toJson()) > 0, QS("(... which names no devices)"));
    }
    check(h.start() && waitFor([&] { return pageSays(h.b) == QLatin1String("open"); }) && waitFor([&] { return h.b.live().contains(QLatin1String("This server hosts it")); }, 120000), QS("the server hosts it"), [&] { return h.says(); });
    const QString folder = h.sees(h.tablet, 30000) ? h.tablet.join(h.uuid) : QString();
    check(waitFor([&] { return QFileInfo::exists(folder + QS("/content/") + h.m.ch1 + QS("/text.md")); }, 30000) && h.tablet.run("access", {{QS("folder"), folder}}).value(QS("access")).toInt() == int(crypto::Access::NoSecretKey),
          QS("the tablet has joined it, and cannot open its copy"), [&] { return folder + h.says(); });
    std::printf("INFO  %s\n", QJsonDocument(h.tablet.state(h.uuid)).toJson(QJsonDocument::Compact).constData());
    h.b.get("/");
    h.b.get("/locks");
    check(waitFor([&] { return h.f.knows(h.tablet.key); }) && h.f.set(false, address) && h.done(), QS("the writer ticks the tablet"), [&] { return h.says(); });
    QString last;
    const bool reads = waitFor([&] {
        const QByteArray now = QJsonDocument(h.tablet.state(h.uuid)).toJson(QJsonDocument::Compact);
        if (QString::fromUtf8(now) != last)
            std::printf("INFO  %s\n", now.constData()), last = QString::fromUtf8(now);
        return h.tablet.text(folder, h.m.ch1) == QLatin1String("The lighthouse keeper counted the ships.");
    }, 90000);
    check(reads, QS("the tablet reads the project in the copy that it has"), [&] { return h.says() + QString::fromUtf8(QJsonDocument(h.tablet.state(h.uuid)).toJson()); });
    check(!h.tablet.state(h.uuid).value(QS("stopped")).toBool() && !h.s.log.contains(QLatin1String("could not be read there")), QS("... and was not taken out in between"), [&] { return h.says(); });
    check(h.tablet.write(folder, h.m.ch1, QS("Written on the tablet.")) && waitFor([&] { return textIn(h.m.folder, h.m.ch1).contains("Written on the tablet."); }, 60000), QS("... and writes in it"), [&] { return h.says(); });
}
#endif // QB_NAS_SERVER

// ================================================================== the question in the program

static void testWindows(const QString &tmp)
{
    {
        serverlocks::LockChange c;
        c.locks << QS("devices");
        c.added << QS("  ") << QS("Desk\nTablet");
        for (int i = 0; i < 30; ++i)
            c.removed << QS("Device %1").arg(i);
        const auto r = serverlocks::LockChange::fromJson(c.toJson());
        check(r.added == QStringList{QS("?"), QS("Desk Tablet")}, QS("a device without a name is not left out of the question"), [&] { return r.added.join(QLatin1Char('|')); });
        check(r.removed.size() == 21 && r.removed.last() == QLatin1String("+10"), QS("... and of very many it says how many more there are"), [&] { return r.removed.join(QLatin1Char('|')); });
    }
    std::printf("== the question in the program\n");
    using namespace qb::livesync;
    FakeLiveSyncControl fake;
    fake.on = true;
    setLiveSyncControl(&fake);
    QString err;
    const Made m = makeProject(tmp, QS("Night Ferry"));
    auto project = Project::open(m.folder, &err);
    QMainWindow win;
    win.resize(900, 600);
    win.show();
    const auto ask = [&] {
        VaultAskDialog *open = nullptr;
        for (VaultAskDialog *d : win.findChildren<VaultAskDialog *>(QS("vaultAskDialog")))
            if (d->isVisible())
                open = d;
        return open;
    };
    const auto text = [](QWidget *w, const char *name) {
        const auto *l = w ? w->findChild<QLabel *>(QLatin1String(name)) : nullptr;
        return l ? l->text() : QString();
    };
    const auto shot = [&](const char *name) {
        ask()->adjustSize();
        pause(80);
        ask()->grab().save(outDir + QLatin1Char('/') + QLatin1String(name) + QS(".png"));
    };
    LiveSyncUi ui(&win);
    ui.setProject(project.get());
    LiveSyncControl::VaultQuestion q{QS("s1"), QS("NAS <1>"), QS("change"), QString(), {}};
    q.change.locks = {QS("token"), QS("devices"), QS("file")};
    q.change.added = {QS("Phone <b>")};
    q.change.devices = {QS("Desk"), QS("Tablet")};
    q.change.removed = {QS("Laptop")};
    emit fake.vaultAsked(q);
    check(ask() && ask()->windowTitle() == QLatin1String("Change the Server's Locks") && text(ask(), "vaultAskText").contains(QLatin1String("NAS <1>")), QS("the program asks"), text(ask(), "vaultAskText"));
    if (!ask())
        return;
    const QString what = text(ask(), "vaultAskWhat");
    check(what.contains(QLatin1String("a token (ESP32), your own devices, a key file on another device")) && what.contains(QLatin1String("New devices that could open them: Phone <b>"))
              && what.contains(QLatin1String("Devices that go on: Desk, Tablet")) && what.contains(QLatin1String("could not open them any more: Laptop")), QS("... and says what would change"), what);
    check(text(ask(), "vaultAskWhy").contains(QLatin1String("if you know every new device")) && text(ask(), "vaultAskWhy").contains(QLatin1String("set another password")), QS("... and what to do when it was somebody else"), text(ask(), "vaultAskWhy"));
    shot("v0115n-ask-change");
    fake.calls.clear();
    QTest::keyClick(ask(), Qt::Key_Return);
    check(ask() && fake.calls.isEmpty(), QS("the Enter key alone allows nothing"));
    ask()->close();
    check(!ask() && fake.calls == QStringList{QS("vault:s1:change:0")}, QS("closing the window is a no"), fake.calls.join(QLatin1Char('\n')));
    emit fake.vaultAsked(q);
    fake.calls.clear();
    ask()->findChild<QPushButton *>(QS("vaultAskAllow"))->click();
    check(!ask() && fake.calls == QStringList{QS("vault:s1:change:1")}, QS("Allow is a yes"), fake.calls.join(QLatin1Char('\n')));
    emit fake.vaultAsked(q);
    fake.calls.clear();
    emit fake.vaultAskEnded(QS("s1"), QS("change"));
    check(!ask() && fake.calls.isEmpty(), QS("answered on another device: the question goes without an answer"));
    QTranslator german;
    if (german.load(QS(":/translations/quillbinder_de.qm"))) {
        qApp->installTranslator(&german);
        emit fake.vaultAsked(q);
        QString all;
        for (const QLabel *l : ask()->findChildren<QLabel *>())
            all += l->text() + QLatin1Char('\n');
        for (const QPushButton *b : ask()->findChildren<QPushButton *>())
            all += b->text() + QLatin1Char('\n');
        all += ask()->windowTitle();
        check(!all.contains(QLatin1String("The ")) && !all.contains(QLatin1String("Allow")) && !all.contains(QLatin1String("evices")) && !all.contains(QLatin1String("hange")) && all.contains(QLatin1String("Schl")), QS("in German"), all);
        shot("v0115n-ask-change-de");
        ask()->close();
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
    QCoreApplication::setOrganizationName(QS("QuillbinderV0115nTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0115nTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QApplication::setFont(QFont(QS("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QS("light");
    as.save();
    theme::apply();
#ifdef QB_NAS_SERVER
    if (!qEnvironmentVariableIsEmpty("QB_TEST_DEVICE"))
        return deviceMain();
#endif
    const QStringList parts = qEnvironmentVariable("QB_V0115N_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto want = [&](const char *p) { return parts.isEmpty() || parts.contains(QLatin1String(p)); };
    QTemporaryDir work;
    const auto dir = [&](const char *p) {
        const QString d = work.path() + QLatin1Char('/') + QLatin1String(p);
        QDir().mkpath(d);
        return d;
    };
    const bool net = net::DeviceIdentity::available() && net::TlsLink::available() && crypto::available();
    if (!net)
        check(true, QS("(this build has no Botan TLS or no encryption: the checks with a server are skipped)"));
#ifdef QB_NAS_SERVER
    if (net && want("yes"))
        testYes(dir("yes"));
    if (net && want("ends"))
        testEnds(dir("ends"));
    if (net && want("over"))
        testOver(dir("over"), false);
    if (net && want("overclosed"))
        testOver(dir("overclosed"), true);
    if (net && want("old"))
        testOld(dir("old"));
    if (net && want("keys"))
        testKeys(dir("keys"));
#endif
    if (want("windows"))
        testWindows(dir("windows"));
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
