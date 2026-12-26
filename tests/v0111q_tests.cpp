// 0.111.0 (Live Sync without a constant connection), what the writer sees of it: what was changed on two devices is a question (a bar above
// the text, a mark in the binder, the window "Changed on Two Devices"), and each answer does what its button says. Also what the program
// says about being connected: working alone, everything sent, the last active device.
//
//   alone      a project that nobody shares any more, with one question of each kind: the words, the window, the answers
//   devices    two real devices: the one with the window is away, both write, they meet, the writer answers; also from the other side
//
//   xvfb-run -a ./qb_v0111q_tests /tmp/shots
// Exit code = number of failed checks.
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/Snapshots.h"
#include "core/collab/ClientSession.h"
#include "core/collab/HostSession.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/Questions.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "ui/BinderPanel.h"
#include "ui/CompareDialog.h"
#include "ui/EditorPane.h"
#include "ui/Language.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncTab.h"
#include "ui/LiveSyncUi.h"
#include "ui/MainWindow.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/ProjectQuestions.h"
#include "ui/QuestionsDialog.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;

static int failures = 0;
static int total = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    ++total;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}
static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    return cond();
}
static void settle(int ms = 150)
{
    waitFor([] { return false; }, ms);
}
static void shot(QWidget *w, const QString &name)
{
    settle(250);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QString textIn(Project *p, const QString &id) { return p->docs()->text(id)->toPlainText(); }
static void setText(Project *p, const QString &id, const QString &t)
{
    QTextDocument *d = p->docs()->text(id);
    QTextCursor c(d);
    c.select(QTextCursor::Document);
    c.insertText(t);
}
static QStringList snapshotTitles(Project *p, const QString &id)
{
    QStringList l;
    for (const Snapshot &s : snapshots::list(p, id))
        l << s.title;
    return l;
}
static BinderItem *titled(Project *p, const QString &title)
{
    BinderItem *found = nullptr;
    std::function<void(BinderItem *)> go = [&](BinderItem *i) {
        if (i->title == title)
            found = i;
        for (BinderItem *c : std::as_const(i->children))
            go(c);
    };
    go(p->root());
    return found;
}
static QPushButton *barButton(livesync::LiveSyncBars *bars, const QString &bar, const QString &text)
{
    for (QPushButton *b : bars->findChildren<QPushButton *>(bar + QLatin1Char(':') + text))
        if (b->isVisible())
            return b;
    return nullptr;
}
static QStringList barButtons(livesync::LiveSyncBars *bars, const QString &bar)
{
    QStringList l;
    for (QPushButton *b : bars->findChildren<QPushButton *>())
        if (b->isVisible() && b->objectName().startsWith(bar + QLatin1Char(':')))
            l << b->text();
    return l;
}
static void show(MainWindow &w, const QString &id) { w.toolShowDocument(id); }

// ---------------------------------------------------------------- 1. a project that is not shared (any more)

static bool inGerman = false; // (Windows 0.111.0) a program of its own in German: the bar and the window, for the pictures

static void testAlone(const QString &tmp)
{
    std::printf("== a project that is not shared any more\n");
    QString err, folder, one, two, three, map;
    {
        auto p = Project::create(tmp + QStringLiteral("/book"), QStringLiteral("Harbor Book"), &err);
        auto make = [&](const QString &title, const QString &text) {
            BinderItem *i = p->model()->createItem(p->draft(), -1, ItemType::Text, title);
            setText(p.get(), i->id, text);
            return i->id;
        };
        QStringList many;
        for (int i = 0; i < 40; ++i)
            many << QStringLiteral("Paragraph %1 of a longer chapter, the same on both devices.").arg(i);
        one = make(QStringLiteral("The Pier"), many.join('\n') + QStringLiteral("\nThe gulls slept on the roof.\nThe tide was low."));
        two = make(QStringLiteral("The Lamp"), QStringLiteral("Light."));
        three = make(QStringLiteral("The <b>Bell</b>"), QStringLiteral("Bell."));
        p->docs()->notes(two)->setPlainText(QStringLiteral("Ask about the oil."));
        p->item(three)->synopsis = QStringLiteral("She rings it twice.");
        p->item(three)->label = p->labels.value(1).id;
        p->save(&err);
        folder = p->folderPath();
    }
    const qint64 at = QDateTime(QDate(2026, 12, 26), QTime(14, 5)).toMSecsSinceEpoch();
    const Conflict::Side pc{QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"), QStringLiteral("PC"), at}, tablet{QStringLiteral("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"), QStringLiteral("Tablet"), at - 900000};
    auto ask = [&](Conflict c, const QByteArray &content = QByteArray()) {
        c.standing = pc;
        c.other = tablet;
        put(folder + QLatin1Char('/') + Conflict::recordPath(c.id), c.toFile());
        if (!content.isEmpty())
            put(folder + QLatin1Char('/') + Conflict::contentPath(c.id), content);
    };
    const QString suffix = QFileInfo(folder + QStringLiteral("/content/") + one + QStringLiteral("/text.md")).exists() ? QStringLiteral("md") : QStringLiteral("rtf");
    {
        Conflict c;
        c.id = QStringLiteral("q-text");
        c.kind = Conflict::Text;
        c.path = QStringLiteral("content/%1/text.%2").arg(one, suffix);
        c.key = QStringLiteral("f:") + c.path;
        c.doc = one;
        c.title = QStringLiteral("The Pier");
        c.found = at;
        QByteArray other = readAll(folder + QLatin1Char('/') + c.path);
        other.replace("slept on the roof", "circled over the masts");
        ask(c, other);
        c.id = QStringLiteral("q-notes");
        c.kind = Conflict::Notes;
        c.path = QStringLiteral("content/%1/notes.%2").arg(two, suffix);
        c.key = QStringLiteral("f:") + c.path;
        c.doc = two;
        c.title = QStringLiteral("The Lamp");
        c.found = at + 1;
        other = readAll(folder + QLatin1Char('/') + c.path);
        check(!other.isEmpty(), QStringLiteral("(notes and texts are files with the ending %1)").arg(suffix));
        other.replace("oil", "wick");
        ask(c, other);
        const IndexParts parts(readAll(Project::resolveProjectFile(folder)));
        c = Conflict();
        c.id = QStringLiteral("q-fields");
        c.kind = Conflict::Fields;
        c.key = QStringLiteral("i:") + three;
        c.doc = three;
        c.title = QStringLiteral("The <b>Bell</b>");
        c.found = at + 2;
        c.element = QString(parts.item(three)).replace(QLatin1String("rings it twice"), QLatin1String("rings it once"));
        c.element.replace(QRegularExpression(QStringLiteral("label=\"\\d+\"")), QStringLiteral("label=\"%1\"").arg(3));
        c.names = QStringList{QStringLiteral("Synopsis"), QStringLiteral("label")};
        ask(c);
        c.id = QStringLiteral("q-section");
        c.kind = Conflict::Section;
        c.key = QStringLiteral("s:Statuses");
        c.doc.clear();
        c.title.clear();
        c.found = at + 3;
        c.element = parts.section(QStringLiteral("Statuses"));
        const QString first = c.element.section(QLatin1String("<Status "), 1, 1).section(QLatin1Char('>'), 1).section(QLatin1Char('<'), 0, 0);
        c.element.replace(QLatin1Char('>') + first + QLatin1Char('<'), QLatin1String(">Far Shore<"));
        c.names = QStringList{QStringLiteral("Status#") + c.element.section(QLatin1String("<Status "), 1, 1).section(QLatin1String("id=\""), 1).section(QLatin1Char('"'), 0, 0)};
        ask(c);
        std::printf("      statuses: %s\n", qPrintable(c.element.left(300)));
    }
    MainWindow w;
    w.resize(1300, 820);
    w.show();
    settle(); // (the parts of Live Sync come a moment after the window)
    check(w.openProject(folder) && w.project() && !w.project()->isFollower(), QStringLiteral("the project opens as one of the writer's own"));
    auto *questions = w.findChild<ProjectQuestions *>();
    check(questions && questions->list().size() == 4 && !questions->isShared(), QStringLiteral("it has its four questions"), questions ? QString::number(questions->list().size()) : QString());
    if (!questions)
        return;
    QStringList notes;
    QObject::connect(questions, &ProjectQuestions::note, questions, [&](const QString &t, int) { notes << t; });
    auto *ui = w.findChild<livesync::LiveSyncUi *>();
    livesync::LiveSyncBars *bars = ui->barsWidget();
    BinderTree *tree = w.findChild<BinderPanel *>()->tree();

    // the bar over the text it is about
    show(w, one);
    settle();
    if (inGerman) {
        const QString text = bars->barText(QStringLiteral("barQuestion"));
        check(text.startsWith(QStringLiteral("„The Pier“ wurde auf zwei Geräten geändert.")), QStringLiteral("the bar in German"), text);
        shot(&w, QStringLiteral("question-bar-de"));
        w.resize(w.minimumSizeHint().width(), 820);
        settle(300);
        shot(&w, QStringLiteral("question-bar-narrow-de"));
        for (QPushButton *b : bars->findChildren<QPushButton *>())
            if (b->isVisible() && b->text() == QLatin1String("Vergleichen")) {
                b->click();
                break;
            }
        settle(300);
        auto *window = w.findChild<QuestionsDialog *>();
        check(window && window->isVisible(), QStringLiteral("... and its window"));
        if (window)
            shot(window, QStringLiteral("question-window-de"));
        return;
    }
    const QString bar = bars->barText(QStringLiteral("barQuestion"));
    check(bars->isVisible() && bar.startsWith(QLatin1String("\"The Pier\" was changed on two devices.")) && bar.contains(QLatin1String("In the project now: PC, ")) && bar.contains(QLatin1String("Kept until you decide: Tablet, ")),
          QStringLiteral("the bar says what was changed, whose version is in the project and whose is kept"), bar);
    check(barButtons(bars, QStringLiteral("barQuestion")) == QStringList({QStringLiteral("Compare"), QStringLiteral("Version of PC"), QStringLiteral("Version of Tablet"), QStringLiteral("Keep Both")}),
          QStringLiteral("... with its four buttons (no version is this device's, so both have their device's name)"), barButtons(bars, QStringLiteral("barQuestion")).join('|'));
    check(bars->barText(QStringLiteral("barQuestions")).isEmpty(), QStringLiteral("one bar, not two"));
    check(tree->questionTip(one).contains(QLatin1String("Text")) && tree->questionTip(two).contains(QLatin1String("Notes")) && tree->questionTip(three).contains(QLatin1String("Synopsis"))
              && tree->questionTip(w.project()->draft()->id).isEmpty() && tree->markTip(one) == tree->questionTip(one),
          QStringLiteral("the binder marks the three documents"), tree->questionTip(one) + '|' + tree->questionTip(two) + '|' + tree->questionTip(three));
    shot(&w, QStringLiteral("question-bar"));
    // in a narrow window (a tablet held upright) the buttons are below the text, whole and one beside the other
    if (auto *f = bars->findChild<QFrame *>(QStringLiteral("barQuestion"))) {
        QLayout *l = f->layout();
        const QRect before = l->geometry();
        auto *text = f->findChild<QLabel *>(QStringLiteral("barQuestionText"));
        QStringList bad;
        for (const int width : {300, 420, 600, 900}) {
            const QRect in(0, 0, width, l->heightForWidth(width));
            l->setGeometry(in);
            if (!in.contains(text->geometry()) || text->width() < 200 || text->height() < text->heightForWidth(text->width()))
                bad << QStringLiteral("%1: the text has %2 x %3").arg(width).arg(text->width()).arg(text->height());
            const QList<QPushButton *> all = f->findChildren<QPushButton *>();
            for (const QPushButton *b : all) {
                if (!in.contains(b->geometry()) || b->width() < b->sizeHint().width() || b->geometry().intersects(text->geometry()))
                    bad << QStringLiteral("%1: %2 at %3,%4").arg(width).arg(b->text()).arg(b->x()).arg(b->y());
                for (const QPushButton *c : all)
                    if (c != b && c->geometry().intersects(b->geometry()))
                        bad << QStringLiteral("%1: %2 over %3").arg(width).arg(b->text(), c->text());
            }
        }
        check(bad.isEmpty() && f->minimumSizeHint().width() <= 300, QStringLiteral("a narrow bar: the buttons below the text, nothing cut off"),
              bad.join(QLatin1Char('|')) + QStringLiteral(" / least width %1").arg(f->minimumSizeHint().width()));
        l->setGeometry(before);
    }

    // another document: the general bar, which can be put off
    BinderItem *other = w.project()->model()->createItem(w.project()->draft(), -1, ItemType::Text, QStringLiteral("Something else"));
    show(w, other->id);
    settle();
    check(bars->barText(QStringLiteral("barQuestion")).isEmpty() && bars->barText(QStringLiteral("barQuestions")) == QLatin1String("Changed on two devices: 4, waiting for your decision."),
          QStringLiteral("over another document: that there are questions"), bars->barText(QStringLiteral("barQuestions")));
    if (QPushButton *later = barButton(bars, QStringLiteral("barQuestions"), QStringLiteral("Later")))
        later->click();
    settle();
    check(bars->barText(QStringLiteral("barQuestions")).isEmpty(), QStringLiteral("Later: the bar goes"));
    show(w, one);
    settle();
    check(!bars->barText(QStringLiteral("barQuestion")).isEmpty(), QStringLiteral("... the one over the document itself stays"));

    // the window
    if (QPushButton *compare = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("Compare")))
        compare->click();
    settle(300);
    auto *d = w.findChild<QuestionsDialog *>();
    check(d && d->isVisible() && d->currentId() == QLatin1String("q-text"), QStringLiteral("Compare opens the window at this question"));
    if (!d)
        return;
    auto *list = d->findChild<QTreeWidget *>(QStringLiteral("questionsTree"));
    auto *view = d->findChild<QTextBrowser *>(QStringLiteral("questionsView"));
    auto *legend = d->findChild<QLabel *>(QStringLiteral("questionsLegend"));
    auto button = [&](const char *name) { return d->findChild<QPushButton *>(QLatin1String(name)); };
    auto row = [&](int i) {
        QStringList l;
        for (int c = 0; c < 4; ++c)
            l << list->topLevelItem(i)->text(c);
        return l.join('|');
    };
    check(list->topLevelItemCount() == 4 && row(0).startsWith(QLatin1String("The Pier|Text|PC, ")) && row(1).startsWith(QLatin1String("The Lamp|Notes|")) && row(2).startsWith(QLatin1String("The <b>Bell</b>|Synopsis, Label|"))
              && row(3).startsWith(QLatin1String("(the project)|Status list|")),
          QStringLiteral("it lists all four: what, and both versions"), row(0) + '\n' + row(1) + '\n' + row(2) + '\n' + row(3));
    QString shown = view->toPlainText();
    check(shown.contains(QLatin1String("slept")) && shown.contains(QLatin1String("roof")) && shown.contains(QLatin1String("circled")) && shown.contains(QLatin1String("masts")) && shown.contains(QLatin1String("[...]")) && !shown.contains(QLatin1String("Paragraph 3 "))
              && shown.contains(QLatin1String("Paragraph 39 ")),
          QStringLiteral("what differs is shown with a little of the text around it"), shown);
    check(legend->isVisible() && legend->text().contains(QLatin1String("PC")) && legend->text().contains(QLatin1String("Tablet")), QStringLiteral("... and which color is whose version"));
    shot(d, QStringLiteral("question-window"));
    d->findChild<QCheckBox *>(QStringLiteral("questionsWhole"))->click();
    settle(50);
    check(view->toPlainText().contains(QLatin1String("Paragraph 3 ")) && !view->toPlainText().contains(QLatin1String("[...]")), QStringLiteral("the whole text on request"));
    d->findChild<QCheckBox *>(QStringLiteral("questionsWhole"))->click();
    check(button("questionMerge")->isEnabled() && button("questionBoth")->isEnabled() && button("questionGo")->isEnabled(), QStringLiteral("a text can be taken over change by change"));
    list->setCurrentItem(list->topLevelItem(2));
    settle(50);
    shown = view->toPlainText();
    check(shown.contains(QLatin1String("She rings it twice.")) && shown.contains(QLatin1String("She rings it once.")) && shown.contains(w.project()->labels.value(1).name) && !legend->isVisible() && !button("questionMerge")->isEnabled(),
          QStringLiteral("fields: each with both values, a label by its name"), shown);
    shot(d, QStringLiteral("question-window-fields"));
    list->setCurrentItem(list->topLevelItem(3));
    settle(50);
    check(view->toPlainText().contains(QLatin1String("Far Shore")) && !button("questionBoth")->isEnabled() && !button("questionGo")->isEnabled(), QStringLiteral("the project's settings: both versions of the name; not both can stay"),
          view->toPlainText());

    // the answers. Text: the kept version comes in, what was there becomes a snapshot; what is typed and not saved yet is part of it
    list->setCurrentItem(list->topLevelItem(0));
    {
        QTextCursor c(w.project()->docs()->text(one));
        c.movePosition(QTextCursor::End);
        c.insertText(QStringLiteral(" Then it rose."));
    }
    check(button("questionSecond")->text() == QLatin1String("Version of Tablet"), QStringLiteral("(the second button is the kept version)"));
    button("questionSecond")->click();
    settle();
    check(textIn(w.project(), one).contains(QLatin1String("circled over the masts")) && !textIn(w.project(), one).contains(QLatin1String("Then it rose")), QStringLiteral("a text: the kept version is the document's text now"),
          textIn(w.project(), one).right(200));
    const QStringList titles = snapshotTitles(w.project(), one);
    check(titles.size() == 1 && titles.first().startsWith(QLatin1String("Version of PC, ")), QStringLiteral("... the other one is a snapshot with its device's name"), titles.join('|'));
    if (!snapshots::list(w.project(), one).isEmpty()) {
        QTextDocument was;
        snapshots::load(w.project(), snapshots::list(w.project(), one).first(), &was);
        check(was.toPlainText().contains(QLatin1String("slept on the roof")) && was.toPlainText().contains(QLatin1String("Then it rose.")), QStringLiteral("... with what was typed a moment before"), was.toPlainText().right(120));
    }
    check(notes.value(0).contains(QLatin1String("kept as a snapshot of \"The Pier\"")), QStringLiteral("... and a line says so"), notes.join('|'));
    check(list->topLevelItemCount() == 3 && d->currentId() == QLatin1String("q-notes") && !QFileInfo::exists(folder + QStringLiteral("/conflicts/q-text.json")) && !QFileInfo::exists(folder + QStringLiteral("/conflicts/q-text.dat")),
          QStringLiteral("the question is gone, the window shows the next one"), d->currentId());
    check(tree->questionTip(one).isEmpty() && bars->barText(QStringLiteral("barQuestion")).isEmpty(), QStringLiteral("... and so are the mark and the bar"), tree->questionTip(one));
    // notes: both
    show(w, two);
    settle();
    check(bars->barText(QStringLiteral("barQuestion")).startsWith(QLatin1String("The notes of \"The Lamp\" were changed on two devices.")), QStringLiteral("the bar for notes"), bars->barText(QStringLiteral("barQuestion")));
    if (QPushButton *both = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("Keep Both")))
        both->click();
    settle();
    BinderItem *copy = nullptr;
    for (BinderItem *i : std::as_const(w.project()->draft()->children))
        if (i->title.startsWith(QLatin1String("Notes of \"The Lamp\" (version of Tablet")))
            copy = i;
    check(copy && textIn(w.project(), copy->id).contains(QLatin1String("wick")) && w.project()->docs()->notes(two)->toPlainText().contains(QLatin1String("oil")), QStringLiteral("notes, both: the kept ones are the text of a new document"),
          copy ? textIn(w.project(), copy->id) : QString());
    // fields: what stands stays; the other words are in the Trash
    show(w, three);
    settle();
    check(bars->barText(QStringLiteral("barQuestion")).startsWith(QLatin1String("\"The <b>Bell</b>\" was changed on two devices (Synopsis, Label).")), QStringLiteral("the bar for fields: a title is shown as it is written"),
          bars->barText(QStringLiteral("barQuestion")));
    const int inTrash = int(w.project()->trash()->children.size());
    if (QPushButton *mine = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("Version of PC")))
        mine->click();
    settle();
    check(w.project()->item(three)->synopsis == QLatin1String("She rings it twice.") && w.project()->trash()->children.size() == inTrash + 1
              && w.project()->trash()->children.last()->synopsis == QLatin1String("She rings it once."),
          QStringLiteral("fields: the version in the project stays, the other words are in the Trash"));
    // the project's settings
    list->setCurrentItem(list->topLevelItem(0));
    check(d->currentId() == QLatin1String("q-section"), QStringLiteral("(the last one)"), d->currentId());
    button("questionSecond")->click();
    settle();
    check(std::any_of(w.project()->statuses.cbegin(), w.project()->statuses.cend(), [](const Status &s) { return s.name == QLatin1String("Far Shore"); }), QStringLiteral("the project's settings: the kept version"),
          d->findChild<QLabel *>(QStringLiteral("questionsNote"))->text() + QLatin1Char('|') + notes.join('|'));
    check(list->topLevelItemCount() == 0 && d->findChild<QLabel *>(QStringLiteral("questionsEmpty"))->isVisible() && !button("questionFirst")->isEnabled() && !button("questionSecond")->isEnabled() && !button("questionBoth")->isEnabled(),
          QStringLiteral("nothing is left, and no button acts"));
    check(QDir(folder + QStringLiteral("/conflicts")).entryList(QDir::Files).isEmpty(), QStringLiteral("... nor a file"), QDir(folder + QStringLiteral("/conflicts")).entryList(QDir::Files).join(','));
    d->close();
    // after it is opened again
    check(w.closeProject() && !w.findChild<ProjectQuestions *>(), QStringLiteral("(closed)"));
    check(w.openProject(folder) && textIn(w.project(), one).contains(QLatin1String("circled over the masts")) && w.project()->item(three)->synopsis == QLatin1String("She rings it twice.")
              && std::any_of(w.project()->statuses.cbegin(), w.project()->statuses.cend(), [](const Status &s) { return s.name == QLatin1String("Far Shore"); }) && snapshotTitles(w.project(), one).size() == 1,
          QStringLiteral("opened again, everything is as it was answered"));
    w.closeProject();
}

