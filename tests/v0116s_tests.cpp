// 0.116.0: the world of a series (core/Series.h): characters, places and things that several books share.
//
//   xvfb-run -a ./qb_v0116s_tests /tmp/shots       (QB_V0116S_PART=rules|books|states|two|faults|copies|together|locked|window|files|saveas|speed|clicks|tablet: one part)
// Exit code = number of failed checks.
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/Series.h"
#include "core/SeriesPlaces.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "ui/AppSettings.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/ObjectsUi.h"
#include "ui/SeriesUi.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QTranslator>
#include <QTreeWidget>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using objects::Object;
using series::FieldState;
using series::World;
using WS = series::World::State;

static int failures = 0;
static QString outDir;
#define QS QStringLiteral

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}

static bool until(const std::function<bool()> &f, int ms = 20000)
{
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < ms)
        QTest::qWait(10);
    return f();
}

static void shot(QWidget *w, const QString &name)
{
    const qreal k = 2;
    QPixmap pm(w->size() * k);
    pm.setDevicePixelRatio(k);
    w->render(&pm);
    pm.save(outDir + QS("/v0116s-") + name + QS(".png"));
}

static const QString kChars = QS("characters"), kLocs = QS("locations"), kPois = QS("pois");

// every file of a folder with its content, to see that nothing (or only the expected) changed
static QMap<QString, QByteArray> filesOf(const QString &folder, const QString &under = QString())
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder + (under.isEmpty() ? QString() : QLatin1Char('/') + under), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next(), rel = QDir(folder).relativeFilePath(p);
        QFile f(p);
        if (!rel.startsWith(QLatin1String("settings/lock")) && f.open(QIODevice::ReadOnly))
            m.insert(rel, f.readAll());
    }
    return m;
}

static QStringList differences(const QMap<QString, QByteArray> &a, const QMap<QString, QByteArray> &b)
{
    QStringList l;
    for (auto it = a.cbegin(); it != a.cend(); ++it)
        if (!b.contains(it.key()))
            l << QS("gone: ") + it.key();
        else if (b.value(it.key()) != it.value())
            l << QS("changed: ") + it.key();
    for (auto it = b.cbegin(); it != b.cend(); ++it)
        if (!a.contains(it.key()))
            l << QS("new: ") + it.key();
    return l;
}

// A project as the program has it open, without a window
struct Book {
    std::unique_ptr<Project> p;
    std::unique_ptr<series::Exchange> x;
    series::News last;
    QString index;
    Book() = default;
    explicit Book(const QString &indexPath) { open(indexPath); }
    ~Book() { close(); }
    void open(const QString &indexPath, bool compare = true)
    {
        close();
        index = indexPath;
        QString err;
        p = Project::open(indexPath, &err);
        if (!p) {
            check(false, QS("(the project %1 opens)").arg(indexPath), err);
            return;
        }
        last = {};
        x = std::make_unique<series::Exchange>(p.get());
        QObject::connect(x.get(), &series::Exchange::news, x.get(), [this](const series::News &n) { last.add(n); });
        if (compare) {
            x->begin(0);
            settle();
        }
    }
    void settle()
    {
        QTest::qWait(5);
        until([&] { return !x->busy(); });
        QTest::qWait(1);
        until([&] { return !x->busy(); });
    }
    void compare()
    {
        last = {};
        x->compareNow();
        settle();
    }
    bool save()
    {
        QString err;
        const bool ok = p->save(&err);
        if (!ok)
            check(false, QS("(saved)"), err);
        return ok;
    }
    void close()
    {
        if (!p)
            return;
        x.reset();
        save();
        p.reset();
    }
    objects::Store *st() const { return p->objects(); }
    World *w() const { return p->objects()->world(); }
    QString folder() const { return QFileInfo(index).absolutePath(); }
    QString find(const QString &name) const
    {
        for (const Object *o : st()->objects())
            if (o->name == name)
                return o->id;
        return QString();
    }
    QString text(const QString &name, const QString &field) const
    {
        const Object *o = st()->object(find(name));
        return o ? o->text(field) : QS("<no %1>").arg(name);
    }
    void set(const QString &name, const QString &field, const QVariant &v)
    {
        if (const Object *o = st()->object(find(name))) {
            Object n = *o;
            n.values.insert(field, v);
            st()->update(n);
        } else {
            check(false, QS("(%1 is there)").arg(name));
        }
    }
    void rename(const QString &name, const QString &to)
    {
        if (const Object *o = st()->object(find(name))) {
            Object n = *o;
            n.name = to;
            st()->update(n);
        }
    }
    QStringList names() const
    {
        QStringList l;
        for (const Object *o : st()->objects())
            l << o->name;
        return l;
    }
};

static QString make(const QString &under, const QString &title)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p) {
        check(false, QS("(a project is made)"), err);
        return QString();
    }
    BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter One"));
    QTextCursor(p->docs()->text(t->id)).insertText(QS("The tide took the road before noon."));
    p->save(&err);
    return p->indexPath();
}

static QString picture(const QString &dir, const QString &name, const QColor &c)
{
    QImage img(160, 200, QImage::Format_RGB32);
    img.fill(c);
    QPainter q(&img);
    q.setBrush(c.lighter(140));
    q.setPen(Qt::NoPen);
    q.drawEllipse(QPoint(80, 80), 42, 52);
    q.drawEllipse(QPoint(80, 210), 74, 70);
    q.end();
    const QString f = dir + QLatin1Char('/') + name + QS(".png");
    img.save(f);
    return f;
}

