// 0.113.0: projects with keys of their own on a Quillbinder server (nas-server/, collab/KeyAccess.h): the server is one device among others. It has access
// to the projects that are put on it and to no other one, it never lets a device in, and the locks say only which devices open it. The real server runs as
// a process of its own, and each device is one as well. Checks:
//   puton      a project goes on the server without a file being encrypted anew; a device without a tick sees the title, asks, and is let in by the PC
//              through the server, with six digits; the server alone lets nobody in; a device that is taken off; the locks closed and open again
//   off        a project is taken off the server: a new key, and what the server still has does not open what is written afterwards
//   mixed      projects of before 0.113 beside them: for the ticked devices alone; a tick that comes and goes changes nothing for the others
//   emergency  the Emergency Opening with a device's own key
//   over       a project of before 0.113 that is on the server is changed over in the window of the PC (Change Over...): the server puts the old version
//              aside first, takes the new keys, and encrypts everything once more; the ticked tablet goes on; the page deletes the old version
//   leftlive,  a project that the PC shared before Live Sync (or the whole program) was set up anew goes on the server and
//   leftall    keeps every text: the program asks, and puts aside what the earlier sharing left
//   leftcopy   the same project saved as a new one, and one restored from a backup, have nothing of the sharing, and what was not sent yet
//   leftwho    a folder that really is another device's: a paired one, one that is not paired, and one that stops
//   leftwindow the look, the options, the labels, and the window's places of the project stay when "livesync" is moved out
//   leftswitches  the switches and the sync server of Live Sync stay, too; what ends with the sharing (its own sync server, the devices' rights, the answer
//              about the fonts); and OK in File > Options, "This project", leaves the switches as they were set
//   leftheld   (Windows) a file of the earlier sharing is open in another program: nothing is moved as long as it is, all of it afterwards
//   syncednas,  0.114.0: a sync program writes into the folder of the PC, of a project that the server hosts, and of one that the PC shares itself; with a
//   syncedhost  server or a tablet of an earlier version as well (QB_TEST_NAS_PROGRAM, QB_TEST_DEVICE_PROGRAM_TABLET)
// Built without QB_NAS_SERVER (without the server program) it has the parts leftcopy, leftwho, leftheld, leftwindow, leftswitches, and syncedhost.
//   ./qb_v0113n_tests /tmp/shots        (QB_V0113N_PART=<puton|off|...>[,...] runs those parts)
static const char *kSuite = "v0113n";
#include "keys_here_fixture.h"
#ifdef QB_NAS_SERVER
#include "nas_locks_fixture.h"
#endif

#include "core/SettingsLayer.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/OptionsDialog.h"
#include "ui/ProjectLook.h"
#include "ui/PutOnServerDialog.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QThread>
#include <QTimer>

#ifdef QB_NAS_SERVER
static bool letInAt(Browser &b, Server &s, Far &d)
{
    if (b.press("/pair").status != 303 || !is(d.run("pair", {{QS("port"), int(s.port)}}), "ok"))
        return false;
    const QString code = text(d.run("code"), "code");
    QString shown;
    waitFor([&] {
        static const QRegularExpression re(QS("id=\"code\">([0-9 ]+)<"));
        shown = re.match(b.live()).captured(1);
        return !shown.isEmpty();
    }, 3000);
    if (code.isEmpty() || shown != code)
        return false;
    b.press("/pair/yes", {{QS("code"), shown}});
    return is(d.run("confirm"), "ok");
}

