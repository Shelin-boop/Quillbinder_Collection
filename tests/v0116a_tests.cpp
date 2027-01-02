// Android 0.116.0: what is Android's own in the new functions of 0.116. The functions themselves have suites of their own (v0116s, v0116r, ...).
// The revision pass:
//   - the window on a tablet held upright: every button whole, in German, a button that closes it
//   - a touch goes the way it goes on a tablet, through the program's filter for the fingers (android/MobileTouch.cpp): one finger turns the pages, two
//     zoom once and not twice and take the page along under them, the list scrolls as far as the finger goes
//   - the on-screen keyboard: what belongs to a mark stands above it with its buttons, a tap on them is not lost when the keyboard closes
//   - Android's Back closes first what is open beside the mark, then the window
//   - a large zoom needs no more memory than a small one
//   - a note that is being typed is kept: a moment after the typing stops, and when Android puts the program away
// The story window (who appears where, the plot grid, the timeline):
//   - held upright the details are below the table, every button is whole and large enough for a finger, one of them closes the window
//   - a finger scrolls the table, a tap chooses a cell, the next one opens it
//   - a note that is being typed is kept when Android puts the program away, and the writer goes on with it
// A list one can also write in: the end that it adds to a word is marked, and the next letters take its place.
//
//   ./qb_v0116a_tests /tmp/shots
#include "v0116r_common.h"

#include "android/Mobile.h"
#include "compile/PageBook.h"
#include "core/Objects.h"
#include "core/StoryBoard.h"
#include "ui/AppSettings.h"
#include "ui/FontBox.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/MainWindow.h"
#include "ui/PenInput.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"
#include "ui/RevisionWindow.h"
#include "ui/StoryPages.h"
#include "ui/StoryWindow.h"
#include "ui/Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QComboBox>
#include <QCompleter>
#include <QIcon>
#include <QInputDialog>
#include <QImage>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleFactory>
#include <QTabBar>
#include <QTabWidget>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>
#include <QVBoxLayout>

#include <limits>

using namespace qb;
using revision::Kind;
using revision::Mark;
using revision::Marks;

int failures = 0;
QString outDir;

bool check(bool ok, const QString &what, const QString &detail)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
    return ok;
}

void settle(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QS(".png")); }

// An invented book: three chapters with two scenes each
Book makeBook(const QString &dir, int chapters, int paragraphs)
{
    static const char *const kText[] = {
        "Marten carried the ladder down the quay before the gulls were awake, and nobody asked him where he was going.",
        "The tide was low. The boats lay on the mud like tired animals, and the wind smelled of tar and a little of oranges.",
        "Ilse wrote every lamp into the ledger: the hour, the oil, the weather, and the name of the man who had lit it.",
        "Behind the fish market a door stood open that had been locked since spring.",
    };
    Book b;
    QString err;
    b.project = Project::create(dir, QS("The Lamplighter's Ledger"), &err);
    if (!b.project) {
        check(false, QS("(the book was made)"), err);
        return b;
    }
    Project *p = b.project.get();
    for (int c = 0; c < chapters; ++c) {
        BinderItem *folder = p->model()->createItem(p->draft(), -1, ItemType::Folder, QS("Chapter %1").arg(c + 1));
        b.chapters << folder;
        for (int s = 0; s < 2; ++s) {
            BinderItem *scene = p->model()->createItem(folder, -1, ItemType::Text, QS("Scene %1.%2").arg(c + 1).arg(s + 1));
            b.scenes << scene;
            QStringList text;
            for (int i = 0; i < paragraphs; ++i)
                text << QString::fromLatin1(kText[(i + s + c) % 4]) + QS(" It was the %1th of October.").arg(4 + i);
            QTextCursor(p->docs()->text(scene->id)).insertText(text.join(QLatin1Char('\n')));
        }
    }
    return b;
}

// ---------------------------------------------------------------- hands, as Android's part of Qt tells of them: the window gets the touch, whoever is under it

static QPointingDevice *screen()
{
    static QPointingDevice *d = QTest::createTouchDevice();
    return d;
}
static QPoint inWindow(QWidget *w, const QPointF &p) { return w->mapTo(w->window(), p.toPoint()); }
static void fingerAsItIs(QWidget *w, const QPointF &a, const QPointF &b, int ms = 120, int restAtEnd = 80)
{
    QWindow *win = w->window()->windowHandle();
    const auto at = [&](double f) { return inWindow(w, a + (b - a) * f); };
    QTest::touchEvent(win, screen()).press(1, at(0), win);
    for (int i = 1; i <= 12; ++i) {
        QTest::qWait(ms / 12);
        QTest::touchEvent(win, screen()).move(1, at(i / 12.0), win);
    }
    QTest::qWait(restAtEnd); // (a finger that stood still before it went up throws nothing)
    QTest::touchEvent(win, screen()).release(1, at(1), win);
    settle(60);
}
static void finger(QWidget *w, const QPointF &a, const QPointF &b, int ms = 120, int restAtEnd = 80)
{
    PenInput::instance().reset();
    fingerAsItIs(w, a, b, ms, restAtEnd);
}
static void tap(QWidget *w, const QPointF &p)
{
    PenInput::instance().reset();
    QWindow *win = w->window()->windowHandle();
    QTest::touchEvent(win, screen()).press(1, inWindow(w, p), win);
    QTest::qWait(60);
    QTest::touchEvent(win, screen()).release(1, inWindow(w, p), win);
    settle(60);
}
static void tap(QWidget *w) { tap(w, QPointF(w->rect().center())); }
static void two(QWidget *w, QPointF a, QPointF b, QPointF a2, QPointF b2)
{
    PenInput::instance().reset();
    QWindow *win = w->window()->windowHandle();
    const auto at = [&](QPointF from, QPointF to, double f) { return inWindow(w, from + (to - from) * f); };
    QTest::touchEvent(win, screen()).press(1, at(a, a2, 0), win);
    QTest::touchEvent(win, screen()).move(1, at(a, a2, 0), win).press(2, at(b, b2, 0), win);
    for (int i = 1; i <= 16; ++i) {
        QTest::qWait(8);
        QTest::touchEvent(win, screen()).move(1, at(a, a2, i / 16.0), win).move(2, at(b, b2, i / 16.0), win);
    }
    QTest::touchEvent(win, screen()).release(1, at(a, a2, 1), win).release(2, at(b, b2, 1), win);
    settle(60);
}