// two books of one series: Mara and the harbor are shared
struct Pair {
    QTemporaryDir dir;
    Book a, b;
    explicit Pair(bool joined = true)
    {
        a.open(make(dir.filePath(QS("one")), QS("The Drowned Bell")));
        const QString harbor = a.st()->create(kLocs, QString(), QS("Ash Harbor")), mara = a.st()->create(kChars, QString(), QS("Mara Venn"));
        a.set(QS("Mara Venn"), QS("hair"), QS("black"));
        a.set(QS("Mara Venn"), QS("background"), QS("Grew up on the salt barges."));
        a.set(QS("Mara Venn"), QS("livesIn"), QStringList{harbor});
        a.w()->start(QS("The Salt Roads"), QS("The Drowned Bell"), 1, {harbor, mara});
        a.save();
        a.x->begin(0);
        b.open(make(dir.filePath(QS("two")), QS("Ash and Lantern")));
        if (joined)
            join();
    }
    void join()
    {
        const series::Peer peer = series::readBook(a.folder());
        const series::JoinPlan plan = b.w()->planJoin(peer);
        QHash<QString, QString> same;
        for (const series::Same &s : plan.same)
            same.insert(s.sheet, s.object);
        b.w()->join(peer, QS("Ash and Lantern"), 2, same, plan.own, plan.fresh);
        b.save();
        b.x->begin(0);
        b.settle();
        a.compare();
    }
    // both look at each other until nothing is new
    void exchange()
    {
        for (int i = 0; i < 3; ++i) {
            a.save();
            b.compare();
            b.save();
            a.compare();
        }
    }
};

// ---------------------------------------------------------------- the rules of merging

static series::Version version(const QString &line, int n, const QJsonValue &v, const series::Seen &knew = {})
{
    series::Version x;
    x.head = {line, n};
    x.seen = knew;
    x.seen.insert(line, n);
    x.value = v;
    x.book = QS("b");
    return x;
}

static QString valuesIn(const series::Entry &e)
{
    QStringList l;
    for (const series::Version &v : e.versions)
        l << v.value.toString();
    l << QS("|");
    for (const series::Earlier &v : e.earlier)
        l << v.value.toString();
    return l.join(QLatin1Char(' '));
}

static void rules(const QString &)
{
    std::printf("== two versions of a value\n");
    const QString A = QS("000000000000000a"), B = QS("000000000000000b"), C = QS("000000000000000c");
    series::Entry one, two;
    one.versions << version(A, 1, QS("black"));
    two.versions << version(B, 1, QS("red"), {{A, 1}});
    series::Entry e = one;
    check(series::merge(&e, two) && valuesIn(e).startsWith(QLatin1String("red |")) && e.versions.size() == 1, QS("A value that knows the other one takes its place"), valuesIn(e));
    series::Entry f = two;
    series::merge(&f, one);
    check(f.versions.size() == 1 && valuesIn(f) == valuesIn(e), QS("... in either order"), valuesIn(f) + QS(" / ") + valuesIn(e));
    check(!series::merge(&e, one) && !series::merge(&e, two), QS("... and once it is done, the same again changes nothing"));
    check(valuesIn(e).contains(QLatin1String("black")), QS("The value before stays among the earlier ones"), valuesIn(e));

    series::Entry x, y;
    x.versions << version(A, 1, QS("black"));
    y.versions << version(B, 1, QS("gray"));
    series::Entry xy = x, yx = y;
    series::merge(&xy, y);
    series::merge(&yx, x);
    check(xy.versions.size() == 2 && valuesIn(xy) == valuesIn(yx), QS("Two values that do not know of each other both stay, in the same order everywhere"), valuesIn(xy) + QS(" / ") + valuesIn(yx));
    series::Entry chosen;
    chosen.versions << version(C, 1, QS("gray"), {{A, 1}, {B, 1}});
    series::merge(&xy, chosen);
    check(xy.versions.size() == 1 && valuesIn(xy).startsWith(QLatin1String("gray |")) && valuesIn(xy).contains(QLatin1String("black")), QS("The writer's choice ends it, and the other value stays among the earlier ones"), valuesIn(xy));
    // the same words written in both are no question
    series::Entry s1, s2;
    s1.versions << version(A, 5, QS("tall"));
    s2.versions << version(B, 5, QS("tall"));
    series::merge(&s1, s2);
    check(s1.versions.size() == 1, QS("The same value written in both is one value"), valuesIn(s1));

    std::printf("== a thousand random histories\n");
    // three books that write and read in any order: no word is ever lost (it stands, or is an earlier value), and when each has read the
    // others, all three show the same
    quint32 seed = 20270101;
    const auto rnd = [&](int n) {
        seed = seed * 1664525u + 1013904223u;
        return int((seed >> 8) % quint32(n));
    };
    int same = 0, lost = 0, runs = 1000;
    for (int r = 0; r < runs; ++r) {
        QList<series::Entry> b(3);
        QStringList all;
        for (int step = 0; step < 12; ++step) {
            const int i = rnd(3);
            if (rnd(2) && all.size() < 6) { // writes: knows what it has
                series::Seen seen;
                for (const series::Version &v : std::as_const(b[i].versions))
                    for (auto it = v.seen.cbegin(); it != v.seen.cend(); ++it)
                        seen.insert(it.key(), qMax(seen.value(it.key()), it.value()));
                const QString word = QS("w%1").arg(all.size());
                all << word;
                series::Entry mine;
                mine.versions << version(QS("%1").arg(r * 100 + step, 16, 16, QLatin1Char('0')), 1, word, seen); // (a run of its own)
                series::merge(&b[i], mine);
            } else {
                series::merge(&b[i], b[rnd(3)]);
            }
        }
        for (int round = 0; round < 3; ++round)
            for (int i = 0; i < 3; ++i)
                for (int k = 0; k < 3; ++k)
                    series::merge(&b[i], b[k]);
        same += valuesIn(b[0]).section(QLatin1Char('|'), 0, 0) == valuesIn(b[1]).section(QLatin1Char('|'), 0, 0)
                && valuesIn(b[1]).section(QLatin1Char('|'), 0, 0) == valuesIn(b[2]).section(QLatin1Char('|'), 0, 0);
        for (const QString &word : std::as_const(all))
            lost += !valuesIn(b[0]).split(QLatin1Char(' ')).contains(word);
    }
    check(same == runs, QS("All three show the same in the end"), QS("%1 of %2").arg(same).arg(runs));
    check(lost == 0, QS("No word that was ever written is lost"), QS("%1 lost").arg(lost));

    std::printf("== the file\n");
    series::Part p;
    p.id = QS("sheet1");
    p.category = kChars;
    p.entries.insert(QS("f:hair"), xy);
    p.local.insert(QS("object"), QS("o1"));
    series::Part back;
    check(series::Part::fromFile(p.toFile(), &back) && back.id == p.id && back.category == p.category && back.toFile() == p.toFile() && back.local == p.local, QS("A sheet is read back as it was written"));
    bool newer = false;
    QJsonObject later = QJsonDocument::fromJson(p.toFile()).object();
    later.insert(QS("format"), 99);
    check(!series::Part::fromFile(QJsonDocument(later).toJson(), &back, &newer) && newer, QS("A file of a newer program is not read, and told apart"));
    check(!series::Part::fromFile(p.toFile().left(40), &back, &newer) && !newer, QS("Half a file is damaged"));
    series::Part q = p;
    q.entries[QS("f:hair")] = y;
    q.entries.insert(QS("f:eyes"), x);
    const QByteArray joined = series::mergeFiles(p.toFile(), q.toFile());
    series::Part j;
    check(series::Part::fromFile(joined, &j) && j.entries.contains(QS("f:eyes")) && valuesIn(j.entries.value(QS("f:hair"))) == valuesIn(xy), QS("Two devices' versions of one file become one that has everything"));
    check(series::mergeFiles(p.toFile(), "{").isEmpty(), QS("... and not when one of them is damaged"));
}

