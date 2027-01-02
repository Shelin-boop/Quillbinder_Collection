// The functions of 0.106.0 (rc6) (xvfb-run -a ./qb_v0106a_tests /tmp/shots; exit code = number of failed checks):
//   - 253 (Co-Op): a watching device counts the live text, at most once a second, and shows it without keeping it
//   - 254: toolbars at the panes' sides (ui/SideBar.h), each upright toolbar where it was put (barplaces::columnTops), hidden
//     with its pane, the turned stand-ins of the wide boxes (ui/TurnedBox.h), Place This Toolbar, the places after a new load
//   - 255: the welcome project's page on the toolbars, with its picture in every language (outline: pictures)
//   - 256, 257: the built-in profile Shelin's has its icon bar; Save as Standard Set and Standard Set (ui/IconDialogs.h)
//   - issue #102: the Status toolbar upright shows the status of the chosen document at once
//   - 258: full screen without the menu bar: the Menus button, Escape, the start option, the shortcuts with the menu bar hidden
// QB_WELCOME_PICTURE=<file.jpg> (with QB_LANGUAGE=<code>): makes the welcome project's toolbar picture of that language and does
// nothing else (resources/welcome/README-pictures.md).
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/OutlineProject.h"
#include "core/Project.h"
#include "core/SettingsLayer.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/BarDock.h"
#include "ui/BarPlaces.h"
#include "ui/GripBar.h"
#include "ui/IconDialogs.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/Profiles.h"
#include "ui/SideBar.h"
#include "ui/Theme.h"
#include "ui/TurnedBox.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QSplitter>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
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
static bool waitFor(const std::function<bool()> &cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms)
        settle(20);
    return cond();
}

