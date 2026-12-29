// 0.113.0: projects with keys of their own in Live Sync (collab/KeyAccess.h). Each device is a process of its own, this program once more with a home
// folder and a key store of its own, and they talk to each other as the programs do. Checks:
//   letin    a device that may join gets nothing of the project before somebody lets it in; the question, the answer, a refusal; it opens only this
//            one project; what it writes the others read; a second project stays closed
//   away     the access is taken away: a new key, everything encrypted once more, the others go on; the device that is out reads nothing new
//   road     the host may not decide (as on a NAS): it passes the question on, both devices show the same six digits, once; a host that puts a key of its
//            own in between makes them differ; the rights of somebody else's device
//   words    the six words of the sheet let a new device in, wrong ones do not; a device that was away gets the new key when it comes back
//   over     a shared project from before 0.113 is changed over: every device gets the new key at once, one that was switched off meanwhile when it
//            comes back, with what was written on it; one that was taken off the list has to ask; overhosted: the same while another device hosts it
//   meanwhile, late      a copy opens at every moment of the change, also before Live Sync has taken the device's access
//   askwindow, waitwindow, digits      the same in the program's windows: this process is one of the devices, with its main window
//   ./qb_v0113s_tests /tmp/shots        (QB_V0113S_PART=<letin|away|...>[,...] runs those parts)
static const char *kSuite = "v0113s";
#include "keys_here_fixture.h"

#include "core/collab/Questions.h"
#include "ui/AccessAsk.h"
#include "ui/ProjectAccess.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/RecoverySheet.h"

#include <QTextCursor>
#include <QCheckBox>
#include <QMessageBox>
#include <QRadioButton>
#include <QTreeWidget>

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
    copyTree(diary.folder, tmp + QS("/stolen/Diary.quillbinder"));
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
    copyTree(novel.folder, tmp + QS("/stolen/New.quillbinder"));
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

