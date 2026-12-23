// 0.100.0, the small items (package P8):
//  - item 134: a click on a message that is cut off (the footer's note, the message line) opens its full text in a small
//    window with Copy and Close; a message that is not cut off does not.
//  - item 139: the mind map's wheel and a touchpad's swipe zoom around the pointer, with or without Ctrl; the right button
//    held and moved moves the map; a right click that does not move opens the menu when the button is released.
//  - S-I06: undoing the making of a note that is being edited does not crash (the text child's focus-out reached the scene
//    while the item was taken apart).
//  - item 137: 0.100.0 sorts after 0.99.x and before 1.0.0 in the program and in every tool that compares versions.
//  - item 130 (AU-05 to AU-10): crash note and report without titles for an encrypted project; the handwriting lines' limit;
//    no Accept-Language in the update request; the passphrase check without a dictionary of one language; "Encrypted
//    backups" follows "Encrypted project" at once.
// (xvfb-run -a ./qb_v0100e_tests /tmp/shots)
#include "AppInfo.h"
#include "core/Addons.h"
#include "core/BinderModel.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/crypto/Passphrase.h"
#include "ui/AppSettings.h"
#include "ui/CrashDialogs.h"
#include "ui/EncryptionPage.h"
#include "ui/FooterStatus.h"
#include "ui/FullMessageDialog.h"
#include "ui/MainWindow.h"
#include "ui/MessageLine.h"
#include "ui/MindMapController.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/Theme.h"
#include "ui/UpdateChecker.h"
#include "ui/handwriting/LearningStore.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGraphicsTextItem>
#include <QGuiApplication>
#include <QImage>
#include <QPlainTextEdit>
#include <QProcess>
#include <QStandardPaths>
#include <QPushButton>
#include <QScrollBar>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>
#include <QWheelEvent>
#include <cstdio>
#include <functional>

using namespace qb;
using namespace qb::mindmap;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static void shot(QWidget *w, const QString &name)
{
    if (w && !outDir.isEmpty())
        w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
static bool waitFor(const std::function<bool()> &done, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms)
        QTest::qWait(10);
    return done();
}
static QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static FullMessageDialog *openDialog()
{
    FullMessageDialog *found = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *d = qobject_cast<FullMessageDialog *>(w); d && d->isVisible())
            found = d;
    return found;
}
static void closeDialogs()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *d = qobject_cast<FullMessageDialog *>(w))
            d->close();
    settle(50);
}
static QPushButton *buttonOf(QWidget *w, const char *name) { return w ? w->findChild<QPushButton *>(QLatin1String(name)) : nullptr; }

