// 0.115.0: the hosting of a project that is on a Quillbinder server (nas-server/). The real server runs as a process of its own, and each device is one as
// well. Checks:
//   back       another program (OneDrive ...) wrote into the PC's folder of a project that the PC hosts, before the PC had a list of its files (its first start of
//              0.114 or later). The server has other files at the same number then. It gets the hosting back all the same, and no word is lost. In 0.114.0
//              every handover ended with "other state", for good (the same between two devices, with more cases: v0114f, part "unlike")
//   close      the PC hosts, and Quillbinder is closed there: the server that is connected takes the hosting over, without a question, with the last words typed.
//              The question comes as before when the server does not answer, is not there, or its locks are closed; Cancel in the window that waits; "Keep
//              hosting ..." keeps the hosting here
//   closekeys  the same with an encrypted project, and with the server's locks closed
//   closenow   closed in the very moment in which the hosting moves (the server has it, this device's sessions have not followed; signed, the server's answer is
//              not there yet), or in which the server was connected again and has not said that its copy is complete: it waits, and does not ask. (Before, the
//              question came in all three; seen first on a machine under load)
//   votes      0.116.0: the server and the tablet were away, and the PC asked in vain to be made the host. It gives the project back all the same, when Quillbinder
//              is closed and by itself. (Before, never: "another epoch is under way")
//   ./qb_v0115h_tests /tmp/shots        (QB_V0115H_PART=<back|close|closekeys|closenow|votes>[,...] runs those parts)
static const char *kSuite = "v0115h";
#include "nas_keys_fixture.h"

#include "core/collab/HandToServer.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/TextEditor.h"

#include <QDir>
#include <QFile>
#include <QProgressDialog>
#include <QThread>
#include <QtTest/QTest>

// ================================================================== back

