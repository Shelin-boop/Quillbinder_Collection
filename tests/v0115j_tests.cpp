// 0.115.0: a joined project that cannot be opened on this device can be left, and joined once more. A copy could be left only in the window that had it
// open: one that did not open stayed joined for good, and its project was offered to this device no more. This process is a tablet with its main window,
// the PC that shares the projects is a process of its own. Checks:
//   gone      the folder of the copy is not there: the program names the way, the Join window lists the copy with Leave..., and the project is joined anew
//   damaged   files of the copy are damaged, or its project file is: nothing in the folder is deleted, unsent text becomes a recovery draft, a new copy
//   nokey     a copy whose files no key on this device opens; one that waits until a device lets it in
//   windows   the list, the button, and the questions, in English and German
//   drive     Windows only: the copy lies on a drive that is not connected
//   xvfb-run -a ./qb_v0115j_tests /tmp/shots        (QB_V0115J_PART=<gone|damaged|...>[,...] runs those parts)
static const char *kSuite = "v0115j";
#include "keys_here_fixture.h"

#include "core/PathSafety.h"
#include "ui/AccessAsk.h"

#include <QCryptographicHash>
#include <QItemSelectionModel>
#include <QMessageBox>
#include <QProcess>
#include <QTranslator>

// a project of the PC without encryption, shared
static Shared plain(Far &d, const QString &name)
{
    const QJsonObject m = d.run("plain", {{QS("name"), name}});
    Shared p{text(m, "folder"), text(m, "doc"), text(m, "doc2"), {}, {}, name};
    p.uuid = text(d.run("share", {{QS("folder"), p.folder}}), "uuid");
    check(is(m, "ok") && !p.uuid.isEmpty(), QS("(%1 shares \"%2\")").arg(d.name, name));
    return p;
}
static QString joined(Here &tablet, Far &desk, const Shared &p)
{
    desk.run("role", {{QS("uuid"), p.uuid}, {QS("device"), tablet.dev.id->deviceId()}, {QS("role"), QS("editor")}});
    QString err;
    return tablet.dev.svc->joinProject(desk.id, p.uuid, p.title, QS("127.0.0.1"), quint16(desk.port), &err);
}
static bool whole(Here &tablet, const QString &uuid, int ms = 20000)
{
    return waitFor([&] {
        const ClientSession *c = tablet.dev.svc->clientSession(uuid);
        return c && c->state() == ClientSession::State::Ready && c->replicaReady();
    }, ms);
}
static bool openHere(Here &tablet, const QString &folder)
{
    const QString file = Project::resolveProjectFile(folder);
    return tablet.w->openProject(file.isEmpty() ? folder : file);
}
static QMap<QString, QByteArray> all(const QString &folder, bool withLiveSync)
{
    QMap<QString, QByteArray> l;
    for (const QString &f : filesOf(folder))
        if (withLiveSync || !f.startsWith(QLatin1String("livesync")))
            l.insert(f, readAll(folder + QLatin1Char('/') + f));
    return l;
}
static void put(const QString &file, const QByteArray &b)
{
    QFile f(file);
    check(f.open(QIODevice::WriteOnly) && f.write(b) == b.size(), QS("(%1)").arg(QFileInfo(file).fileName()));
}