static void testAgain(const QString &tmp)
{
    std::printf("== the programs are started again\n");
    Far desk(tmp, QS("Desk")), tablet(tmp, QS("Tablet"));
    check(pairUp(desk, tablet), QS("a PC and a tablet are paired"));
    const Shared novel = shared(desk, QS("My Novel"));
    const QString copy = join(desk, tablet, novel);
    asks(desk, novel.uuid, tablet.id);
    desk.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), tablet.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(isIn(tablet, novel.uuid) && reads(tablet, copy, novel.doc, QS("lighthouse")), QS("the tablet is let in"), [&] { return dump(tablet.state(novel.uuid, copy)); });
    tablet.run("close");
    desk.run("close");
    const QString one = desk.id, two = tablet.id;
    desk.again();
    tablet.again();
    check(desk.id == one && tablet.id == two, QS("both programs end, and are started again"));
    tablet.run("at", {{QS("device"), desk.id}, {QS("port"), desk.port}});
    // (no window has opened the project yet: Live Sync alone opens it with the device's key)
    check(waitFor([&] { return is(desk.state(novel.uuid), "hosting") && is(tablet.state(novel.uuid), "ready"); }, 30000), QS("the PC hosts the project before anybody opens it there, and the tablet is connected"),
          [&] { return dump(desk.state(novel.uuid)) + dump(tablet.state(novel.uuid)); });
    write(tablet, copy, novel.doc, QS("After the start."));
    check(reads(desk, novel.folder, novel.doc, QS("After the start.")), QS("... and what is written there arrives"));
}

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
    // (comparing takes a writer a minute or two; the hosting would go back to the PC meanwhile, and the conversation would end with the connection)
    const QString second = text(digits(desk), "code");
    nas.run("handback", {{QS("ms"), 500}});
    pause(4000);
    check(is(nas.state(novel.uuid), "hosting") && !second.isEmpty() && text(digits(desk), "code") == second && text(digits(tablet), "code") == second, QS("while they are compared the hosting does not change its place"),
          [&] { return dump(nas.state(novel.uuid)) + dump(desk.state(novel.uuid)) + dump(tablet.state(novel.uuid)); });
    nas.run("handback", {{QS("ms"), 0}});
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
    tablet.end(); // (Android: the test app has four second processes; the tablet is not needed any more, the PC is)
    Far more(tmp, QS("Reader"));
    check(pairUp(nas, more) && pairUp(other, more), QS("one more device, which the friend knows"));
    const QString onMore = join(nas, more, novel);
    check(asks(other, novel.uuid, more.id), QS("now the friend is asked, too"));
    o = other.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), more.id}, {QS("right"), pk::rightWord(pk::Right::Own)}});
    check(!is(o, "ok"), QS("the friend can make nobody one of the writer's own"), dump(o));
    o = other.run("letin", {{QS("uuid"), novel.uuid}, {QS("device"), more.id}, {QS("right"), pk::rightWord(pk::Right::Reader)}});
    check(is(o, "ok") && isIn(more, novel.uuid) && reads(more, onMore, novel.doc, QS("From the road.")), QS("... and lets it in without digits, the two are paired"), [&] { return dump(o) + dump(more.state(novel.uuid)); });
    nas.run("handback", {{QS("ms"), 500}});
    check(waitFor([&] { return is(desk.state(novel.uuid), "hosting"); }, 20000), QS("(when nobody compares digits, the hosting goes back to the PC as ever)"), [&] { return dump(nas.state(novel.uuid)) + dump(desk.state(novel.uuid)); });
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
    const QJsonObject fresh = desk.run("newwords", {{QS("uuid"), novel.uuid}, {QS("folder"), novel.folder}});
    check(is(fresh, "ok") && waitFor([&] { return text(tablet.state(novel.uuid).value(QS("waits")).toArray().first().toObject(), "sheet") == text(fresh, "sheet"); }), QS("new words while it waits: it names the new sheet"),
          [&] { return dump(fresh) + dump(tablet.state(novel.uuid)); });
    o = tablet.run("words", {{QS("uuid"), novel.uuid}, {QS("words"), novel.words}});
    check(!is(o, "ok") && is(tablet.state(novel.uuid), "needs"), QS("... the old words are refused"), dump(o));
    o = tablet.run("words", {{QS("uuid"), novel.uuid}, {QS("words"), text(fresh, "words").toUpper()}});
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
    // (Android) another app is in front when the question comes
    otherAppInFront(true);
    const QString copy = text(tablet.run("join", {{QS("device"), desk.dev.id->deviceId()}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    const bool waits = waitFor([&] { return !desk.keys->asks().isEmpty(); });
    pause(600);
    check(waits && !top<QDialog>("keyAsk"), QS("while another app is in front no window comes up behind it"));
    otherAppInFront(false);
    waitFor([&] { return top<QDialog>("keyAsk") != nullptr; });
    QPointer<QDialog> d = top<QDialog>("keyAsk");
    check(d, QS("back in this one: the question is there"));
    check(d && says(d, "keyAskText").contains(QS("\"Tablet\"")) && says(d, "keyAskText").contains(QS("\"My Novel\"")) && !d->isModal(), QS("the question comes up by itself and names the device and the project"));
    if (!d)
        return;
    check(!in<QPushButton>(d, "keyAskAllow")->isEnabled() && !in<QRadioButton>(d, "whoseOwn")->isChecked() && !in<QRadioButton>(d, "whoseOther")->isChecked(), QS("nobody is let in before the writer says whose device it is"));
    shot(d, QS("ask"));
    click(d, "keyAskLater");
    check(waitFor([&] { return !top<QDialog>("keyAsk"); }) && desk.menu("lsAccess")->isVisible() && desk.menu("lsAccess")->isEnabled(), QS("Later: the question stays in the menu of the Live Sync button"));
    otherAppInFront(true);
    otherAppInFront(false);
    pause(300);
    check(!top<QDialog>("keyAsk"), QS("... and does not come up again at every return from another app"));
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
    otherAppInFront(true); // (Android: before the answer of the PC came)
    click(join, "joinButton");
    const bool waits = waitFor([&] { return tablet.keys->waitsFor(diary.uuid); });
    pause(600);
    check(waits && !top<QDialog>("keyWait"), QS("the second project asks, too; no window comes up behind another app"));
    otherAppInFront(false);
    check(waitFor([&] { return top<QDialog>("keyWait") != nullptr; }), QS("back in this one: its window is there"));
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

// ================================================================== over

static void testOver(const QString &tmp)
{
    std::printf("== a shared project from before 0.113 is changed over\n");
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet")), friendly(tmp, QS("Friend")), laptop(tmp, QS("Laptop"));
    const QString usb = tmp + QS("/usb-stick.asc");
    const crypto::Recipients old = writersKeys(usb);
    check(desk.pair(tablet) && desk.pair(friendly) && desk.pair(laptop) && hasKeys(tablet, usb) && hasKeys(friendly, usb) && hasKeys(laptop, usb), QS("this program and three devices, all with the writer's old key"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    QString err;
    check(crypto::encryptFolder(m.folder, old, {}, &err), QS("(a project of before 0.113)"), err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err), deskId = desk.dev.id->deviceId();
    check(!uuid.isEmpty(), QS("it is shared"), err);
    QMap<QString, QString> copies;
    for (Far *d : {&tablet, &friendly, &laptop}) {
        desk.dev.svc->setAccess(uuid, d->id, Role::Editor);
        copies[d->name] = text(d->run("join", {{QS("device"), deskId}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
        check(isIn(*d, uuid) && reads(*d, copies[d->name], m.ch1, QS("lighthouse")), d->name + QS(" reads it with the old key"), [&] { return dump(d->state(uuid)); });
    }
    write(tablet, copies[QS("Tablet")], m.ch2, QS("Written on the tablet before."));
    check(reads(laptop, copies[QS("Laptop")], m.ch2, QS("Written on the tablet before.")), QS("(everybody has it)"));
    // the laptop goes on a journey, and is written on there: the two do not find each other (both have another port now)
    laptop.run("stop");
    desk.dev.svc->stop();
    laptop.run("start");
    check(desk.dev.svc->start(&err), QS("(the PC starts again)"), err);
    for (Far *d : {&tablet, &friendly}) {
        d->run("at", {{QS("device"), deskId}, {QS("port"), int(desk.dev.svc->port())}});
        check(isIn(*d, uuid, 40000), d->name + QS(" is there again"), [&] { return dump(d->state(uuid)); });
    }
    // (alone for some seconds it goes on with its own copy, as its own host: ready as well, but not here)
    const QJsonObject alone = laptop.state(uuid);
    check(!is(alone, "ready") || alone.value(QS("peers")).toInt() > 0, QS("... the laptop is not"), dump(alone));
    check(desk.w->openProject(m.folder + QS("/My Novel.qbx")) && desk.w->project()->isFollower(), QS("it is open in the window"));
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("Written on the tablet before.")); }), QS("(what the tablet wrote is in the window)"));
    bool saw = false, whole = false;
    const Changed c = changeOver(desk.w, [&](QDialog *d) {
        waitFor([&] { return overRow(d, QS("Tablet")) && overRow(d, QS("Tablet"))->text(2) == QLatin1String("ready") && overRow(d, QS("Friend"))->text(2) == QLatin1String("ready"); });
        QTreeWidgetItem *it = overRow(d, QS("Laptop"));
        saw = it && it->text(2).startsWith(QLatin1String("not there")) && !in<QPushButton>(d, "changeOverGo")->isEnabled() && says(d, "changeOverNote").contains(QLatin1String("One device"));
        if (it) { // what to do is said in full, not cut off at the edge of the list
            QTreeWidget *t = it->treeWidget();
            const QRect r = t->visualItemRect(it);
            const int width = t->columnWidth(2) - 10;
            whole = t->fontMetrics().boundingRect(QRect(0, 0, width, 1000), Qt::TextWordWrap, it->text(2)).height() <= r.height() && t->columnViewportPosition(2) + t->columnWidth(2) <= t->viewport()->width()
                && t->itemWidget(it, 1)->height() <= r.height();
        }
        shot(d, QS("over-waiting"));
        if (it)
            it->setCheckState(0, Qt::Unchecked);
        in<QComboBox>(d, ("whose-" + friendly.id).toLatin1().constData())->setCurrentIndex(1);
    }, [&](const QString &step) {
        if (step == QLatin1String("sheet")) // the tablet is switched off in the middle of it
            tablet.run("stop");
    });
    check(saw, QS("the window names the device that is not there, and waits for it"));
    check(whole, QS("... and says in full what to do with it"));
    check(c.done && !c.sheet.words.isEmpty(), QS("without it the project is changed over"), c.result);
    check(c.steps == QStringList({QS("copy"), QS("backup"), QS("sheet"), QS("keys")}), QS("old version, backup, sheet, keys"), c.steps.join(QLatin1Char(' ')));
    check(c.result.contains(QLatin1String("Now: 2 documents with text")), QS("the counts are shown"), c.result);
    const crypto::ProjectSettings now = crypto::settingsOf(m.folder);
    const pk::Info i = pk::read(m.folder);
    check(!now.keySet.isEmpty() && now.recipients.writer != old.writer && i.ok && i.here == pk::Right::Own && pk::hasAccess(now.keySet), QS("the project has keys of its own, and this device has access"));
    check(i.devices.size() == 3 && i.byDevice(tablet.id) && i.byDevice(tablet.id)->right == pk::Right::Own && i.byDevice(friendly.id) && i.byDevice(friendly.id)->right == pk::Right::Reader && !i.byDevice(laptop.id), QS("... the tablet as well, the friend's device without the right to let in others, and the laptop not"));
    check(desk.w->project() && desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("lighthouse")), QS("the project is open in the window all the time"));
    write(friendly, copies[QS("Friend")], m.ch1, QS("Written by the friend after it."));
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("Written by the friend after it.")); }), QS("the friend's device goes on by itself"), [&] { return dump(friendly.state(uuid, copies[QS("Friend")])); });
    friendly.run("close");
    const auto sealed = [&] { const auto se = desk.dev.svc->sealing(uuid); return se.complete && !se.running; };
    check(waitFor(sealed, 30000) && sealedOtherwise(m.folder).isEmpty() && sealedOtherwise(copies[QS("Friend")]).isEmpty(), QS("every file is encrypted to the new key, here and there"),
          [&] { return (sealedOtherwise(m.folder) + sealedOtherwise(copies[QS("Friend")])).join(QLatin1Char(' ')); });
    check(asksHere(desk, uuid).isEmpty(), QS("nobody had to ask"));

    std::printf("== the tablet, which was switched off meanwhile\n");
    tablet.run("start");
    tablet.port = tablet.run("hello").value(QS("port")).toInt();
    tablet.run("at", {{QS("device"), deskId}, {QS("port"), int(desk.dev.svc->port())}});
    check(isIn(tablet, uuid, 40000) && reads(tablet, copies[QS("Tablet")], m.ch1, QS("Written by the friend after it.")), QS("it comes back and has the new key, without a question"), [&] { return dump(tablet.state(uuid, copies[QS("Tablet")])); });
    check(asksHere(desk, uuid).isEmpty(), QS("... nobody was asked"));
    write(tablet, copies[QS("Tablet")], m.ch1, QS("The tablet goes on."));
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("The tablet goes on.")); }), QS("... and writes with it"));
    check(waitFor([&] { return sealedOtherwise(copies[QS("Tablet")]).isEmpty(); }, 30000), QS("... its copy is encrypted to the new key as well"), [&] { return sealedOtherwise(copies[QS("Tablet")]).join(QLatin1Char(' ')); });

    std::printf("== the laptop, which was taken off the list\n");
    tablet.run("close"); // (a document in which another device writes just now waits until that one is done)
    write(laptop, copies[QS("Laptop")], m.ch2, QS("Written on the train."));
    write(laptop, copies[QS("Laptop")], m.ch1, QS("The laptop's own first chapter.")); // (the others wrote in it as well)
    laptop.run("close");
    laptop.run("at", {{QS("device"), deskId}, {QS("port"), int(desk.dev.svc->port())}});
    check(waitFor([&] { return asksHere(desk, uuid).contains(laptop.id); }, 40000), QS("it comes back and asks"), [&] { return dump(laptop.state(uuid, copies[QS("Laptop")])); });
    pause(700);
    check(!laptop.text(copies[QS("Laptop")], m.ch2).contains(QS("The tablet goes on.")) && laptop.text(copies[QS("Laptop")], m.ch2).contains(QS("Written on the train.")), QS("... until then it has its own copy as it was, and gets nothing new"));
    check(desk.keys->letIn(uuid, laptop.id, pk::Right::Own, &err) && isIn(laptop, uuid, 30000), QS("Allow: it is in"), [&] { return err + dump(laptop.state(uuid)); });
    check(waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("Written on the train.")); }, 30000), QS("what was written on it meanwhile is not lost"),
          [&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText() + dump(laptop.state(uuid)); });
    check(reads(laptop, copies[QS("Laptop")], m.ch1, QS("The tablet goes on.")) && waitFor([&] { return sealedOtherwise(copies[QS("Laptop")]).isEmpty(); }, 30000), QS("... it reads the rest, and its copy is encrypted to the new key"),
          [&] { return dump(laptop.state(uuid, copies[QS("Laptop")])) + sealedOtherwise(copies[QS("Laptop")]).join(QLatin1Char(' ')) + QS(" old key %1; text: ").arg(old.writer) + laptop.text(copies[QS("Laptop")], m.ch1) + QLatin1Char(' ') + filesOf(copies[QS("Laptop")]).join(QLatin1Char(' ')); });
    if (qEnvironmentVariableIsSet("QB_TEST_KEEP"))
        QProcess::execute(QS("cp"), {QS("-r"), tmp, qEnvironmentVariable("QB_TEST_KEEP")});
    QByteArray other;
    check(waitFor([&] {
        const QList<Conflict> l = questionsIn(m.folder);
        return desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("The tablet goes on.")) && l.size() == 1 && readOther(m.folder, l.first(), &other) && other.contains("The laptop's own first chapter.");
    }), QS("... and where somebody else wrote in the same document, both are there, and the writer is asked"), [&] { return QS("%1 questions, ").arg(questionsIn(m.folder).size()) + QString::fromUtf8(other); });

    std::printf("== the old version\n");
    const pk::Kept k = pk::keptOf(now.keySet);
    check(!k.oldFolder.isEmpty() && QDir(k.oldFolder).exists() && crypto::settingsOf(k.oldFolder).recipients.writer == old.writer, QS("it lies beside the project, with its old key"));
    {
        const crypto::Access a = crypto::accessFor(k.oldFolder);
        const auto p = Project::open(k.oldFolder, &err);
        check(p && p->docs()->text(m.ch2)->toPlainText().contains(QS("Written on the tablet before.")), QS("... opens, and has everything that was written before"), err + QString::number(int(a)));
    }
}

