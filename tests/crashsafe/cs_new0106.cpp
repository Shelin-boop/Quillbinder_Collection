// The cases of 0.106.0 (rc6): the toolbars at the panes' sides and where each upright toolbar stands (U-32), the turned boxes
// (U-33), the icon bar's standard set and Shelin's (U-34), full screen without the menu bar (U-35). (253's watcher count: S-F09.)
// Each one does what a writer does: the mouse on the grips, the right-click menus, the menus, the keys.
#include "cs.h"

#include "core/BinderItem.h"
#include "core/Project.h"
#include "ui/BarDock.h"
#include "ui/BarPlaces.h"
#include "ui/EditorPane.h"
#include "ui/GripBar.h"
#include "ui/IconDialogs.h"
#include "ui/MainWindow.h"
#include "ui/Profiles.h"
#include "ui/SideBar.h"
#include "ui/TextEditor.h"
#include "ui/TurnedBox.h"
#include "ui/Windows.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTest>
#include <QToolButton>

using namespace qb;

namespace cs {

namespace {

GripBar *barOf(MainWindow *w, const QString &name) { return w ? w->findChild<GripBar *>(name) : nullptr; }
SideBar *sideOf(GripBar *b) { return b ? qobject_cast<SideBar *>(b->parentWidget()) : nullptr; }
int edgeOfBar(GripBar *b)
{
    SideBar *s = sideOf(b);
    return s ? s->edge() : -1;
}
QRect inWindow(MainWindow *w, QWidget *x) { return x ? QRect(x->mapTo(w, QPoint()), x->size()) : QRect(); }

// the toolbar by its grip to a point of the window, with the mouse, in small steps
void dragBar(MainWindow *w, GripBar *bar, const QPoint &to)
{
    const QPoint from = bar->gripRect().center();
    const QPoint end = bar->mapFrom(w, to);
    QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 12; ++i) {
        QTest::mouseMove(bar, from + (end - from) * i / 12);
        settle(30);
    }
    QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, end);
    settle(500);
}

// the menu that a click opened: the entry whose text starts with `text` (empty: the first one not checked) is clicked
QString clickInPopup(const QString &text)
{
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (!menu)
        return QString();
    for (QAction *a : menu->actions()) {
        if (a->isSeparator() || !a->isEnabled() || a->menu())
            continue;
        QString t = a->text();
        t.remove(QLatin1Char('&'));
        if (text.isEmpty() ? (a->isCheckable() && !a->isChecked()) : t.startsWith(text)) {
            QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(a).center());
            settle(300);
            return t;
        }
    }
    menu->close();
    return QString();
}

TurnedButton *standInFor(GripBar *bar, const QString &boxName)
{
    if (!bar)
        return nullptr;
    for (QWidget *si : bar->standIns())
        if (auto *tb = qobject_cast<TurnedButton *>(si); tb && tb->box() && tb->box()->objectName() == boxName)
            return tb;
    return nullptr;
}

QStringList iconBarIds(MainWindow *w)
{
    QStringList ids;
    if (QToolBar *bar = barOf(w, QStringLiteral("iconBar")))
        for (QAction *a : bar->actions())
            if (a->objectName().startsWith(QLatin1String("iconBar_")))
                ids << a->objectName().mid(8);
    return ids;
}

} // namespace

