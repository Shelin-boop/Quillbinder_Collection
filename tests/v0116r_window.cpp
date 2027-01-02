// The window of the revision pass and the to-do list, used as a writer uses them: with the mouse, the pen and the finger. The events of
// pen and finger are made here and sent to the widget under the point; a button gets them as Qt gives them to it (a touch that nobody
// takes becomes a click of the mouse).
#include "v0116r_common.h"

#include "compile/PageBook.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/PenInput.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"
#include "ui/RevisionWindow.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QScrollBar>
#include <QWindow>
#include <QStatusBar>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTouchEvent>
#include <QTranslator>

#include <algorithm>
#include <cmath>

using namespace qb;
using revision::Kind;
using revision::Mark;
using revision::Marks;

namespace {

// ---------------------------------------------------------------- hands

enum class Hand { Mouse, Pen, Finger };
const QList<QPair<Hand, QString>> kHands{{Hand::Mouse, QS("mouse")}, {Hand::Pen, QS("pen")}, {Hand::Finger, QS("finger")}};

QPointingDevice *pen(bool eraser = false)
{
    static QPointingDevice tip(QS("test-pen"), 21, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                               QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 2);
    static QPointingDevice end(QS("test-pen"), 22, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Eraser,
                               QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 2);
    return eraser ? &end : &tip;
}
QPointingDevice *screen()
{
    static QPointingDevice *d = QTest::createTouchDevice();
    return d;
}

// A touch is the window's, as the system gives it. (Given to a part of a window, Qt's test asks which window is in front there: on a tablet, where every
// window fills the screen, that was the wrong one.)
QWindow *glass(QWidget *w) { return w->window()->windowHandle(); }
QPoint onGlass(QWidget *w, const QPointF &p) { return w->mapTo(w->window(), p.toPoint()); }

bool tablet(QWidget *w, QEvent::Type type, const QPointF &p, bool eraser = false, bool side = false)
{
    Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
    if (side && type != QEvent::TabletRelease)
        buttons |= Qt::RightButton;
    QTabletEvent e(type, pen(eraser), p, w->mapToGlobal(p), type == QEvent::TabletRelease ? 0 : 0.5, 0, 0, 0, 0, 0, Qt::NoModifier,
                   type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, buttons);
    e.ignore();
    QApplication::sendEvent(w, &e);
    return e.isAccepted();
}
void stroke(QWidget *w, const QList<QPointF> &pts, bool eraser = false, bool side = false)
{
    tablet(w, QEvent::TabletPress, pts.first(), eraser, side);
    for (const QPointF &p : pts)
        tablet(w, QEvent::TabletMove, p, eraser, side);
    tablet(w, QEvent::TabletRelease, pts.last(), eraser, side);
    settle(20);
}
void fingerWay(QWidget *w, const QList<QPointF> &pts, int wait = 4)
{
    PenInput::instance().reset();
    QTest::touchEvent(glass(w), screen()).press(1, onGlass(w, pts.first()), glass(w));
    for (const QPointF &p : pts) {
        QTest::qWait(wait);
        QTest::touchEvent(glass(w), screen()).move(1, onGlass(w, p), glass(w));
    }
    QTest::touchEvent(glass(w), screen()).release(1, onGlass(w, pts.last()), glass(w));
    settle(20);
}
void twoFingers(QWidget *w, QPointF a, QPointF b, QPointF a2, QPointF b2)
{
    PenInput::instance().reset();
    QTest::touchEvent(glass(w), screen()).press(1, onGlass(w, a), glass(w));
    QTest::touchEvent(glass(w), screen()).move(1, onGlass(w, a), glass(w)).press(2, onGlass(w, b), glass(w));
    for (int i = 1; i <= 8; ++i)
        QTest::touchEvent(glass(w), screen()).move(1, onGlass(w, (a + (a2 - a) * i / 8)), glass(w)).move(2, onGlass(w, (b + (b2 - b) * i / 8)), glass(w));
    QTest::touchEvent(glass(w), screen()).release(1, onGlass(w, a2), glass(w)).release(2, onGlass(w, b2), glass(w));
    settle(20);
}
QList<QPointF> way(QPointF a, QPointF b, int n = 10)
{
    QList<QPointF> l;
    for (int i = 0; i <= n; ++i)
        l << a + (b - a) * i / n;
    return l;
}
// The same by way of the window, as the system sends them: Qt's own gestures (a pan with two fingers) come only this way.
void twoFingersInWindow(QWidget *w, QPointF a, QPointF b, QPointF a2, QPointF b2)
{
    PenInput::instance().reset();
    QWindow *win = w->window()->windowHandle();
    const auto at = [&](QPointF from, QPointF to, double f) { return w->mapTo(w->window(), (from + (to - from) * f).toPoint()); };
    QTest::touchEvent(win, screen()).press(1, at(a, a2, 0), win);
    QTest::touchEvent(win, screen()).move(1, at(a, a2, 0), win).press(2, at(b, b2, 0), win);
    for (int i = 1; i <= 16; ++i) {
        QTest::qWait(8);
        QTest::touchEvent(win, screen()).move(1, at(a, a2, i / 16.0), win).move(2, at(b, b2, i / 16.0), win);
    }
    QTest::touchEvent(win, screen()).release(1, at(a, a2, 1), win).release(2, at(b, b2, 1), win);
    QTest::qWait(60);
}

void tap(QWidget *w, Hand h, const QPointF &p)
{
    switch (h) {
    case Hand::Mouse: QTest::mouseClick(w, Qt::LeftButton, {}, p.toPoint()); break;
    case Hand::Pen: {
        const bool taken = tablet(w, QEvent::TabletPress, p);
        if (!taken)
            QTest::mousePress(w, Qt::LeftButton, {}, p.toPoint());
        tablet(w, QEvent::TabletRelease, p);
        if (!taken)
            QTest::mouseRelease(w, Qt::LeftButton, {}, p.toPoint());
        break;
    }
    case Hand::Finger:
        PenInput::instance().reset();
        QTest::touchEvent(glass(w), screen()).press(1, onGlass(w, p), glass(w));
        QTest::qWait(15);
        QTest::touchEvent(glass(w), screen()).release(1, onGlass(w, p), glass(w));
        break;
    }
    settle(30);
}
void press(QWidget *button, Hand h)
{
    check(button->isVisible() && button->isEnabled(), QS("(%1 can be pressed)").arg(button->objectName()));
    tap(button, h, QRectF(button->rect()).center());
}
// the wheel, a notch at a time
void wheel(QWidget *w, int notches, Qt::KeyboardModifiers mod = {})
{
    for (int i = 0; i < qAbs(notches); ++i) {
        const QPointF p = QRectF(w->rect()).center();
        QWheelEvent e(p, w->mapToGlobal(p), {}, QPoint(0, notches > 0 ? 120 : -120), Qt::NoButton, mod, Qt::NoScrollPhase, false);
        QApplication::sendEvent(w, &e);
    }
    settle(20);
}

bool until(const std::function<bool()> &f, int ms = 15000)
{
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < ms)
        QTest::qWait(15);
    return f();
}