// the server with its page; its locks: the devices that are ticked, and nothing else (or a key file)
struct Nas {
    Server s;
    Browser b;
    LocksForm f;
    explicit Nas(const QString &tmp) : s(tmp + QS("/nas")), f{b}
    {
        s.env = {{QS("QUILLBINDER_PASSWORD"), QS("page password")}, {QS("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
                 {QS("QB_TEST_NAS_LOOK_MS"), QS("300")}, {QS("QB_TEST_NAS_GONE_MS"), QS("2500")}};
        b.port = s.page;
    }
    bool start() { return s.start() && (b.cookie.clear(), b.login(QS("page password"))); }
    bool again() { return s.stop() >= 0 && start(); }
    bool lock(const QStringList &devices, const QString &file = QString())
    {
        b.get("/");
        b.get("/locks");
        return waitFor([&] {
            QStringList there;
            for (const auto &x : f.boxes())
                there << x.first.mid(7);
            return std::all_of(devices.begin(), devices.end(), [&](const QString &d) { return there.contains(d); });
        }, 20000) && f.set(file.isEmpty(), file, false, devices) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); });
    }
    bool isOpen(int ms = 20000) { return waitFor([&] { return pageSays(b) == QLatin1String("open"); }, ms); }
    QString copy(const QString &uuid) const
    {
        QDirIterator it(s.data + QS("/encrypted/projects/") + uuid, {QS("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
    bool hosts(const QString &title, int ms = 90000)
    {
        return waitFor([&] {
            const QString l = b.live();
            const int at = int(l.indexOf(QS("<h3>") + title));
            return at >= 0 && l.indexOf(QLatin1String("This server hosts it"), at) > 0 && l.indexOf(QLatin1String("This server hosts it"), at) < l.indexOf(QLatin1String("</li>"), at);
        }, ms);
    }
    QString says()
    {
        s.readLog();
        return b.live() + QLatin1Char('\n') + s.log;
    }
};

static QJsonObject put(Far &d, const QString &folder) { return d.run("put", {{QS("folder"), folder}}); }
static bool offered(Far &d, const QString &uuid, int ms = 15000)
{
    return waitFor([&] {
        d.run("fetch");
        pause(200);
        return d.run("server").value(QS("remote")).toObject().contains(uuid);
    }, ms);
}
static QString take(Far &d, const QString &uuid) { return text(d.run("take", {{QS("uuid"), uuid}}), "folder"); }
// the texts of a project, as they lie on the drive
static QMap<QString, QByteArray> contentOf(const QString &folder)
{
    QMap<QString, QByteArray> m;
    for (const QString &f : filesOf(folder))
        if (f.startsWith(QLatin1String("content/")))
            m.insert(f, readAll(folder + QLatin1Char('/') + f));
    return m;
}
// the owner lets a device in that this owner's device has never met: both show the same digits
static bool letInByDigits(Far &owner, Far &d, const QString &uuid, const pk::Right right)
{
    if (!asks(owner, uuid, d.id, 30000) || !is(owner.run("letin", {{QS("uuid"), uuid}, {QS("device"), d.id}, {QS("right"), pk::rightWord(right)}}), "ok"))
        return false;
    const auto code = [&](Far &x) { return x.state(uuid).value(QS("codes")).toArray().first().toObject().value(QS("code")).toString(); };
    QString a, b;
    if (!waitFor([&] { return !(a = code(owner)).isEmpty() && !(b = code(d)).isEmpty(); }) || a != b)
        return false;
    d.run("digits", {{QS("uuid"), uuid}, {QS("device"), owner.id}, {QS("same"), true}});
    owner.run("digits", {{QS("uuid"), uuid}, {QS("device"), d.id}, {QS("same"), true}});
    return isIn(d, uuid, 30000);
}

// ================================================================== puton

static void testPutOn(const QString &tmp)
{
    std::printf("== a project with keys of its own goes on the server\n");
    Nas n(tmp);
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet")), phone(tmp, QS("Phone"));
    check(letInAt(n.b, n.s, desk) && letInAt(n.b, n.s, tablet) && letInAt(n.b, n.s, phone), QS("three devices are let in at the server; they do not know each other"), [&] { return n.says(); });
    check(n.lock({desk.id}), QS("only the PC is ticked in the locks"), [&] { return n.f.live(); });
    check(waitFor([&] { return is(desk.run("server"), "open") && is(tablet.run("server"), "open") && !text(tablet.run("server"), "peer").isEmpty() && !text(phone.run("server"), "peer").isEmpty(); }),
          QS("every device learns the server's second name, with a tick or without"), [&] { return dump(tablet.run("server")) + n.says(); });
    check(is(desk.run("server"), "ticked") && !is(tablet.run("server"), "ticked"), QS("... and whether it is ticked"));
    n.b.get("/");
    n.b.get("/locks");
    check(waitFor([&] { return n.f.knows(text(desk.run("server"), "own")) && n.f.knows(text(tablet.run("server"), "own")); }), QS("the page shows each device's own key, which nobody had to make"), [&] { return n.f.live(); });
    check(n.b.live().count(QLatin1String("It cannot open the locks")) == 2 && !n.b.live().contains(QLatin1String("It gets no encrypted projects")), QS("... and says that two of them cannot open the locks"), [&] { return n.b.live(); });

    const QJsonObject m = desk.run("make", {{QS("name"), QS("My Novel")}}), other = desk.run("make", {{QS("name"), QS("Diary")}});
    const QString folder = text(m, "folder"), doc = text(m, "doc"), doc2 = text(m, "doc2");
    const QMap<QString, QByteArray> before = contentOf(folder);
    const QJsonObject p = put(desk, folder);
    const QString uuid = text(p, "uuid");
    check(is(p, "ok") && n.hosts(QS("My Novel")), QS("\"My Novel\" is put on the server, and the server hosts it"), [&] { return dump(p) + n.says(); });
    const QMap<QString, QByteArray> after = contentOf(folder);
    QStringList changed;
    for (auto it = before.begin(); it != before.end(); ++it)
        if (after.value(it.key()) != it.value())
            changed << it.key();
    check(before.size() >= 2 && changed.isEmpty() && sealedOtherwise(n.copy(uuid)).isEmpty(), QS("... without a text being encrypted once more: there are still two keys, the project's own"),
          [&] { return QS("%1 files; changed: ").arg(before.size()) + changed.join(QLatin1Char(' ')) + QS("; sealed otherwise: ") + sealedOtherwise(n.copy(uuid)).join(QLatin1Char(' ')); });
    const QJsonObject st = desk.state(uuid, folder);
    check(st.value(QS("devices")).toObject().size() == 2 && st.value(QS("devices")).toObject().value(QS("NAS <1> (encrypted)")).toString() == QLatin1String("server"), QS("the server has access as one device more, as a server"), dump(st));
    check(!folderHas(n.s.data, QS("lighthouse")), QS("nothing readable lies on the NAS"));
    check(!folderHas(n.s.data, QS("Diary")), QS("... and nothing at all of the project that was not put there"));

    std::printf("== a device without a tick\n");
    check(offered(tablet, uuid), QS("the tablet sees the title, as with every project of the server"), [&] { return dump(tablet.run("server")) + n.says(); });
    const QString copy = take(tablet, uuid);
    check(asks(desk, uuid, tablet.id, 20000), QS("it wants to open it: the server passes the question on to the PC"), [&] { return dump(tablet.state(uuid)) + n.says(); });
    const QJsonObject a = askOf(desk, uuid, tablet.id);
    check(text(a, "name") == QLatin1String("Tablet") && !is(a, "paired") && is(a, "there"), QS("... with the device's name"), dump(a));
    pause(1500);
    check(is(tablet.state(uuid), "needs") && filesOf(copy).filter(QS("content/")).isEmpty(), QS("until then it gets nothing"), dump(tablet.state(uuid)));
    check(letInByDigits(desk, tablet, uuid, pk::Right::Own), QS("Allow, and the same six digits on both: it is in"), [&] { return dump(desk.state(uuid)) + dump(tablet.state(uuid)) + n.says(); });
    check(reads(tablet, copy, doc, QS("lighthouse")), QS("... and reads the text"), [&] { return dump(tablet.state(uuid, copy)); });
    write(tablet, copy, doc, QS("Written on the tablet."));
    check(reads(desk, folder, doc, QS("Written on the tablet.")), QS("... and what it writes gets to the PC"));
    check(contentOf(folder).value(QS("content/") + doc2 + QS("/text.md")) == before.value(QS("content/") + doc2 + QS("/text.md")) && !n.b.live().contains(QLatin1String("being encrypted once more")), QS("nothing was encrypted once more for it"), [&] { return QS("%1 files, before: %2\n").arg(contentOf(folder).size()).arg(before.size()) + n.b.live(); });

    std::printf("== the server lets nobody in\n");
    desk.run("close");
    tablet.run("close");
    desk.run("stop");
    tablet.run("stop");
    check(offered(phone, uuid), QS("the PC and the tablet are off; the phone sees the title"));
    const QString third = take(phone, uuid);
    check(waitFor([&] { return is(phone.state(uuid), "needs"); }), QS("... and waits"), [&] { return dump(phone.state(uuid)); });
    pause(3000);
    check(is(phone.state(uuid), "needs") && !is(phone.state(uuid), "ready") && filesOf(third).filter(QS("content/")).isEmpty(), QS("... for as long as none of the project's devices is there"), [&] { return dump(phone.state(uuid)); });
    tablet.run("start");
    check(asks(tablet, uuid, phone.id, 60000), QS("the tablet comes back, and is asked"), [&] { return dump(tablet.state(uuid)) + n.says(); });
    tablet.run("refuse", {{QS("uuid"), uuid}, {QS("device"), phone.id}});
    check(waitFor([&] { return phone.state(uuid).value(QS("waits")).toArray().first().toObject().value(QS("state")).toInt() == KeyAccess::Wait::Refused; }), QS("a no there: the phone stays out"), [&] { return dump(phone.state(uuid)); });

    std::printf("== the locks\n");
    check(n.again() && !n.isOpen(5000), QS("the server starts again: the tablet, without a tick, opens nothing"), [&] { return n.b.live(); });
    check(n.b.live().contains(QLatin1String("The server waits for one of these devices: Desk.")), QS("... the page names the one that it waits for"), [&] { return n.b.live(); });
    // (the tablet may host the project meanwhile: the server gets it back)
    desk.run("start");
    check(n.isOpen() && n.hosts(QS("My Novel"), 120000), QS("the PC opens the lock with its own key, and the server hosts the project again"), [&] { return n.says(); });
    write(desk, folder, doc2, QS("Written after the start."));
    check(reads(tablet, copy, doc2, QS("Written after the start."), 90000), QS("... and everybody goes on"), [&] { return dump(tablet.state(uuid)) + n.says(); });

    std::printf("== the tablet is taken off\n");
    const QString key = text(desk.state(uuid, folder), "current");
    const QJsonObject away = desk.run("away", {{QS("uuid"), uuid}, {QS("folder"), folder}, {QS("device"), tablet.id}});
    check(is(away, "ok") && waitFor([&] { return text(desk.state(uuid, folder), "current") != key; }), QS("on the PC the tablet's access is taken away"), [&] { return dump(away) + dump(desk.state(uuid, folder)); });
    const QString key2 = text(desk.state(uuid, folder), "current");
    const auto allNew = [&](const QString &where) {
        const QStringList now = crypto::messageKeyIds(where + QLatin1Char('/') + QDir(where).entryList({QS("*.qbx")}, QDir::Files).value(0));
        return crypto::settingsOf(where).recipients.writer == key2 && now.size() == 2 && sealedOtherwise(where).isEmpty();
    };
    check(waitFor([&] { return allNew(n.copy(uuid)) && allNew(folder); }, 60000), QS("the server encrypts everything with the new key, by itself, and the PC gets it"), [&] { return sealedOtherwise(n.copy(uuid)).join(QLatin1Char(' ')) + n.says(); });
    write(desk, folder, doc, QS("Not for the tablet."));
    pause(1500);
    check(!tablet.text(copy, doc).contains(QS("Not for the tablet.")) && !offered(tablet, uuid, 2500), QS("the tablet gets nothing new, and is not offered the project by itself"), [&] { return dump(tablet.state(uuid)); });
    n.b.press("/project/backup", {{QS("project"), uuid}});
    QString zip;
    check(waitFor([&] {
        QDirIterator it(n.s.backups, {QS("*.zip")}, QDir::Files, QDirIterator::Subdirectories);
        zip = it.hasNext() ? it.next() : QString();
        return !zip.isEmpty() && n.b.live().contains(QLatin1String("Last backup: 2"));
    }, 30000), QS("the server makes a backup"), [&] { return n.says(); });
    desk.run("close");
    desk.run("stop");
    check(n.again() && !n.isOpen(3000), QS("the locks are closed again"));
    desk.run("start");
    check(n.isOpen() && n.hosts(QS("My Novel"), 120000), QS("... and open: the server has the new key as well"), [&] { return n.says(); });
    write(desk, folder, doc, QS("The last word."));
    check(waitFor([&] { return contentOf(n.copy(uuid)).value(QS("content/") + doc + QS("/text.md")) == contentOf(folder).value(QS("content/") + doc + QS("/text.md")); }, 30000), QS("... and takes what is written"));
}

// ================================================================== off

static void testOff(const QString &tmp)
{
    std::printf("== a project is taken off the server\n");
    Nas n(tmp);
    Far desk(tmp, QS("Desk"));
    check(n.start() && letInAt(n.b, n.s, desk) && n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("the server and the PC"), [&] { return n.says(); });
    const QJsonObject m = desk.run("make", {{QS("name"), QS("My Novel")}});
    const QString folder = text(m, "folder"), doc = text(m, "doc");
    const QJsonObject p = put(desk, folder);
    const QString uuid = text(p, "uuid");
    check(is(p, "ok") && n.hosts(QS("My Novel")), QS("the project is on the server"), [&] { return dump(p) + n.says(); });
    const QString server = text(desk.run("server"), "peer"), key = text(desk.state(uuid, folder), "current");
    check(!is(desk.run("away", {{QS("uuid"), uuid}, {QS("folder"), folder}, {QS("device"), server}}), "ok"), QS("the server's access cannot be taken away while it hosts the project"));
    check(waitFor([&] { return n.b.live().contains(QS("<option value=\"%1\">").arg(desk.id)); }) && n.b.press("/project/host", {{QS("project"), uuid}, {QS("device"), desk.id}}).status == 303
              && waitFor([&] { return is(desk.state(uuid), "hosting"); }, 30000),
          QS("Transfer Hosting on the server's page: the PC hosts it"), [&] { return n.says(); });
    desk.run("role", {{QS("uuid"), uuid}, {QS("device"), server}, {QS("role"), QS("none")}});
    check(waitFor([&] { const QJsonObject s = desk.state(uuid, folder); return text(s, "current") != key && is(s, "sealed") && s.value(QS("devices")).toObject().size() == 1; }, 30000),
          QS("the server gets None: the project has a new key, and the server is no device of it any more"), [&] { return dump(desk.state(uuid, folder)); });
    write(desk, folder, doc, QS("Not for the server."));
    check(waitFor([&] { const QString l = n.b.live(); return !l.contains(QLatin1String("<h3>My Novel")) && l.contains(QLatin1String("was taken off the server")); }, 60000), QS("... it leaves the server's page, with a note"), [&] { return n.says(); });
    const QString old = n.copy(uuid);
    check(!old.isEmpty() && contentOf(old).value(QS("content/") + doc + QS("/text.md")) != contentOf(folder).value(QS("content/") + doc + QS("/text.md"))
              && crypto::settingsOf(old).recipients.writer == key,
          QS("the last copy stays on the NAS, with the old key and without what was written since"));
    check(sealedOtherwise(folder).isEmpty(), QS("everything on the PC is encrypted with the new key"), [&] { return sealedOtherwise(folder).join(QLatin1Char(' ')); });
    const QJsonObject p2 = put(desk, folder);
    check(is(p2, "ok") && n.hosts(QS("My Novel")), QS("it can be put there once more"), [&] { return dump(p2) + dump(desk.state(uuid, folder)) + n.says(); });
    check(waitFor([&] { return n.copy(uuid) != QString() && desk.text(folder, doc).contains(QS("Not for the server.")); }), QS("... with everything in it"));
}

// ================================================================== mixed

static void testMixed(const QString &tmp)
{
    std::printf("== a project of before 0.113 beside one with keys of its own\n");
    Nas n(tmp);
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    const QJsonObject older = desk.run("old", {{QS("name"), QS("Older Novel")}}), newer = desk.run("make", {{QS("name"), QS("New Novel")}});
    check(is(older, "ok") && is(newer, "ok"), QS("(the two projects)"), dump(older) + dump(newer));
    check(n.start() && letInAt(n.b, n.s, desk) && letInAt(n.b, n.s, tablet) && n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open") && is(tablet.run("server"), "open"); }), QS("the server, the PC with a tick, the tablet without"),
          [&] { return n.says(); });
    const QJsonObject p1 = put(desk, text(older, "folder")), p2 = put(desk, text(newer, "folder"));
    const QString u1 = text(p1, "uuid"), u2 = text(p2, "uuid"), doc1 = text(older, "doc"), doc2 = text(newer, "doc");
    check(is(p1, "ok") && is(p2, "ok") && n.hosts(QS("Older Novel")) && n.hosts(QS("New Novel")), QS("both are on the server"), [&] { return dump(p1) + dump(p2) + n.says(); });
    check(offered(tablet, u2) && !offered(tablet, u1, 2500), QS("the tablet is offered the new one, and not the older one"), [&] { return dump(tablet.run("server")); });
    const QString copy2 = take(tablet, u2);
    check(letInByDigits(desk, tablet, u2, pk::Right::Own) && reads(tablet, copy2, doc2, QS("lighthouse")), QS("it is let in to the new one"), [&] { return dump(tablet.state(u2)) + n.says(); });
    const QJsonObject own = tablet.run("old", {{QS("name"), QS("Tablet's Older Novel")}});
    check(tablet.run("server", {{QS("folder"), text(own, "folder")}}).value(QS("refusal")).toInt() == int(PutOnServer::Refusal::NotTicked), QS("an older project of its own cannot go on the server without the tick: the program says why"));
    const QJsonObject no = put(tablet, text(own, "folder"));
    check(!is(no, "ok") && text(no, "error").contains(QLatin1String("ticked in its locks")), QS("... in words"), dump(no));

    std::printf("== the tick comes\n");
    check(n.lock({desk.id, tablet.id}), QS("the tablet is ticked"), [&] { return n.f.live(); });
    check(offered(tablet, u1, 40000), QS("it is offered the older one, too"), [&] { return dump(tablet.run("server")) + n.says(); });
    const QString copy1 = take(tablet, u1);
    check(isIn(tablet, u1, 30000) && reads(tablet, copy1, doc1, QS("lighthouse")), QS("... and reads it without a question"), [&] { return dump(tablet.state(u1)) + n.says(); });
    write(tablet, copy1, doc1, QS("Written in the older one."));
    check(reads(desk, text(older, "folder"), doc1, QS("Written in the older one.")), QS("... and writes in it"));
    check(sealedOtherwise(n.copy(u2)).isEmpty() && sealedOtherwise(text(newer, "folder")).isEmpty(), QS("the new one stays encrypted to its own two keys"));

    std::printf("== and goes\n");
    tablet.run("close");
    check(n.lock({desk.id}), QS("the tick is taken away"), [&] { return n.f.live(); });
    write(desk, text(older, "folder"), doc1, QS("Not for the tablet."));
    write(desk, text(newer, "folder"), doc2, QS("For both of them."));
    check(reads(tablet, copy2, doc2, QS("For both of them."), 30000), QS("the tablet goes on with the new project"), [&] { return dump(tablet.state(u2)) + n.says(); });
    pause(1500);
    check(!tablet.text(copy1, doc1).contains(QS("Not for the tablet.")) && !offered(tablet, u1, 2500), QS("... and gets nothing more of the older one"), [&] { return dump(tablet.state(u1)) + n.says(); });
    check(!n.b.live().contains(QLatin1String("It is being removed")), QS("nothing of this is a removal for the page"), [&] { return n.b.live(); });
    // a stolen tablet: it goes on the page as well
    check(n.b.press("/device/remove", {{QS("device"), tablet.id}}).status == 303 && waitFor([&] { return !n.b.live().contains(QLatin1String("<h3>Tablet")); }), QS("the tablet is removed on the server's page"), [&] { return n.b.live(); });
    write(desk, text(newer, "folder"), doc2, QS("Only for the PC."));
    pause(2000);
    check(!tablet.text(copy2, doc2).contains(QS("Only for the PC.")), QS("... and gets nothing more from the server"));
    check(desk.state(u2, text(newer, "folder")).value(QS("devices")).toObject().contains(QS("Tablet")), QS("... but its access to the project ends only when one of the writer's devices takes it away"));
}

// ================================================================== emergency

static void testEmergency(const QString &tmp)
{
    std::printf("== an Emergency Opening with the device's own key\n");
    Nas n(tmp);
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    const QString keyFile = tmp + QS("/quillbinder-key.txt");
    {
        QFile k(keyFile);
        k.open(QIODevice::WriteOnly);
        k.write(LockBox::newKeyFile());
    }
    check(n.start() && letInAt(n.b, n.s, desk) && letInAt(n.b, n.s, tablet) && n.lock({desk.id}, QS("test:") + keyFile), QS("the lock is a key file; the PC is ticked"), [&] { return n.says(); });
    check(waitFor([&] { return is(desk.run("server"), "open"); }), QS("(the PC knows the server's second name)"));
    const QJsonObject m = desk.run("make", {{QS("name"), QS("My Novel")}}), p = put(desk, text(m, "folder"));
    check(is(p, "ok") && n.hosts(QS("My Novel")), QS("a project is on the server"), [&] { return dump(p) + n.says(); });
    QFile::remove(keyFile);
    check(waitFor([&] { return pageSays(n.b) == QLatin1String("closed"); }, 20000), QS("the key file is gone: the server closes"), [&] { return n.b.live(); });
    n.b.press("/locks/emergency");
    check(waitFor([&] { return desk.logged(QString(), QS("server emergency")); }, 30000), QS("Emergency Opening: the PC asks its writer"), [&] { return n.says(); });
    check(!tablet.logged(QString(), QS("server emergency")), QS("... the tablet, without a tick, has no key for it and asks nothing"));
    desk.run("answer", {{QS("kind"), QS("emergency")}, {QS("allow"), true}});
    check(waitFor([&] { return n.b.live().contains(QLatin1String("Open, by an Emergency Opening")); }, 20000), QS("Allow: the server is open"), [&] { return n.b.live(); });
    check(n.hosts(QS("My Novel"), 120000), QS("... and hosts the project again"), [&] { return n.says(); });
    write(desk, text(m, "folder"), text(m, "doc"), QS("After the emergency."));
    check(waitFor([&] { return contentOf(n.copy(text(p, "uuid"))).value(QS("content/") + text(m, "doc") + QS("/text.md")) == contentOf(text(m, "folder")).value(QS("content/") + text(m, "doc") + QS("/text.md")); }, 30000),
          QS("... and takes what is written"));
}

// ================================================================== over

static void testOver(const QString &tmp)
{
    std::printf("== a project of before 0.113 on the server is changed over\n");
    Nas n(tmp);
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet")), phone(tmp, QS("Phone"));
    QString err;
    check(n.start() && letIn(n.b, n.s, desk.dev, &err) && letInAt(n.b, n.s, tablet) && letInAt(n.b, n.s, phone), QS("the server, this program, a tablet, and a phone"), [&] { return err + n.says(); });
    const QString deskId = desk.dev.id->deviceId();
    check(n.lock({deskId, tablet.id}) && n.isOpen() && waitFor([&] { return desk.dev.svc->vaultOf(desk.dev.serverId()).open && is(tablet.run("server"), "open"); }), QS("the PC and the tablet are ticked, the phone is not"), [&] { return n.says(); });
    const crypto::Recipients old = writersKeys(tmp + QS("/usb-stick.asc"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    check(crypto::encryptFolder(m.folder, old, {}, &err) && putOn(desk.dev, m.folder, &err) && n.hosts(QS("My Novel")), QS("the project is on the server, and the server hosts it"), [&] { return err + n.says(); });
    RegistryEntry e;
    desk.dev.svc->registry()->findByFolder(m.folder, &e);
    const QString uuid = e.uuid;
    check(offered(tablet, uuid, 40000), QS("the tablet is offered it, for its tick"), [&] { return dump(tablet.run("server")) + n.says(); });
    const QString copy = take(tablet, uuid);
    check(isIn(tablet, uuid, 30000) && reads(tablet, copy, m.ch1, QS("lighthouse")), QS("... and reads it, without the writer's key"), [&] { return dump(tablet.state(uuid)); });
    write(tablet, copy, m.ch2, QS("Written before the change."));
    tablet.run("close");
    check(desk.w->openProject(m.folder + QS("/My Novel.qbx")) && desk.w->project()->isFollower() && waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("Written before the change.")); }), QS("it is open in the window"));

    bool listed = false;
    const Changed c = changeOver(desk.w, [&](QDialog *d) {
        listed = waitFor([&] {
            auto *t = in<QTreeWidget>(d, "changeOverDevices");
            int ready = 0, servers = 0;
            for (int i = 0; t && i < t->topLevelItemCount(); ++i) {
                ready += t->topLevelItem(i)->text(2) == QLatin1String("ready");
                servers += t->topLevelItem(i)->text(1) == QLatin1String("server");
            }
            return ready == 2 && servers == 1 && t->topLevelItemCount() == 2;
        }, 20000);
    });
    check(listed, QS("the window lists the tablet and the server, and both are ready"));
    check(c.done && c.steps == QStringList({QS("copy"), QS("backup"), QS("server"), QS("sheet"), QS("keys")}), QS("the project is changed over; the server put its copy aside before"), [&] { return c.result + QLatin1Char('\n') + c.steps.join(QLatin1Char(' ')) + n.says(); });
    check(c.result.contains(QLatin1String("deleted on the server's page")), QS("... and the window says where that one is deleted"), c.result);
    const crypto::ProjectSettings now = crypto::settingsOf(m.folder);
    const pk::Info i = pk::read(m.folder);
    check(!now.keySet.isEmpty() && pk::hasAccess(now.keySet) && i.devices.size() == 3 && i.byDevice(tablet.id) && i.byDevice(tablet.id)->right == pk::Right::Own && !i.byDevice(phone.id)
              && std::count_if(i.devices.begin(), i.devices.end(), [](const pk::Device &d) { return d.right == pk::Right::Server; }) == 1,
          QS("access: the PC, the tablet, and the server as a server"));
    check(waitFor([&] { const QString f = n.copy(uuid); return crypto::settingsOf(f).recipients == now.recipients && sealedOtherwise(f).isEmpty(); }, 60000), QS("the server encrypts everything with the new key, by itself"), [&] { return sealedOtherwise(n.copy(uuid)).join(QLatin1Char(' ')) + n.says(); });
    check(waitFor([&] { return sealedOtherwise(m.folder).isEmpty(); }, 30000), QS("... the PC as well"), [&] { return sealedOtherwise(m.folder).join(QLatin1Char(' ')); });
    check(isIn(tablet, uuid, 30000), QS("the tablet goes on without a question"), [&] { return dump(tablet.state(uuid, copy)); });
    write(tablet, copy, m.ch2, QS("The tablet goes on."));
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("The tablet goes on.")); }), QS("... and what it writes gets to the PC"));
    check(waitFor([&] { return sealedOtherwise(copy).isEmpty(); }, 30000), QS("... its copy has the new key, too"), [&] { return sealedOtherwise(copy).join(QLatin1Char(' ')); });

    std::printf("== the locks are for the server alone now\n");
    check(offered(phone, uuid), QS("the phone, without a tick, sees the title now"), [&] { return dump(phone.run("server")) + n.says(); });
    take(phone, uuid);
    check(waitFor([&] { return asksHere(desk, uuid).contains(phone.id); }, 30000) && is(phone.state(uuid), "needs"), QS("... and has to ask"), [&] { return dump(phone.state(uuid)) + n.says(); });
    tablet.run("close");
    check(n.again() && n.isOpen(60000), QS("the server starts again, and the PC or the tablet opens the lock"), [&] { return pageSays(n.b) + QLatin1Char('\n') + n.says().right(3000); });
    check(n.hosts(QS("My Novel"), 120000), QS("... it hosts the project again"), [&] { return pageSays(n.b) + QLatin1Char('\n') + n.says().right(3000); });
    write(tablet, copy, m.ch1, QS("After the start of the server."));
    check(waitFor([&] { return desk.w->project() && desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("After the start of the server.")); }, 60000), QS("... and everybody goes on"), [&] { return dump(tablet.state(uuid)) + n.says(); });

    std::printf("== the old version on the NAS\n");
    const QString before = n.s.data + QS("/encrypted/before/") + uuid;
    QDirIterator it(before, {QS("*.quillbinder")}, QDir::Dirs);
    const QString kept = it.hasNext() ? it.next() : QString();
    check(!kept.isEmpty() && crypto::settingsOf(kept).recipients.writer == old.writer && contentOf(kept).size() == contentOf(m.folder).size() && !contentOf(kept).isEmpty(), QS("it is there, whole, with the old key"), kept);
    check(waitFor([&] { return n.b.live().contains(QLatin1String("from before it got keys of its own, is still on the NAS")); }), QS("the page says so"), [&] { return n.b.live(); });
    check(n.b.press("/project/old/delete", {{QS("project"), uuid}}).status == 303 && waitFor([&] { return !QFileInfo::exists(before); }) && waitFor([&] { return !n.b.live().contains(QLatin1String("is still on the NAS")); }), QS("Delete the Old Version: it is gone"), [&] { return n.says(); });
    check(!n.copy(uuid).isEmpty() && QDir(pk::keptOf(now.keySet).oldFolder).exists(), QS("... the project is not, nor the old version on the PC"));
}