// ================================================================ U-32 toolbars at the sides of the panes (0.106.0, item 254)
// Status by its grip to the editor's right side, Labels to the binder's left side, each where it was dropped; a click on the
// turned Status chooses a status; a hidden pane hides its toolbar and gives it back; another order of the panes and the upright
// window take the toolbars along; the places come back with the project; Reset Toolbar Places.
void caseU32()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    chooseByMenu(w, QStringLiteral("resetToolbarPlaces"));
    for (const char *k : {"showBarStatus", "showBarLabels"})
        if (QAction *a = action(w, QLatin1String(k)); a && !a->isChecked())
            chooseByMenu(w, QLatin1String(k));
    settle(300);
    GripBar *status = barOf(w, QStringLiteral("statusesBar")), *labels = barOf(w, QStringLiteral("labelsBar"));
    if (!status || !labels || !status->isVisible() || !labels->isVisible()) {
        check(false, QStringLiteral("the Status and Labels toolbars are shown"));
        finishProject(w);
        return;
    }
    TextEditor *e = showDoc(w, textItems(w->project()).value(1));
    BinderItem *doc = visiblePane(w) ? visiblePane(w)->currentItem() : nullptr;

    step(QStringLiteral("Status by its grip to the editor's right side"));
    const QRect ef = inWindow(w, w->findChild<QWidget *>(QStringLiteral("editorFrame")));
    const int grabStatus = status->gripRect().center().x();
    dragBar(w, status, QPoint(ef.right() - 14, ef.top() + 160));
    SideBar *er = sideOf(status);
    check(edgeOfBar(status) == barplaces::EditorRight && status->isVisible() && status->orientation() == Qt::Vertical,
          QStringLiteral("Status stands upright at the editor's right side"));
    check(er && qAbs(status->y() - (160 - grabStatus)) <= 4, QStringLiteral("... where it was dropped (its grip under the mouse)"),
          QString::number(status->y()));
    TurnedButton *turned = standInFor(status, QStringLiteral("statusBarBox"));
    auto *box = w->findChild<QComboBox *>(QStringLiteral("statusBarBox"));
    check(turned && turned->isVisible() && box && !box->isVisible() && turned->turnedText().endsWith(QStringLiteral("▾")) && status->width() < 70,
          QStringLiteral("its box turned: a narrow button with the status written top to bottom"), turned ? turned->turnedText() : QString());
    shot(w, QStringLiteral("u32-status-at-editor"));

    step(QStringLiteral("a click on the turned Status chooses another status"));
    if (turned && doc) {
        const int before = doc->status;
        QTest::mouseClick(turned, Qt::LeftButton, Qt::NoModifier, turned->rect().center());
        settle(300);
        const QString chosen = clickInPopup(QString());
        check(!chosen.isEmpty() && doc->status != before && turned->turnedText().startsWith(chosen.left(4)),
              QStringLiteral("the same list opens; the choice is the document's status and shows on the button"),
              QStringLiteral("%1: %2 -> %3 (button enabled %4, box enabled %5)").arg(chosen).arg(before).arg(doc->status)
                  .arg(turned->isEnabled()).arg(box && box->isEnabled()));
    }

    step(QStringLiteral("Labels by its grip into the strip inside the binder's left edge"));
    const QRect bf = inWindow(w, w->findChild<QWidget *>(QStringLiteral("binderFrame")));
    dragBar(w, labels, QPoint(bf.left() + 18, bf.top() + 300));
    check(edgeOfBar(labels) == barplaces::BinderLeft && labels->isVisible(), QStringLiteral("Labels stands upright at the binder's left side"));
    auto *binderFrame = w->findChild<PaneFrame *>(QStringLiteral("binderFrame"));
    check(binderFrame && binderFrame->pane() && inWindow(w, labels).right() <= inWindow(w, binderFrame->pane()).left() + 1,
          QStringLiteral("... left of the binder, inside the binder's frame"));
    shot(w, QStringLiteral("u32-labels-at-binder"));

    step(QStringLiteral("right-click > Place This Toolbar > At the Inspector's Left Side; the inspector off and on"));
    QStringList entries;
    check(rightClickChooseOn(labels, labels->gripRect().center(), QStringLiteral("Place This Toolbar > At the Inspector's Left Side"), &entries),
          QStringLiteral("the toolbar's right-click menu has the six sides of the panes"), entries.join(QLatin1String(", ")));
    settle(400);
    check(edgeOfBar(labels) == barplaces::InspectorLeft && labels->isVisible(), QStringLiteral("Labels stands at the inspector's left side"));
    chooseByMenu(w, QStringLiteral("showInspector"));
    settle(400);
    check(!labels->isVisible() && action(w, QStringLiteral("showBarLabels"))->isChecked(),
          QStringLiteral("the inspector switched off: its toolbar is hidden with it (View > Toolbars still has it on)"));
    chooseByMenu(w, QStringLiteral("showInspector"));
    settle(400);
    check(labels->isVisible() && edgeOfBar(labels) == barplaces::InspectorLeft, QStringLiteral("the inspector back: its toolbar is back"));

    step(QStringLiteral("View > Layout > Inspector, Editor, Binder"));
    chooseByMenu(w, QStringLiteral("layoutOrderIEB"));
    settle(500);
    check(inWindow(w, labels).left() < inWindow(w, w->findChild<QWidget *>(QStringLiteral("editorFrame"))).left()
              && inWindow(w, status).left() > inWindow(w, w->findChild<QWidget *>(QStringLiteral("editorArea"))).right() - 2,
          QStringLiteral("the toolbars go with their panes (Labels with the inspector at the left, Status at the editor's right)"));
    shot(w, QStringLiteral("u32-order-ieb"));
    chooseByMenu(w, QStringLiteral("layoutOrderBEI"));
    settle(500);

    step(QStringLiteral("the window taller than wide"));
    // (Android 0.109.2) the tablet is turned: the main window takes the screen's size back when it is given another one
    outsideSteps({QStringLiteral("rotate 1")}, 30000);
    waitFor([w] { return w->isUpright(); }, 15000);
    settle(1200);
    check(w->isUpright() && status->isVisible() && edgeOfBar(status) == barplaces::EditorRight && labels->isVisible()
              && edgeOfBar(labels) == barplaces::InspectorLeft,
          QStringLiteral("an upright window: the toolbars stay with their panes"));
    shot(w, QStringLiteral("u32-upright"));
    outsideSteps({QStringLiteral("rotate 0")}, 30000);
    waitFor([w] { return !w->isUpright(); }, 15000);
    settle(1200);

    step(QStringLiteral("the project closed and opened again"));
    const int top = status->y();
    w = reopenWindow(w);
    if (!w)
        return;
    settle(600);
    status = barOf(w, QStringLiteral("statusesBar"));
    labels = barOf(w, QStringLiteral("labelsBar"));
    check(status && labels && edgeOfBar(status) == barplaces::EditorRight && edgeOfBar(labels) == barplaces::InspectorLeft && qAbs(status->y() - top) <= 2,
          QStringLiteral("both are where they were, Status at its height"), status ? QString::number(status->y()) : QString());
    const QString kept = QSettings().value(BarDock::computerKey()).toStringList().join(QLatin1Char(' '));
    // (Android 0.106.0, the Android phase: empty on the tablet in the full run of 2026-12-16) which keys of places there are, and
    // the computer's id, when the check fails
    QStringList placeKeys;
    if (!(kept.contains(QLatin1String("editorRight|statusesBar:")) && kept.contains(QLatin1String("inspectorLeft|labelsBar:"))))
        for (const QString &k : QSettings().allKeys())
            if (k.contains(QLatin1String("barPlacesOf")) || k == QLatin1String("window/barRows") || k == QLatin1String("profile/computerId"))
                placeKeys << k + QLatin1Char('=') + QSettings().value(k).toStringList().join(QLatin1Char(' ')).left(80);
    check(kept.contains(QLatin1String("editorRight|statusesBar:")) && kept.contains(QLatin1String("inspectorLeft|labelsBar:")),
          QStringLiteral("... kept for this computer"),
          kept + (placeKeys.isEmpty() ? QString() : QStringLiteral(" | key %1; %2; settings file %3").arg(BarDock::computerKey(),
                                                                                                         placeKeys.join(QLatin1String("; ")), QSettings().fileName())));

    step(QStringLiteral("View > Toolbars > Reset Toolbar Places"));
    check(chooseByMenu(w, QStringLiteral("resetToolbarPlaces")), QStringLiteral("Reset Toolbar Places is chosen by mouse"));
    settle(500);
    check(status && labels && status->parentWidget() == w && labels->parentWidget() == w && status->orientation() == Qt::Horizontal,
          QStringLiteral("both are back at the top, lying"));
    (void)e;
    finishProject(w);
}