static void testBack(const QString &tmp)
{
    std::printf("== the server gets the hosting back, though a sync program wrote into the PC's folder\n");
    Nas n(tmp);
    Far desk(tmp, QS("Desk"));
    check(n.start() && letInAt(n.b, n.s, desk) && n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("the server and the PC"), [&] { return n.says(); });
    const QJsonObject m = desk.run("make", {{QS("name"), QS("The Lantern")}});
    const QString folder = text(m, "folder"), doc = text(m, "doc"), doc2 = text(m, "doc2"), uuid = text(put(desk, folder), "uuid");
    check(n.hosts(QS("The Lantern")) && isIn(desk, uuid), QS("an encrypted project of the PC is on the server"), [&] { return n.says(); });
    const QByteArray old = readAll(fileOf(folder, doc));
    write(desk, folder, doc, QS("The lamp was lit. The keeper slept."));
    desk.run("close");
    check(waitFor([&] { return contentOf(folder) == contentOf(n.copy(uuid)); }), QS("(a new sentence is on the server)"));
    // the server is updated: the PC hosts, and the server follows it (it does not get the hosting back yet, so that the PC's program can end before)
    check(n.s.stop() >= 0 && waitFor([&] { return is(desk.state(uuid), "hosting"); }, 60000), QS("the server is stopped, and the PC hosts"), [&] { return dump(desk.state(uuid)); });
    desk.run("handback", {{QS("ms"), 600000}});
    check(n.start() && n.isOpen(90000) && waitFor([&] { return n.b.live().contains(QLatin1String("The copy here is up to date")); }, 40000), QS("... it starts again and follows the PC"), [&] { return n.says(); });
    // the PC's program is updated: it had no list of the files yet, and a sync program was at work meanwhile
    desk.end();
    QStringList lists;
    for (QDirIterator it(desk.home, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        if (const QString f = it.next(); QFileInfo(f).fileName().contains(uuid) && f.contains(QLatin1String("files-")))
            lists << f;
    check(!lists.isEmpty() && std::all_of(lists.begin(), lists.end(), [](const QString &f) { return QFile::remove(f); }), QS("(the list of the files is gone)"), lists.join(QLatin1Char(' ')));
    const QString spare = QFileInfo(fileOf(folder, doc2)).path() + QS("/text-spare-safeBackup-0001.md");
    check(putFile(fileOf(folder, doc), old) && putFile(spare, old), QS("(an older text and a copy beside another one)"));
    desk.start();
    desk.run("handback", {{QS("ms"), 1000}});
    check(waitFor([&] { return desk.logged(uuid, QS("notice Hosting was not handed over: other state")); }, 60000), QS("the first try finds that the files are not the same"), [&] { return dump(desk.state(uuid)) + n.says(); });
    check(n.hosts(QS("The Lantern"), 150000), QS("the next one goes through: the server hosts the project again"), [&] { return dump(desk.state(uuid)) + n.says(); });
    check(waitFor([&] { return isIn(desk, uuid) && contentOf(folder) == contentOf(n.copy(uuid)) && questionsOf(folder) == 1; }, 60000), QS("both have the same, and the two texts are one question"), [&] { return dump(desk.state(uuid)); });
    // (both versions: the one that stands, and the other in the question's files)
    QByteArray all = desk.text(folder, doc).toUtf8();
    {
        const QJsonArray q = desk.state(uuid).value(QS("questions")).toArray();
        check(q.size() == 1 && q.first().toString().contains(doc), QS("... about that document"), QString::fromUtf8(QJsonDocument(q).toJson()));
    }
    check(all.contains("The lighthouse keeper") || all.contains("The keeper slept."), QS("... one of them stands"), QString::fromUtf8(all));
    write(desk, folder, doc2, QS("The stairs were dark."));
    // (the files are compared, and the server's folder is not opened: opening a project finishes a save that it finds half done, and the server is at work there)
    check(waitFor([&] { return !is(desk.state(uuid), "pending") && contentOf(folder) == contentOf(n.copy(uuid)); }, 60000) && desk.text(folder, doc2) == QLatin1String("The stairs were dark."),
          QS("... and the project goes on"), [&] { return desk.text(folder, doc2) + QLatin1Char(' ') + dump(desk.state(uuid)) + n.says(); });
}

// ================================================================== close, closekeys

// What the writer sees when Quillbinder is closed on the PC
struct Closed {
    bool closed = false;
    int asked = 0;       // "Close and Stop Hosting"
    QString question, wait;
    qint64 ms = 0;
};
// closes the window; `yes`: the answer to the question; `cancel`: the button of the window that waits for the server
static Closed closeWindow(Here &desk, bool yes = false, bool cancel = false)
{
    Closed c;
    livesync::dialogHooks().confirm = [&](QWidget *, const QString &title, const QString &text, const QString &) {
        c.asked += title == QLatin1String("Close and Stop Hosting");
        c.question = text;
        return yes;
    };
    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &look, [&] {
        auto *d = top<QProgressDialog>("handToServerWait");
        if (!d || !c.wait.isEmpty())
            return;
        c.wait = d->labelText();
        shot(d, QS("wait"));
        if (cancel)
            click(d, "handToServerCancel");
    });
    look.start(50);
    QElapsedTimer t;
    t.start();
    c.closed = desk.w->close();
    c.ms = t.elapsed();
    livesync::dialogHooks().confirm = nullptr;
    return c;
}
static QString told(const Closed &c) { return QS("closed %1, asked %2, %3 ms\n%4\n%5").arg(c.closed).arg(c.asked).arg(c.ms).arg(c.wait, c.question); }

// types at the end of the document in the window, and does not save
static bool type(Here &desk, const QString &doc, const QString &what)
{
    Project *p = desk.w->project();
    auto *pane = desk.w->findChildren<EditorPane *>().value(0);
    if (!p || !pane || !p->item(doc))
        return false;
    pane->showItems({p->item(doc)});
    TextEditor *ed = nullptr;
    for (TextEditor *te : desk.w->findChildren<TextEditor *>())
        if (te->item() && te->item()->id == doc && te->isVisible() && !te->isNotes())
            ed = te;
    if (!ed)
        return false;
    ed->setFocus();
    ed->moveCursor(QTextCursor::End);
    QTest::keyClicks(ed, what);
    return waitFor([&] { return ed->toPlainText().endsWith(what); });
}
static QByteArray textIn(const QString &folder, const QString &doc) { return contentOf(folder).value(QS("content/") + doc + QS("/text.md")); }

static void testClose(const QString &tmp)
{
    std::printf("== Quillbinder is closed on the PC that hosts, and a server is connected\n");
    Nas n(tmp);
    Here desk(tmp, QS("Desk"));
    Far tablet(tmp, QS("Tablet"));
    Service &svc = *desk.dev.svc;
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err) && letInAt(n.b, n.s, tablet), QS("the server, this program, and a tablet"), [&] { return err + n.says(); });
    check(desk.pair(tablet), QS("(the PC and the tablet know each other, too)"));
    const Made m = makeProject(tmp + QS("/mine"), QS("The Harbor"));
    const QString file = m.folder + QS("/The Harbor.qbx"), deskId = desk.dev.id->deviceId(), server = desk.dev.serverId();
    check(putOn(desk.dev, m.folder, &err) && n.hosts(QS("The Harbor")), QS("a project is on the server"), [&] { return err + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid, there = n.s.copyOf(uuid);
    check(offered(tablet, uuid), QS("(the tablet is offered it)"));
    const QString copy = take(tablet, uuid);
    check(isIn(tablet, uuid), QS("the tablet has it, too"), [&] { return dump(tablet.state(uuid)); });
    // the PC hosts, with both connected: as after an update of the server, or when it was chosen on the server's page
    const auto lead = [&] {
        return waitFor([&] {
            n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), deskId}});
            return waitFor([&] { return svc.isHosting(uuid) && HandToServer::serverFor(svc, uuid) == server; }, 5000);
        }, 40000) && isIn(tablet, uuid, 40000);
    };
    check(desk.w->openProject(file) && desk.w->project()->isFollower() && lead(), QS("the PC hosts it now, and it is open there"), [&] { return n.says(); });
    QString name;
    check(HandToServer::serverFor(svc, uuid, &name) == server && name == QLatin1String("NAS <1>") && HandToServer::projects(svc) == QStringList{uuid}, QS("the server could take it over at once"), name);

    check(type(desk, m.ch1, QS(" The last words of the evening.")), QS("(the writer types, and closes the program at once)"));
    Closed c = closeWindow(desk);
    check(c.closed && c.asked == 0 && !svc.isHosting(uuid) && svc.authority(uuid)->host() == server, QS("the window closes without a question, and the server hosts the project"), [&] { return told(c) + n.says(); });
    check(c.wait.isEmpty() || c.ms > 700, QS("... in a moment (%1 ms)").arg(c.ms), [&] { return told(c); });
    svc.stop(); // (the program ends)
    check(textIn(there, m.ch1).contains("The last words of the evening."), QS("the last words are on the server"), [&] { return QString::fromUtf8(textIn(there, m.ch1)); });
    check(contentOf(m.folder) == contentOf(there), QS("... and both folders are the same"));
    check(isIn(tablet, uuid, 5000), QS("the tablet goes on at once"), [&] { return dump(tablet.state(uuid)); });
    write(tablet, copy, m.ch2, QS("Written in bed, with the PC switched off."));
    tablet.run("close");
    check(waitFor([&] { return textIn(there, m.ch2).contains("Written in bed"); }), QS("... and what it writes is on the server"));
    check(svc.start(&err), QS("(the PC is started again)"), err);
    desk.w->show();
    check(desk.w->openProject(file) && waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("Written in bed")); }, 30000), QS("the PC has it when it is opened again"), [&] { return n.says(); });
    check(desk.w->project()->docs()->text(m.ch1)->toPlainText().endsWith(QS("The last words of the evening.")) && questionsOf(m.folder) == 0, QS("... nothing is asked, nothing is missing"));

    std::printf("== the server does not answer\n");
    check(lead(), QS("the PC hosts it again"), [&] { return n.says(); });
    check(type(desk, m.ch1, QS(" One more line.")), QS("(typed)"));
    const auto stand = [&](int signal) { ::kill(pid_t(n.s.proc->processId()), signal); };
    stand(SIGSTOP);
    c = closeWindow(desk, false, true);
    check(!c.closed && c.asked == 0 && !c.wait.isEmpty() && desk.w->isVisible() && desk.w->project() && svc.isHosting(uuid), QS("a window waits for it; Cancel: the program stays open, and hosts"), [&] { return told(c); });
    check(c.wait.contains(QLatin1String("\"NAS <1>\"")), QS("... it names the server"), c.wait);
    check(textIn(m.folder, m.ch1).contains("One more line."), QS("... what was typed is saved"));
    stand(SIGCONT);
    check(waitFor([&] { return textIn(there, m.ch1).contains("One more line."); }, 30000) && waitFor([&] { return HandToServer::serverFor(svc, uuid) == server; }, 60000) && type(desk, m.ch1, QS(" And another.")) && desk.w->project()->save(&err)
              && waitFor([&] { return textIn(there, m.ch1).contains("And another."); }, 30000), QS("it answers again: everything goes on"), [&] { return n.says(); });
    check(waitFor([&] { return isIn(tablet, uuid, 1000); }, 20000) && type(desk, m.ch1, QS(" Before the pause.")), QS("(typed)"));
    stand(SIGSTOP);
    c = closeWindow(desk);
    check(!c.closed && c.asked == 1 && c.question.contains(QLatin1String("The server \"NAS <1>\" did not take over")) && c.question.contains(QLatin1String("working on \"The Harbor\" through this device")) && c.ms < 25000,
          QS("nothing comes: after a while the question comes as before, and says why"), [&] { return told(c); });
    check(desk.w->isVisible() && svc.isHosting(uuid) && textIn(m.folder, m.ch1).contains("Before the pause."), QS("... No: the program stays open and hosts, and nothing is lost"));
    stand(SIGCONT);
    check(waitFor([&] { return textIn(there, m.ch1).contains("Before the pause.") && HandToServer::serverFor(svc, uuid) == server; }, 60000), QS("the server is there again, with everything"), [&] { return n.says(); });
    c = closeWindow(desk);
    check(c.closed && c.asked == 0 && !svc.isHosting(uuid), QS("closed now, it takes over"), [&] { return told(c) + n.says(); });

    std::printf("== \"Keep hosting when the last window is closed\", and no server\n");
    desk.w->show();
    check(desk.w->openProject(file) && lead(), QS("the PC hosts it again"), [&] { return n.says(); });
    svc.setKeepHosting(true);
    c = closeWindow(desk);
    check(c.closed && c.asked == 0 && svc.isHosting(uuid), QS("with the hosting kept, it stays with the PC"), [&] { return told(c); });
    svc.setKeepHosting(false);
    desk.w->show();
    check(desk.w->openProject(file) && n.s.stop() >= 0 && svc.isHosting(uuid) && waitFor([&] { return isIn(tablet, uuid, 1000) && HandToServer::projects(svc).isEmpty(); }, 30000), QS("the server is switched off"));
    c = closeWindow(desk);
    check(!c.closed && c.asked == 1 && c.wait.isEmpty() && !c.question.contains(QLatin1String("NAS")) && desk.w->isVisible(), QS("the question comes at once, because the tablet is connected"), [&] { return told(c); });
    c = closeWindow(desk, true);
    check(c.closed && c.asked == 1, QS("... Close: it closes"), [&] { return told(c); });
    tablet.end();
    desk.w->show();
    check(desk.w->openProject(file) && waitFor([&] {
        const auto l = svc.statusModel()->project(uuid).participants;
        return svc.isHosting(uuid) && std::none_of(l.begin(), l.end(), [](const ParticipantStatus &p) { return !p.thisDevice && p.online; });
    }, 40000), QS("(the tablet is off, too)"));
    c = closeWindow(desk);
    check(c.closed && c.asked == 0, QS("nobody is there: no question"), [&] { return told(c); });
}