// Opens a copy that cannot be opened, as the writer does it: the message, its button, and the Join window with the copy chosen. `before`: another box that comes first.
struct Told {
    QString text, way;
    livesync::JoinDialog *join = nullptr;
};
static Told opened(Here &tablet, const QString &folder, const char *before = nullptr, const QString &picture = QString())
{
    Told t;
    bool over = false;
    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &look, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || !box->isVisible())
            return;
        if (box->objectName() != QLatin1String("joinedCannotOpen")) {
            if (!before || box->objectName() != QLatin1String(before))
                check(false, QS("(no other window comes: %1)").arg(box->objectName() + QLatin1Char(' ') + box->text()));
            box->reject();
            return;
        }
        t.text = box->text();
        t.way = box->informativeText();
        shot(box, picture);
        over = true;
        look.stop();
        click(box, "joinedCannotOpenJoin");
    });
    look.start(40);
    const bool ok = openHere(tablet, folder);
    look.stop();
    check(!ok && over, QS("the copy does not open, and the program names the way out"), t.text);
    t.join = top<livesync::JoinDialog>("joinDialog");
    return t;
}
static QTreeWidgetItem *rowOf(livesync::JoinDialog *join, const QString &uuid)
{
    auto *tree = in<QTreeWidget>(join, "joinTree");
    for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == uuid)
            return tree->topLevelItem(i);
    return nullptr;
}
static QStringList broken(Here &tablet)
{
    QStringList l;
    for (const auto &c : tablet.ctl.cannotOpen())
        l << c.title + QLatin1Char(' ') + QString::number(c.why);
    return l;
}
// Leave... in the Join window; `yes`: the answer. What was asked
static QString leave(livesync::JoinDialog *join, bool yes)
{
    QString asked;
    livesync::dialogHooks().confirm = [&](QWidget *, const QString &, const QString &text, const QString &) {
        asked = text;
        return yes;
    };
    click(join, "joinButton");
    livesync::dialogHooks().confirm = nullptr;
    return asked;
}
// the project is listed again, and Join makes a copy that opens by itself; its folder
static QString joinAgain(Here &tablet, livesync::JoinDialog *join, const Shared &p)
{
    check(waitFor([&] { auto *r = rowOf(join, p.uuid); return r && r->text(0) == p.title; }, 30000), QS("the project is offered again"), [&] { return in<QTreeWidget>(join, "joinTree")->topLevelItemCount() ? in<QTreeWidget>(join, "joinTree")->topLevelItem(0)->text(0) : QString(); });
    if (auto *r = rowOf(join, p.uuid))
        in<QTreeWidget>(join, "joinTree")->setCurrentItem(r);
    check(in<QPushButton>(join, "joinButton")->text() == QLatin1String("Join"), QS("... with Join"));
    click(join, "joinButton");
    check(waitFor([&] { return tablet.w->project() && tablet.w->project()->title() == p.title; }, 30000), QS("the new copy comes, and opens by itself"));
    return tablet.w->project() ? tablet.w->project()->folderPath() : QString();
}

static void testGone(const QString &tmp)
{
    std::printf("== the folder of the copy is not there\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("this program and a PC are paired"));
    const Shared ferry = plain(desk, QS("Night Ferry")), harbor = plain(desk, QS("Old Harbor"));
    const QString copy = joined(tablet, desk, ferry), other = joined(tablet, desk, harbor);
    check(whole(tablet, ferry.uuid) && whole(tablet, harbor.uuid) && openHere(tablet, copy), QS("two projects are joined, and open"));
    QString err;
    const QString mine = makeProject(tmp + QS("/own"), QS("My Own")).folder;
    check(!tablet.dev.svc->shareProject(mine, &err).isEmpty() && broken(tablet).isEmpty(), QS("projects that open are not listed as broken, and what this device shares itself is not, either"), err + broken(tablet).join(QLatin1Char('|')));
    tablet.w->closeProject();
    tablet.dev.svc->stop();
    QDir(copy).removeRecursively();
    check(tablet.dev.svc->start(&err) && broken(tablet) == QStringList{QS("Night Ferry 0")}, QS("the folder is gone: the copy cannot be opened"), err + broken(tablet).join(QLatin1Char('|')));
    tablet.dev.svc->setPeerAddress(desk.id, QS("127.0.0.1"), quint16(desk.port));
    desk.run("at", {{QS("device"), tablet.dev.id->deviceId()}, {QS("port"), int(tablet.dev.svc->port())}});
    const Told t = opened(tablet, copy, nullptr, QS("gone"));
    check(t.text.contains(QLatin1String("No project was found at")) && t.way.contains(QLatin1String("Desk shares the project")) && t.way.contains(QLatin1String("Leave...")), QS("... it says why, and how to get a new copy"), t.text + t.way);
    QTreeWidgetItem *r = rowOf(t.join, ferry.uuid);
    check(r && r->isSelected() && r->text(0) == QLatin1String("Night Ferry (cannot be opened)") && says(t.join, "joinNote").contains(QLatin1String("folder of this device's copy is not there")) && r->text(1) == QLatin1String("Desk") && !rowOf(t.join, harbor.uuid),
          QS("the Join window has the copy in its list, and it is chosen; the other one is not there"), r ? r->text(0) : QString());
    check(in<QPushButton>(t.join, "joinButton")->text() == QLatin1String("Leave...") && in<QPushButton>(t.join, "joinButton")->isEnabled(), QS("the button says Leave..."));
    shot(t.join, QS("join-gone"));
    // (a list that gets the focus has its first line as the current one, and nobody has chosen it; on a tablet that came before the program chose the line)
    if (auto *tree = in<QTreeWidget>(t.join, "joinTree"); tree && r) {
        tree->selectionModel()->clear();
        tree->selectionModel()->setCurrentIndex(tree->model()->index(0, 0), QItemSelectionModel::NoUpdate);
        const QString unchosen = r->isSelected() ? QS("(selected)") : says(t.join, "joinNote");
        tree->selectionModel()->select(tree->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        check(unchosen.isEmpty() && tree->currentItem() == r && r->isSelected() && says(t.join, "joinNote").contains(QLatin1String("folder of this device's copy is not there")),
              QS("... and says what is wrong with it, also when the list had the focus before the line was chosen"), unchosen + QLatin1Char('|') + says(t.join, "joinNote"));
    }
    const QString asked = leave(t.join, false);
    check(asked.contains(QDir::toNativeSeparators(copy)) && asked.contains(QLatin1String("drive that is not connected")) && broken(tablet).size() == 1 && rowOf(t.join, ferry.uuid), QS("it asks first, and a no leaves everything as it is"), asked);
    leave(t.join, true);
    check(broken(tablet).isEmpty() && says(t.join, "joinNote").contains(QLatin1String("You have left \"Night Ferry\"")) && !QFileInfo::exists(copy), QS("a yes: it is left"), says(t.join, "joinNote"));
    tablet.dev.svc->drafts(ferry.uuid);
    check(!QFileInfo::exists(copy), QS("... and nobody makes the folder again"));
    const QString again = joinAgain(tablet, t.join, ferry);
    check(again == copy && tablet.w->project() && tablet.w->project()->docs()->text(ferry.doc)->toPlainText().contains(QS("lighthouse")), QS("... with its text"), again);
    check(whole(tablet, harbor.uuid) && broken(tablet).isEmpty(), QS("the other project goes on"), broken(tablet).join(QLatin1Char('|')));
    desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc2}, {QS("text"), QS("Written on the PC after it.")}});
    check(waitFor([&] { return tablet.w->project()->docs()->text(ferry.doc2)->toPlainText().contains(QS("after it")); }), QS("... and follows the PC"));
    Q_UNUSED(other);
}