static bool until(const std::function<bool()> &f, int ms = 8000) { return QTest::qWaitFor(f, ms); }

static RevisionWindow *openPages(MainWindow &w)
{
    QAction *a = w.findChild<QAction *>(QS("revisionPass"));
    if (!check(a && a->isEnabled(), QS("(the command is there)")))
        return nullptr;
    a->trigger();
    RevisionWindow *r = nullptr;
    until([&] {
        for (QWidget *t : QApplication::topLevelWidgets())
            if (auto *x = qobject_cast<RevisionWindow *>(t); x && x->isVisible())
                r = x;
        return r && r->pages()->book() && !r->isMaking();
    });
    check(r && r->pages()->book(), QS("(the pages are shown)"));
    settle(200);
    return r;
}

static QString markSomething(RevisionWindow *r, int line)
{
    // (by the program's own way for a marked passage; the hands have their checks in v0116r)
    const auto lines = r->pages()->book()->lines(r->pages()->page());
    const int had = r->list()->shown().size();
    emit r->pages()->marked(lines.at(line).from, lines.at(line).to, RevisionPages::Source::Finger);
    settle(80);
    check(r->bubble()->isVisible() && r->list()->shown().size() == had + 1, QS("(a line is marked)"));
    return r->bubble()->id();
}

static void back(QWidget *w)
{
    QTest::keyClick(w, Qt::Key_Back);
    settle(80);
}

// ---------------------------------------------------------------- the revision pass