static void testCloseKeys(const QString &tmp)
{
    std::printf("== the same with an encrypted project\n");
    Nas n(tmp);
    Here desk(tmp, QS("Desk"));
    Far tablet(tmp, QS("Tablet"));
    Service &svc = *desk.dev.svc;
    QString err;
    const QString deskId = desk.dev.id->deviceId();
    check(n.start() && letIn(n.b, n.s, desk.dev, &err) && letInAt(n.b, n.s, tablet), QS("the server, this program, and a tablet"), [&] { return err + n.says(); });
    check(n.lock({deskId}) && n.isOpen() && waitFor([&] { return svc.vaultOf(desk.dev.serverId()).open; }), QS("the server's locks are open"), [&] { return n.says(); });
    const Made m = makeProject(tmp + QS("/mine"), QS("The Lantern"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("The Lantern"));
    check(made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set) && putOn(desk.dev, m.folder, &err) && n.hosts(QS("The Lantern")),
          QS("an encrypted project is on the server"), [&] { return err + made.error + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid, vault = svc.vaultOf(desk.dev.serverId()).peer, file = m.folder + QS("/The Lantern.qbx");
    const auto lead = [&] {
        return waitFor([&] {
            n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), deskId}});
            return waitFor([&] { return svc.isHosting(uuid) && HandToServer::serverFor(svc, uuid) == vault; }, 5000);
        }, 40000);
    };
    check(desk.w->openProject(file) && lead(), QS("the PC hosts it now, and it is open there"), [&] { return n.says(); });
    QString name;
    check(HandToServer::serverFor(svc, uuid, &name) == vault && name == QLatin1String("NAS <1>"), QS("the server has the name that the writer knows"), name);
    check(type(desk, m.ch1, QS(" The lamp was lit.")), QS("(the writer types, and closes the program at once)"));
    Closed c = closeWindow(desk);
    check(c.closed && c.asked == 0 && !svc.isHosting(uuid) && svc.authority(uuid)->host() == vault, QS("the window closes without a question, and the server hosts the project"), [&] { return told(c) + n.says(); });
    svc.stop();
    check(contentOf(m.folder) == contentOf(n.copy(uuid)), QS("both folders are the same"));
    check(svc.start(&err), QS("(the PC is started again)"), err);
    desk.w->show();
    check(desk.w->openProject(file) && desk.w->project()->docs()->text(m.ch1)->toPlainText().endsWith(QS("The lamp was lit.")) && questionsOf(m.folder) == 0, QS("the last words are there, and nothing is asked"));

    std::printf("== ... and the server's locks are closed\n");
    check(lead(), QS("the PC hosts it again"), [&] { return n.says(); });
    qputenv("QB_TEST_AWAY", "1"); // (the PC does not open them by itself)
    check(n.again() && waitFor([&] { return pageSays(n.b) == QLatin1String("closed") && svc.isHosting(uuid) && svc.vaultOf(desk.dev.serverId()).heard && !svc.vaultOf(desk.dev.serverId()).open; }, 60000), QS("the server started again: it is connected, its locks are closed, and the PC hosts"),
          [&] { const auto v = svc.vaultOf(desk.dev.serverId()); return QS("%1, heard %2 open %3 hosting %4 ").arg(pageSays(n.b)).arg(v.heard).arg(v.open).arg(svc.isHosting(uuid)) + n.s.log; });
    check(HandToServer::projects(svc).isEmpty() && type(desk, m.ch1, QS(" The keeper slept.")), QS("it cannot take the project over"));
    c = closeWindow(desk);
    qunsetenv("QB_TEST_AWAY");
    check(c.closed && c.asked == 0 && c.wait.isEmpty() && svc.isHosting(uuid) && textIn(m.folder, m.ch1) != textIn(n.copy(uuid), m.ch1), QS("the window closes at once, nobody else is there, and the PC has the last words"), [&] { return told(c); });
}

