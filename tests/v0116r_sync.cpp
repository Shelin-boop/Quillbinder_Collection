// The marks of the revision pass in a project that two devices share: this program is a tablet with its main window, the PC that shares the
// projects is a process of its own. Also in an encrypted project, for a device that may only read, and with a PC of an older version
// (QB_TEST_DEVICE_PROGRAM_DESK: the program of a suite of that version; then the PC only reads and writes texts).
static const char *kSuite = "v0116r";
#include "keys_here_fixture.h"

#include "ui/Inspector.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"
#include "ui/RevisionWindow.h"

#include <QTest>
#include <QTextCursor>

using revision::Kind;
using revision::Mark;
using revision::Marks;

static Shared plain(Far &d, const QString &name)
{
    const QJsonObject m = d.run("plain", {{QS("name"), name}});
    Shared p{text(m, "folder"), text(m, "doc"), text(m, "doc2"), {}, {}, name};
    p.uuid = text(d.run("share", {{QS("folder"), p.folder}}), "uuid");
    check(is(m, "ok") && !p.uuid.isEmpty(), QS("(%1 shares \"%2\")").arg(d.name, name));
    return p;
}
static QString joined(Here &tablet, Far &desk, const Shared &p, const QString &role = QS("editor"))
{
    desk.run("role", {{QS("uuid"), p.uuid}, {QS("device"), tablet.dev.id->deviceId()}, {QS("role"), role}});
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
static void settle(int ms) { QTest::qWait(ms); }
static QStringList marksIn(const QString &folder) { return filesOf(folder).filter(QS("tooldata/revision/")); }
static QString wordsAt(Project *p, const Mark *m)
{
    if (m)
        p->docs()->text(m->document); // (the place is looked up when the text is read, as for an editor)
    return m && !m->gone ? p->docs()->plainText(m->document).mid(m->at.start, m->at.end - m->at.start) : QS("(gone)");
}
static QString markHere(Project *p, const QString &doc, const QString &words, const QString &note)
{
    const QString all = p->docs()->plainText(doc);
    Mark m;
    m.document = doc;
    m.kind = Kind::Rewrite;
    m.note = note;
    const int at = int(all.indexOf(words));
    m.at = revision::anchorAt(all, at, at + int(words.size()));
    return at < 0 ? QString() : p->revisionMarks()->add({m}).value(0);
}

static const QString kOne = QS("The ferry left at nine. Nobody had paid for the second lamp. The captain counted the ropes."),
                     kTwo = QS("At nine the ferry left. It was a cold evening, and it rained. Nobody had paid for the second lamp. The captain counted the ropes.");

static void together(const QString &tmp, bool encrypted)
{
    std::printf("== two devices, %s\n", encrypted ? "an encrypted project" : "a project without encryption");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("(this program and a PC are paired)"));
    const bool old = qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM_DESK");
    const Shared ferry = encrypted ? shared(desk, QS("Night Ferry")) : plain(desk, QS("Night Ferry"));
    check(is(desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}, {QS("text"), kOne}}), "ok"), QS("(the PC writes the text)"));
    const QString copy = joined(tablet, desk, ferry);
    if (encrypted) {
        check(waitFor([&] { return asks(desk, ferry.uuid, tablet.dev.id->deviceId(), 200) || isIn(desk, ferry.uuid, 10); }), QS("(the PC is asked)"));
        desk.run("letin", {{QS("uuid"), ferry.uuid}, {QS("device"), tablet.dev.id->deviceId()}, {QS("right"), QS("own")}});
    }
    const QString file = [&] {
        whole(tablet, ferry.uuid, 30000);
        const QString f = Project::resolveProjectFile(copy);
        return f.isEmpty() ? copy : f;
    }();
    check(waitFor([&] { return tablet.w->project() || tablet.w->openProject(file); }, 20000), QS("(the tablet has the project open)"));
    Project *p = tablet.w->project();
    if (!p)
        return;
    Inspector *ins = tablet.w->findChild<Inspector *>();
    check(!ins->extraTabVisible(QS("revision")), QS("no marks, no tab"));
    check(waitFor([&] { return p->docs()->plainText(ferry.doc) == kOne; }), QS("(the text is there)"));

    // ---- from the PC to the tablet
    QString there;
    if (!old) {
        const QJsonObject o = desk.run("mark", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}, {QS("text"), QS("The captain counted the ropes")}, {QS("note"), QS("Which captain?")}});
        there = text(o, "id");
        check(is(o, "ok"), QS("the PC marks a passage"), dump(o));
        check(waitFor([&] { return ins->extraTabVisible(QS("revision")) && p->revisionMarks()->count() == 1; }), QS("the tablet, which had no marks, gets its tab and the mark while the project is open"));
        check(p->revisionMarks()->mark(there) && p->revisionMarks()->mark(there)->note == QS("Which captain?") && wordsAt(p, p->revisionMarks()->mark(there)) == QS("The captain counted the ropes"), QS("... with its note, at its passage"));
    }
    // ---- from the tablet to the PC
    const QString here = markHere(p, ferry.doc, QS("Nobody had paid for the second lamp"), QS("Too late in the chapter."));
    check(!here.isEmpty(), QS("the tablet marks another one"));
    const QString name = QS("/tooldata/revision/") + here + QS(".json");
    check(waitFor([&] { return QFileInfo::exists(ferry.folder + name); }, 20000), QS("the mark reaches the PC's project"));
    if (encrypted)
        check(!readAll(ferry.folder + name).contains("Too late") && !readAll(copy + name).contains("Too late") && !readAll(copy + name).contains("second lamp"), QS("... encrypted there and here"));
    else
        check(waitFor([&] { return readAll(ferry.folder + name) == readAll(copy + name); }), QS("... the same file"));
    Marks *marks = p->revisionMarks();
    marks->setWriteDelay(200);

    // ---- the PC rewrites around it
    const int questions = questionsOf(ferry.folder) + questionsOf(copy);
    check(is(desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}, {QS("text"), kTwo}}), "ok"), QS("the PC rewrites the beginning of the document"));
    check(waitFor([&] { return p->docs()->plainText(ferry.doc) == kTwo; }, 20000), QS("(the new text is on the tablet)"));
    check(waitFor([&] { return wordsAt(p, marks->mark(here)) == QS("Nobody had paid for the second lamp"); }), QS("the tablet's mark has gone along"), wordsAt(p, marks->mark(here)));
    settle(600);
    check(questionsOf(ferry.folder) + questionsOf(copy) == questions, QS("... and no device asks which version of a mark is the right one"));
    if (!old) {
        check(is(desk.run("mark", {{QS("folder"), ferry.folder}, {QS("id"), here}, {QS("doc"), ferry.doc}, {QS("note"), QS("Later, in the third chapter.")}}), "ok"), QS("the PC changes the tablet's note"));
        check(waitFor([&] { return marks->mark(here) && marks->mark(here)->note == QS("Later, in the third chapter."); }), QS("... and the tablet has it"));
        // both stand in the list; the tablet ticks the PC's off
        auto *list = ins->findChild<RevisionList *>(QS("revisionList"));
        check(list && list->shown().size() == 2, QS("the list has both"));
        marks->setDone(there, true);
        check(waitFor([&] { return encrypted || readAll(ferry.folder + QS("/tooldata/revision/") + there + QS(".json")).contains("\"done\""); }), QS("an item ticked off here is ticked off there"));
        // what was made here is not in the folder before the PC has taken it: reading the folder meanwhile takes nothing back
        const QString quick = markHere(p, ferry.doc, QS("It was a cold evening"), {});
        marks->setDone(here, true);
        marks->readAgain();
        check(marks->mark(quick) && marks->mark(here)->done, QS("the folder is read at the same moment: the new mark and the tick stay"));
        marks->remove({quick});
        marks->setDone(here, false);
        marks->readAgain();
        check(!marks->mark(quick) && !marks->mark(here)->done, QS("... and what was removed stays away"));
        marks->undo();
        marks->undo();
        marks->readAgain();
        check(marks->mark(quick) && marks->mark(here)->done, QS("... a step back brings both"));
        check(waitFor([&] { return QFileInfo::exists(ferry.folder + QS("/tooldata/revision/") + quick + QS(".json")); }), QS("... and the PC has the mark in the end"));
        marks->redo();
        marks->redo();
        check(waitFor([&] { return !QFileInfo::exists(ferry.folder + QS("/tooldata/revision/") + quick + QS(".json")); }), QS("... and not after a step forward"));
        settle(600);
        check(marks->count() == 2 && !marks->mark(here)->done && list->shown().size() == (1), QS("... while the list here is as the writer left it"), QS("%1 %2").arg(marks->count()).arg(list->shown().size()));
        check(is(desk.run("unmark", {{QS("folder"), ferry.folder}, {QS("id"), there}}), "ok"), QS("the PC removes its mark"));
        check(waitFor([&] { return !marks->mark(there) && marks->count() == 1; }), QS("... and it is gone here"), QString::number(marks->count()));
    } else {
        check(text(desk.run("read", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}}), "text") == kTwo, QS("a PC of the older version opens the project, and its text is whole"));
        desk.run("close");
        check(is(desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc2}, {QS("text"), QS("The older version writes on.")}}), "ok"), QS("... and writes in it"));
        check(waitFor([&] { return p->docs()->plainText(ferry.doc2) == QS("The older version writes on."); }, 20000), QS("... which comes here"));
        check(QFileInfo::exists(ferry.folder + name), QS("... and it leaves the mark alone"));
    }
    // ---- without a connection
    desk.run("stop");
    waitFor([&] { return tablet.dev.svc->clientSession(ferry.uuid) && tablet.dev.svc->clientSession(ferry.uuid)->state() != ClientSession::State::Ready; });
    const QString awayFile = copy + QS("/tooldata/revision/%1.json");
    const QString away = markHere(p, ferry.doc, QS("It was a cold evening"), QS("Said twice already."));
    const QString gone = markHere(p, ferry.doc, QS("it rained"), QS("No rain in June."));
    marks->readAgain(); // (an event of another mark makes the window read the folder, in which the new ones are not yet)
    check(!away.isEmpty() && marks->mark(away) && marks->mark(gone) && marks->count() == 3, QS("marks can be made without a connection, and stay in the list before they are in the folder"), QString::number(marks->count()));
    marks->remove({gone});
    marks->setDone(away, true);
    marks->setDone(away, false);
    marks->readAgain();
    check(marks->count() == 2 && marks->mark(away) && !marks->mark(away)->done, QS("... one is removed again, one is ticked off and back"));
    check(waitFor([&] { return QFileInfo::exists(awayFile.arg(away)) && !QFileInfo::exists(awayFile.arg(gone)); }, 60000), QS("the tablet goes on by itself: the mark is in its copy, the removed one is not"));
    settle(500);
    check(marks->count() == 2 && marks->mark(away) && !marks->mark(away)->done, QS("... and the list is as it was"), QString::number(marks->count()));
    check(tablet.w->closeProject() && tablet.w->openProject(file), QS("(closed and opened without the PC)"));
    p = tablet.w->project();
    settle(300);
    check(p->revisionMarks()->count() == 2 && wordsAt(p, p->revisionMarks()->mark(away)) == QS("It was a cold evening"), QS("... both marks are there"), QString::number(p->revisionMarks()->count()));
    desk.run("start");
    const QJsonObject hello = desk.run("hello");
    tablet.dev.svc->setPeerAddress(desk.id, QS("127.0.0.1"), quint16(hello.value(QS("port")).toInt()));
    check(waitFor([&] { return QFileInfo::exists(ferry.folder + QS("/tooldata/revision/") + away + QS(".json")); }, 40000), QS("... and goes to the PC when it is there again"));

    // ---- closed and opened again
    check(tablet.w->closeProject(), QS("(closed)"));
    check(tablet.w->openProject(file), QS("(opened)"));
    p = tablet.w->project();
    settle(300);
    check(p && ins->extraTabVisible(QS("revision")) && p->revisionMarks()->count() == 2 && p->revisionMarks()->unreadable().isEmpty(), QS("opened again, both marks are there"));
    check(p && wordsAt(p, p->revisionMarks()->mark(away)) == QS("It was a cold evening"), QS("... at their passages"));
}

