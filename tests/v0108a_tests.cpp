// The functions of 0.108.0 (rc9) (xvfb-run -a ./qb_v0108a_tests /tmp/shots; exit code = number of failed checks):
//   - 363: the project search's Previous Hit and Next Hit (the results header, F3 and Shift+F3): each hit opens its document
//     at the found place, the found text marked stronger than the other matches; at the end of the list it goes on from the
//     other end
//   - 364: the auto-map: a board that shows the binder below its item and follows it (new, moved, renamed, deleted documents)
//   - 365: a note linked to a binder item shows the item's title, label color and icon and follows them
//   - 366: story logic: events with AND, OR, XOR or NOT over their inputs, inputs ticked by hand on the board, a reached
//     event marked and itself the input of further events
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MindMap.h"
#include "core/Project.h"
#include "core/ProjectTypes.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/MindMapController.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QIcon>
#include <QImage>
#include <QListWidget>
#include <QPainter>
#include <QUndoStack>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <cstdio>
#include <functional>

using namespace qb;

static int failures = 0;
static QString outDir;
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
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}

// ------------------------------------------------------------------ 363
// where the pane stands: the title of the document shown, the hit's place and text
struct Spot {
    QString title;
    int at = -1;
    QString hit;
};
// the editor pane shown (the window is not split here)
static EditorPane *shownPane(MainWindow &w)
{
    for (EditorPane *p : w.findChildren<EditorPane *>())
        if (p->isVisible())
            return p;
    return nullptr;
}
static Spot spot(MainWindow &w)
{
    Spot s;
    EditorPane *pane = shownPane(w);
    TextEditor *e = pane ? pane->currentEditor() : nullptr;
    if (pane && pane->items().size() == 1)
        s.title = pane->items().first()->title;
    if (e && e->hasCurrentHit()) {
        s.at = e->textCursor().selectionStart();
        s.hit = e->currentHitText();
    }
    return s;
}
static QString show(const Spot &s) { return QStringLiteral("%1 @%2 \"%3\"").arg(s.title).arg(s.at).arg(s.hit); }

