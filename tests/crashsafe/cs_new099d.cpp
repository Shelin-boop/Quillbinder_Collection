// The system test, 0.99.0: three things of the version that had no case of their own yet, through the window.
//   U-27  the mind map's format bar on several notes at once (the bar's buttons by mouse, one undo step, kept in the file)
//   U-28  Navigate > Inspect lists a tab added later (Live Sync's tab once Live Sync is turned on in the options) and not a hidden one
//   U-29  the welcome project in the dark theme: the contrast of its text and of its mind map's notes, with pictures
#include "cs.h"

#include "core/MindMap.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/OptionsDialog.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

namespace cs {

using namespace qb::mindmap;

namespace {

// the visible button of the window's bars that carries the action of that name
QToolButton *barButtonFor(MainWindow *w, const QString &action)
{
    for (QToolButton *b : w->findChildren<QToolButton *>())
        if (b->isVisible() && b->defaultAction() && b->defaultAction()->objectName() == action && qobject_cast<QToolBar *>(b->parentWidget()))
            return b;
    return nullptr;
}

// the entries of a submenu of the menu bar, as the writer sees them when it opens
QStringList entriesOf(MainWindow *w, const QString &top, const QString &sub)
{
    QStringList out;
    for (QAction *t : w->menuBar()->actions()) {
        if (!t->menu() || t->text().remove(QLatin1Char('&')) != top)
            continue;
        emit t->menu()->aboutToShow();
        for (QAction *a : t->menu()->actions())
            if (a->menu() && a->text().remove(QLatin1Char('&')) == sub) {
                emit a->menu()->aboutToShow();
                for (QAction *e : a->menu()->actions())
                    if (!e->isSeparator() && e->isVisible())
                        out << e->text().remove(QLatin1Char('&'));
            }
    }
    return out;
}

// the colour a pixel area mostly has (the background behind the text)
QColor mostCommon(const QImage &img)
{
    QHash<QRgb, int> n;
    for (int y = 0; y < img.height(); y += 3)
        for (int x = 0; x < img.width(); x += 3)
            ++n[img.pixel(x, y) | 0xff000000];
    QRgb best = 0;
    int most = -1;
    for (auto i = n.begin(); i != n.end(); ++i)
        if (i.value() > most) {
            most = i.value();
            best = i.key();
        }
    return QColor(best);
}

// the contrast of a piece of text as it is painted: its first characters cut out of the text area's picture; the background is the
// colour most of the cut has, the ink the colour of some share that stands out most from it (what the eye reads)
double paintedContrast(TextEditor *e, int pos, int len, QString *colors)
{
    QTextCursor c(e->document());
    c.setPosition(pos);
    e->setTextCursor(c);
    e->ensureCursorVisible();
    settle(60);
    const QRect a = e->cursorRect(c);
    c.setPosition(qMin(pos + qMax(1, qMin(len, 8)), e->document()->characterCount() - 1));
    const QRect b = e->cursorRect(c);
    const int right = b.top() == a.top() && b.left() > a.left() ? b.left() : a.left() + 60;
    const QRect cut = QRect(QPoint(a.left() + 1, a.top() + 1), QPoint(right - 1, a.bottom() - 1)).intersected(e->viewport()->rect());
    if (cut.width() < 3 || cut.height() < 3)
        return 99;
    const QImage img = e->viewport()->grab(cut).toImage();
    QHash<QRgb, int> n;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            ++n[img.pixel(x, y) | 0xff000000];
    const int total = img.width() * img.height();
    QRgb bg = 0;
    int most = -1;
    for (auto i = n.begin(); i != n.end(); ++i)
        if (i.value() > most) {
            most = i.value();
            bg = i.key();
        }
    double best = 1;
    QRgb ink = bg;
    for (auto i = n.begin(); i != n.end(); ++i)
        if (i.value() * 200 >= total && i.value() >= 3 && i.key() != bg) { // (at least 0.5 % of the cut: the letters' own colour, not stray edges)
            const double r = theme::contrastRatio(QColor(i.key()), QColor(bg));
            if (r > best) {
                best = r;
                ink = i.key();
            }
        }
    if (colors)
        *colors = QColor(ink).name() + QStringLiteral(" on ") + QColor(bg).name();
    return best;
}

} // namespace

// ================================================================ U-27 the format bar on several notes of a mind map
void caseU27()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 900);
    if (!w || !w->project())
        return;
    Project *p = w->project();
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Plot Map"));
    MindMapDoc *doc = mindmaps::docFor(p, it->id);
    doc->change(QStringLiteral("notes"), [doc] {
        const QStringList words = {QStringLiteral("The letter arrives"), QStringLiteral("Anna leaves the town"), QStringLiteral("The bridge in winter"),
                                   QStringLiteral("An ending of her own")};
        for (int i = 0; i < words.size(); ++i) {
            Note n;
            n.id = i + 1;
            n.text = words.at(i);
            n.pos = QPointF(40 + (i % 2) * 260, 60 + (i / 2) * 140);
            n.width = 200;
            doc->board.notes << n;
        }
    });
    doc->undoStack()->clear();
    if (QAction *si = action(w, QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    if (QAction *fb = action(w, QStringLiteral("showFormatBar")); fb && !fb->isChecked())
        fb->trigger();
    selectItems(w, {it});
    settle(400);
    auto *insp = w->findChild<Inspector *>();
    insp->showTab(Inspector::MindMap);
    settle(500);
    MindMapPanel *panel = insp->mindMapPanel();
    MindMapScene *sc = panel ? panel->view()->boardScene() : nullptr;
    check(sc != nullptr, QStringLiteral("the mind map shows in the inspector"));
    if (!sc)
        return;
    auto nt = [&](int id) { return doc->board.note(id); };
    step(QStringLiteral("three notes selected, the bar's buttons by mouse"));
    panel->view()->setFocus();
    sc->selectIds({1, 2, 3});
    settle(200);
    QToolButton *bold = barButtonFor(w, QStringLiteral("bold"));
    QToolButton *italic = barButtonFor(w, QStringLiteral("italic"));
    QToolButton *center = barButtonFor(w, QStringLiteral("alignCenter"));
    check(bold && italic && center && bold->isEnabled() && italic->isEnabled() && center->isEnabled(),
          QStringLiteral("with three notes selected the format bar's Bold, Italic and Center are on"));
    if (!bold || !italic || !center)
        return;
    QUndoStack *us = doc->undoStack();
    const int before = us->index();
    QTest::mouseClick(bold, Qt::LeftButton);
    settle(150);
    check(nt(1)->bold && nt(2)->bold && nt(3)->bold && !nt(4)->bold, QStringLiteral("Bold: all three selected notes, not the fourth"));
    check(us->index() == before + 1, QStringLiteral("... in one undo step"), QString::number(us->index() - before));
    QTest::mouseClick(italic, Qt::LeftButton);
    QTest::mouseClick(center, Qt::LeftButton);
    settle(150);
    check(nt(1)->italic && nt(3)->italic && nt(2)->align == Align::Center && nt(3)->align == Align::Center && !nt(4)->italic,
          QStringLiteral("Italic and Center: all three"));
    check(bold->isChecked() && italic->isChecked(), QStringLiteral("the bar shows the state of the selection"));
    shot(w, QStringLiteral("u27-three-notes"));
    // one note of other format in the selection: the bar shows neither state
    sc->selectIds({1, 4});
    settle(200);
    check(!bold->isChecked(), QStringLiteral("a selection that is partly bold shows Bold neutral"));
    // Undo (the writer's key on the board) takes the last change back from all three
    sc->selectIds({1, 2, 3});
    panel->view()->setFocus();
    QTest::keyClick(panel->view(), Qt::Key_Z, Qt::ControlModifier);
    settle(150);
    check(nt(1)->align != Align::Center && nt(2)->align != Align::Center && nt(3)->align != Align::Center && nt(1)->italic,
          QStringLiteral("one Undo takes Center back from all three"));
    QTest::mouseClick(center, Qt::LeftButton);
    settle(150);
    // kept in the file
    w = reopenWindow(w);
    if (!w || !w->project())
        return;
    BinderItem *again = itemByTitle(w->project(), QStringLiteral("Plot Map"));
    MindMapDoc *d2 = again ? mindmaps::docFor(w->project(), again->id) : nullptr;
    const Note *n1 = d2 ? d2->board.note(1) : nullptr;
    const Note *n4 = d2 ? d2->board.note(4) : nullptr;
    check(n1 && n4 && n1->bold && n1->italic && n1->align == Align::Center && !n4->bold, QStringLiteral("after closing and opening: the three notes keep their format, the fourth its own"));
    finishProject(w);
    dropWindow(w);
}

// ================================================================ U-28 Navigate > Inspect lists a tab added later
void caseU28()
{
    // Live Sync of this window: its own service on a free port, without discovery, its key in memory
    qputenv("QB_LS_PORT", "0");
    qputenv("QB_LS_NO_DISCOVERY", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 900);
    if (!w || !w->project())
        return;
    auto *insp = w->findChild<Inspector *>();
    if (QAction *si = action(w, QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    showDoc(w, textItems(w->project()).value(2));
    const QStringList off = entriesOf(w, QStringLiteral("Navigate"), QStringLiteral("Inspect"));
    check(!off.isEmpty() && !off.contains(QStringLiteral("Live Sync")), QStringLiteral("with Live Sync off, Navigate > Inspect has no Live Sync entry"), off.join(QLatin1String(", ")));
    auto setLiveSync = [&](bool on) {
        bool seen = false;
        withModal<OptionsDialog>(400, [&seen, on](OptionsDialog *d) {
            if (auto *pages = d->findChild<QListWidget *>(QStringLiteral("optionPages")))
                for (int i = 0; i < pages->count(); ++i)
                    if (pages->item(i)->text() == QLatin1String("Live Sync"))
                        pages->setCurrentRow(i);
            settle(300);
            if (auto *box = d->findChild<QCheckBox *>(QStringLiteral("liveSyncOn"))) {
                seen = true;
                if (box->isChecked() != on)
                    QTest::mouseClick(box, Qt::LeftButton, Qt::NoModifier, QPoint(8, box->height() / 2));
            }
            settle(600);
            d->reject();
        });
        chooseByMenu(w, QStringLiteral("options"));
        settle(800);
        return seen;
    };
    step(QStringLiteral("File > Options > Live Sync: Turn on Live Sync"));
    check(setLiveSync(true), QStringLiteral("the Live Sync page of the options has Turn on Live Sync"));
    check(waitFor([&] { return insp->extraTabVisible(QStringLiteral("livesync")); }, 10000), QStringLiteral("the inspector has the Live Sync tab now"));
    const QStringList on = entriesOf(w, QStringLiteral("Navigate"), QStringLiteral("Inspect"));
    check(on.contains(QStringLiteral("Live Sync")), QStringLiteral("Navigate > Inspect lists it when it opens"), on.join(QLatin1String(", ")));
    check(chooseMenu(w, {QStringLiteral("Navigate"), QStringLiteral("Inspect"), QStringLiteral("Live Sync")}), QStringLiteral("the entry is chosen by mouse"));
    settle(400);
    QWidget *tab = insp->findChild<QWidget *>(QStringLiteral("liveSyncTab"));
    check(tab && tab->isVisible(), QStringLiteral("... and the inspector shows the Live Sync tab"));
    shot(w, QStringLiteral("u28-livesync-tab"));
    step(QStringLiteral("Live Sync off again"));
    setLiveSync(false);
    check(waitFor([&] { return !insp->extraTabVisible(QStringLiteral("livesync")); }, 10000), QStringLiteral("the tab is hidden again"));
    const QStringList again = entriesOf(w, QStringLiteral("Navigate"), QStringLiteral("Inspect"));
    check(!again.contains(QStringLiteral("Live Sync")) && again.size() == off.size(), QStringLiteral("Navigate > Inspect no longer lists it"), again.join(QLatin1String(", ")));
    finishProject(w);
    dropWindow(w);
    qunsetenv("QB_LS_PORT");
    qunsetenv("QB_LS_NO_DISCOVERY");
}

// ================================================================ U-29 the welcome project in the dark theme
void caseU29()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w)
        return;
    clickLater(300, QStringLiteral("Use the Theme as It Is"), 20); // (asked when colors of one's own are set on top of the theme)
    check(menuPath(w, QStringLiteral("View > Themes > Dark Mode")), QStringLiteral("View > Themes > Dark Mode"));
    settle(400);
    w->closeProject();
    settle(300);
    // (asked only when the welcome project is there already) Windows 0.104.0: a fresh copy, made in the dark theme as a new
    // writer's is. On Windows the cases of one machine share the Documents folder: U-29 found the copy an earlier case had made in
    // the light theme, which keeps its own light look (ProjectLook), and measured that (1.77 : 1); Linux gives each case a home
    // of its own, so the question does not come there
    clickLater(300, QStringLiteral("Make a Fresh Copy"), 10);
    chooseByMenu(w, QStringLiteral("welcome"));
    settle(1200);
    check(w->project() != nullptr, QStringLiteral("Help > Welcome Project opens it in the dark theme"));
    if (!w->project()) {
        dropWindow(w);
        return;
    }
    Project *p = w->project();
    int docs = 0, lowDocs = 0, lowShots = 0;
    double worstText = 99;
    QString firstLow;
    const QList<BinderItem *> items = textItems(p, p->root());
    for (BinderItem *it : items) {
        TextEditor *e = showDoc(w, it);
        if (!e || e->toPlainText().trimmed().isEmpty())
            continue;
        ++docs;
        const int lowBefore = lowDocs;
        settle(200);
        const QColor base = e->viewport()->palette().color(e->viewport()->backgroundRole());
        const QColor painted = mostCommon(e->viewport()->grab().toImage());
        const QColor plainInk = e->palette().color(QPalette::Text);
        for (QTextBlock b = e->document()->begin(); b.isValid(); b = b.next()) {
            // what is painted: the stored format, with what the display adds on top (the theme's link color, a dark or light
            // text on a highlight: the highlighter's formats of the block)
            const QList<QTextLayout::FormatRange> shownRanges = b.layout() ? b.layout()->formats() : QList<QTextLayout::FormatRange>();
            for (auto f = b.begin(); !f.atEnd(); ++f) {
                const QTextFragment fr = f.fragment();
                if (!fr.isValid() || fr.text().trimmed().isEmpty())
                    continue;
                QTextCharFormat cf = fr.charFormat();
                const int at = fr.position() - b.position();
                for (const QTextLayout::FormatRange &r : shownRanges)
                    if (at >= r.start && at < r.start + r.length)
                        cf.merge(r.format);
                const QColor ink = cf.foreground().style() != Qt::NoBrush ? cf.foreground().color() : plainInk;
                const QColor behind = cf.background().style() != Qt::NoBrush ? cf.background().color() : painted;
                double r = theme::contrastRatio(ink, behind);
                QString colors = ink.name() + QStringLiteral(" on ") + behind.name();
                // a piece with a colour or a background of its own (a highlight, a comment's mark, a note in the text): what is painted
                // decides (the display blends and changes such colours)
                if (cf.background().style() != Qt::NoBrush || cf.foreground().style() != Qt::NoBrush)
                    r = paintedContrast(e, fr.position(), fr.length(), &colors);
                worstText = qMin(worstText, r);
                if (r < 4.5) {
                    ++lowDocs;
                    if (firstLow.count(QLatin1Char(';')) < 4)
                        firstLow += QStringLiteral("%1: \"%2\" %3 = %4; ").arg(it->title, fr.text().left(30), colors).arg(r, 0, 'f', 2);
                }
            }
        }
        if (docs <= 2 || (lowDocs > lowBefore && lowShots++ < 3))
            shot(w, QStringLiteral("u29-document-%1").arg(docs)); // (the first two, and up to three with text below the ratio)
        if (docs == 1)
            fact(QStringLiteral("U-29 editor colors"), QStringLiteral("text %1, palette background %2, painted %3").arg(plainInk.name(), base.name(), painted.name()));
    }
    check(docs >= 3, QStringLiteral("(%1 welcome documents looked at)").arg(docs));
    check(lowDocs == 0, QStringLiteral("every piece of text of the welcome documents reaches 4.5 : 1 in the dark theme (worst %1)").arg(worstText, 0, 'f', 2), firstLow);
    // the mind maps of the welcome project, as the board shows them in this theme
    int boards = 0, notes = 0, low = 0;
    double worstNote = 99;
    QString first;
    auto *insp = w->findChild<Inspector *>();
    if (QAction *si = action(w, QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    for (BinderItem *it : p->allItems()) {
        MindMapDoc *doc = mindmaps::docFor(p, it->id);
        if (!doc || doc->board.notes.isEmpty())
            continue;
        ++boards;
        selectItems(w, {it});
        settle(300);
        insp->showTab(Inspector::MindMap);
        settle(500);
        MindMapPanel *panel = insp->mindMapPanel();
        MindMapScene *sc = panel ? panel->view()->boardScene() : nullptr;
        if (!sc)
            continue;
        QColor board = doc->board.settings.background;
        if (!board.isValid())
            board = mostCommon(panel->view()->viewport()->grab().toImage());
        for (const Note &n : doc->board.notes) {
            if (n.isImage())
                continue;
            ++notes;
            QColor behind = board;
            if (n.look.fill.isValid()) {
                const double a = n.look.fill.alphaF();
                behind = QColor(int(n.look.fill.red() * a + board.red() * (1 - a) + 0.5), int(n.look.fill.green() * a + board.green() * (1 - a) + 0.5),
                                int(n.look.fill.blue() * a + board.blue() * (1 - a) + 0.5));
            } else {
                for (const Shape &s : doc->board.shapes)
                    if (s.look.fill.isValid() && s.rect.contains(n.pos))
                        behind = s.look.fill;
            }
            const double r = theme::contrastRatio(sc->textColor(n.look), behind);
            worstNote = qMin(worstNote, r);
            if (r < 4.5) {
                ++low;
                if (first.isEmpty())
                    first = QStringLiteral("\"%1\" %2 on %3 = %4").arg(n.text.left(30), sc->textColor(n.look).name(), behind.name()).arg(r, 0, 'f', 2);
            }
        }
        shot(w, QStringLiteral("u29-mindmap-%1").arg(boards));
    }
    check(boards >= 1 && notes >= 3, QStringLiteral("(%1 mind map(s), %2 notes of the welcome project looked at)").arg(boards).arg(notes));
    check(low == 0, QStringLiteral("every note's text on the board reaches 4.5 : 1 in the dark theme (worst %1)").arg(worstNote, 0, 'f', 2), first);
    fact(QStringLiteral("U-29 worst contrast: text / notes"), QStringLiteral("%1 / %2").arg(worstText, 0, 'f', 2).arg(worstNote, 0, 'f', 2));
    w->closeProject();
    dropWindow(w);
    AppSettings &as = AppSettings::instance();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
}

} // namespace cs