static void testDamaged(const QString &tmp)
{
    std::printf("== files of the copy are damaged\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("this program and a PC are paired"));
    const Shared ferry = plain(desk, QS("Night Ferry")), harbor = plain(desk, QS("Old Harbor"));
    const QString copy = joined(tablet, desk, ferry), other = joined(tablet, desk, harbor);
    check(whole(tablet, ferry.uuid) && whole(tablet, harbor.uuid) && openHere(tablet, copy), QS("two projects are joined, and open"));
    tablet.w->closeProject();
    desk.run("stop");
    waitFor([&] { return tablet.dev.svc->clientSession(ferry.uuid) && tablet.dev.svc->clientSession(ferry.uuid)->state() != ClientSession::State::Ready; });
    {
        // (an entry of the outbox: what a device wrote that no other one had seen when its copy could not be used any more)
        Outbox box(copy + QS("/livesync-local"));
        const QByteArray words = "Written on the tablet, and never sent.";
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(words, QCryptographicHash::Sha256).toHex());
        tablet.dev.svc->stop();
        const collab::ServiceScope scope;
        check(box.load() && !box.add(QJsonArray{proto::toJson(proto::Unit{QS("doc:") + ferry.doc, {}, {}, {proto::FileOp{proto::FileOp::Put, QS("content/") + ferry.doc + QS("/text.md"), hash, words.size()}}})}, {{hash, words}}, 1).isEmpty(),
              QS("(text that was not sent yet)"));
    }
    put(copy + QS("/livesync-replica.json"), "{\"p\":\"");
    QString err;
    check(tablet.dev.svc->start(&err) && broken(tablet) == QStringList{QS("Night Ferry 2")}, QS("what Live Sync knows of the copy is damaged: it cannot be used"), err + broken(tablet).join(QLatin1Char('|')));
    const auto before = all(copy, false);
    Told t = opened(tablet, copy, nullptr, QS("damaged"));
    check(t.text.contains(QLatin1String("Live Sync cannot take this project now")) && rowOf(t.join, ferry.uuid) && says(t.join, "joinNote").contains(QLatin1String("files of this device's copy are damaged")), QS("... it says so"), t.text);
    const QString asked = leave(t.join, true);
    check(asked.contains(QLatin1String("nothing is deleted")) && asked.contains(QLatin1String("did not send yet")), QS("the question says what stays"), asked);
    check(broken(tablet).isEmpty() && all(copy, false) == before && before.size() > 3, QS("it is left, and every file of the project is there as it was"), QString::number(before.size()));
    const QList<Service::DraftEntry> drafts = tablet.dev.svc->drafts(ferry.uuid);
    check(drafts.size() == 1 && tablet.dev.svc->draftContent(drafts.value(0).id).text == "Written on the tablet, and never sent.", QS("what was not sent is a recovery draft"), QString::number(drafts.size()));
    desk.run("start");
    desk.port = desk.run("hello").value(QS("port")).toInt();
    tablet.dev.svc->setPeerAddress(desk.id, QS("127.0.0.1"), quint16(desk.port));
    desk.run("at", {{QS("device"), tablet.dev.id->deviceId()}, {QS("port"), int(tablet.dev.svc->port())}});
    const QString again = joinAgain(tablet, t.join, ferry);
    check(again != copy && QFileInfo(again).fileName() == QLatin1String("Night Ferry 2.quillbinder") && all(copy, false) == before, QS("the new copy lies beside the old one"), again);
    tablet.w->closeProject();

    std::printf("== the project file of the copy is damaged\n");
    desk.run("stop");
    tablet.dev.svc->stop();
    const QString file = Project::resolveProjectFile(other);
    put(file, "<QuillbinderProject><Binder>");
    QFile::remove(Project::spareCopyOf(file));
    check(tablet.dev.svc->start(&err), QS("(Live Sync starts)"), err);
    t = opened(tablet, other, "spareCopyQuestion", QS("project-file"));
    check(rowOf(t.join, harbor.uuid) && broken(tablet) == QStringList{QS("Old Harbor 2")}, QS("only opening it shows that it is damaged: from then on it is listed"), t.text + broken(tablet).join(QLatin1Char('|')));
    if (t.join) {
        leave(t.join, true);
        check(broken(tablet).isEmpty() && readAll(file) == "<QuillbinderProject><Binder>", QS("... and can be left"));
        t.join->close();
    }
}