// ================================================================== leftover

// The project was shared by this PC before the PC was set up anew: its folder names the device that the PC was then as its host.
//   `all`: everything of the program is gone (the six words open the project again); else only what Live Sync knew
static void leftoverOf(const QString &tmp, bool all)
{
    Nas n(tmp);
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
    const Shared p = shared(desk, QS("My Novel"));
    check(is(desk.run("write", {{QS("folder"), p.folder}, {QS("doc"), p.doc}, {QS("text"), QS("The lighthouse keeper counted the ships, and one was missing.")}}), "ok"), QS("the PC shares it itself, and writes"));
    desk.run("close");
    pause(3000);
    const QString before = desk.id;
    desk.end();
    // set up anew
    QDir(desk.home + QS("/Desk")).removeRecursively();
    QDir(desk.home + QS("/identity")).removeRecursively();
    if (all) {
        QDir(desk.home + QS("/data")).removeRecursively();
        QDir(desk.home + QS("/config")).removeRecursively();
        QFile::remove(desk.home + QS("/store"));
        QDir().mkpath(desk.home + QS("/data"));
        QDir().mkpath(desk.home + QS("/config"));
    } else {
        QFile f(desk.home + QS("/store"));
        f.open(QIODevice::ReadOnly);
        QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        const int had = int(o.size());
        o.remove(net::DeviceIdentity::keyEntry());
        check(int(o.size()) == had - 1 && f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0, QS("(only the key of Live Sync goes)"), QString::number(had));
    }
    desk.start();
    check(!desk.id.isEmpty() && desk.id != before, QS("set up anew, the PC is another device for Live Sync"), before + QLatin1Char(' ') + desk.id);
    if (all) {
        check(desk.text(p.folder, p.doc).isEmpty(), QS("... it cannot open the project any more"));
        const QJsonObject e = desk.run("earlier", {{QS("folder"), p.folder}}), r = desk.run("share", {{QS("folder"), p.folder}});
        check(!is(e, "there") && is(e, "locked") && text(r, "uuid").isEmpty() && text(r, "error").contains(QLatin1String("not unlocked")), QS("... and it is not shared: who shared it cannot be read"), dump(e) + dump(r));
        const QJsonObject o = desk.run("openwords", {{QS("folder"), p.folder}, {QS("words"), p.words}});
        check(is(o, "ok"), QS("... until the six words of the sheet are typed"), dump(o));
    }
    check(desk.text(p.folder, p.doc).contains(QLatin1String("one was missing")), QS("the project opens with its latest text"));
    check(letInAt(n.b, n.s, desk) && letInAt(n.b, n.s, tablet), QS("the PC and the tablet are let in at the server"), [&] { return n.says(); });
    check(n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("the locks are set up and open"), [&] { return n.f.live(); });

    const QMap<QString, QByteArray> texts = contentOf(p.folder);
    QJsonObject r = put(desk, p.folder);
    check(!is(r, "ok") && text(r, "error").contains(QLatin1String("Another device shares this project from this same folder")) && !text(r, "error").contains(QLatin1String("delete")),
          QS("without the writer's word it does not go on the server: the host named in the folder is another device (the PC as it was)"), dump(r));
    check(contentOf(p.folder) == texts, QS("... and no text was touched"));
    const QString live = p.folder + QS("/livesync"), earlier = p.folder + QS("/livesync-local/earlier");
    const auto bytesOf = [](const QString &folder) {
        QMap<QString, QByteArray> m;
        for (const QString &f : filesOf(folder))
            m.insert(f, readAll(folder + QLatin1Char('/') + f));
        return m;
    };
    const QMap<QString, QByteArray> had = bytesOf(live);
    r = desk.run("earlier", {{QS("folder"), p.folder}});
    check(is(r, "there") && !is(r, "paired") && is(r, "sameName") && text(r, "name") == QLatin1String("Desk") && text(r, "host") == before && qAbs(r.value(QS("last")).toDouble() - double(QDateTime::currentMSecsSinceEpoch())) < 300000,
          QS("the program knows who it was, that it had the name of this device, and when that was"), dump(r));
    r = desk.run("aside", {{QS("folder"), p.folder}});
    const QStringList kept = QDir(earlier).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    check(is(r, "ok") && !QFileInfo::exists(live) && kept.size() == 1 && had.size() > 3 && bytesOf(earlier + QLatin1Char('/') + kept.value(0)) == had, QS("\"It Is Not Shared Any More\" puts all of it aside, every file the same"), dump(r) + kept.join(QLatin1Char(' ')));
    check(contentOf(p.folder) == texts && desk.text(p.folder, p.doc).contains(QLatin1String("one was missing")), QS("... and every text is as it was"));
    waitFor([&] { return is(desk.run("server"), "open"); });
    r = put(desk, p.folder);
    const QString uuid = text(r, "uuid");
    check(is(r, "ok") && n.hosts(QS("My Novel")), QS("now the project goes on the server, and the server hosts it"), [&] { return dump(r) + n.says(); });
    check(desk.text(p.folder, p.doc).contains(QLatin1String("one was missing")) && desk.text(p.folder, p.doc2).contains(QLatin1String("second chapter")), QS("both texts are there on the PC"));
    check(offered(tablet, uuid), QS("the tablet sees it"));
    const QString copy = take(tablet, uuid);
    check(!copy.isEmpty() && letInByDigits(desk, tablet, uuid, pk::Right::Own), QS("the PC lets the tablet in"), [&] { return dump(tablet.state(uuid, copy)); });
    check(waitFor([&] { return tablet.text(copy, p.doc).contains(QLatin1String("one was missing")); }), QS("... and it reads the latest text"), [&] { return dump(tablet.state(uuid, copy)); });
    check(is(tablet.run("write", {{QS("folder"), copy}, {QS("doc"), p.doc2}, {QS("text"), QS("The second chapter, written on the tablet.")}}), "ok")
              && waitFor([&] { return desk.text(p.folder, p.doc2).contains(QLatin1String("on the tablet")); }, 30000),
          QS("what the tablet writes comes to the PC"), [&] { return dump(desk.state(uuid, p.folder)); });
    r = desk.run("earlier", {{QS("folder"), p.folder}});
    check(!is(r, "there") && !is(r, "locked") && QDir(earlier).entryList(QDir::Dirs | QDir::NoDotAndDotDot) == kept, QS("nothing is asked any more, and what was put aside is still there"), dump(r));
    desk.run("close");
    if (qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM_LATER")) // (the PC goes back to an older version)
        desk.proc.setProgram(qEnvironmentVariable("QB_TEST_DEVICE_PROGRAM_LATER"));
    desk.again();
    check(is(desk.run("write", {{QS("folder"), p.folder}, {QS("doc"), p.doc}, {QS("text"), QS("All the ships were back.")}}), "ok") && waitFor([&] { return tablet.text(copy, p.doc).contains(QLatin1String("were back")); }, 60000),
          QS("the program is started anew: what the PC writes comes to the tablet"), [&] { return dump(desk.state(uuid, p.folder)); });
}
#endif // QB_NAS_SERVER

static void testLeftoverCopy(const QString &tmp)
{
    std::printf("== copies of a project that this PC shared before Live Sync was set up anew\n");
#ifdef QB_NAS_SERVER
    Nas n(tmp);
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
#endif
    Far desk(tmp, QS("Desk"));
    const Shared p = shared(desk, QS("My Novel"));
    const auto opens = [&](const QString &folder) { return desk.text(folder, p.doc).contains(QLatin1String("counted the ships")) && desk.text(folder, p.doc2).contains(QLatin1String("second chapter")); };
    desk.end();
    QDir(desk.home + QS("/Desk")).removeRecursively();
    QDir(desk.home + QS("/identity")).removeRecursively();
    {
        QFile f(desk.home + QS("/store"));
        QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        f.close();
        o.remove(net::DeviceIdentity::keyEntry());
        check(f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0, QS("(the key of Live Sync goes)"));
    }
    const QString live = p.folder + QS("/livesync");
    for (const QString &f : filesOf(live)) { // (an older one that the writer renamed)
        QDir().mkpath(QFileInfo(live + QS(".old/") + f).absolutePath());
        QFile::copy(live + QLatin1Char('/') + f, live + QS(".old/") + f);
    }
    desk.start();
#ifdef QB_NAS_SERVER
    check(letInAt(n.b, n.s, desk) && n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("the PC, set up anew, is let in at the server, and the locks are open"), [&] { return n.says(); });
#endif

    const QJsonObject c = desk.run("copy", {{QS("folder"), p.folder}, {QS("name"), QS("My Novel Again")}}), b = desk.run("restore", {{QS("folder"), p.folder}});
    const QString copy = text(c, "folder"), back = text(b, "folder");
    check(is(c, "ok") && opens(copy), QS("the project is saved as a new one, with a key of its own, and its texts are there"), dump(c));
    check(is(b, "ok") && opens(back), QS("a backup of the project is restored as a new project, and its texts are there"), dump(b));
    const auto unshared = [](const QString &folder) { return !folder.isEmpty() && !QFileInfo::exists(folder + QS("/livesync")) && !QFileInfo::exists(folder + QS("/livesync-local")) && !QFileInfo::exists(folder + QS("/livesync-replica.json")); };
    check(unshared(copy) && unshared(back) && QFileInfo::exists(live + QS("/authority.json")), QS("neither of the two has anything of the sharing, and the original keeps its own"));
#ifdef QB_NAS_SERVER
    QJsonObject r = put(desk, copy);
    check(is(r, "ok") && n.hosts(QS("My Novel Again")) && opens(copy), QS("the new project goes on the server at once"), [&] { return dump(r) + n.says(); });
    const QString uuid = text(r, "uuid");
    r = put(desk, back);
    check(is(r, "ok") && n.hosts(QS("My Novel")) && opens(back), QS("the restored one, too"), [&] { return dump(r) + n.says(); });
    // what was written while the server was away, and is not sent yet
    check(n.s.stop() >= 0 && is(desk.run("write", {{QS("folder"), copy}, {QS("doc"), p.doc}, {QS("text"), QS("Written while the server was away.")}}), "ok"), QS("the server stops, and the PC writes on"));
    pause(1500);
    const QJsonObject d = desk.run("copy", {{QS("folder"), copy}, {QS("name"), QS("My Novel Once More")}});
    const QString third = text(d, "folder");
    check(is(d, "ok") && unshared(third) && desk.text(third, p.doc).contains(QLatin1String("server was away")) && desk.text(third, p.doc2).contains(QLatin1String("second chapter")), QS("saved as a new project, it has what was not sent yet, and nothing of the sharing"), dump(d));
    check(!filesOf(copy + QS("/livesync-local")).isEmpty(), QS("... and the original keeps its own"));
    check(n.start() && waitFor([&] { const QJsonObject x = desk.state(uuid, copy); return is(x, "ready") && !is(x, "pending"); }, 90000) && desk.text(copy, p.doc).contains(QLatin1String("server was away")), QS("the server is back: the original sends it"), [&] { return dump(desk.state(uuid, copy)) + n.says(); });
#else
    for (const QString &x : {copy, back}) {
        const QJsonObject r = desk.run("share", {{QS("folder"), x}});
        check(!text(r, "uuid").isEmpty() && opens(x), QS("%1 is shared at once").arg(x == copy ? QS("the new project") : QS("the restored one")), dump(r));
    }
    check(!text(desk.run("share", {{QS("folder"), p.folder}}), "error").isEmpty(), QS("... the original is not, before the writer says so"));
#endif
}
// two devices that reach the same folder (in a cloud or on a network drive), and a plain project in Scrivener's format
static void testLeftoverWho(const QString &tmp)
{
    std::printf("== a folder that another device shares\n");
    QString err;
    Dev a(tmp, QS("Workshop")), b(tmp, QS("Laptop"));
    const Made m = makeProject(tmp + QS("/cloud"), QS("My Novel"));
    const QString uuid = a.svc->shareProject(m.folder, &err);
    check(!uuid.isEmpty() && !a.svc->earlierSharing(m.folder).there && a.svc->shareProject(m.folder, &err) == uuid, QS("a device shares a project; for itself there is nothing to ask"), err);
    Service::EarlierSharing e = b.svc->earlierSharing(m.folder);
    check(e.there && !e.paired && !e.sameName && e.hostName == QLatin1String("Workshop") && e.hostId == a.id->deviceId() && e.last.isValid(), QS("a device that reaches the folder as well reads who it is"), e.hostName);
    check(b.svc->shareProject(m.folder, &err).isEmpty() && err.contains(QLatin1String("Another device shares this project")), QS("... and does not share it by itself"), err);
    b.svc->openPairing(&err);
    a.svc->pairWith(QS("127.0.0.1"), b.svc->port());
    check(waitFor([&] { return !a.code.isEmpty() && a.code == b.code; }), QS("(the two are paired)"), a.code + QLatin1Char(' ') + b.code);
    a.svc->confirmPairing(true);
    b.svc->confirmPairing(true);
    check(waitFor([&] { return a.paired && b.paired; }), QS("(... both say yes)"));
    e = b.svc->earlierSharing(m.folder);
    err.clear();
    check(e.there && e.paired && !b.svc->putEarlierSharingAside(m.folder, &err) && err.contains(QLatin1String("\"Workshop\" shares this project")) && QFileInfo::exists(m.folder + QS("/livesync/authority.json")),
          QS("a paired device is there: what it shares cannot be put aside"), err);
    b.svc->removeDevice(a.id->deviceId());
    check(!b.svc->earlierSharing(m.folder).paired, QS("... until it is removed"));
    a.svc->stopSharing(uuid);
    check(!b.svc->earlierSharing(m.folder).there, QS("Stop Sharing on the other device frees the folder"));
    check(!b.svc->shareProject(m.folder, &err).isEmpty(), QS("... and this one shares it"), err);
    {
        auto p = Project::open(m.folder + QS("/My Novel.qbx"), &err);
        auto wc = p ? scrivener::convertToScrivener(p.get(), tmp + QS("/My Novel.scriv"), &err, false, {}, QS("My Novel")) : nullptr;
        const QString to = wc ? wc->folderPath() : QString();
        check(!to.isEmpty() && !QFileInfo::exists(to + QS("/livesync")) && !QFileInfo::exists(to + QS("/livesync-local")) && !QFileInfo::exists(tmp + QS("/My Novel.scriv/livesync")), QS("saved in Scrivener's format, it takes nothing of the sharing along"), err + to);
    }
}
// "It Is Not Shared Any More" while another program has a file of the earlier sharing open: on Windows such a folder cannot be moved
static void testLeftoverHeld(const QString &tmp)
{
    std::printf("== a file of the earlier sharing is open in another program\n");
    QString err;
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    {
        Dev before(tmp, QS("Desk"));
        check(!before.svc->shareProject(m.folder, &err).isEmpty(), QS("a device shares a project"), err);
    }
    Dev pc(tmp, QS("DeskAnew"));
    const QString live = m.folder + QS("/livesync");
    const auto kept = [&] { return QDir(m.folder + QS("/livesync-local/earlier")).entryList(QDir::Dirs | QDir::NoDotAndDotDot); };
    const QStringList had = filesOf(live);
    check(pc.svc->earlierSharing(m.folder).there && had.size() > 2, QS("(the PC, set up anew, finds it in the folder)"));
    QFile open(live + QS("/authority.json"));
    check(open.open(QIODevice::ReadOnly), QS("(a file of it is open)"));
#ifdef Q_OS_WIN
    check(!pc.svc->putEarlierSharingAside(m.folder, &err) && err.contains(QLatin1String("Another program may have it open")) && filesOf(live) == had && kept().isEmpty(), QS("as long as it is open, nothing is moved, and the writer is told why"), err);
    check(pc.svc->shareProject(m.folder, &err).isEmpty(), QS("... and the project is not shared over it"));
#endif
    std::unique_ptr<QThread> t(QThread::create([&open] {
        QThread::msleep(400);
        open.close();
    }));
    t->start();
    err.clear();
    const bool done = pc.svc->putEarlierSharingAside(m.folder, &err);
    t->wait();
    check(done && !QFileInfo::exists(live) && kept().size() == 1 && filesOf(m.folder + QS("/livesync-local/earlier/") + kept().value(0)) == had, QS("closed after 0.4 s: all of it is put aside"), err);
    check(!pc.svc->shareProject(m.folder, &err).isEmpty(), QS("... and the project is shared anew"), err);
}
// every file of a project as the program reads it, without what belongs to Live Sync
static QMap<QString, QByteArray> insideOf(const QString &folder)
{
    const vault::Scope scope(folder);
    QMap<QString, QByteArray> m;
    for (const QString &f : filesOf(folder)) {
        QByteArray b;
        if (f.startsWith(QLatin1String("livesync")) || f == QLatin1String("settings/lock"))
            continue;
        m.insert(f, vault::readFile(folder + QLatin1Char('/') + f, &b) ? b : QByteArray("(cannot be read)"));
    }
    return m;
}
static QStringList differ(const QMap<QString, QByteArray> &a, const QMap<QString, QByteArray> &b)
{
    QStringList l;
    for (auto it = a.begin(); it != a.end(); ++it)
        if (!b.contains(it.key()))
            l << QS("-") + it.key();
        else if (b.value(it.key()) != it.value())
            l << QS("~") + it.key();
    for (auto it = b.begin(); it != b.end(); ++it)
        if (!a.contains(it.key()))
            l << QS("+") + it.key();
    return l;
}
// What a writer has set up in a project: its look, its labels, where the window stands
static void testLeftoverWindow(const QString &tmp)
{
    std::printf("== the settings of the project, in the window\n");
#ifdef QB_NAS_SERVER
    Nas n(tmp);
#endif
    AppSettings::instance().backupDir = tmp + QS("/backups");
    QString err;
#ifdef QB_NAS_SERVER
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
#endif
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
    check(made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set), QS("a project with keys of its own"), err);
    const QString file = m.folder + QS("/My Novel.qbx");
    look::Values mine;
    mine.theme = QS("dark");
    mine.colors.insert(QS("editorPaper"), QColor(QS("#d1d495")));
    mine.fonts.insert(QS("binder"), QS("DejaVu Serif|13||"));
    mine.editorWidth = 713;
    mine.border = 37;
    const auto options = [] { return settingslayer::projectValues().value(QS("editing/quoteStyle")).toString() == QLatin1String("de"); }; // (File > Options, "This project")
    const auto sameLook = [&] { return look::active().toJson() == mine.toJson() && options(); };
    const auto label = [](Project *p) { return p && std::any_of(p->labels.begin(), p->labels.end(), [](const Label &l) { return l.name == QLatin1String("The Harbor"); }); };
    {
        const vault::Scope scope(m.folder);
        crypto::accessFor(m.folder);
        const QString ini = settingslayer::fileFor(m.folder + QS("/settings"));
        QDir().mkpath(m.folder + QS("/settings"));
        QSettings own(ini, settingslayer::formatFor(ini));
        own.setValue(QS("editing/quoteStyle"), QS("de"));
        own.sync();
        check(own.status() == QSettings::NoError && !readAll(ini).contains("quoteStyle"), QS("the project has an option of its own, in an encrypted file"));
    }
    {
        Here first(tmp, QS("Desk"));
        check(first.w->openProject(file), QS("it is open in the window"));
        look::write(first.w->project(), mine, &err);
        Label l = first.w->project()->labels.isEmpty() ? Label() : first.w->project()->labels.first();
        l.id = 77;
        l.name = QS("The Harbor");
        first.w->project()->labels << l;
        first.w->project()->uiState.insert(QS("testPlace"), QS("Chapter Two"));
        first.w->project()->markUiStateDirty();
        first.w->project()->markIndexDirty();
        check(first.w->project()->save(&err), QS("a look of its own, a label, and a place in the window are set"), err);
        first.w->closeProject();
        check(!first.dev.svc->shareProject(m.folder, &err).isEmpty() && first.w->openProject(file) && sameLook() && label(first.w->project()), QS("the PC shares it, and it is open as a shared one"), err);
        pause(2500);
        first.w->closeProject();
        pause(500);
    }
    const QMap<QString, QByteArray> before = insideOf(m.folder);
    std::printf("      %s\n", qPrintable(QStringList(before.keys()).join(QLatin1Char(' '))));
    check(!before.values().contains("(cannot be read)"), QS("(every file can be read)"));
    Here pc(tmp, QS("DeskAnew"));
#ifdef QB_NAS_SERVER
    check(letIn(n.b, n.s, pc.dev, &err) && n.lock({pc.dev.id->deviceId()}) && n.isOpen() && waitFor([&] { return pc.dev.svc->vaultOf(pc.dev.serverId()).open; }), QS("set up anew, the PC is let in at the server"), [&] { return err + n.says(); });
#endif
    check(pc.w->openProject(file) && sameLook() && label(pc.w->project()) && pc.w->project()->uiState.value(QS("testPlace")) == QS("Chapter Two"), QS("the project opens with its settings"));
    // the window of the command, and the question before it: Cancel first
    const QMap<QString, QByteArray> asOpened = insideOf(m.folder);
    const auto kept = [&] { return QDir(m.folder + QS("/livesync-local/earlier")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
    QString asked;
    const auto answer = [&](bool yes, const QString &picture) {
        asked.clear();
        QTimer::singleShot(300, qApp, [&asked, yes, picture] {
            for (QWidget *x : QApplication::topLevelWidgets())
                if (auto *box = qobject_cast<QMessageBox *>(x); box && box->isVisible()) {
                    asked = box->windowTitle() + QLatin1Char('|') + box->text() + QLatin1Char('|') + box->button(QMessageBox::Yes)->text();
                    shot(box, picture);
                    box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
                }
        });
    };
    QList<QAction *> commands{pc.menu("lsShareProject")};
#ifdef QB_NAS_SERVER
    commands << pc.menu("lsPutOnServer"); // both commands ask
#endif
    for (QAction *x : std::as_const(commands)) {
        answer(false, QS("earlier-asked"));
        x->trigger();
        if (auto *d = top<QDialog>("putOnServerDialog"))
            click(d, "putButton");
        check(asked.startsWith(QLatin1String("This Project Was Shared Before|")) && asked.contains(QLatin1String("\"Desk\"")) && asked.endsWith(QLatin1String("|It Is Not Shared Any More")), QS("%1 asks first, and names the device").arg(x->text()), asked);
        check(QFileInfo::exists(m.folder + QS("/livesync/authority.json")) && kept() == 0 && !pc.dev.svc->registry()->findByFolder(m.folder), QS("... Cancel changes nothing"));
    }
    check(insideOf(m.folder) == asOpened, QS("no file of the project is another one"));
#ifdef QB_NAS_SERVER
    auto *dlg = top<livesync::PutOnServerDialog>("putOnServerDialog");
    check(dlg && says(dlg, "putState").isEmpty() && dlg->findChild<QPushButton *>(QS("putButton"))->isEnabled(), QS("the window waits, and says nothing wrong"), says(dlg, "putState"));
    answer(true, QS("earlier-asked"));
    click(dlg, "putButton");
    check(!asked.isEmpty() && kept() == 1 && waitFor([&] { return says(dlg, "putState").startsWith(QLatin1String("Done.")); }, 60000) && n.hosts(QS("My Novel")), QS("\"It Is Not Shared Any More\": the project goes on the server while it is open"),
          [&] { return says(dlg, "putState") + n.says(); });
    shot(dlg, QS("earlier-done"));
    dlg->close();
#else
    answer(true, QS("earlier-asked"));
    pc.menu("lsShareProject")->trigger();
    RegistryEntry now;
    check(!asked.isEmpty() && kept() == 1 && pc.dev.svc->registry()->findByFolder(m.folder, &now) && pc.dev.svc->isHosting(now.uuid), QS("\"It Is Not Shared Any More\": the project is shared while it is open in the window"), asked);
#endif
    pause(3000);
    check(pc.w->project() && sameLook() && label(pc.w->project()) && pc.w->project()->uiState.value(QS("testPlace")) == QS("Chapter Two"), QS("... and the window still has all of it"),
          pc.w->project() ? QString::fromUtf8(QJsonDocument(look::active().toJson()).toJson(QJsonDocument::Compact)) : QS("no project"));
    pc.w->closeProject();
    check(pc.w->openProject(file) && sameLook() && label(pc.w->project()) && pc.w->project()->uiState.value(QS("testPlace")) == QS("Chapter Two"), QS("... after closing and opening it, too"));
    pc.w->closeProject();
    {
        auto p = Project::open(file, &err);
        auto c = p ? scrivener::copyAsQuillbinder(p.get(), tmp + QS("/mine"), QS("My Novel Again"), &err) : nullptr;
        const QString to = c ? c->folderPath() : QString(), index = c ? c->indexPath() : QString();
        c.reset();
        p.reset();
        const pk::Created k = pk::create(QS("M4N8P"), QS("My Novel Again"));
        check(!to.isEmpty() && crypto::changeKeys(to, k.recipients, k.files, {}, &err, k.set) && pc.w->openProject(index), QS("saved as a new project with a key of its own, it opens"), err);
        check(sameLook() && label(pc.w->project()) && pc.w->project()->uiState.value(QS("testPlace")) == QS("Chapter Two"), QS("... with its look, its options, its label, and its place in the window"));
        pc.w->closeProject();
    }
    std::printf("      before and after everything: %s\n", qPrintable(differ(before, insideOf(m.folder)).join(QLatin1Char(' '))));
}
// Live Sync's own switches and servers: which of them are this program's, and which belong to the sharing that ends when "livesync" is moved out
static void testLeftoverSwitches(const QString &tmp)
{
    std::printf("== the switches and servers of Live Sync\n");
#ifdef QB_NAS_SERVER
    Nas n(tmp);
#endif
    AppSettings::instance().backupDir = tmp + QS("/backups");
    QString err;
#ifdef QB_NAS_SERVER
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
#endif
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
    check(made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set), QS("a project with keys of its own"), err);
    const QString file = m.folder + QS("/My Novel.qbx");
    const auto inFile = [](const char *key) { return settingslayer::programValues().value(QS("livesync/") + QLatin1String(key)).toString(); };
    const auto switches = [&] {
        QStringList l;
        for (const char *k : {"enabled", "deviceName", "keepHosting", "wanOn", "wanKeep", "wanServer", "wanPins", "wanUsers", "coopColor"})
            l << QLatin1String(k) + QLatin1Char('=') + (QLatin1String(k) == QLatin1String("wanPins") ? livesync::prefWanPin(QS("sync.example")) : QLatin1String(k) == QLatin1String("wanUsers") ? livesync::prefWanUser(QS("sync.example")) : inFile(k));
        return l.join(QLatin1Char(' '));
    };
    const auto set = [] {
        livesync::setPrefEnabled(true);
        livesync::setPrefDeviceName(QS("Old Desk"));
        livesync::setPrefKeepHosting(true);
        livesync::setPrefWanOn(true);
        livesync::setPrefWanKeep(true);
        livesync::setPrefWanServer(QS("sync.example"));
        livesync::setPrefWanPin(QS("sync.example"), QS("aa11"));
        livesync::setPrefWanUser(QS("sync.example"), QS("anna"));
        QSettings().setValue(QS("livesync/coopColor"), QS("#336699"));
    };
    set();
    const QString all = switches(), tablet = QString(40, QLatin1Char('a'));
    QString first;
    {
        Here before(tmp, QS("Desk"));
        first = before.dev.svc->shareProject(m.folder, &err);
        check(!first.isEmpty() && before.dev.svc->setProjectServer(first, QS("own.example"), QS("bb22"), &err) && before.ctl.projectServer(first).host == QLatin1String("own.example"), QS("the project is shared, with a sync server of its own"), err);
        before.dev.svc->setAccess(first, tablet, Role::Reader);
        QSettings().setValue(QS("livesync/fonts/") + first, QS("send"));
        pause(500);
    }
    Here pc(tmp, QS("DeskAnew"));
#ifdef QB_NAS_SERVER
    check(letIn(n.b, n.s, pc.dev, &err) && n.lock({pc.dev.id->deviceId()}) && n.isOpen() && waitFor([&] { return pc.dev.svc->vaultOf(pc.dev.serverId()).open; }), QS("the PC, set up anew, is let in at the server"), [&] { return err + n.says(); });
#endif
    RegistryEntry e;
    livesync::dialogHooks().confirm = [&](QWidget *, const QString &title, const QString &, const QString &action) { return title == QLatin1String("This Project Was Shared Before") && action == QLatin1String("It Is Not Shared Any More"); };
    check(pc.w->openProject(file), QS("the project is open"));
    pc.menu("lsShareProject")->trigger();
    check(pc.dev.svc->registry()->findByFolder(m.folder, &e) && pc.dev.svc->isHosting(e.uuid), QS("Share This Project... asks, puts the earlier sharing aside, and this PC hosts it"));
    livesync::dialogHooks().confirm = {};
#ifdef QB_NAS_SERVER
    check(waitFor([&] { return pc.dev.svc->vaultOf(pc.dev.serverId()).open; }) && putOn(pc.dev, m.folder, &err) && n.hosts(QS("My Novel")), QS("the project goes on the server"), [&] { return err + n.says(); });
#endif
    check(pc.dev.svc->registry()->findByFolder(m.folder, &e) && e.uuid != first, QS("it is a new sharing"));
    check(switches() == all, QS("every switch and the server of File > Options > Live Sync are as before"), all + QS(" | ") + switches());
    std::printf("      %s\n", qPrintable(switches()));
    check(e.wanHost.isEmpty() && !pc.ctl.projectServer(e.uuid).isSet(), QS("known: the project's own sync server is not taken along"), e.wanHost);
    check(!e.access.contains(tablet), QS("known: nor is the list of the devices with their rights"), dump(e.access));
    check(QSettings().value(QS("livesync/fonts/") + e.uuid).toString().isEmpty(), QS("known: nor is the answer about the fonts"));

    // the options window, in "This project"
    pause(500);
    {
        const vault::Scope scope(m.folder);
        QSettings().setValue(QS("editing/quoteStyle"), QS("en"));
        settingslayer::sync();
    }
    check(settingslayer::active(), QS("(the project's options are in use)"));
    for (const bool here : {false, true}) {
        set();
        pc.w->closeProject();
        check(pc.w->openProject(file), QS("the project is opened anew"));
        OptionsDialog::setNextScope(here ? OptionsDialog::ThisProject : OptionsDialog::AllProjects);
        OptionsDialog dlg(pc.w);
        dlg.show();
        auto *keep = in<QCheckBox>(&dlg, "liveSyncKeep"), *wanKeep = in<QCheckBox>(&dlg, "liveSyncWanKeep");
        auto *server = in<QLineEdit>(&dlg, "liveSyncWanServer");
        const QString shown = QS("%1 %2 %3").arg(keep && keep->isChecked()).arg(wanKeep && wanKeep->isChecked()).arg(server ? server->text() : QString());
        check(shown == QLatin1String("1 1 sync.example"), QS("Options, \"%1\": Live Sync shows what is set").arg(here ? QS("This project") : QS("All projects")), shown);
        keep->setChecked(false);
        wanKeep->setChecked(false);
        server->setText(QS("other.example"));
        emit server->editingFinished();
        const QString now = switches();
        dlg.apply();
        dlg.accept();
        check(now == switches() && inFile("wanServer") == QLatin1String("other.example") && inFile("keepHosting") == QLatin1String("false"), QS("... and OK keeps what was changed there"), now + QS(" | ") + switches());
    }
    // switched outside the options window, then OK in "This project"
    set();
    pc.w->closeProject();
    check(pc.w->openProject(file), QS("the project is opened anew"));
    livesync::setPrefWanOn(false);
    livesync::setPrefWanServer(QS("third.example"));
    {
        const QString now = switches();
        OptionsDialog::setNextScope(OptionsDialog::ThisProject);
        OptionsDialog dlg(pc.w);
        dlg.show();
        dlg.apply();
        dlg.accept();
        check(now == switches() && inFile("wanServer") == QLatin1String("third.example"), QS("OK in \"This project\" leaves alone what was switched elsewhere"), now + QS(" | ") + switches());
    }
    // Apply, then a switch elsewhere, then OK; the color of Co-Op back to its standard; and an option of the project beside it
    {
        set();
        pc.w->closeProject();
        check(pc.w->openProject(file), QS("the project is opened anew"));
        OptionsDialog::setNextScope(OptionsDialog::ThisProject);
        OptionsDialog dlg(pc.w);
        dlg.show();
        in<QCheckBox>(&dlg, "liveSyncKeep")->setChecked(false);
        in<QAbstractButton>(&dlg, "liveSyncCoopColorStandard")->click(); // (on a page that is not in front)
        if (auto *q = in<QComboBox>(&dlg, "optQuoteStyle"))
            q->setCurrentIndex(q->findData(QS("de")));
        dlg.apply();
        livesync::setPrefKeepHosting(true);
        livesync::setPrefWanServer(QS("fourth.example"));
        dlg.apply();
        dlg.accept();
        const vault::Scope scope(m.folder);
        check(inFile("keepHosting") == QLatin1String("true") && inFile("wanServer") == QLatin1String("fourth.example"), QS("Apply, a switch elsewhere, and OK: the last word counts"), switches());
        check(!settingslayer::programValues().contains(QS("livesync/coopColor")), QS("\"Standard\" takes the color of Co-Op out, in \"This project\" as well"), inFile("coopColor"));
        check(settingslayer::projectValues().value(QS("editing/quoteStyle")).toString() == QLatin1String("de") && settingslayer::programValues().value(QS("editing/quoteStyle")).toString() == QLatin1String("en")
                  && settingslayer::projectValues().size() == 1, QS("... and an option of the project is the project's, as before"), QStringList(settingslayer::projectValues().keys()).join(QLatin1Char(' ')));
    }
    // a thread that asks for the switches for the first time while a project is open (its settings are then a copy that is made anew for the next project)
    {
        check(settingslayer::active(), QS("(a project with options of its own is open)"));
        std::unique_ptr<QThread> t(QThread::create([] { livesync::setPrefWanServer(QS("fifth.example")); }));
        t->start();
        t->wait();
        check(inFile("wanServer") == QLatin1String("fifth.example"), QS("the switches always go into the program's own settings"), inFile("wanServer"));
    }
    pc.w->closeProject();
    check(inFile("wanServer") == QLatin1String("fifth.example"), QS("... and stay when the project is closed"), inFile("wanServer"));
}
#ifdef QB_NAS_SERVER
static void testLeftoverLive(const QString &tmp)
{
    std::printf("== a project that this PC shared before Live Sync was set up anew\n");
    leftoverOf(tmp, false);
}
static void testLeftoverAll(const QString &tmp)
{
    std::printf("== a project that this PC shared before the whole program was set up anew\n");
    leftoverOf(tmp, true);
}
#endif

// ================================================================== a sync program in the folder of a shared project (0.114.0)

static int questionsOf(const QString &folder) { return int(QDir(folder + QS("/conflicts")).entryList({QS("*.json")}, QDir::Files).size()); }
static bool putFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush() && f.setFileTime(QDateTime::currentDateTime().addSecs(-7200), QFileDevice::FileModificationTime);
}
static QString fileOf(const QString &folder, const QString &doc) { return folder + QS("/content/") + doc + QS("/text.md"); }

