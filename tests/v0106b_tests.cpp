// The fixes of 0.106.2 (rc8) (xvfb-run -a ./qb_v0106b_tests /tmp/shots; exit code = number of failed checks):
//   - 259: the quick search's list: Down and Up go from hit to hit and skip the headings (keys pressed in the list, as a writer does)
//   - 261: Place This Toolbar: while a pane's side is pointed at in the menu, the line shows around that pane (FocusLine::showPlace)
//   - 262: Options > Live Sync: the Co-Op color button shows the device's standard color once the device has its id, before that
//     "Set when Live Sync starts" (it was always grey)
//   - 263: Co-Op: the writer's name plate is see-through and goes 2 s after the writer's last move
//   - 264: the free colors the host gives (coop::freeColor; the host's part is in ls4)
//   - 265: the window opens as it was left at closing, also with the profile Shelin's (its stored layout does not win)
//   - 266: a toolbar at the binder's side gives the binder no horizontal scroll bar
//   - 267: numbers and dates follow the system's format whatever the program's language (in a child process with another LC_ALL)
//   - 268: at 1280 px (and 1024) no toolbar is folded behind "»": a row that does not fit goes on in a third row
//   - 270: the follow of a join has no time limit (ServiceControl::joinStep)
//   - 0.113.0: a text that is read again because another device wrote in it: the cursor, the selection, and the view stay (also "keys typed
//     while the lock is asked for" go where the cursor was)
//   - 280: a sync server chosen while sync over the internet is on is checked at once; no answer: try again later, or a server of one's own
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/collab/CoOp.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Frames.h"
#include "core/collab/net/MemLink.h"
#include "core/crypto/KeyStore.h"
#include "tools/QbWan.h"
#include "ui/AppSettings.h"
#include "ui/BarDock.h"
#include "ui/BarPlaces.h"
#include "ui/BinderPanel.h"
#include "ui/CoOpWindow.h"
#include "ui/FocusLine.h"
#include "ui/GripBar.h"
#include "ui/Language.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncPage.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/Profiles.h"
#include "ui/QuickSearchKeys.h"
#include "ui/SideBar.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCompleter>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QListWidget>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QtCore/private/qlocale_p.h>   // (QSystemLocale: a private class of Qt Core, as m6 uses it)
#include <QSplitter>
#include <QSvgRenderer>
#include <QStandardItemModel>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <QTreeView>
#include <cstdio>
#include <functional>

#include "qbtest_child.h"

using namespace qb;
using namespace qb::livesync;
namespace coop = collab::coop;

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

static std::unique_ptr<Project> makeProject(const QString &dir, const QStringList &titles, const QString &title = QStringLiteral("Rc8 Suite"))
{
    QString err;
    auto p = Project::create(dir, title, &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return p;
    }
    for (const QString &t : titles) {
        BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, t);
        p->docs()->text(a->id)->setPlainText(t + QStringLiteral(": the wind came over the water and the lamp went out."));
    }
    p->save(&err);
    return p;
}

// ------------------------------------------------------------------ 259
static void quickSearchKeys(MainWindow &w)
{
    std::printf("== 259: Down and Up in the quick search's list skip the headings\n");
    {
        QStandardItemModel m;
        for (const char *t : {"Titles", "A", "B", "Synopses", "C"}) {
            auto *it = new QStandardItem(QLatin1String(t));
            if (QByteArray(t).size() > 1)
                it->setFlags(Qt::NoItemFlags);
            m.appendRow(it);
        }
        check(quicksearch::nextChoice(&m, -1, 1) == 1 && quicksearch::nextChoice(&m, 2, 1) == 4 && quicksearch::nextChoice(&m, 4, 1) == -1
                  && quicksearch::nextChoice(&m, 4, -1) == 2 && quicksearch::nextChoice(&m, 1, -1) == -1,
              QStringLiteral("(the rule: the next row that can be chosen, past the headings)"));
    }
    auto *quick = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    QCompleter *comp = quick ? quick->completer() : nullptr;
    check(quick && comp, QStringLiteral("(the quick search field and its list)"));
    if (!quick || !comp)
        return;
    quick->setFocus();
    QTest::keyClicks(quick, QStringLiteral("the"));
    QAbstractItemView *pop = comp->popup();
    check(waitFor([&] { return pop->isVisible() && pop->model()->rowCount() > 2; }, 3000),
          QStringLiteral("typing \"the\" opens the list of hits"), QString::number(pop->model()->rowCount()));
    if (!pop->isVisible())
        return;
    const QAbstractItemModel *m = pop->model();
    check(!(m->index(0, 0).flags() & Qt::ItemIsSelectable) && m->index(0, 0).data().toString() == QLatin1String("Titles"),
          QStringLiteral("(its first row is the heading \"Titles\", which cannot be chosen)"));
    shot(&w, QStringLiteral("259-list"));
    QTest::keyClick(pop, Qt::Key_Down);
    settle(80);
    const QModelIndex first = pop->currentIndex();
    check(first.isValid() && first.row() == 1 && (first.flags() & Qt::ItemIsSelectable),
          QStringLiteral("the first Down chooses the first hit (not the heading)"), QString::number(first.row()));
    // (0.109.2: the field keeps what was typed the whole time; before, it showed the chosen hit's title)
    check(quick->text() == QLatin1String("the"), QStringLiteral("... and the field keeps what was typed (not the hit's title)"),
          quick->text());
    int lastRow = first.row();
    bool allHits = true, moved = false;
    for (int i = 0; i < m->rowCount() + 2; ++i) {
        QTest::keyClick(pop, Qt::Key_Down);
        settle(30);
        const QModelIndex now = pop->currentIndex();
        allHits = allHits && now.isValid() && (now.flags() & Qt::ItemIsSelectable);
        moved = moved || now.row() > lastRow;
        lastRow = now.row();
    }
    check(allHits && moved && lastRow == quicksearch::nextChoice(m, m->rowCount(), -1),
          QStringLiteral("Down goes on from hit to hit past the next heading, and stays on the last hit"), QString::number(lastRow));
    shot(&w, QStringLiteral("259-down"));
    for (int i = 0; i < m->rowCount() + 2; ++i) {
        QTest::keyClick(pop, Qt::Key_Up);
        settle(30);
    }
    check(!pop->currentIndex().isValid() || !pop->selectionModel()->hasSelection(),
          QStringLiteral("Up past the first hit chooses none (the field is the writer's again)"));
    QTest::keyClick(pop, Qt::Key_Down);
    settle(50);
    const QString want = pop->currentIndex().data().toString();
    QTest::keyClick(pop, Qt::Key_Return);
    settle(400);
    BinderPanel *binder = w.findChild<BinderPanel *>();
    const QList<BinderItem *> sel = binder ? binder->selectedItems() : QList<BinderItem *>();
    check(sel.size() == 1 && sel.first()->title == want, QStringLiteral("Enter opens the hit chosen by the keys"), sel.isEmpty() ? QString() : sel.first()->title);
}