static void testCloseNow(const QString &tmp)
{
    std::printf("== closed in the very moment in which the hosting moves\n");
    Nas n(tmp);
    Here desk(tmp, QS("Desk"));
    Service &svc = *desk.dev.svc;
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err), QS("the server and this program"), [&] { return err + n.says(); });
    const Made m = makeProject(tmp + QS("/mine"), QS("The Harbor"));
    const QString file = m.folder + QS("/The Harbor.qbx"), deskId = desk.dev.id->deviceId(), server = desk.dev.serverId();
    check(putOn(desk.dev, m.folder, &err) && n.hosts(QS("The Harbor")), QS("a project is on the server"), [&] { return err + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid, there = n.s.copyOf(uuid);
    const auto lead = [&] {
        desk.w->show();
        return desk.w->openProject(file) && waitFor([&] {
            n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), deskId}});
            return waitFor([&] { return svc.isHosting(uuid) && HandToServer::serverFor(svc, uuid) == server; }, 5000);
        }, 40000);
    };
    const auto stand = [&](int signal) { ::kill(pid_t(n.s.proc->processId()), signal); };
    const auto taken = [&](const Closed &c) { return c.closed && c.asked == 0 && !svc.isHosting(uuid) && svc.authority(uuid)->host() == server; };
    const auto arrives = [&](const char *words) { return waitFor([&] { return textIn(there, m.ch1).contains(words) && textIn(m.folder, m.ch1) == textIn(there, m.ch1); }); };

    check(lead() && type(desk, m.ch1, QS(" The first evening.")), QS("the PC hosts it, and the writer types"), [&] { return n.says(); });
    // a slow machine: when the server's word comes that it hosts, the clock of HandToServer is due in the same round, before the sessions follow
    // (Service::followNewHost: one turn later)
    int moved = 0;
    bool still = false;
    const auto c1 = QObject::connect(svc.authority(uuid), &Authority::hostChanged, svc.authority(uuid), [&](const QString &host, qint64) {
        moved += host == server;
        still = svc.isHosting(uuid) && !svc.authority(uuid)->isHost();
    });
    QTimer slow;
    QObject::connect(&slow, &QTimer::timeout, &slow, [&] {
        if (svc.authority(uuid)->state() == AuthState::Retired)
            QThread::msleep(150);
    });
    slow.start(1);
    Closed c = closeWindow(desk);
    slow.stop();
    QObject::disconnect(c1);
    check(moved == 1 && still, QS("(the server hosts, and this device's sessions have not followed yet)"), QS("%1 %2").arg(moved).arg(still));
    check(taken(c), QS("the window closes without a question"), [&] { return told(c) + n.says(); });
    check(arrives("The first evening."), QS("... the last words are on the server"));

    check(lead() && type(desk, m.ch1, QS(" The second evening.")), QS("the PC hosts it again, and the writer types"), [&] { return n.says(); });
    // the hosting is on its way already (the server's page, or by itself after a minute): signed, and the server's answer is not there yet
    const auto c2 = QObject::connect(svc.authority(uuid), &Authority::stateChanged, svc.authority(uuid), [&](AuthState s) {
        if (s == AuthState::Retired)
            stand(SIGSTOP);
    });
    check(svc.transferHosting(uuid, server, &err) && waitFor([&] { return svc.authority(uuid)->state() == AuthState::Retired; }) && svc.isHosting(uuid), QS("(the hosting is on its way to the server)"), err);
    QObject::disconnect(c2);
    QTimer::singleShot(1200, desk.w, [&] { stand(SIGCONT); });
    c = closeWindow(desk);
    stand(SIGCONT);
    check(taken(c) && c.wait.contains(QLatin1String("\"NAS <1>\"")), QS("the window waits for it, and closes without a question"), [&] { return told(c) + n.says(); });
    check(arrives("The second evening."), QS("... what was typed is on the server"), [&] { return QString::fromUtf8(textIn(there, m.ch1)); });

    // the server was connected a moment ago, and has not said that its copy is complete
    check(lead(), QS("the PC hosts it again"), [&] { return n.says(); });
    const auto justNow = [&] { return svc.isRunning() && HandToServer::serverFor(svc, uuid, nullptr, false) == server && HandToServer::serverFor(svc, uuid).isEmpty(); };
    const bool caught = waitFor([&] {
        svc.setKeepHosting(true);
        const bool away = desk.w->close();
        svc.stop();
        svc.setKeepHosting(false);
        const auto c3 = QObject::connect(&svc, &Service::projectChanged, &svc, [&] {
            if (justNow())
                stand(SIGSTOP);
        });
        const bool there = away && svc.start(&err) && waitFor(justNow, 40000);
        QObject::disconnect(c3);
        pause(300); // (what the server had sent before it stood still)
        if (there && justNow())
            return true;
        stand(SIGCONT);
        desk.w->show();
        return !desk.w->openProject(file) || !lead();
    }, 120000);
    desk.w->show();
    check(caught && desk.w->openProject(file) && justNow() && type(desk, m.ch1, QS(" The third evening.")), QS("(the server is connected, and is still looking at its copy)"), [&] { return err + n.says(); });
    c = closeWindow(desk);
    check(!c.closed && c.asked == 1 && c.ms > 4000 && c.ms < 15000 && c.question.contains(QLatin1String("The server \"NAS <1>\" did not take over")) && svc.isHosting(uuid),
          QS("it takes long (a first copy, say): the question comes after a few seconds, and No keeps the window open"), [&] { return told(c); });
    check(justNow(), QS("(... it is still so)"));
    QTimer::singleShot(1200, desk.w, [&] { stand(SIGCONT); });
    c = closeWindow(desk);
    stand(SIGCONT);
    check(taken(c), QS("the window waits a moment for it, and closes without a question"), [&] { return told(c) + n.says(); });
    check(arrives("The third evening."), QS("... the last words are on the server"));
}