static void revisionPass(const QString &dir)
{
    QString open;
    {
        Book b = makeBook(dir + QS("/book"), 3, 24);
        QString err;
        check(b.project->save(&err), QS("(the book is saved)"), err);
        open = b.project->displayFile();
    }
    QTranslator german, ofQt;
    for (const bool de : {false, true}) {
        const QString in = de ? QS("German: ") : QS("English: ");
        if (de) {
            check(german.load(QS(":/translations/quillbinder_de.qm")), QS("(the German texts)"));
            QCoreApplication::installTranslator(&german);
            if (ofQt.load(QS(":/translations/qt_de.qm")))
                QCoreApplication::installTranslator(&ofQt);
        }
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        check(w.openProject(open), QS("(the book is open)"));
        settle(300);
        mobile::installTouch();
        RevisionWindow *r = openPages(w);
        if (!r)
            return;
        Marks *marks = w.project()->revisionMarks();
        RevisionPages *v = r->pages();
        QWidget *on = v->viewport();

        // ---- upright: every button whole, in two rows, and one that closes the window
        r->showNormal();
        r->resize(784, 1180);
        r->list()->hide();
        settle(200);
        QStringList cut, small;
        for (QAbstractButton *b : r->findChildren<QAbstractButton *>()) {
            if (!b->isVisible() || b->objectName().startsWith(QS("qt_")))
                continue;
            if (b->width() < b->sizeHint().width() || !r->rect().contains(QRect(b->mapTo(r, QPoint(0, 0)), b->size())))
                cut << QS("%1 %2 of %3").arg(b->objectName()).arg(b->width()).arg(b->sizeHint().width());
            if (b->height() < 30 || b->width() < 30)
                small << QS("%1 %2x%3").arg(b->objectName()).arg(b->width()).arg(b->height());
        }
        check(cut.isEmpty() && r->width() <= 784, in + QS("on a tablet held upright every button is whole"), cut.join(QS("; ")) + QS(" window %1").arg(r->width()));
        check(small.isEmpty(), in + QS("... and large enough for a finger"), small.join(QS("; ")));
        auto *close = r->findChild<QPushButton *>(QS("revisionClose"));
        check(close && close->isVisible() && !r->findChild<QWidget *>(QS("windowClose")), in + QS("a button closes the window (a tablet has no title bar)"));
        check(close && close->text() == (de ? QS("Schlie\u00dfen") : QS("Close")), in + QS("... with its name in the writer's language"), close ? close->text() : QString());
        shot(r, de ? QS("v0116a-upright-de") : QS("v0116a-upright-en"));
        if (de) {
            const QPointer<RevisionWindow> there(r);
            tap(close);
            check(until([&] { return !there || !there->isVisible(); }, 2000), in + QS("... and a tap on it does"));
            check(w.closeProject(), QS("(closed)"));
            QCoreApplication::removeTranslator(&german);
            QCoreApplication::removeTranslator(&ofQt);
            continue;
        }

        // ---- fingers
        v->setPage(0);
        settle(100);
        finger(on, QPointF(600, 500), QPointF(200, 510));
        check(v->page() > 0, QS("One finger turns the page"), QString::number(v->page()));
        finger(on, QPointF(200, 500), QPointF(600, 510));
        check(v->page() == 0, QS("... and back"), QString::number(v->page()));
        const QPointF mid(on->width() / 2.0, on->height() / 2.0);
        const double whole = v->scale();
        two(on, mid - QPointF(80, 0), mid + QPointF(80, 0), mid - QPointF(160, 0), mid + QPointF(160, 0));
        check(qAbs(v->scale() / whole - 2) < 0.12, QS("Two fingers twice as far apart make the page twice as large (not four times)"), QString::number(v->scale() / whole));
        // what is under the two fingers goes along with them
        v->horizontalScrollBar()->setValue(v->horizontalScrollBar()->maximum() / 2);
        v->verticalScrollBar()->setValue(v->verticalScrollBar()->maximum() / 2);
        const QPointF before = v->pageRect(v->page()).topLeft();
        two(on, mid + QPointF(-60, 100), mid + QPointF(60, 100), mid + QPointF(-60, -50), mid + QPointF(60, -50));
        const QPointF way = v->pageRect(v->page()).topLeft() - before;
        check(qAbs(way.y() + 150) < 25 && qAbs(way.x()) < 12, QS("Two fingers take the enlarged page along, as far as they go"), QS("%1, %2").arg(way.x()).arg(way.y()));
        const double y = v->pageRect(v->page()).top();
        finger(on, mid, mid + QPointF(0, 120));
        check(qAbs(v->pageRect(v->page()).top() - y - 120) < 12, QS("... so does one finger"), QString::number(v->pageRect(v->page()).top() - y));

        // ---- a pen that goes up and does not hover afterwards (as Android tells of it, with Qt's own events beside that)
        {
            v->setZoom(0);
            v->setPage(0);
            settle(1100);
            auto &pen = PenInput::instance();
            pen.reset();
            static QPointingDevice stylus(QS("the pen"), 77, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                          QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
            const auto one = [&](QEvent::Type type, const QPointF &p) {
                const bool down = type != QEvent::TabletRelease;
                PenInput::Sample x;
                x.told = true;
                x.inRange = x.tipDown = down;
                pen.feed(x);
                QTabletEvent e(type, &stylus, p, on->mapToGlobal(p), down ? 0.5 : 0, 0, 0, 0, 0, 0, Qt::NoModifier, type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton);
                QApplication::sendEvent(on, &e);
                QTest::qWait(10);
            };
            const auto lines = v->book()->lines(0);
            const QRectF where(v->toView(0, lines.at(1).box.topLeft()), v->toView(0, lines.at(1).box.bottomRight()));
            const int had = r->list()->shown().size();
            for (int i = 0; i <= 10; ++i)
                one(!i ? QEvent::TabletPress : i < 10 ? QEvent::TabletMove : QEvent::TabletRelease, where.center() + QPointF((i - 5) * where.width() / 14, 0));
            check(until([&] { return r->list()->shown().size() == had + 1; }, 2000), QS("(a pen has marked words)"), QString::number(r->list()->shown().size() - had));
            r->bubble()->hide();
            check(pen.inUse(1000), QS("The hand that holds the pen turns no page just afterwards"));
            settle(1100);
            check(!pen.inUse(1000), QS("... and a moment later the pen has gone"));
            fingerAsItIs(on, QPointF(600, 500), QPointF(200, 510));
            check(v->page() > 0, QS("... so a finger turns the page"), QString::number(v->page()));
            pen.reset();
        }

        // ---- memory
        v->setZoom(5);
        settle(500);
        const double at5 = v->scale();
        for (int i = 0; i < 8; ++i) {
            v->turn(1);
            settle(250);
        }
        check(qAbs(at5 - 5 * 96 / 25.4) < 0.1 && v->keptPixels() <= 36e6, QS("At the largest zoom the pages take at most 144 MB"), QS("%1 million pixels").arg(v->keptPixels() / 1e6));
        {
            QImage seen = on->grab().toImage().convertToFormat(QImage::Format_Grayscale8);
            QElapsedTimer t;
            t.start();
            on->repaint();
            const qint64 took = t.elapsed();
            int ink = 0;
            for (int yy = 0; yy < seen.height(); yy += 3)
                for (int xx = 0; xx < seen.width(); xx += 3)
                    ink += qGray(seen.pixel(xx, yy)) < 100;
            check(took < 120, QS("... and a part of a page is painted in %1 ms").arg(took));
            v->verticalScrollBar()->setValue(v->verticalScrollBar()->maximum() / 4);
            v->horizontalScrollBar()->setValue(v->horizontalScrollBar()->maximum() / 2);
            settle(80);
            shot(r, QS("v0116a-zoom5"));
            Q_UNUSED(ink)
        }
        // the same picture, painted straight away or by way of a kept one
        v->setZoom(1.6);
        settle(300);
        const QImage kept = on->grab().toImage().convertToFormat(QImage::Format_RGB32);
        check(v->keptPixels() > 0, QS("(the page is kept as a picture)"), QString::number(v->keptPixels()));
        {
            // (in the pixels of the screen: a tablet's screen has more of them than the window counts)
            QImage plain(kept.size(), QImage::Format_RGB32);
            plain.setDevicePixelRatio(kept.devicePixelRatio());
            plain.fill(Qt::white);
            QPainter p(&plain);
            p.translate(v->pageRect(v->page()).topLeft());
            v->book()->paint(&p, v->page(), v->scale());
            p.end();
            qint64 differ = 0, dark = 0;
            const int edge = qCeil(30 * kept.devicePixelRatio());
            for (int yy = edge; yy < kept.height() - edge; ++yy)
                for (int xx = edge; xx < kept.width() - edge; ++xx) {
                    const int g1 = qGray(kept.pixel(xx, yy)), g2 = qGray(plain.pixel(xx, yy));
                    dark += g1 < 128;
                    differ += qAbs(g1 - g2) > 90;
                }
            check(dark > 500 && differ * 20 < dark, QS("A page painted straight away looks as the kept picture of it"), QS("%1 of %2 dark points differ").arg(differ).arg(dark));
        }
        v->setZoom(0);
        v->setPage(0);
        settle(300);

        // ---- the on-screen keyboard
        int keys = std::numeric_limits<int>::max();
        mobile::setKeyboardTopForTest([&keys] { return keys; });
        r->resize(1280, 760);
        r->move(0, 0);
        r->list()->hide();
        settle(200);
        const int n = int(v->book()->lines(v->page()).size());
        const QString id = markSomething(r, n - 4); // (low on the page)
        RevisionBubble *bubble = r->bubble();
        auto *note = bubble->findChild<QPlainTextEdit *>(QS("bubbleNote"));
        const auto endOf = [&] { return bubble->mapToGlobal(QPoint(0, bubble->height())).y(); };
        check(!note->hasFocus(), QS("After a mark with a finger no keyboard comes up"));
        tap(note->viewport());
        check(note->hasFocus(), QS("A tap into the note puts the keyboard there"));
        const QPoint place = bubble->pos();
        keys = r->mapToGlobal(QPoint(0, 400)).y();
        emit QGuiApplication::inputMethod()->visibleChanged();
        check(until([&] { return endOf() <= keys; }, 1500), QS("With the keyboard open, all that belongs to the mark stands above it"), QS("ends at %1, keyboard at %2").arg(endOf()).arg(keys));
        check(bubble->y() >= 0 && note->isVisible() && on->rect().contains(bubble->geometry().topLeft()), QS("... wholly in sight"));
        shot(r, QS("v0116a-keyboard"));
        note->insertPlainText(QS("Too many gulls."));
        auto *ok = bubble->findChild<QPushButton *>(QS("bubbleClose"));
        // (the keyboard closes as soon as the field has lost the keys; here: while the finger is still down)
        {
            QWindow *win = r->windowHandle();
            const QPoint p = inWindow(ok, ok->rect().center());
            PenInput::instance().reset();
            QTest::touchEvent(win, screen()).press(1, p, win);
            QTest::qWait(20);
            check(note->hasFocus(), QS("A finger on Close leaves the keyboard open until it is up"), QApplication::focusWidget() ? QApplication::focusWidget()->objectName() : QS("nothing"));
            keys = std::numeric_limits<int>::max();
            emit QGuiApplication::inputMethod()->visibleChanged();
            QTest::qWait(120);
            QTest::touchEvent(win, screen()).release(1, p, win);
            settle(80);
        }
        check(!bubble->isVisible() && marks->mark(id)->note == QS("Too many gulls."), QS("... and Close closes it, the note is kept"), marks->mark(id)->note);
        emit v->markOpened(id, RevisionPages::Source::Finger);
        settle(300);
        check(bubble->isVisible() && bubble->pos() == place, QS("Without the keyboard it stands beside the mark again"), QS("%1,%2 before %3,%4").arg(bubble->x()).arg(bubble->y()).arg(place.x()).arg(place.y()));

        // ---- a note by hand: the keyboard goes, the field for it is there
        tap(note->viewport());
        keys = r->mapToGlobal(QPoint(0, 400)).y();
        emit QGuiApplication::inputMethod()->visibleChanged();
        settle(200);
        auto *byHand = bubble->findChild<QAbstractButton *>(QS("bubbleByHand"));
        tap(byHand);
        auto *ink = bubble->findChild<InkNote *>(QS("revisionInk"));
        check(ink && ink->isVisible() && !note->hasFocus(), QS("By Hand opens the field for it and lets the keyboard go"));
        keys = std::numeric_limits<int>::max();
        emit QGuiApplication::inputMethod()->visibleChanged();
        settle(200);
        check(on->rect().contains(bubble->geometry()), QS("... and all of it is in sight"));
        finger(ink, QPointF(20, 30), QPointF(160, 60));
        check(!marks->mark(id)->ink.isEmpty() && v->page() == v->pageOfMark(id), QS("A finger writes in it and turns no page"));
        shot(r, QS("v0116a-by-hand"));

        // ---- a note that is being typed
        const auto inFile = [&] {
            QFile f(w.project()->folderPath() + QS("/tooldata/revision/") + id + QS(".json"));
            return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(QS("note")).toString() : QString();
        };
        note->setFocus();
        note->moveCursor(QTextCursor::End);
        QTest::keyClicks(note, QS(" Four is enough."));
        check(!inFile().contains(QS("enough")), QS("(the note is not in the file while it is typed)"), inFile());
        check(until([&] { return inFile().contains(QS("Four is enough.")); }, 3000) && note->hasFocus(), QS("A moment after the typing stops the note is in its file, and the field has the keyboard as before"), inFile());
        QTest::keyClicks(note, QS(" Or three"));
        check(mobile::saveAllNow(&w), QS("(Android puts the program away)"));
        check(inFile().endsWith(QS("Or three")), QS("... and the note is in the file at once"), inFile());

        // ---- Back
        mobile::installCare();
        back(note);
        check(!bubble->isVisible() && r->isVisible(), QS("Back closes first what belongs to the mark"));
        const QPointer<RevisionWindow> there(r);
        // (the list, before the window goes)
        r->list()->show();
        for (int i = 0; i < 18; ++i)
            emit v->marked(v->book()->lines(v->page()).at(i % (n - 1)).from, v->book()->lines(v->page()).at(i % (n - 1)).to, RevisionPages::Source::Finger);
        emit v->markOpened(id, RevisionPages::Source::Finger); // (an item that is chosen has the buttons below the list)
        bubble->done();
        r->list()->setCurrent(id);
        r->resize(1280, 500);
        settle(300);
        auto *items = r->list()->findChild<QListWidget *>(QS("revisionItems"));
        QScrollBar *bar = items->verticalScrollBar();
        bar->setValue(0);
        settle(50);
        check(bar->maximum() > 250, QS("(the list is longer than its room)"), QString::number(bar->maximum()));
        for (const char *name : {"revisionFilter", "revisionPrev", "revisionNext", "revisionDoneNext"}) {
            auto *b = r->list()->findChild<QAbstractButton *>(QLatin1String(name));
            check(b && b->isVisible() && b->height() >= 30 && b->width() >= 30, QS("The list's button %1 is large enough for a finger").arg(QLatin1String(name)), b ? QS("%1x%2").arg(b->width()).arg(b->height()) : QString());
        }
        finger(items->viewport(), QPointF(100, items->viewport()->height() - 20), QPointF(100, items->viewport()->height() - 170), 260);
        check(bar->value() > 120 && bar->value() < 175, QS("The list scrolls as far as the finger goes"), QString::number(bar->value()));
        back(v);
        check(until([&] { return !there || !there->isVisible(); }, 2000), QS("... then the window"));
        check(w.closeProject(), QS("(closed)"));
        mobile::setKeyboardTopForTest({});
    }
}

// ---------------------------------------------------------------- who appears where, the plot grid, the timeline

static void storyWindow(const QString &dir)
{
    using story::Board;
    using story::StoryWindow;
    QString open;
    QStringList scenes;
    QString map, sisters;
    {
        Book b = makeBook(dir + QS("/story"), 12, 2);
        for (BinderItem *s : b.scenes)
            scenes << s->id;
        for (const char *name : {"Marten", "Ilse"})
            b.project->objects()->create(QS("characters"), QString(), QLatin1String(name));
        Board *board = Board::of(b.project.get());
        map = board->addLine(QS("The stolen map"));
        sisters = board->addLine(QS("The two sisters"));
        board->setNote(scenes.at(0), map, QS("Marten has it in his coat."));
        QString err;
        check(board->flush(&err) && b.project->save(&err), QS("(a book with two plot lines is saved)"), err);
        open = b.project->displayFile();
    }
    mobile::installCare(); // (the sizes of a tablet)
    QTranslator german, ofQt;
    for (const bool de : {false, true}) {
        const QString in = de ? QS("German: ") : QS("English: ");
        if (de) {
            check(german.load(QS(":/translations/quillbinder_de.qm")), QS("(the German texts)"));
            QCoreApplication::installTranslator(&german);
            if (ofQt.load(QS(":/translations/qt_de.qm")))
                QCoreApplication::installTranslator(&ofQt);
        }
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        check(w.openProject(open), QS("(the book is open)"));
        settle(300);
        mobile::installTouch();
        const auto command = [&](const char *key) {
            QAction *a = w.findChild<QAction *>(QLatin1String(key));
            check(a && a->isEnabled(), QS("(the command %1 is there)").arg(QLatin1String(key)));
            if (a)
                a->trigger();
            until([&] { return StoryWindow::existing(w.project()) && StoryWindow::existing(w.project())->who()->pending() == 0; });
            return StoryWindow::existing(w.project());
        };
        StoryWindow *s = command("storyPlot");
        if (!check(s && s->isVisible(), QS("(the window is there)")))
            return;
        s->showNormal();
        s->resize(784, 1180);
        settle(300);
        // ---- upright
        for (const auto tab : {StoryWindow::AppearsTab, StoryWindow::PlotTab, StoryWindow::TimeTab}) {
            s->showTab(tab);
            settle(200);
            s->page()->showScene(scenes.at(2));
            if (tab == StoryWindow::TimeTab && !de)
                if (auto *set = s->page()->findChild<QPushButton *>(QS("timeSet")); set && set->isVisible())
                    tap(set);
            settle(200);
            const QString name = s->tabs()->tabText(int(tab));
            QWidget *page = s->page();
            const int table = s->page()->table()->mapTo(page, QPoint(0, s->page()->table()->height())).y(), panel = s->page()->panelArea()->mapTo(page, QPoint(0, 0)).y();
            check(s->width() <= 784 && panel >= table && s->page()->table()->width() > 740, in + name + QS(": on a tablet held upright the details are below the table, which has the whole width"), QS("window %1, table ends at %2, details begin at %3").arg(s->width()).arg(table).arg(panel));
            QStringList cut, small;
            for (QAbstractButton *b : s->findChildren<QAbstractButton *>()) {
                if (!b->isVisible() || b->objectName().startsWith(QS("qt_")) || qobject_cast<QAbstractItemView *>(b->parentWidget()) || b->parentWidget()->inherits("QTabBar"))
                    continue;
                const bool scrolls = s->page()->panelArea()->isAncestorOf(b);
                if (b->width() < b->sizeHint().width() || (!scrolls && !s->rect().contains(QRect(b->mapTo(s, QPoint(0, 0)), b->size())))
                    || (!scrolls && b->visibleRegion().boundingRect() != b->rect()))
                    cut << QS("%1 %2 of %3").arg(b->objectName() + b->text()).arg(b->width()).arg(b->sizeHint().width());
                if (b->height() < 30 || b->width() < 30)
                    small << QS("%1 %2x%3").arg(b->objectName() + b->text()).arg(b->width()).arg(b->height());
            }
            check(cut.isEmpty(), in + name + QS(": every button is whole"), cut.join(QS("; ")));
            check(small.isEmpty(), in + name + QS(": ... and large enough for a finger"), small.join(QS("; ")));
            check(s->tabs()->tabBar()->tabRect(0).height() >= 34, in + name + QS(": the tabs, too"), QString::number(s->tabs()->tabBar()->tabRect(0).height()));
            shot(s, QS("v0116a-story-%1-%2").arg(int(tab)).arg(de ? QS("de") : QS("en")));
        }
        auto *close = s->findChild<QPushButton *>(QS("storyClose"));
        check(close && close->isVisible() && close->text() == (de ? QS("Schlie\u00dfen") : QS("Close")) && !s->findChild<QWidget *>(QS("windowCloseBar")), in + QS("a button closes the window, and it takes no row of its own"), close ? close->text() : QString());
        if (de) {
            const QPointer<StoryWindow> there(s);
            tap(close);
            check(until([&] { return !there || !there->isVisible(); }, 2000), in + QS("... and a tap on it does"));
            check(w.closeProject(), QS("(closed)"));
            QCoreApplication::removeTranslator(&german);
            QCoreApplication::removeTranslator(&ofQt);
            continue;
        }

        // ---- a scene is taken out of the list below the timeline (what Android makes of the drag is for the system test, A-W17)
        s->showTab(StoryWindow::TimeTab);
        settle(200);
        {
            QListWidget *list = s->time()->undated();
            struct Drags : QObject { // (a view's drag is a child of the view)
                int count = 0;
                bool eventFilter(QObject *, QEvent *e) override
                {
                    count += e->type() == QEvent::ChildAdded;
                    return false;
                }
            } drags;
            list->installEventFilter(&drags);
            QWindow *win = s->windowHandle();
            QWidget *under = list->viewport();
            const auto pull = [&](int item, int rest) {
                PenInput::instance().reset();
                const QPoint from = list->visualItemRect(list->item(item)).center(), to = from - QPoint(0, 300);
                drags.count = 0;
                QTest::touchEvent(win, screen()).press(1, inWindow(under, from), win);
                QTest::qWait(rest);
                for (int i = 1; i <= 12; ++i) {
                    QTest::touchEvent(win, screen()).move(1, inWindow(under, from + (to - from) * i / 12), win);
                    QTest::qWait(8);
                }
                QTest::touchEvent(win, screen()).release(1, inWindow(under, to), win);
                settle(60);
            };
            check(list->count() > 4, QS("(scenes without a date)"), QString::number(list->count()));
            pull(3, 400);
            check(drags.count == 1, QS("A finger that rests on a scene without a date takes it along"), QString::number(drags.count));
            list->removeEventFilter(&drags);
        }

        // ---- a finger on the plot grid
        s->showTab(StoryWindow::PlotTab);
        settle(200);
        story::PlotPage *plot = s->plot();
        QWidget *on = plot->table()->viewport();
        QScrollBar *bar = plot->table()->verticalScrollBar();
        bar->setValue(0);
        check(bar->maximum() > 0, QS("(the table is longer than the window)"), QString::number(bar->maximum()));
        const QPoint mid(on->width() / 4, on->height() / 2);
        const QModelIndex chosen = plot->table()->currentIndex();
        finger(on, mid, mid - QPointF(0, 120));
        check(bar->value() > 0 && plot->table()->currentIndex() == chosen && !plot->cellEditor(), QS("A finger scrolls the table and chooses nothing"), QString::number(bar->value()));
        const int row = plot->model()->rowOf(scenes.at(4)), column = int(plot->model()->lines().size()) - 1;
        const QModelIndex cell = plot->model()->index(row, column);
        plot->table()->scrollTo(cell);
        settle(100);
        tap(on, plot->table()->visualRect(cell).center());
        check(plot->table()->currentIndex() == cell && !plot->cellEditor() && plot->scene() == scenes.at(4), QS("A tap chooses a cell"));
        settle(700); // (no double tap)
        tap(on, plot->table()->visualRect(cell).center());
        check(until([&] { return plot->cellEditor() != nullptr; }, 2000), QS("... the next one opens it"));
        QPointer<QPlainTextEdit> field = plot->cellEditor();
        if (!field)
            return;
        // ---- a note that is being typed
        Board *board = s->board();
        const QString line = plot->model()->lines().at(column).id;
        const auto inFile = [&](int scene, const QString &words) {
            QFile f(w.project()->folderPath() + QLatin1Char('/') + Board::filesOf(scenes.at(scene)).value(1));
            return f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).contains(words);
        };
        QTest::keyClicks(field, QS("Ilse finds the letter"));
        check(board->note(scenes.at(4), line).isEmpty(), QS("(the note is still being typed)"));
        check(mobile::saveAllNow(&w), QS("(Android puts the program away)"));
        check(board->note(scenes.at(4), line) == QS("Ilse finds the letter") && !board->isDirty() && inFile(4, QS("Ilse finds the letter")), QS("... and the note is in the project's files"), board->note(scenes.at(4), line));
        check(field && plot->cellEditor() == field && field->toPlainText() == QS("Ilse finds the letter"), QS("... its field is still open"));
        for (int i = 0; i < 6; ++i)
            QTest::keyClick(field, Qt::Key_Backspace);
        QTest::keyClicks(field, QS("map"));
        QTest::keyClick(field, Qt::Key_Return);
        settle(100);
        check(!plot->cellEditor() && board->note(scenes.at(4), line) == QS("Ilse finds the map"), QS("... and the writer goes on with it: the note is what stands there at the end"), board->note(scenes.at(4), line));
        // a field of the details
        plot->showScene(scenes.at(6));
        QPlainTextEdit *note = plot->noteField(line);
        note->setFocus();
        QTest::keyClicks(note, QS("The ledger"));
        check(mobile::saveAllNow(&w) && inFile(6, QS("The ledger")), QS("A note in the details is kept in the same way"), board->note(scenes.at(6), line));
        // ---- Back, with a note that is being typed
        plot->table()->setCurrentIndex(plot->model()->index(plot->model()->rowOf(scenes.at(8)), column));
        plot->table()->edit(plot->table()->currentIndex());
        check(plot->cellEditor(), QS("(a cell is open)"));
        QTest::keyClicks(plot->cellEditor(), QS("A knock at night"));
        const QPointer<StoryWindow> there(s);
        back(plot->cellEditor());
        check(until([&] { return !there || !there->isVisible(); }, 2000), QS("Back closes the window"));
        check(board->note(scenes.at(8), line) == QS("A knock at night"), QS("... and the note is kept"), board->note(scenes.at(8), line));
        check(w.closeProject(), QS("(closed)"));
    }
}