// ------------------------------------------------------------------ 261
static void placeMenuLine(MainWindow &w)
{
    std::printf("== 261: Place This Toolbar shows the line around the pane pointed at\n");
    auto *gb = w.findChild<GripBar *>(QStringLiteral("statusesBar"));
    FocusLine *line = w.focusLine();
    check(gb && line, QStringLiteral("(a toolbar and the window's line)"));
    if (!gb || !line)
        return;
    QMenu menu;
    w.fillBarsMenuFor(&menu, gb);
    QMenu *place = menu.findChild<QMenu *>(QStringLiteral("barPlaceMenu"));
    QAction *editorRight = place ? place->findChild<QAction *>(QStringLiteral("barPlaceEditorRight")) : nullptr;
    QAction *binderLeft = place ? place->findChild<QAction *>(QStringLiteral("barPlaceBinderLeft")) : nullptr;
    QAction *top = place ? place->findChild<QAction *>(QStringLiteral("barPlaceTop")) : nullptr;
    check(place && editorRight && binderLeft && top, QStringLiteral("(the menu Place This Toolbar with its entries)"));
    if (!place || !editorRight || !binderLeft || !top)
        return;
    BinderPanel *binder = w.findChild<BinderPanel *>();
    auto paneOf = [](QWidget *at) {
        auto *f = qobject_cast<PaneFrame *>(at);
        return f ? f->paneIndex() : -1;
    };
    menu.popup(w.mapToGlobal(QPoint(300, 200)));
    settle(100);
    place->popup(w.mapToGlobal(QPoint(520, 220)));
    settle(100);
    check(line->placeWidget() == nullptr, QStringLiteral("no line while nothing is pointed at"));
    place->setActiveAction(editorRight);
    settle(80);
    QWidget *at = line->placeWidget();
    check(paneOf(at) == 1 && !line->lineRect().isEmpty(), QStringLiteral("\"At the Editor's Right Side\" pointed at: the line is around the editor's pane"),
          QStringLiteral("pane %1, enabled %2").arg(paneOf(at)).arg(editorRight->isEnabled()));
    shot(&w, QStringLiteral("261-editor"));
    place->setActiveAction(binderLeft);
    settle(80);
    at = line->placeWidget();
    check(paneOf(at) == 0 && binder && at->isAncestorOf(binder), QStringLiteral("\"At the Binder's Left Side\": around the binder"));
    place->setActiveAction(top);
    settle(80);
    check(line->placeWidget() == nullptr, QStringLiteral("\"At the Top\" (an edge of the window): no line"));
    place->setActiveAction(editorRight);
    settle(50);
    place->hide();
    menu.hide();
    settle(80);
    check(line->placeWidget() == nullptr && line->lineRect().isEmpty(), QStringLiteral("the menu closed: the line goes"));
}

// ------------------------------------------------------------------ 262
static void coopColorButton()
{
    std::printf("== 262: the Co-Op color button before and after the device has its id\n");
    QSettings().remove(QStringLiteral("livesync/coopColor"));
    QFile::remove(collab::net::DeviceIdentity::standardDir() + QStringLiteral("/device.json"));
    livesync::LiveSyncPage page;
    page.resize(700, 900);
    page.show();
    settle(100);
    auto *color = page.findChild<QPushButton *>(QStringLiteral("liveSyncCoopColor"));
    check(color != nullptr, QStringLiteral("(the button)"));
    if (!color)
        return;
    check(color->text() == QLatin1String("Set when Live Sync starts") && color->property("qbSwatch").toString().isEmpty()
              && color->icon().isNull(),
          QStringLiteral("before Live Sync has made the device's id: \"Set when Live Sync starts\", no grey swatch"), color->text());
    shot(&page, QStringLiteral("262-before"));
    if (!collab::net::DeviceIdentity::available()) {
        check(true, QStringLiteral("(this build has no Live Sync: the rest is skipped)"));
        return;
    }
    QString err;
    auto id = collab::net::DeviceIdentity::createEphemeral(QStringLiteral("Desk"), &err);
    check(id != nullptr, QStringLiteral("(a device identity is made)"), err);
    if (!id)
        return;
    QDir().mkpath(collab::net::DeviceIdentity::standardDir());
    QFile f(collab::net::DeviceIdentity::standardDir() + QStringLiteral("/device.json"));
    if (f.open(QIODevice::WriteOnly)) {
        QJsonObject o;
        o[QStringLiteral("v")] = 1;
        o[QStringLiteral("name")] = QStringLiteral("Desk");
        o[QStringLiteral("instance")] = QStringLiteral("0123456789abcdef");
        o[QStringLiteral("cert")] = QString::fromLatin1(id->certificateDer().toBase64());
        f.write(QJsonDocument(o).toJson());
        f.close();
    }
    check(collab::net::DeviceIdentity::knownDeviceId() == id->deviceId(),
          QStringLiteral("the device's id is read from its file without the key store"), collab::net::DeviceIdentity::knownDeviceId());
    page.refresh();
    settle(50);
    const QString want = coop::standardColor(id->deviceId()).name();
    check(color->property("qbSwatch").toString() == want && color->text() == QLatin1String("This device's standard color") && !color->icon().isNull(),
          QStringLiteral("once the device has its id: its standard color (the one the others see)"),
          color->property("qbSwatch").toString() + QStringLiteral(" / ") + want);
    shot(&page, QStringLiteral("262-after"));
    QSettings().setValue(QStringLiteral("livesync/coopColor"), QStringLiteral("#123456"));
    page.refresh();
    settle(50);
    check(color->property("qbSwatch").toString() == QLatin1String("#123456") && color->text() == QLatin1String("#123456"),
          QStringLiteral("a color of its own shows as before"));
    QSettings().remove(QStringLiteral("livesync/coopColor"));
}

// ------------------------------------------------------------------ the first keys of a watcher (found by S-F12 over the internet)
static void heldKeys(const QString &tmp)
{
    std::printf("== the keys typed while the lock is asked for wait for the answer, also a slow one\n");
    auto p = makeProject(tmp + QStringLiteral("/held"), {QStringLiteral("Chapter One")});
    if (!p)
        return;
    const QString id = p->draft()->children.first()->id;
    bool held = false;
    TextEditor::setLockGate(p.get(), [&](const QString &, bool) { return held; });
    TextEditor ed;
    ed.resize(500, 300);
    ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
    ed.show();
    settle(100);
    ed.setFocus();
    QTextCursor c = ed.textCursor();
    c.movePosition(QTextCursor::End);
    ed.setTextCursor(c);
    QTest::keyClicks(&ed, QStringLiteral("Guest"));
    const bool waiting = !ed.toPlainText().contains(QLatin1String("Guest")) && TextEditor::holdsKeys(p.get(), id);
    settle(3000); // (an answer over the internet; 1.5 s dropped the keys before 0.106.2)
    held = true;
    TextEditor::lockResult(p.get(), id, true);
    settle(100);
    check(waiting && ed.toPlainText().endsWith(QLatin1String("Guest")) && !TextEditor::holdsKeys(p.get(), id),
          QStringLiteral("the keys typed while the lock is asked for are typed when it comes after 3 s, the first one too"), ed.toPlainText().right(30));
    // (Android 0.109.0, S-F10 and S-F11 on the tablets: "aLptop") the lock is there before its answer reached the editor: a key
    // typed in that moment goes behind the keys that wait, not ahead of them
    std::printf("== a key typed when the lock is there but its answer has not come yet goes behind the waiting keys\n");
    held = false;
    c = ed.textCursor();
    c.movePosition(QTextCursor::End);
    ed.setTextCursor(c);
    QTest::keyClicks(&ed, QStringLiteral(" L"));
    const bool second = TextEditor::holdsKeys(p.get(), id) && !ed.toPlainText().endsWith(QLatin1String(" L"));
    held = true;
    QTest::keyClicks(&ed, QStringLiteral("a"));
    const QString before = ed.toPlainText().right(12);
    TextEditor::lockResult(p.get(), id, true);
    settle(100);
    check(second && before.endsWith(QLatin1String("Guest La")) && ed.toPlainText().endsWith(QLatin1String("Guest La"))
              && !TextEditor::holdsKeys(p.get(), id),
          QStringLiteral("the key typed in that moment comes after the waiting keys (\"Guest La\", not \"Guesta L\")"),
          before + QStringLiteral(" / ") + ed.toPlainText().right(12));
    TextEditor::setLockGate(p.get(), TextEditor::LockGate());
}