// ---------------------------------------------------------------- two books

static void books(const QString &W)
{
    std::printf("== a project without a series stays as it is\n");
    {
        const QString idx = make(W + QS("/plain"), QS("On Its Own"));
        const QString folder = QFileInfo(idx).absolutePath();
        {
            Book b(idx);
            b.st()->create(kChars, QString(), QS("Nobody"));
        }
        const auto before = filesOf(folder, QS("objects"));
        {
            Book b(idx);
            check(b.w()->state() == WS::None && !b.st()->isDirty(), QS("No series, and nothing to save after opening"));
        }
        const auto after = filesOf(folder, QS("objects"));
        check(before == after && !QFileInfo::exists(folder + QS("/tooldata/series")) && series::places::all().isEmpty(), QS("No file of it, and its objects are the same byte for byte"), differences(before, after).join(QS(", ")));
        // the objects' files have no key that they did not have in 0.115
        const QJsonObject o = QJsonDocument::fromJson(after.first()).object();
        check(!after.isEmpty() && !QString::fromUtf8(after.last()).contains(QLatin1String("series")), QS("... and nothing of a series in them"), QString::fromUtf8(QJsonDocument(o).toJson()));
    }
    std::printf("== a series of two books\n");
    Pair s;
    Book &a = s.a, &b = s.b;
    check(b.names() == QStringList({QS("Ash Harbor"), QS("Mara Venn")}) && b.text(QS("Mara Venn"), QS("hair")) == QS("black"), QS("The second book has the sheets of the first"), b.names().join(QS(", ")));
    check(b.st()->object(b.find(QS("Mara Venn")))->ids(QS("livesIn")) == QStringList{b.find(QS("Ash Harbor"))}, QS("The link between them leads to its own harbor"));
    check(a.w()->books().size() == 2 && a.w()->books()[1].title == QS("Ash and Lantern") && b.w()->books()[0].title == QS("The Drowned Bell"), QS("Both know both books"));
    check(a.w()->stateOf(a.find(QS("Mara Venn")), QS("f:hair")) == FieldState::Shared && a.w()->withTwoVersions().isEmpty() && b.w()->withTwoVersions().isEmpty(), QS("No question is open"));
    const int sheets = int(QDir(a.folder() + QS("/tooldata/series")).entryList({QS("*.json")}, QDir::Files).size());
    check(sheets == 3, QS("(the files of the series: series.json and two sheets)"), QString::number(sheets));
    for (const QString &f : QDir(a.folder() + QS("/tooldata/series")).entryList({QS("*.json")}, QDir::Files))
        check(QFileInfo(f).completeBaseName().size() <= 40, QS("(its name is one that Live Sync takes)"), f);

    std::printf("== changed once, changed in both\n");
    a.set(QS("Mara Venn"), QS("eyes"), QS("green"));
    a.save();
    b.compare();
    check(b.text(QS("Mara Venn"), QS("eyes")) == QS("green") && b.last.changed == QStringList{QS("Mara Venn")}, QS("The first book's change is in the second"), b.last.changed.join(QS(", ")));
    b.set(QS("Mara Venn"), QS("hair"), QS("gray"));
    b.rename(QS("Ash Harbor"), QS("Old Harbor"));
    b.save();
    a.compare();
    check(a.text(QS("Mara Venn"), QS("hair")) == QS("gray") && !a.find(QS("Old Harbor")).isEmpty() && a.find(QS("Ash Harbor")).isEmpty(), QS("... and the second one's in the first, the new name, too"));
    check(a.w()->withTwoVersions().isEmpty(), QS("No question for changes one after the other"));
    const QList<series::Shown> was = a.w()->valuesOf(a.find(QS("Mara Venn")), QS("f:hair"));
    check(was.size() == 2 && was[0].text == QS("gray") && was[1].text == QS("black") && was[1].kind == series::Shown::Before && was[0].book == QS("Ash and Lantern"), QS("The value before is kept, and the book of the new one named"));
    // different fields of the same sheet at the same time
    a.set(QS("Mara Venn"), QS("age"), QS("31"));
    b.set(QS("Mara Venn"), QS("build"), QS("slight"));
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("build")) == QS("slight") && b.text(QS("Mara Venn"), QS("age")) == QS("31") && a.w()->withTwoVersions().isEmpty(), QS("Different fields changed in both at the same time: both are in both, without a question"));
    // nothing new: nothing is written
    const auto before = filesOf(a.folder(), QS("tooldata/series"));
    a.compare();
    check(!a.st()->isDirty() && before == filesOf(a.folder(), QS("tooldata/series")) && a.last.isEmpty(), QS("Nothing new: nothing is written"));

    std::printf("== new sheets, links, pictures, deleting\n");
    const QString tobin = a.st()->create(kChars, QString(), QS("Tobin Ashe"));
    Object mo = *a.st()->object(a.find(QS("Mara Venn")));
    mo.values.insert(QS("relations"), QStringList{tobin});
    mo.values.insert(QS("background"), QS("Grew up on the salt barges with [Tobin](%1).").arg(objects::linkTo(tobin)));
    a.st()->update(mo);
    const QString pic = a.st()->importPicture(tobin, QS("picture"), picture(W, QS("tobin"), QColor(0x3a, 0x6e, 0x8c)));
    a.set(QS("Tobin Ashe"), QS("picture"), pic);
    a.save();
    b.compare();
    const QString tb = b.find(QS("Tobin Ashe"));
    check(!tb.isEmpty() && b.last.added == QStringList{QS("Tobin Ashe")}, QS("A new character of the first book comes into the second"), b.names().join(QS(", ")));
    check(b.st()->object(b.find(QS("Mara Venn")))->ids(QS("relations")) == QStringList{tb} && b.text(QS("Mara Venn"), QS("background")).contains(objects::linkTo(tb)), QS("... with the links to it, in the list and in the text"), b.text(QS("Mara Venn"), QS("background")));
    b.save();
    check(QImage(b.st()->picturePath(b.text(QS("Tobin Ashe"), QS("picture")))).size() == QSize(160, 200), QS("... and its picture, as a file of its own"), b.text(QS("Tobin Ashe"), QS("picture")));
    // a list changed in both: both links are there
    const QString ilse = b.st()->create(kChars, QString(), QS("Ilse Korr"));
    b.set(QS("Mara Venn"), QS("relations"), QStringList{tb, ilse});
    const QString finn = a.st()->create(kChars, QString(), QS("Finn Maddow"));
    a.set(QS("Mara Venn"), QS("relations"), QStringList{tobin, finn});
    s.exchange();
    const auto relations = [](const Book &k) {
        QStringList l;
        for (const QString &id : k.st()->object(k.find(QS("Mara Venn")))->ids(QS("relations")))
            l << (k.st()->object(id) ? k.st()->object(id)->name : QS("?"));
        l.sort();
        return l.join(QS(", "));
    };
    check(relations(a) == QS("Finn Maddow, Ilse Korr, Tobin Ashe") && relations(b) == relations(a) && a.w()->withTwoVersions().isEmpty(), QS("Links added in both at the same time are all there, without a question"), relations(a) + QS(" / ") + relations(b));
    // documents are each book's own
    const QString doc = a.p->draft()->children.first()->id;
    a.set(QS("Mara Venn"), QS("scenes"), QStringList{doc});
    s.exchange();
    check(a.w()->stateOf(a.find(QS("Mara Venn")), QS("f:scenes")) == FieldState::None && b.st()->object(b.find(QS("Mara Venn")))->ids(QS("scenes")).isEmpty() && a.st()->object(a.find(QS("Mara Venn")))->ids(QS("scenes")) == QStringList{doc},
          QS("Links to documents stay in their book"));
    // deleted here only
    b.st()->remove(b.find(QS("Finn Maddow")));
    s.exchange();
    check(b.find(QS("Finn Maddow")).isEmpty() && !a.find(QS("Finn Maddow")).isEmpty() && relations(a).contains(QLatin1String("Finn")), QS("Deleted in one book: the other one keeps it, with the links to it"), relations(a));
    check(b.w()->notHere().size() == 1 && b.w()->notHere()[0].name == QS("Finn Maddow"), QS("... and the series window offers it"));
    const QString again = b.w()->bringIn(b.w()->notHere()[0].sheet);
    s.exchange();
    check(!again.isEmpty() && b.st()->object(again) && relations(b) == relations(a), QS("Brought back, it has its links again"), relations(b));
    // deleted for all: a question in the other book
    const QString ia = a.find(QS("Ilse Korr"));
    a.w()->takeOut(ia, true);
    a.st()->remove(ia);
    s.exchange();
    check(!b.find(QS("Ilse Korr")).isEmpty() && b.w()->deletedElsewhere().size() == 1 && b.w()->deletedElsewhere()[0].name == QS("Ilse Korr"), QS("Deleted for all books: the other one still has it, and asks"));
    b.w()->keepDeleted(b.find(QS("Ilse Korr")));
    s.exchange();
    check(!b.find(QS("Ilse Korr")).isEmpty() && b.w()->deletedElsewhere().isEmpty() && a.find(QS("Ilse Korr")).isEmpty(), QS("Kept, it is there, and the question does not come again"));
    // opened anew, everything is as it was
    const QStringList na = a.names(), nb = b.names();
    a.open(a.index);
    b.open(b.index);
    check(a.names() == na && b.names() == nb && a.w()->withTwoVersions().isEmpty() && a.last.isEmpty() && b.last.isEmpty(), QS("Closed and opened again: the same, and no news"));

    std::printf("== a template changed in one book\n");
    objects::Schema sc = a.st()->schema();
    objects::FieldDef scar;
    scar.id = QS("omen");
    scar.label = QS("Omen");
    scar.type = objects::FieldType::Text;
    sc.category(kChars)->fields << scar;
    a.st()->setSchema(sc);
    a.set(QS("Mara Venn"), QS("omen"), QS("a bell under water"));
    s.exchange();
    check(b.st()->category(kChars)->field(QS("omen")) && b.text(QS("Mara Venn"), QS("omen")) == QS("a bell under water"), QS("A new field comes with the sheets that use it"));
    check(b.st()->category(kChars)->fields.size() == a.st()->category(kChars)->fields.size() && b.st()->category(kPois) != nullptr, QS("... and no field of the other book is lost"));
}