// ---------------------------------------------------------------- 2. two devices

struct Dev {
    QString name, dir;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QString deviceId() const { return id->deviceId(); }
};
static std::unique_ptr<Dev> makeDev(const QString &tmp, const QString &name, const QString &address = QStringLiteral("127.0.0.1"))
{
    auto d = std::make_unique<Dev>();
    d->name = name;
    d->dir = tmp + QLatin1Char('/') + name;
    d->id = net::DeviceIdentity::createEphemeral(name);
    Service::Config cfg;
    cfg.dir = d->dir;
    cfg.identity = d->id.get();
    cfg.deviceName = name;
    cfg.address = QHostAddress(address);
    cfg.port = 0;
    cfg.discovery = false;
    cfg.localSocket = false;
    cfg.backupDir = [dir = tmp + QStringLiteral("/backups-") + name] { return dir; };
    cfg.backupKeep = [] { return 3; };
    d->svc = std::make_unique<Service>(cfg);
    QString err;
    if (!d->svc->start(&err))
        std::printf("      service %s: %s\n", qPrintable(name), qPrintable(err));
    return d;
}
static bool pair(Dev &host, Dev &guest, quint16 port = 0)
{
    QString ca, cb;
    QObject ctx;
    bool fh = false, fg = false, okh = false, okg = false;
    QObject::connect(host.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { ca = c; });
    QObject::connect(guest.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { cb = c; });
    QObject::connect(host.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fh = true; okh = ok; });
    QObject::connect(guest.svc.get(), &Service::pairingFinished, &ctx, [&](bool ok, const QString &) { fg = true; okg = ok; });
    if (!host.svc->openPairing())
        return false;
    guest.svc->pairWith(QStringLiteral("127.0.0.1"), port ? port : host.svc->port());
    if (!waitFor([&] { return !ca.isEmpty() && !cb.isEmpty(); }))
        return false;
    host.svc->confirmPairing(ca == cb);
    guest.svc->confirmPairing(ca == cb);
    waitFor([&] { return fh && fg; });
    return okh && okg;
}