#ifdef QB_NAS_SERVER
static void testSyncedNas(const QString &tmp)
{
    std::printf("== a sync program writes into the PC's folder of a project that the server hosts\n");
    Nas n(tmp);
    check(n.start(), QS("the server runs"), [&] { return n.s.log; });
    Far desk(tmp, QS("Desk"));
    check(letInAt(n.b, n.s, desk) && n.lock({desk.id}) && waitFor([&] { return is(desk.run("server"), "open"); }), QS("the PC is let in and ticked in the locks"), [&] { return n.says(); });
    const QJsonObject m = desk.run("make", {{QS("name"), QS("The Lantern")}});
    const QString folder = text(m, "folder"), doc = text(m, "doc"), doc2 = text(m, "doc2"), uuid = text(put(desk, folder), "uuid");
    check(n.hosts(QS("The Lantern")) && isIn(desk, uuid), QS("a project of the PC is on the server"), [&] { return n.says(); });
    const QString there = n.copy(uuid);
    // (the PC reads both: the files of the two are not the same bytes, each of them may have encrypted a text itself)
    const auto both = [&](const QString &d, const QString &what) { return waitFor([&] { return desk.text(folder, d) == what && desk.text(there, d) == what && !is(desk.state(uuid), "pending"); }, 60000); };
    const auto shown = [&] { return desk.text(folder, doc) + QS(" | ") + desk.text(there, doc) + QS(" | ") + desk.text(folder, doc2) + QS(" | ") + desk.text(there, doc2) + QLatin1Char(' ') + dump(desk.state(uuid)); };
    const QByteArray old = readAll(fileOf(folder, doc));
    write(desk, folder, doc, QS("The lamp was lit. The keeper slept."));
    check(both(doc, QS("The lamp was lit. The keeper slept.")), QS("(a new sentence is on the server)"), shown);
    // an older text
    desk.end();
    check(putFile(fileOf(folder, doc), old), QS("(an older text comes back while the PC's program does not run)"));
    desk.start();
    check(isIn(desk, uuid, 60000), QS("(the PC is connected again)"));
    write(desk, folder, doc2, QS("The stairs were dark.")); // (its window opens the project)
    check(both(doc, QS("The lamp was lit. The keeper slept.")) && both(doc2, QS("The stairs were dark.")) && questionsOf(folder) == 0, QS("the newer one is there again, on the server it always was, and nobody is asked"), shown);
    write(desk, folder, doc, QS("The lamp was lit. The keeper slept. The oil ran out."));
    check(both(doc, QS("The lamp was lit. The keeper slept. The oil ran out.")), QS("... and it is written on"), shown);
    // one that nobody knows (another document's, so that it is encrypted for this project)
    desk.end();
    putFile(fileOf(folder, doc), readAll(fileOf(folder, doc2)));
    desk.start();
    check(isIn(desk, uuid, 60000), QS("(the PC is connected again)"));
    write(desk, folder, doc2, QS("The stairs were dark and wet."));
    check(waitFor([&] { return questionsOf(folder) == 1 && questionsOf(there) == 1; }, 60000), QS("a text that nobody knows becomes a question, on the PC and on the server"), shown);
    check(both(doc, QS("The lamp was lit. The keeper slept. The oil ran out.")) && both(doc2, QS("The stairs were dark and wet.")), QS("... and until it is answered the newest text is in the project"), shown);
    // (the PC's program runs on; it may take most of a minute until it looks for the server again)
    check(n.again() && n.isOpen(90000) && isIn(desk, uuid, 90000), QS("the server is started again; the PC finds it"), [&] { return n.says() + dump(desk.state(uuid)); });
    if (qEnvironmentVariableIsSet("QB_TEST_NAS_PROGRAM")) // (an earlier server does not know what it wrote itself)
        return;
    // the server's own folder (the PC hosts while the server does not run. The server looks at its files when the PC gives the hosting back; that takes a
    // minute, and one more for the next try)
    const QString last = QS("The lamp was lit. The keeper slept. The oil ran out.");
    check(n.s.stop() >= 0 && putFile(fileOf(there, doc), old), QS("(an older text comes into the server's folder while it does not run)"));
    check(n.start() && n.isOpen(90000) && waitFor([&] { return desk.text(there, doc) == last; }, 120000) && desk.text(folder, doc) == last, QS("... the PC brings the newest one back"), [&] { return shown() + n.says(); });
    check(n.hosts(QS("The Lantern"), 150000), QS("... and the server hosts the project again"), [&] { return shown() + n.says(); });
    write(desk, folder, doc, last + QS(" Nobody came."));
    check(both(doc, last + QS(" Nobody came.")), QS("... which goes on"), shown);
}
#endif // QB_NAS_SERVER