// ---------------------------------------------------------------- what each book adds

static void states(const QString &)
{
    std::printf("== each book's own state\n");
    Pair s;
    Book &a = s.a, &b = s.b;
    const auto A = [&] { return a.find(QS("Mara Venn")); };
    const auto B = [&] { return b.find(QS("Mara Venn")); };
    b.w()->setStateText(B(), QS("Lost her left arm at the lantern gate."));
    s.exchange();
    check(a.w()->stateText(A(), b.w()->book()) == QS("Lost her left arm at the lantern gate.") && a.w()->stateText(A(), a.w()->book()).isEmpty(), QS("What the second book adds is seen in the first, under the second book"));
    check(a.text(QS("Mara Venn"), QS("background")) == QS("Grew up on the salt barges."), QS("... and the first book's sheet is as it was"));
    b.w()->makeOwn(B(), QS("f:hair"));
    b.set(QS("Mara Venn"), QS("hair"), QS("shorn"));
    s.exchange();
    check(b.text(QS("Mara Venn"), QS("hair")) == QS("shorn") && a.text(QS("Mara Venn"), QS("hair")) == QS("black") && b.w()->stateOf(B(), QS("f:hair")) == FieldState::Own && a.w()->stateOf(A(), QS("f:hair")) == FieldState::Shared,
          QS("A field changed only in this book: each has its own hair"), a.text(QS("Mara Venn"), QS("hair")));
    const auto own = a.w()->ownOf(A(), b.w()->book());
    check(own.size() == 1 && own[0].second == QS("shorn") && own[0].first == QS("Hair"), QS("... and the first book shows what the second one has"));
    a.set(QS("Mara Venn"), QS("hair"), QS("black, with one white lock"));
    s.exchange();
    check(b.text(QS("Mara Venn"), QS("hair")) == QS("shorn") && b.w()->withTwoVersions().isEmpty(), QS("A change of the series does not touch the own value, and asks nothing"));
    b.w()->useShared(B(), QS("f:hair"));
    s.exchange();
    check(b.text(QS("Mara Venn"), QS("hair")) == QS("black, with one white lock") && b.w()->stateOf(B(), QS("f:hair")) == FieldState::Shared && a.w()->ownOf(A(), b.w()->book()).isEmpty(), QS("Back to the value of the series"));
    b.w()->makeOwn(B(), QS("f:eyes"));
    b.set(QS("Mara Venn"), QS("eyes"), QS("gray"));
    b.w()->giveOwn(B(), QS("f:eyes"));
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("eyes")) == QS("gray") && b.w()->stateOf(B(), QS("f:eyes")) == FieldState::Shared, QS("An own value that becomes the value of all books"));
    // taken out of the series
    b.w()->takeOut(B());
    b.set(QS("Mara Venn"), QS("hair"), QS("none"));
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("hair")) == QS("black, with one white lock") && !a.find(QS("Mara Venn")).isEmpty() && !b.w()->isShared(B()) && !a.w()->isShared(A()), QS("Taken out of the series: a sheet of its own in both, complete"));
    // new sheets stay alone when the writer wants it
    b.w()->setNewOnesShared(false);
    b.st()->create(kChars, QString(), QS("Only Here"));
    s.exchange();
    check(a.find(QS("Only Here")).isEmpty(), QS("With the tick off, a new sheet stays in its book"));
    // leaving and coming back
    b.w()->leave();
    a.set(QS("Ash Harbor"), QS("rule"), QS("the Harbor Council"));
    a.save();
    b.save();
    b.compare();
    check(b.text(QS("Ash Harbor"), QS("rule")).isEmpty() && b.w()->state() == WS::Left && b.names().contains(QS("Ash Harbor")), QS("After leaving, the sheets stay, and nothing comes any more"));
    b.open(b.index);
    check(b.w()->state() == WS::Left, QS("... also after opening it again"));
    b.w()->comeBack();
    b.x->begin(0);
    b.settle();
    s.exchange();
    check(b.text(QS("Ash Harbor"), QS("rule")) == QS("the Harbor Council") && b.w()->active(), QS("Back in the series, the news are taken over"));
}