// ... while another device hosts it: that one looks at the keys that come
static void testOverHosted(const QString &tmp)
{
    std::printf("== the project is changed over from a device that does not host it\n");
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet"));
    const QString usb = tmp + QS("/usb-stick.asc");
    const crypto::Recipients old = writersKeys(usb);
    check(desk.pair(tablet) && hasKeys(tablet, usb), QS("two devices with the writer's old key"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    QString err;
    check(crypto::encryptFolder(m.folder, old, {}, &err), QS("(a project of before 0.113)"), err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err), deskId = desk.dev.id->deviceId();
    check(!uuid.isEmpty() && desk.w->openProject(m.folder + QS("/My Novel.qbx")), QS("it is shared, and open in the window"), err);
    desk.dev.svc->setAccess(uuid, tablet.id, Role::Editor);
    const QString copy = text(tablet.run("join", {{QS("device"), deskId}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    check(isIn(tablet, uuid) && desk.dev.svc->transferHosting(uuid, tablet.id, &err) && waitFor([&] { return is(tablet.state(uuid), "hosting") && desk.keys->isSent(uuid); }, 30000), QS("the tablet hosts it"), [&] { return err + dump(tablet.state(uuid)); });
    bool cannot = false;
    const Changed c = changeOver(desk.w, [&](QDialog *d) {
        waitFor([&] { return overRow(d, QS("Tablet")) && overRow(d, QS("Tablet"))->text(2) == QLatin1String("ready"); });
        if (QTreeWidgetItem *it = overRow(d, QS("Tablet"))) {
            it->setCheckState(0, Qt::Unchecked);
            cannot = !in<QPushButton>(d, "changeOverGo")->isEnabled();
            it->setCheckState(0, Qt::Checked);
        }
    });
    check(cannot, QS("the device that hosts the project cannot be left out"));
    check(c.done, QS("the project is changed over"), c.result);
    const crypto::ProjectSettings now = crypto::settingsOf(m.folder);
    check(!now.keySet.isEmpty() && pk::hasAccess(now.keySet) && waitFor([&] { const QJsonObject t = tablet.state(uuid, copy); return is(t, "sealed") && text(t, "here") == pk::rightWord(pk::Right::Own); }, 30000), QS("both have access, and the tablet encrypts everything to the new key"),
          [&] { return dump(tablet.state(uuid, copy)); });
    check(waitFor([&] { return sealedOtherwise(copy).isEmpty() && sealedOtherwise(m.folder).isEmpty(); }, 30000), QS("... on both devices"), [&] { return (sealedOtherwise(copy) + sealedOtherwise(m.folder)).join(QLatin1Char(' ')); });
    write(tablet, copy, m.ch1, QS("The tablet goes on."));
    check(waitFor([&] { return desk.w->project() && desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("The tablet goes on.")); }), QS("both go on"));
}

// The programs are started again after it, and nobody unlocks the old key any more: what Live Sync itself keeps in the folder of the project is read with
// the new key, on the device that hosts and on one that does not. (Before: "authority.json is damaged", and the project did not open.)
static void testOverRestarted(const QString &tmp)
{
    std::printf("== after the change the programs are started again\n");
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet")), laptop(tmp, QS("Laptop"));
    const QString usb = tmp + QS("/usb-stick.asc");
    const crypto::Recipients old = writersKeys(usb);
    check(desk.pair(tablet) && desk.pair(laptop) && pairUp(tablet, laptop) && hasKeys(tablet, usb) && hasKeys(laptop, usb), QS("three devices with the writer's old key"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    QString err;
    check(crypto::encryptFolder(m.folder, old, {}, &err), QS("(a project of before 0.113)"), err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err), deskId = desk.dev.id->deviceId();
    check(!uuid.isEmpty() && desk.w->openProject(m.folder + QS("/My Novel.qbx")), QS("it is shared, and open in the window"), err);
    QMap<QString, QString> copies;
    for (Far *d : {&tablet, &laptop}) {
        desk.dev.svc->setAccess(uuid, d->id, Role::Editor);
        copies[d->name] = text(d->run("join", {{QS("device"), deskId}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
        check(isIn(*d, uuid) && reads(*d, copies[d->name], m.ch1, QS("lighthouse")), d->name + QS(" has it"), [&] { return dump(d->state(uuid)); });
    }
    write(laptop, copies[QS("Laptop")], m.ch2, QS("Written on the laptop before."));
    check(reads(tablet, copies[QS("Tablet")], m.ch2, QS("Written on the laptop before.")), QS("(everybody has it)"));
    check(desk.dev.svc->transferHosting(uuid, tablet.id, &err) && waitFor([&] { return is(tablet.state(uuid), "hosting") && desk.keys->isSent(uuid) && isIn(laptop, uuid); }, 30000), QS("the tablet hosts it"), [&] { return err; });
    QMap<QString, QByteArray> asBefore; // three of the laptop's files of Live Sync, with the old key
    for (const QString &f : {QS("/livesync/authority.json"), QS("/livesync/membership.json"), QS("/livesync-local/ledger.json")}) {
        QFile x(copies[QS("Laptop")] + f);
        if (x.open(QIODevice::ReadOnly))
            asBefore.insert(x.fileName(), x.readAll());
    }
    const Changed c = changeOver(desk.w, [&](QDialog *d) {
        waitFor([&] { return overRow(d, QS("Tablet")) && overRow(d, QS("Tablet"))->text(2) == QLatin1String("ready") && overRow(d, QS("Laptop"))->text(2) == QLatin1String("ready"); });
    });
    check(c.done, QS("the project is changed over"), c.result);
    check(waitFor([&] { return is(tablet.state(uuid), "sealed"); }, 30000), QS("... and its files are encrypted to the new key"), [&] { return dump(tablet.state(uuid)); });
    // what Live Sync keeps beside the project's files
    const QStringList now = crypto::settingsOf(m.folder).recipients.list();
    const auto left = [&](const QString &folder) {
        QStringList l;
        for (const QString &sub : {QS("livesync"), QS("livesync-local")}) {
            QDirIterator it(folder + QLatin1Char('/') + sub, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                l << QDir(folder).relativeFilePath(it.next());
        }
        if (QFileInfo::exists(folder + QS("/livesync-replica.json")))
            l << QS("livesync-replica.json");
        return Reseal::encryptedOtherwise(folder, l, now);
    };
    const QStringList folders{m.folder, copies[QS("Tablet")], copies[QS("Laptop")]};
    const auto all = [&] {
        QStringList l;
        for (const QString &f : folders)
            l << left(f);
        return l;
    };
    check(waitFor([&] { return all().isEmpty(); }, 15000), QS("so are the files of Live Sync, on every device"), [&] { return all().join(QLatin1Char(' ')); });
    const auto put = [](const QString &file, const QByteArray &data) {
        QFile x(file);
        return x.open(QIODevice::WriteOnly) && x.write(data) == data.size();
    };
    for (Far *d : {&laptop, &tablet}) {
        const bool hosts = d == &tablet;
        d->end();
        if (hosts) { // a file that nobody can read: the device has the same once more, outside the project
            check(put(copies[d->name] + QS("/livesync/authority.json"), "{\"chain\":["), QS("(the tablet's authority.json is damaged)"));
        } else { // ... and the program ended before it was through with them
            bool ok = asBefore.size() == 3;
            for (auto it = asBefore.cbegin(); it != asBefore.cend(); ++it)
                ok = put(it.key(), it.value()) && ok;
            check(ok && left(copies[d->name]).size() == 3, QS("(three files on the laptop have the old key again)"), [&] { return left(copies[d->name]).join(QLatin1Char(' ')); });
        }
        d->start();
        if (!hosts)
            d->run("at", {{QS("device"), tablet.id}, {QS("port"), tablet.port}});
        check(waitFor([&] { const QJsonObject s = d->state(uuid); return is(s, hosts ? "hosting" : "ready") && text(s, "trouble").isEmpty(); }, 40000), d->name + QS(" is started again and goes on"), [&] { return dump(d->state(uuid, copies[d->name])); });
        check(reads(*d, copies[d->name], m.ch2, QS("Written on the laptop before.")), QS("... with everything that was written"));
        check(waitFor([&] { return left(copies[d->name]).isEmpty(); }, 15000), QS("... and all of it has the new key"), [&] { return left(copies[d->name]).join(QLatin1Char(' ')); });
        write(*d, copies[d->name], m.ch1, QS("%1 goes on.").arg(d->name));
        d->run("close"); // (a document in which another device writes just now waits until that one is done)
    }
    desk.dev.svc->setPeerAddress(tablet.id, QS("127.0.0.1"), quint16(tablet.port));
    check(waitFor([&] { return desk.w->project() && desk.w->project()->docs()->text(m.ch1)->toPlainText().contains(QS("Tablet goes on.")); }, 40000), QS("what is written after it arrives at the first device"));
}

// ... and another device opens its copy again and again meanwhile: at every moment it opens, with the text in it
// `late`: opened before Live Sync has taken this device's access (on a slow tablet that took seconds)
static void overMeanwhile(const QString &tmp, bool late)
{
    std::printf(late ? "== a copy is opened before Live Sync has taken the access\n" : "== a copy is opened in the middle of the change\n");
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet"));
    const QString usb = tmp + QS("/usb-stick.asc");
    const crypto::Recipients old = writersKeys(usb);
    check(desk.pair(tablet) && hasKeys(tablet, usb), QS("two devices with the writer's old key"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    QString err;
    {
        auto p = Project::open(m.folder, &err);
        for (int i = 0; p && i < 150; ++i)
            QTextCursor(p->docs()->text(p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Scene %1").arg(i))->id)).insertText(QS("Scene %1. The lighthouse keeper counted the ships again.").arg(i));
        check(p && p->save(&err), QS("(a project with 150 scenes)"), err);
    }
    check(crypto::encryptFolder(m.folder, old, {}, &err), QS("(a project of before 0.113)"), err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err), deskId = desk.dev.id->deviceId();
    check(!uuid.isEmpty() && desk.w->openProject(m.folder + QS("/My Novel.qbx")), QS("it is shared, and open in the window"), err);
    desk.dev.svc->setAccess(uuid, tablet.id, Role::Editor);
    const QString copy = text(tablet.run("join", {{QS("device"), deskId}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    check(isIn(tablet, uuid) && reads(tablet, copy, m.ch1, QS("lighthouse"), 40000), QS("the tablet has it"), [&] { return dump(tablet.state(uuid, copy)); });
    const QStringList idsBefore = crypto::messageKeyIds(copy + QS("/My Novel.qbx"));
    if (late)
        tablet.run("late", {{QS("on"), true}});
    const Changed c = changeOver(desk.w, [&](QDialog *d) { waitFor([&] { return overRow(d, QS("Tablet")) && overRow(d, QS("Tablet"))->text(2) == QLatin1String("ready"); }); });
    check(c.done, QS("the project is changed over"), c.result);
    int times = 0, between = 0;
    QStringList refused;
    // (all of them, the project's own file too: with the new marker alone they are all alike as well)
    const auto sealed = [&] { return crypto::settingsOf(copy).recipients.writer != old.writer && crypto::messageKeyIds(copy + QS("/My Novel.qbx")) != idsBefore && sealedOtherwise(copy).isEmpty(); };
    QElapsedTimer t;
    t.start();
    for (int after = 0; after < 20 && t.elapsed() < 120000;) { // (and some times when it is over)
        const bool done = sealed();
        after += done ? 1 : 0;
        const QJsonObject o = tablet.run("read", {{QS("folder"), copy}, {QS("doc"), m.ch1}});
        ++times;
        between += done ? 0 : 1;
        if (!text(o, "text").contains(QS("lighthouse")))
            refused << text(o, "error");
        if (qEnvironmentVariableIsSet("QB_TEST_LOUD"))
            std::printf("      %lld ms: sealed %d, %s, %s\n", (long long)t.elapsed(), int(done), text(o, "text").isEmpty() ? "refused" : "open", qPrintable(QDir(copy).entryList({QS("*.qbx")}).join(QLatin1Char(' '))));
    }
    check(sealed(), QS("every file of the tablet's copy is encrypted to the new key"), sealedOtherwise(copy).mid(0, 5).join(QLatin1Char(' ')));
    check(between > 0, QS("(the copy was opened while only some of its files had the new key)"), QString::number(times));
    // (refused: does it open a little later, and what does the device know by then?)
    const qint64 until = t.elapsed();
    const bool later = refused.isEmpty() || waitFor([&] { return text(tablet.run("read", {{QS("folder"), copy}, {QS("doc"), m.ch1}}), "text").contains(QS("lighthouse")); }, 60000);
    check(refused.isEmpty(), QS("the copy opens at every moment"),
          QS("%1 of %2 times it did not, in %3 ms (%4 after %5 ms): %6 ").arg(refused.size()).arg(times).arg(until).arg(later ? QS("it did") : QS("not even")).arg(t.elapsed()).arg(refused.value(0)) + dump(tablet.state(uuid, copy)));
    if (late) {
        tablet.run("late", {{QS("on"), false}});
        check(waitFor([&] { return !QFileInfo::exists(pk::keyBeforeFile(copy)); }, 10000) && isIn(tablet, uuid), QS("Live Sync takes it a little later"), [&] { return dump(tablet.state(uuid, copy)); });
        write(tablet, copy, m.ch2, QS("From the tablet, afterward."));
        check(waitFor([&] { return desk.w->project()->docs()->text(m.ch2)->toPlainText().contains(QS("afterward")); }), QS("... and the tablet goes on"), [&] { return dump(tablet.state(uuid, copy)); });
    }
}
// The backup of a large project takes longer than what a device said of itself counts (12 s): the device gets its access all the same.
static void testOverSlow(const QString &tmp)
{
    std::printf("== the backup before the change takes its time\n");
    Here desk(tmp, QS("Desk"));
    AppSettings::instance().backupDir = tmp + QS("/backups");
    Far tablet(tmp, QS("Tablet"));
    const QString usb = tmp + QS("/usb-stick.asc");
    const crypto::Recipients old = writersKeys(usb);
    check(desk.pair(tablet) && hasKeys(tablet, usb), QS("two devices with the writer's old key"));
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    QString err;
    check(crypto::encryptFolder(m.folder, old, {}, &err), QS("(a project of before 0.113)"), err);
    const QString uuid = desk.dev.svc->shareProject(m.folder, &err), deskId = desk.dev.id->deviceId();
    check(!uuid.isEmpty() && desk.w->openProject(m.folder + QS("/My Novel.qbx")), QS("it is shared, and open in the window"), err);
    desk.dev.svc->setAccess(uuid, tablet.id, Role::Editor);
    const QString copy = text(tablet.run("join", {{QS("device"), deskId}, {QS("uuid"), uuid}, {QS("title"), QS("My Novel")}, {QS("port"), int(desk.dev.svc->port())}}), "folder");
    check(isIn(tablet, uuid) && reads(tablet, copy, m.ch1, QS("lighthouse"), 40000), QS("the tablet has it"), [&] { return dump(tablet.state(uuid, copy)); });
    const Changed c = changeOver(
        desk.w, [&](QDialog *d) { waitFor([&] { return overRow(d, QS("Tablet")) && overRow(d, QS("Tablet"))->text(2) == QLatin1String("ready"); }); },
        [](const QString &step) {
            if (step == QLatin1String("backup"))
                pause(13000);
        });
    check(c.done, QS("the project is changed over"), c.result);
    check(waitFor([&] { return text(tablet.state(uuid, copy).value(QS("devices")).toObject(), "Tablet") == pk::rightWord(pk::Right::Own); }, 20000),
          QS("the tablet is on the project's list, as one of the writer's own"), [&] { return dump(tablet.state(uuid, copy)); });
    check(isIn(tablet, uuid) && reads(tablet, copy, m.ch1, QS("lighthouse")), QS("... and has access without asking"), [&] { return dump(tablet.state(uuid, copy)); });
}
static void testOverMeanwhile(const QString &tmp) { overMeanwhile(tmp, false); }
static void testOverLate(const QString &tmp) { overMeanwhile(tmp, true);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool far = qEnvironmentVariableIsSet("QB_TEST_DEVICE");
    if (!far) {
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qbtest::setDataHome(home.path() + QLatin1String("/data"));
        qputenv("HOME", home.path().toUtf8());
        qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
    }
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if (far)
        return keyDeviceMain();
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
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("letin"), testLetIn}, {QS("away"), testAway}, {QS("again"), testAgain}, {QS("road"), testRoad}, {QS("words"), testWords}, {QS("askwindow"), testAskWindow}, {QS("waitwindow"), testWaitWindow}, {QS("digits"), testDigitsWindow}, {QS("over"), testOver}, {QS("overhosted"), testOverHosted}, {QS("meanwhile"), testOverMeanwhile}, {QS("late"), testOverLate}, {QS("slow"), testOverSlow}, {QS("restarted"), testOverRestarted}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (the last line is what every runner looks for)
    return failures ? 1 : 0;
}