// 0.113.0: another device has written in the document, and its file is read again: the text is emptied and filled. The cursor stood at the
// end then, and whoever took the document over typed there (found by hand with two Windows programs, 2026-12-29)
static void placeKept(MainWindow &w, const QString &tmp)
{
    std::printf("== a text that is read again because another device wrote in it: the cursor stays at its word\n");
    const auto moved = [](const QString &before, const QString &after) { // the place marked with |
        const int from = int(before.indexOf(QLatin1Char('|')));
        QString b = before;
        b.remove(from, 1);
        QString a = after;
        a.remove(QLatin1Char('|'));
        const int to = TextEditor::samePlace(b, a, from);
        return a.left(to) + QLatin1Char('|') + a.mid(to);
    };
    const char *const pairs[][2] = {
        {"The wind |came.", "The wind |came."},
        {"The wind |came over the water.", "The wind |came over the dark water."},
        {"The wind |came over the water.", "Then the cold wind |came over the water."},
        {"Early one day the wind |came over the water.", "The wind |came over the water."},
        {"The wind blew. The lamp |went out in the tower. She slept.", "The cold wind blew hard. The lamp |went out in the tower. She slept well."},
        {"The wind blew. The lamp |went out in the tower. She slept.", "A wind. Then the lamp |went out in the tower. He woke."},
        {"The lamp went out.|", "The lamp in the tower went out.|"},
        {"|The lamp went out.", "|A lamp went out."},
        {"The lamp |went out.", "|"},
        {"|", "|New words."},
    };
    QStringList wrong;
    for (const auto &p : pairs)
        if (moved(QLatin1String(p[0]), QLatin1String(p[1])) != QLatin1String(p[1]))
            wrong << QLatin1String(p[0]) + QStringLiteral(" -> ") + moved(QLatin1String(p[0]), QLatin1String(p[1]));
    check(wrong.isEmpty(), QStringLiteral("(the rule: at the same word, whatever was put in or taken out before it or behind it)"), wrong.join(QLatin1Char('\n')));

    auto p = makeProject(tmp + QStringLiteral("/place"), {QStringLiteral("Chapter One")});
    if (!p)
        return;
    const QString id = p->draft()->children.first()->id;
    QTextDocument *doc = p->docs()->text(id);
    QStringList paragraphs;
    for (int i = 1; i <= 60; ++i)
        paragraphs << QStringLiteral("Paragraph %1 tells of the wind that came over the water, and of the lamp in the tower.").arg(i);
    doc->setPlainText(paragraphs.join(QLatin1Char('\n')));
    QString err;
    p->save(&err);
    const auto otherDevice = [&](const QByteArray &from, const QByteArray &to) { // it writes, and its file is read here
        QFile f(p->docs()->textPath(id));
        QByteArray all;
        if (f.open(QIODevice::ReadOnly))
            all = f.readAll();
        f.close();
        const bool there = all.count(from) == 1;
        all.replace(from, to);
        const bool written = f.open(QIODevice::WriteOnly) && f.write(all) == all.size();
        f.close();
        return there && written && p->docs()->reload(id) && doc->toPlainText().contains(QString::fromUtf8(to));
    };
    // the two halves of a split editor show the same document
    bool held = true;
    TextEditor::setLockGate(p.get(), [&](const QString &, bool) { return held; });
    QWidget both; // (inside a window: a window of its own fills a tablet's screen, and nothing has to be scrolled there)
    both.resize(1000, 300);
    TextEditor one(&both), two(&both);
    for (TextEditor *e : {&one, &two}) {
        e->setGeometry(e == &one ? 0 : 500, 0, 500, 300);
        e->setProjectDocument(p.get(), p->item(id), doc);
    }
    both.show();
    both.activateWindow();
    settle(100);
    one.setFocus();
    const auto put = [&](TextEditor &e, const QString &from, const QString &to) {
        QTextCursor c(doc);
        c.setPosition(int(doc->toPlainText().indexOf(from)));
        c.setPosition(int(doc->toPlainText().indexOf(to)), QTextCursor::KeepAnchor);
        e.setTextCursor(c);
    };
    put(one, QStringLiteral("Paragraph 30 "), QStringLiteral("Paragraph 30 "));
    put(two, QStringLiteral("Paragraph 42 "), QStringLiteral("Paragraph 41 ")); // (selected backward)
    two.verticalScrollBar()->setValue(two.verticalScrollBar()->maximum() / 2);
    const int scrolled = two.verticalScrollBar()->value();
    const auto after = [&](const TextEditor &e) { return doc->toPlainText().mid(e.textCursor().position(), 13); };
    check(otherDevice("Paragraph 5 tells", "Many words that another device has put in before. Paragraph 5 tells") && after(one) == QLatin1String("Paragraph 30 "),
          QStringLiteral("another device put words in before it: the cursor stands before the same word"), after(one));
    const QTextCursor sel = two.textCursor();
    check(after(two) == QLatin1String("Paragraph 41 ") && sel.anchor() > sel.position() && sel.selectedText().startsWith(QLatin1String("Paragraph 41 ")) && sel.selectedText().count(QLatin1String("Paragraph")) == 1,
          QStringLiteral("... and in the other half of a split editor the same words are selected"), sel.selectedText());
    check(scrolled > 0 && two.verticalScrollBar()->value() == scrolled, QStringLiteral("... and the view stays"),
          QStringLiteral("%1 -> %2").arg(scrolled).arg(two.verticalScrollBar()->value()));
    check(otherDevice("Many words that another device has put in before. ", "") && after(one) == QLatin1String("Paragraph 30 "), QStringLiteral("it took words out before it: the same"), after(one));
    // the document is taken over: the keys wait for the lock, the file is read before they are typed (CoOpWindow::lockGranted())
    held = false;
    QTest::keyClicks(&one, QStringLiteral("Here. "));
    const bool waits = TextEditor::holdsKeys(p.get(), id);
    const bool read = otherDevice("Paragraph 60 tells", "At last, paragraph 60 tells");
    const QString asRead = doc->toPlainText();
    held = true;
    TextEditor::lockResult(p.get(), id, true);
    settle(100);
    check(waits && read && doc->toPlainText().contains(QLatin1String("\nHere. Paragraph 30 ")) && doc->toPlainText().count(QLatin1String("Here. ")) == 1,
          QStringLiteral("the keys that waited for the document are typed where the cursor was"), doc->toPlainText().right(120));
    for (int i = 0; i < 20 && doc->isUndoAvailable(); ++i)
        one.undo();
    check(doc->toPlainText() == asRead, QStringLiteral("Undo takes back what was typed here, and nothing of the other device's"), doc->toPlainText().right(120));
    TextEditor::setLockGate(p.get(), TextEditor::LockGate());
    both.hide();
    one.setProjectDocument(nullptr, nullptr, nullptr);
    two.setProjectDocument(nullptr, nullptr, nullptr);
    p->docs()->text(id)->setModified(false);
    const QString folder = p->folderPath();
    p->save(&err);
    p.reset();

    // the program's own window: its editor grows with the text, and the area around it scrolls
    if (!w.openProject(folder)) {
        check(false, QStringLiteral("(the project opens)"));
        return;
    }
    settle(400);
    Project *q = w.project();
    TextEditor *ed = TextEditor::writingEditor(q, id);
    if (!ed)
        for (TextEditor *t : w.findChildren<TextEditor *>())
            if (t->item() && t->item()->id == id && !t->isNotes() && t->isVisible())
                ed = t;
    QScrollArea *area = nullptr;
    for (QWidget *a = ed ? ed->parentWidget() : nullptr; a && !area; a = a->parentWidget())
        area = qobject_cast<QScrollArea *>(a);
    check(ed && area, QStringLiteral("(its editor)"));
    if (!ed || !area)
        return;
    ed->setFocus();
    QTextCursor c(ed->document());
    c.setPosition(int(ed->toPlainText().indexOf(QLatin1String("Paragraph 30 "))));
    ed->setTextCursor(c);
    settle(200);
    area->verticalScrollBar()->setValue(area->verticalScrollBar()->value() + 60);
    settle(100);
    const int at = area->verticalScrollBar()->value();
    QFile f(q->docs()->textPath(id));
    QByteArray all;
    if (f.open(QIODevice::ReadOnly))
        all = f.readAll();
    f.close();
    all.replace("Paragraph 60 ", "Paragraph sixty ").replace("paragraph 60 ", "paragraph sixty ");
    if (f.open(QIODevice::WriteOnly))
        f.write(all);
    f.close();
    const bool again = q->docs()->reload(id);
    settle(300);
    check(again && ed->toPlainText().contains(QLatin1String("sixty")) && at > 0 && area->verticalScrollBar()->value() == at
              && ed->toPlainText().mid(ed->textCursor().position(), 13) == QLatin1String("Paragraph 30 "),
          QStringLiteral("the program's window: the cursor and the view stay where they are"),
          QStringLiteral("%1 -> %2, ").arg(at).arg(area->verticalScrollBar()->value()) + ed->toPlainText().mid(ed->textCursor().position(), 13));
    shot(&w, QStringLiteral("place-kept"));
    w.closeProject();
}