// The network between two devices, which can fall silent: nothing is passed on and nothing is closed (a device that sleeps, a Wi-Fi that
// is gone without a word, a tablet whose program Android has put away)
struct Network {
    QTcpServer server;
    QHostAddress host;
    quint16 port = 0;
    bool silent = false;
    void start(const QString &address, quint16 hostPort)
    {
        host = QHostAddress(address);
        port = hostPort;
        server.listen(QHostAddress::LocalHost);
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (QTcpSocket *in = server.nextPendingConnection()) {
                auto *out = new QTcpSocket(in);
                out->connectToHost(host, port);
                const auto pass = [this](QTcpSocket *from, QTcpSocket *to) {
                    if (!silent && to->state() == QAbstractSocket::ConnectedState)
                        to->write(from->readAll());
                };
                QObject::connect(in, &QTcpSocket::readyRead, out, [=] { pass(in, out); });
                QObject::connect(out, &QTcpSocket::readyRead, in, [=] { pass(out, in); });
                QObject::connect(out, &QTcpSocket::connected, in, [=] { pass(in, out); });
                QObject::connect(in, &QTcpSocket::disconnected, out, [=] { if (!silent) out->disconnectFromHost(); });
                QObject::connect(out, &QTcpSocket::disconnected, in, [=] { if (!silent) in->disconnectFromHost(); });
            }
        });
    }
};