static void searchHits(const QString &tmp)
{
    std::printf("== 363: through the hits of a project search\n");
    QString err;
    auto p = Project::create(tmp + QStringLiteral("/search"), QStringLiteral("Search Suite"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return;
    }
    BinderItem *one = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("One"));
    BinderItem *two = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Two"));
    BinderItem *three = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Three"));
    p->docs()->text(one->id)->setPlainText(QStringLiteral("The lantern was bright. Another lantern hung by the door."));
    p->docs()->text(two->id)->setPlainText(QStringLiteral("Nothing to find in this one."));
    p->docs()->text(three->id)->setPlainText(QStringLiteral("At dawn a lantern went out."));
    p->save(&err);
    const QString path = p->displayFile();
    p.reset();

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    settle(400);
    if (!w.openProject(path)) {
        check(false, QStringLiteral("(the project opens)"));
        return;
    }
    settle(600);
    auto *binder = w.findChild<BinderPanel *>();
    SearchQuery q;
    q.text = QStringLiteral("lantern");
    binder->showSearch(false);
    binder->runSearch(q);
    settle(400);
    QListWidget *list = binder->resultsList();
    check(binder->showsSearchResults() && list && list->count() == 2,
          QStringLiteral("the search finds the two documents with \"lantern\""), QString::number(list ? list->count() : -1));
    auto *prev = binder->findChild<QToolButton *>(QStringLiteral("searchHitPrev"));
    auto *next = binder->findChild<QToolButton *>(QStringLiteral("searchHitNext"));
    check(prev && next && prev->isVisible() && next->isVisible(), QStringLiteral("the results header has Previous Hit and Next Hit"));
    if (!prev || !next)
        return;

    QTest::mouseClick(next, Qt::LeftButton);
    settle(400);
    Spot s = spot(w);
    check(s.title == QLatin1String("One") && s.at == 4 && s.hit == QLatin1String("lantern"),
          QStringLiteral("Next Hit: the first result opens at its first hit, the found text marked"), show(s));
    shot(&w, QStringLiteral("363-first-hit"));
    QTest::mouseClick(next, Qt::LeftButton);
    settle(300);
    s = spot(w);
    check(s.title == QLatin1String("One") && s.at == 32 && s.hit == QLatin1String("lantern"),
          QStringLiteral("Next Hit again: the second hit of the same document"), show(s));
    QTest::mouseClick(next, Qt::LeftButton);
    settle(400);
    s = spot(w);
    check(s.title == QLatin1String("Three") && s.at == 10 && s.hit == QLatin1String("lantern"),
          QStringLiteral("Next Hit at the document's last hit: the next result opens at its hit (the one without a hit is not a result)"),
          show(s));
    check(list->currentRow() == 1, QStringLiteral("... and the list of results follows"), QString::number(list->currentRow()));
    QTest::mouseClick(next, Qt::LeftButton);
    settle(400);
    s = spot(w);
    check(s.title == QLatin1String("One") && s.at == 4, QStringLiteral("after the last hit of the last result: on from the first"), show(s));
    QTest::mouseClick(prev, Qt::LeftButton);
    settle(400);
    s = spot(w);
    check(s.title == QLatin1String("Three") && s.at == 10, QStringLiteral("Previous Hit before the first: the last result's last hit"),
          show(s));
    QTest::mouseClick(prev, Qt::LeftButton);
    settle(400);
    s = spot(w);
    check(s.title == QLatin1String("One") && s.at == 32,
          QStringLiteral("Previous Hit at a document's first hit: the result before opens at its last hit"), show(s));

    // F3 and Shift+F3 do the same while the editor's find bar is closed
    QAction *findNext = w.findChild<QAction *>(QStringLiteral("findNext"));
    QAction *findPrev = w.findChild<QAction *>(QStringLiteral("findPrev"));
    if (findNext && findPrev) {
        findNext->trigger();
        settle(400);
        s = spot(w);
        check(s.title == QLatin1String("Three") && s.at == 10, QStringLiteral("F3 (Find Next): the next hit of the search"), show(s));
        findPrev->trigger();
        settle(400);
        s = spot(w);
        check(s.title == QLatin1String("One") && s.at == 32, QStringLiteral("Shift+F3 (Find Previous): the hit before"), show(s));
    } else {
        check(false, QStringLiteral("(Find Next and Find Previous are there)"));
    }
    // the hit is marked stronger than the other matches: its color is the full one
    {
        TextEditor *e = shownPane(w)->currentEditor();
        int strong = 0, soft = 0;
        const QColor full = theme::color(theme::Role::SearchHit);
        for (const QTextEdit::ExtraSelection &x : e->extraSelections()) {
            const QColor c = x.format.background().color();
            if (c.rgb() == full.rgb() && c.alpha() == 255 && x.cursor.selectionStart() == 32)
                ++strong;
            else if (c.rgb() == full.rgb() && c.alpha() < 255)
                ++soft;
        }
        check(strong == 1 && soft == 2, QStringLiteral("the current hit in the full color, the other matches lighter"),
              QStringLiteral("strong %1, soft %2").arg(strong).arg(soft));
    }
    shot(&w, QStringLiteral("363-back"));
    binder->hideSearch();
    settle(200);
    check(!binder->showsSearchResults(), QStringLiteral("(the search closes)"));
    w.close();
}


// ------------------------------------------------------------------ 366 (the board model)
using mindmap::Board;
using mindmap::Logic;
using mindmap::Note;

static int addNote(Board &b, const QString &text, Logic logic = Logic::None, double x = 0)
{
    Note n;
    n.id = b.nextId();
    n.text = text;
    n.pos = QPointF(x, 40 * b.notes.size());
    n.logic = logic;
    b.notes << n;
    return n.id;
}