// The window Transfer Hosting... of a project that has a main server: two long sentences above the list. On a tablet held upright they made the window
// wider than the screen (a line of an input dialog is not broken by itself)
static void transferWindow()
{
    struct Fake : livesync::FakeLiveSyncControl {
        QString handed;
        QList<livesync::AccessEntry> access(const QString &) const override
        {
            QList<livesync::AccessEntry> out;
            for (const char *name : {"Quill Server", "Desk by the Window"}) {
                livesync::AccessEntry e;
                e.deviceId = QS("id of ") + QLatin1String(name);
                e.name = QLatin1String(name);
                e.role = livesync::AccessEntry::Editor;
                e.online = true;
                out << e;
            }
            return out;
        }
        QString mainServer(const QString &) const override { return QS("Quill Server"); }
        void transferHosting(const QString &, const QString &device) override { handed = device; }
    } fake;
    livesync::setLiveSyncControl(&fake);
    mobile::installCare();
    const QFont before = QApplication::font();
    QTranslator german;
    for (const bool de : {false, true}) {
        const QString in = de ? QS("German: ") : QS("English: ");
        if (de && german.load(QS(":/translations/quillbinder_de.qm")))
            QCoreApplication::installTranslator(&german);
        for (const bool narrow : {false, true}) {
            QMainWindow w;
            w.resize(800, 1200);
            w.show();
            const int screen = w.screen()->availableGeometry().width();
            if (narrow) { // (the letters so large that the longer sentence is a third wider than the screen)
                QFont f = before;
                const QString line = QCoreApplication::translate("LiveSync", "The server \"%1\" hosts this project whenever it is there.\nAnother device that you choose here keeps hosting it, until you hand it to the server again.").section(QLatin1Char('\n'), 1);
                f.setPixelSize(qMax(8, int(20.0 * screen * 1.33 / [&] { QFont g = before; g.setPixelSize(20); return QFontMetricsF(g).horizontalAdvance(line); }())));
                QApplication::setFont(f);
            }
            fake.handed.clear();
            QString seen;
            bool inside = false, whole = false;
            QTimer::singleShot(400, &w, [&] {
                auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                if (!d)
                    return;
                auto *text = d->findChild<QLabel *>();
                auto *list = d->findChild<QComboBox *>();
                seen = QS("window %1 x %2 on a screen of %3").arg(d->width()).arg(d->height()).arg(screen);
                inside = d->width() <= screen && d->rect().contains(QRect(list->mapTo(d, QPoint(0, 0)), list->size()));
                whole = text && text->height() >= text->heightForWidth(text->width()) && text->text().contains(QS("Quill Server"));
                shot(d, QS("transfer-%1-%2").arg(narrow ? QS("narrow") : QS("wide"), de ? QS("de") : QS("en")));
                list->setCurrentIndex(1);
                d->accept();
            });
            const bool done = livesync::transferHostingFlow(&w, QS("project"));
            QApplication::setFont(before);
            check(inside && whole, in + (narrow ? QS("Transfer Hosting... with letters that are too large for one line: the window stays on the screen, and all of the text is in it")
                                                : QS("Transfer Hosting... of a project with a main server: all of the text is in the window")), seen);
            check(done && fake.handed == QS("id of Desk by the Window"), in + QS("... and the device that was chosen gets the project"), fake.handed);
        }
    }
    QCoreApplication::removeTranslator(&german);
    livesync::setLiveSyncControl(nullptr);
}