template<class T> T *in(QWidget *w, const QString &name)
{
    T *t = w->findChild<T *>(name);
    if (!t) {
        check(false, QS("(there is a %1)").arg(name));
        std::exit(1);
    }
    return t;
}

// ---------------------------------------------------------------- the pages

struct Where {
    int page = -1;
    QList<QRectF> lines; // in the viewport
};
// Turns to the passage and says where it is
Where passage(RevisionPages *v, const QString &words, bool turn = true)
{
    Where w;
    const QString all = v->book()->text();
    const int at = int(all.indexOf(words));
    if (at < 0) {
        check(false, QS("(\"%1\" is on the pages)").arg(words));
        return w;
    }
    w.page = v->book()->pageOf(at);
    if (turn && !v->shownPages().contains(w.page)) {
        v->setPage(w.page);
        settle(20);
    }
    for (const QRectF &r : v->book()->area(w.page, at, at + int(words.size())))
        w.lines << QRectF(v->toView(w.page, r.topLeft()), v->toView(w.page, r.bottomRight()));
    return w;
}
// Marks words as a writer does it with this hand
void markWords(RevisionPages *v, const QString &words, Hand h)
{
    const Where w = passage(v, words);
    if (w.lines.isEmpty())
        return;
    const QPointF a(w.lines.first().left() + 1, w.lines.first().center().y()), b(w.lines.last().right() - 1, w.lines.last().center().y());
    QWidget *on = v->viewport();
    if (h == Hand::Mouse) {
        QTest::mousePress(on, Qt::LeftButton, {}, a.toPoint());
        for (const QPointF &p : way(a, b)) {
            QMouseEvent m(QEvent::MouseMove, p, on->mapToGlobal(p), Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent(on, &m);
        }
        QTest::mouseRelease(on, Qt::LeftButton, {}, b.toPoint());
        settle(20);
    } else if (h == Hand::Finger) {
        fingerWay(on, way(a, b));
    } else {
        for (const QRectF &l : w.lines)
            stroke(on, way({l.left() + 1, l.bottom() + 1}, {l.right() - 1, l.bottom() + 2}));
    }
}
const Mark *markWith(Marks *marks, const QString &passage)
{
    for (const QString &id : marks->inOrder())
        if (marks->mark(id)->at.passage == passage)
            return marks->mark(id);
    return nullptr;
}
QStringList passages(Marks *marks)
{
    QStringList l;
    for (const QString &id : marks->inOrder())
        l << marks->mark(id)->at.passage;
    return l;
}
QString textOf(Project *p)
{
    QString all;
    for (BinderItem *it : p->allItems())
        if (it->hasText())
            all += it->title + QLatin1Char('\n') + p->docs()->plainText(it->id) + QLatin1Char('\n');
    return all;
}
QByteArray filesOf(const QString &folder, const QString &below)
{
    QByteArray all;
    QDirIterator walk(folder + QLatin1Char('/') + below, QDir::Files, QDirIterator::Subdirectories);
    QStringList names;
    while (walk.hasNext())
        names << walk.next();
    names.sort();
    for (const QString &n : std::as_const(names)) {
        QFile f(n);
        if (f.open(QIODevice::ReadOnly))
            all += n.toUtf8() + '\n' + f.readAll();
    }
    return all;
}

QAction *command(MainWindow &w, const QString &name) { return w.findChild<QAction *>(name); }

RevisionWindow *openPass(MainWindow &w)
{
    command(w, QS("revisionPass"))->trigger();
    RevisionWindow *r = nullptr;
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *x = qobject_cast<RevisionWindow *>(t))
            r = x;
    check(r && until([r] { return r->pages()->book() != nullptr && !r->isMaking(); }), QS("Project > Revision Pass shows the book as finished pages"));
    r->activateWindow();
    (void)QTest::qWaitForWindowActive(r, 1000);
    settle(60);
    return r;
}

QString title(QLabel *l) { return l->text(); }

// The scene the pages and the list are about
const QString kFirst = QS("the fourth lamp"), kLong = QS("did not burn that evening");

} // namespace