// a refused lock while the editor holds keys: asked again only while the other writer is quiet (S-F12), the keys let go at once
// while it writes (S-F11: with the asking again of 1a14181 they came in later, once the writer stopped)
static void askAgainRule(const QString &tmp)
{
    std::printf("== a refused lock while keys are held: asked again only when the other writer has been quiet for 4 s\n");
    check(coop::askAgain(-1, 0) && coop::askAgain(4000, 0) && coop::askAgain(7000, 7900) && !coop::askAgain(7000, 8000)
              && !coop::askAgain(300, 0) && !coop::askAgain(3900, 100),
          QStringLiteral("asked again when the other was quiet for 4 s or was never seen, for 8 s at most; not while the other writes"));
    auto p = makeProject(tmp + QStringLiteral("/askagain"), {QStringLiteral("Chapter One")});
    if (!p)
        return;
    const QString id = p->draft()->children.first()->id;
    collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 's'), QByteArray(32, 'w'), nullptr);
    auto *client = new collab::ServiceClient(pair.b);
    TextEditor ed;
    ed.resize(500, 300);
    ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
    ed.show();
    settle(100);
    CoOpWindow window(client, p.get());
    const qint64 before = window.sinceMoved(id);
    coop::Writer other;
    other.reset(DocumentStore::rawText(p->docs()->text(id)));
    auto send = [&](bool full = false) {
        coop::Message m;
        coop::read(other.take(id, int(other.shadow().size()), full), &m);
        m.from = QStringLiteral("dev-other");
        m.name = QStringLiteral("Desk");
        m.window = QStringLiteral("w-other");
        window.take(coop::write(m));
    };
    send(true);
    other.change(int(other.shadow().size()), 0, QStringLiteral(" Desk types."));
    send();
    settle(300);
    const qint64 justNow = window.sinceMoved(id);
    check(before == -1 && justNow >= 0 && justNow < 1500 && !coop::askAgain(justNow, 0),
          QStringLiteral("the window sees when the other writer last changed the text: just now, so a refusal lets the keys go"),
          QStringLiteral("%1, %2 ms").arg(before).arg(justNow));
    window.stop();
}