// ================================================================ U-33 the turned boxes (0.106.0, item 254)
// The Style and Font toolbar at the right edge: a style and the line spacing chosen on the turned buttons, the size typed in
// the popup; the Search toolbar at the left edge: the quick search typed in its popup opens a document.
void caseU33()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    chooseByMenu(w, QStringLiteral("resetToolbarPlaces"));
    settle(300);
    const QList<BinderItem *> docs = textItems(w->project());
    TextEditor *e = showDoc(w, docs.value(1));
    GripBar *format = barOf(w, QStringLiteral("formatBar")), *search = barOf(w, QStringLiteral("searchBar"));
    if (!e || !format || !search) {
        check(false, QStringLiteral("(a document and the two toolbars)"));
        finishProject(w);
        return;
    }
    step(QStringLiteral("right-click the Style and Font toolbar > Place This Toolbar > At the Right Edge"));
    check(rightClickChooseOn(format, format->gripRect().center(), QStringLiteral("Place This Toolbar > At the Right Edge")),
          QStringLiteral("Place This Toolbar > At the Right Edge"));
    settle(500);
    TurnedButton *style = standInFor(format, QStringLiteral("styleCombo"));
    auto *styleCombo = w->findChild<QComboBox *>(QStringLiteral("styleCombo"));
    check(edgeOfBar(format) == barplaces::Right && style && style->isVisible() && styleCombo && !styleCombo->isVisible() && format->width() < 80,
          QStringLiteral("upright at the right edge: the style list is a narrow button"), QString::number(format->width()));
    shot(w, QStringLiteral("u33-format-turned"));

    step(QStringLiteral("a style chosen on the turned button"));
    if (style) {
        e->setFocus();
        QTextCursor c = e->textCursor();
        c.movePosition(QTextCursor::Start);
        e->setTextCursor(c);
        const QString before = styleCombo->currentText();
        QTest::mouseClick(style, Qt::LeftButton, Qt::NoModifier, style->rect().center());
        settle(300);
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QString chosen;
        // (the style list is the rows of a list in the menu, as in the box's own popup)
        if (auto *rows = menu ? menu->findChild<QListWidget *>(QStringLiteral("styleListRows")) : nullptr)
            for (int r = 0; r < rows->count() && chosen.isEmpty(); ++r) {
                QListWidgetItem *it = rows->item(r);
                const QString t = it->text().trimmed();
                if (!t.isEmpty() && t != before && (it->flags() & Qt::ItemIsEnabled) && !rows->visualItemRect(it).isEmpty()) {
                    chosen = t;
                    QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::NoModifier, rows->visualItemRect(it).center());
                }
            }
        if (menu && chosen.isEmpty())
            menu->close();
        settle(400);
        check(menu && !chosen.isEmpty() && styleCombo->currentText() != before && style->turnedText().startsWith(styleCombo->currentText()),
              QStringLiteral("the style list opens; the chosen style is the paragraph's, written on the button"),
              QStringLiteral("%1 -> %2 (%3)").arg(before, styleCombo->currentText(), chosen));
    }
    step(QStringLiteral("the line spacing chosen on its turned button"));
    {
        TurnedButton *line = nullptr;
        for (QWidget *si : format->standIns())
            if (auto *tb = qobject_cast<TurnedButton *>(si); tb && tb->kind() == turned::Kind::List && tb->turnedText().contains(QLatin1Char('x')))
                line = tb;
        if (line) {
            e->setFocus();
            QTest::mouseClick(line, Qt::LeftButton, Qt::NoModifier, line->rect().center());
            settle(300);
            const QString chosen = clickInPopup(QStringLiteral("2"));
            check(!chosen.isEmpty() && line->turnedText().startsWith(QLatin1Char('2')),
                  QStringLiteral("the line spacing 2 chosen: the button says 2"), line->turnedText());
        } else {
            check(false, QStringLiteral("the line spacing has a turned button"));
        }
    }
    step(QStringLiteral("the size typed in the popup of its icon"));
    TurnedButton *size = nullptr;
    for (QWidget *si : format->standIns())
        if (auto *tb = qobject_cast<TurnedButton *>(si); tb && tb->kind() == turned::Kind::Field)
            size = tb;
    if (size) {
        e->setFocus();
        e->selectAll();
        QTest::mouseClick(size, Qt::LeftButton, Qt::NoModifier, size->rect().center());
        settle(300);
        auto *spin = QApplication::activePopupWidget() ? QApplication::activePopupWidget()->findChild<QDoubleSpinBox *>(QStringLiteral("sizeSpinPopupField")) : nullptr;
        check(spin && spin->isVisible(), QStringLiteral("a click on the size's icon opens the size in a small popup"));
        if (spin) {
            spin->selectAll();
            QTest::keyClicks(spin, QStringLiteral("18"));
            QTest::keyClick(spin, Qt::Key_Return);
            settle(400);
            check(qAbs(e->fontSizeAtCursor() - 18) < 0.1, QStringLiteral("typed 18 and Return: the selected text is 18 points"),
                  QString::number(e->fontSizeAtCursor()));
        }
    } else {
        check(false, QStringLiteral("the size has an icon"));
    }
    shot(w, QStringLiteral("u33-format-chosen"));

    step(QStringLiteral("the Search toolbar to the left edge; the quick search typed in its popup"));
    check(rightClickChooseOn(search, search->gripRect().center(), QStringLiteral("Place This Toolbar > At the Left Edge")),
          QStringLiteral("Place This Toolbar > At the Left Edge"));
    settle(500);
    TurnedButton *quick = standInFor(search, QStringLiteral("quickSearch"));
    BinderItem *target = docs.size() > 2 ? docs.value(2) : nullptr;
    check(edgeOfBar(search) == barplaces::Left && quick && quick->isVisible(), QStringLiteral("the quick search is an icon at the left edge"));
    if (quick && target) {
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, quick->rect().center());
        settle(300);
        auto *field = QApplication::activePopupWidget() ? QApplication::activePopupWidget()->findChild<QLineEdit *>(QStringLiteral("quickSearchPopupField")) : nullptr;
        check(field && field->hasFocus(), QStringLiteral("a click opens the field in a popup, ready for the keys"));
        if (field) {
            QTest::keyClicks(field, target->title);
            QCompleter *comp = w->findChild<QLineEdit *>(QStringLiteral("quickSearch"))->completer();
            const bool listed = waitFor([&] { return comp && comp->popup() && comp->popup()->isVisible(); }, 3000);
            check(listed, QStringLiteral("the matches show under the popup's field"));
            shot(w, QStringLiteral("u33-quick-search"));
            if (listed) {
                // the row of the document, clicked (a title can be the start of others: "Scene 2" and "Scene 20"; the list
                // has headers that cannot be chosen)
                QAbstractItemView *pop = comp->popup();
                QModelIndex at;
                for (int r = 0; r < pop->model()->rowCount() && !at.isValid(); ++r) {
                    const QModelIndex idx = pop->model()->index(r, 0);
                    if ((pop->model()->flags(idx) & Qt::ItemIsSelectable) && idx.data().toString() == target->title)
                        at = idx;
                }
                if (at.isValid()) {
                    pop->scrollTo(at);
                    QTest::mouseClick(pop->viewport(), Qt::LeftButton, Qt::NoModifier, pop->visualRect(at).center());
                }
                settle(800);
                check(at.isValid() && visiblePane(w) && visiblePane(w)->items().contains(target) && !QApplication::activePopupWidget(),
                      QStringLiteral("a click on its row opens the document; the popup goes"),
                      visiblePane(w) && !visiblePane(w)->items().isEmpty() ? visiblePane(w)->items().first()->title : QString());
            }
        }
    }
    chooseByMenu(w, QStringLiteral("resetToolbarPlaces"));
    settle(400);
    check(styleCombo && styleCombo->isVisible() && format->orientation() == Qt::Horizontal, QStringLiteral("Reset: the boxes are back in their rows"));
    finishProject(w);
}