static void reader(const QString &tmp)
{
    std::printf("== a device that may only read\n");
    Here tablet(tmp, QS("Tablet"));
    Far desk(tmp, QS("Desk"));
    check(tablet.pair(desk), QS("(this program and a PC are paired)"));
    const Shared ferry = plain(desk, QS("Night Ferry"));
    desk.run("write", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}, {QS("text"), kOne}});
    const QString id = text(desk.run("mark", {{QS("folder"), ferry.folder}, {QS("doc"), ferry.doc}, {QS("text"), QS("The captain counted the ropes")}, {QS("note"), QS("Which captain?")}}), "id");
    const QString copy = joined(tablet, desk, ferry, QS("reader"));
    whole(tablet, ferry.uuid);
    const QString file = Project::resolveProjectFile(copy);
    check(tablet.w->openProject(file.isEmpty() ? copy : file), QS("(open)"));
    settle(300);
    Project *p = tablet.w->project();
    if (!p)
        return;
    Marks *marks = p->revisionMarks();
    check(marks->count() == 1 && marks->mark(id), QS("the marks of the others can be read"));
    check(!marks->whyNot().isEmpty(), QS("... and it is known why nothing can be changed"), marks->whyNot());
    const QMap<QString, QByteArray> was = [&] { QMap<QString, QByteArray> l; for (const QString &f : marksIn(copy)) l.insert(f, readAll(copy + QLatin1Char('/') + f)); return l; }();
    check(tablet.menu("revisionPass")->isEnabled(), QS("the pages can be read on such a device"));
    tablet.menu("revisionPass")->trigger();
    RevisionWindow *r = nullptr;
    waitFor([&] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *x = qobject_cast<RevisionWindow *>(w))
                r = x;
        return r && r->pages()->book() && !r->isMaking();
    });
    if (!r)
        return;
    const QString words = QS("Nobody had paid for the second lamp");
    const int at = int(r->pages()->book()->text().indexOf(words));
    emit r->pages()->marked(at, at + int(words.size()), RevisionPages::Source::Pen);
    settle(100);
    auto *message = r->findChild<QLabel *>(QS("revisionMessage"));
    check(marks->count() == 1 && message && message->isVisible() && message->text().contains(marks->whyNot()), QS("a passage marked there is not taken, and the window says why"), message ? message->text() : QString());
    shot(r, QS("reader"));
    r->showMark(id);
    settle(100);
    check(!in<QWidget>(r->bubble(), "bubbleDelete")->isEnabled() && !in<QWidget>(r->bubble(), "bubbleDone")->isEnabled(), QS("the mark opens, and nothing of it can be changed"));
    emit r->pages()->erased({id});
    settle(100);
    check(marks->count() == 1, QS("... the eraser takes nothing away"));
    r->close();
    settle(100);
    QMap<QString, QByteArray> now;
    for (const QString &f : marksIn(copy))
        now.insert(f, readAll(copy + QLatin1Char('/') + f));
    check(now == was, QS("nothing was written"));
}