static void logicModel()
{
    std::printf("== 366: story logic in the board\n");
    Board b;
    const int a = addNote(b, QStringLiteral("file1"));
    const int c = addNote(b, QStringLiteral("file2"));
    const int e = addNote(b, QStringLiteral("He can now break out of the prison"), Logic::And, 300);
    b.connect(a, e, true);
    b.connect(c, e, true);
    check(b.isLogicInput(a) && b.isLogicInput(c) && !b.isLogicInput(e) && b.inputsOf(e) == QList<int>({a, c}),
          QStringLiteral("the notes pointing at an event are its inputs (the event is none)"));
    check(!b.isReached(e), QStringLiteral("AND: no input ticked, not reached"));
    b.note(a)->ticked = true;
    check(!b.isReached(e), QStringLiteral("AND: one of two ticked, not reached"));
    b.note(c)->ticked = true;
    check(b.isReached(e), QStringLiteral("AND: both ticked, reached"));
    b.note(e)->logic = Logic::Xor;
    check(!b.isReached(e), QStringLiteral("XOR: both ticked, not reached"));
    b.note(c)->ticked = false;
    check(b.isReached(e), QStringLiteral("XOR: exactly one ticked, reached"));
    b.note(e)->logic = Logic::Or;
    check(b.isReached(e), QStringLiteral("OR: one ticked, reached"));
    b.note(a)->ticked = false;
    check(!b.isReached(e), QStringLiteral("OR: none ticked, not reached"));
    b.note(e)->logic = Logic::Not;
    check(b.isReached(e), QStringLiteral("NOT: none ticked, reached"));
    b.note(a)->ticked = true;
    check(!b.isReached(e), QStringLiteral("NOT: one ticked, not reached"));
    // a reached event feeds the next one
    b.note(e)->logic = Logic::And;
    b.note(c)->ticked = true;
    const int f = addNote(b, QStringLiteral("The chase"), Logic::Or, 600);
    b.connect(e, f, true);
    check(b.isReached(e) && b.isReached(f) && !b.isLogicInput(e), QStringLiteral("a reached event is the input of the next event"));
    b.note(c)->ticked = false;
    check(!b.isReached(f), QStringLiteral("... and the next one follows when the first is no longer reached"));
    // no inputs, two heads, circles, a plain note
    const int lone = addNote(b, QStringLiteral("alone"), Logic::Not);
    check(!b.isReached(lone), QStringLiteral("an event without inputs is never reached (NOT included)"));
    const int both = addNote(b, QStringLiteral("both ways"));
    b.connect(both, f, true, true);
    check(!b.isLogicInput(both) && !b.inputsOf(f).contains(both), QStringLiteral("a line with heads at both ends is no input"));
    const int plain = addNote(b, QStringLiteral("plain"));
    b.connect(plain, a, true);
    check(!b.isLogicInput(plain), QStringLiteral("a note pointing at a note without a function is no input"));
    const int c1 = addNote(b, QStringLiteral("circle 1"), Logic::Or);
    const int c2 = addNote(b, QStringLiteral("circle 2"), Logic::Or);
    const int c3 = addNote(b, QStringLiteral("circle 3"), Logic::Or);
    b.connect(c1, c2, true);
    b.connect(c2, c3, true);
    b.connect(c3, c1, true);
    QElapsedTimer t;
    t.start();
    const bool r1 = b.isReached(c1), r2 = b.isReached(c2) || b.isReached(c3);
    check(!r1 && !r2 && t.elapsed() < 1000, QStringLiteral("events that wait for each other: not reached, and no endless loop"));
    // stored and read back
    b.note(a)->ticked = true;
    Board back;
    check(back.fromXml(b.toXml()) && back.note(e)->logic == Logic::And && back.note(f)->logic == Logic::Or &&
              back.note(lone)->logic == Logic::Not && back.note(a)->ticked && !back.note(c)->ticked && back.isReached(e) == b.isReached(e),
          QStringLiteral("functions and ticks are kept in the board's file"));
    check(Board::logicName(Logic::Xor) == QLatin1String("XOR") && Board::logicName(Logic::None).isEmpty(),
          QStringLiteral("(the functions' names on the board)"));
}

// ------------------------------------------------------------------ 364, 365 (the board model)
static int noteOf(const Board &b, const QString &item)
{
    for (const Note &n : b.notes)
        if (n.item == item)
            return n.id;
    return 0;
}