// ---------------------------------------------------------------- the same field in two books

static void two(const QString &)
{
    std::printf("== the same field changed in both\n");
    Pair s;
    Book &a = s.a, &b = s.b;
    const auto A = [&] { return a.find(QS("Mara Venn")); };
    const auto B = [&] { return b.find(QS("Mara Venn")); };
    const QString longA = QS("Grew up on the salt barges, and ran away at nine."), longB = QS("Born in the lamp room of a lighthouse.");
    a.set(QS("Mara Venn"), QS("background"), longA);
    b.set(QS("Mara Venn"), QS("background"), longB);
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("background")) == longA && b.text(QS("Mara Venn"), QS("background")) == longB, QS("Each book still shows what was written in it"));
    check(a.w()->twoVersions(A()) == QStringList{QS("f:background")} && b.w()->twoVersions(B()) == QStringList{QS("f:background")}, QS("Both say that there are two versions"));
    check(a.last.two.isEmpty(), QS("... and tell it once"), a.last.two.join(QS(", ")));
    const auto va = a.w()->valuesOf(A(), QS("f:background"));
    check(va.size() >= 2 && va[0].kind == series::Shown::Here && va[0].text == longA && va[1].kind == series::Shown::Other && va[1].text == longB && va[1].book == QS("Ash and Lantern"), QS("The window has both, with the book of the other one"));
    // closed and opened: still both
    a.open(a.index);
    b.open(b.index);
    check(a.text(QS("Mara Venn"), QS("background")) == longA && b.text(QS("Mara Venn"), QS("background")) == longB && a.w()->withTwoVersions().size() == 1, QS("... also after closing both"));
    // one writes on: still both
    a.set(QS("Mara Venn"), QS("background"), longA + QS(" She never said why."));
    s.exchange();
    check(a.w()->valuesOf(A(), QS("f:background")).value(1).text == longB && b.w()->valuesOf(B(), QS("f:background")).value(1).text.endsWith(QLatin1String("why.")), QS("Writing on in one book leaves the other one's version where it is"));
    b.w()->choose(B(), QS("f:background"), b.w()->valuesOf(B(), QS("f:background"))[0].mark);
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("background")) == longB && b.text(QS("Mara Venn"), QS("background")) == longB && a.w()->withTwoVersions().isEmpty() && b.w()->withTwoVersions().isEmpty(), QS("The choice counts in both"));
    bool kept = false;
    for (const series::Shown &x : a.w()->valuesOf(A(), QS("f:background")))
        kept = kept || (x.kind == series::Shown::Before && x.text == longA + QS(" She never said why."));
    check(kept, QS("... and the other text is an earlier value, in both"));
    // an earlier value taken back
    for (const series::Shown &x : a.w()->valuesOf(A(), QS("f:background")))
        if (x.kind == series::Shown::Before && x.text.endsWith(QLatin1String("why."))) {
            a.w()->choose(A(), QS("f:background"), x.mark);
            break;
        }
    s.exchange();
    check(b.text(QS("Mara Venn"), QS("background")).endsWith(QLatin1String("why.")), QS("An earlier value taken back counts in both"), b.text(QS("Mara Venn"), QS("background")));
    // both texts one after the other
    a.set(QS("Mara Venn"), QS("goals"), QS("Find the bell."));
    b.set(QS("Mara Venn"), QS("goals"), QS("Never go back to the sea."));
    s.exchange();
    check(a.w()->canJoinBoth(A(), QS("f:goals")), QS("Two texts can be kept both"));
    a.w()->chooseBoth(A(), QS("f:goals"), QS("\n\n"));
    s.exchange();
    check(b.text(QS("Mara Venn"), QS("goals")) == a.text(QS("Mara Venn"), QS("goals")) && a.text(QS("Mara Venn"), QS("goals")).contains(QLatin1String("bell")) && a.text(QS("Mara Venn"), QS("goals")).contains(QLatin1String("sea")), QS("... and then both are in the field, in both books"), a.text(QS("Mara Venn"), QS("goals")));
    // changed in one, emptied in the other
    a.set(QS("Mara Venn"), QS("fears"), QS("deep water"));
    s.exchange();
    a.set(QS("Mara Venn"), QS("fears"), QString());
    b.set(QS("Mara Venn"), QS("fears"), QS("deep water, and bells"));
    s.exchange();
    check(a.w()->valuesOf(A(), QS("f:fears")).value(1).text == QS("deep water, and bells") && b.text(QS("Mara Venn"), QS("fears")) == QS("deep water, and bells"), QS("Emptied in one and changed in the other: two versions, no text goes"));
    // the same change in both is no question
    a.set(QS("Mara Venn"), QS("height"), QS("170"));
    b.set(QS("Mara Venn"), QS("height"), QS("170"));
    s.exchange();
    check(a.w()->twoVersions(A()) == QStringList{QS("f:fears")}, QS("The same change in both is no question"), a.w()->twoVersions(A()).join(QS(", ")));
    // typed while the other book's change is not read yet: nothing that is not saved is lost
    b.set(QS("Mara Venn"), QS("occupation"), QS("lamplighter"));
    b.save();
    a.set(QS("Mara Venn"), QS("occupation"), QS("bell diver"));
    a.compare(); // (not saved yet)
    check(a.text(QS("Mara Venn"), QS("occupation")) == QS("bell diver") && a.w()->twoVersions(A()).contains(QS("f:occupation")), QS("What is typed and not saved yet stands when news arrive"));
}

