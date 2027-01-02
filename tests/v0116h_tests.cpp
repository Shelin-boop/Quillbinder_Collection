// 0.116.0: a Quillbinder server (nas-server/) is the main server of a project that was put on it, until the writer decides otherwise. Another device stands in while the
// server is away, gives the project back by itself as soon as the server is there again, and nobody votes about it. The real server runs as a process of its own, and each
// device is one as well. Checks:
//   back       the server was stopped, updated, without power: a few seconds after it is there again it hosts the project, with what was written meanwhile, while the writer's
//              program stays open. No other device is needed for it
//   alone      the device that stands in is gone without a word (switched off, no battery): the server hosts the project again, alone, and the others follow it
//   sides      ... and that device had text that the server never got, while another one went on writing at the server: a document changed on one side is taken over, one
//              changed on both sides becomes one question with both texts
//   sleep      the device that stands in sleeps, the server takes the project, the device wakes up: it follows, and what is written then arrives
//   choice     the writer decides otherwise: Transfer Hosting on the server's page, and on a device. That device keeps the project, also after a restart of the server
//   much       more changes than the host keeps one by one, a new picture, a deleted document, all while the server was away
//   locks      an encrypted project and a server whose locks are closed when it starts: nothing moves before they are open, and then it gets the project back
//   ./qb_v0116h_tests /tmp/shots        (QB_V0116H_PART=<back|alone|sides|sleep|choice|much|locks>[,...] runs those parts)
//   Programs of an earlier version beside this one: QB_TEST_NAS_PROGRAM=<its server>, QB_TEST_DEVICE_PROGRAM_DESK=<its v0115h or v0116h suite>, ..._TABLET=<the same>
static const char *kSuite = "v0116h";
#include "nas_keys_fixture.h"

#include "core/collab/Authority.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncDialogs.h"

#include <QDir>
#include <QFile>
#include <QInputDialog>
#include <QTimer>
#include <QTranslator>
#include <csignal>