// ------------------------------------------------------------------ 253
static void liveCount(const QString &tmp)
{
    std::printf("== 253: a watcher's word count follows the live text, at most once a second\n");
    QString err;
    auto p = Project::create(tmp + QStringLiteral("/coop"), QStringLiteral("Count Suite"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return;
    }
    BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    p->docs()->text(a->id)->setPlainText(QStringLiteral("One two three."));
    p->save(&err);
    settle(800); // (the count of the writing above)
    const int kept = a->wordCount;
    check(kept == 3 && p->docs()->wordsShown(a) == 3 && !p->docs()->hasLiveCounts(a->id),
          QStringLiteral("(a document counted as usual: its own count is shown)"), QString::number(kept));
    QSignalSpy counted(p->docs(), &DocumentStore::countsUpdated);
    QElapsedTimer t;
    t.start();
    check(p->docs()->applyLive(a->id, {qMakePair(14, qMakePair(0, QStringLiteral(" Four five.")))}),
          QStringLiteral("(the live edit goes into the watcher's document)"));
    check(waitFor([&] { return p->docs()->hasLiveCounts(a->id); }, 600) && p->docs()->wordsShown(a) == 5,
          QStringLiteral("the first live edit is counted at once: 5 words shown"), QString::number(p->docs()->wordsShown(a)));
    check(a->wordCount == kept && !p->docs()->hasDirty(),
          QStringLiteral("the live count is not kept: the item keeps the count of the last commit, nothing to save"));
    // edits every 100 ms for 2.5 s: counted at most once a second
    const int before = int(counted.count());
    int pos = 25;
    for (int i = 0; i < 25; ++i) {
        p->docs()->applyLive(a->id, {qMakePair(pos, qMakePair(0, QStringLiteral(" w")))});
        pos += 2;
        settle(100);
    }
    const int during = int(counted.count()) - before;
    check(during >= 2 && during <= 4, QStringLiteral("25 edits in 2.5 s: counted 2 to 4 times (at most once a second)"),
          QString::number(during));
    check(waitFor([&] { return p->docs()->wordsShown(a) == 30; }, 1500),
          QStringLiteral("within a second of the last edit the count is the live text's: 30 words"),
          QString::number(p->docs()->wordsShown(a)));
    // the writer's commit: the document is read from its file and its own count shows again
    p->docs()->reload(a->id);
    check(!p->docs()->hasLiveCounts(a->id) && p->docs()->wordsShown(a) == a->wordCount,
          QStringLiteral("reading the commit drops the live count: the item's own count shows again"));
    p->docs()->applyLive(a->id, {qMakePair(0, qMakePair(0, QStringLiteral("Zero ")))});
    waitFor([&] { return p->docs()->hasLiveCounts(a->id); }, 1500);
    QTextCursor typing(p->docs()->text(a->id));
    typing.movePosition(QTextCursor::End);
    typing.insertText(QStringLiteral(" typed"));
    check(waitFor([&] { return !p->docs()->hasLiveCounts(a->id); }, 1500) && p->docs()->wordsShown(a) == a->wordCount,
          QStringLiteral("this device types (it took the token): its own count again, from its own text"));
    // a document with a live count that is unloaded (not shown, the memory needed elsewhere): its live count goes with it
    BinderItem *b = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"));
    p->docs()->text(b->id)->setPlainText(QStringLiteral("Alpha beta."));
    p->save(&err);
    settle(800);
    p->docs()->setShownProbe([](QSet<const QTextDocument *> *) { return true; }); // (nothing is shown)
    p->docs()->applyLive(b->id, {qMakePair(11, qMakePair(0, QStringLiteral(" Gamma delta epsilon.")))});
    waitFor([&] { return p->docs()->hasLiveCounts(b->id); }, 1500);
    check(p->docs()->wordsShown(b) == 5 && b->wordCount == 2, QStringLiteral("(the second document: 5 words live, 2 of its own)"),
          QString::number(p->docs()->wordsShown(b)));
    QSignalSpy again(p->docs(), &DocumentStore::countsUpdated);
    const int gone = p->docs()->unloadUnused(0);
    check(gone >= 1 && !p->docs()->hasLiveCounts(b->id) && p->docs()->wordsShown(b) == b->wordCount,
          QStringLiteral("unloaded: no live count is left behind, its own count shows again"), QString::number(p->docs()->wordsShown(b)));
    bool told = false;
    for (const QList<QVariant> &args : again)
        told = told || args.value(0).toString() == b->id;
    check(told, QStringLiteral("... and the views are told (countsUpdated)"));
}

// ------------------------------------------------------------------ 254: the arithmetic
static void columnArithmetic()
{
    std::printf("== 254: the panes' sides and the toolbars' tops in a column\n");
    using namespace barplaces;
    auto col = [](std::initializer_list<std::pair<int, int>> l) {
        QList<Shown> c;
        int n = 0;
        for (auto [h, top] : l)
            c << Shown{QStringLiteral("t%1").arg(n++), h, top};
        return c;
    };
    check(columnTops(col({{50, 0}, {40, 200}}), 500) == QList<int>{0, 200}, QStringLiteral("each toolbar at its own top; the gap stays"));
    check(columnTops(col({{50, 0}, {40, 20}}), 500) == QList<int>{0, 50}, QStringLiteral("one that would be covered moves down just enough"));
    check(columnTops(col({{50, 0}, {40, 450}}), 300) == QList<int>{0, 260},
          QStringLiteral("a window too short: the last one moves up as far as needed, the first stays"));
    check(columnTops(col({{50, 100}, {40, 150}}), 120) == QList<int>{30, 80},
          QStringLiteral("... and pushes the one above it up when it reaches it"));
    check(columnTops(col({{80, 0}, {80, 0}}), 100) == QList<int>{0, 80}, QStringLiteral("too short for both: from the top, one after the other"));

    const Places standard = fromRows({{QStringLiteral("a"), QStringLiteral("b")}, {QStringLiteral("c"), QStringLiteral("d")}});
    Places p = standard;
    Target t;
    t.valid = true;
    t.edge = EditorRight;
    t.newRow = true;
    t.top = 120;
    p = moved(p, QStringLiteral("b"), t);
    check(find(p, QStringLiteral("b")).edge == EditorRight && rowsAt(p, EditorRight).first().first().lead == 120,
          QStringLiteral("a toolbar goes to the editor's right side, with its top"), describe(p));
    t.newRow = false;
    t.row = 0;
    t.top = 10;
    p = moved(p, QStringLiteral("c"), t);
    check(rowsAt(p, EditorRight).first().size() == 2 && rowsAt(p, EditorRight).first().first().name == QLatin1String("c")
              && rowsAt(p, EditorRight).first()[1].lead == 120,
          QStringLiteral("another one above it in the same column: in the order of their tops, the first keeps its top"), describe(p));
    t.top = -1;
    p = moved(p, QStringLiteral("d"), t);
    check(rowsAt(p, EditorRight).first().last().name == QLatin1String("d") && rowsAt(p, EditorRight).first().last().lead > 120,
          QStringLiteral("without a top (Place This Toolbar): after the column's last toolbar"), describe(p));
    t.edge = BinderLeft;
    t.newRow = true;
    t.top = 0;
    p = moved(p, QStringLiteral("c"), t);
    check(rowsAt(p, EditorRight).first().size() == 2 && rowsAt(p, EditorRight).first().first().lead == 120,
          QStringLiteral("a toolbar leaving a column: the others keep their tops"), describe(p));
    const QStringList text = toText(p);
    check(text.contains(QStringLiteral("editorRight|b:120 d:121")) && text.contains(QStringLiteral("binderLeft|c:0")),
          QStringLiteral("written as editorRight|... and binderLeft|..."), text.join(QLatin1String(" / ")));
    check(normalized(fromText(text), standard) == p, QStringLiteral("read back, the same places (the tops too)"));
    Places old = p;
    old.left << Row{Slot{QStringLiteral("a"), 0}};
    old.top.first().removeAll(Slot{QStringLiteral("a"), 0});
    check(normalized(fromText(toText(old)), standard).left.first().first().name == QLatin1String("a"),
          QStringLiteral("0.105.0's left and right columns read as before"));
    // what 0.105.0 does with the new lines: it knows no pane sides and gives those toolbars their standard places
    QStringList rc5;
    for (const QString &line : text)
        if (!line.startsWith(QLatin1String("editorRight|")) && !line.startsWith(QLatin1String("binderLeft|")))
            rc5 << line;
    const Places back = normalized(fromText(rc5), standard);
    check(find(back, QStringLiteral("b")).edge == Top && find(back, QStringLiteral("c")).edge == Top,
          QStringLiteral("a version without pane sides puts their toolbars back by the standard places"), describe(back));
    check(isPaneEdge(InspectorRight) && paneOf(InspectorRight) == 2 && isRightSide(InspectorRight) && !isRightSide(BinderLeft)
              && paneEdge(1, true) == EditorRight && edgeName(BinderLeft) == QLatin1String("binderLeft"),
          QStringLiteral("(the names of the sides)"));
}

// ------------------------------------------------------------------ 254: in the window
static GripBar *bar(MainWindow &w, const QString &name) { return w.findChild<GripBar *>(name); }
static SideBar *sideOf(GripBar *b) { return b ? qobject_cast<SideBar *>(b->parentWidget()) : nullptr; }
static QAction *act(MainWindow &w, const QString &name) { return w.findChild<QAction *>(name); }

static void paneBars(MainWindow &w)
{
    std::printf("== 254: toolbars at the sides of the panes, in the window\n");
    BarDock *dock = w.barDock();
    GripBar *status = bar(w, QStringLiteral("statusesBar")), *labels = bar(w, QStringLiteral("labelsBar"));
    GripBar *search = bar(w, QStringLiteral("searchBar")), *style = bar(w, QStringLiteral("formatBar"));
    if (!dock || !status || !labels || !search || !style) {
        check(false, QStringLiteral("(the dock and the toolbars are there)"));
        return;
    }
    act(w, QStringLiteral("showBarStatus"))->setChecked(true);
    act(w, QStringLiteral("showBarLabels"))->setChecked(true);
    settle(200);
    check(!w.findChild<SideBar *>(QStringLiteral("sideBar_editorRight"))->isVisible(),
          QStringLiteral("a side without a toolbar takes no room"));
    dock->putAt(QStringLiteral("statusesBar"), barplaces::EditorRight);
    settle(300);
    SideBar *er = sideOf(status);
    check(er && er->edge() == barplaces::EditorRight && er->isVisible() && status->isVisible() && status->orientation() == Qt::Vertical,
          QStringLiteral("Place This Toolbar: Status stands upright at the editor's right side"));
    QWidget *frame = er ? er->parentWidget() : nullptr;
    check(frame && frame->objectName() == QLatin1String("editorFrame") && status->mapTo(&w, QPoint()).x() > w.findChild<QWidget *>(QStringLiteral("editorArea"))->mapTo(&w, QPoint()).x(),
          QStringLiteral("... in the editor's frame, right of the editor"));
    // the turned stand-in
    QComboBox *box = w.findChild<QComboBox *>(QStringLiteral("statusBarBox"));
    waitFor([&] { return !status->standIns().isEmpty(); }, 1000);
    auto *turned = status->standIns().isEmpty() ? nullptr : qobject_cast<TurnedButton *>(status->standIns().first());
    check(turned && turned->isVisible() && box && !box->isVisible() && turned->width() < 60 && status->width() < 70,
          QStringLiteral("the Status box turned: a narrow button in its place, the box hidden, the toolbar narrow"),
          QStringLiteral("turned %1, bar %2").arg(turned ? turned->width() : -1).arg(status->width()));
    check(turned && box && turned->turnedText() == box->currentText() + QStringLiteral(" ▾"),
          QStringLiteral("its value written top to bottom, with the list's arrow"), turned ? turned->turnedText() : QString());
    if (turned) {
        QWidget *pop = turned->openPopup();
        auto *menu = qobject_cast<QMenu *>(pop);
        settle(150);
        check(menu && menu->isVisible() && menu->actions().size() >= box->count() - 1,
              QStringLiteral("a click opens the same list (the box's items)"), QString::number(menu ? menu->actions().size() : -1));
        shot(&w, QStringLiteral("01-status-turned"));
        if (menu)
            menu->close();
        // grayed with its box (no project, no text)
        box->setEnabled(false);
        settle(50);
        const bool grayed = !turned->isEnabled();
        box->setEnabled(true);
        settle(50);
        check(grayed && turned->isEnabled(), QStringLiteral("the turned button is grayed and enabled with its box"));
        // turning keeps what the program set (Qt enables or disables the widget of an action shown or hidden)
        box->setEnabled(false);
        dock->putAt(QStringLiteral("statusesBar"), barplaces::Top);
        settle(300);
        const bool keptOff = status->orientation() == Qt::Horizontal && box->isVisible() && !box->isEnabled();
        box->setEnabled(true);
        dock->putAt(QStringLiteral("statusesBar"), barplaces::EditorRight);
        settle(300);
        turned = status->standIns().isEmpty() ? nullptr : qobject_cast<TurnedButton *>(status->standIns().first());
        check(keptOff && turned && turned->isVisible() && turned->isEnabled() && box->isEnabled(),
              QStringLiteral("turned and back: the box keeps what the program set, the turned button with it"));
    }
    // the gaps stay: a top of its own, kept after a new load
    barplaces::Places pl = dock->places();
    barplaces::rowsAt(pl, barplaces::EditorRight).first().first().lead = 150;
    dock->setPlaces(pl);
    settle(200);
    check(status->y() == 150, QStringLiteral("the toolbar stands where it was put (150 px from the side's top)"), QString::number(status->y()));
    dock->load();
    settle(200);
    check(sideOf(status) == er && status->y() == 150, QStringLiteral("after a new load (the next start) it is there again"),
          QString::number(status->y()));
    QSettings st;
    check(st.value(BarDock::computerKey()).toStringList().contains(QStringLiteral("editorRight|statusesBar:150")),
          QStringLiteral("kept for this computer: editorRight|statusesBar:150"), st.value(BarDock::computerKey()).toStringList().join(QLatin1String(" / ")));
    // a window too short: it moves up as far as needed
    const QSize full = w.size();
    w.resize(full.width(), 330);
    settle(400);
    check(status->geometry().bottom() <= er->height() - 1 || status->y() == 0,
          QStringLiteral("a shorter window: the toolbar moves up as far as needed"), QStringLiteral("%1 in %2").arg(status->geometry().bottom()).arg(er->height()));
    w.resize(full);
    settle(400);
    check(status->y() == 150, QStringLiteral("back in its place when the window is taller again"), QString::number(status->y()));
    // the drag: Labels by its grip onto the strip inside the binder's left edge
    QWidget *binderFrame = w.findChild<QWidget *>(QStringLiteral("binderFrame"));
    const QPoint grip = labels->gripRect().center();
    const QPoint to = binderFrame->mapTo(&w, QPoint(18, 120)); // (past the window edge's strip of 10 px)
    Q_EMIT labels->gripPressed(grip);
    Q_EMIT labels->gripMoved(grip + QPoint(10, 10));
    Q_EMIT labels->gripMoved(labels->mapFrom(&w, to));
    settle(50);
    const QRect marker = dock->markerRect();
    check(dock->dragging() && marker.isValid() && marker.height() > marker.width(),
          QStringLiteral("dragged to a pane's left strip: a line shows the place"), QStringLiteral("%1,%2 %3x%4").arg(marker.x()).arg(marker.y()).arg(marker.width()).arg(marker.height()));
    shot(&w, QStringLiteral("02-drag-to-binder-side"));
    Q_EMIT labels->gripReleased(labels->mapFrom(&w, to));
    settle(300);
    check(sideOf(labels) && sideOf(labels)->edge() == barplaces::BinderLeft && labels->orientation() == Qt::Vertical,
          QStringLiteral("released: Labels stands upright at the binder's left side"));
    // (held by its grip at the bar's start: lying, the grip's place along the bar is its x; upright, the grip is at its top)
    check(qAbs(labels->mapTo(binderFrame, QPoint()).y() - (120 - grip.x())) <= 3,
          QStringLiteral("... with its grip where the mouse held it"), QString::number(labels->mapTo(binderFrame, QPoint()).y()));
    // a hidden pane hides its toolbars; View > Toolbars still has them; they come back with the pane
    dock->putAt(QStringLiteral("labelsBar"), barplaces::InspectorLeft);
    settle(200);
    act(w, QStringLiteral("showInspector"))->setChecked(false);
    settle(300);
    check(!labels->isVisible() && !labels->isHidden() && act(w, QStringLiteral("showBarLabels"))->isChecked(),
          QStringLiteral("the inspector switched off: its toolbar is hidden with it, its switch stays on"));
    QMenu bars;
    w.fillBarsMenuFor(&bars, labels);
    QAction *insp = nullptr;
    for (QAction *ac : bars.findChildren<QAction *>())
        if (ac->objectName() == QLatin1String("barPlaceInspectorLeft"))
            insp = ac;
    check(insp && !insp->isEnabled(), QStringLiteral("Place This Toolbar: the hidden pane's sides are grayed"));
    act(w, QStringLiteral("showInspector"))->setChecked(true);
    settle(300);
    check(labels->isVisible() && sideOf(labels)->edge() == barplaces::InspectorLeft, QStringLiteral("... and comes back with the pane"));
    // another order of the panes: the toolbar goes with its pane
    act(w, QStringLiteral("layoutOrderIEB"))->trigger();
    settle(400);
    QWidget *inspFrame = w.findChild<QWidget *>(QStringLiteral("inspectorFrame"));
    check(sideOf(labels) && sideOf(labels)->parentWidget() == inspFrame && inspFrame->mapTo(&w, QPoint()).x() < 40
              && labels->mapTo(&w, QPoint()).x() < w.findChild<QWidget *>(QStringLiteral("editorFrame"))->mapTo(&w, QPoint()).x(),
          QStringLiteral("Inspector, Editor, Binder: the toolbar stands with the inspector at the left"));
    shot(&w, QStringLiteral("03-order-IEB"));
    act(w, QStringLiteral("layoutOrderBEI"))->trigger();
    settle(300);
    // upright window
    w.resize(760, 1000);
    settle(800);
    check(w.isUpright() && sideOf(status) == er && status->isVisible() && sideOf(labels)->parentWidget() == inspFrame && labels->isVisible(),
          QStringLiteral("an upright window: the toolbars stay with their panes"));
    shot(&w, QStringLiteral("04-upright"));
    w.resize(full);
    settle(800);
    // the quick search turned: an icon that opens the field
    dock->putAt(QStringLiteral("searchBar"), barplaces::Left);
    settle(400);
    auto *quick = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    TurnedButton *field = nullptr;
    for (QWidget *si : search->standIns())
        if (auto *tb = qobject_cast<TurnedButton *>(si); tb && tb->box() == quick)
            field = tb;
    check(sideOf(search) && sideOf(search)->edge() == barplaces::Left && field && field->isVisible() && !quick->isVisible()
              && field->kind() == turned::Kind::Field,
          QStringLiteral("at the window's left edge: the quick search is an icon"));
    if (field) {
        QWidget *pop = field->openPopup();
        settle(150);
        auto *ed = pop ? pop->findChild<QLineEdit *>(QStringLiteral("quickSearchPopupField")) : nullptr;
        check(ed && pop->isVisible(), QStringLiteral("a click opens the field in a small popup"));
        if (ed) {
            QTest::keyClicks(ed, QStringLiteral("Cha"));
            settle(100);
            check(quick->text() == QLatin1String("Cha") && quick->completer() && quick->completer()->widget() == ed,
                  QStringLiteral("typed there, it is the quick search's text (its list under the popup's field)"), quick->text());
            shot(&w, QStringLiteral("05-quick-search-popup"));
            pop->close();
            settle(200);
            check(quick->completer()->widget() == quick, QStringLiteral("closed: the list belongs to the field again"));
        }
    }
    // Style, Font, size and line spacing turned
    dock->putAt(QStringLiteral("formatBar"), barplaces::Right);
    settle(400);
    int lists = 0, fields = 0;
    for (QWidget *si : style->standIns())
        if (auto *tb = qobject_cast<TurnedButton *>(si); tb && tb->isVisible())
            (tb->kind() == turned::Kind::List ? lists : fields) += 1;
    check(lists >= 3 && fields >= 1 && style->width() < 80,
          QStringLiteral("Style and Font at the right edge: style, font and line spacing turned, the size an icon"),
          QStringLiteral("lists %1, fields %2, width %3").arg(lists).arg(fields).arg(style->width()));
    shot(&w, QStringLiteral("06-style-turned"));
    // back into a row: the boxes again
    dock->putAt(QStringLiteral("formatBar"), barplaces::Top);
    settle(400);
    check(style->orientation() == Qt::Horizontal && w.findChild<QComboBox *>(QStringLiteral("styleCombo"))->isVisible() && style->standIns().size() >= 4
              && !style->standIns().first()->isVisible(),
          QStringLiteral("back in a row: the boxes show again, the stand-ins are hidden"));
    // Reset Toolbar Places
    act(w, QStringLiteral("resetToolbarPlaces"))->trigger();
    settle(400);
    bool allTop = true;
    for (GripBar *b : w.findChildren<GripBar *>())
        if (b->objectName() != QLatin1String("smallBar") && dock->edgeOf(b->objectName()) >= 0)
            allTop = allTop && dock->edgeOf(b->objectName()) == barplaces::Top && b->parentWidget() == &w;
    check(allTop && !er->isVisible(), QStringLiteral("Reset Toolbar Places: every toolbar back at the top, the sides take no room"));
}

// ------------------------------------------------------------------ 256, 257
static void iconBarSets(const QString &tmp)
{
    std::printf("== 256, 257: Shelin's icon bar; Save as Standard Set\n");
    const QStringList shelin = {QStringLiteral("qb-book-green"),     QStringLiteral("qb-book-blue"),     QStringLiteral("qb-proofread"),
                                QStringLiteral("qb-checked"),        QStringLiteral("qb-unchecked"),     QStringLiteral("qb-notepad-white"),
                                QStringLiteral("qb-thought-bubble"), QStringLiteral("qb-cog"),           QStringLiteral("qb-question"),
                                QStringLiteral("qb-warning")};
    profiles::Content c;
    QString err;
    check(profiles::read(profiles::builtInName(), &c, &err)
              && c.values.value(QStringLiteral("appearance/iconBar")).toStringList() == shelin
              && c.values.value(QStringLiteral("appearance/iconBarStandard")).toStringList() == shelin,
          QStringLiteral("the built-in Shelin's has the ten icons in its bar and as its standard set"), err);
    const profiles::SwitchReport to = profiles::switchTo(profiles::builtInName());
    AppSettings::instance().load();
    check(to.ok && AppSettings::instance().iconBar == shelin && ownStandardIconBar() == shelin,
          QStringLiteral("switched to Shelin's: the bar and Standard Set are its ten icons"), to.error);
    profiles::switchTo(profiles::defaultName());
    AppSettings::instance().load();
    check(ownStandardIconBar() == standardIconBar(), QStringLiteral("back in Default: the program's standard set"));
    // Save as Standard Set
    IconBarDialog dlg(nullptr, standardIconBar());
    dlg.chosenList()->clear();
    for (const QString &id : {QStringLiteral("qb-cog"), QStringLiteral("qb-book-blue"), QStringLiteral("qb-warning")})
        dlg.addIcon(id);
    auto *save = dlg.findChild<QPushButton *>(QStringLiteral("iconBarSaveStandard"));
    check(save != nullptr, QStringLiteral("the Icon Bar window has Save as Standard Set"));
    if (save)
        save->click();
    const QStringList mine = {QStringLiteral("qb-cog"), QStringLiteral("qb-book-blue"), QStringLiteral("qb-warning")};
    check(AppSettings::instance().iconBarStandard == mine && QSettings().value(QStringLiteral("appearance/iconBarStandard")).toStringList() == mine
              && dlg.findChild<QLabel *>(QStringLiteral("iconBarSavedNote"))->isVisibleTo(&dlg),
          QStringLiteral("the chosen icons are the profile's standard set at once (a note says so)"));
    IconBarDialog again(nullptr, shelin);
    again.findChild<QPushButton *>(QStringLiteral("iconBarStandard"))->click();
    check(again.icons() == mine, QStringLiteral("Standard Set gives them back"), again.icons().join(QLatin1Char(' ')));
    // an exported profile carries it; Options > Defaults keeps it
    const QString file = tmp + QStringLiteral("/mine.qbprofile");
    profiles::saveActive(&err);
    check(profiles::exportTo(profiles::active(), file, &err)
              && QSettings(file, QSettings::IniFormat).value(QStringLiteral("appearance/iconBarStandard")).toStringList() == mine,
          QStringLiteral("an exported profile carries its standard set"), err);
    AppSettings::instance().resetToDefaults();
    AppSettings::instance().load();
    check(AppSettings::instance().iconBarStandard == mine, QStringLiteral("File > Options > Defaults keeps it, like the icon bar"));
    check(!QStringLiteral("iconBarStandard").right(4).toInt(), QStringLiteral("(its key does not end in four digits: profiles keep it)"));
}

// ------------------------------------------------------------------ 258
static void collectMenuActions(QMenu *m, QList<QAction *> *out)
{
    for (QAction *ac : m->actions()) {
        if (ac->menu())
            collectMenuActions(ac->menu(), out);
        else if (!ac->isSeparator())
            *out << ac;
    }
}

static void fullScreen(MainWindow &w)
{
    std::printf("== 258: full screen without the menu bar\n");
    QAction *fs = act(w, QStringLiteral("fullScreen"));
    check(fs && fs->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F11), QStringLiteral("View > Full Screen keeps Ctrl+Shift+F11"));
    QAction *comp = act(w, QStringLiteral("composition"));
    check(comp && comp->shortcut() == QKeySequence(Qt::Key_F11), QStringLiteral("F11 stays Focus Mode"));
    // every command of the menus with a shortcut is an action of the window: it works with the menu bar hidden
    QList<QAction *> all;
    for (QAction *top : w.menuBar()->actions())
        if (top->menu())
            collectMenuActions(top->menu(), &all);
    QStringList orphans;
    for (QAction *ac : all)
        if (!ac->shortcut().isEmpty() && !w.actions().contains(ac))
            orphans << ac->objectName() + QLatin1Char('=') + ac->shortcut().toString();
    check(orphans.isEmpty(), QStringLiteral("every shortcut of the menus belongs to the window (not to the menu bar alone)"),
          orphans.join(QLatin1String(", ")));
    w.activateWindow();
    fs->trigger();
    check(waitFor([&] { return w.isFullScreen(); }, 2000), QStringLiteral("full screen"));
    settle(300);
    QToolButton *button = w.fullScreenMenuButton();
    check(w.menuBar()->isHidden() && button && button->isVisible(), QStringLiteral("the menu bar is hidden, the Menus button shows"));
    check(button && button->geometry().left() < 10 && button->geometry().bottom() > w.height() - 80,
          QStringLiteral("... at the bottom left"), button ? QStringLiteral("%1,%2").arg(button->x()).arg(button->y()) : QString());
    shot(&w, QStringLiteral("07-full-screen"));
    if (button && button->menu()) {
        QMenu *m = button->menu();
        Q_EMIT m->aboutToShow();
        int menus = 0;
        for (QAction *ac : m->actions())
            if (ac->menu())
                ++menus;
        int barMenus = 0;
        for (QAction *ac : w.menuBar()->actions())
            if (ac->menu() && ac->isVisible())
                ++barMenus;
        check(menus == barMenus && !m->actions().isEmpty() && m->actions().last()->objectName() == QLatin1String("leaveFullScreen"),
              QStringLiteral("its list: all menus of the menu bar, Leave Full Screen last"), QStringLiteral("%1 of %2").arg(menus).arg(barMenus));
        m->actions().last()->trigger();
        check(waitFor([&] { return !w.isFullScreen(); }, 2000) && !w.menuBar()->isHidden() && !button->isVisible() && !fs->isChecked(),
              QStringLiteral("Leave Full Screen: the menu bar and the window as before, the button gone"));
    }
    QSettings st;
    check(!st.value(QStringLiteral("window/fullScreen")).toBool(), QStringLiteral("(left full screen: the next start is not in full screen)"));
    // Escape
    fs->trigger();
    waitFor([&] { return w.isFullScreen(); }, 2000);
    check(st.value(QStringLiteral("window/fullScreen")).toBool(), QStringLiteral("in full screen: the next start knows it"));
    auto *quick = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    if (quick && quick->isVisible()) {
        quick->setEnabled(true); // (no project in this window: the field is off; as with a project)
        quick->setFocus();
        const QString had = QStringLiteral("focus on %1, field enabled %2")
                                .arg(QApplication::focusWidget() ? QApplication::focusWidget()->objectName() : QStringLiteral("nothing"))
                                .arg(quick->isEnabled());
        QTest::keyClick(quick, Qt::Key_Escape);
        settle(200);
        check(w.isFullScreen(), QStringLiteral("Escape in a field one types into: the field has it, full screen stays"), had);
    }
    if (QWidget *f = QApplication::focusWidget())
        f->clearFocus();
    QTest::keyClick(&w, Qt::Key_Escape);
    check(waitFor([&] { return !w.isFullScreen(); }, 2000) && !w.menuBar()->isHidden(), QStringLiteral("Escape that nothing else takes leaves full screen"));
    // the start option
    fs->trigger();
    waitFor([&] { return w.isFullScreen(); }, 2000);
    {
        // (Windows 0.106.0, U-35: the end of full screen reported while the window is being hidden at closing; the moment, made
        // here: hidden already set, visible not yet)
        w.setAttribute(Qt::WA_WState_Hidden, true);
        w.setWindowState(w.windowState() & ~Qt::WindowFullScreen);
        w.setAttribute(Qt::WA_WState_Hidden, false);
        check(st.value(QStringLiteral("window/fullScreen")).toBool(), QStringLiteral("full screen ending while the window is being hidden: still known for the next start"));
        w.setWindowState(w.windowState() | Qt::WindowFullScreen);
        waitFor([&] { return w.isFullScreen(); }, 2000);
    }
    {
        MainWindow second;
        check(second.windowState().testFlag(Qt::WindowFullScreen), QStringLiteral("closed in full screen: the next start is in full screen"));
    }
    {
        // (Windows 0.106.0, U-35: the full screen asked for was lost before the window showed there. Windows only: on Linux's test X
        // server, without a window manager, the maximized state given before the window showed won over the repair (round 3; why is
        // not known, a guess: the server's answer to the earlier state comes later); Linux needs no repair, its U-35 passes)
        MainWindow fourth;
        fourth.setWindowState(Qt::WindowMaximized);
        fourth.show();
        check(waitFor([&] { return fourth.isFullScreen(); }, 2000),
              QStringLiteral("full screen lost before the window first shows: it comes up in full screen all the same"),
              QStringLiteral("state %1").arg(int(fourth.windowState())));
        fourth.hide();
    }
    w.activateWindow();
    settle(200);
    AppSettings::instance().reopenFullScreen = false;
    AppSettings::instance().save();
    {
        MainWindow third;
        check(!third.windowState().testFlag(Qt::WindowFullScreen), QStringLiteral("the option off (Options > General): not in full screen"));
    }
    AppSettings::instance().reopenFullScreen = true;
    AppSettings::instance().save();
    // with the small interface: its own Menu button, no second one; the menu bar comes back only when full screen ends
    w.setSmallInterface(true);
    settle(300);
    check(w.isFullScreen() && !button->isVisible() && w.menuBar()->isHidden(),
          QStringLiteral("full screen and the small interface: only the small interface's Menu button, no menu bar"));
    w.setSmallInterface(false);
    settle(300);
    check(w.isFullScreen() && button->isVisible() && w.menuBar()->isHidden(),
          QStringLiteral("... back to the full interface in full screen: the Menus button again, the menu bar stays hidden"));
    fs->trigger();
    check(waitFor([&] { return !w.isFullScreen(); }, 2000) && !w.menuBar()->isHidden() && !button->isVisible(),
          QStringLiteral("... full screen left: the menu bar shows again"));
}