// two devices with one project: the program's window is open on one of them, a plain window on the other one
struct Two {
    std::unique_ptr<Dev> H, C;
    Network net; // (used by makeTwo's `through`)
    QString uuid, folderH, folderC, one, two, three, four, part;
    std::unique_ptr<livesync::ServiceControl> control;
    std::unique_ptr<MainWindow> w;
    std::unique_ptr<ServiceClient> farLink;
    std::unique_ptr<Project> far;
    bool onHost = false;
    QString here() const { return onHost ? folderH : folderC; }
    QString there() const { return onHost ? folderC : folderH; }
    Dev &farDev() const { return onHost ? *C : *H; }
    void cut(bool on)
    {
        if (on) {
            put(H->dir + QStringLiteral("/ls-block.txt"), C->deviceId().toUtf8());
            put(C->dir + QStringLiteral("/ls-block.txt"), H->deviceId().toUtf8());
        } else {
            QFile::remove(H->dir + QStringLiteral("/ls-block.txt"));
            QFile::remove(C->dir + QStringLiteral("/ls-block.txt"));
        }
    }
    // the device that joined works alone
    bool isAway() const
    {
        const ClientSession *c = C->svc->clientSession(uuid);
        return c && c->isLoopback();
    }
    bool openFar()
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        farDev().svc->attachWindow(pr.a);
        farLink = std::make_unique<ServiceClient>(pr.b);
        if (!farLink->attach(there(), false).ok)
            return false;
        QString err;
        far = Project::open(there(), &err, farLink->follower());
        farLink->follower()->capture().setListener([c = farLink.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        farLink->follow();
        QObject::connect(farLink.get(), &ServiceClient::eventApplied, farLink.get(), [this](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &) {
            takeIn(far.get(), farLink.get(), own, ops, paths);
        });
        return bool(far);
    }
    void farWrites(const QString &doc, const QString &text)
    {
        QString err;
        far->docs()->text(doc)->setPlainText(text);
        far->save(&err);
    }
    void hereWrites(const QString &doc, const QString &text)
    {
        QString err;
        setText(w->project(), doc, text);
        w->project()->save(&err);
    }
    QByteArray fileH(const QString &doc) const { return readAll(folderH + QStringLiteral("/content/") + doc + QStringLiteral("/text.md")); }
    QByteArray fileC(const QString &doc) const { return readAll(folderC + QStringLiteral("/content/") + doc + QStringLiteral("/text.md")); }
    bool bothHave(const QString &doc, const QByteArray &text) const { return fileH(doc).contains(text) && fileC(doc).contains(text); }
    ~Two()
    {
        w.reset();
        far.reset();
        farLink.reset();
        livesync::setLiveSyncControl(nullptr);
        ui::setInProcessLiveSyncService(nullptr);
    }
};
static std::unique_ptr<Two> makeTwo(const QString &tmp, const QString &name, bool windowOnHost, bool through = false)
{
    auto s = std::make_unique<Two>();
    s->onHost = windowOnHost;
    // (through the network above: the host has an address of its own, so that the other device does not find a way around it)
    s->H = makeDev(tmp, name + QStringLiteral(" Desk"), through ? QStringLiteral("127.0.0.2") : QStringLiteral("127.0.0.1"));
    s->C = makeDev(tmp, name + QStringLiteral(" Tablet"));
    if (through)
        s->net.start(QStringLiteral("127.0.0.2"), s->H->svc->port());
    const quint16 port = through ? s->net.server.serverPort() : s->H->svc->port();
    if (!pair(*s->H, *s->C, port))
        return nullptr;
    QString err;
    {
        auto p = Project::create(tmp + QLatin1Char('/') + name, name, &err);
        const auto make = [&](BinderItem *in, ItemType type, const QString &title, const QString &text) {
            BinderItem *i = p->model()->createItem(in, -1, type, title);
            if (type == ItemType::Text)
                p->docs()->text(i->id)->setPlainText(text);
            return i->id;
        };
        s->one = make(p->draft(), ItemType::Text, QStringLiteral("The Pier"), QStringLiteral("The gulls slept."));
        s->two = make(p->draft(), ItemType::Text, QStringLiteral("The Lamp"), QStringLiteral("Light."));
        s->three = make(p->draft(), ItemType::Text, QStringLiteral("The Bell"), QStringLiteral("Bell."));
        s->four = make(p->draft(), ItemType::Text, QStringLiteral("The Rope"), QStringLiteral("Rope."));
        s->part = make(p->draft(), ItemType::Folder, QStringLiteral("Part Two"), QString());
        p->save(&err);
        s->folderH = p->folderPath();
    }
    s->uuid = s->H->svc->shareProject(s->folderH, &err);
    s->H->svc->setAccess(s->uuid, s->C->deviceId(), Role::Editor);
    s->folderC = s->C->svc->joinProject(s->H->deviceId(), s->uuid, name, QStringLiteral("127.0.0.1"), port, &err);
    if (!waitFor([&] { return s->C->svc->clientSession(s->uuid) && s->C->svc->clientSession(s->uuid)->state() == ClientSession::State::Ready; }, 25000) || !s->openFar())
        return nullptr;
    Dev &mine = windowOnHost ? *s->H : *s->C;
    s->control = std::make_unique<livesync::ServiceControl>(mine.svc.get());
    livesync::setLiveSyncControl(s->control.get());
    ui::setInProcessLiveSyncService(mine.svc.get());
    s->w = std::make_unique<MainWindow>();
    s->w->resize(1300, 820);
    s->w->show();
    settle();
    if (!s->w->openProject(s->here()) || !s->w->project() || !s->w->project()->isFollower() || !s->w->findChild<ProjectQuestions *>())
        return nullptr;
    return s;
}

static void testReturning(const QString &tmp)
{
    std::printf("== two devices: the one with the window was away\n");
    auto s = makeTwo(tmp, QStringLiteral("Away"), false);
    check(bool(s), QStringLiteral("two devices share a project, the program's window is open on the one that joined"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    Project *p = w.project();
    QString err;
    auto *questions = w.findChild<ProjectQuestions *>();
    livesync::LiveSyncBars *bars = w.findChild<livesync::LiveSyncUi *>()->barsWidget();
    BinderTree *tree = w.findChild<BinderPanel *>()->tree();
    QStringList notes;
    QObject::connect(questions, &ProjectQuestions::note, questions, [&](const QString &t, int) { notes << t; });

    QToolButton *button = w.findChild<livesync::LiveSyncUi *>()->button();
    const auto there = [&] { return s->H->svc->statusModel()->project(s->uuid); };
    const auto here = [&] { return s->C->svc->statusModel()->project(s->uuid); };
    check(waitFor([&] { return button->text() == QLatin1String("Everything sent") && there().everythingSent && !there().othersBehind; }), QStringLiteral("connected: \"Everything sent\" on both"), button->text());
    s->cut(true);
    check(waitFor([&] { return s->isAway(); }, 30000), QStringLiteral("the network is gone: the device goes on alone"));
    settle(500);
    check(button->text() == QLatin1String("Not connected") && button->toolTip().contains(QLatin1String("Last active device: Away Desk, seen on ")) && here().lastActiveAt.secsTo(QDateTime::currentDateTime()) < 60,
          QStringLiteral("the button says so, and which device was there last"), button->text() + '|' + button->toolTip());
    check(bars->barText(QStringLiteral("barOffline")).contains(QLatin1String("You can go on writing")) && bars->barText(QStringLiteral("barOffline")).contains(QLatin1String("Last active device: Away Desk, ")), QStringLiteral("... the bar, too"),
          bars->barText(QStringLiteral("barOffline")));
    check(!there().everythingSent && there().lastActiveName == QLatin1String("Away Tablet") && there().participants.size() == 2 && !there().participants.last().online && there().participants.last().lastSeen.isValid(),
          QStringLiteral("the other device names this one, and does not say that everything is sent"),
          QStringLiteral("%1 sent %2 '%3' %4 online %5").arg(there().participants.size()).arg(there().everythingSent).arg(there().lastActiveName, there().lastActiveAt.toString(Qt::ISODate)).arg(there().participants.last().online));
    EditorPane *pane = w.findChild<EditorPane *>();
    show(w, s->one);
    settle();
    check(pane && questions->whyNot().isEmpty() && !p->liveReadOnly(), QStringLiteral("... and its project can be written in"), questions->whyNot());
    s->hereWrites(s->one, QStringLiteral("The gulls circled, says the tablet."));
    s->hereWrites(s->two, QStringLiteral("Light, written on the tablet."));
    p->model()->deletePermanently(p->item(s->four));
    p->model()->moveItems({p->item(s->three)}, p->draft(), 0);
    p->save(&err);
    check(waitFor([&] { return s->fileC(s->one).contains("circled") && s->fileC(s->two).contains("tablet") && !QFileInfo::exists(s->folderC + QStringLiteral("/content/") + s->four + QStringLiteral("/text.md")); }),
          QStringLiteral("two texts, a deletion and a move are saved here"));
    s->farWrites(s->one, QStringLiteral("The gulls flew, says the desk."));
    s->farWrites(s->four, QStringLiteral("Rope, longer now."));
    s->far->model()->moveItems({s->far->item(s->three)}, s->far->item(s->part), 0);
    s->far->save(&err);
    check(waitFor([&] { return s->fileH(s->one).contains("flew") && s->fileH(s->four).contains("longer"); }), QStringLiteral("meanwhile the other device changes one of the texts, the deleted one, and moves the same document elsewhere"));
    check(questions->list().isEmpty() && bars->barText(QStringLiteral("barQuestion")).isEmpty(), QStringLiteral("nobody asks anything yet"));

    s->cut(false);
    check(waitFor([&] { return questions->list().size() == 1 && !s->isAway(); }, 60000), QStringLiteral("they meet: one question"), QString::number(questions->list().size()));
    check(waitFor([&] { return s->bothHave(s->two, "written on the tablet") && s->bothHave(s->four, "longer now"); }, 20000), QStringLiteral("what only one of them changed is on both"),
          QString::fromUtf8(s->fileH(s->two) + '|' + s->fileC(s->four)));
    check(waitFor([&] { return p->item(s->four) && p->item(s->three)->parent == p->item(s->part); }), QStringLiteral("the deleted document that was written on is back, the moved one is where the other device put it"));
    settle(300);
    const QString met = bars->barText(QStringLiteral("barMet"));
    check(met.contains(QLatin1String("Deleted on one device and changed on another one, so it stays in the project: \"The Rope\".")) && met.contains(QLatin1String("\"The Bell\"")), QStringLiteral("... and a bar says both"), met);
    check(waitFor([&] { return textIn(p, s->one).contains(QLatin1String("flew")); }) && s->bothHave(s->one, "flew"), QStringLiteral("in the project stands what was there first"), textIn(p, s->one));
    check(bars->barText(QStringLiteral("barQuestion")).contains(QLatin1String("In the project now: Away Desk, ")) && bars->barText(QStringLiteral("barQuestion")).contains(QLatin1String("Kept until you decide: Away Tablet (this device), "))
              && barButtons(bars, QStringLiteral("barQuestion")) == QStringList({QStringLiteral("Compare"), QStringLiteral("My Version"), QStringLiteral("Other Version"), QStringLiteral("Keep Both")}),
          QStringLiteral("the bar over the text asks for \"My Version\" or \"Other Version\""), bars->barText(QStringLiteral("barQuestion")) + '|' + barButtons(bars, QStringLiteral("barQuestion")).join('|'));
    check(!tree->questionTip(s->one).isEmpty() && tree->questionTip(s->two).isEmpty(), QStringLiteral("the binder marks that document alone"));
    check(questionsIn(s->folderH).size() == 1, QStringLiteral("the other device has the question, too"));
    shot(&w, QStringLiteral("question-devices"));
    if (QPushButton *ok = barButton(bars, QStringLiteral("barMet"), QStringLiteral("OK")))
        ok->click();
    settle(50);
    check(bars->barText(QStringLiteral("barMet")).isEmpty(), QStringLiteral("OK: the note of the meeting goes"));

    // the writer goes on writing in it before the answer
    {
        QTextCursor c(p->docs()->text(s->one));
        c.movePosition(QTextCursor::End);
        c.insertText(QStringLiteral(" Then they slept."));
    }
    if (QPushButton *mine = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("My Version")))
        mine->click();
    check(waitFor([&] { return questions->list().isEmpty() && questionsIn(s->folderH).isEmpty() && s->bothHave(s->one, "circled, says the tablet"); }), QStringLiteral("\"My Version\": it is the text on both devices, and the question is gone on both"),
          notes.join('|'));
    check(waitFor([&] { return textIn(p, s->one).contains(QLatin1String("circled")) && textIn(s->far.get(), s->one).contains(QLatin1String("circled")); }), QStringLiteral("... in the open windows, too"));
    check(waitFor([&] { return snapshotTitles(p, s->one).size() == 1 && snapshotTitles(s->far.get(), s->one).size() == 1; }) && snapshotTitles(p, s->one).first().startsWith(QLatin1String("Version of Away Desk, ")),
          QStringLiteral("the other version is a snapshot on both"), snapshotTitles(p, s->one).join('|') + QLatin1Char('/') + snapshotTitles(s->far.get(), s->one).join('|'));
    if (!snapshots::list(p, s->one).isEmpty()) {
        QTextDocument was;
        snapshots::load(p, snapshots::list(p, s->one).first(), &was);
        check(was.toPlainText() == QLatin1String("The gulls flew, says the desk. Then they slept."), QStringLiteral("... with what was typed before the answer"), was.toPlainText());
    }
    settle(50);
    check(bars->barText(QStringLiteral("barQuestion")).isEmpty() && tree->questionTip(s->one).isEmpty(), QStringLiteral("no bar and no mark any more"));
    check(waitFor([&] { return button->text() == QLatin1String("Everything sent") && there().everythingSent; }) && bars->barText(QStringLiteral("barOffline")).isEmpty(), QStringLiteral("and everything is sent"), button->text());
    w.closeProject();
}

static void testAtHome(const QString &tmp)
{
    std::printf("== two devices: the one without the window was away\n");
    auto s = makeTwo(tmp, QStringLiteral("Home"), true);
    check(bool(s), QStringLiteral("two devices share a project, the program's window is open on the one that shares it"));
    if (!s)
        return;
    MainWindow &w = *s->w;
    Project *p = w.project();
    auto *questions = w.findChild<ProjectQuestions *>();
    livesync::LiveSyncBars *bars = w.findChild<livesync::LiveSyncUi *>()->barsWidget();
    QStringList notes;
    QObject::connect(questions, &ProjectQuestions::note, questions, [&](const QString &t, int) { notes << t; });
    const auto away = [&](const QString &doc, const QString &here, const QString &there) {
        s->cut(true);
        const bool gone = waitFor([&] { return s->isAway(); }, 30000);
        settle(300);
        s->hereWrites(doc, here);
        s->farWrites(doc, there);
        const bool saved = waitFor([&] { return s->fileH(doc).contains(here.section(QLatin1Char('\n'), -1).toUtf8()) && s->fileC(doc).contains(there.section(QLatin1Char('\n'), -1).toUtf8()); });
        s->cut(false);
        return gone && saved && waitFor([&] { return questions->list().size() == 1 && questionsIn(s->folderC).size() == 1 && !s->isAway(); }, 60000);
    };
    show(w, s->one);
    settle();
    check(away(s->one, QStringLiteral("The gulls flew, says the desk."), QStringLiteral("The gulls circled, says the tablet.")), QStringLiteral("both write in the same text; the tablet comes back: the question comes to this window"));
    settle(300);
    check(barButtons(bars, QStringLiteral("barQuestion")) == QStringList({QStringLiteral("Compare"), QStringLiteral("My Version"), QStringLiteral("Other Version"), QStringLiteral("Keep Both")})
              && bars->barText(QStringLiteral("barQuestion")).contains(QLatin1String("In the project now: Home Desk (this device), ")) && bars->barText(QStringLiteral("barQuestion")).contains(QLatin1String("Kept until you decide: Home Tablet, ")),
          QStringLiteral("the bar: this device's version is in the project"), bars->barText(QStringLiteral("barQuestion")));
    if (QPushButton *both = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("Keep Both")))
        both->click();
    BinderItem *copy = nullptr;
    check(waitFor([&] {
              copy = nullptr;
              for (BinderItem *i : std::as_const(p->draft()->children))
                  if (i->title.startsWith(QLatin1String("The Pier (version of Home Tablet, ")))
                      copy = i;
              return copy && questions->list().isEmpty() && questionsIn(s->folderC).isEmpty() && s->bothHave(copy->id, "circled, says the tablet") && s->bothHave(s->one, "flew, says the desk");
          }),
          QStringLiteral("\"Keep Both\": the other version is a document of its own after it, on both devices"), notes.join('|'));
    check(copy && textIn(p, copy->id).contains(QLatin1String("circled")) && copy->parent->children.indexOf(copy) == copy->parent->children.indexOf(p->item(s->one)) + 1, QStringLiteral("... the window shows it there"));

    // change by change
    show(w, s->three);
    check(away(s->three, QStringLiteral("The bell rang twice.\nNobody came."), QStringLiteral("The bell rang once.\nSomebody came.")), QStringLiteral("a question about another text"));
    settle(300);
    if (QPushButton *compare = barButton(bars, QStringLiteral("barQuestion"), QStringLiteral("Compare")))
        compare->click();
    settle(200);
    auto *d = w.findChild<QuestionsDialog *>();
    bool shown = false, moved = false;
    QTimer::singleShot(300, &w, [&] {
        auto *merge = qobject_cast<CompareDialog *>(QApplication::activeModalWidget());
        if (!merge)
            return;
        merge->setStepByStep(true);
        shown = merge->direction() == compare::Direction::IntoProject && merge->result().version && merge->result().pairs.size() == 1;
        const QPair<int, int> first = merge->currentStep();
        shot(merge, QStringLiteral("question-merge"));
        merge->take(false); // (rang once: no)
        moved = merge->currentStep() != first;
        merge->take(true);  // (somebody: yes)
        if (auto *transfer = merge->findChild<QPushButton *>(QStringLiteral("compareTransfer")); transfer && transfer->isEnabled())
            transfer->click();
        merge->close();
    });
    if (d)
        d->findChild<QPushButton *>(QStringLiteral("questionMerge"))->click();
    settle(500);
    check(shown && moved, QStringLiteral("\"Take Over Single Changes...\" shows them one after the other"));
    check(textIn(p, s->three) == QLatin1String("The bell rang twice.\nSomebody came.") && questions->list().size() == 1, QStringLiteral("... what was taken over is in the text, and the question stays until it is answered"), textIn(p, s->three));
    if (d) {
        d->findChild<QPushButton *>(QStringLiteral("questionFirst"))->click();
        check(waitFor([&] { return s->bothHave(s->three, "The bell rang twice.") && s->bothHave(s->three, "Somebody came.") && questionsIn(s->folderC).isEmpty() && questions->list().isEmpty(); }), QStringLiteral("then \"My Version\": both devices have the text made of both"),
              QString::fromUtf8(s->fileC(s->three)) + notes.join('|'));
        d->close();
    }

    // the same question is answered on both devices while they are not connected, each in its own way
    show(w, s->two);
    check(away(s->two, QStringLiteral("Light on the desk."), QStringLiteral("Light on the tablet.")), QStringLiteral("a second question"));
    s->cut(true);
    check(waitFor([&] { return s->isAway(); }, 30000), QStringLiteral("... and the network is gone again before it is answered"));
    settle(500);
    const QString id = questions->list().value(0).id;
    QString why;
    check(questions->answer(id, Keep::Standing, &why) && waitFor([&] { return questionsIn(s->folderH).isEmpty(); }), QStringLiteral("this device answers \"My Version\""), why);
    AnswerTexts texts;
    texts.kept = QStringLiteral("Version of Home Desk, before");
    texts.copy = QStringLiteral("copy");
    bool later = false;
    check(s->C->svc->answerQuestion(s->uuid, id, Keep::Other, texts, &why, &later) && waitFor([&] { return questionsIn(s->folderC).isEmpty() && s->fileC(s->two).contains("on the tablet"); }),
          QStringLiteral("... the tablet its own"), why);
    s->cut(false);
    check(waitFor([&] { return !s->isAway() && s->fileH(s->two) == s->fileC(s->two) && s->C->svc->clientSession(s->uuid)->state() == ClientSession::State::Ready; }, 60000), QStringLiteral("they meet: the text is the same on both"));
    settle(1500);
    const QByteArray stands = s->fileH(s->two);
    QString all = QString::fromUtf8(stands);
    for (const Snapshot &snap : snapshots::list(p, s->two)) {
        QTextDocument was;
        snapshots::load(p, snap, &was);
        all += QStringLiteral(" / ") + was.toPlainText();
    }
    for (const Conflict &q : questions->list()) {
        QByteArray other;
        readOther(s->folderH, q, &other);
        all += QStringLiteral(" ? ") + QString::fromUtf8(other);
    }
    check(all.contains(QLatin1String("Light on the desk.")) && all.contains(QLatin1String("Light on the tablet.")), QStringLiteral("both versions are still there"), all);
    std::printf("      %s; %d question(s); %s\n", qPrintable(all), int(questions->list().size()), qPrintable(notes.join('|')));
    check(questions->list().size() == questionsIn(s->folderC).size(), QStringLiteral("both devices have the same questions"));
    w.closeProject();
}

// The connection falls silent without being closed. Found on 2026-12-26 with the network above: after 70 s the device that had joined
// still took itself for connected.
static void testSilentNetwork(const QString &tmp)
{
    std::printf("== two devices: the network between them falls silent\n");
    auto s = makeTwo(tmp, QStringLiteral("Silent"), false, true);
    check(bool(s), QStringLiteral("two devices share a project through a network that can fall silent"));
    if (!s)
        return;
    s->hereWrites(s->two, QStringLiteral("Light before the silence."));
    check(waitFor([&] { return s->bothHave(s->two, "Light before the silence."); }), QStringLiteral("a change goes to the other device"));
    settle(1000);
    s->net.silent = true;
    QElapsedTimer t;
    t.start();
    s->hereWrites(s->three, QStringLiteral("Bell in the silence."));
    check(waitFor([&] { return s->isAway(); }, 40000), QStringLiteral("the device notices that nobody answers, and goes on alone"));
    std::printf("      alone after %.1f s\n", t.elapsed() / 1000.0);
    check(waitFor([&] { return s->H->svc->hostSession(s->uuid) && s->H->svc->hostSession(s->uuid)->joinedPeers().size() == 1; }, 20000),
          QStringLiteral("the host does not take the silent device for connected either"));
    s->hereWrites(s->two, QStringLiteral("Light, written alone."));
    s->farWrites(s->four, QStringLiteral("Rope, written at home."));
    s->net.silent = false;
    check(waitFor([&] { return !s->isAway() && s->bothHave(s->two, "Light, written alone.") && s->bothHave(s->three, "Bell in the silence.") && s->bothHave(s->four, "Rope, written at home."); }, 60000),
          QStringLiteral("they meet again, and both devices have what was written on either"));
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program, 0xC0000409)
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_LS_BLOCK", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_WELCOME", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    inGerman = argc > 2 && qstrcmp(argv[2], "german") == 0;
    if (inGerman)
        qputenv("QB_LANGUAGE", "de");
    QApplication app(argc, argv);
    // (Windows 0.111.0) the look of the program, for the pictures: without this they had Windows 11's own controls (main.cpp)
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    theme::apply();
    if (inGerman)
        language::install();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::tempPath();
    QDir().mkpath(outDir);
    QTemporaryDir tmpDir;
    const QString tmp = tmpDir.path();
    if (inGerman) {
        testAlone(tmp + QStringLiteral("/german"));
        std::fflush(stdout);
        return failures;
    }
    const QString only = qEnvironmentVariable("QB_V0111Q_PART");
    auto want = [&](const char *n) { return only.isEmpty() || only == QLatin1String(n); };
    if (want("alone")) {
        testAlone(tmp + QStringLiteral("/alone"));
        std::printf("== in German\n");
        std::fflush(stdout);
        QProcess german;
        german.setProcessChannelMode(QProcess::ForwardedChannels);
        german.start(QCoreApplication::applicationFilePath(), {outDir, QStringLiteral("german")});
        check(german.waitForFinished(120000) && german.exitStatus() == QProcess::NormalExit && german.exitCode() == 0, QStringLiteral("the bar and the window in German"), german.errorString());
    }
    if (want("devices")) {
        if (net::DeviceIdentity::available()) {
            testReturning(tmp + QStringLiteral("/returning"));
            testAtHome(tmp + QStringLiteral("/home"));
            testSilentNetwork(tmp + QStringLiteral("/silent"));
        } else {
            check(true, QStringLiteral("(this build has no Botan TLS: skipped)"));
        }
    }
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures);
    return failures > 100 ? 100 : failures;
}