// A list one can also write in adds the end of an entry while one writes. In an Android program Qt leaves that end unmarked, so the next letters came
// before it, not in its place: "Evening" in the field for the time of a scene became a mixture of both (v0116t on the emulated tablet, 2027-01-02).
// Qt for a computer marks it always: there only the first line of each field here fails without the repair.
static void addedEnds()
{
    mobile::installCare();
    QMainWindow w;
    auto *all = new QWidget;
    auto *column = new QVBoxLayout(all);
    auto *list = new QComboBox; // (as the time of a scene, and a choice in the sheet of a character)
    list->setEditable(true);
    list->setInsertPolicy(QComboBox::NoInsert);
    list->addItems({QString(), QS("Morning"), QS("Evening"), QS("good friend")});
    auto *fonts = new FontBox(nullptr);
    auto *plain = new QLineEdit;
    plain->setCompleter(new QCompleter(QStringList{QS("Evening")}, plain)); // (its list opens below: nothing is added)
    for (QWidget *f : std::initializer_list<QWidget *>{list, fonts, plain})
        column->addWidget(f);
    w.setCentralWidget(all);
    w.resize(600, 400);
    w.show();
    QTest::qWait(200);
    const auto asks = [](const QWidget *f) { return f->inputMethodHints().testFlag(Qt::ImhNoPredictiveText); };
    check(asks(list) && asks(list->lineEdit()), QS("A list one can write in asks the keyboard for no suggestions: only then Qt marks the end that is added"));
    check(asks(fonts) && asks(fonts->lineEdit()), QS("... and so does the list of the fonts"));
    check(!asks(plain), QS("... a field whose suggestions stand in a list below it keeps those of the keyboard"));
    QLineEdit *e = list->lineEdit();
    e->setFocus();
    const auto byKeys = [&](const QString &text) {
        e->selectAll();
        QTest::keyClicks(e, text);
        return e->text();
    };
    QString got = byKeys(QS("E"));
    check(got == QS("Evening") && e->selectedText() == QS("vening"), QS("After the first letter the rest is there and marked"), got + QS(" / ") + e->selectedText());
    got = byKeys(QS("Evening"));
    check(got == QS("Evening"), QS("A word of the list, written letter by letter"), got);
    got = byKeys(QS("good neighbor"));
    check(got == QS("good neighbor"), QS("... and one that begins like one of the list"), got);
    // the same from the on-screen keyboard: each letter as a text that it hands over
    e->selectAll();
    for (const QChar c : QS("good neighbor")) {
        QInputMethodEvent ev;
        ev.setCommitString(QString(c));
        QApplication::sendEvent(e, &ev);
    }
    check(e->text() == QS("good neighbor"), QS("... also from the on-screen keyboard"), e->text());
    const QString family = fonts->itemText(fonts->count() - 1);
    e = fonts->lineEdit();
    e->setFocus();
    got = byKeys(family);
    check(!family.isEmpty() && got == family, QS("The name of a font"), got);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0116aTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0116aTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QS(":/icons"));
    QIcon::setThemeName(QS("qbicons"));
    QIcon::setFallbackThemeName(QS("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QS("light");
    as.spellCheck = false;
    as.autosaveSeconds = 3600;
    as.backupOnClose = as.backupOnOpen = false;
    as.save();
    theme::apply();
    const QByteArray only = qgetenv("QB_V0116A_PART"); // (revision, story, transfer, ends)
    if (only.isEmpty() || only == "revision")
        revisionPass(home.path());
    if (only.isEmpty() || only == "story")
        storyWindow(home.path());
    if (only.isEmpty() || only == "transfer")
        transferWindow();
    if (only.isEmpty() || only == "ends")
        addedEnds();
    std::printf("%d failure(s)\n", failures);
    return failures ? 2 : 0;
}