// ------------------------------------------------------------------ 255
static bool hasPicture(Project *p, BinderItem *it, QString *name)
{
    QTextDocument *doc = p->docs()->text(it->id);
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto f = b.begin(); !f.atEnd(); ++f)
            if (f.fragment().charFormat().isImageFormat()) {
                *name = f.fragment().charFormat().toImageFormat().name();
                return true;
            }
    return false;
}

// the welcome project's files in both resource lists (the run's proof on GitHub: Windows' list lacked the new page)
static QStringList welcomeAliases(const QString &qrc)
{
    QFile f(qrc);
    QStringList out;
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QRegularExpression re(QStringLiteral("alias=\"(welcome/[^\"]+)\""));
    for (auto it = re.globalMatch(QString::fromUtf8(f.readAll())); it.hasNext();)
        out << it.next().captured(1);
    out.sort();
    return out;
}

static void welcomePage(const QString &tmp)
{
    std::printf("== 255: the welcome project's page on the toolbars\n");
    {
        const QString res = QStringLiteral(QB_TEST_SOURCE_DIR "/../resources/");
        const QStringList all = welcomeAliases(res + QStringLiteral("resources.qrc"));
        const QStringList windows = welcomeAliases(res + QStringLiteral("resources-windows.qrc"));
        if (!all.isEmpty()) {
            QStringList missing;
            for (const QString &a : all)
                if (!windows.contains(a))
                    missing << a;
            check(all.contains(QStringLiteral("welcome/docs/01a-toolbars.md")) && missing.isEmpty(),
                  QStringLiteral("Windows' resource list has every file of the welcome project (%1)").arg(all.size()), missing.join(QLatin1Char(' ')));
        }
    }
    for (const QString &code : language::available()) {
        const QString root = language::welcomeRoot(code);
        QString err;
        const QJsonObject o = outline::read(root + QStringLiteral("/outline.json"), &err);
        QString title;
        // (since 0.116.0 the tour stands beside the Draft, which holds the example story)
        const std::function<void(const QJsonArray &)> look = [&](const QJsonArray &items) {
            for (const QJsonValue &c : items) {
                if (c.toObject().value(QStringLiteral("textFile")).toString() == QLatin1String("docs/01a-toolbars.md"))
                    title = c.toObject().value(QStringLiteral("title")).toString();
                look(c.toObject().value(QStringLiteral("children")).toArray());
            }
        };
        look(o.value(QStringLiteral("rootFirst")).toArray());
        look(o.value(QStringLiteral("draft")).toArray());
        const QImage pic(root + QStringLiteral("/pictures/toolbars.jpg"));
        check(!title.isEmpty() && QFile::exists(root + QStringLiteral("/docs/01a-toolbars.md")) && pic.width() >= 600,
              QStringLiteral("%1: the page \"%2\" and its picture (%3 x %4)").arg(code, title).arg(pic.width()).arg(pic.height()));
        if (code != QLatin1String("en") && code != QLatin1String("de"))
            continue;
        outline::Result r = outline::build(o, root, tmp, QStringLiteral("Welcome %1").arg(code));
        BinderItem *page = nullptr;
        if (r.project)
            for (BinderItem *it : r.project->allItems())
                if (it->title == title)
                    page = it;
        QString name;
        check(r.project && page && hasPicture(r.project.get(), page, &name) && !name.startsWith(QLatin1String("outline:"))
                  && r.warnings.isEmpty(),
              QStringLiteral("%1: made into a project, the picture is in the page (stored in the project, not read from the program)").arg(code),
              r.errors.join(QLatin1Char(' ')) + r.warnings.join(QLatin1Char(' ')) + QLatin1Char(' ') + name);
    }
}