// ------------------------------------------------------------------ 263, 264
static void namePlate(const QString &tmp)
{
    std::printf("== 263: the writer's name plate is see-through and goes 2 s after the writer's last move\n");
    auto p = makeProject(tmp + QStringLiteral("/plate"), {QStringLiteral("Chapter One")});
    if (!p)
        return;
    const QString id = p->draft()->children.first()->id;
    collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 's'), QByteArray(32, 'w'), nullptr);
    auto *client = new collab::ServiceClient(pair.b);
    TextEditor ed;
    ed.resize(500, 300);
    ed.setProjectDocument(p.get(), p->item(id), p->docs()->text(id));
    ed.show();
    settle(100);
    CoOpWindow window(client, p.get());
    QTextDocument *doc = p->docs()->text(id);
    coop::Writer other;
    other.reset(DocumentStore::rawText(doc));
    auto send = [&](bool full = false) {
        coop::Message m;
        coop::read(other.take(id, int(other.shadow().size()), full), &m);
        m.from = QStringLiteral("dev-other");
        m.name = QStringLiteral("Laptop");
        m.window = QStringLiteral("w-other");
        window.take(coop::write(m));
    };
    send(true);
    other.change(int(other.shadow().size()), 0, QStringLiteral(" More."));
    send();
    settle(100);
    check(ed.property("qbCoOpName").toString() == QLatin1String("Laptop") && ed.property("qbCoOpCursor").toInt() >= 0,
          QStringLiteral("while the writer types: its cursor with its name plate"));
    check(TextEditor::kPlateAlpha > 60 && TextEditor::kPlateAlpha < 220, QStringLiteral("the plate is see-through (part of the writer's color)"));
    shot(&ed, QStringLiteral("263-plate"));
    settle(2600);
    check(ed.property("qbCoOpName").toString().isEmpty() && ed.property("qbCoOpCursor").toInt() >= 0,
          QStringLiteral("2 s after the writer's last move the plate is gone, the cursor stays"), ed.property("qbCoOpName").toString());
    shot(&ed, QStringLiteral("263-gone"));
    send(true); // (a full copy of the same text: no move)
    settle(300);
    check(ed.property("qbCoOpName").toString().isEmpty(), QStringLiteral("a copy of the same text brings it not back"));
    other.change(0, 0, QStringLiteral("A "));
    send();
    settle(100);
    check(ed.property("qbCoOpName").toString() == QLatin1String("Laptop"), QStringLiteral("the writer's next words bring it back"));
    window.stop();

    std::printf("== 264: the host gives each device a free color\n");
    const QColor a = coop::standardColor(QStringLiteral("dev-a"));
    check(coop::freeColor(QStringLiteral("dev-a"), QColor(), {}) == a, QStringLiteral("asked for none, nothing taken: the device's standard color"));
    check(coop::freeColor(QStringLiteral("dev-b"), QColor(QStringLiteral("#10a0c0")), {a}) == QColor(QStringLiteral("#10a0c0")),
          QStringLiteral("a color of its own that is free is kept"));
    const QColor b = coop::freeColor(QStringLiteral("dev-b"), a, {a});
    check(b.isValid() && !coop::alike(a, b), QStringLiteral("a color another device has: another one"), b.name());
    QList<QColor> twelve = coop::standardColors();
    QList<QColor> eleven = twelve.mid(0, 11);
    check(coop::freeColor(QStringLiteral("dev-c"), QColor(), eleven) == twelve.at(11), QStringLiteral("eleven taken: the twelfth"));
    check(coop::alike(QColor(QStringLiteral("#e6194b")), QColor(QStringLiteral("#e81a4d"))) && !coop::alike(twelve.at(0), twelve.at(1)),
          QStringLiteral("nearly the same colors count as one; the twelve are told apart"));
}

// ------------------------------------------------------------------ 265
static int inspectorWidth(MainWindow &w) { return w.paneSplitter() && w.paneSplitter()->count() == 3 ? w.paneSplitter()->sizes().value(2) : -1; }