static void testNoKey(const QString &tmp)
{
    std::printf("== no key on this device opens the copy\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("this program and a PC are paired"));
    const QJsonObject m = desk.run("old", {{QS("name"), QS("Night Ferry")}});
    Shared ferry{text(m, "folder"), text(m, "doc"), text(m, "doc2"), {}, {}, QS("Night Ferry")};
    ferry.uuid = text(desk.run("share", {{QS("folder"), ferry.folder}}), "uuid");
    check(is(m, "ok") && !ferry.uuid.isEmpty(), QS("the PC shares a project with the writer's keys of before 0.113"));
    const QString copy = joined(tablet, desk, ferry);
    check(waitFor([&] { return crypto::accessFor(copy) == crypto::Access::NoSecretKey; }) && broken(tablet) == QStringList{QS("Night Ferry 1")}, QS("this device has joined it, and has none of the keys"), broken(tablet).join(QLatin1Char('|')));
    tablet.w->findChild<livesync::LiveSyncUi *>()->openJoin(ferry.uuid);
    auto *join = top<livesync::JoinDialog>("joinDialog");
    check(rowOf(join, ferry.uuid) && rowOf(join, ferry.uuid)->isSelected() && says(join, "joinNote").contains(QLatin1String("No key on this device")), QS("the Join window lists it"));
    const auto before = all(copy, false);
    leave(join, true);
    check(broken(tablet).isEmpty() && all(copy, false) == before, QS("it is left, and its files are as they were"));
    check(waitFor([&] { auto *r = rowOf(join, ferry.uuid); return r && r->text(0) == ferry.title; }, 30000), QS("... and offered again"));

    std::printf("== a copy that waits until a device lets it in\n");
    const Shared novel = shared(desk, QS("My Novel"));
    joined(tablet, desk, novel);
    check(waitFor([&] { return top<QDialog>("keyWait") != nullptr; }) && broken(tablet) == QStringList{QS("My Novel 3")}, QS("the PC is asked, and this device waits"), broken(tablet).join(QLatin1Char('|')));
    check(waitFor([&] { return rowOf(join, novel.uuid) && rowOf(join, novel.uuid)->text(0) == QLatin1String("My Novel (waits for access)"); }, 15000), QS("the Join window says so"));
    if (auto *r = rowOf(join, novel.uuid)) {
        in<QTreeWidget>(join, "joinTree")->setCurrentItem(r);
        const QString asked = leave(join, true);
        check(asked.contains(QLatin1String("waits until another one lets it in")) && broken(tablet).isEmpty(), QS("it can be left without an answer"), asked);
        check(waitFor([&] { return !top<QDialog>("keyWait"); }), QS("... and the window that waits goes"));
        check(waitFor([&] { return askOf(desk, novel.uuid, tablet.dev.id->deviceId()).isEmpty() || !is(askOf(desk, novel.uuid, tablet.dev.id->deviceId()), "there"); }), QS("... the PC does not wait for it any more"), [&] { return dump(askOf(desk, novel.uuid, tablet.dev.id->deviceId())); });
    }
    join->close();
}

static void testWindows(const QString &)
{
    std::printf("== the windows\n");
    using namespace qb::livesync;
    FakeLiveSyncControl fake;
    fake.on = true;
    setLiveSyncControl(&fake);
    fake.remote = {RemoteProject{QS("u0"), QS("Salt Road"), QS("d1"), QS("Desk"), true}};
    using C = LiveSyncControl::CannotOpen;
    const QList<C> list{{QS("u1"), QS("Night <b>Ferry</b>"), QS("/home/writer/replicas/u1/Night Ferry.quillbinder"), QS("Desk"), C::Gone},
                        {QS("u2"), QS("Old Harbor"), QS("/home/writer/replicas/u2/Old Harbor.quillbinder"), QS("NAS"), C::NoKey},
                        {QS("u3"), QS("My Novel"), QS("/home/writer/replicas/u3/My Novel.quillbinder"), QS("Desk"), C::Damaged},
                        {QS("u4"), QS("Diary"), QS("/home/writer/replicas/u4/Diary.quillbinder"), QS("NAS"), C::Waiting}};
    fake.broken = list;
    const auto look = [&](bool german) {
        JoinDialog d(nullptr);
        d.resize(760, 460);
        d.show();
        pause(80);
        auto *tree = in<QTreeWidget>(&d, "joinTree");
        QString seen;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            seen += tree->topLevelItem(i)->text(0) + QLatin1Char('\n') + tree->topLevelItem(i)->toolTip(0) + QLatin1Char('\n');
        for (const C &c : list) {
            d.choose(c.uuid);
            seen += says(&d, "joinNote") + QLatin1Char('\n');
        }
        d.choose(QS("u0"));
        check(says(&d, "joinNote").isEmpty(), QS("(nothing is said about a project that is only offered)"), says(&d, "joinNote"));
        d.choose(QS("u3"));
        pause(80);
        check(in<QLabel>(&d, "joinNote")->height() >= in<QLabel>(&d, "joinNote")->heightForWidth(in<QLabel>(&d, "joinNote")->width()), QS("(the note has the room for its lines)"));
        seen += in<QPushButton>(&d, "joinButton")->text() + QLatin1Char('\n');
        shot(&d, german ? QS("list-de") : QS("list"));
        for (const C &c : list) { // (the questions, as the program shows them)
            bool shown = false;
            QTimer::singleShot(150, &d, [&] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                shown = true;
                seen += box->text() + box->informativeText() + QLatin1Char('\n');
                check(box->textFormat() == Qt::PlainText, QS("(plain text)"));
                shot(box, QS("leave-%1%2").arg(c.uuid, german ? QS("-de") : QString()));
                box->reject();
            });
            check(!leaveCopyFlow(&d, c) && shown, QS("the question for \"%1\"").arg(c.title));
        }
        return seen;
    };
    const QString english = look(false);
    check(english.count(QLatin1String("Leave \"")) == 4 && english.contains(QLatin1String("Leave...")) && fake.calls.filter(QS("leavecopy")).isEmpty(), QS("four copies, four questions; Cancel leaves none"), english);
    {
        JoinDialog d(nullptr);
        d.show();
        d.choose(QS("u0"));
        check(in<QPushButton>(&d, "joinButton")->text() == QLatin1String("Join"), QS("a project that is offered has Join"));
        d.choose(QS("u2"));
        leave(&d, true);
        check(fake.calls.contains(QS("leavecopy:u2")) && !rowOf(&d, QS("u2")) && rowOf(&d, QS("u3")), QS("Leave: this one goes from the list"), fake.calls.join(QLatin1Char(' ')));
        pause(50);
        emit fake.discoveredChanged();
        check(says(&d, "joinNote").contains(QLatin1String("You have left \"Old Harbor\"")), QS("... and the window says what comes next"), says(&d, "joinNote"));
    }
    fake.broken = list;
    QTranslator german;
    check(german.load(QS(":/translations/quillbinder_de.qm")), QS("(German)"));
    qApp->installTranslator(&german);
    const QString de = look(true);
    check(!de.contains(QLatin1String("cannot")) && !de.contains(QLatin1String("Leave")) && !de.contains(QLatin1String("This device")) && !de.contains(QLatin1String("waits")) && de.contains(QLatin1String("Verlassen...")), QS("in German"), de);
    qApp->removeTranslator(&german);
    setLiveSyncControl(nullptr);
}