// ------------------------------------------------------------------ the walk: a toolbar moved with a project open
static void barsWithProject(const QString &tmp)
{
    std::printf("== the walk: a toolbar moved while a project with its own settings is open\n");
    QString err;
    QString path;
    {
        auto p = Project::create(tmp + QStringLiteral("/layered"), QStringLiteral("Layered"), &err);
        path = p ? p->displayFile() : QString();
    }
    MainWindow w;
    w.resize(1300, 820);
    w.show();
    settle(300);
    if (path.isEmpty() || !w.openProject(path)) {
        check(false, QStringLiteral("(the project opens)"), err);
        return;
    }
    settle(500);
    profiles::computerId(); // (made once, if it is not there yet)
    QSignalSpy reread(&AppSettings::instance(), &AppSettings::changed);
    w.barDock()->putAt(QStringLiteral("searchBar"), barplaces::Bottom); // Place This Toolbar: the places kept, as after a drag
    settle(300);
    check(settingslayer::active() && reread.isEmpty() && !w.project()->hasUnsavedChanges(),
          QStringLiteral("the places are kept without reading every setting anew: the project stays saved"),
          QStringLiteral("layer %1, settings read anew %2 time(s)").arg(settingslayer::active()).arg(reread.count()));
    w.close();
}

// ------------------------------------------------------------------ issue #102: the turned Status box follows the document
// what a turned button painted last: its text is read from its box at every paint, so only the paint tells what the screen shows
class LastPainted : public QObject
{
public:
    explicit LastPainted(TurnedButton *b) : m_button(b) { b->installEventFilter(this); }
    QString text;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_button && e->type() == QEvent::Paint)
            text = m_button->turnedText();
        return false;
    }