static void autoMapModel()
{
    std::printf("== 364, 365: linked notes and the auto-map in the board\n");
    Board b;
    // 365: the title follows; the text after it stays
    Note n;
    n.id = b.nextId();
    n.item = QStringLiteral("A1");
    n.text = QStringLiteral("Old\nThe synopsis");
    mindmap::TextRange link;
    link.length = 3;
    link.link = Board::itemLink(n.item);
    mindmap::TextRange italic;
    italic.start = 4;
    italic.length = 3;
    italic.italic = true;
    n.ranges = {link, italic};
    b.notes << n;
    check(b.setLinkedTitle(n.id, QStringLiteral("The New Title")) && b.note(n.id)->text == QLatin1String("The New Title\nThe synopsis") &&
              b.note(n.id)->ranges[0].length == 13 && b.note(n.id)->ranges[1].start == 14,
          QStringLiteral("365: a linked note takes its item's new title; the text after it and its formatting stay"));
    check(!b.setLinkedTitle(n.id, QStringLiteral("The New Title")), QStringLiteral("365: the same title: no change"));
    // a note made from a binder document before 0.108.0 is linked when read
    Board old;
    Note o;
    o.id = 1;
    o.text = QStringLiteral("Chapter");
    mindmap::TextRange ol;
    ol.length = 7;
    ol.link = QStringLiteral("qb://OLD-ID");
    o.ranges = {ol};
    old.notes << o;
    Board read;
    read.fromXml(old.toXml());
    check(read.note(1) && read.note(1)->item == QLatin1String("OLD-ID"),
          QStringLiteral("365: a note of an older board with a document's title linked at its start is linked to it"));

    // 364
    Board m;
    const int own = addNote(m, QStringLiteral("my own note"));
    Note model;
    model.width = 150;
    QList<Board::MapEntry> entries = {{QStringLiteral("R"), QString(), QStringLiteral("Draft")},
                                      {QStringLiteral("A"), QStringLiteral("R"), QStringLiteral("Act One")},
                                      {QStringLiteral("A1"), QStringLiteral("A"), QStringLiteral("Scene One")},
                                      {QStringLiteral("B"), QStringLiteral("R"), QStringLiteral("Act Two")}};
    check(m.updateAutoMap(entries, model) && m.autoNotes().size() == 4, QStringLiteral("364: the auto-map makes a note per entry"));
    const int r = noteOf(m, QStringLiteral("R")), na = noteOf(m, QStringLiteral("A")), na1 = noteOf(m, QStringLiteral("A1")),
              nb = noteOf(m, QStringLiteral("B"));
    check(m.isConnected(r, na) && m.isConnected(r, nb) && m.isConnected(na, na1) && !m.isConnected(r, na1) && !m.pointsTo(r, na),
          QStringLiteral("364: each note is joined to its parent's by a line without arrows"));
    check(m.note(na)->pos.x() > m.note(r)->pos.x() && m.note(na1)->pos.x() > m.note(na)->pos.x() &&
              m.note(nb)->pos.y() > m.note(na)->pos.y() && m.note(r)->pos.y() > m.rectOf(own).bottom(),
          QStringLiteral("364: laid out from left to right, in binder order, below what was on the board"));
    check(m.note(na1)->text == QLatin1String("Scene One") && m.note(na1)->ranges.size() == 1 &&
              m.note(na1)->ranges[0].link == QLatin1String("qb://A1"),
          QStringLiteral("364: each note carries its document's title, linked to it"));
    check(!m.updateAutoMap(entries, model), QStringLiteral("364: nothing changed in the binder: nothing changes"));
    // the writer's line from their own note to an auto-map note
    m.connect(own, na1, true);
    // new
    entries.append({QStringLiteral("B1"), QStringLiteral("B"), QStringLiteral("Scene Two")});
    m.updateAutoMap(entries, model);
    const int nb1 = noteOf(m, QStringLiteral("B1"));
    check(nb1 && m.isConnected(nb, nb1) && m.note(nb1)->pos.x() > m.note(nb)->pos.x(),
          QStringLiteral("364: a new document appears next to its parent's note, joined to it"));
    // moved (with what is below it)
    const QPointF a1Before = m.note(na1)->pos;
    entries[2].parent = QStringLiteral("B");
    m.updateAutoMap(entries, model);
    check(!m.isConnected(na, na1) && m.isConnected(nb, na1) && m.note(na1)->pos != a1Before && m.note(na1)->autoParent == QLatin1String("B"),
          QStringLiteral("364: a moved document's note moves to its new parent, its line with it"));
    check(m.isConnected(own, na1) && m.pointsTo(own, na1), QStringLiteral("364: the writer's own line to it stays"));
    // renamed
    entries[1].title = QStringLiteral("The First Act");
    m.updateAutoMap(entries, model);
    check(m.note(na)->text == QLatin1String("The First Act"), QStringLiteral("364: a renamed document's note takes the new title"));
    // deleted
    entries.removeAt(4);
    entries.removeAt(3);
    const QList<Board::MapEntry> keep = entries;
    m.updateAutoMap(keep, model);
    check(!m.note(nb) && !m.note(nb1) && m.note(own) && m.autoNotes().size() == 3,
          QStringLiteral("364: deleted documents' notes go; the writer's note stays"));
    // stored
    m.settings.autoMap = true;
    m.note(na)->logic = Logic::Or;
    Board back;
    back.fromXml(m.toXml());
    check(back.settings.autoMap && back.autoNotes().size() == 3 && back.note(na1)->autoParent == QLatin1String("B") &&
              back.note(na)->item == QLatin1String("A") && back.note(na)->logic == Logic::Or && !back.note(own)->autoNode,
          QStringLiteral("364: the auto-map and its notes (with their functions, 366) are kept in the board's file"));
}