// Windows only: the copy lies on a stick (a letter of its own), and the stick is not connected. It is no reason to leave the project: with the stick it goes on.
static void testDrive(const QString &tmp)
{
    std::printf("== the drive of the copy is not connected\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("this program and a PC are paired"));
    const Shared ferry = plain(desk, QS("Night Ferry"));
    const QString copy = joined(tablet, desk, ferry), root = tmp + QS("/stick");
    check(whole(tablet, ferry.uuid), QS("a project is joined"));
    tablet.dev.svc->stop();
    QString drive;
    for (char l = 'Q'; l <= 'Y' && drive.isEmpty(); ++l)
        if (!QFileInfo::exists(QLatin1Char(l) + QS(":/")))
            drive = QLatin1Char(l) + QS(":");
    const auto stick = [&](bool in) {
        return QProcess::execute(QS("subst"), {drive, in ? QDir::toNativeSeparators(root) : QS("/D")}) == 0 && QFileInfo::exists(drive + QLatin1Char('/')) == in;
    };
    const QString there = drive + QS("/Night Ferry.quillbinder");
    QString err;
    {
        Registry reg(tmp + QS("/Tablet"));
        RegistryEntry e;
        const bool ok = QDir().mkpath(root) && QDir().rename(copy, root + QS("/Night Ferry.quillbinder")) && stick(true) && QFileInfo(there).isDir() && reg.find(ferry.uuid, &e);
        check(ok, QS("(its copy is on the stick %1)").arg(drive));
        if (!ok)
            return;
        e.folder = there;
        reg.upsert(e);
    }
    check(tablet.dev.svc->start(&err) && whole(tablet, ferry.uuid) && broken(tablet).isEmpty(), QS("the copy on the stick is used"), err);
    tablet.dev.svc->stop();
    check(stick(false) && tablet.dev.svc->start(&err) && broken(tablet) == QStringList{QS("Night Ferry 0")}, QS("without the stick its folder is not there"), broken(tablet).join(QLatin1Char('|')));
    tablet.dev.svc->setPeerAddress(desk.id, QS("127.0.0.1"), quint16(desk.port));
    const Told t = opened(tablet, there, nullptr, QS("drive"));
    check(t.text.contains(QDir::toNativeSeparators(there)) && t.text.contains(QLatin1String("on a drive that is not connected")), QS("... the program says so"), t.text);
    const QString asked = leave(t.join, false);
    check(asked.contains(QDir::toNativeSeparators(there)) && asked.contains(QLatin1String("connect the drive")), QS("... and the question before leaving, too"), asked);
    t.join->close();
    desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc2}, {QS("text"), QS("Written while the stick was away.")}});
    check(stick(true) && openHere(tablet, there), QS("the stick is connected: the project opens"));
    check(waitFor([&] { return tablet.w->project() && tablet.w->project()->docs()->text(ferry.doc2)->toPlainText().contains(QS("stick was away")); }) && broken(tablet).isEmpty(), QS("... and follows the PC again"), broken(tablet).join(QLatin1Char('|')));
    tablet.w->closeProject();
    tablet.dev.svc->stop();
    stick(false);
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
        qputenv("QB_NO_UPDATE_CHECK", "1");
    }
    if (far && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if (far)
        return keyDeviceMain();
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QApplication::setFont(QFont(QS("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QS("light");
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    theme::apply();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available() || !net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("this build has no encryption or no Botan TLS\n0 failure(s)\n");
        return 0;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0115J_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> tests{{QS("gone"), testGone}, {QS("damaged"), testDamaged}, {QS("nokey"), testNoKey}, {QS("windows"), testWindows}, {QS("drive"), testDrive}};
    for (const auto &[name, run] : tests)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (tools/run-all-tests.sh reads the last line)
    return failures ? 1 : 0;
}