private:
    TurnedButton *m_button;
};

static void turnedStatusFollows(const QString &tmp)
{
    std::printf("== issue #102: the Status toolbar upright shows the status of the chosen document, without the mouse over it\n");
    QString err;
    QString path;
    {
        auto p = Project::create(tmp + QStringLiteral("/statuses"), QStringLiteral("Statuses"), &err);
        if (p && p->statuses.size() >= 3) {
            for (int i = 0; i < 3; ++i) {
                BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene %1").arg(i + 1));
                it->status = i < 2 ? p->statuses[i].id : -1;
            }
            p->save(&err);
            path = p->displayFile();
        }
    }
    MainWindow w;
    w.resize(1300, 820);
    w.show();
    settle(300);
    auto *binder = w.findChild<BinderPanel *>();
    if (path.isEmpty() || !binder || !w.openProject(path)) {
        check(false, QStringLiteral("(the project with three documents opens)"), err);
        return;
    }
    settle(500);
    Project *p = w.project();
    QList<BinderItem *> docs;
    for (BinderItem *it : p->draft()->children)
        if (it->title.startsWith(QLatin1String("Scene ")))
            docs << it;
    act(w, QStringLiteral("showBarStatus"))->setChecked(true);
    w.barDock()->putAt(QStringLiteral("statusesBar"), barplaces::EditorRight);
    settle(400);
    GripBar *status = bar(w, QStringLiteral("statusesBar"));
    auto *turned = !status || status->standIns().isEmpty() ? nullptr : qobject_cast<TurnedButton *>(status->standIns().first());
    if (docs.size() != 3 || !turned || !turned->isVisible()) {
        check(false, QStringLiteral("(three documents, the Status toolbar upright)"), QString::number(docs.size()));
        return;
    }
    LastPainted shown(turned);
    turned->update(); // (what it shows now: the first document may be the chosen one since the project opened)
    waitFor([&] { return !shown.text.isEmpty(); }, 1500);
    const auto click = [&](BinderItem *it) { // a click on the document in the binder, as the writer does it
        BinderTree *tree = binder->tree();
        const QModelIndex at = p->model()->indexFor(it);
        for (QModelIndex up = at.parent(); up.isValid(); up = up.parent())
            tree->expand(up);
        tree->scrollTo(at);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualRect(at).center());
    };
    const auto shows = [&](const QString &name) {
        const QString want = name + QStringLiteral(" ▾");
        return waitFor([&] { return shown.text == want; }, 1500) && turned->height() >= turned->sizeHint().height();
    };
    const QString first = p->statuses[0].name, second = p->statuses[1].name, third = p->statuses[2].name;
    const QString none = w.findChild<QComboBox *>(QStringLiteral("statusBarBox"))->itemText(0);
    click(docs[0]);
    check(shows(first), QStringLiteral("a document chosen in the binder: the toolbar shows its status"), shown.text);
    click(docs[1]);
    check(shows(second), QStringLiteral("another document: its status at once"), shown.text);
    click(docs[2]);
    check(shows(none), QStringLiteral("a document without a status: at once too"), shown.text);
    // a status chosen in the toolbar's own list, then to another document and back
    auto *menu = qobject_cast<QMenu *>(turned->openPopup());
    settle(150);
    bool chosen = false;
    for (QAction *ac : menu ? menu->actions() : QList<QAction *>())
        if (!chosen && ac->text() == third) {
            chosen = true;
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(ac).center());
        }
    check(chosen && shows(third) && docs[2]->status == p->statuses[2].id, QStringLiteral("a status chosen in its list: shown and set"),
          QStringLiteral("%1, status %2").arg(shown.text).arg(docs[2]->status));
    click(docs[0]);
    const bool there = shows(first);
    const QString between = shown.text;
    click(docs[2]);
    check(there && shows(third), QStringLiteral("to another document and back: each one's own status"), between + QLatin1String(" / ") + shown.text);
    // a status set elsewhere (the outliner, a menu), and a status with another name (Project Settings)
    docs[2]->status = p->statuses[1].id;
    p->notifyItemChanged(docs[2], false);
    check(shows(second), QStringLiteral("a status set elsewhere: shown at once"), shown.text);
    p->statuses[1].name = QStringLiteral("Read by a good friend");
    p->notifySettingsChanged();
    check(shows(QStringLiteral("Read by a good friend")), QStringLiteral("a status with a new, longer name: shown at once, not cut off"),
          QStringLiteral("%1, height %2 of %3").arg(shown.text).arg(turned->height()).arg(turned->sizeHint().height()));
    shot(&w, QStringLiteral("07-status-follows"));
    act(w, QStringLiteral("resetToolbarPlaces"))->trigger();
    settle(200);
    w.close();
}