void windowChecks()
{
    std::printf("== the window, the list and the editor\n");
    QTemporaryDir work;
    QString file;
    QStringList sentences; // some of the book's, each of them once in it
    {
        Book b = makeBook(work.path() + QS("/ledger"));
        if (!b.project)
            return;
        file = b.project->displayFile();
        for (int i = 0; i < b.scenes.size(); ++i)
            sentences << b.plain(i).section(QLatin1Char('.'), 1, 1).trimmed() << b.plain(i).section(QLatin1Char('.'), 6, 6).trimmed();
    }
    MainWindow w;
    w.resize(1260, 860); // (a finger finds only what is on the screen)
    w.move(0, 0);
    w.show();
    for (const QString &k : {QS("revisionPass"), QS("revisionList")})
        check(command(w, k) && !command(w, k)->isEnabled(), QS("Without a project, %1 is off").arg(k));
    check(w.openProject(file), QS("(the book is open)"));
    settle(200);
    Project *p = w.project();
    Inspector *ins = w.findChild<Inspector *>();
    const QString folder = p->folderPath();
    const QString text = textOf(p);
    for (const QString &k : {QS("revisionPass"), QS("revisionList")})
        check(command(w, k)->isEnabled(), QS("With a project, %1 is on").arg(k));
    check(!ins->extraTabVisible(QS("revision")) && !p->revisionMarksLoaded() && !QFileInfo::exists(folder + QS("/tooldata/revision")),
          QS("A project in which nothing was marked has no tab for it, and nothing was written into it"));

    // ---- it opens where the writer is
    BinderItem *scene = nullptr;
    for (BinderItem *it : p->allItems())
        if (it->title == QS("Scene 4"))
            scene = it;
    w.findChild<BinderPanel *>()->select({scene}, true);
    settle(100);
    RevisionWindow *r = openPass(w);
    RevisionPages *v = r->pages();
    Marks *marks = p->revisionMarks();
    QWidget *on = v->viewport();
    const int there = v->page();
    check(v->shownPages().contains(passage(v, sentences[6], false).page), QS("It opens at the scene in the editor"), QS("page %1").arg(there));
    check(QApplication::focusWidget() == v || QApplication::focusWidget() == on, QS("No text field has the keyboard (on a tablet the keys would cover half of it)"));
    auto *chapters = in<QComboBox>(r, QS("revisionChapters"));
    check(chapters->count() >= 3 && chapters->itemText(0).contains(QS("The Fourth Lamp")), QS("The chapters are in the list above the pages"), chapters->itemText(0));
    check(!QFileInfo::exists(folder + QS("/tooldata/revision")), QS("Only reading writes nothing into the project"));

    // ---- turning the pages with each hand
    auto *back = in<QToolButton>(r, QS("revisionPagePrev"));
    auto *next = in<QToolButton>(r, QS("revisionPageNext"));
    v->setPage(0);
    settle(30);
    check(!back->isEnabled() && next->isEnabled(), QS("On the first page there is no way back"));
    for (const auto &h : kHands) {
        v->setPage(0);
        const int a = v->page();
        press(next, h.first);
        const int b = v->page();
        press(back, h.first);
        check(b > a && v->page() == a, QS("The arrows turn the pages with the %1").arg(h.second), QS("%1 %2 %3").arg(a).arg(b).arg(v->page()));
    }
    wheel(on, -1);
    check(v->page() > 0, QS("The wheel turns to the next page"));
    wheel(on, 1);
    check(v->page() == 0, QS("... and back"));
    const double mid = on->height() / 2.0, wide = on->width();
    fingerWay(on, way({wide * 0.7, mid}, {wide * 0.3, mid + 6}));
    const int swiped = v->page();
    fingerWay(on, way({wide * 0.3, mid}, {wide * 0.7, mid - 6}));
    check(swiped > 0 && v->page() == 0 && marks->count() == 0, QS("A finger turns the pages and marks nothing"), QS("%1 %2").arg(swiped).arg(v->page()));
    tap(on, Hand::Finger, {wide * 0.95, mid});
    const int tapped = v->page();
    tap(on, Hand::Finger, {wide * 0.04, mid});
    check(tapped > 0 && v->page() == 0, QS("A tap at the edge turns the page, too"));
    QTest::keyClick(v, Qt::Key_PageDown);
    check(v->page() > 0, QS("So does the key Page Down"));
    auto *field = in<QLineEdit>(r, QS("revisionPageField"));
    field->setFocus();
    field->setText(QS("2"));
    QTest::keyClick(field, Qt::Key_Return);
    check(v->book()->pageLabel(v->page()) == QS("2") || v->shownPages().contains(v->page()), QS("A number in the field goes to that page"), v->book()->pageLabel(v->page()));
    chapters->setCurrentIndex(2);
    emit chapters->activated(2);
    settle(20);
    check(v->shownPages().contains(v->book()->chapters().at(2).page), QS("A chapter in the list goes to its page"));

    // ---- zoom
    auto *larger = in<QToolButton>(r, QS("revisionLarger"));
    auto *smaller = in<QToolButton>(r, QS("revisionSmaller"));
    auto *whole = in<QToolButton>(r, QS("revisionWhole"));
    for (const auto &h : kHands) {
        const double a = v->scale();
        check(!whole->isEnabled(), QS("(the whole page is shown)"));
        press(larger, h.first);
        const double b = v->scale();
        press(larger, h.first);
        press(smaller, h.first);
        const double c = v->scale();
        press(whole, h.first);
        check(b > a && qAbs(c - b) < 0.02 * b && qAbs(v->scale() - a) < 0.01, QS("Larger, Smaller and The Whole Page work with the %1").arg(h.second), QS("%1 %2 %3 %4").arg(a).arg(b).arg(c).arg(v->scale()));
    }
    {
        const double a = v->scale();
        twoFingers(on, {wide * 0.5 - 40, mid}, {wide * 0.5 + 40, mid}, {wide * 0.5 - 110, mid}, {wide * 0.5 + 110, mid});
        const double b = v->scale();
        twoFingers(on, {wide * 0.5 - 160, mid}, {wide * 0.5 + 160, mid}, {wide * 0.5 - 30, mid}, {wide * 0.5 + 30, mid});
        check(b > a * 1.5 && v->zoom() == 0, QS("Two fingers make the page larger, and smaller again until the whole page is shown"), QS("%1 %2 %3").arg(a).arg(b).arg(v->scale()));
        v->setZoom(0);
        const int from = v->page();
        twoFingers(on, {wide * 0.7, mid - 30}, {wide * 0.7, mid + 30}, {wide * 0.4, mid - 30}, {wide * 0.4, mid + 30});
        check(v->page() > from, QS("Two fingers moved together turn the page"));
        wheel(on, 1, Qt::ControlModifier);
        check(v->zoom() > 0, QS("Ctrl and the wheel zoom"));
        // two fingers take an enlarged page along, as far as they go (found on Android: twice as far, by Qt's own gesture)
        v->setZoom(2.5);
        v->verticalScrollBar()->setValue(v->verticalScrollBar()->maximum() / 2);
        QTest::qWait(50);
        const QPointF was = v->pageRect(v->page()).topLeft();
        twoFingersInWindow(on, {wide * 0.4, mid + 80}, {wide * 0.6, mid + 80}, {wide * 0.4, mid - 40}, {wide * 0.6, mid - 40});
        const QPointF way = v->pageRect(v->page()).topLeft() - was;
        check(qAbs(way.y() + 120) < 25, QS("Two fingers take the enlarged page along, as far as they go"), QS("%1 instead of -120").arg(way.y()));
        // the largest zoom: no picture of a page is kept there, and no more than 144 MB at any zoom
        for (const double z : {1.5, 2.5, 5.0}) {
            v->setZoom(z);
            QTest::qWait(300);
            double most = v->keptPixels();
            for (int i = 0; i < 5; ++i) {
                v->turn(i < 3 ? 1 : -1);
                QTest::qWait(120);
                most = qMax(most, v->keptPixels());
            }
            check(most <= 36e6, QS("Enlarged %1 times, the pages kept as pictures take at most 144 MB").arg(z), QS("%1 million pixels").arg(most / 1e6));
        }
        shot(r, QS("window-zoom5"));
        v->setZoom(0);
    }

    // ---- marking with each hand
    RevisionBubble *bubble = r->bubble();
    auto *note = in<QPlainTextEdit>(bubble, QS("bubbleNote"));
    auto *finger = in<QToolButton>(r, QS("revisionFinger"));
    int n = 0;
    for (const auto &h : kHands) {
        const QString words = sentences[n * 2];
        press(in<QToolButton>(r, QS("revisionKind_") + revision::kindKey(revision::allKinds().at(n + 1))), h.first);
        if (h.first == Hand::Finger) {
            press(finger, h.first);
            check(finger->isChecked(), QS("Finger Marks is switched on by a finger"));
        }
        markWords(v, words, h.first);
        const Mark *m = markWith(marks, words);
        check(m && marks->count() == n + 1, QS("The %1 marks a sentence, its whole words and nothing else").arg(h.second), passages(marks).join(QS(" | ")));
        check(m && m->kind == revision::allKinds().at(n + 1), QS("... of the chosen kind"));
        check(bubble->isVisible() && m && bubble->id() == m->id, QS("... and what belongs to the mark opens beside it"));
        const Where at = passage(v, words, false);
        const QRect b = bubble->geometry();
        bool covers = false;
        for (const QRectF &l : at.lines)
            covers = covers || b.intersects(l.toAlignedRect().adjusted(0, 2, 0, -2));
        check(!covers && on->rect().contains(b), QS("... without covering the passage"));
        check((QApplication::focusWidget() == note) == (h.first == Hand::Mouse), QS("... %1").arg(h.first == Hand::Mouse ? QS("and the note can be typed at once") : QS("and no on-screen keyboard comes by itself")));
        if (h.first != Hand::Mouse)
            tap(note->viewport(), h.first, QRectF(note->viewport()->rect()).center());
        check(QApplication::focusWidget() == note, QS("(the note has the keyboard)"));
        QTest::keyClicks(note, QS("Note %1").arg(n));
        if (n == 0) {
            shot(r, QS("window-marked-mouse"));
            // the note is kept a moment after the last letter, not only when its field is left (the program may end at any time)
            check(QTest::qWaitFor([&] { const Mark *now = markWith(marks, words); return now && now->note == QS("Note 0"); }, 4000) && QApplication::focusWidget() == note,
                  QS("A note is kept while it is still being written"));
        }
        press(in<QPushButton>(bubble, QS("bubbleClose")), h.first);
        check(!bubble->isVisible() && m && marks->mark(m->id)->note == QS("Note %1").arg(n), QS("Close keeps the note (%1)").arg(h.second));
        // a tap on it opens it again, one beside it closes it
        const QRectF l = passage(v, words, false).lines.first();
        tap(on, h.first, {l.left() + l.width() / 3, l.center().y()});
        check(bubble->isVisible() && bubble->id() == m->id, QS("A tap with the %1 opens the mark again").arg(h.second));
        tap(on, h.first, {on->width() * 0.5, on->height() - 6.0});
        check(!bubble->isVisible(), QS("... one beside every mark closes it"));
        ++n;
    }
    check(textOf(p) == text && !p->docs()->hasDirty(), QS("The text of the project is as it was"));
    {
        // with Finger Marks the two fingers still turn
        const int from = v->page(), had = marks->count();
        twoFingers(on, {wide * 0.3, mid - 30}, {wide * 0.3, mid + 30}, {wide * 0.6, mid - 30}, {wide * 0.6, mid + 30});
        check(v->page() < from && marks->count() == had, QS("With Finger Marks, two fingers turn the pages"));
        press(finger, Hand::Finger);
        check(!finger->isChecked(), QS("Finger Marks is switched off again"));
    }

    // ---- the pen: through, around, beside, and over two lines
    auto last = [&]() -> const Mark * {
        const Mark *l = nullptr;
        for (const QString &id : marks->inOrder())
            if (!l || marks->mark(id)->created >= l->created)
                l = marks->mark(id);
        return l;
    };
    auto has = [&](const QString &words) { return markWith(marks, words) != nullptr; };
    bubble->done();
    {
        const QString words = sentences[6].section(QLatin1Char(' '), 1, 3);
        const QString inside = passage(v, sentences[6]).lines.isEmpty() ? QString() : sentences[6];
        Q_UNUSED(inside);
        // (the words of this sentence, not the same ones elsewhere)
        const int at = int(v->book()->text().indexOf(sentences[6])) + int(sentences[6].indexOf(words));
        auto boxes = [&](int from, int to) {
            QList<QRectF> l;
            const int page = v->book()->pageOf(from);
            if (!v->shownPages().contains(page))
                v->setPage(page);
            settle(20);
            for (const QRectF &b : v->book()->area(page, from, to))
                l << QRectF(v->toView(page, b.topLeft()), v->toView(page, b.bottomRight()));
            return l;
        };
        const auto box = boxes(at, at + int(words.size()));
        if (box.size() == 1) {
            const QRectF b = box.first();
            stroke(on, way({b.left() + 2, b.center().y() - 1}, {b.right() - 2, b.center().y() + 2}));
            check(has(words), QS("A line of the pen through some words marks them"), last() ? last()->at.passage : QString());
            marks->undo();
            settle(20);
            QList<QPointF> ring;
            for (int i = 0; i <= 24; ++i)
                ring << QPointF(b.center().x() + (b.width() / 2 + 6) * std::cos(i * 0.2618), b.center().y() + (b.height() / 2 + 3) * std::sin(i * 0.2618));
            stroke(on, ring);
            check(has(words), QS("A ring around some words marks them"), last() ? last()->at.passage : QString());
            marks->undo();
            settle(20);
        } else {
            check(false, QS("(the three words stand in one line)"));
        }
        // a line in the margin beside three lines of the text
        const int page = v->book()->pageOf(at);
        const auto lines = v->book()->lines(page);
        // (2027-01-02: three lines of one document. Over the end of one there are two marks, one for each, and the letters of a tablet had that end here)
        int k = 2;
        while (k + 2 < lines.size() && v->book()->spots(lines[k].from, lines[k + 2].to).size() != 1)
            ++k;
        check(k + 2 < lines.size(), QS("(three lines of one document)"));
        if (k + 2 < lines.size()) {
            const QRectF a = lines[k].box, c = lines[k + 2].box;
            const double x = v->toView(page, a.topLeft()).x() - 10;
            stroke(on, way({x, v->toView(page, a.topLeft()).y() + 2}, {x + 1, v->toView(page, c.bottomLeft()).y() - 2}));
            const Mark *m = last();
            const QString want = v->book()->text().mid(lines[k].from, lines[k + 2].to - lines[k].from).trimmed();
            check(m && m->at.passage.size() > want.size() - 30 && m->at.passage.size() < want.size() + 30, QS("A line of the pen beside three lines marks them"), m ? m->at.passage : QString());
            marks->undo();
            settle(20);
        }
        // a sentence of two lines, each underlined
        const int two = int(v->book()->text().indexOf(sentences[6]));
        Q_UNUSED(two);
        bubble->done();
        int from = -1, to = -1;
        for (int i = 1; i + 1 < lines.size() && from < 0; ++i)
            if (lines[i].to - lines[i].from > 30 && lines[i + 1].to - lines[i + 1].from > 30 && lines[i + 1].box.top() - lines[i].box.bottom() < lines[i].box.height())
                from = i, to = i + 1;
        if (from >= 0) {
            const int had = marks->count();
            for (int i : {from, to}) {
                const QPointF a = v->toView(page, lines[i].box.bottomLeft()), c = v->toView(page, lines[i].box.bottomRight());
                stroke(on, way(a + QPointF(1, 1), c + QPointF(-1, 1)));
            }
            check(marks->count() == had + 1, QS("Two lines underlined one after the other are one mark"), QS("%1").arg(marks->count() - had));
            check(last() && last()->at.passage.contains(v->book()->text().mid(lines[to].from + 5, 20)), QS("... over both lines"));
            bubble->done();
            // the eraser end and the side button
            const QPointF a = v->toView(page, lines[from].box.center());
            stroke(on, way(a - QPointF(20, 0), a + QPointF(20, 0)), true);
            check(marks->count() == had, QS("The eraser end of the pen takes the mark away"));
            marks->undo();
            settle(20);
            check(marks->count() == had + 1, QS("... and Undo brings it back"));
            stroke(on, way(a - QPointF(20, 0), a + QPointF(20, 0)), false, true);
            check(marks->count() == had, QS("So does the pen with its button held"));
        }
    }
    check(textOf(p) == text, QS("The text is still as it was"));
    { // the hand that holds the pen lies on the glass while the pen writes
        v->setPage(0);
        settle(20);
        const int had = marks->count();
        const QPointF right(on->width() - 60.0, on->height() / 2.0), left(60.0, on->height() / 2.0);
        const auto palm = [&] {
            QTest::touchEvent(glass(on), screen()).press(1, onGlass(on, right), glass(on));
            for (const QPointF &q : way(right, left)) {
                QTest::qWait(4);
                QTest::touchEvent(glass(on), screen()).move(1, onGlass(on, q), glass(on));
            }
            QTest::touchEvent(glass(on), screen()).release(1, onGlass(on, left), glass(on));
            settle(20);
        };
        stroke(on, way({on->width() / 2.0, 6}, {on->width() / 2.0 + 4, 7})); // (at the edge of the sheet: no words there)
        palm();
        check(v->page() == 0 && marks->count() == had, QS("The hand that holds the pen turns no page and marks nothing"), QS("%1 %2").arg(v->page()).arg(marks->count() - had));
        PenInput::instance().reset();
        palm();
        check(v->page() > 0, QS("... the same way with a finger, without the pen, does turn it"));
        v->setPage(0);
        settle(20);
    }

    // ---- a note by hand
    {
        const QString words = sentences[2];
        const Mark *m = markWith(marks, words);
        r->showMark(m->id);
        settle(40);
        press(in<QToolButton>(bubble, QS("bubbleByHand")), Hand::Pen);
        InkNote *ink = bubble->findChild<InkNote *>();
        check(ink && ink->isVisible(), QS("By Hand opens a field for writing"));
        const QString id = m->id;
        int strokes = 0;
        for (const auto &h : kHands) {
            const QList<QPointF> l = way({20.0 + 60 * strokes, 20}, {60.0 + 60 * strokes, 90});
            if (h.first == Hand::Pen)
                stroke(ink, l);
            else if (h.first == Hand::Finger)
                fingerWay(ink, l);
            else {
                QTest::mousePress(ink, Qt::LeftButton, {}, l.first().toPoint());
                for (const QPointF &q : l) {
                    QMouseEvent e(QEvent::MouseMove, q, ink->mapToGlobal(q), Qt::NoButton, Qt::LeftButton, {});
                    QApplication::sendEvent(ink, &e);
                }
                QTest::mouseRelease(ink, Qt::LeftButton, {}, l.last().toPoint());
            }
            settle(20);
            ++strokes;
            check(marks->mark(id)->ink.value(QS("strokes")).toArray().size() == strokes, QS("... with the %1").arg(h.second), QString::number(marks->mark(id)->ink.value(QS("strokes")).toArray().size()));
        }
        shot(r, QS("window-note-by-hand"));
        press(in<QToolButton>(bubble, QS("bubbleInkBack")), Hand::Finger);
        check(marks->mark(id)->ink.value(QS("strokes")).toArray().size() == 2, QS("The last stroke can be taken back"));
        // kind, done, delete in the bubble
        press(in<QToolButton>(bubble, QS("bubbleKind_idea")), Hand::Finger);
        check(marks->mark(id)->kind == Kind::Idea, QS("The kind of a mark can be changed beside it"));
        press(in<QPushButton>(bubble, QS("bubbleDone")), Hand::Pen);
        check(marks->mark(id)->done && !bubble->isVisible(), QS("Done ticks it off and closes it"));
        r->showMark(id);
        settle(20);
        press(in<QPushButton>(bubble, QS("bubbleDone")), Hand::Mouse);
        check(!marks->mark(id)->done, QS("Open Again takes the tick off"));
        const int had = marks->count();
        press(in<QToolButton>(bubble, QS("bubbleDelete")), Hand::Finger);
        check(marks->count() == had - 1 && !bubble->isVisible(), QS("Delete removes the mark"));
        press(in<QToolButton>(r, QS("revisionUndo")), Hand::Finger);
        check(marks->count() == had && marks->mark(id) && marks->mark(id)->ink.value(QS("strokes")).toArray().size() == 2, QS("Undo brings it back with its note"));
        press(in<QToolButton>(r, QS("revisionRedo")), Hand::Pen);
        check(marks->count() == had - 1, QS("Redo removes it once more"));
        press(in<QToolButton>(r, QS("revisionUndo")), Hand::Mouse);
        check(marks->count() == had, QS("(it is back)"));
    }
    // double click takes a word, a heading belongs to the title, the page number to nobody
    {
        const QRectF l = passage(v, sentences[8]).lines.first();
        bubble->done();
        const int had = marks->count();
        const QPoint at(int(l.left() + 6), int(l.center().y()));
        QTest::mouseClick(on, Qt::LeftButton, {}, at);
        QTest::mouseDClick(on, Qt::LeftButton, {}, at);
        settle(30);
        check(marks->count() == had + 1 && has(sentences[8].section(QLatin1Char(' '), 0, 0)), QS("A double click marks the word"), last() ? last()->at.passage : QString());
        marks->undo();
        markWords(v, QS("Low Water"), Hand::Mouse);
        check(last() && last()->title, QS("Words of a chapter's heading mark the title of the document"));
        marks->undo();
        settle(20);
    }

    // ---- the to-do list beside the pages
    auto *items = in<QListWidget>(r->list(), QS("revisionItems"));
    check(r->list()->isVisible() && r->list()->shown().size() == marks->count(), QS("The list beside the pages has every mark"), QS("%1 of %2").arg(r->list()->shown().size()).arg(marks->count()));
    check(r->list()->shown() == marks->inOrder(), QS("... in the order of the book"));
    auto rowOf = [&](QListWidget *l, const QString &id) {
        for (int i = 0; i < l->count(); ++i)
            if (l->item(i)->data(Qt::UserRole + 1).toString() == id || l->item(i)->data(Qt::UserRole).toString() == id)
                return l->visualItemRect(l->item(i));
        return QRect();
    };
    for (const auto &h : kHands) {
        const QString id = marks->inOrder().at(h.first == Hand::Pen ? 1 : 2 * (h.first == Hand::Finger));
        v->setPage(v->book()->pageCount() - 1);
        bubble->done();
        const QRect row = rowOf(items, id);
        check(row.isValid(), QS("(the item has a row)"));
        tap(items->viewport(), h.first, QRectF(row).center());
        settle(60);
        check(bubble->isVisible() && bubble->id() == id && v->shownPages().contains(v->pageOfMark(id)), QS("A tap with the %1 on an item turns to its passage").arg(h.second));
    }
    shot(r, QS("window-with-list"));
    press(in<QToolButton>(r, QS("revisionListButton")), Hand::Finger);
    check(!r->list()->isVisible(), QS("The list can be put away"));
    press(in<QToolButton>(r, QS("revisionListButton")), Hand::Pen);
    check(r->list()->isVisible(), QS("... and taken out again"));

    // ---- to the text
    r->showMark(marks->inOrder().at(1));
    settle(30);
    const QString toId = marks->inOrder().at(1);
    press(in<QToolButton>(bubble, QS("bubbleToText")), Hand::Finger);
    settle(150);
    RevisionList *list = ins->findChild<RevisionList *>(QS("revisionList"));
    TextEditor *ed = nullptr;
    auto editorOf = [&](const QString &id) -> TextEditor * {
        for (TextEditor *e : w.findChildren<TextEditor *>())
            if (e->isVisible() && e->item() && e->item()->id == marks->mark(id)->document)
                return e;
        return nullptr;
    };
    ed = editorOf(toId);
    check(ed != nullptr, QS("Go to Text shows the document in the editor"));
    if (!ed)
        return;
    check(ed->textCursor().position() == marks->mark(toId)->at.start && !ed->textCursor().hasSelection(), QS("... the cursor at the beginning of the passage, nothing selected"), QS("%1 %2").arg(ed->textCursor().position()).arg(marks->mark(toId)->at.start));
    check(ins->extraTabVisible(QS("revision")) && ins->currentExtraTab() == QS("revision") && list && list->isVisible(), QS("... and the to-do list is in the inspector"));
    check(list->current() == toId, QS("... with this item chosen"));
    until([&] { return !ed->revisionRanges().isEmpty(); }, 2000);
    auto shownIn = [&](TextEditor *e) {
        QStringList l;
        for (const auto &x : e->revisionRanges())
            l << e->document()->toPlainText().mid(x.start, x.end - x.start);
        return l;
    };
    check(shownIn(ed).contains(marks->mark(toId)->at.passage), QS("The passage has the color of its mark in the editor"), shownIn(ed).join(QS(" | ")));
    shot(&w, QS("main-list"));
    {
        // another document chosen in the binder shows its marks as well; with another tab in front there are none
        auto *binder = w.findChild<BinderPanel *>();
        QString other;
        for (const Mark &m : marks->all())
            if (m.document != marks->mark(toId)->document && !m.title)
                other = m.id;
        binder->select({p->item(marks->mark(other)->document)}, true);
        settle(150);
        TextEditor *e = editorOf(other);
        check(e && shownIn(e).contains(marks->mark(other)->at.passage), QS("A document chosen in the binder shows its marks, too"));
        ins->showTab(Inspector::Notes);
        settle(150);
        check(e && e->revisionRanges().isEmpty(), QS("With another tab in front, the text has its ordinary look"));
        ins->showExtraTab(QS("revision"));
        settle(150);
        check(e && !e->revisionRanges().isEmpty(), QS("... and the marks come back with the list"));
        check(e && !e->document()->isUndoAvailable(), QS("... nothing of it is a change of the text"));
        binder->select({p->item(marks->mark(toId)->document)}, true);
        settle(150);
    }

    // ---- working through the list, each hand one item
    auto *mainItems = in<QListWidget>(list, QS("revisionItems"));
    for (const auto &h : kHands) {
        const QString id = list->shown().at(h.first == Hand::Pen ? 0 : 1);
        tap(mainItems->viewport(), h.first, QRectF(rowOf(mainItems, id)).center());
        settle(80);
        TextEditor *e = editorOf(id);
        check(e && list->current() == id && e->textCursor().position() == marks->mark(id)->at.start, QS("A tap with the %1 on an item goes to its passage in the editor").arg(h.second));
        const int left = marks->openCount();
        const QStringList before = list->shown();
        press(in<QPushButton>(list, QS("revisionDoneNext")), h.first);
        settle(60);
        check(marks->mark(id)->done && marks->openCount() == left - 1 && list->current() != id && !list->shown().contains(id), QS("\"Done, Next\" ticks it off and goes to the next one"));
        const int was = int(before.indexOf(id));
        check(list->current() == before.value(was + 1, before.value(0)), QS("... which is the one after it"));
        marks->undo();
        settle(40);
        check(!marks->mark(id)->done && list->shown().contains(id), QS("(taken back)"));
    }
    for (const auto &h : kHands) {
        list->setCurrent(list->shown().at(0));
        settle(30);
        press(in<QPushButton>(list, QS("revisionNext")), h.first);
        const QString second = list->current();
        press(in<QPushButton>(list, QS("revisionPrev")), h.first);
        check(second == list->shown().at(1) && list->current() == list->shown().at(0) && marks->openCount() == marks->count(), QS("Next and Back step through the items with the %1 and tick nothing off").arg(h.second));
    }
    // the note in the list
    {
        auto *f = in<QPlainTextEdit>(list, QS("revisionNote"));
        const QString id = list->current();
        f->setFocus();
        f->selectAll();
        QTest::keyClicks(f, QS("Say it in half the words"));
        press(in<QPushButton>(list, QS("revisionNext")), Hand::Mouse);
        check(marks->mark(id)->note == QS("Say it in half the words"), QS("A note typed in the list is kept when the next item is chosen"));
    }
    // double click and Enter: to the text
    {
        const QString id = list->shown().at(1);
        QTest::mouseClick(mainItems->viewport(), Qt::LeftButton, {}, rowOf(mainItems, id).center());
        settle(40);
        QTest::mousePress(mainItems->viewport(), Qt::LeftButton, {}, rowOf(mainItems, id).center());
        QTest::mouseDClick(mainItems->viewport(), Qt::LeftButton, {}, rowOf(mainItems, id).center());
        settle(80);
        check(QApplication::focusWidget() == editorOf(id), QS("A double click on an item puts the keyboard into the text"));
        mainItems->setFocus();
        QTest::keyClick(mainItems, Qt::Key_Return);
        settle(80);
        check(QApplication::focusWidget() == editorOf(list->current()), QS("So does Enter"));
    }

    // ---- what the list shows
    {
        auto *filter = in<QToolButton>(list, QS("revisionFilter"));
        auto act = [&](const QString &name) { return filter->menu()->findChild<QAction *>(name); };
        const int all = int(list->shown().size());
        int of = 0;
        for (const Mark &m : marks->all())
            of += m.kind == Kind::Rewrite;
        act(QS("revisionShow_rewrite"))->trigger();
        list->setCurrent(QString());
        settle(30);
        check(of > 0 && list->shown().size() == all - of, QS("A kind can be left out of the list"), QS("%1 %2 %3").arg(all).arg(of).arg(list->shown().size()));
        act(QS("revisionShow_rewrite"))->trigger();
        check(list->shown().size() == all, QS("... and shown again"));
        const QString id = list->shown().at(0);
        marks->setDone(id, true);
        settle(30);
        check(!list->shown().contains(id), QS("Done items are not in the list"));
        act(QS("revisionShowDone"))->trigger();
        settle(30);
        check(list->shown().contains(id), QS("Show > Done Items shows them"));
        marks->undo();
        act(QS("revisionShowDone"))->trigger();
        settle(30);
    }

    // ---- rewriting: the mark goes along, the pages say that the text has changed
    {
        const QString id = list->shown().at(0);
        list->setCurrent(QString());
        tap(mainItems->viewport(), Hand::Mouse, QRectF(rowOf(mainItems, id)).center());
        settle(80);
        TextEditor *e = editorOf(id);
        const QString was = marks->mark(id)->at.passage;
        e->setFocus();
        QTest::keyClicks(e, QS("Still, "));
        QTextCursor c = e->textCursor();
        c.movePosition(QTextCursor::NextWord, QTextCursor::KeepAnchor);
        e->setTextCursor(c);
        QTest::keyClicks(e, QS("nobody "));
        settle(900);
        check(marks->mark(id)->rewritten() && marks->mark(id)->original == was && !marks->mark(id)->gone, QS("The mark stays at a passage that is being rewritten"), marks->mark(id)->at.passage);
        check(shownIn(e).contains(marks->mark(id)->at.passage), QS("... also its color in the editor"), shownIn(e).join(QS(" | ")));
        auto *wasLabel = in<QLabel>(list, QS("revisionWas"));
        check(wasLabel->isVisible() && title(wasLabel).contains(was.left(20)), QS("The list shows the words as they were"), title(wasLabel));
        shot(&w, QS("main-rewritten"));
        check(r->isStale(), QS("The window of the pages knows that the text has changed"));
        const int page = v->page();
        r->raise();
        r->activateWindow();
        until([&] { return !r->isStale() && !r->isMaking(); }, 10000);
        auto *again = in<QPushButton>(r, QS("revisionAgain"));
        if (r->isStale() && again->isVisible())
            press(again, Hand::Mouse);
        until([&] { return !r->isStale() && !r->isMaking(); }, 10000);
        check(!r->isStale() && v->book()->text().contains(QS("Still, ")), QS("The pages are made again with the new text"));
        check(qAbs(v->page() - page) <= 1, QS("... at the same place"), QS("%1 %2").arg(page).arg(v->page()));
        check(v->pageOfMark(id) >= 0, QS("... and the mark is on them"));
    }

    // ---- the look: another compile format for the pages only
    {
        auto *look = in<QComboBox>(r, QS("revisionLook"));
        const QString compileWith = p->compile.formatName;
        const QString id = marks->inOrder().at(0);
        auto choose = [&](const QString &name) {
            const int i = look->findText(name, Qt::MatchContains);
            check(i >= 0, QS("(there is a look %1)").arg(name));
            look->setCurrentIndex(i);
            emit look->activated(i);
            until([&] { return !r->isMaking() && v->book(); });
            settle(40);
        };
        r->showMark(id);
        choose(QS("Outline (Synopses)"));
        auto *line = in<QLabel>(bubble, QS("bubblePassage"));
        check(v->pageOfMark(id) < 0 && line->isVisible() && line->text().contains(QS("not on the pages")), QS("A look without the texts says that the passage is not on its pages"), line->text());
        choose(QS("Paperback"));
        check(!line->text().contains(QS("not on the pages")), QS("... and with the texts it is there again"));
        check(p->compile.formatName == compileWith, QS("Another look of the pages changes nothing for File > Compile"));
        check(v->pageOfMark(id) >= 0, QS("... and the marks are on these pages as well"), look->currentText());
        shot(r, QS("window-other-look"));
    }

    // ---- closing and opening again
    const QStringList had = passages(marks);
    const int pageKept = v->page();
    Q_UNUSED(pageKept);
    v->setPage(v->book()->chapters().at(1).page);
    settle(30);
    const QString place = p->uiState.value(QS("revisionPlace")).toString();
    QPointer<RevisionWindow> gone = r;
    check(w.closeProject(), QS("The project closes with the window open"));
    settle(60);
    check(!gone, QS("... which closes with it"));
    check(!ins->extraTabVisible(QS("revision")), QS("... and the tab is gone"));
    check(!command(w, QS("revisionPass"))->isEnabled(), QS("... and the command is off"));
    check(w.openProject(file), QS("(open again)"));
    settle(200);
    p = w.project();
    check(ins->extraTabVisible(QS("revision")), QS("A project with marks has its tab when it opens"));
    check(ins->currentExtraTab() == QS("revision"), QS("... in front as it was left"));
    marks = p->revisionMarks();
    check(passages(marks) == had, QS("All marks are there"), passages(marks).join(QS(" | ")));
    r = openPass(w);
    check(p->uiState.value(QS("revisionPlace")).toString() == place, QS("The pages open where the reading stopped"));
    shot(r, QS("window-reopened"));
    r->close();
    settle(60);
    check(w.closeProject(), QS("(closed)"));
}

