// The files of the series beside what else looks into a project's folder: sync programs, old copies of a file, templates, Check and Clean Up
#include "core/ProjectCheck.h"
#include "core/ProjectTemplates.h"
#include "import/ScrivenerFormat.h"

static QByteArray bytesOf(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void writeBytes(const QString &file, const QByteArray &data)
{
    QFile f(file);
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size(), QS("(a file is put there)"), file);
}

static void files(const QString &W)
{
    const QString mara = QS("Mara Venn");
    std::printf("== a sync program's copies\n");
    {
        Pair s;
        const QString id = s.a.find(mara), sheet = s.a.folder() + QS("/tooldata/series/") + s.a.w()->sheetOf(id) + QS(".json"), object = s.a.folder() + QS("/objects/characters/") + id + QS(".json");
        s.a.save();
        const QByteArray sheet0 = bytesOf(sheet), object0 = bytesOf(object);
        check(!sheet0.isEmpty() && !object0.isEmpty(), QS("(both files are there)"));
        // another computer wrote "eyes"; its sheet comes as a copy with another name, and this computer's own files stand
        s.a.set(mara, QS("eyes"), QS("green"));
        s.a.save();
        const QByteArray sheet1 = bytesOf(sheet);
        const QString index = s.a.index, folder = s.a.folder();
        s.a.close();
        writeBytes(sheet, sheet0);
        writeBytes(object, object0);
        const QString copy = sheet.chopped(5) + QS("-LAPTOP-safeBackup-0001.json");
        writeBytes(copy, sheet1);
        writeBytes(folder + QS("/tooldata/series/notes (1).json"), "{ no series");
        s.a.open(index);
        check(s.a.w()->active() && s.a.text(mara, QS("eyes")) == QS("green"), QS("A sheet that a sync program put aside under another name is read, too: nothing of it is lost"), s.a.text(mara, QS("eyes")));
        check(s.a.w()->problem().isEmpty(), QS("... and a file that is none of the series' does no harm"), s.a.w()->problem());
        s.a.save();
        s.a.close();
        s.a.open(index);
        s.b.compare();
        check(s.a.text(mara, QS("eyes")) == QS("green") && s.b.text(mara, QS("eyes")) == QS("green"), QS("... it stays so, and the other book gets it"));
        // the object's file alone is put back to an older state
        s.a.set(mara, QS("hair"), QS("white"));
        s.a.save();
        s.a.close();
        writeBytes(object, object0);
        s.a.open(index);
        QStringList values;
        for (const series::Shown &v : s.a.w()->valuesOf(s.a.find(mara), QS("f:hair")))
            values << v.text;
        check(values.contains(QS("white")) && values.contains(QS("black")), QS("An object's file that is put back to an older state: the newer value can be brought back"), values.join(QS(", ")));
    }

    std::printf("== a template made from a book\n");
    {
        Pair s;
        templates::setSharedTemplatesDir(W + QS("/templates"));
        QString err;
        check(templates::saveAsTemplate(s.a.p.get(), QS("Bell Diver"), QS("Fiction"), QString(), &err), QS("(a template is made)"), err);
        bool made = false;
        for (const templates::Info &i : templates::all())
            if (i.name == QS("Bell Diver")) {
                QDir().mkpath(W + QS("/new"));
                const std::unique_ptr<Project> n = templates::createProject(i, W + QS("/new"), QS("Another Story"), &err);
                made = bool(n);
                if (n)
                    check(n->objects()->world()->state() == WS::None && !QFileInfo::exists(n->folderPath() + QS("/tooldata/series")) && n->objects()->objects().size() == 2,
                          QS("A project made from it has the sheets, and belongs to no series"), QString::number(n->objects()->objects().size()));
            }
        check(made, QS("(a project is made from it)"), err);
    }

    std::printf("== Check and Clean Up\n");
    {
        Pair s;
        const QString pic = s.a.st()->importPicture(s.a.find(mara), QS("picture"), picture(W, QS("mara"), QColor(0x5b, 0x4b, 0x8a)));
        s.a.set(mara, QS("picture"), pic);
        s.exchange();
        check(!s.b.text(mara, QS("picture")).isEmpty() && QFileInfo::exists(s.b.st()->picturePath(s.b.text(mara, QS("picture")))), QS("The picture of a sheet comes into the other book"));
        // the other book shows another picture; the one of the series is still wanted
        s.b.w()->makeOwn(s.b.find(mara), QS("f:picture"));
        const QString own = s.b.st()->importPicture(s.b.find(mara), QS("picture"), picture(W, QS("mara-old"), QColor(0x22, 0x66, 0x44)));
        s.b.set(mara, QS("picture"), own);
        s.b.save();
        projectcheck::Options o = projectcheck::optionsFor(s.b.p.get(), W + QS("/backups"));
        const projectcheck::Result r = projectcheck::look(o);
        QStringList said;
        for (const projectcheck::Problem &p : r.problems)
            said << p.file + QS(": ") + p.reason;
        check(r.ok && r.problems.isEmpty() && r.findings.isEmpty(), QS("It finds nothing wrong with a book of a series"), r.error + said.join(QS(" | ")));
        check(r.freeInProject() == 0, QS("... and offers none of its files for deletion"), QString::number(r.freeInProject()));
        s.b.w()->useShared(s.b.find(mara), QS("f:picture"));
        s.b.save();
        check(QFileInfo::exists(s.b.st()->picturePath(s.b.text(mara, QS("picture")))), QS("The picture of the series can be shown again"));
    }
}