static void testVotes(const QString &tmp)
{
    std::printf("== the server was away, and this device asked in vain for the votes of the others\n");
    Nas n(tmp);
    Here desk(tmp, QS("Desk"));
    Far tablet(tmp, QS("Tablet"));
    Service &svc = *desk.dev.svc;
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err) && letInAt(n.b, n.s, tablet) && desk.pair(tablet), QS("the server, this program, and a tablet"), [&] { return err + n.says(); });
    const Made m = makeProject(tmp + QS("/mine"), QS("The Harbor"));
    const QString file = m.folder + QS("/The Harbor.qbx"), server = desk.dev.serverId();
    check(putOn(desk.dev, m.folder, &err) && n.hosts(QS("The Harbor")), QS("a project is on the server"), [&] { return err + n.says(); });
    RegistryEntry e;
    svc.registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid, there = n.s.copyOf(uuid);
    check(offered(tablet, uuid), QS("(the tablet is offered it)"));
    take(tablet, uuid);
    check(isIn(tablet, uuid) && desk.w->openProject(file) && desk.w->project()->isFollower(), QS("the tablet has it, too, and it is open on the PC"), [&] { return dump(tablet.state(uuid)); });
    tablet.end();
    const auto a = [&] { return svc.authority(uuid); };
    const auto follows = [&] { return a() && a()->host() == server && svc.clientSession(uuid) && svc.clientSession(uuid)->state() == ClientSession::State::Ready && svc.clientSession(uuid)->replicaReady(); };
    n.s.killIt();
    pause(50000);
    check(a()->record().votes.isEmpty() && !svc.isHosting(uuid), QS("the tablet is off, and the server lost its power: the PC asks nobody for a vote while nobody is there"), QString::number(a()->record().votes.size()));
    // ... a version up to 0.115.0 did, every 15 seconds, and kept the votes for itself in the project
    const qint64 epoch = a()->epoch();
    const bool away = desk.w->close();
    svc.stop();
    const QString record = m.folder + QS("/livesync/authority.json");
    QJsonObject r = QJsonDocument::fromJson(readAll(record)).object(), votes;
    for (int i = 1; i <= 16; ++i)
        votes.insert(QString::number(epoch + i), desk.dev.id->deviceId());
    r.insert(QS("votes"), votes);
    r.insert(QS("highest"), double(epoch + 16));
    r.insert(QS("saves"), r.value(QS("saves")).toDouble() + 1);
    check(away && putFile(record, QJsonDocument(r).toJson()) && svc.start(&err) && a()->record().votes.size() == 16, QS("(a project that was open on the PC for some minutes in such a version)"), err);
    desk.w->show();
    check(n.start() && desk.w->openProject(file) && waitFor([&] { return n.hosts(QS("The Harbor")) && follows(); }, 60000), QS("the server is there again, and hosts"), [&] { return n.says(); });
    pause(3000); // (the server hears that the PC's copy is complete)
    check(n.s.stop() >= 0 && waitFor([&] { return svc.isHosting(uuid); }, 10000) && a()->record().highest > a()->epoch() + 1, QS("the server is updated: the PC hosts meanwhile"));
    check(n.start() && waitFor([&] { return HandToServer::serverFor(svc, uuid) == server; }, 60000), QS("... and it is connected again"), [&] { return n.says(); });
    check(type(desk, m.ch1, QS(" The last words.")), QS("(typed)"));
    const Closed c = closeWindow(desk);
    check(c.closed && c.asked == 0 && !svc.isHosting(uuid), QS("the window closes without a question, and the server hosts the project"), [&] { return told(c) + n.says(); });
    check(waitFor([&] { return textIn(there, m.ch1).contains("The last words."); }), QS("... with the last words"));

    // the same by itself, a minute after the server is there again
    desk.w->show();
    check(desk.w->openProject(file) && waitFor(follows, 30000), QS("(the PC follows)"));
    pause(3000);
    check(n.s.stop() >= 0 && waitFor([&] { return svc.isHosting(uuid); }, 10000) && a()->record().highest > a()->epoch() + 1 && n.start() && n.hosts(QS("The Harbor"), 100000), QS("the server is updated once more, and gets the hosting back by itself"), [&] { return n.says(); });

    // the PC is switched off while it hosts: the server's page says so, and the server hosts as soon as one more device is there
    desk.w->show();
    check(desk.w->openProject(file) && waitFor(follows, 30000), QS("(the PC follows)"));
    pause(3000);
    check(n.s.stop() >= 0 && waitFor([&] { return svc.isHosting(uuid); }, 10000) && n.start() && waitFor([&] { return n.b.live().contains(QLatin1String("hosts it. The copy here is up to date")); }, 40000), QS("(the PC hosts, and the server follows)"), [&] { return n.says(); });
    svc.stop();
    const auto gone = [&] { return n.b.live().contains(QLatin1String("hosts it and cannot be reached now")); };
    const bool said = waitFor(gone, 30000);
    pause(12000);
    check(said && gone(), QS("the PC is off: the page says that it cannot be reached, and goes on saying so"), [&] { return n.says(); });
    tablet.start();
    check(n.hosts(QS("The Harbor"), 100000), QS("the tablet is switched on: the server hosts the project"), [&] { return n.says(); });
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
    const QStringList parts = qEnvironmentVariable("QB_V0115H_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("back"), testBack}, {QS("close"), testClose}, {QS("closekeys"), testCloseKeys}, {QS("closenow"), testCloseNow}, {QS("votes"), testVotes}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (tools/run-all-tests.sh reads the last line)
    return failures ? 1 : 0;
}