// ---------------------------------------------------------------- missing, old, damaged

static void faults(const QString &W)
{
    std::printf("== the other book is not there, old, or damaged\n");
    Pair s;
    Book &a = s.a, &b = s.b;
    const auto complete = [](const Book &k) { return k.text(QS("Mara Venn"), QS("hair")) == QS("black") && k.names().contains(QS("Ash Harbor")); };
    const QString fb = b.folder();
    b.close();
    QDir().rename(fb, fb + QS("-away"));
    a.open(a.index);
    check(complete(a) && a.w()->active() && a.x->stateOf(a.w()->books()[1].id).problem == series::Peer::NotThere && a.last.isEmpty(), QS("The other book's folder is gone: this one is complete"));
    a.set(QS("Mara Venn"), QS("age"), QS("32"));
    a.save();
    QDir().rename(fb + QS("-away"), fb);
    b.open(b.index);
    check(b.text(QS("Mara Venn"), QS("age")) == QS("32"), QS("Back again, it takes over what happened meanwhile"));
    // an old copy of the other book (a backup) comes back
    b.set(QS("Mara Venn"), QS("build"), QS("slight"));
    b.close();
    a.compare();
    const auto old = filesOf(fb);
    b.open(b.index);
    b.set(QS("Mara Venn"), QS("build"), QS("broad"));
    b.close();
    a.compare();
    a.save();
    check(a.text(QS("Mara Venn"), QS("build")) == QS("broad"), QS("(the newer value is in both)"));
    for (auto it = old.cbegin(); it != old.cend(); ++it) {
        QFile f(fb + QLatin1Char('/') + it.key());
        if (f.open(QIODevice::WriteOnly))
            f.write(it.value());
    }
    a.compare();
    check(a.text(QS("Mara Venn"), QS("build")) == QS("broad") && a.w()->withTwoVersions().isEmpty(), QS("A backup of the other book brings no old value into this one"));
    b.open(b.index);
    check(b.text(QS("Mara Venn"), QS("build")) == QS("broad") && b.w()->withTwoVersions().isEmpty(), QS("... and the backup takes over the newer one, without a question"), b.text(QS("Mara Venn"), QS("build")));
    // damaged files over there
    b.close();
    const QString dir = fb + QS("/tooldata/series");
    const auto good = filesOf(fb, QS("tooldata/series"));
    const auto spoil = [&](const QString &rel, const QByteArray &with) {
        QFile f(fb + QLatin1Char('/') + rel);
        if (f.open(QIODevice::WriteOnly))
            f.write(with);
    };
    spoil(QS("tooldata/series/series.json"), "{\"format\": 1, \"ser");
    a.compare();
    check(complete(a) && a.w()->active() && a.x->stateOf(a.w()->books()[1].id).problem == series::Peer::Damaged, QS("A damaged series over there: this book is complete and says that the other one cannot be read"));
    // ... here
    b.open(b.index);
    check(complete(b) && b.w()->state() == WS::Closed && !b.w()->problem().isEmpty(), QS("The book whose own file is damaged has all its sheets, and says so"), b.w()->problem());
    b.set(QS("Mara Venn"), QS("eyes"), QS("green"));
    b.close();
    check(filesOf(fb, QS("tooldata/series")).value(QS("tooldata/series/series.json")) == "{\"format\": 1, \"ser", QS("... and the damaged file is not written over"));
    spoil(QS("tooldata/series/series.json"), good.value(QS("tooldata/series/series.json")));
    b.open(b.index);
    s.exchange();
    check(a.text(QS("Mara Venn"), QS("eyes")) == QS("green") && a.w()->withTwoVersions().isEmpty(), QS("With the file whole again, what was written meanwhile goes to the other book"), a.text(QS("Mara Venn"), QS("eyes")));
    // one damaged sheet
    b.close();
    const QString sheet = a.w()->sheetOf(a.find(QS("Mara Venn")));
    spoil(QS("tooldata/series/") + sheet + QS(".json"), "");
    a.compare();
    check(complete(a) && a.w()->isShared(a.find(QS("Mara Venn"))), QS("One empty sheet over there changes nothing here"));
    b.open(b.index, false);
    check(complete(b) && !b.w()->problem().isEmpty() && !b.w()->isShared(b.find(QS("Mara Venn"))), QS("... and the book that has it still has Mara, and says that a file is damaged"), b.w()->problem());
    b.set(QS("Mara Venn"), QS("eyes"), QS("green, with a brown fleck"));
    b.save();
    check(QFileInfo(dir + QLatin1Char('/') + sheet + QS(".json")).size() == 0, QS("... saving does not write over the file"));
    b.x->begin(0);
    b.settle();
    b.save();
    const QStringList aside = QDir(fb + QS("/settings/conflicts")).entryList({QS("series-") + sheet + QS("*")}, QDir::Files);
    check(b.w()->problem().isEmpty() && b.w()->sheetOf(b.find(QS("Mara Venn"))) == sheet && aside.size() == 1, QS("Compared with the other book, the sheet is whole again, and the damaged file is kept aside"), aside.join(QS(", ")));
    check(b.text(QS("Mara Venn"), QS("eyes")) == QS("green, with a brown fleck") && b.w()->valuesOf(b.find(QS("Mara Venn")), QS("f:eyes")).value(1).text == QS("green") && b.names().size() == 2,
          QS("... what was written meanwhile stands, with the other book's value beside it"));
    b.w()->choose(b.find(QS("Mara Venn")), QS("f:eyes"), b.w()->valuesOf(b.find(QS("Mara Venn")), QS("f:eyes"))[0].mark);
    s.exchange();
    // the head, made anew from the other book
    b.w()->setStateText(b.find(QS("Mara Venn")), QS("Has a limp."));
    b.w()->makeOwn(b.find(QS("Mara Venn")), QS("f:age"));
    b.set(QS("Mara Venn"), QS("age"), QS("47"));
    s.exchange();
    const QString id = b.w()->book();
    b.close();
    spoil(QS("tooldata/series/series.json"), "");
    b.open(b.index);
    const series::Peer peer = series::readBook(a.folder());
    check(b.w()->canRepair() && !b.w()->repair(peer, QS("nobody")) && !b.w()->repair(peer, a.w()->book()), QS("A damaged series can be repaired, but not as another book than it is"));
    check(b.w()->repair(peer, id) && b.w()->active() && b.w()->problem().isEmpty(), QS("Repaired from the other book"));
    s.exchange();
    check(b.w()->stateText(b.find(QS("Mara Venn")), id) == QS("Has a limp.") && b.text(QS("Mara Venn"), QS("age")) == QS("47") && a.text(QS("Mara Venn"), QS("age")) == QS("32") && b.w()->withTwoVersions().isEmpty() && a.w()->books().size() == 2,
          QS("... with its own state and its own values, and no question"));
    b.close();
    // a newer program's file
    QJsonObject later = QJsonDocument::fromJson(good.value(QS("tooldata/series/series.json"))).object();
    later.insert(QS("format"), 2);
    spoil(QS("tooldata/series/series.json"), QJsonDocument(later).toJson());
    b.open(b.index);
    check(complete(b) && b.w()->state() == WS::Closed, QS("A file of a newer version: the book is complete, and the file stays"), b.w()->problem());
    b.close();

    std::printf("== a book that was open in an older version\n");
    Pair t;
    // (0.115 knows nothing of the series: it changes the object's file only)
    const QString oid = t.b.find(QS("Mara Venn")), of = t.b.folder() + QS("/objects/characters/") + oid + QS(".json");
    t.b.close();
    QFile f(of);
    f.open(QIODevice::ReadOnly);
    QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    QJsonObject v = o.value(QS("fields")).toObject();
    check(v.contains(QS("hair")), QS("(the object's file has its values)"), QString::fromUtf8(QJsonDocument(o).toJson()));
    v.insert(QS("hair"), QS("dyed red"));
    o.insert(QS("fields"), v);
    f.open(QIODevice::WriteOnly);
    f.write(QJsonDocument(o).toJson());
    f.close();
    t.b.open(t.b.index);
    t.exchange();
    check(t.b.text(QS("Mara Venn"), QS("hair")) == QS("dyed red") && t.a.text(QS("Mara Venn"), QS("hair")) == QS("dyed red") && t.a.w()->withTwoVersions().isEmpty(), QS("What an older version wrote into the object counts, and goes to the other book"), t.a.text(QS("Mara Venn"), QS("hair")));
    // both: an older version here, and a change there
    t.b.close();
    f.open(QIODevice::ReadOnly);
    o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    v = o.value(QS("fields")).toObject();
    v.insert(QS("hair"), QS("bald"));
    o.insert(QS("fields"), v);
    f.open(QIODevice::WriteOnly);
    f.write(QJsonDocument(o).toJson());
    f.close();
    t.a.set(QS("Mara Venn"), QS("hair"), QS("long and wet"));
    t.a.save();
    t.b.open(t.b.index);
    t.exchange();
    check(t.b.text(QS("Mara Venn"), QS("hair")) == QS("bald") && t.b.w()->valuesOf(oid, QS("f:hair")).value(1).text == QS("long and wet"), QS("... and with a change in the other book at the same time, both are kept"));
    // deleted by an older version
    t.b.close();
    QFile::remove(of);
    t.b.open(t.b.index);
    t.exchange();
    check(t.b.find(QS("Mara Venn")).isEmpty() && !t.a.find(QS("Mara Venn")).isEmpty() && t.b.w()->notHere().size() == 1, QS("Deleted by an older version: gone in that book, still in the other, and it can be brought back"));

    std::printf("== joining with sheets of the same name\n");
    Pair j(false);
    j.b.st()->create(kChars, QString(), QS("mara venn"));
    j.b.set(QS("mara venn"), QS("hair"), QS("brown"));
    j.b.set(QS("mara venn"), QS("age"), QS("30"));
    j.b.st()->create(kChars, QString(), QS("Old Pell"));
    const series::JoinPlan plan = j.b.w()->planJoin(series::readBook(j.a.folder()));
    check(plan.same.size() == 1 && plan.same[0].differs >= 1 && plan.own.size() == 1 && plan.fresh.size() == 1, QS("The same name is found, whatever its capitals"), QS("%1 %2 %3").arg(plan.same.size()).arg(plan.own.size()).arg(plan.fresh.size()));
    j.join();
    j.exchange();
    check(j.b.text(j.b.names().contains(QS("mara venn")) ? QS("mara venn") : QS("Mara Venn"), QS("hair")) == QS("brown") && j.a.text(QS("Mara Venn"), QS("hair")) == QS("black"), QS("Each book keeps what it had where they differ"));
    check(j.a.text(QS("Mara Venn"), QS("age")) == QS("30") && !j.a.find(QS("Old Pell")).isEmpty(), QS("... what only one had is in both, and the new one's own sheets come into the first"));
    check(j.a.w()->stateOf(j.a.find(QS("Mara Venn")), QS("f:hair")) != FieldState::None, QS("(and the hair says so)"));
    Q_UNUSED(W);
}