// File > Save As in both formats, and a book that is kept in Scrivener's format
static void saveAs(const QString &W)
{
    const QString mara = QS("Mara Venn");
    std::printf("== Save As\n");
    Pair s;
    QString err;
    QDir().mkpath(W + QS("/as"));
    s.a.set(mara, QS("age"), QS("thirty-two")); // (not saved yet)
    {
        const std::unique_ptr<Project> n = scrivener::saveAsQuillbinder(s.a.p.get(), W + QS("/as"), QS("The Drowned Bell, second try"), &err, [&](const QString &folder, const QString &index, QString *e) {
            return s.a.p->writeUnsavedInto(folder, index, e);
        });
        check(n && n->objects()->world()->active(), QS("(saved as a new project)"), err);
        if (!n)
            return;
        series::Exchange x(n.get());
        x.begin(0);
        QTest::qWait(20);
        until([&] { return !x.busy(); });
        QString age;
        for (const Object *o : n->objects()->objects())
            if (o->name == mara)
                age = o->text(QS("age"));
        check(age == QS("thirty-two") && n->objects()->world()->state() == WS::Paused && !x.copyAt().isEmpty(), QS("The new project has what was not saved yet, and is a copy: nothing is exchanged before the writer says what it is"), age);
        x.decideCopy(series::Exchange::Copy::Further);
        check(n->objects()->world()->active() && n->objects()->world()->book() != s.a.w()->book(), QS("... it can be a further book of the series"));
        n->save(&err);
    }
    s.a.save();
    std::unique_ptr<Project> c = scrivener::convertToScrivener(s.b.p.get(), W + QS("/as/Ash and Lantern.scriv"), &err, false, [&](const QString &folder, QString *e) { return s.b.p->writeUnsavedInto(folder, QString(), e); }, QS("Ash and Lantern"));
    check(c && c->objects()->world()->active(), QS("(the second book is saved in Scrivener's format)"), err);
    if (!c)
        return;
    const QString ib = s.b.index;
    s.b.close();
    {
        series::Exchange x(c.get());
        x.begin(0);
        QTest::qWait(20);
        if (c->objects()->world()->state() == WS::Paused)
            x.decideCopy(series::Exchange::Copy::ThisOne);
        x.compareNow();
        until([&] { return !x.busy(); });
        for (const Object *o : c->objects()->objects())
            if (o->name == mara) {
                check(o->text(QS("age")) == QS("thirty-two"), QS("A book in Scrivener's format takes over what another book changed"), o->text(QS("age")));
                Object n = *o;
                n.values.insert(QS("eyes"), QS("gray"));
                c->objects()->update(n);
                break;
            }
        check(c->save(&err), QS("(saved)"), err);
        s.a.compare();
        check(s.a.text(mara, QS("eyes")) == QS("gray"), QS("... and the other way round"), s.a.text(mara, QS("eyes")));
    }
}

// a long series: how long the program is busy with it (the limits are wide, for a slow or busy computer; the times are printed)
static void speed(const QString &W)
{
    std::printf("== a long series: four books, 400 sheets\n");
    QElapsedTimer t;
    Book a(make(W + QS("/book0"), QS("Book 1")));
    for (int i = 0; i < 400; ++i) {
        Object o;
        const QString id = a.st()->create(i % 2 ? kChars : kLocs, QString(), QS("Sheet %1").arg(i));
        o = *a.st()->object(id);
        o.values.insert(QS("description"), QS("Gray roofs, black water, and a bell that rings under it. ").repeated(20));
        o.values.insert(QS("background"), QS("Grew up on the salt barges and learned to dive before anybody taught it. ").repeated(20));
        a.st()->update(o);
    }
    a.w()->start(QS("The Salt Roads"), QS("Book 1"), 1, idsOf(a));
    a.save();
    a.x->begin(0);
    const QString ia = a.index;
    std::vector<QString> others;
    for (int b = 1; b < 4; ++b) {
        Book k(make(W + QS("/book%1").arg(b), QS("Book %1").arg(b + 1)));
        const series::Peer peer = series::readBook(a.folder());
        t.start();
        k.w()->join(peer, QS("Book %1").arg(b + 1), b + 1, {}, {}, k.w()->planJoin(peer).fresh);
        k.save();
        if (b == 1)
            std::printf("   joining with 400 sheets, and saving: %lld ms\n", static_cast<long long>(t.elapsed()));
        k.x->begin(0);
        k.settle();
        others.push_back(k.index);
    }
    a.close();
    t.start();
    QString err;
    auto p = Project::open(ia, &err);
    const qint64 open = t.restart();
    auto x = std::make_unique<series::Exchange>(p.get());
    x->compareNow();
    const qint64 window = t.elapsed(); // (the window's own part; the rest is in a thread)
    until([&] { return !x->busy(); });
    const qint64 first = t.restart();
    x->compareNow();
    until([&] { return !x->busy(); });
    const qint64 again = t.elapsed();
    // one letter in one sheet
    const Object *o = p->objects()->objects().first();
    Object n = *o;
    n.values.insert(QS("description"), QS("x"));
    t.restart();
    p->objects()->update(n);
    p->save(&err);
    const qint64 save = t.elapsed();
    std::printf("   opening the book: %lld ms; the first look at three other books: %lld ms, of it %lld in the window; once more, nothing new: %lld ms; a change and its save: %lld ms\n",
                static_cast<long long>(open), static_cast<long long>(first), static_cast<long long>(window), static_cast<long long>(again), static_cast<long long>(save));
    check(open < 5000 && first < 8000 && again < 2000 && save < 2000, QS("Four books with 400 sheets do not hold the writer up"));
    x.reset();
}