// ================================================================ U-34 the icon bar's standard set; Shelin's (0.106.0, items 256, 257)
void caseU34()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    if (QAction *a = action(w, QStringLiteral("showIconBar")); a && !a->isChecked())
        chooseByMenu(w, QStringLiteral("showIconBar"));
    settle(200);
    const QStringList mine = {QStringLiteral("qb-cog"), QStringLiteral("qb-book-blue"), QStringLiteral("qb-warning")};
    step(QStringLiteral("Choose Icons for the Icon Bar: three icons, Save as Standard Set, OK"));
    bool saved = false;
    withModal<QDialog>(400, [&](QDialog *d) {
        auto *dlg = qobject_cast<IconBarDialog *>(d);
        if (!dlg) {
            d->reject();
            return;
        }
        dlg->chosenList()->clear();
        for (const QString &id : mine)
            dlg->addIcon(id);
        if (auto *b = d->findChild<QPushButton *>(QStringLiteral("iconBarSaveStandard")))
            QTest::mouseClick(b, Qt::LeftButton);
        settle(200);
        auto *note = d->findChild<QLabel *>(QStringLiteral("iconBarSavedNote"));
        saved = note && note->isVisible();
        shot(d, QStringLiteral("u34-saved"));
        d->accept();
    });
    chooseByMenu(w, QStringLiteral("customizeIconBar"));
    settle(600);
    check(saved, QStringLiteral("Save as Standard Set says the set is saved"));
    check(iconBarIds(w) == mine, QStringLiteral("the bar shows the three icons"), iconBarIds(w).join(QLatin1Char(' ')));
    step(QStringLiteral("another icon added, then Standard Set: the saved three come back"));
    QStringList back;
    withModal<QDialog>(400, [&](QDialog *d) {
        auto *dlg = qobject_cast<IconBarDialog *>(d);
        if (!dlg) {
            d->reject();
            return;
        }
        dlg->addIcon(QStringLiteral("qb-question"));
        if (auto *b = d->findChild<QPushButton *>(QStringLiteral("iconBarStandard")))
            QTest::mouseClick(b, Qt::LeftButton);
        settle(200);
        back = dlg->icons();
        d->accept();
    });
    chooseByMenu(w, QStringLiteral("customizeIconBar"));
    settle(600);
    check(back == mine, QStringLiteral("Standard Set gives the saved set back"), back.join(QLatin1Char(' ')));
    step(QStringLiteral("the profile Shelin's, then Default"));
    w->switchProfile(profiles::builtInName());
    settle(800);
    const QStringList shelin = {QStringLiteral("qb-book-green"), QStringLiteral("qb-book-blue"), QStringLiteral("qb-proofread"),
                                QStringLiteral("qb-checked"), QStringLiteral("qb-unchecked"), QStringLiteral("qb-notepad-white"),
                                QStringLiteral("qb-thought-bubble"), QStringLiteral("qb-cog"), QStringLiteral("qb-question"),
                                QStringLiteral("qb-warning")};
    check(iconBarIds(w) == shelin, QStringLiteral("Shelin's shows its ten icons in the bar"), iconBarIds(w).join(QLatin1Char(' ')));
    shot(w, QStringLiteral("u34-shelins"));
    QStringList ownStd;
    withModal<QDialog>(400, [&](QDialog *d) {
        if (auto *b = d->findChild<QPushButton *>(QStringLiteral("iconBarStandard")))
            QTest::mouseClick(b, Qt::LeftButton);
        settle(200);
        if (auto *dlg = qobject_cast<IconBarDialog *>(d))
            ownStd = dlg->icons();
        d->reject();
    });
    chooseByMenu(w, QStringLiteral("customizeIconBar"));
    settle(600);
    check(ownStd == shelin, QStringLiteral("... and its Standard Set is the same ten"), ownStd.join(QLatin1Char(' ')));
    answerBoxLater(300, QMessageBox::Yes); // (Default keeps fewer backups than Shelin's: the program asks first)
    w->switchProfile(profiles::defaultName());
    settle(800);
    check(iconBarIds(w) == mine, QStringLiteral("back in Default: its own bar and set (the three icons) again"), iconBarIds(w).join(QLatin1Char(' ')));
    finishProject(w);
}