// ------------------------------------------------------------------ 364 to 366 (the board in the program)
static void boardInProgram(const QString &tmp)
{
    std::printf("== 364 to 366: the board in the program\n");
    QString err;
    auto p = Project::create(tmp + QStringLiteral("/maps"), QStringLiteral("Map Suite"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return;
    }
    BinderModel *model = p->model();
    BinderItem *part = model->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Part One"));
    BinderItem *s1 = model->createItem(part, -1, ItemType::Text, QStringLiteral("Scene One"));
    BinderItem *s2 = model->createItem(part, -1, ItemType::Text, QStringLiteral("Scene Two"));
    BinderItem *lone = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("A Lone Scene"));
    p->save(&err);
    QWidget host;
    host.resize(400, 300);
    host.show();
    MindMapDoc *doc = mindmaps::docFor(p.get(), part->id);
    MindMapWindow *mw = doc ? MindMapWindow::open(doc, &host) : nullptr;
    settle(500);
    if (!mw) {
        check(false, QStringLiteral("(the mind map window opens)"));
        return;
    }
    mw->resize(1100, 760);
    MindMapController *ctl = mw->controller();
    MindMapView *view = mw->view();
    MindMapScene *scene = doc->scene();
    Board &b = doc->board;
    ctl->updateActions();
    QAction *am = ctl->action(QStringLiteral("mm_autoMap"));
    check(am && am->isEnabled() && !am->isChecked(), QStringLiteral("364: Notes > Auto-Map of the Binder can be switched on for a folder"));
    {
        MindMapDoc *loneDoc = mindmaps::docFor(p.get(), lone->id);
        check(loneDoc && !loneDoc->canAutoMap(), QStringLiteral("364: ... and not for a document with nothing below it"));
    }
    am->trigger();
    settle(300);
    check(b.settings.autoMap && b.autoNotes().size() == 3 && noteOf(b, part->id) && noteOf(b, s1->id) && noteOf(b, s2->id),
          QStringLiteral("364: switched on: a note for the folder and each document below it"));
    ctl->updateActions();
    check(am->isChecked(), QStringLiteral("364: ... and the command is checked"));
    // new
    BinderItem *s3 = model->createItem(part, -1, ItemType::Text, QStringLiteral("Scene Three"));
    settle(500);
    check(noteOf(b, s3->id) && b.isConnected(noteOf(b, part->id), noteOf(b, s3->id)),
          QStringLiteral("364: a document made in the binder appears on the board at once"));
    // renamed
    model->setData(model->indexFor(s1), QStringLiteral("The Opening"), Qt::EditRole);
    settle(500);
    check(b.note(noteOf(b, s1->id)) && b.note(noteOf(b, s1->id))->text == QLatin1String("The Opening"),
          QStringLiteral("364, 365: a renamed document: its note takes the new name"));
    // moved
    BinderItem *sub = model->createItem(part, -1, ItemType::Folder, QStringLiteral("Flashbacks"));
    settle(400);
    model->moveItems({s2}, sub, -1);
    settle(500);
    check(b.isConnected(noteOf(b, sub->id), noteOf(b, s2->id)) && !b.isConnected(noteOf(b, part->id), noteOf(b, s2->id)),
          QStringLiteral("364: a document moved in the binder: its note moves to the new parent"));
    // deleted
    model->moveToTrash({s3});
    settle(500);
    check(!noteOf(b, s3->id) && b.autoNotes().size() == 4, QStringLiteral("364: a document moved to the Trash: its note goes"));
    shot(mw, QStringLiteral("364-auto-map"));

    // 365: the label color and the icon
    const Label *red = nullptr;
    for (const Label &l : p->labels)
        if (l.color.isValid() && !red)
            red = &l;
    if (red) {
        model->setData(model->indexFor(s1, BinderModel::ColLabel), red->id, Qt::EditRole);
        settle(500);
        const int id = noteOf(b, s1->id);
        const QRectF r = b.rectOf(id);
        QImage img(QSize(int(r.width()) + 40, int(r.height()) + 40), QImage::Format_ARGB32);
        img.fill(Qt::white);
        {
            QPainter pt(&img);
            scene->render(&pt, QRectF(img.rect()), r.adjusted(-20, -20, 20, 20), false, true);
        }
        const QColor at = img.pixelColor(20 + 2, 20 + int(r.height() / 2));
        check(qAbs(at.red() - red->color.red()) < 12 && qAbs(at.green() - red->color.green()) < 12 && qAbs(at.blue() - red->color.blue()) < 12,
              QStringLiteral("365: a linked note shows its document's label color at its left edge"),
              QStringLiteral("%1 instead of %2").arg(at.name(), red->color.name()));
        check(scene->linkedIconPlace(*b.note(id)) == int(mindmap::IconPos::TopLeft),
              QStringLiteral("365: ... and its icon at the top left corner (the note's own icons keep their places)"));
        b.note(id)->icons.insert(int(mindmap::IconPos::TopLeft), QStringLiteral("qb-flag-red"));
        check(scene->linkedIconPlace(*b.note(id)) == int(mindmap::IconPos::TopRight), QStringLiteral("365: ... else at the next free corner"));
        b.note(id)->icons.clear();
    } else {
        check(false, QStringLiteral("(the project has a label with a color)"));
    }

    // 366 on the board: an event fed by two documents' notes
    const int in1 = noteOf(b, s1->id), in2 = noteOf(b, s2->id);
    int ev = 0;
    doc->change(QStringLiteral("test"), [&] {
        Note e;
        e.id = ev = b.nextId();
        e.text = QStringLiteral("He can break out");
        e.pos = b.rectOf(in1).topRight() + QPointF(260, 0);
        b.notes << e;
        b.connect(in1, ev, true);
        b.connect(in2, ev, true);
    });
    settle(200);
    scene->selectIds({ev});
    ctl->updateActions();
    check(ctl->action(QStringLiteral("mm_logic0"))->isChecked() && ctl->action(QStringLiteral("mm_logic1"))->isEnabled() &&
              !ctl->action(QStringLiteral("mm_tick"))->isEnabled(),
          QStringLiteral("366: Notes > Story Logic: a selected note without a function (no input: Ticked is off)"));
    ctl->action(QStringLiteral("mm_logic1"))->trigger();
    settle(200);
    check(b.note(ev)->logic == Logic::And && scene->isLogicInput(in1) && scene->isLogicInput(in2) && !scene->isReached(ev),
          QStringLiteral("366: AND chosen: the two notes pointing at it are its inputs; not reached"));
    // a click on an input's tick box
    const QRectF box = scene->tickBox(in1, scene->noteItem(in1)->frame());
    const QPointF boxScene = scene->noteItem(in1)->mapToScene(box.center());
    view->centerOn(boxScene);
    settle(200);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->mapFromScene(boxScene));
    settle(200);
    check(b.note(in1)->ticked && !scene->isReached(ev), QStringLiteral("366: a click on the tick box ticks the input"));
    scene->selectIds({in2});
    ctl->updateActions();
    check(ctl->action(QStringLiteral("mm_tick"))->isEnabled() && !ctl->action(QStringLiteral("mm_tick"))->isChecked(),
          QStringLiteral("366: Notes > Story Logic > Ticked for a selected input"));
    ctl->action(QStringLiteral("mm_tick"))->trigger();
    settle(200);
    check(b.note(in2)->ticked && scene->isReached(ev), QStringLiteral("366: both inputs ticked: the event is reached"));
    shot(mw, QStringLiteral("366-reached"));
    doc->undoStack()->undo();
    settle(300);
    check(!b.note(in2)->ticked && !scene->isReached(ev), QStringLiteral("366: Undo takes the tick back"));
    doc->undoStack()->redo();
    settle(300);
    scene->selectIds({ev});
    ctl->action(QStringLiteral("mm_logic3"))->trigger();
    settle(200);
    check(b.note(ev)->logic == Logic::Xor && !scene->isReached(ev), QStringLiteral("366: XOR with both ticked: not reached"));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->mapFromScene(boxScene));
    settle(200);
    check(!b.note(in1)->ticked && scene->isReached(ev), QStringLiteral("366: a second click unticks: exactly one, reached"));

    // 364: switched off, the notes stay the writer's
    ctl->updateActions();
    am->trigger();
    settle(300);
    check(!b.settings.autoMap && b.autoNotes().isEmpty() && noteOf(b, s1->id), QStringLiteral("364: switched off: the notes stay as the writer's"));
    doc->undoStack()->undo();
    settle(300);
    check(b.settings.autoMap && b.autoNotes().size() == 4, QStringLiteral("364: Undo switches it on again"));
    mw->close();
    settle(200);
    mindmaps::closeAll(p.get());
}