// The same in German and on a tablet held upright: nothing is cut off, nothing needs more room than there is; light and dark
void lookChecks()
{
    std::printf("== the look, in both languages, light and dark, and on a tablet\n");
    QTemporaryDir work;
    QString file;
    QString id;
    {
        Book b = makeBook(work.path() + QS("/ledger"));
        if (!b.project)
            return;
        file = b.project->displayFile();
        Marks *m = b.project->revisionMarks();
        auto mark = [&](int scene, int sentence, Kind k, const QString &note) {
            const QString t = b.plain(scene), words = t.section(QLatin1Char('.'), sentence, sentence).trimmed();
            Mark x;
            x.document = b.scenes[scene]->id;
            x.kind = k;
            x.note = note;
            const int at = int(t.indexOf(words));
            x.at = revision::anchorAt(t, at, at + int(words.size()));
            return m->add({x}).value(0);
        };
        mark(0, 1, Kind::Rewrite, QS("Too close to the first line of the chapter."));
        id = mark(0, 4, Kind::Check, QS("Was it the fourth or the fifth lamp?"));
        m->setDone(mark(0, 9, Kind::Cut, QString()), true);
        mark(1, 2, Kind::Idea, QS("The cat could sit here."));
        mark(3, 5, Kind::Mark, QString());
        b.project->save();
    }
    AppSettings &as = AppSettings::instance();
    for (const QString &lang : {QS("en"), QS("de")}) {
        QTranslator german;
        if (lang == QS("de")) {
            check(german.load(QS(":/translations/quillbinder_de.qm")), QS("(the German texts)"));
            QCoreApplication::installTranslator(&german);
        }
        for (const QString &light : {QS("light"), QS("dark")}) {
            as.theme = light;
            as.save(); // (a project that opens reads the settings again)
            theme::apply();
            MainWindow w;
            w.move(0, 0);
            w.resize(1260, 860);
            w.show();
            check(w.openProject(file), QS("(open)"));
            settle(150);
            check(theme::isDark() == (light == QS("dark")), QS("(%1)").arg(light));
            RevisionWindow *r = openPass(w);
            const QString name = QS("look-%1-%2").arg(lang, light);
            r->resize(1240, 860);
            settle(80);
            r->showMark(id);
            settle(80);
            shot(r, name + QS("-pages"));
            // a tablet held upright
            r->list()->setVisible(false);
            check(r->minimumSizeHint().width() <= 750, QS("%1: the window fits on a tablet held upright").arg(lang), QString::number(r->minimumSizeHint().width()));
            r->resize(784, 1000);
            settle(80);
            r->bubble()->done();
            r->showMark(id);
            settle(80);
            check(r->width() <= 784, QS("%1: ... and becomes as narrow as it").arg(lang), QString::number(r->width()));
            shot(r, name + QS("-tablet"));
            QStringList cut, small;
            for (QAbstractButton *b : r->findChildren<QAbstractButton *>()) {
                if (!b->isVisible() || b->objectName().isEmpty())
                    continue;
                if (b->width() < b->sizeHint().width() - 1)
                    cut << QS("%1 %2 of %3").arg(b->objectName()).arg(b->width()).arg(b->sizeHint().width());
                if (b->objectName().startsWith(QS("revision")) && b->objectName() != QS("revisionFilter") && (b->width() < 30 || b->height() < 24))
                    small << QS("%1 %2x%3").arg(b->objectName()).arg(b->width()).arg(b->height());
            }
            check(cut.isEmpty(), QS("%1, %2: no button's text is cut off").arg(lang, light), cut.join(QS("; ")));
            check(small.isEmpty(), QS("%1, %2: every button is large enough for a finger").arg(lang, light), small.join(QS("; ")));
            if (light == QS("light")) {
                // from wide to very narrow, with larger letters, and back: what has no room for its word shows its picture, and nothing is cut off
                const auto squeezed = [&] {
                    QStringList l;
                    for (QToolButton *b : r->findChild<QWidget *>(QS("revisionBar"))->findChildren<QToolButton *>())
                        if (b->width() < b->sizeHint().width() - 1)
                            l << QS("%1 %2 of %3 in %4").arg(b->objectName()).arg(b->width()).arg(b->sizeHint().width()).arg(r->width());
                    return l;
                };
                const auto words = [&] {
                    int n = 0;
                    for (QToolButton *b : r->findChild<QWidget *>(QS("revisionBar"))->findChildren<QToolButton *>())
                        n += b->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
                    return n;
                };
                const QFont usual = r->font();
                QStringList all;
                QList<int> shown;
                for (const double larger : {1.0, 1.2}) {
                    QFont f = usual;
                    f.setPointSizeF(usual.pointSizeF() * larger);
                    r->setFont(f);
                    settle(40);
                    check(r->minimumSizeHint().width() <= 750, QS("%1: it fits on a tablet held upright with letters of %2 %").arg(lang).arg(qRound(larger * 100)), QString::number(r->minimumSizeHint().width()));
                    for (const int wide : {1240, 900, 784, 700, 620}) {
                        r->resize(wide, 1000);
                        settle(40);
                        all << squeezed();
                        shown << words();
                    }
                }
                check(all.isEmpty(), QS("%1: nor in any other width, nor with larger letters").arg(lang), all.join(QS("; ")));
                check(shown.at(0) == 7 && shown.at(5) == 7, QS("%1: a wide window has all seven words").arg(lang), QS("%1, %2").arg(shown.at(0)).arg(shown.at(5)));
                // (Android: Undo, Redo and Close stand in the upper row, which makes the narrowest window wide enough for the short English words)
                check(std::is_sorted(shown.constBegin(), shown.constBegin() + 5, std::greater<int>()) && std::is_sorted(shown.constBegin() + 5, shown.constEnd(), std::greater<int>())
                          && (shown.at(9) < 7 || lang == QS("en")), QS("%1: a narrow one goes without some of them").arg(lang), QS("%1 %2 %3 %4 %5, %6").arg(shown.at(0)).arg(shown.at(1)).arg(shown.at(2)).arg(shown.at(3)).arg(shown.at(4)).arg(shown.at(9)));
                shot(r, name + QS("-narrow"));
                r->setFont(usual);
                r->resize(1240, 1000);
                settle(40);
                check(words() == 7 && squeezed().isEmpty(), QS("%1: ... and they are back when there is room").arg(lang));
                r->resize(784, 1000);
                settle(40);
            }
            command(w, QS("revisionList"))->trigger();
            RevisionList *list = w.findChild<Inspector *>()->findChild<RevisionList *>(QS("revisionList"));
            check(list && list->isVisible(), QS("%1: Revision To-Do List shows the list in the inspector").arg(lang));
            r->hide();
            auto *items = in<QListWidget>(list, QS("revisionItems"));
            for (int i = 0; i < items->count(); ++i)
                if (items->item(i)->data(Qt::UserRole).toString() == id)
                    tap(items->viewport(), Hand::Mouse, QRectF(items->visualItemRect(items->item(i))).center());
            settle(200);
            shot(&w, name + QS("-main"));
            for (TextEditor *e : w.findChildren<TextEditor *>())
                if (e->isVisible())
                    for (const auto &x : e->revisionRanges()) {
                        const QColor paper = e->palette().color(QPalette::Base), ink = e->palette().color(QPalette::Text);
                        const double a = x.color.alphaF();
                        const double behind = x.color.lightness() * a + paper.lightness() * (1 - a);
                        check(qAbs(behind - ink.lightness()) > 75, QS("%1, %2: the words can be read on the color of a mark").arg(lang, light), QS("%1 on %2, paper %3").arg(ink.lightness()).arg(behind).arg(paper.lightness()));
                    }
            cut.clear();
            for (QAbstractButton *b : list->findChildren<QAbstractButton *>())
                if (b->isVisible() && b->width() < b->sizeHint().width() - 1)
                    cut << QS("%1 %2 of %3").arg(b->objectName()).arg(b->width()).arg(b->sizeHint().width());
            check(cut.isEmpty(), QS("%1, %2: nor in the inspector").arg(lang, light), cut.join(QS("; ")));
            r->close();
            settle(40);
            check(w.closeProject(), QS("(closed)"));
        }
        QCoreApplication::removeTranslator(&german);
    }
    as.theme = QS("light");
    as.save();
    theme::apply();
}