// ================================================================ U-35 full screen without the menu bar (0.106.0, item 258)
void caseU35()
{
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1400, 900);
    if (!w || !w->project())
        return;
    TextEditor *e = showDoc(w, textItems(w->project()).value(1));
    if (!e)
        return;
    step(QStringLiteral("Ctrl+Shift+F11"));
    e->setFocus();
    QTest::keyClick(e, Qt::Key_F11, Qt::ControlModifier | Qt::ShiftModifier);
    check(waitFor([&] { return w->isFullScreen(); }, 3000), QStringLiteral("Ctrl+Shift+F11: full screen"));
    settle(500);
    QToolButton *menus = w->fullScreenMenuButton();
    check(w->menuBar()->isHidden() && menus && menus->isVisible() && inWindow(w, menus).left() < 10 && inWindow(w, menus).bottom() > w->height() - 80,
          QStringLiteral("no menu bar; the Menus button at the bottom left"));
    shot(w, QStringLiteral("u35-full-screen"));
    step(QStringLiteral("a shortcut works without the menu bar: Ctrl+B in the text"));
    QTextCursor c = e->textCursor();
    c.movePosition(QTextCursor::StartOfWord);
    c.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);
    e->setTextCursor(c);
    QTest::keyClick(e, Qt::Key_B, Qt::ControlModifier);
    settle(200);
    check(e->textCursor().charFormat().fontWeight() >= QFont::Bold, QStringLiteral("Ctrl+B makes the word bold"));
    QTest::keyClick(e, Qt::Key_B, Qt::ControlModifier);
    step(QStringLiteral("the Menus button: all menus, Leave Full Screen last"));
    if (menus) {
        QTest::mouseClick(menus, Qt::LeftButton, Qt::NoModifier, menus->rect().center());
        settle(400);
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        int sub = 0;
        if (menu)
            for (QAction *a : menu->actions())
                sub += a->menu() ? 1 : 0;
        check(menu && sub >= 8 && menu->actions().last()->objectName() == QLatin1String("leaveFullScreen"),
              QStringLiteral("the list has the menus of the menu bar and Leave Full Screen"), QString::number(sub));
        shot(w, QStringLiteral("u35-menus"));
        clickInPopup(menu ? menu->actions().last()->text().remove(QLatin1Char('&')) : QString());
        check(waitFor([&] { return !w->isFullScreen(); }, 3000) && !w->menuBar()->isHidden(),
              QStringLiteral("Leave Full Screen: the window as before, with its menu bar"));
    }
    step(QStringLiteral("View > Full Screen, then Escape in the text"));
    chooseByMenu(w, QStringLiteral("fullScreen"));
    waitFor([&] { return w->isFullScreen(); }, 3000);
    e->setFocus();
    QTest::keyClick(e, Qt::Key_Escape);
    check(waitFor([&] { return !w->isFullScreen(); }, 3000) && !w->menuBar()->isHidden(), QStringLiteral("Escape in the text leaves full screen"));
    step(QStringLiteral("F11 is still focus mode"));
    e->setFocus();
    QTest::keyClick(e, Qt::Key_F11);
    QPointer<CompositionWindow> comp;
    waitFor([&] {
        for (QWidget *t : QApplication::topLevelWidgets())
            if (auto *cw = qobject_cast<CompositionWindow *>(t); cw && cw->isVisible())
                comp = cw;
        return !comp.isNull();
    }, 3000);
    check(!comp.isNull(), QStringLiteral("F11 opens focus mode"));
    if (comp) {
        comp->activateWindow();
        (void)QTest::qWaitForWindowActive(comp, 2000);
        QWidget *in = QApplication::focusWidget() && comp->isAncestorOf(QApplication::focusWidget()) ? QApplication::focusWidget() : comp.data();
        QTest::keyClick(in, Qt::Key_F11);
        check(waitFor([&] { return comp.isNull() || !comp->isVisible(); }, 3000), QStringLiteral("... and F11 closes it"));
    }
    step(QStringLiteral("closed in full screen, opened again"));
    w->activateWindow();
    chooseByMenu(w, QStringLiteral("fullScreen"));
    check(waitFor([&] { return w->isFullScreen(); }, 3000), QStringLiteral("View > Full Screen after focus mode: full screen"));
    fact(QStringLiteral("U-35 in full screen: window/fullScreen"), QSettings().value(QStringLiteral("window/fullScreen")).toString());
    {
        // (reopenWindow, with the setting read between closing and opening)
        const QString path = projectPathOf(w->project());
        QString err;
        w->project()->save(&err);
        w->closeProject();
        settle(400);
        dropWindow(w);
        fact(QStringLiteral("U-35 after closing: window/fullScreen"), QSettings().value(QStringLiteral("window/fullScreen")).toString());
        w = openWindow(path);
        // (Windows 0.106.0: where the full screen went, when it did)
        fact(QStringLiteral("U-35 the new window: state, menu bar hidden"),
             QStringLiteral("%1, %2").arg(int(w->windowState())).arg(w->menuBar()->isHidden()));
    }
    if (!w)
        return;
    check(waitFor([&] { return w->isFullScreen(); }, 3000) && w->menuBar()->isHidden(),
          QStringLiteral("the next start is in full screen (File > Options > General > Startup)"),
          QStringLiteral("full screen %1, menu bar hidden %2, state %3").arg(w->isFullScreen()).arg(w->menuBar()->isHidden()).arg(int(w->windowState())));
    w->leaveFullScreen();
    waitFor([&] { return !w->isFullScreen(); }, 3000);
    finishProject(w);
}

} // namespace cs