// the server, the writer's PC, and a tablet, all with one project that is on the server
struct World {
    Nas n;
    Far desk, tablet;
    QString folder, doc, doc2, uuid, title, there, onTablet;
    bool keys;
    explicit World(const QString &tmp, const QString &name, bool encrypted = false) : n(tmp), desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet")), title(name), keys(encrypted)
    {
        n.s.env << qMakePair(QS("QB_TEST_ALONE_MS"), QS("8000")); // (the program: two minutes)
        check(n.start() && letInAt(n.b, n.s, desk) && letInAt(n.b, n.s, tablet) && pairUp(desk, tablet), QS("a server, a PC, and a tablet"), [&] { return n.says(); });
        if (keys)
            check(n.lock({desk.id, tablet.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("(the locks of the server are set, and open)"), [&] { return n.says(); });
        const QJsonObject m = desk.run(keys ? "make" : "plain", {{QS("name"), title}});
        folder = text(m, "folder"), doc = text(m, "doc"), doc2 = text(m, "doc2");
        uuid = text(put(desk, folder), "uuid");
        check(n.hosts(title) && isIn(desk, uuid), QS("a project of the PC is put on the server"), [&] { return n.says() + dump(desk.state(uuid)); });
        check(offered(tablet, uuid), QS("(the tablet is offered it)"));
        onTablet = take(tablet, uuid);
        if (keys)
            letInByDigits(desk, tablet, uuid, pk::Right::Own);
        there = keys ? n.copy(uuid) : n.s.copyOf(uuid);
        check(isIn(tablet, uuid, 60000) && !there.isEmpty() && same(), QS("the tablet has it, too"), [&] { return dump(tablet.state(uuid)); });
    }
    bool hosting(Far &d) { return is(d.state(uuid), "hosting"); }
    bool page(const char *what, int ms = 40000) { return waitFor([&] { return n.b.live().contains(QLatin1String(what)); }, ms); }
    bool same(int ms = 30000) { return waitFor([&] { return contentOf(folder) == contentOf(there) && contentOf(onTablet) == contentOf(there); }, ms); }
    bool sameAs(const QString &one, int ms = 30000) { return waitFor([&] { return contentOf(one) == contentOf(there); }, ms); }
    QByteArray onServer(const QString &d) const { return readAll(fileOf(there, d)); }
    // what a device of a project without encryption has written down about the host
    static QString record(const QString &at)
    {
        const QJsonObject o = QJsonDocument::fromJson(readAll(at + QS("/livesync/authority.json"))).object();
        return QS("%1 host %2 epoch %3 back %4; ").arg(o.value(QS("state")).toString(), o.value(QS("host")).toString().left(6)).arg(o.value(QS("epoch")).toInt()).arg(o.value(QS("back")).toObject().value(QS("epoch")).toInt());
    }
    QString all()
    {
        const auto of = [&](Far &d) { return d.proc.state() == QProcess::Running ? dump(d.state(uuid)) : QS("off"); };
        return QS("server %1, PC %2, tablet %3\n").arg(record(there), record(folder), record(onTablet)) + QS("PC ") + of(desk) + QS("\ntablet ") + of(tablet) + QLatin1Char('\n') + n.says();
    }
    // the server hosts, and every device that is on follows it
    bool back(int ms = 30000)
    {
        const auto follows = [&](Far &d) { return d.proc.state() != QProcess::Running || (!hosting(d) && is(d.state(uuid), "ready")); };
        return waitFor([&] { return n.hosts(title, 1000) && follows(desk) && follows(tablet); }, ms);
    }
    // the server stops (an update), the PC takes the project over and keeps it until `hold` is over (0: as always), the server is there again
    bool standIn(bool hold)
    {
        desk.run("handback", {{QS("ms"), hold ? 600000 : 0}});
        return n.s.stop() >= 0 && waitFor([&] { return hosting(desk) || (tablet.proc.state() == QProcess::Running && hosting(tablet)); }, 60000);
    }
};
// (an earlier version gives back after a minute)
static int soon() { return qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM_DESK") || qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM_TABLET") ? 100000 : 30000; }
static void powerOff(Far &d)
{
    d.proc.kill();
    d.proc.waitForFinished(5000);
}
static void signalTo(QProcess &p, int what) { ::kill(pid_t(p.processId()), what); }

// ================================================================== back

static void testBack(const QString &tmp)
{
    std::printf("== the server was away: it gets its project back by itself\n");
    World w(tmp, QS("The Harbor"));
    QElapsedTimer t;
    // an update of the server, and only the PC is on
    w.tablet.end();
    check(w.standIn(false), QS("the server is stopped: the PC goes on with the project"), [&] { return w.all(); });
    write(w.desk, w.folder, w.doc, QS("Written while the server was away."));
    t.start();
    check(w.n.start() && w.back(soon()), QS("the server is there again, and hosts the project"), [&] { return w.all(); });
    std::printf("      (%lld s after its start)\n", t.elapsed() / 1000);
    check(waitFor([&] { return w.onServer(w.doc).contains("Written while the server was away."); }) && w.sameAs(w.folder), QS("... with what was written meanwhile, and the PC follows it, with its window open"), [&] { return w.all(); });
    write(w.desk, w.folder, w.doc2, QS("And it goes on at the server."));
    check(waitFor([&] { return w.onServer(w.doc2).contains("And it goes on at the server."); }), QS("... and goes on writing there"), [&] { return w.all(); });

    // no power: nobody handed anything over. Two devices are on, and choose the one that stands in
    w.tablet.start();
    w.desk.run("at", {{QS("device"), w.tablet.id}, {QS("port"), w.tablet.port}});
    w.tablet.run("at", {{QS("device"), w.desk.id}, {QS("port"), w.desk.port}});
    check(isIn(w.tablet, w.uuid, 60000) && w.same(), QS("(the tablet is on, too)"), [&] { return w.all(); });
    pause(3000); // (the server hears that the copies are complete)
    w.n.s.killIt();
    check(waitFor([&] { return w.hosting(w.desk) || w.hosting(w.tablet); }, 90000), QS("the server has no power: one of the others stands in"), [&] { return w.all(); });
    w.desk.run("close");
    check(isIn(w.tablet, w.uuid, 60000), QS("(the tablet has a host)"), [&] { return w.all(); });
    write(w.tablet, w.onTablet, w.doc, QS("Written on the tablet without the server."));
    t.start();
    check(w.n.start() && w.back(soon() + 30000), QS("the power is back: the server hosts the project again"), [&] { return w.all(); });
    std::printf("      (%lld s after its start)\n", t.elapsed() / 1000);
    check(w.same() && w.onServer(w.doc).contains("Written on the tablet without the server.") && questionsOf(w.folder) == 0,
          QS("... all have the same, with the tablet's text, and nobody is asked anything"), [&] { return w.all(); });

    // and once more at once: the stand-in learns nothing wrong from the time before
    check(w.standIn(false) && w.n.start() && w.back(soon() + 30000), QS("the same again right after it"), [&] { return w.all(); });
}

// ================================================================== alone

static void testAlone(const QString &tmp)
{
    std::printf("== the device that stood in is gone without a word: the server hosts again, alone\n");
    World w(tmp, QS("The Lantern"));
    w.tablet.end();
    check(w.standIn(true) && w.n.start() && w.page("hosts it. The copy here is up to date"), QS("the PC stands in, and the server follows it"), [&] { return w.all(); });
    write(w.desk, w.folder, w.doc, QS("The last sentence before the battery was empty."));
    check(waitFor([&] { return w.onServer(w.doc).contains("battery was empty"); }), QS("(it gets every word)"));
    powerOff(w.desk);
    check(w.page("hosts it and cannot be reached now"), QS("the PC is off: the server's page says that it cannot be reached"), [&] { return w.n.says(); });
    check(w.n.hosts(w.title, 40000), QS("a while later the server hosts the project, and no other device was needed"), [&] { return w.n.says(); });
    check(w.onServer(w.doc).contains("battery was empty"), QS("... with the last sentence"));
    w.tablet.start();
    check(isIn(w.tablet, w.uuid, 60000) && w.sameAs(w.onTablet) && w.tablet.text(w.onTablet, w.doc).contains(QS("battery was empty")), QS("the tablet is switched on: it follows the server"), [&] { return dump(w.tablet.state(w.uuid)) + w.n.says(); });
    write(w.tablet, w.onTablet, w.doc2, QS("Written on the tablet."));
    w.desk.start();
    check(w.back(60000) && w.same() && w.desk.text(w.folder, w.doc2) == QLatin1String("Written on the tablet.") && questionsOf(w.folder) == 0,
          QS("the PC is switched on: it follows the server, too, and has the tablet's text"), [&] { return w.all(); });

    // the server was stopped, the PC wrote on without it and was closed: nobody is there when the server starts
    w.tablet.end();
    pause(3000);
    check(w.standIn(false), QS("the server is stopped: the PC goes on with the project"), [&] { return w.all(); });
    write(w.desk, w.folder, w.doc, QS("Written after the server was stopped."));
    w.desk.end();
    check(w.n.start() && w.n.hosts(w.title, 40000), QS("the PC is closed, the server starts: it hosts the project all the same"), [&] { return w.n.says(); });
    w.desk.start();
    check(isIn(w.desk, w.uuid, 60000) && waitFor([&] { return w.onServer(w.doc).contains("Written after the server was stopped."); }, 60000) && w.sameAs(w.folder) && questionsOf(w.folder) == 0,
          QS("the PC is opened: what was written there arrives, without a question"), [&] { return w.all(); });
    check(w.back(soon()), QS("... and the server hosts"), [&] { return w.all(); });
}

// ================================================================== sides

static void testSides(const QString &tmp)
{
    std::printf("== text on both sides\n");
    World w(tmp, QS("The Tide"));
    check(w.standIn(true) && w.n.start() && w.page("The copy here is up to date"), QS("another device stands in, and the server follows it"), [&] { return w.all(); });
    Far &host = w.hosting(w.desk) ? w.desk : w.tablet, &other = &host == &w.desk ? w.tablet : w.desk;
    const QString hostFolder = &host == &w.desk ? w.folder : w.onTablet, otherFolder = &host == &w.desk ? w.onTablet : w.folder;
    host.run("handback", {{QS("ms"), 600000}});
    check(isIn(other, w.uuid, 60000) && w.same(), QS("(all have the same)"), [&] { return w.all(); });
    other.end();
    signalTo(*w.n.s.proc, SIGSTOP); // (no connection to the server: it hears nothing any more)
    write(host, hostFolder, w.doc, QS("The harbor was empty. Here the keeper waits."));
    write(host, hostFolder, w.doc2, QS("The second chapter, and more of it."));
    // (on its drive: in the document, or in the outbox. What was handed over a few milliseconds ago is on no drive yet when the power goes)
    const auto kept = [&] {
        if (readAll(hostFolder + QS("/content/") + w.doc2 + QS("/text.md")).contains("and more of it"))
            return true;
        const QDir box(hostFolder + QS("/livesync-local/outbox"));
        const QStringList waiting = box.entryList({QS("*.json")}, QDir::Files);
        return std::any_of(waiting.begin(), waiting.end(), [&](const QString &f) { return readAll(box.filePath(f)).contains(w.doc2.toUtf8()); });
    };
    check(waitFor(kept), QS("(both are on its drive)"));
    powerOff(host);
    signalTo(*w.n.s.proc, SIGCONT);
    check(w.n.hosts(w.title, 60000), QS("that device wrote on without a connection and is switched off; the server hosts the project"), [&] { return w.n.says(); });
    check(!w.onServer(w.doc).contains("keeper waits"), QS("(the server does not know that text)"));
    other.start();
    check(isIn(other, w.uuid, 60000), QS("(another device follows the server)"), [&] { return dump(other.state(w.uuid)); });
    write(other, otherFolder, w.doc, QS("The harbor was full. There the keeper sleeps."));
    check(waitFor([&] { return w.onServer(w.doc).contains("keeper sleeps"); }), QS("... and changes the same document"));
    other.run("close"); // (while somebody writes in a document, nobody is asked about it: up to a minute)
    host.start();
    check(isIn(host, w.uuid, 60000) && waitFor([&] { return w.onServer(w.doc2).contains("and more of it"); }, 60000), QS("the first one is switched on: its document that nobody else changed is taken over"), [&] { return w.all(); });
    check(waitFor([&] { return questionsOf(hostFolder) == 1; }, 30000) && w.same(60000), QS("the other one is one question"), [&] { return w.all(); });
    QByteArray texts = w.onServer(w.doc);
    for (const QString &f : filesOf(hostFolder))
        if (f.startsWith(QLatin1String("conflicts/")))
            texts += readAll(hostFolder + QLatin1Char('/') + f);
    check(texts.contains("keeper waits") && texts.contains("keeper sleeps"), QS("... with both texts"), QString::fromUtf8(texts.left(3000)));
    check(w.back(soon()), QS("the server hosts"), [&] { return w.all(); });
}

// ================================================================== sleep

static void testSleep(const QString &tmp)
{
    std::printf("== the device that stood in sleeps, and wakes up\n");
    World w(tmp, QS("The Night"));
    w.tablet.end();
    check(w.standIn(true) && w.n.start() && w.page("hosts it. The copy here is up to date"), QS("the PC stands in, and the server follows it"), [&] { return w.all(); });
    signalTo(w.desk.proc, SIGSTOP);
    check(w.n.hosts(w.title, 60000), QS("the PC sleeps: the server hosts the project"), [&] { return w.n.says(); });
    signalTo(w.desk.proc, SIGCONT);
    write(w.desk, w.folder, w.doc, QS("Typed in the moment of waking up."));
    check(waitFor([&] { return !w.hosting(w.desk); }, 60000) && isIn(w.desk, w.uuid, 60000), QS("it wakes up, and follows the server"), [&] { return w.all(); });
    check(waitFor([&] { return w.onServer(w.doc).contains("Typed in the moment of waking up."); }, 60000) && w.sameAs(w.folder) && questionsOf(w.folder) == 0, QS("what was typed just then is on the server"), [&] { return w.all(); });
    check(w.back(), QS("... which goes on hosting"), [&] { return w.all(); });

    // the server is stopped while the PC sleeps and the tablet is used: the PC still looks connected, and is the first in the order
    w.tablet.start();
    w.desk.run("handback", {{QS("ms"), 0}});
    check(isIn(w.tablet, w.uuid, 60000) && waitFor([&] { return w.n.b.live().contains(QS("<option value=\"%1\">").arg(w.tablet.id)) && w.n.b.live().contains(QS("<option value=\"%1\">").arg(w.desk.id)); }, 30000),
          QS("(the tablet is on, too)"), [&] { return w.all(); });
    signalTo(w.desk.proc, SIGSTOP);
    const qint64 took = w.n.s.stop();
    check(took >= 0 && took < 9000 && waitFor([&] { return w.hosting(w.tablet); }, 5000), QS("the PC sleeps when the server is stopped: the tablet stands in"), [&] { return QString::number(took) + QLatin1Char(' ') + dump(w.tablet.state(w.uuid)) + w.n.s.log; });
    write(w.tablet, w.onTablet, w.doc2, QS("On the sofa, without the server."));
    signalTo(w.desk.proc, SIGCONT);
    check(w.n.start() && w.back(60000) && w.same(60000) && w.onServer(w.doc2).contains("On the sofa") && questionsOf(w.folder) == 0, QS("the server is there again, and the PC is awake: all have the tablet's text"), [&] { return w.all(); });
}

// ================================================================== choice

static void testChoice(const QString &tmp)
{
    std::printf("== the writer decides otherwise\n");
    Nas n(tmp);
    n.s.env << qMakePair(QS("QB_TEST_ALONE_MS"), QS("8000"));
    Here desk(tmp, QS("Desk"));
    Far tablet(tmp, QS("Tablet"));
    Service &svc = *desk.dev.svc;
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err) && letInAt(n.b, n.s, tablet) && desk.pair(tablet), QS("a server, this program, and a tablet"), [&] { return err + n.says(); });
    const Made m = makeProject(tmp + QS("/mine"), QS("The Ferry"));
    const QString title = QS("The Ferry"), server = desk.dev.serverId(), me = desk.dev.id->deviceId();
    check(putOn(desk.dev, m.folder, &err) && n.hosts(title), QS("a project is on the server"), [&] { return err + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid;
    check(offered(tablet, uuid) && !take(tablet, uuid).isEmpty() && isIn(tablet, uuid), QS("the tablet has it, too"), [&] { return dump(tablet.state(uuid)); });
    const auto main = [&] { return svc.authority(uuid) ? svc.authority(uuid)->mainServer() : QString(); };
    const auto offers = [&](const QString &d) { return waitFor([&] { return n.b.live().contains(QS("<option value=\"%1\">").arg(d)); }, 20000); };
    check(main() == server && offers(me), QS("the server is its main server"), main());

    n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), me}});
    check(waitFor([&] { return svc.isHosting(uuid); }, 20000) && main().isEmpty(), QS("Transfer Hosting on the server's page: this PC hosts the project"), [&] { return n.says(); });
    pause(20000);
    check(svc.isHosting(uuid), QS("... and keeps it"), [&] { return n.says(); });
    check(n.s.stop() >= 0 && n.start() && waitFor([&] { return svc.copyComplete(uuid, server); }, 60000), QS("(the server is started again)"), [&] { return n.says(); });
    pause(15000);
    check(svc.isHosting(uuid), QS("... also then"), [&] { return n.says(); });

    desk.ctl.transferHosting(uuid, server);
    check(n.hosts(title, 20000) && main() == server, QS("Transfer Hosting on the PC, to the server: it is the main server again"), [&] { return n.says(); });
    pause(3000);
    check(n.s.stop() >= 0 && waitFor([&] { return svc.isHosting(uuid) || is(tablet.state(uuid), "hosting"); }, 30000) && n.start() && n.hosts(title, 30000), QS("... and gets the project back after a restart"), [&] { return n.says(); });

    // the server is away for long, and the writer gives the project to another device for good
    check(waitFor([&] { return svc.clientSession(uuid) && svc.clientSession(uuid)->replicaReady(); }, 30000) && offers(me), QS("(the PC follows)"));
    n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), me}});
    check(waitFor([&] { return svc.isHosting(uuid) && svc.copyComplete(uuid, tablet.id) && svc.directLinks(uuid).contains(tablet.id); }, 60000), QS("(the PC hosts, with the tablet beside it)"), [&] { return n.says(); });
    desk.ctl.transferHosting(uuid, server);
    check(n.hosts(title, 30000), QS("(and the server again)"), [&] { return n.says(); });
    pause(3000);
    qputenv("QB_TEST_HANDBACK_MS", "600000");
    tablet.run("handback", {{QS("ms"), 600000}});
    check(n.s.stop() >= 0 && waitFor([&] { return svc.isHosting(uuid); }, 30000) && waitFor([&] { return svc.copyComplete(uuid, tablet.id); }, 60000), QS("the PC stands in for the server"), [&] { return n.says(); });
    // the window of Transfer Hosting...: `choose` "" cancels it
    const auto ask = [&](const QString &picture, const QString &choose) {
        QString label;
        QTimer::singleShot(300, qApp, [&] {
            auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            shot(d, picture);
            label = d->labelText();
            d->setTextValue(choose);
            choose.isEmpty() ? d->reject() : d->accept();
        });
        livesync::transferHostingFlow(desk.w, uuid);
        return label;
    };
    {
        QTranslator german;
        check(german.load(QS(":/translations/quillbinder_de.qm")) && QCoreApplication::installTranslator(&german), QS("(German)"));
        const QString label = ask(QS("transfer-de"), QString());
        check(label.startsWith(QS("Der Server \u201eNAS <1>\u201c hostet dieses Projekt")) && svc.isHosting(uuid), QS("(the window in German, and Cancel changes nothing)"), label);
        QCoreApplication::removeTranslator(&german);
    }
    const QString label = ask(QS("transfer"), QS("Tablet"));
    check(label.startsWith(QLatin1String("The server \"NAS <1>\" hosts this project whenever it is there.")), QS("(Transfer Hosting... says what the choice means)"), label);
    qunsetenv("QB_TEST_HANDBACK_MS");
    tablet.run("handback", {{QS("ms"), 0}});
    check(waitFor([&] { return is(tablet.state(uuid), "hosting"); }, 20000) && main().isEmpty(), QS("Transfer Hosting on the PC, to the tablet, while the server is off"), [&] { return dump(tablet.state(uuid)) + n.says(); });
    check(n.start() && waitFor([&] { return n.b.live().contains(QLatin1String("hosts it. The copy here is up to date")); }, 60000), QS("(the server is there again)"), [&] { return n.says(); });
    pause(20000);
    check(is(tablet.state(uuid), "hosting"), QS("... which keeps the project, although the server is there"), [&] { return dump(tablet.state(uuid)) + n.says(); });
}