// ---------------------------------------------------------------- copies of a book

static void copyFolder(const QString &from, const QString &to)
{
    QDirIterator it(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next(), rel = QDir(from).relativeFilePath(f);
        if (rel.startsWith(QLatin1String("settings/lock")))
            continue;
        QDir().mkpath(QFileInfo(to + QLatin1Char('/') + rel).absolutePath());
        QFile::copy(f, to + QLatin1Char('/') + rel);
    }
}

static void copies(const QString &W)
{
    std::printf("== a copy of a book\n");
    for (const int what : {0, 1, 2}) {
        Pair s;
        s.b.close();
        const QString to = W + QS("/copy%1").arg(what);
        copyFolder(s.b.folder(), to);
        Book c(to + QLatin1Char('/') + QFileInfo(s.b.index).fileName());
        check(c.w()->state() == WS::Paused && !c.x->copyAt().isEmpty() && c.text(QS("Mara Venn"), QS("hair")) == QS("black"), QS("The same book in a second folder: it is complete, and nothing is exchanged before the writer says which one counts"));
        c.set(QS("Mara Venn"), QS("eyes"), QS("amber"));
        c.save();
        s.a.compare();
        check(s.a.text(QS("Mara Venn"), QS("eyes")).isEmpty(), QS("... what is written in it does not go to the others"), s.a.text(QS("Mara Venn"), QS("eyes")));
        if (what == 0) {
            c.x->decideCopy(series::Exchange::Copy::ThisOne);
            c.settle();
            c.save();
            s.a.compare();
            check(c.w()->active() && s.a.text(QS("Mara Venn"), QS("eyes")) == QS("amber"), QS("\"This one counts\": its changes go to the others"));
            c.close();
            c.open(c.index);
            check(c.w()->active(), QS("... and it does not ask again"));
        } else if (what == 1) {
            c.x->decideCopy(series::Exchange::Copy::Further);
            c.settle();
            c.w()->setBook(c.w()->book(), QS("The Last Lantern"), 3);
            c.w()->setStateText(c.find(QS("Mara Venn")), QS("An old woman now."));
            c.save();
            s.a.compare();
            check(c.w()->active() && s.a.w()->books().size() == 3 && s.a.w()->books()[2].title == QS("The Last Lantern") && s.a.w()->books()[1].title == QS("Ash and Lantern"), QS("\"A further book\": the series has three"));
            check(s.a.w()->stateText(s.a.find(QS("Mara Venn")), c.w()->book()) == QS("An old woman now.") && c.w()->book() != s.a.w()->books()[1].id, QS("... with a state of its own"));
            s.b.open(s.b.index);
            check(s.b.w()->active() && s.b.w()->books().size() == 3, QS("... and the book it came from goes on as before"));
        } else {
            c.x->decideCopy(series::Exchange::Copy::Neither);
            c.close();
            c.open(c.index);
            check(c.w()->state() == WS::Left && c.names().size() == 2, QS("\"Not of the series\": it keeps its sheets and is left alone"));
            s.b.open(s.b.index);
            check(s.b.w()->active(), QS("... and the book it came from does not ask"));
        }
    }
    std::printf("== a book that moved\n");
    Pair s;
    const QString from = s.b.folder(), to = W + QS("/elsewhere");
    s.b.set(QS("Mara Venn"), QS("eyes"), QS("green"));
    s.b.close();
    QDir().rename(from, to);
    s.a.compare();
    const QString id = s.a.w()->books()[1].id;
    check(s.a.x->stateOf(id).problem == series::Peer::NotThere, QS("Moved: it is not found"));
    QString why;
    check(!s.a.x->setPlace(id, s.a.folder(), &why) && !why.isEmpty() && !s.a.x->setPlace(id, W, &why), QS("A wrong folder is refused, with the reason"), why);
    check(s.a.x->setPlace(id, to, &why), QS("The writer shows where it is"), why);
    s.a.settle();
    check(s.a.text(QS("Mara Venn"), QS("eyes")) == QS("green"), QS("... and its news come"));
    s.b.open(to + QLatin1Char('/') + QFileInfo(s.b.index).fileName());
    check(s.b.w()->active(), QS("Opened at its new place, it is no copy"));
}

#include "v0116s_shared.h"
#include "v0116s_window.h"
#include "v0116s_clicks.h"
#include "v0116s_files.h"
#include "v0116s_away.h"

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = qEnvironmentVariable("QB_V0116S_HOME", own.path());
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0116sTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0116sTest"));
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    const QString only = qEnvironmentVariable("QB_V0116S_PART");
    const struct {
        const char *name;
        void (*run)(const QString &);
    } parts[] = {{"rules", rules}, {"books", books}, {"states", states}, {"two", two}, {"faults", faults}, {"copies", copies}, {"away", away},
#ifdef Q_OS_WIN
                 {"held", held},
#endif
                 {"together", together}, {"locked", locked}, {"window", window}, {"files", files}, {"saveas", saveAs}, {"speed", speed}, {"clicks", clicks}, {"tablet", tablet}};
    for (const auto &p : parts)
        if (only.isEmpty() || only == QLatin1String(p.name)) {
            QTemporaryDir w;
            p.run(w.path());
            for (const series::Place &x : series::places::all())
                series::places::forget(x.folder);
        }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