static void dragHandle(QSplitter *s, int index, int dx)
{
    QSplitterHandle *h = s->handle(index);
    if (!h)
        return;
    const QPoint c = h->rect().center();
    QTest::mousePress(h, Qt::LeftButton, {}, c);
    for (int i = 1; i <= 10; ++i) {
        QMouseEvent move(QEvent::MouseMove, QPointF(c + QPoint(dx * i / 10, 0)), h->mapToGlobal(QPointF(c + QPoint(dx * i / 10, 0))),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(h, &move);
        settle(10);
    }
    QTest::mouseRelease(h, Qt::LeftButton, {}, c + QPoint(dx, 0));
    settle(80);
}

static void windowAsLeft(const QString &tmp, bool withProject)
{
    std::printf("== 265: the window opens as it was left at closing (also with the profile Shelin's)%s\n", withProject ? " (a project open)" : "");
    int before = -1, binderBefore = -1;
    QString projectPath;
    {
        MainWindow w;
        w.resize(1600, 900);
        w.show();
        settle(500);
        check(w.switchProfile(profiles::builtInName()), QStringLiteral("(the profile Shelin's is in use)"));
        settle(500);
        if (withProject) {
            auto p = makeProject(tmp + QStringLiteral("/left"), {QStringLiteral("One"), QStringLiteral("Two")}, QStringLiteral("Left Open"));
            if (p) {
                projectPath = p->folderPath();
                w.adoptProject(std::move(p));
            }
            settle(600);
        }
        QSplitter *s = w.paneSplitter();
        const int start = inspectorWidth(w);
        // (the line between the editor and the inspector: a wide inspector is made narrower, a narrow one wider)
        const int dx = start > 450 ? 160 : -160;
        dragHandle(s, 2, dx);
        before = inspectorWidth(w);
        binderBefore = s->sizes().value(0);
        check(before > 0 && qAbs(before - start) >= 100, QStringLiteral("(the writer makes the inspector %1)").arg(dx > 0 ? QStringLiteral("narrower") : QStringLiteral("wider")),
              QStringLiteral("%1 -> %2").arg(start).arg(before));
        shot(&w, QStringLiteral("265-closing"));
        w.close();
        settle(300);
    }
    {
        MainWindow w;
        w.show();
        settle(800);
        const int after = inspectorWidth(w);
        if (withProject) {
            check(w.openProject(projectPath), QStringLiteral("(the project opens again)"), projectPath);
            settle(800);
        }
        const int after2 = inspectorWidth(w);
        check(qAbs(after - before) <= 6 && qAbs(after2 - before) <= 6 && qAbs(w.paneSplitter()->sizes().value(0) - binderBefore) <= 6,
              QStringLiteral("after a restart the inspector and the binder are as wide as at closing%1").arg(withProject ? QStringLiteral(" (the project opened again too)") : QString()),
              QStringLiteral("inspector %1 (closing %2), binder %3 (closing %4)").arg(after).arg(before).arg(w.paneSplitter()->sizes().value(0)).arg(binderBefore));
        shot(&w, QStringLiteral("265-restart"));
        w.close();
        settle(200);
    }
    profiles::switchTo(profiles::defaultName());
}

// a window narrower than the profile's widths when Shelin's is switched to (its inspector is 557 px), then closed without a change,
// and one that is maximized
static void windowSwitchedSmall()
{
    for (bool maximized : {false, true}) {
        std::printf("== 265: Shelin's switched to in a %s window, closed, started again\n", maximized ? "maximized" : "1300 px");
        profiles::switchTo(profiles::defaultName());
        QList<int> before;
        {
            MainWindow w;
            if (maximized)
                w.showMaximized();
            else {
                w.resize(1300, 820);
                w.show();
            }
            settle(500);
            w.switchProfile(profiles::builtInName());
            settle(600);
            before = w.paneSplitter()->sizes();
            shot(&w, QStringLiteral("265-switched-%1").arg(maximized ? QStringLiteral("max") : QStringLiteral("1300")));
            w.close();
            settle(300);
        }
        {
            MainWindow w;
            w.show();
            settle(900);
            const QList<int> after = w.paneSplitter()->sizes();
            bool same = before.size() == after.size();
            for (int i = 0; same && i < before.size(); ++i)
                same = qAbs(before[i] - after[i]) <= 6;
            QStringList b, a;
            for (int v : before)
                b << QString::number(v);
            for (int v : after)
                a << QString::number(v);
            check(same, QStringLiteral("the three panes as wide as at closing"), b.join(QLatin1Char(',')) + QStringLiteral(" -> ") + a.join(QLatin1Char(',')));
            w.close();
            settle(200);
        }
    }
    profiles::switchTo(profiles::defaultName());
}

// ------------------------------------------------------------------ 266
static void binderScrollBar(MainWindow &w)
{
    std::printf("== 266: a toolbar at the binder's side gives the binder no horizontal scroll bar\n");
    BarDock *dock = w.barDock();
    BinderPanel *binder = w.findChild<BinderPanel *>();
    BinderTree *tree = binder ? binder->tree() : nullptr;
    check(dock && tree, QStringLiteral("(the toolbars' places and the binder's list)"));
    if (!dock || !tree)
        return;
    const barplaces::Places keep = dock->places();
    // rc8 (the cause, found by the system test X-18 on a large screen): a toolbar put beside the binder took its width from the
    // binder's list, so a narrow binder showed a horizontal scroll bar (and after a restart at another width none). Now the binder
    // gets wider by the toolbar's width (the editor gives it), and a toolbar taken away gives it back.
    {
        dock->reset();
        settle(400);
        PaneFrame *bf = w.findChild<PaneFrame *>(QStringLiteral("binderFrame"));
        const int list = tree->viewport()->width(), frame = bf ? bf->width() : 0;
        dock->putAt(QStringLiteral("labelsBar"), barplaces::BinderRight);
        settle(500);
        const int listWith = tree->viewport()->width(), frameWith = bf ? bf->width() : 0;
        check(qAbs(listWith - list) <= 2 && frameWith > frame + 20,
              QStringLiteral("rc8: a toolbar put beside the binder: the binder's list keeps its width, the binder gets wider"),
              QStringLiteral("list %1 -> %2 px, binder %3 -> %4 px").arg(list).arg(listWith).arg(frame).arg(frameWith));
        dock->reset();
        settle(500);
        check(qAbs(tree->viewport()->width() - list) <= 2 && bf && qAbs(bf->width() - frame) <= 2,
              QStringLiteral("rc8: ... and taken away again, the binder is as wide as before"),
              QStringLiteral("list %1 px, binder %2 px").arg(tree->viewport()->width()).arg(bf ? bf->width() : 0));
    }
    for (int edge : {barplaces::BinderRight, barplaces::BinderLeft}) {
        dock->putAt(QStringLiteral("statusesBar"), edge);
        settle(400);
        const bool bar = tree->horizontalScrollBar()->isVisible();
        check(!bar, QStringLiteral("Status at the binder's %1 side: no horizontal scroll bar in the binder").arg(edge == barplaces::BinderRight ? QStringLiteral("right") : QStringLiteral("left")),
              QStringLiteral("binder %1 px, list %2 px, column %3 px").arg(binder->width()).arg(tree->viewport()->width()).arg(tree->columnWidth(0)));
        shot(&w, QStringLiteral("266-binder-%1").arg(edge));
    }
    // a narrower and a wider binder with the toolbar there
    auto state = [&] {
        return QStringLiteral("binder %1 px, list %2 px, column %3 px, the titles need %4 px, upright bar %5")
            .arg(binder->width())
            .arg(tree->viewport()->width())
            .arg(tree->columnWidth(0))
            .arg(tree->contentWidth())
            .arg(tree->verticalScrollBar()->isVisible());
    };
    QSplitter *s = w.paneSplitter();
    dragHandle(s, 1, -60);
    settle(200);
    check(!tree->horizontalScrollBar()->isVisible() || tree->contentWidth() > tree->viewport()->width(),
          QStringLiteral("... also when the binder is made narrower (a scroll bar only for titles longer than the list is wide)"), state());
    dragHandle(s, 1, 120);
    settle(200);
    check(!tree->horizontalScrollBar()->isVisible(), QStringLiteral("... and wider"), state());
    dock->setPlaces(keep);
    settle(300);
    check(!tree->horizontalScrollBar()->isVisible(), QStringLiteral("... and after the toolbar went back"));
    // (a cause looked at and not found: the list's vertical scroll bar coming or going without the list being resized, a toolbar row
    // more or less, a smaller window; the column follows the list each time)
    if (Project *p = w.project()) {
        for (int i = 0; i < 40; ++i)
            p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Scene %1").arg(i + 1));
        settle(300);
    }
    tree->expandAll();
    for (int h : {1200, 900, 700, 520, 900, 1200}) {
        w.resize(1300, h);
        settle(400);
        check(!tree->horizontalScrollBar()->isVisible() && tree->columnWidth(0) <= qMax(tree->viewport()->width(), tree->contentWidth()),
              QStringLiteral("window %1 px high (the list's vertical scroll bar %2): no horizontal scroll bar, the column as wide as the list")
                  .arg(h)
                  .arg(tree->verticalScrollBar()->isVisible() ? QStringLiteral("shows") : QStringLiteral("does not show")),
              state());
    }
    w.resize(1300, 820);
    settle(300);
}

// ------------------------------------------------------------------ 267
static int localeChild()
{
    // (run with another LC_ALL: what the program writes, with the program's language set in the settings)
    language::install();
    QLocale loc;
    std::printf("NUMBER %s\nDATE %s\nDECIMAL %s\nLANG %s\n", qPrintable(loc.toString(44825)), qPrintable(loc.toString(QDate(2026, 12, 14), QLocale::ShortFormat)),
                qPrintable(loc.toString(1.5, 'f', 1)), qPrintable(language::active()));
    return 0;
}

// (Windows 0.106.0, item 301) Windows' system locale is not the environment's LC_ALL: the child stands in a system locale of the
// named country (Qt asks it, and takes what it does not answer from its fallback locale), as m6 does. (Android 0.106.0, item 340)
// the same on the tablet, whose system locale is Android's (en_US on the test tablets), not the environment's
class CountrySystemLocale : public QSystemLocale
{
public:
    explicit CountrySystemLocale(const QLocale &l) : m_l(l) {}
    QVariant query(QueryType, QVariant &&) const override { return QVariant(); }
    QLocale fallbackLocale() const override { return m_l; }

private:
    QLocale m_l;
};

static QMap<QString, QString> runLocale(const QString &lcAll, const QString &language, const QString &home)
{
    QSettings(home + QStringLiteral("/.config/QuillbinderV0106bLocale/QuillbinderV0106bLocale.conf"), QSettings::IniFormat)
        .setValue(QStringLiteral("app/language"), language);
    QProcess pr;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QB_V0106B_LOCALE"), QStringLiteral("1"));
    env.remove(QStringLiteral("QB_LANGUAGE"));
    env.remove(QStringLiteral("LC_NUMERIC"));
    env.remove(QStringLiteral("LC_TIME"));
    env.insert(QStringLiteral("LC_ALL"), lcAll);
    env.insert(QStringLiteral("LANG"), lcAll);
    env.insert(QStringLiteral("HOME"), home);
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/.config"));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    pr.setProcessEnvironment(env);
    // (Android 0.106.0, item 340) on the tablet the child is a second process of the app (tests/qbtest_child.h)
    pr.start(qbtest::selfProgram(), qbtest::selfArgs({}));
    pr.waitForFinished(30000);
    QMap<QString, QString> out;
    // (Windows' text mode ends the child's lines with CR LF: the CR is no part of a value)
    for (const QString &l : QString::fromUtf8(pr.readAllStandardOutput()).remove(QLatin1Char('\r')).split(QLatin1Char('\n')))
        if (l.contains(QLatin1Char(' ')))
            out.insert(l.section(QLatin1Char(' '), 0, 0), l.section(QLatin1Char(' '), 1));
    return out;
}

static void systemFormats(const QString &tmp)
{
    std::printf("== 267: numbers and dates follow the system's format, whatever the program's language\n");
    const QString home = tmp + QStringLiteral("/locale-home");
    QDir().mkpath(home);
    const auto en = runLocale(QStringLiteral("de_DE.UTF-8"), QStringLiteral("en"), home);
    check(en.value(QStringLiteral("NUMBER")) == QLatin1String("44.825") && en.value(QStringLiteral("DECIMAL")) == QLatin1String("1,5")
              && en.value(QStringLiteral("DATE")) == QLatin1String("14.12.26"),
          QStringLiteral("the English program on a German system: 44.825, 1,5 and 14.12.26 (the system's)"),
          QStringLiteral("%1 | %2 | %3").arg(en.value(QStringLiteral("NUMBER")), en.value(QStringLiteral("DECIMAL")), en.value(QStringLiteral("DATE"))));
    const auto de = runLocale(QStringLiteral("en_US.UTF-8"), QStringLiteral("de"), home);
    check(de.value(QStringLiteral("LANG")) == QLatin1String("de") && de.value(QStringLiteral("NUMBER")) == QLatin1String("44,825")
              && de.value(QStringLiteral("DECIMAL")) == QLatin1String("1.5") && de.value(QStringLiteral("DATE")) == QLatin1String("12/14/26"),
          QStringLiteral("the German program on an American system: 44,825, 1.5 and 12/14/26 (the system's)"),
          QStringLiteral("%1 | %2 | %3 | %4").arg(de.value(QStringLiteral("LANG")), de.value(QStringLiteral("NUMBER")), de.value(QStringLiteral("DECIMAL")),
                                                   de.value(QStringLiteral("DATE"))));
}

// ------------------------------------------------------------------ 268
static int foldedBars(MainWindow &w, QStringList *names)
{
    int n = 0;
    for (GripBar *b : w.findChildren<GripBar *>())
        if (b->isVisible())
            for (QToolButton *ext : b->findChildren<QToolButton *>(QStringLiteral("qt_toolbar_ext_button")))
                if (ext->isVisible()) {
                    ++n;
                    *names << b->objectName();
                }
    return n;
}

static void thirdRow(MainWindow &w)
{
    std::printf("== 268: a toolbar row that does not fit the window goes on in another row; nothing is folded behind \"»\"\n");
    BarDock *dock = w.barDock();
    if (!dock)
        return;
    dock->reset();
    settle(300);
    const barplaces::Places stored = dock->places();
    // (Android 0.109.0: the tablet's touch-sized buttons need 3 rows at 1920 px where a computer's need 2) the rows the wide window
    // showed first are the ones it shows again
    qsizetype wideRows = -1;
    for (int width : {1920, 1280, 1024}) {
        w.showNormal();
        w.resize(width, 820);
        settle(700);
        QStringList folded;
        const int n = foldedBars(w, &folded);
        const barplaces::Places shown = dock->shownPlaces();
        if (width == 1920)
            wideRows = shown.top.size();
        check(n == 0, QStringLiteral("%1 px: no toolbar folds buttons behind \"»\" (%2 rows show at the top)").arg(width).arg(shown.top.size()),
              folded.join(QLatin1Char(' ')));
        check(dock->places() == stored && dock->placesOfWindow().top.size() == stored.top.size(),
              QStringLiteral("%1 px: the places kept stay as they were (the extra rows only show)").arg(width));
        shot(&w, QStringLiteral("268-%1").arg(width));
    }
    w.resize(1920, 820);
    settle(700);
    // (Android 0.106.0: on the tablet the rows came back after the 700 ms only some of the time) waited for, up to 5 s
    waitFor([&] { return dock->shownPlaces().top.size() == wideRows; }, 5000);
    check(wideRows >= stored.top.size() && dock->shownPlaces().top.size() == wideRows, QStringLiteral("wide again: the rows as before"),
          QStringLiteral("%1 rows, %2 before (%3 kept), the window %4 x %5").arg(dock->shownPlaces().top.size()).arg(wideRows).arg(stored.top.size())
              .arg(w.width()).arg(w.height()));
    w.resize(1300, 820);
    settle(400);
}

// ------------------------------------------------------------------ 270
static void joinFollow()
{
    std::printf("== 270: a join's copy is followed until it is whole, however long it takes\n");
    using S = livesync::ServiceControl;
    check(S::joinStep(true, false, false, 10 * 60000) == S::JoinStep::Wait,
          QStringLiteral("a copy still running after 10 minutes: wait (it ended with \"did not finish in time\" after 60 s)"));
    check(S::joinStep(true, false, true, 3 * 60000) == S::JoinStep::Done, QStringLiteral("the copy whole: done"));
    check(S::joinStep(true, true, false, 5000) == S::JoinStep::Failed, QStringLiteral("the host ends it: failed, with its reason"));
    check(S::joinStep(false, false, false, 30000) == S::JoinStep::Wait && S::joinStep(false, false, false, 61000) == S::JoinStep::NeverStarted,
          QStringLiteral("a copy that never starts gives up after 60 s"));
    check(S::joinStep(true, false, false, 20 * 60000, 4 * 60000) == S::JoinStep::Wait
              && S::joinStep(true, false, false, 20 * 60000, 5 * 60000) == S::JoinStep::HostGone,
          QStringLiteral("a host that cannot be reached for 5 minutes on end: given up, with what to do"));
}

// ------------------------------------------------------------------ 280
static void serverCheck()
{
    std::printf("== 280: a sync server chosen while sync over the internet is on is checked at once\n");
    FakeLiveSyncControl fake;
    setLiveSyncControl(&fake);
    fake.on = true;
    fake.wanOn = true;
    setPrefWanServer(QStringLiteral("old.example.org"));
    fake.wan.on = true;
    fake.wan.relay = QBWAN_RELAY_CONNECTING;
    {
        livesync::LiveSyncPage page;
        page.resize(700, 1000);
        page.show();
        settle(100);
        auto *field = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"));
        auto *state = page.findChild<QLabel *>(QStringLiteral("liveSyncWanState"));
        auto *guide = page.findChild<QLabel *>(QStringLiteral("liveSyncWanGuide"));
        check(field && state && guide && !guide->isVisibleTo(&page), QStringLiteral("(the field, the state line; the guide's link hidden)"));
        if (!field || !state || !guide) {
            setLiveSyncControl(nullptr);
            return;
        }
        field->setFocus();
        field->setText(QStringLiteral("relay.example.org"));
        emit field->editingFinished();
        settle(50);
        check(page.serverCheck() == QLatin1String("checking") && fake.calls.contains(QStringLiteral("wansettings")),
              QStringLiteral("a server typed in: the program connects to it and checks at once"));
        fake.wan.server = QStringLiteral("relay.example.org");
        fake.wan.relay = QBWAN_RELAY_UNREACHABLE;
        emit fake.wanChanged();
        settle(50);
        check(page.serverCheck() == QLatin1String("no answer") && state->text().contains(QLatin1String("relay.example.org"))
                  && state->text().contains(QLatin1String("Try again later, or set up a sync server of your own.")),
              QStringLiteral("no answer: \"Try again later, or set up a sync server of your own.\""), state->text());
        check(guide->isVisibleTo(&page) && guide->text().contains(livesync::LiveSyncPage::serverGuideUrl()),
              QStringLiteral("... with the way to the server's guide below it"), guide->text());
        shot(&page, QStringLiteral("280-no-answer"));
        fake.wan.relay = QBWAN_OK;
        emit fake.wanChanged();
        settle(50);
        check(page.serverCheck() == QLatin1String("ok") && !guide->isVisibleTo(&page) && state->text().contains(QLatin1String("Online")),
              QStringLiteral("it answers later: online, the guide's link goes"), state->text());
    }
    // a server that neither answers nor refuses: no answer after the time (a test build's switch makes it short)
    // (Android 0.106.0, the tablet of Android 16: the page's first showing there took longer than the 300 ms of the check, so that the
    // check had already ended when it was looked at) the time is 3 s, and the end is waited for, not looked at once
    qputenv("QB_LS_SERVER_CHECK_MS", "3000");
    fake.wan.relay = QBWAN_RELAY_CONNECTING;
    {
        livesync::LiveSyncPage page;
        page.resize(700, 1000);
        page.show();
        settle(300);
        QElapsedTimer clock;
        clock.start();
        if (auto *field = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"))) {
            field->setText(QStringLiteral("other.example.org"));
            emit field->editingFinished();
        }
        const QString first = page.serverCheck();
        const qint64 firstAt = clock.elapsed();
        check(first == QLatin1String("checking"), QStringLiteral("another server typed in: checked at once"),
              QStringLiteral("'%1' after %2 ms").arg(first).arg(firstAt));
        check(waitFor([&] { return page.serverCheck() == QLatin1String("no answer"); }, 15000),
              QStringLiteral("still connecting after the time: no answer"), page.serverCheck());
    }
    qunsetenv("QB_LS_SERVER_CHECK_MS");
    // sync over the internet off: nothing is checked (the program stays offline)
    fake.wanOn = false;
    {
        livesync::LiveSyncPage page;
        page.show();
        settle(50);
        if (auto *field = page.findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"))) {
            field->setText(QStringLiteral("third.example.org"));
            emit field->editingFinished();
        }
        settle(50);
        auto *guide = page.findChild<QLabel *>(QStringLiteral("liveSyncWanGuide"));
        check(page.serverCheck().isEmpty() && guide && !guide->isVisibleTo(&page), QStringLiteral("off: a server chosen is not checked"));
    }
    setPrefWanServer(QString());
    setLiveSyncControl(nullptr);
}

// rc8 (found by the system test S-Q01, whose program wrote "qt.svg: Invalid path data" eight times): every picture the program
// carries is drawn without a warning (the snapshot camera had four lens circles written as paths without path data)
static QStringList g_svgWarnings;
static void svgMessages(QtMsgType, const QMessageLogContext &, const QString &m) { g_svgWarnings << m; }
static void picturesClean()
{
    std::printf("== every picture is drawn without a warning\n");
    QStringList bad;
    int n = 0;
    QDirIterator it(QStringLiteral(":/"), {QStringLiteral("*.svg"), QStringLiteral("*.svgz")}, QDir::Files, QDirIterator::Subdirectories);
    const QtMessageHandler before = qInstallMessageHandler(svgMessages);
    while (it.hasNext()) {
        const QString f = it.next();
        g_svgWarnings.clear();
        QSvgRenderer r(f);
        ++n;
        if (!r.isValid() || !g_svgWarnings.isEmpty())
            bad << f + QStringLiteral(" (") + g_svgWarnings.value(0) + QLatin1Char(')');
    }
    qInstallMessageHandler(before);
    bad.removeDuplicates();
    check(n > 500 && bad.isEmpty(), QStringLiteral("rc8: all %1 pictures of the program are drawn without a warning").arg(n), bad.mid(0, 6).join(QLatin1String(", ")));
}

// the walk of rc8: "Stop waiting" for a key store that never answers left only "you stopped waiting"; now the sentence says where a
// Quillbinder PIN is chosen, by the names the window really has
static void keyStoreStopped(MainWindow &w)
{
    std::printf("== Stop waiting for the key store: where the Quillbinder PIN is chosen\n");
    QString file, options;
    if (!w.menuBar()->actions().isEmpty())
        file = w.menuBar()->actions().first()->text().remove(QLatin1Char('&')); // (the File menu is the first)
    if (QAction *o = w.findChild<QAction *>(QStringLiteral("options")))
        options = o->text().remove(QLatin1Char('&')).remove(QStringLiteral("…")).remove(QStringLiteral("..."));
    OptionsDialog od(&w, 0);
    bool encryption = false;
    if (auto *row = od.findChild<QListWidget *>(QStringLiteral("optionPages")))
        for (int i = 0; i < row->count(); ++i)
            encryption = encryption || row->item(i)->text() == QLatin1String("Encryption");
    const QString where = QStringLiteral("Quillbinder PIN in %1 > %2 > Encryption").arg(file, options);
    const QString wrote = crypto::KeyStore::stoppedWaitingText(true), read = crypto::KeyStore::stoppedWaitingText(false);
    check(!file.isEmpty() && !options.isEmpty() && encryption && wrote.contains(where) && read.contains(where),
          QStringLiteral("after Stop waiting the sentence says where to choose a Quillbinder PIN (\"%1\"), with the window's own names").arg(where),
          wrote + QStringLiteral(" | ") + read);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (qEnvironmentVariableIsSet("QB_V0106B_LOCALE")) {
        QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106bLocale"));
        QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106bLocale"));
        QApplication app(argc, argv);
        static CountrySystemLocale country(QLocale(qEnvironmentVariable("LC_ALL").section(QLatin1Char('.'), 0, 0)));
        return localeChild();
    }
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106bTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106bTest"));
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
    picturesClean();
    joinFollow();
    systemFormats(tmp.path());
    coopColorButton();
    serverCheck();
    namePlate(tmp.path());
    heldKeys(tmp.path());
    askAgainRule(tmp.path());
    {
        MainWindow w;
        w.resize(1300, 820);
        w.show();
        settle(600);
        auto p = makeProject(tmp.path() + QStringLiteral("/search"),
                             {QStringLiteral("The Lighthouse"), QStringLiteral("Gather the Nets"), QStringLiteral("Other Shore"),
                              QStringLiteral("Their Boat")});
        if (p)
            w.adoptProject(std::move(p));
        settle(600);
        keyStoreStopped(w);
        quickSearchKeys(w);
        placeMenuLine(w);
        binderScrollBar(w);
        thirdRow(w);
        placeKept(w, tmp.path());
        w.close();
        settle(200);
    }
    windowAsLeft(tmp.path(), false);
    windowAsLeft(tmp.path(), true);
    windowSwitchedSmall();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