// ---------------------------------------------------------------- item 134
static void fullMessages(MainWindow &w)
{
    std::printf("== item 134: a message that is cut off opens in full\n");
    const QString longText = QStringLiteral("This is a long message about something that went on in the background, with so many words that it "
                                            "cannot fit into the small line of the footer, and it ends with the word LASTWORD.");
    // the footer's note, in a narrow footer
    {
        FooterStatus fs;
        // (Windows 0.100.0) a window with a title bar is kept at Windows' smallest width (about 120 px there): the footer is shown
        // without a frame, as it is in the program (a part of the window, never a window of its own)
        fs.setWindowFlag(Qt::FramelessWindowHint);
        fs.resize(160, 20);
        fs.show();
        settle(100);
        fs.showNote(longText, 0);
        settle(100);
        check(fs.cutText() == longText, QStringLiteral("the footer: a note wider than the footer counts as cut off"), fs.cutText());
        QTest::mouseClick(&fs, Qt::LeftButton);
        settle(150);
        FullMessageDialog *d = openDialog();
        check(d && d->text() == longText, QStringLiteral("... a click opens the full text in a window"));
        if (d) {
            shot(d, QStringLiteral("v0100e-full-message"));
            check(d->width() <= 480 && d->height() <= 320 && d->width() >= 260, QStringLiteral("... the window is small (%1 x %2)").arg(d->width()).arg(d->height()));
            auto *edit = d->findChild<QPlainTextEdit *>(QStringLiteral("fullMessageText"));
            check(edit && edit->isReadOnly() && edit->verticalScrollBar(), QStringLiteral("... the text is read-only and scrolls"));
            QApplication::clipboard()->setText(QStringLiteral("before"));
            QPushButton *copy = buttonOf(d, "fullMessageCopy");
            check(copy != nullptr, QStringLiteral("... it has a Copy button"));
            if (copy)
                copy->click();
            check(QApplication::clipboard()->text() == longText, QStringLiteral("... Copy puts the whole text on the clipboard"));
            QPushButton *close = buttonOf(d, "fullMessageClose");
            check(close != nullptr, QStringLiteral("... and a Close button"));
            if (close)
                close->click();
            settle(150);
            check(openDialog() == nullptr, QStringLiteral("... Close closes it"));
        }
        // a short note is not cut off
        fs.resize(600, 20);
        fs.showNote(QStringLiteral("Short."), 0);
        settle(100);
        check(fs.cutText().isEmpty(), QStringLiteral("a short note is not cut off"));
        QTest::mouseClick(&fs, Qt::LeftButton);
        settle(100);
        check(openDialog() == nullptr, QStringLiteral("... and a click on it opens nothing"));
        // a narrow footer shows a mark: the click gives the full text too
        fs.showNote(longText, 0);
        fs.resize(14, 20);
        settle(100);
        check(fs.isMark() && fs.cutText() == longText, QStringLiteral("a footer too narrow for text shows a mark that holds the text"));
        QTest::mouseClick(&fs, Qt::LeftButton);
        settle(100);
        check(openDialog() != nullptr, QStringLiteral("... and the mark's click opens it"));
        closeDialogs();
        // the save state that is cut off
        fs.clearNote();
        fs.resize(14, 20);
        fs.setSave(QStringLiteral("Not saved: the last save failed at 14:03"), QStringLiteral("The latest changes are only in this window."),
                   FooterStatus::Failed);
        settle(100);
        QTest::mouseClick(&fs, Qt::LeftButton);
        settle(100);
        FullMessageDialog *s = openDialog();
        check(s && s->text().contains(QLatin1String("failed at 14:03")) && s->text().contains(QLatin1String("only in this window")),
              QStringLiteral("the save state shrunk to a mark opens with its text and its explanation"));
        closeDialogs();
    }
    // the same inside the program's window: 0.103.1 (item 227) the note stands at the right of the bottom line (the inspector's foot),
    // cut off with "..." in one line; a click opens the whole text
    {
        w.showStatusNote(longText, 0);
        settle(150);
        MessageLine *line = w.statusLine();
        check(line && line->shownStanding() == longText && line->isInline(), QStringLiteral("the bottom line holds the program's note"));
        if (line && line->isCutOff()) {
            QTest::mouseClick(line, Qt::LeftButton);
            settle(150);
            check(openDialog() != nullptr && openDialog()->text() == longText, QStringLiteral("... and a click on it opens the window (cut off here)"));
        } else {
            check(line != nullptr, QStringLiteral("... (the line is wide enough here: nothing is cut off)"));
        }
        closeDialogs();
        w.clearStatusNote();
    }
    // the message line under the binder
    {
        MessageLine ml;
        ml.resize(220, 60);
        QString veryLong;
        for (int i = 0; i < 40; ++i)
            veryLong += QStringLiteral("word%1 ").arg(i);
        veryLong += QStringLiteral("LASTWORD");
        ml.show();
        ml.post(veryLong, 60000);
        settle(100);
        check(ml.isCutOff(), QStringLiteral("the message line: a message of more than three lines is cut off"));
        QTest::mouseClick(&ml, Qt::LeftButton);
        settle(150);
        FullMessageDialog *d = openDialog();
        check(d && d->text() == veryLong, QStringLiteral("... a click opens its full text"));
        check(ml.shownText().isEmpty(), QStringLiteral("... and the message is done"));
        closeDialogs();
        ml.post(QStringLiteral("Short message"), 60000);
        settle(100);
        check(!ml.isCutOff(), QStringLiteral("a short message is not cut off"));
        QTest::mouseClick(&ml, Qt::LeftButton);
        settle(100);
        check(openDialog() == nullptr && ml.shownText().isEmpty(), QStringLiteral("... its click only ends it, as before"));
    }
}

// ---------------------------------------------------------------- item 139 and S-I06
static QWheelEvent wheel(QWidget *target, const QPoint &pos, int angleY, Qt::KeyboardModifiers mods = Qt::NoModifier,
                         const QPoint &pixel = QPoint())
{
    return QWheelEvent(QPointF(pos), QPointF(target->mapToGlobal(pos)), pixel, QPoint(0, angleY), Qt::NoButton, mods, Qt::NoScrollPhase,
                       false);
}
static void sendMouse(QWidget *target, QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, QPointF(pos), QPointF(target->mapToGlobal(pos)), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(target, &e);
}