// ------------------------------------------------------------------ the picture of the welcome page (QB_WELCOME_PICTURE)
static int makeWelcomePicture(const QString &file, const QString &tmp)
{
    const QString root = language::welcomeRoot();
    QString err;
    outline::Result r = outline::build(outline::read(root + QStringLiteral("/outline.json"), &err), root, tmp, MainWindow::welcomeName());
    if (!r.project) {
        std::printf("the welcome project could not be made: %s\n", qPrintable(r.errors.join(QLatin1Char(' '))));
        return 1;
    }
    const QString path = r.project->displayFile();
    r.project.reset();
    MainWindow w;
    w.resize(1320, 840);
    w.show();
    settle(500);
    if (!w.openProject(path)) {
        std::printf("the welcome project does not open\n");
        return 1;
    }
    settle(800);
    // the first page (Welcome) in the editor: its text, and the format bar with its font
    if (BinderPanel *binder = w.findChild<BinderPanel *>(); binder && w.project())
        for (BinderItem *it : w.project()->root()->children)
            if (it->hasText() && it->type == ItemType::Text) {
                binder->select({it}, true);
                break;
            }
    settle(600);
    w.findChild<QAction *>(QStringLiteral("showBarStatus"))->setChecked(true);
    w.findChild<QAction *>(QStringLiteral("showBarLabels"))->setChecked(true);
    w.findChild<QAction *>(QStringLiteral("showIconBar"))->setChecked(true);
    settle(200);
    // the example: the rows at the top, the icon bar at the window's left edge, Labels at the binder's right side, Status turned
    // at the editor's right side (not every place filled)
    BarDock *dock = w.barDock();
    dock->putAt(QStringLiteral("iconBar"), barplaces::Left);
    dock->putAt(QStringLiteral("labelsBar"), barplaces::BinderRight);
    dock->putAt(QStringLiteral("statusesBar"), barplaces::EditorRight);
    barplaces::Places p = dock->places();
    barplaces::rowsAt(p, barplaces::EditorRight).first().first().lead = 40;
    barplaces::rowsAt(p, barplaces::BinderRight).first().first().lead = 140;
    dock->setPlaces(p);
    settle(1200);
    const QImage img = w.grab().toImage().scaledToWidth(1100, Qt::SmoothTransformation);
    if (!img.save(file, "JPG", 84)) {
        std::printf("cannot write %s\n", qPrintable(file));
        return 1;
    }
    std::printf("written: %s (%d x %d)\n", qPrintable(file), img.width(), img.height());
    w.close();
    return 0;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);   // (Windows 0.106.0: MSVC refuses a line buffer of size 0 and ends the program, 0xC0000409)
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106aTest"));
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
    if (qEnvironmentVariableIsSet("QB_WELCOME_PICTURE")) {
        language::install();
        std::printf("language: %s (configured %s), welcome root %s\n", qPrintable(language::active()), qPrintable(language::configured()),
                    qPrintable(language::welcomeRoot()));
        return makeWelcomePicture(qEnvironmentVariable("QB_WELCOME_PICTURE"), tmp.path());
    }
    liveCount(tmp.path());
    columnArithmetic();
    welcomePage(tmp.path());
    iconBarSets(tmp.path());
    barsWithProject(tmp.path());
    turnedStatusFollows(tmp.path());
    {
        MainWindow w;
        w.resize(1300, 820);
        w.show();
        settle(800);
        paneBars(w);
        fullScreen(w);
        w.close();
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