// 0.109.0 (the audit of 2026-12-18, item 383): a board keeps what it does not know (a newer version's elements and marks) and
// writes it back; a project whose boards use linked notes, the auto-map or story logic says that it needs 0.108.0, so that an
// older version warns before it opens it
static void keptElements(const QString &tmp)
{
    std::printf("== 383: what a board does not know is kept; the project names the version it needs\n");
    Board b;
    const int a = addNote(b, QStringLiteral("An input"));
    const int e = addNote(b, QStringLiteral("An event"), Logic::And, 300);
    b.connect(a, e, true);
    QByteArray xml = b.toXml();
    xml.replace("</ScappleDocument>", "<FutureBoardPart x=\"1\"><Inner>kept text</Inner></FutureBoardPart></ScappleDocument>");
    xml.replace("</UISettings>", "<FutureUiPart>u</FutureUiPart></UISettings>");
    xml.replace("<QuillbinderNote ", "<QuillbinderNote Future=\"9\" ");
    const qsizetype note = xml.indexOf("</Note>");
    xml.insert(note, "<FutureNotePart k=\"v\"/>");
    Board c;
    QString err;
    const bool read = c.fromXml(xml, &err);
    const QByteArray again = c.toXml();
    Board d;
    d.fromXml(again, &err);
    const QByteArray third = d.toXml();
    check(read && again.contains("<FutureBoardPart x=\"1\">") && again.contains("<Inner>kept text</Inner>")
              && again.contains("<FutureUiPart>u</FutureUiPart>") && again.contains("<FutureNotePart k=\"v\"/>")
              && again.contains("Future=\"9\"") && third.count("FutureBoardPart") == again.count("FutureBoardPart")
              && third.count("FutureNotePart") == 1,
          QStringLiteral("383: elements and marks a board does not know are written back unchanged, once"), QString::fromUtf8(again.right(400)));
    Board plain;
    addNote(plain, QStringLiteral("A note"));
    check(b.neededVersion() == QLatin1String("0.108.0") && plain.neededVersion().isEmpty()
              && mindmap::neededVersionOf(b.toXml()) == QLatin1String("0.108.0") && mindmap::neededVersionOf(plain.toXml()).isEmpty(),
          QStringLiteral("383: a board with story logic needs 0.108.0, a plain one no version"));
    // a project of 0.108.0 rc9: a board with story logic, the project file without the version it needs
    auto p = Project::create(tmp + QStringLiteral("/needs"), QStringLiteral("Needs Suite"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return;
    }
    BinderItem *s1 = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene One"));
    const QString id = s1->id;
    p->save(&err);
    const QString folder = p->folderPath();
    const QString index = p->indexPath();
    check(!p->indexBytes().contains("needs="), QStringLiteral("(a project without boards names no version)"));
    p.reset();
    QDir().mkpath(Project::contentDirIn(folder, id));
    QFile f(mindmap::pathFor(Project::contentDirIn(folder, id)));
    check(f.open(QIODevice::WriteOnly) && f.write(b.toXml()) > 0, QStringLiteral("(the board of 0.108.0 rc9 is written)"));
    f.close();
    auto q = Project::open(index, &err);
    check(q && q->needsVersion == QLatin1String("0.108.0") && q->indexBytes().contains("needs=\"0.108.0\""),
          QStringLiteral("383: opened, the project names 0.108.0 as the version it needs (an older version warns)"),
          q ? q->needsVersion : err);
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    setvbuf(stdout, nullptr, _IONBF, 0);
#else
    setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home + QLatin1String("/.cache")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_WELCOME", "1");
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0108aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0108aTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();

    searchHits(tmp.path());
    logicModel();
    autoMapModel();
    boardInProgram(tmp.path());
    keptElements(tmp.path());

    std::printf("%d failure(s)\n", failures);
    return failures;
}