static void testSyncedHost(const QString &tmp)
{
    std::printf("== a sync program writes into the folder of the PC that shares\n");
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    check(pairUp(desk, tablet), QS("a PC and a tablet are paired"));
    const Shared p = shared(desk, QS("The Pier"));
    const QString copy = join(desk, tablet, p);
    // (an own device is let in at once, or the PC allows it)
    if (!isIn(tablet, p.uuid, 5000) && asks(desk, p.uuid, tablet.id))
        desk.run("letin", {{QS("uuid"), p.uuid}, {QS("device"), tablet.id}, {QS("right"), QS("own")}});
    check(!copy.isEmpty() && isIn(tablet, p.uuid, 60000), QS("the tablet has joined"), [&] { return dump(tablet.state(p.uuid)); });
    const auto both = [&](const QString &d, const QString &what) { return waitFor([&] { return desk.text(p.folder, d) == what && tablet.text(copy, d) == what && !is(tablet.state(p.uuid), "pending"); }, 60000); };
    const auto shown = [&] {
        return desk.text(p.folder, p.doc) + QS(" | ") + tablet.text(copy, p.doc) + QS(" | ") + desk.text(p.folder, p.doc2) + QS(" | ") + tablet.text(copy, p.doc2) + QLatin1Char(' ') + dump(desk.state(p.uuid)) + dump(tablet.state(p.uuid));
    };
    const QByteArray old = readAll(fileOf(p.folder, p.doc)), old2 = readAll(fileOf(p.folder, p.doc2));
    write(tablet, copy, p.doc, QS("The gulls slept. The tide came in."));
    write(tablet, copy, p.doc2, QS("The boats lay still."));
    check(both(p.doc, QS("The gulls slept. The tide came in.")) && both(p.doc2, QS("The boats lay still.")), QS("(two texts are written on the tablet)"), shown);
    // the PC's program does not run, for longer than the tablet waits (Service::Config::aloneMs: it goes on by itself, and asks for its locks again later)
    desk.end();
    putFile(fileOf(p.folder, p.doc), old);
    pause(4500);
    desk.start();
    check(both(p.doc, QS("The gulls slept. The tide came in.")) && questionsOf(copy) == 0, QS("an older text while the PC does not run: the tablet brings the newer one back"), shown);
    check(isIn(tablet, p.uuid, 60000), QS("... and is connected as before"), shown);
    // it runs, and its window opens the project (a window of this test never gives a text up by itself, as the program does after five seconds: the tablet closes it)
    tablet.run("close");
    putFile(fileOf(p.folder, p.doc2), old2);
    // (0.114.0: the lock that the tablet asks for again is given a few seconds later, when its window is closed already, and goes back at once. Before, it
    // stayed until the tablet's program ended)
    QJsonObject wrote;
    waitFor([&] {
        wrote = desk.run("write", {{QS("folder"), p.folder}, {QS("doc"), p.doc}, {QS("text"), QS("The gulls slept. The tide came in. Nobody saw it.")}});
        return is(wrote, "ok") || !text(wrote, "error").contains(QLatin1String("LOCK_HELD"));
    }, 20000);
    check(is(wrote, "ok"), QS("the PC's window writes, once the tablet's is closed"), [&] { return dump(wrote); });
    check(both(p.doc2, QS("The boats lay still.")) && both(p.doc, QS("The gulls slept. The tide came in. Nobody saw it.")) && questionsOf(copy) == 0,
          QS("an older text while the PC runs: the tablet brings the newer one back, and what the PC wrote meanwhile is there, too"), shown);
    // a text that nobody knows
    desk.end();
    putFile(fileOf(p.folder, p.doc), readAll(fileOf(p.folder, p.doc2)));
    desk.start();
    check(waitFor([&] { return questionsOf(p.folder) == 1 && questionsOf(copy) == 1; }, 90000), QS("a text that nobody knows becomes a question on both"), shown);
    check(isIn(tablet, p.uuid, 60000) && waitFor([&] { return desk.text(p.folder, p.doc) == tablet.text(copy, p.doc); }), QS("... and both have the same"), shown);
    write(tablet, copy, p.doc2, QS("The boats lay still. A light went out."));
    check(both(p.doc2, QS("The boats lay still. A light went out.")), QS("... and go on"), shown);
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
    AppSettings::instance().load();
    AppSettings::instance().backupOnClose = AppSettings::instance().backupOnOpen = AppSettings::instance().backupOnManualSave = false;
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available() || !net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("this build has no encryption\n0 failure(s)\n");
        return 0;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0113N_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{
#ifdef QB_NAS_SERVER
        {QS("puton"), testPutOn}, {QS("off"), testOff}, {QS("mixed"), testMixed}, {QS("emergency"), testEmergency}, {QS("over"), testOver}, {QS("leftlive"), testLeftoverLive}, {QS("leftall"), testLeftoverAll}, {QS("syncednas"), testSyncedNas},
#endif
        {QS("leftcopy"), testLeftoverCopy}, {QS("leftwho"), testLeftoverWho}, {QS("leftheld"), testLeftoverHeld}, {QS("leftwindow"), testLeftoverWindow}, {QS("leftswitches"), testLeftoverSwitches}, {QS("syncedhost"), testSyncedHost}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (tools/run-all-tests.sh reads the last line)
    return failures ? 1 : 0;
}