// Every way in which a project becomes another folder takes the marks along: Save As, a copy, a backup that is restored, encryption, the change to a .scriv
// project and back. The mark is made before, and the text before it changes without a save.
static void copies(const QString &tmp, bool encrypted)
{
    std::printf("== copies of %s\n", encrypted ? "an encrypted project" : "a project without encryption");
    const Made made = makeProject(tmp + QS("/mine"), QS("Night Ferry"));
    QString err;
    QString id, title;
    const QString words = QS("Nobody had paid for the second lamp");
    {
        auto p = Project::open(Project::resolveProjectFile(made.folder), &err);
        p->docs()->text(made.ch1)->setPlainText(kOne);
        check(p->save(&err), QS("(the text)"), err);
        id = markHere(p.get(), made.ch1, words, QS("Too late in the chapter."));
        Mark t;
        t.document = made.ch2;
        t.title = true;
        t.kind = Kind::Idea;
        title = p->revisionMarks()->add({t}).value(0);
        check(p->save(&err), QS("(two marks)"), err);
    }
    if (encrypted) {
        const pk::Created keys = pk::create(QS("K7T2M"), QS("Night Ferry"));
        err = keys.error;
        check(keys.ok && pk::writeFiles(made.folder, keys.files, &err) && crypto::encryptFolder(made.folder, keys.recipients, {}, &err, keys.set), QS("a project that has marks is encrypted"), err);
    }
    auto p = Project::open(Project::resolveProjectFile(made.folder), &err);
    check(p && p->isEncrypted() == encrypted, QS("(open)"), err);
    if (!p)
        return;
    const auto looks = [&](Project *x, const QString &what, bool sealed) {
        check(x != nullptr, what, err);
        if (!x)
            return;
        const Marks *m = x->revisionMarks();
        const Mark *a = m->mark(id), *b = m->mark(title);
        check(m->count() == 2 && m->unreadable().isEmpty() && a && b && a->note == QS("Too late in the chapter.") && b->title && b->kind == Kind::Idea, QS("... with both marks"), QS("%1 %2").arg(m->count()).arg(marksIn(x->folderPath()).join(QLatin1Char(' '))));
        check(wordsAt(x, a) == words, QS("... at their passage"), wordsAt(x, a));
        int plainOnes = 0;
        const QStringList files = marksIn(x->folderPath());
        for (const QString &f : files) {
            QFile r(x->folderPath() + QLatin1Char('/') + f);
            plainOnes += r.open(QIODevice::ReadOnly) && r.readAll().contains("quillbinder-revision");
        }
        check(files.size() == 2 && plainOnes == (sealed ? 0 : 2), sealed ? QS("... encrypted") : QS("... as plain files"), QS("%1 of %2").arg(plainOnes).arg(files.size()));
    };
    looks(p.get(), QS("the project itself"), encrypted);

    // typed before the mark, not saved, then Save As
    QTextCursor(p->docs()->text(made.ch1)).insertText(QS("It was the last evening of October. "));
    const auto into = [&p](const QString &folder, const QString &index, QString *e) {
        vault::Scope scope(folder);
        return p->writeUnsavedInto(folder, index, e);
    };
    QDir().mkpath(tmp + QS("/other"));
    auto as = scrivener::saveAsQuillbinder(p.get(), tmp + QS("/other"), QS("Night Ferry Two"), &err, into);
    looks(as.get(), QS("File > Save As, with a text that is not saved"), encrypted);
    check(as && as->docs()->plainText(made.ch1).startsWith(QS("It was the last evening")), QS("... with the text as it was on the screen"));
    as.reset();
    auto copy = scrivener::copyAsQuillbinder(p.get(), tmp + QS("/other"), QS("Night Ferry Three"), &err);
    looks(copy.get(), QS("a copy of the project"), encrypted);
    copy.reset();

    // a backup, and back
    QString zip, file;
    QDir().mkpath(tmp + QS("/backups"));
    QDir().mkpath(tmp + QS("/restored"));
    check(backup::backupProject(p.get(), tmp + QS("/backups"), 5, &zip, &err), QS("a backup"), err);
    if (encrypted)
        check(!readAll(zip).contains("quillbinder-revision") && !readAll(zip).contains(id.toUtf8()), QS("... which does not show that there are marks"));
    p->revisionMarks()->remove({id});
    const QString back = backup::restore(zip, tmp + QS("/restored"), &file, &err);
    auto restored = back.isEmpty() ? nullptr : Project::open(file, &err);
    looks(restored.get(), QS("the backup is restored: the mark removed since is there again"), encrypted);
    restored.reset();
    p->revisionMarks()->undo();

    if (!encrypted) {
        // the format with the .scriv folder: the marks are in Quillbinder's own working copy, and come back from there
        const QString scriv = tmp + QS("/other/Night Ferry.scriv");
        auto wc = scrivener::convertToScrivener(p.get(), scriv, &err);
        looks(wc.get(), QS("saved as a .scriv project"), false);
        check(marksIn(scriv).isEmpty() && filesOf(scriv).filter(QS("revision")).isEmpty(), QS("... whose folder has nothing of the marks: other programs find what they know"));
        wc.reset();
        scrivener::OpenResult again = scrivener::open(scriv, &err);
        looks(again.project.get(), QS("the .scriv project is opened again"), false);
    }
}

int syncDevice() { return keyDeviceMain(); }
int syncChecks(const QString &out, const QString &only)
{
    outDir = out;
    if (!crypto::available() || !net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("(this build has no encryption or no Botan TLS: nothing to check)\n");
        return 0;
    }
    const auto part = [&](const QString &name, auto run) {
        if (!only.isEmpty() && !name.contains(only))
            return;
        QTemporaryDir tmp;
        run(tmp.path());
    };
    part(QS("copies"), [](const QString &t) { copies(t + QS("/a"), false); copies(t + QS("/b"), true); });
    part(QS("sync-plain"), [](const QString &t) { together(t, false); });
    part(QS("sync-sealed"), [](const QString &t) { together(t, true); });
    if (!qEnvironmentVariableIsSet("QB_TEST_DEVICE_PROGRAM_DESK"))
        part(QS("sync-reader"), [](const QString &t) { reader(t); });
    return failures;
}