// ================================================================== much

static void testMuch(const QString &tmp)
{
    std::printf("== a day of work without the server\n");
    Nas n(tmp);
    n.s.env << qMakePair(QS("QB_TEST_ALONE_MS"), QS("8000"));
    Here desk(tmp, QS("Desk"));
    Service &svc = *desk.dev.svc;
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err), QS("a server and this program"), [&] { return err + n.says(); });
    const Made m = makeProject(tmp + QS("/mine"), QS("The Island"));
    check(putOn(desk.dev, m.folder, &err) && n.hosts(QS("The Island")), QS("a project is on the server"), [&] { return err + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid, there = n.s.copyOf(uuid);
    check(waitFor([&] { return svc.clientSession(uuid) && svc.clientSession(uuid)->replicaReady(); }, 30000), QS("(the PC follows)"));
    pause(3000);
    n.s.killIt();
    check(waitFor([&] { return svc.isHosting(uuid); }, 90000), QS("the server has no power, and the PC goes on"), [&] { return n.says(); });
    {
        Win win;
        check(win.open(svc, m.folder), QS("(the project is open)"), win.error);
        Project *p = win.project.get();
        for (int i = 0; i < 560; ++i) {
            BinderItem *x = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Scene %1").arg(i));
            p->docs()->text(x->id)->setPlainText(QS("The text of scene %1.").arg(i));
            if (!p->save(&err))
                break;
            pause(5); // (every one is a change of its own)
        }
        QImage im(400, 300, QImage::Format_RGB32);
        im.fill(Qt::darkCyan);
        check(!p->docs()->importImage(m.ch1, im).isEmpty(), QS("(a picture in a document)"));
        BinderItem *gone = p->item(m.ch2);
        p->model()->deletePermanently(gone);
        check(!p->item(m.ch2), QS("(a document is deleted)"));
        check(p->save(&err) && waitFor([&] { return contentOf(m.folder).size() > 560 && !contentOf(m.folder).contains(QS("content/") + m.ch2 + QS("/text.md")); }, 60000), QS("560 new documents, a picture, and a document that is gone"), [&] { return err + QString::number(contentOf(m.folder).size()); });
        check(svc.hostSession(uuid) && svc.hostSession(uuid)->seq() > 500, QS("... in more than 500 steps"), [&] { return QString::number(svc.hostSession(uuid) ? svc.hostSession(uuid)->seq() : -1); });
    }
    check(n.start() && n.hosts(QS("The Island"), 90000), QS("the server is there again, and hosts"), [&] { return n.says(); });
    check(waitFor([&] { return contentOf(m.folder) == contentOf(there); }, 60000) && contentOf(there).size() > 560 && questionsOf(m.folder) == 0, QS("... with all of it, and without a question"), [&] { return QString::number(contentOf(m.folder).size()) + QLatin1Char(' ') + QString::number(contentOf(there).size()) + n.says(); });
}

// ================================================================== locks

static void testLocks(const QString &tmp)
{
    std::printf("== an encrypted project, and the locks of the server\n");
    World w(tmp, QS("The Vault"), true);
    check(w.standIn(false), QS("the server is stopped: another device goes on with the project"), [&] { return w.all(); });
    write(w.desk, w.folder, w.doc, QS("Secret, and written without the server."));
    check(w.n.start() && w.n.hosts(w.title, 60000), QS("it starts, a device opens the locks, and it hosts the project again"), [&] { return w.all(); });
    check(w.same(60000) && questionsOf(w.folder) == 0 && !readAll(fileOf(w.there, w.doc)).contains("Secret"), QS("all have the same, and the server's files are encrypted"), [&] { return w.all(); });
    pause(3000);
    // nobody is there to open the locks
    check(w.standIn(false), QS("the server is stopped once more"), [&] { return w.all(); });
    w.desk.end();
    w.tablet.end();
    w.n.start();
    pause(20000);
    check(!w.n.isOpen(1000) && !w.n.hosts(w.title, 1000), QS("everybody is off, and the server starts: its locks are closed, and it hosts nothing"), [&] { return w.n.says(); });
    w.tablet.start();
    check(w.n.isOpen(60000) && w.n.hosts(w.title, 60000) && isIn(w.tablet, w.uuid, 60000), QS("the tablet opens them: the server hosts the project"), [&] { return dump(w.tablet.state(w.uuid)) + w.n.says(); });
    w.desk.start();
    check(isIn(w.desk, w.uuid, 60000) && w.same(60000) && w.desk.text(w.folder, w.doc).contains(QS("Secret")) && questionsOf(w.folder) == 0, QS("... the PC follows it, too, and no word is missing"), [&] { return w.all(); });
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
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if (far)
        return keyDeviceMain();
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QApplication::setQuitOnLastWindowClosed(false);
    AppSettings::instance().load();
    AppSettings::instance().backupOnClose = AppSettings::instance().backupOnOpen = AppSettings::instance().backupOnManualSave = false;
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available() || !net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("this build has no encryption\n0 failure(s)\n");
        return 0;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0116H_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("back"), testBack}, {QS("alone"), testAlone}, {QS("sides"), testSides}, {QS("sleep"), testSleep}, {QS("choice"), testChoice}, {QS("much"), testMuch}, {QS("locks"), testLocks}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            tmp.setAutoRemove(!qEnvironmentVariableIsSet("QB_TEST_KEEP"));
            if (!tmp.autoRemove())
                std::printf("      kept: %s\n", qPrintable(tmp.path()));
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (tools/run-all-tests.sh reads the last line)
    return failures ? 1 : 0;
}