static void mindMap(Project *p)
{
    std::printf("== item 139: the mind map's wheel, right button and menu\n");
    BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Map"));
    MindMapDoc *doc = mindmaps::docFor(p, a->id);
    doc->change(QStringLiteral("notes"), [doc] {
        for (int i = 0; i < 3; ++i) {
            Note n;
            n.id = i + 1;
            n.text = QStringLiteral("Note %1 with some words").arg(i + 1);
            n.pos = QPointF(40 + i * 220, 60 + i * 150);
            n.width = 160;
            doc->board.notes << n;
        }
    });
    doc->undoStack()->clear();
    MindMapWindow *win = MindMapWindow::open(doc, nullptr);
    win->resize(900, 600);
    win->show();
    win->activateWindow();
    (void)QTest::qWaitForWindowActive(win, 2000);
    settle(300);
    MindMapView *view = win->view();
    MindMapController *ctl = win->controller();
    MindMapScene *scene = view->boardScene();
    QWidget *vp = view->viewport();
    view->setFocus();
    settle(100);

    // the wheel zooms around the pointer, with and without Ctrl
    const QPoint at(300, 200);
    const QPointF sceneBefore = view->mapToScene(at);
    const double z0 = view->zoom();
    QWheelEvent up = wheel(vp, at, 120);
    QApplication::sendEvent(vp, &up);
    settle(50);
    const double z1 = view->zoom();
    const QPointF sceneAfter = view->mapToScene(at);
    check(z1 > z0 * 1.1, QStringLiteral("the wheel alone zooms in (%1 -> %2)").arg(z0).arg(z1));
    check(qAbs(sceneAfter.x() - sceneBefore.x()) < 2.0 && qAbs(sceneAfter.y() - sceneBefore.y()) < 2.0,
          QStringLiteral("... around the pointer (the point under it stays)"),
          QStringLiteral("%1,%2 -> %3,%4").arg(sceneBefore.x()).arg(sceneBefore.y()).arg(sceneAfter.x()).arg(sceneAfter.y()));
    QWheelEvent down = wheel(vp, at, -120);
    QApplication::sendEvent(vp, &down);
    settle(50);
    check(view->zoom() < z1, QStringLiteral("the wheel the other way zooms out"));
    QWheelEvent ctrl = wheel(vp, at, 120, Qt::ControlModifier);
    const double z2 = view->zoom();
    QApplication::sendEvent(vp, &ctrl);
    settle(50);
    check(view->zoom() > z2 * 1.1, QStringLiteral("Ctrl + wheel zooms too"));
    // a touchpad's swipe: small steps with pixel deltas
    const double z3 = view->zoom();
    for (int i = 0; i < 6; ++i) {
        QWheelEvent swipe = wheel(vp, at, 20, Qt::NoModifier, QPoint(0, 6));
        QApplication::sendEvent(vp, &swipe);
    }
    settle(50);
    check(view->zoom() > z3 * 1.05, QStringLiteral("a touchpad's swipe (small steps) zooms"), QString::number(view->zoom()));
    QWheelEvent sideways(QPointF(at), QPointF(vp->mapToGlobal(at)), QPoint(), QPoint(120, 0), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    const double z4 = view->zoom();
    QApplication::sendEvent(vp, &sideways);
    check(qFuzzyCompare(view->zoom(), z4), QStringLiteral("a sideways swipe does not zoom"));
    // (0.109.4, as Android 0.109.0, found by this suite on the tablet's large window) the wheel zooms around the pointer also at the
    // edge of the board: scrolled to its end, with the pointer in a corner of the view, the point under it moved (0.109.3: by 15 to
    // 550 px of the board when zooming in), because the board was not as large as the view had to go
    {
        const QSize was = win->size();
        const double zoomWas = view->zoom();
        QStringList moved;
        int tried = 0;
        for (QSize sz : {QSize(900, 600), QSize(2400, 1500)}) {
            win->resize(sz);
            settle(200);
            for (int corner = 0; corner < 4; ++corner)
                for (int dir : {120, -120})
                    for (double z : {0.3, 1.0, 3.0}) {
                        view->setZoom(z);
                        settle(30);
                        const bool right = corner & 1, bottom = corner & 2;
                        QScrollBar *h = view->horizontalScrollBar(), *v = view->verticalScrollBar();
                        h->setValue(right ? h->maximum() : h->minimum());
                        v->setValue(bottom ? v->maximum() : v->minimum());
                        settle(30);
                        const QPoint pt(right ? vp->width() - 5 : 5, bottom ? vp->height() - 5 : 5);
                        const QPointF before = view->mapToScene(pt);
                        QWheelEvent wv = wheel(vp, pt, dir);
                        QApplication::sendEvent(vp, &wv);
                        settle(30);
                        const QPointF after = view->mapToScene(pt);
                        ++tried;
                        if (qAbs(after.x() - before.x()) >= 2.0 || qAbs(after.y() - before.y()) >= 2.0)
                            moved << QStringLiteral("%1 x %2, corner %3, %4 from %5: %6,%7").arg(sz.width()).arg(sz.height()).arg(corner)
                                         .arg(dir > 0 ? QStringLiteral("in") : QStringLiteral("out")).arg(z)
                                         .arg(after.x() - before.x(), 0, 'f', 1).arg(after.y() - before.y(), 0, 'f', 1);
                    }
        }
        check(tried == 48 && moved.isEmpty(),
              QStringLiteral("the wheel zooms around the pointer at the edge of the board too (each corner, scrolled to the end, in and out, "
                             "three zooms, a window of 900 x 600 and of 2400 x 1500)"),
              QStringLiteral("%1 of %2 moved: %3").arg(moved.size()).arg(tried).arg(moved.mid(0, 6).join(QLatin1String("; "))));
        win->resize(was);
        settle(200);
        view->setZoom(zoomWas);
        settle(100);
    }

    // the right button held and moved moves the map
    view->setZoom(2.0, view->mapToScene(vp->rect().center()), true);
    settle(100);
    int menus = 0;
    // (the window's own menu is a modal one: only the count is kept here)
    QObject::disconnect(view, &MindMapView::contextMenuRequested, nullptr, nullptr);
    QObject::connect(view, &MindMapView::contextMenuRequested, view, [&menus] { ++menus; });
    QScrollBar *hs = view->horizontalScrollBar(), *vs = view->verticalScrollBar();
    hs->setValue((hs->minimum() + hs->maximum()) / 2);
    vs->setValue((vs->minimum() + vs->maximum()) / 2);
    settle(50);
    const int h0 = hs->value(), v0 = vs->value();
    const QPoint press(400, 300);
    sendMouse(vp, QEvent::MouseButtonPress, press, Qt::RightButton, Qt::RightButton);
    // a platform that opens the menu at the press (Linux) sends this now: it must not open it
    QContextMenuEvent atPress(QContextMenuEvent::Mouse, press, vp->mapToGlobal(press));
    QApplication::sendEvent(vp, &atPress);
    sendMouse(vp, QEvent::MouseMove, press + QPoint(-40, -30), Qt::NoButton, Qt::RightButton);
    sendMouse(vp, QEvent::MouseMove, press + QPoint(-90, -70), Qt::NoButton, Qt::RightButton);
    sendMouse(vp, QEvent::MouseButtonRelease, press + QPoint(-90, -70), Qt::RightButton, Qt::NoButton);
    settle(100);
    check(hs->value() > h0 && vs->value() > v0, QStringLiteral("the right button held and moved moves the map (%1,%2 -> %3,%4)")
                                                       .arg(h0).arg(v0).arg(hs->value()).arg(vs->value()));
    check(qAbs((hs->value() - h0) - 90) <= 2 && qAbs((vs->value() - v0) - 70) <= 2,
          QStringLiteral("... by as much as the pointer moved (the map follows the hand)"));
    check(menus == 0, QStringLiteral("... and no menu opens, at the press or at the release"), QString::number(menus));

    // a right click without movement: the menu at the release, once
    menus = 0;
    const bool onPress = QGuiApplication::styleHints()->contextMenuTrigger() == Qt::ContextMenuTrigger::Press;
    const QPoint empty(vp->width() - 30, 30);
    sendMouse(vp, QEvent::MouseButtonPress, empty, Qt::RightButton, Qt::RightButton);
    QContextMenuEvent early(QContextMenuEvent::Mouse, empty, vp->mapToGlobal(empty));
    if (onPress)
        QApplication::sendEvent(vp, &early);
    const int atPressCount = menus;
    sendMouse(vp, QEvent::MouseButtonRelease, empty, Qt::RightButton, Qt::NoButton);
    QContextMenuEvent late(QContextMenuEvent::Mouse, empty, vp->mapToGlobal(empty));
    if (!onPress)
        QApplication::sendEvent(vp, &late);
    settle(50);
    check(atPressCount == 0 && menus == 1,
          QStringLiteral("a right click without movement opens the menu once, at the release (the platform sends it at the %1)")
              .arg(onPress ? QStringLiteral("press") : QStringLiteral("release")),
          QStringLiteral("at the press %1, in all %2").arg(atPressCount).arg(menus));
    // a tiny shake under the drag distance is still a click
    menus = 0;
    sendMouse(vp, QEvent::MouseButtonPress, empty, Qt::RightButton, Qt::RightButton);
    sendMouse(vp, QEvent::MouseMove, empty + QPoint(1, 1), Qt::NoButton, Qt::RightButton);
    sendMouse(vp, QEvent::MouseButtonRelease, empty + QPoint(1, 1), Qt::RightButton, Qt::NoButton);
    if (!onPress) {
        QContextMenuEvent l2(QContextMenuEvent::Mouse, empty, vp->mapToGlobal(empty));
        QApplication::sendEvent(vp, &l2);
    }
    settle(50);
    check(menus == 1, QStringLiteral("a shake of one pixel is still a click"), QString::number(menus));
    // the keyboard's menu key is not touched
    menus = 0;
    QContextMenuEvent key(QContextMenuEvent::Keyboard, empty, vp->mapToGlobal(empty));
    QApplication::sendEvent(vp, &key);
    check(menus == 1, QStringLiteral("the menu key still opens the menu"));
    // the other ways to move the map stay: the middle button
    const int h1 = hs->value();
    sendMouse(vp, QEvent::MouseButtonPress, press, Qt::MiddleButton, Qt::MiddleButton);
    sendMouse(vp, QEvent::MouseMove, press + QPoint(30, 0), Qt::NoButton, Qt::MiddleButton);
    sendMouse(vp, QEvent::MouseButtonRelease, press + QPoint(30, 0), Qt::MiddleButton, Qt::NoButton);
    check(hs->value() != h1, QStringLiteral("the middle button still moves the map"));
    // the left drag on an empty place still draws the selection box and selects
    scene->selectIds({});
    view->setZoom(1.0, QPointF(0, 0), false);
    settle(100);
    const QPoint a0 = view->mapFromScene(QPointF(20, 30)), a1 = view->mapFromScene(QPointF(260, 120));
    sendMouse(vp, QEvent::MouseButtonPress, a0, Qt::LeftButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, (a0 + a1) / 2, Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, a1, Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseButtonRelease, a1, Qt::LeftButton, Qt::NoButton);
    settle(100);
    check(scene->selectedIds().contains(1), QStringLiteral("the left drag on an empty place still draws the selection box"),
          QString::number(scene->selectedIds().size()));
    shot(win, QStringLiteral("v0100e-mindmap"));

    // ---- S-I06: undoing the making of a note that is being edited
    std::printf("== S-I06: undo of a note that is being edited\n");
    scene->selectIds({});
    doc->undoStack()->clear();
    const int id = ctl->newNoteAt(QPointF(120, 400));
    settle(200);
    check(id > 0 && scene->editingNote() != nullptr, QStringLiteral("a new note is made and being edited"));
    if (NoteItem *ni = scene->editingNote())
        ni->textItem()->textCursor().insertText(QStringLiteral("typed words"));
    settle(100);
    bool alive = true;
    doc->undoStack()->undo();
    settle(300);
    check(alive && doc->board.note(id) == nullptr, QStringLiteral("Undo takes the note away while it was edited: no crash"));
    check(scene->editingNote() == nullptr, QStringLiteral("... and nothing is edited any more"));
    doc->undoStack()->redo();
    settle(200);
    check(doc->board.note(id) != nullptr && scene->editingNote() == nullptr, QStringLiteral("... Redo brings it back"));
    // the same with the editing started on an older note that an undo removes
    doc->change(QStringLiteral("add"), [doc] {
        Note n;
        n.id = 90;
        n.text = QStringLiteral("late note");
        n.pos = QPointF(500, 400);
        n.width = 120;
        doc->board.notes << n;
    });
    settle(100);
    scene->startEditing(90, true);
    settle(100);
    check(scene->editingNote() != nullptr, QStringLiteral("a second note is being edited"));
    doc->undoStack()->undo();
    settle(300);
    check(doc->board.note(90) == nullptr && scene->editingNote() == nullptr, QStringLiteral("Undo of its making: no crash, nothing edited"));
    // the crash itself came from a selected note that an undo deletes (its deletion told the controller about the selection
    // while the item was half gone); the fault hits freed memory, so the step is repeated
    int rounds = 0;
    for (int i = 0; i < 40; ++i) {
        const int nid = 200 + i;
        doc->change(QStringLiteral("add"), [doc, nid, i] {
            Note n;
            n.id = nid;
            n.text = QStringLiteral("selected note %1").arg(i);
            n.pos = QPointF(40 + (i % 8) * 90, 700 + (i / 8) * 50);
            n.width = 80;
            doc->board.notes << n;
        });
        scene->selectIds({nid});
        if (i % 2)
            scene->startEditing(nid, false);
        settle(15);
        doc->undoStack()->undo();
        settle(15);
        if (doc->board.note(nid) == nullptr && scene->editingNote() == nullptr)
            ++rounds;
        doc->undoStack()->setIndex(doc->undoStack()->index());
    }
    check(rounds == 40, QStringLiteral("40 times: a selected (every second one edited) note is made and undone: no crash"), QString::number(rounds));
    // and a rebuild while editing
    scene->startEditing(1, false);
    settle(50);
    scene->rebuild();
    settle(100);
    check(scene->editingNote() == nullptr, QStringLiteral("a rebuild of the board while a note is edited ends the editing"));
    win->close();
    delete win;
    settle(100);
}

// ---------------------------------------------------------------- item 137
static QString pythonOut(const QString &script, const QStringList &args, bool *ok = nullptr)
{
    QProcess pr;
    pr.start(QStringLiteral("python3"), QStringList{QStringLiteral("-I"), QStringLiteral("-c"), script} + args);
    const bool done = pr.waitForFinished(30000);
    if (ok)
        *ok = done && pr.exitCode() == 0;
    return QString::fromUtf8(pr.readAllStandardOutput()) + QString::fromUtf8(pr.readAllStandardError());
}

static void versions()
{
    std::printf("== item 137: the version 0.100.0 sorts after 0.99.x and before 1.0.0\n");
    // (0.100.1: any 0.100.x; 0.101.0 rc1: any 0.x with a middle number of 100 or more, the order the update check uses)
    const QStringList vp = QStringLiteral(QB_APP_VERSION).split(QLatin1Char('.'));
    check(vp.size() == 3 && vp.at(0) == QLatin1String("0") && vp.at(1).toInt() >= 100,
          QStringLiteral("the program's version is 0.100.x or later before 1.0.0"), QStringLiteral(QB_APP_VERSION));
    const QStringList order = {QStringLiteral("0.9.3"), QStringLiteral("0.99.0"), QStringLiteral("0.99.9"), QStringLiteral("0.100.0"),
                               QStringLiteral("0.100.1"), QStringLiteral("0.101.0"), QStringLiteral("1.0.0")};
    bool inOrder = true, projectOrder = true;
    for (int i = 0; i + 1 < order.size(); ++i) {
        inOrder = inOrder && addons::compareVersions(order.at(i), order.at(i + 1)) < 0 && addons::compareVersions(order.at(i + 1), order.at(i)) > 0;
        projectOrder = projectOrder && Project::compareVersionText(order.at(i), order.at(i + 1)) < 0 &&
                       Project::compareVersionText(order.at(i + 1), order.at(i)) > 0;
    }
    check(inOrder, QStringLiteral("the program's add-on and update comparison (addons::compareVersions) sorts them as numbers"));
    check(projectOrder, QStringLiteral("the project file's \"needs\" comparison (Project::compareVersionText) sorts them as numbers"));
    check(addons::compareVersions(QStringLiteral("0.100.0"), QStringLiteral("0.99.9")) > 0 &&
              addons::compareVersions(QStringLiteral("0.100.0"), QStringLiteral("0.100")) == 0,
          QStringLiteral("0.100.0 is newer than 0.99.9 and equals 0.100"));

    const QString root = QStringLiteral(QB_TEST_SOURCE_DIR);
    // every tool that compares versions, loaded from its file
    const QString script = QStringLiteral(
        "import ast, sys, re\n"
        "root = sys.argv[1]\n"
        "def func(rel, name):\n"
        "    src = open(root + '/' + rel, encoding='utf-8').read()\n"
        "    tree = ast.parse(src)\n"
        "    for node in tree.body:\n"
        "        if isinstance(node, ast.FunctionDef) and node.name == name:\n"
        "            ns = {'re': re}\n"
        "            exec(compile(ast.Module([node], []), rel, 'exec'), ns)\n"
        "            return ns[name]\n"
        "    raise KeyError(name)\n"
        "order = ['0.9.3', '0.99.0', '0.99.9', '0.100.0', '0.100.1', '0.101.0', '1.0.0']\n"
        "res = {}\n"
        "for name, rel, fn in [('update-feed', 'tools/update-feed.py', 'version_key'), ('make-package', 'tools/make-package.py', 'version_key'),\n"
        "                      ('addon-entry', 'tools/addon-entry.py', 'version_tuple'),\n"
        "                      ('addon-make-package', 'addons/translation-proofreading/source/packaging/make-package.py', 'version_key')]:\n"
        "    try:\n"
        "        res[name] = sorted(reversed(order), key=func(rel, fn)) == order\n"
        "    except BaseException as e:\n"
        "        res[name] = 'error: %r' % (e,)\n"
        "try:\n"
        "    key = func('tools/update-feed.py', 'version_key')\n"
        "    tags = ['v0.99.0-beta', 'v0.100.0-beta', 'v0.100.1-windows-experimental', 'v1.0.0']\n"
        "    res['windows-feed-tags'] = sorted(reversed(tags), key=lambda tag: key(tag[1:])) == tags\n"
        "except BaseException as e:\n"
        "    res['windows-feed-tags'] = 'error: %r' % (e,)\n"
        "try:\n"
        "    vt, vc = func('tools/security-watch.py', 'vtuple'), None\n"
        "    src = open(root + '/tools/security-watch.py', encoding='utf-8').read()\n"
        "    ns = {'re': re}\n"
        "    exec(compile(ast.Module([n for n in ast.parse(src).body if isinstance(n, ast.FunctionDef) and n.name in ('vtuple', 'vcmp')], []), 'sw', 'exec'), ns)\n"
        "    f = lambda a, b: ns['vcmp'](ns['vtuple'](a), ns['vtuple'](b))\n"
        "    res['security-watch'] = f('0.100.0', '0.99.9') > 0 and f('0.99.9', '0.100.0') < 0 and f('1.0.0', '0.100.0') > 0 and f('0.100.0', '0.100') == 0\n"
        "except BaseException as e:\n"
        "    res['security-watch'] = 'error: %r' % (e,)\n"
        "for k in sorted(res):\n"
        "    print('%s=%s' % (k, res[k]))\n");
    bool ran = false;
    const QString out = pythonOut(script, {root}, &ran);
    check(ran, QStringLiteral("(the tools' version functions were loaded)"), out);
    for (const QString &tool : {QStringLiteral("update-feed"), QStringLiteral("make-package"), QStringLiteral("addon-entry"),
                                QStringLiteral("addon-make-package"), QStringLiteral("windows-feed-tags"), QStringLiteral("security-watch")})
        check(out.contains(tool + QStringLiteral("=True")), QStringLiteral("tools: %1 sorts 0.100.0 after 0.99.x and before 1.0.0").arg(tool),
              out);
    // sort -V (the workflows and e2e scripts)
    QProcess sv;
    // (Windows 0.100.0) the workflows' scripts run in Git Bash, whose sort is GNU's; "sort" alone is Windows' own sort.exe
    QString gnuSort = QStandardPaths::findExecutable(QStringLiteral("sort"), {qEnvironmentVariable("ProgramFiles") + QStringLiteral("/Git/usr/bin")});
    if (gnuSort.isEmpty())
        gnuSort = QStringLiteral("sort");
    sv.start(gnuSort, {QStringLiteral("-V")});
    sv.write("0.100.0\n1.0.0\n0.99.9\n0.9.3\n0.99.0\n");
    sv.closeWriteChannel();
    sv.waitForFinished(5000);
    check(QString::fromUtf8(sv.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts) ==
              QStringList({QStringLiteral("0.9.3"), QStringLiteral("0.99.0"), QStringLiteral("0.99.9"), QStringLiteral("0.100.0"), QStringLiteral("1.0.0")}),
          QStringLiteral("sort -V (the workflows, the end-to-end scripts) sorts them as numbers"));
    // (Windows 0.109.1: Android's versionCode is the Android line's own, android/main; the Windows line has no Android build)
}

// ---------------------------------------------------------------- item 130
class CaptureServer : public QObject
{
public:
    QTcpServer server;
    QList<QByteArray> requests;
    QHash<QTcpSocket *, QByteArray> incoming;
    CaptureServer()
    {
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = server.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] {
                    incoming[s] += s->readAll();
                    if (!incoming[s].contains("\r\n\r\n"))
                        return;
                    requests << incoming.take(s);
                    s->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
};

static void lowFindings(MainWindow &w, Project *p)
{
    std::printf("== item 130, AU-05: a crash report and note name no title of an encrypted project\n");
    {
        const QStringList plain = sysinfo::projectLines(p, false);
        const QStringList locked = sysinfo::projectLines(p, true);
        const QString title = p->title();
        check(plain.join(QLatin1Char('\n')).contains(title), QStringLiteral("the report of a plain project names its title (as the manual says)"));
        const QString l = locked.join(QLatin1Char('\n'));
        check(!l.contains(title) && !l.contains(p->displayFolder()) && !l.contains(QLatin1String("File:")) && !l.contains(QLatin1String("Folder:")),
              QStringLiteral("the report of an encrypted project names neither its title nor its file or folder"), l);
        check(l.contains(QLatin1String("encrypted project")) && l.contains(QLatin1String("items")), QStringLiteral("... but says that it is encrypted and its size"));
        const QString all = sysinfo::text(p);
        check(all.contains(QLatin1String("Project")), QStringLiteral("the whole report still has its part for the project"));
    }

    std::printf("== item 130, AU-06: the handwriting lines have a limit\n");
    {
        using handwriting::LearningStore;
        LearningStore::removeAll();
        const QString folder = LearningStore::folder();
        QDir().mkpath(folder);
        check(LearningStore::kMaxLines >= 1000 && LearningStore::kMaxLines <= 10000, QStringLiteral("the limit is a few thousand lines (%1)").arg(LearningStore::kMaxLines));
        const qint64 base = 1700000000000LL;
        for (int i = 0; i < 40; ++i) {
            QImage img(8, 8, QImage::Format_RGB32);
            img.fill(Qt::white);
            img.save(QStringLiteral("%1/%2-%3.png").arg(folder).arg(base + i).arg(i), "PNG");
            QFile t(QStringLiteral("%1/%2-%3.txt").arg(folder).arg(base + i).arg(i));
            if (t.open(QIODevice::WriteOnly))
                t.write("line");
        }
        check(LearningStore::count() == 40, QStringLiteral("(40 old lines made)"));
        const int dropped = LearningStore::trim(25);
        check(dropped == 15 && LearningStore::count() == 25, QStringLiteral("trim drops the oldest lines (%1 dropped, %2 left)").arg(dropped).arg(LearningStore::count()));
        const QStringList left = QDir(folder).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
        check(left.first().startsWith(QString::number(base + 15)) && left.last().startsWith(QString::number(base + 39)),
              QStringLiteral("... and keeps the newest"), left.first());
        check(QDir(folder).entryList({QStringLiteral("*.txt")}, QDir::Files).size() == 25, QStringLiteral("... the text files go with their pictures"));
        QImage fresh(8, 8, QImage::Format_RGB32);
        fresh.fill(Qt::black);
        check(LearningStore::add(fresh, QStringLiteral("a corrected line")) && LearningStore::count() == 26, QStringLiteral("a new line is added below the limit"));
        // at the limit a new line pushes the oldest out
        LearningStore::removeAll();
        for (int i = 0; i < LearningStore::kMaxLines; ++i) {
            QFile f(QStringLiteral("%1/%2-%3.png").arg(folder).arg(base + i).arg(i));
            if (f.open(QIODevice::WriteOnly))
                f.write("x");
        }
        check(LearningStore::count() == LearningStore::kMaxLines, QStringLiteral("(a full store made)"));
        check(LearningStore::add(fresh, QStringLiteral("one more")) && LearningStore::count() == LearningStore::kMaxLines &&
                  !QFile::exists(QStringLiteral("%1/%2-0.png").arg(folder).arg(base)),
              QStringLiteral("a full store keeps its size: the oldest line is dropped for the new one"), QString::number(LearningStore::count()));
        LearningStore::removeAll();
    }

    std::printf("== item 130, AU-07: the update request names no language\n");
    {
        CaptureServer srv;
        const bool listening = srv.server.listen(QHostAddress::LocalHost, 0);
        qputenv("QB_TEST_UPDATE_URL", QStringLiteral("http://127.0.0.1:%1/updates-1.json").arg(srv.server.serverPort()).toUtf8());
        qputenv("QB_TEST_UPDATE_RETRY_MS", "200");
        qputenv("QB_TEST_NO_RESTART", "1");
        UpdateChecker *upd = w.updateChecker();
        bool done = false;
        QObject::connect(upd, &UpdateChecker::finished, upd, [&done] { done = true; }, Qt::SingleShotConnection);
        // the look that finds nothing says so in a message box: it is answered by a timer
        QTimer answer;
        QObject::connect(&answer, &QTimer::timeout, &answer, [] {
            if (QWidget *m = QApplication::activeModalWidget())
                m->close();
        });
        answer.start(100);
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        if (upd)
            upd->checkNow();
        waitFor([&] { return !srv.requests.isEmpty(); }, 10000);
        waitFor([&] { return done; }, 20000);
        QLocale::setDefault(QLocale::c());
        check(listening && upd && !srv.requests.isEmpty(), QStringLiteral("(the update request reached the test server)"));
        const QString head = QString::fromLatin1(srv.requests.value(0)).toLower();
        QString langLine;
        for (const QString &line : head.split(QLatin1String("\r\n")))
            if (line.startsWith(QLatin1String("accept-language")))
                langLine = line;
        check(langLine.isEmpty() || langLine == QLatin1String("accept-language: *"),
              QStringLiteral("the request names no language (no Accept-Language line, or \"*\", which Qt always sends instead)"), head);
        check(head.contains(QLatin1String("user-agent: quillbinder")) && !head.contains(QLatin1String("cookie")),
              QStringLiteral("... only the program's name as sender, no cookie"), head);
        qunsetenv("QB_TEST_UPDATE_URL");
        closeDialogs();
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top != &w && qobject_cast<QDialog *>(top))
                top->close();
    }

    std::printf("== item 130, AU-09: the passphrase check without a dictionary of one language\n");
    {
        using namespace qb::crypto;
        auto bits = [](const QString &x) { return passphrase::check(x); };
        // the same shape in three languages, random words: the same verdict (they were refused only in English before)
        const QString en = QStringLiteral("harbor window copper"), de = QStringLiteral("Hafen Fenster Kupfer"), ru = QStringLiteral("гавань окно медь");
        const double be = bits(en).bits, bd = bits(de).bits, br = bits(ru).bits;
        check(qAbs(be - bd) < 8 && qAbs(be - br) < 8, QStringLiteral("three words weigh alike in English, German and Russian (%1, %2, %3 bits)").arg(be, 0, 'f', 1).arg(bd, 0, 'f', 1).arg(br, 0, 'f', 1));
        check(!bits(en).ok && !bits(de).ok && !bits(ru).ok, QStringLiteral("... and three short words are refused in all three"));
        const QString en4 = QStringLiteral("harbor window copper lantern marble"), de4 = QStringLiteral("Hafen Fenster Kupfer Laterne Marmor"),
                      fr4 = QStringLiteral("port fenêtre cuivre lanterne marbre");
        check(bits(en4).ok && bits(de4).ok && bits(fr4).ok, QStringLiteral("five words are taken in English, German and French"),
              QStringLiteral("%1 %2 %3").arg(bits(en4).bits).arg(bits(de4).bits).arg(bits(fr4).bits));
        check(!bits(QStringLiteral("password1234")).ok && !bits(QStringLiteral("aaaaaaaaaaaaaaaa")).ok && !bits(QStringLiteral("qwertyuiop123")).ok &&
                  !bits(QStringLiteral("abcdefghijklmnop")).ok && !bits(QStringLiteral("1234567890123456")).ok,
              QStringLiteral("repeats, runs, keyboard rows and common passwords are still refused"));
        check(bits(QStringLiteral("x7#Kq9!vB2mZ@p4L")).ok && bits(QStringLiteral("kqjzvbnxwplmrtyd")).ok,
              QStringLiteral("random characters keep their value (also random letters without spaces)"));
        const QString six = passphrase::generate();
        check(passphrase::check(six).ok && passphrase::check(six).bits >= 70, QStringLiteral("the six words the program suggests pass (%1 bits)").arg(passphrase::check(six).bits, 0, 'f', 1));
        // 0.100.1: a draw the estimate rated at 64.8 bits failed the check above now and then; the suggestion is drawn again
        double weakest = 1e9;
        for (int i = 0; i < 200; ++i)
            weakest = qMin(weakest, passphrase::check(passphrase::generate()).bits);
        check(weakest >= 70, QStringLiteral("200 suggestions in a row all show at least 70 bits (the weakest %1)").arg(weakest, 0, 'f', 1));
        check(passphrase::check(QStringLiteral("short one")).reason.contains(QLatin1String("too short")), QStringLiteral("a short one is told so"));
    }

    std::printf("== item 130, AU-10: \"Encrypted backups\" follows \"Encrypted project\" at once\n");
    {
        EncryptionPage page;
        auto *backups = page.findChild<QCheckBox *>(QStringLiteral("encBackups"));
        auto *project = page.findChild<QCheckBox *>(QStringLiteral("encProject"));
        check(backups && project, QStringLiteral("(the two switches are there)"));
        if (backups && project) {
            // no project / no keys in this run: the boxes are disabled; the follow rule still acts when the project box is
            // ticked (it is enabled in a run with keys; here it is toggled by the code)
            backups->setEnabled(true);
            backups->setChecked(false);
            project->setChecked(true);
            check(backups->isChecked() && !backups->isEnabled(), QStringLiteral("ticking \"Encrypted project\" shows \"Encrypted backups\" as on and fixed, before OK"));
            check(!backups->toolTip().isEmpty(), QStringLiteral("... with a tooltip that says why"));
            project->setChecked(false);
            check(!backups->isChecked(), QStringLiteral("unticking it brings the backups' own state back (off)"));
            backups->setEnabled(true);
            backups->setChecked(true);
            project->setChecked(true);
            project->setChecked(false);
            check(backups->isChecked(), QStringLiteral("... and when it was on before, it stays on"));
        }
    }
}

int main(int argc, char **argv)
{
    // (Windows 0.100.0) MSVC's C library takes _IOLBF as full buffering with a size of 2 or more: a size of 0 ended the program at
    // its first line (invalid parameter, 0xC0000409); unbuffered lines come out as they are written
    setvbuf(stdout, nullptr, _IONBF, 0);
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100eTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100eTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();

    versions();

    QTemporaryDir work;
    templates::Info novel;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            novel = t;
    QString err;
    auto proj = templates::createProject(novel, work.path(), QStringLiteral("Small Things"), &err);
    check(proj != nullptr, QStringLiteral("(project made)"), err);
    if (!proj)
        return 1;
    Project *p = proj.get();
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1280, 800);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(400);

    fullMessages(w);
    mindMap(p);
    lowFindings(w, p);

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
