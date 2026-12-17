// Item 170: Sticky Notes, a part of the program (plugins/tools/sticky-notes, tool interface 1.5).
// The part is compiled into this suite and handed to the program as a loaded writing tool (PluginManager::addToolForTests),
// the same on Linux, Windows and the Android suites' app. Checked:
//   - the interface 1.5: the editor as a tool sees it, the buttons in both editors' headers, the menu places, the shortcut
//   - placing: the command, Esc, a right-click, a click that places (the scope question answered), the marker at the edge
//   - every scope: where it is kept (the project's file or the program's settings) and where it is shown
//   - a note at a place in the text follows the text as it is edited, and one whose text is gone waits at the top
//   - typing is written; the color; Show Sticky Notes; a pointer that rests opens a note, a tap opens it and a tap elsewhere
//     closes it; the list window; deleting; a change of scope moves the note to the other place
//   - an encrypted project (no note text in plain in its files), a moved project, a backup restored
//   - the notes of the add-on Sticky Notes 1.2.1 taken over once; that add-on refused (Add-on Manager's reason)
//   - screenshots in light and dark (sticky-*.png)
// (xvfb-run -a ./qb_sticky_tests <shots>; exit code = number of failed checks)
#include "StickyNotes.h"

#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"
#include "tools/ToolApi.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCheckBox>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <cstdio>
#include <functional>

using namespace qb;
using namespace qb::crypto;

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

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}

static bool waitFor(const std::function<bool()> &cond, int ms = 3000)
{
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > ms)
            return false;
        settle(20);
    }
    return true;
}

static void shot(QWidget *w, const QString &name)
{
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}

static QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static stickynotes::StickyNotes *g_part = nullptr;

static QJsonObject notes()
{
    QString json;
    QMetaObject::invokeMethod(g_part, "notesJson", Qt::DirectConnection, Q_RETURN_ARG(QString, json));
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

static QStringList shown()
{
    QStringList ids;
    QMetaObject::invokeMethod(g_part, "shownIds", Qt::DirectConnection, Q_RETURN_ARG(QStringList, ids));
    return ids;
}

static QString place(int x, int y, const QString &scope)
{
    QString id;
    QMetaObject::invokeMethod(g_part, "placeNote", Qt::DirectConnection, Q_RETURN_ARG(QString, id), Q_ARG(int, x), Q_ARG(int, y),
                              Q_ARG(QString, scope));
    return id;
}

static void flush()
{
    QMetaObject::invokeMethod(g_part, "flush", Qt::DirectConnection);
}

static stickynotes::Card *card(QWidget *area, const QString &id)
{
    for (auto *c : area->findChildren<stickynotes::Card *>(QStringLiteral("stickyNote")))
        if (c->noteId() == id)
            return c;
    return nullptr;
}

static QString noteFile(Project *p, const QString &id)
{
    return p->folderPath() + QStringLiteral("/tooldata/sticky-notes/") + id + QStringLiteral(".json");
}

static QAction *action(MainWindow &w, const QString &name)
{
    for (QAction *a : w.findChildren<QAction *>())
        if (a->objectName() == name)
            return a;
    return nullptr;
}

static QMenu *menuWith(MainWindow &w, QAction *a)
{
    for (QAction *top : w.menuBar()->actions())
        if (top->menu() && top->menu()->actions().contains(a))
            return top->menu();
    return nullptr;
}

static EditorPane *visiblePane(MainWindow &w)
{
    return w.editorPane(0); // (the first editor: the active one without a split)
}

// answers the next scope menu (a new note: what it belongs to) with the entry of that text
static QStringList g_scopeEntries;
static void answerScopeMenu(const QString &choice)
{
    QTimer::singleShot(300, [choice] {
        auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu || menu->objectName() != QLatin1String("stickyNoteScopeMenu"))
            return;
        g_scopeEntries.clear();
        QAction *pick = nullptr;
        for (QAction *a : menu->actions()) {
            if (a->isSeparator() || !a->data().isValid())
                continue;
            g_scopeEntries << a->text();
            if (a->text() == choice)
                pick = a;
        }
        if (pick) {
            menu->setActiveAction(pick);
            QTest::keyClick(menu, Qt::Key_Return); // (as a click or a tap: the menu gives back the entry chosen)
        } else {
            menu->close();
        }
    });
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderStickyTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderStickyTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.backupOnManualSave = false;
    as.theme = QStringLiteral("light");
    theme::apply();

    // ---- the old add-on (1.2.1): its notes.ini and its folder among the add-ons
    QTemporaryDir work;
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;
    QString err;
    auto proj = templates::createProject(blank, work.path(), QStringLiteral("Notes Test"), &err);
    if (!proj) {
        check(false, QStringLiteral("(project made)"), err);
        std::printf("%d failure(s)\n", failures);
        return failures;
    }
    Project *p = proj.get();
    BinderItem *docA = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter A"));
    BinderItem *docB = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter B"));
    QString textA;
    for (int i = 1; i <= 40; ++i)
        textA += QStringLiteral("Line %1 of the first chapter, with some words to fill it.\n").arg(i);
    textA += QStringLiteral("The lighthouse keeper counted the ships.\nThe end of the chapter.");
    p->docs()->text(docA->id)->setPlainText(textA);
    p->docs()->text(docB->id)->setPlainText(QStringLiteral("The second chapter."));
    check(p->save(&err), QStringLiteral("(project saved)"), err);
    const QString docAId = docA->id, docBId = docB->id;
    // the add-on keyed its notes by the window's project file (ToolHost::openProjects), as ProjectInfo::file gives it
    {
        const QString oldDir = QDir(addons::addonsRoot()).filePath(QStringLiteral("private-sticky-notes"));
        QDir().mkpath(oldDir + QStringLiteral("/plugins"));
        QFile m(oldDir + QStringLiteral("/manifest.json"));
        m.open(QIODevice::WriteOnly);
        m.write("{\"id\":\"private-sticky-notes\",\"name\":\"Sticky Notes\",\"version\":\"1.2.1\",\"minApp\":\"0.100.1\"}");
    }
    QTemporaryDir oldNotesHome; // written after the window shows the project file's name (below)

    // ---- the part and the window
    auto *part = new stickynotes::StickyNotes;
    g_part = part;
    compile::PluginManager::instance().addToolForTests(part);
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.move(0, 0);
    w.resize(1500, 900);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    settle(300);
    toolhost::Host &host = toolhost::host();
    check(host.apiVersion() >= 150, QStringLiteral("the tool interface is 1.5 or later"));
    check(host.toolFor(QStringLiteral("sticky-notes.new")) == part, QStringLiteral("(the part is a loaded writing tool)"));

    // the old add-on: refused, with the reason
    {
        bool found = false, replaced = false;
        for (const addons::Installed &in : addons::installedAddons())
            if (in.manifest.id == QLatin1String("private-sticky-notes")) {
                found = true;
                replaced = in.replaced;
            }
        check(found && replaced, QStringLiteral("the add-on Sticky Notes 1.2.1 counts as replaced by the part"));
        bool loads = false;
        for (const QString &d : addons::contentDirs(QStringLiteral("plugins")))
            loads = loads || d.contains(QLatin1String("private-sticky-notes"));
        check(!loads, QStringLiteral("its plug-ins are not loaded (its folder is not among the plug-in folders)"));
        check(addons::builtinIds().contains(QStringLiteral("sticky-notes")), QStringLiteral("Sticky Notes is one of the program's parts"));
    }

    // ---- the commands: menus, shortcut, header buttons
    QAction *aNew = action(w, QStringLiteral("tool:sticky-notes.new"));
    QAction *aShow = action(w, QStringLiteral("tool:sticky-notes.show"));
    QAction *aList = action(w, QStringLiteral("tool:sticky-notes.list"));
    check(aNew && aShow && aList, QStringLiteral("the three commands are actions of the window"));
    if (!aNew || !aShow || !aList) {
        std::printf("%d failure(s)\n", failures);
        return failures;
    }
    check(aNew->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+J")), QStringLiteral("Sticky Note has Ctrl+Alt+J"), aNew->shortcut().toString());
    QMenu *mi = menuWith(w, aNew), *mv = menuWith(w, aShow), *mw = menuWith(w, aList);
    check(mi && mi->title().remove(QLatin1Char('&')) == QLatin1String("Insert"), QStringLiteral("Sticky Note... is in the Insert menu"),
          mi ? mi->title() : QStringLiteral("none"));
    check(mv && mv->title().remove(QLatin1Char('&')) == QLatin1String("View"), QStringLiteral("Show Sticky Notes is in the View menu"));
    check(mw && mw->title().remove(QLatin1Char('&')) == QLatin1String("Window"), QStringLiteral("Sticky Notes... is in the Window menu"));
    check(aShow->isCheckable() && aShow->isChecked(), QStringLiteral("Show Sticky Notes is a tick, on"));
    check(!aNew->isEnabled() && !aShow->isEnabled() && !aList->isEnabled(), QStringLiteral("without a project the three commands cannot act and are off"));
    for (EditorPane *pane : w.findChildren<EditorPane *>()) {
        QWidget *header = pane->findChild<QWidget *>(QStringLiteral("editorHeader"));
        auto *row = header ? qobject_cast<QHBoxLayout *>(header->layout()) : nullptr;
        auto *back = header ? header->findChild<QToolButton *>(QStringLiteral("historyBack")) : nullptr;
        auto *fwd = header ? header->findChild<QToolButton *>(QStringLiteral("historyForward")) : nullptr;
        auto *b1 = header ? header->findChild<QToolButton *>(QStringLiteral("headerTool:sticky-notes.new")) : nullptr;
        auto *b2 = header ? header->findChild<QToolButton *>(QStringLiteral("headerTool:sticky-notes.list")) : nullptr;
        const bool between = row && back && fwd && b1 && b2 && row->indexOf(back) < row->indexOf(b1) && row->indexOf(b1) < row->indexOf(b2)
                             && row->indexOf(b2) < row->indexOf(fwd);
        check(between, QStringLiteral("an editor's header has the two note buttons between back and forward"));
        check(b1 && b1->defaultAction() == aNew && !b1->icon().isNull(), QStringLiteral("(the header's button is the command, with its icon)"));
    }

    // ---- the project opens; the old add-on's notes are written first, keyed as the add-on keyed them
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(500);
    p = w.project();
    QString projectFile;
    for (const tools::ProjectInfo &info : host.openProjects())
        if (info.thisWindow)
            projectFile = QDir::cleanPath(info.file);
    check(!projectFile.isEmpty(), QStringLiteral("(the window names its project file)"));
    check(aNew->isEnabled() && aShow->isEnabled() && aList->isEnabled(), QStringLiteral("with a project they are on"));

    EditorPane *pane = visiblePane(w);
    pane->showItems({p->item(docAId)}, false, int(ViewMode::Single));
    settle(500);
    tools::EditorView v = host.editorView();
    check(v.area && v.area->objectName() == QLatin1String("editorArea"), QStringLiteral("the editor view: the editor area"));
    check(v.text && v.documentId == docAId, QStringLiteral("the editor view: the text and its one document"), v.documentId);
    check(v.viewport.isValid() && v.paper.isValid() && v.viewport.contains(v.paper.center()) && v.paper.width() < v.viewport.width(),
          QStringLiteral("the editor view: the visible text and the page inside it"));
    QWidget *area = v.area;

    // ---- placing with the command: Esc, a right-click, a click
    aNew->trigger();
    settle(200);
    QWidget *placing = area->findChild<QWidget *>(QStringLiteral("stickyNotePlacing"));
    check(placing && placing->isVisible(), QStringLiteral("Sticky Note... shows the placing layer over the text"));
    if (placing) {
        const QPoint right(v.viewport.right() - 30, v.viewport.top() + 200);
        QTest::mouseMove(placing, placing->mapFrom(area, right));
        settle(100);
        auto *marker = placing->findChild<QWidget *>(QStringLiteral("stickyNotePlacingMarker"));
        const QRect mg = marker ? QRect(marker->mapTo(area, QPoint()), marker->size()) : QRect();
        check(marker && marker->isVisible() && mg.left() > v.paper.right(), QStringLiteral("the marker sits at the right edge, beside the page"),
              QStringLiteral("%1 > %2").arg(mg.left()).arg(v.paper.right()));
        QTest::keyClick(placing, Qt::Key_Escape);
        settle(200);
    }
    check(!area->findChild<QWidget *>(QStringLiteral("stickyNotePlacing")), QStringLiteral("Esc ends the placing"));
    aNew->trigger();
    settle(200);
    placing = area->findChild<QWidget *>(QStringLiteral("stickyNotePlacing"));
    if (placing)
        QTest::mouseClick(placing, Qt::RightButton, {}, QPoint(10, 10));
    settle(200);
    check(placing && !area->findChild<QWidget *>(QStringLiteral("stickyNotePlacing")) && notes().isEmpty(),
          QStringLiteral("a right-click ends the placing; no note"));
    aNew->trigger();
    settle(200);
    placing = area->findChild<QWidget *>(QStringLiteral("stickyNotePlacing"));
    answerScopeMenu(QStringLiteral("This document"));
    if (placing)
        QTest::mouseClick(placing, Qt::LeftButton, {}, placing->mapFrom(area, QPoint(v.viewport.right() - 30, v.viewport.top() + 120)));
    check(waitFor([] { return notes().size() == 1; }, 4000), QStringLiteral("a click places a note (what it belongs to chosen in a small menu)"));
    check(g_scopeEntries == QStringList{QStringLiteral("This document"), QStringLiteral("The whole project"),
                                        QStringLiteral("The program (every project)"), QStringLiteral("A place in the text (the note follows it)")},
          QStringLiteral("the menu offers the document, the project, the program and the place in the text"), g_scopeEntries.join(QLatin1String(" | ")));
    QString fileNote = notes().keys().value(0);
    QJsonObject fn = notes().value(fileNote).toObject();
    check(fn.value(QStringLiteral("scope")).toString() == QLatin1String("file") && fn.value(QStringLiteral("document")).toString() == docAId
              && fn.value(QStringLiteral("side")).toString() == QLatin1String("right"),
          QStringLiteral("the note belongs to the document shown, at the right edge"), QString::fromUtf8(QJsonDocument(fn).toJson()));
    check(QFile::exists(noteFile(p, fileNote)), QStringLiteral("the note is a file of the project (tooldata/sticky-notes/<id>.json)"));
    settle(300);
    stickynotes::Card *c1 = card(area, fileNote);
    w.activateWindow(); // (no window manager here gives the window back its focus after the question)
    (void)QTest::qWaitForWindowActive(&w, 2000);
    auto focusState = [&](stickynotes::Card *c) {
        QWidget *f = QApplication::focusWidget();
        return QStringLiteral("visible %1 open %2 focus %3 (%4) active %5")
            .arg(c && c->isVisible()).arg(c && c->isOpen()).arg(f ? f->objectName() : QStringLiteral("none"))
            .arg(f ? QString::fromLatin1(f->metaObject()->className()) : QString())
            .arg(QApplication::activeWindow() ? QApplication::activeWindow()->objectName() + QLatin1Char('/') + QString::fromLatin1(QApplication::activeWindow()->metaObject()->className()) : QStringLiteral("none"));
    };
    check(waitFor([&] { return c1 && c1->isVisible() && c1->isOpen() && c1->editor()->hasFocus(); }, 2000),
          QStringLiteral("the new note is open, ready for typing"), focusState(c1));
    if (c1) {
        QTest::keyClicks(c1->editor(), QStringLiteral("Check the date of the storm."));
        settle(1000); // (written 0.7 s after the last key)
        check(readAll(noteFile(p, fileNote)).contains(QStringLiteral("Check the date of the storm.")), QStringLiteral("what is typed is written into the note's file"));
        c1->findChild<QToolButton *>(QStringLiteral("stickyNoteColor2"))->click();
        settle(1000);
        check(notes().value(fileNote).toObject().value(QStringLiteral("color")).toInt() == 2
                  && readAll(noteFile(p, fileNote)).contains(QStringLiteral("\"color\":2")),
              QStringLiteral("a swatch gives the note its color, and it is kept"));
        shot(&w, QStringLiteral("sticky-light-open"));
    }

    // ---- the other scopes
    const QString projectNote = place(v.viewport.left() + 20, v.viewport.top() + 300, QStringLiteral("project"));
    const QString programNote = place(v.viewport.left() + 20, v.viewport.top() + 420, QStringLiteral("program"));
    // the line of "The lighthouse keeper": a place in the text
    TextEditor *ed = qobject_cast<TextEditor *>(v.text);
    QTextBlock keeper = ed->document()->findBlockByLineNumber(40);
    ed->ensureCursorVisible();
    pane->textView()->ensureVisible(0, 0);
    QTextCursor kc(keeper);
    ed->setTextCursor(kc);
    pane->textView()->ensureCursorVisible(ed);
    settle(300);
    v = host.editorView();
    const QRect kr = ed->cursorRect(kc);
    const QPoint kp = ed->viewport()->mapTo(area, kr.center());
    const QString textNote = place(v.viewport.right() - 30, kp.y(), QStringLiteral("text"));
    settle(300);
    QJsonObject all = notes();
    check(all.size() == 4 && !projectNote.isEmpty() && !programNote.isEmpty() && !textNote.isEmpty(), QStringLiteral("(four notes placed)"));
    check(all.value(textNote).toObject().value(QStringLiteral("after")).toString().startsWith(QStringLiteral("The lighthouse")),
          QStringLiteral("a text note keeps the text at its place (the line beside the click)"),
          all.value(textNote).toObject().value(QStringLiteral("after")).toString());
    check(QFile::exists(noteFile(p, projectNote)) && QFile::exists(noteFile(p, textNote)) && !QFile::exists(noteFile(p, programNote)),
          QStringLiteral("the notes of the project and of the text are files of the project; the program's is not"));
    {
        QSettings s;
        check(s.value(QStringLiteral("tools/sticky-notes/programNotes")).toString().contains(programNote),
              QStringLiteral("the program's note is kept in the program's settings"));
    }
    check(shown().contains(fileNote) && shown().contains(projectNote) && shown().contains(programNote) && shown().contains(textNote),
          QStringLiteral("all four are shown beside the first chapter"), shown().join(QLatin1Char(' ')));

    // ---- another document: the document's notes go, the others stay
    pane->showItems({p->item(docBId)}, false, int(ViewMode::Single));
    settle(500);
    check(!shown().contains(fileNote) && !shown().contains(textNote) && shown().contains(projectNote) && shown().contains(programNote),
          QStringLiteral("beside another document only the project's and the program's notes are shown"), shown().join(QLatin1Char(' ')));
    pane->showItems({p->item(docAId)}, false, int(ViewMode::Single));
    settle(500);
    check(shown().contains(fileNote), QStringLiteral("back at the first chapter its note is there again"));

    // ---- the text note follows its text
    v = host.editorView();
    ed = qobject_cast<TextEditor *>(v.text);
    const int before = notes().value(textNote).toObject().value(QStringLiteral("position")).toInt();
    {
        QTextCursor top(ed->document());
        top.insertText(QStringLiteral("A new first line, written later.\n"));
    }
    settle(2200); // (the place is written 1.5 s after the last change)
    const int after = notes().value(textNote).toObject().value(QStringLiteral("position")).toInt();
    check(after == before + 33, QStringLiteral("a line written above moves the note's place by its length"), QStringLiteral("%1 -> %2").arg(before).arg(after));
    check(readAll(noteFile(p, textNote)).contains(QStringLiteral("\"position\":%1").arg(after)), QStringLiteral("and the new place is written"));
    stickynotes::Card *tc = card(area, textNote);
    {
        QTextCursor kc2(ed->document());
        kc2.setPosition(after);
        pane->textView()->ensureCursorVisible(ed);
        ed->setTextCursor(kc2);
        pane->textView()->ensureCursorVisible(ed);
        settle(400);
        const int lineTop = ed->viewport()->mapTo(area, ed->cursorRect(kc2).topLeft()).y();
        check(tc && tc->isVisible() && qAbs(tc->geometry().top() - lineTop) < 40 && !tc->property("lost").toBool(),
              QStringLiteral("the note sits beside its line"), tc ? QStringLiteral("%1 / %2").arg(tc->geometry().top()).arg(lineTop) : QString());
    }
    // the text of its place is gone
    {
        QTextCursor kill(ed->document());
        const int at = ed->document()->toPlainText().indexOf(QStringLiteral("The lighthouse keeper"));
        kill.setPosition(at);
        kill.setPosition(at + QStringLiteral("The lighthouse keeper counted the ships.").size(), QTextCursor::KeepAnchor);
        kill.insertText(QStringLiteral("Something else entirely here."));
    }
    settle(2200);
    check(p->save(&err), QStringLiteral("(saved)"), err);
    pane->showItems({p->item(docBId)}, false, int(ViewMode::Single));
    settle(400);
    pane->showItems({p->item(docAId)}, false, int(ViewMode::Single));
    settle(600);
    v = host.editorView();
    tc = card(area, textNote);
    const bool lost = tc && tc->property("lost").toBool() && !tc->toolTip().isEmpty() && qAbs(tc->geometry().top() - v.viewport.top()) < 20;
    // (the place followed the edit: a text that replaces the one at the place is written at the place, so the note stays on
    // that line, after the new words; read again, it is found there, or waits at the top when the text around it is gone)
    const QJsonObject tn = notes().value(textNote).toObject();
    check(lost || (tn.value(QStringLiteral("before")).toString() + tn.value(QStringLiteral("after")).toString()).contains(QStringLiteral("entirely here")),
          QStringLiteral("a note whose line was rewritten stays on that line"), QString::fromUtf8(QJsonDocument(tn).toJson(QJsonDocument::Compact)));
    // a note whose context is not in the text at all: at the top, with the tool tip
    {
        QJsonObject gone = tn;
        gone.insert(QStringLiteral("before"), QStringLiteral("nowhere in this text 123"));
        gone.insert(QStringLiteral("after"), QStringLiteral("not here either 456"));
        QString e2;
        host.setProjectData(QStringLiteral("sticky-notes"), textNote, QJsonDocument(gone).toJson(QJsonDocument::Compact), &e2);
        host.notifyProjectDataChanged(QStringLiteral("sticky-notes")); // as Live Sync tells the part
        settle(500);
        v = host.editorView();
        tc = card(area, textNote);
        check(tc && tc->isVisible() && tc->property("lost").toBool() && !tc->toolTip().isEmpty()
                  && qAbs(tc->geometry().top() - (v.viewport.top() + 4)) < 6,
              QStringLiteral("a note whose text is gone waits at the top of its edge, with a tool tip"),
              tc ? QStringLiteral("lost %1 top %2 view %3").arg(tc->property("lost").toBool()).arg(tc->geometry().top()).arg(v.viewport.top()) : QString());
    }

    // ---- show and hide
    v = host.editorView();
    ed = qobject_cast<TextEditor *>(v.text); // (the editors are made anew when a document is shown again)
    aShow->trigger();
    settle(300);
    check(shown().isEmpty() && !aShow->isChecked(), QStringLiteral("Show Sticky Notes off hides every note"));
    aShow->trigger();
    settle(300);
    check(!shown().isEmpty() && aShow->isChecked(), QStringLiteral("and on shows them again"));

    // ---- a pointer that rests opens a note; a click (a tap) opens it, a click elsewhere closes it
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    ed->setFocus();
    settle(300);
    stickynotes::Card *pc = card(area, projectNote);
    check(pc && !pc->isOpen(), QStringLiteral("(the project's note is closed)"));
    if (pc) {
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), pc->mapToGlobal(QPointF(5, 5)));
        QApplication::sendEvent(pc, &enter);
        settle(200);
        check(pc->isOpen(), QStringLiteral("the pointer resting on a note opens it"));
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(pc, &leave);
        settle(200);
        check(!pc->isOpen(), QStringLiteral("and it closes when the pointer leaves"));
        QTest::mouseClick(pc, Qt::LeftButton, {}, QPoint(6, 6));
        settle(300);
        check(pc->isOpen() && pc->editor()->hasFocus(), QStringLiteral("a click or a tap opens a note, ready for typing"), focusState(pc));
        QEvent leave2(QEvent::Leave);
        QApplication::sendEvent(pc, &leave2);
        settle(200);
        check(pc->isOpen(), QStringLiteral("it stays open while it has the focus"));
        ed->setFocus(Qt::MouseFocusReason);
        settle(300);
        check(!pc->isOpen(), QStringLiteral("a click or a tap elsewhere closes it"));
    }

    // ---- the list window
    {
        QTreeWidget *program = nullptr, *project = nullptr;
        QString tabs;
        QTimer::singleShot(400, [&] {
            auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg)
                return;
            program = dlg->findChild<QTreeWidget *>(QStringLiteral("stickyNotesProgram"));
            project = dlg->findChild<QTreeWidget *>(QStringLiteral("stickyNotesProject"));
            if (auto *t = dlg->findChild<QTabWidget *>())
                tabs = t->tabText(0) + QLatin1Char('|') + t->tabText(1);
            shot(dlg, QStringLiteral("sticky-light-list"));
            program = program && program->topLevelItemCount() == 1 ? program : nullptr;
            project = project && project->topLevelItemCount() == 3 ? project : nullptr;
            dlg->reject();
        });
        aList->trigger();
        check(program && project && tabs == QLatin1String("Program (1)|Project (3)"),
              QStringLiteral("Window > Sticky Notes lists the program's note and the project's three, with their counts"), tabs);
    }

    // ---- item 196: each note of the list has Go To and Delete; Go To closes the list and shows the note
    {
        QString seen;
        int goes = 0, deletes = 0, off = 0;
        bool clicked = false;
        QTimer::singleShot(400, [&] {
            auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg)
                return;
            for (QToolButton *b : dlg->findChildren<QToolButton *>(QStringLiteral("stickyNoteGoTo"))) {
                ++goes;
                off += b->isEnabled() ? 0 : 1;
            }
            deletes = int(dlg->findChildren<QToolButton *>(QStringLiteral("stickyNoteListDelete")).size());
            auto *list = dlg->findChild<QTreeWidget *>(QStringLiteral("stickyNotesProject"));
            for (int i = 0; list && i < list->topLevelItemCount(); ++i) {
                QTreeWidgetItem *it = list->topLevelItem(i);
                if (it->data(0, Qt::UserRole).toString() != fileNote || !list->itemWidget(it, 2))
                    continue;
                if (auto *b = list->itemWidget(it, 2)->findChild<QToolButton *>(QStringLiteral("stickyNoteGoTo"))) {
                    clicked = true;
                    b->click();
                }
            }
            if (dlg->isVisible())
                dlg->reject();
        });
        aList->trigger();
        settle(600);
        stickynotes::Card *c = card(area, fileNote);
        check(goes == 4 && deletes == 4 && off == 0, QStringLiteral("the list: every note has Go To and Delete"), QStringLiteral("%1, %2, %3 off").arg(goes).arg(deletes).arg(off));
        check(clicked && c && c->isVisible() && c->isOpen(), QStringLiteral("the list: Go To closes it, the document shows and the note is open"));
        v = host.editorView(); // (the editor was made anew with its document)
        ed = qobject_cast<TextEditor *>(v.text);
        if (ed)
            ed->setFocus(Qt::MouseFocusReason);
        settle(300);
    }

    // ---- a change of scope moves the note to the other place
    {
        bool ok = false;
        QMetaObject::invokeMethod(g_part, "setNoteScope", Qt::DirectConnection, Q_RETURN_ARG(bool, ok), Q_ARG(QString, projectNote),
                                  Q_ARG(QString, QStringLiteral("program")), Q_ARG(bool, false), Q_ARG(double, 50.0));
        QSettings s;
        check(ok && !QFile::exists(noteFile(p, projectNote)) && s.value(QStringLiteral("tools/sticky-notes/programNotes")).toString().contains(projectNote),
              QStringLiteral("a project's note made the program's leaves the project's files for the program's settings"));
        QMetaObject::invokeMethod(g_part, "setNoteScope", Qt::DirectConnection, Q_RETURN_ARG(bool, ok), Q_ARG(QString, projectNote),
                                  Q_ARG(QString, QStringLiteral("project")), Q_ARG(bool, false), Q_ARG(double, 50.0));
        check(ok && QFile::exists(noteFile(p, projectNote)) && !QSettings().value(QStringLiteral("tools/sticky-notes/programNotes")).toString().contains(projectNote),
              QStringLiteral("and back"));
    }

    // ---- dark
    as.theme = QStringLiteral("dark");
    theme::apply();
    settle(400);
    if (stickynotes::Card *dc = card(area, fileNote)) {
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), dc->mapToGlobal(QPointF(5, 5)));
        QApplication::sendEvent(dc, &enter);
        settle(300);
        const QColor bg = dc->grab().toImage().pixelColor(dc->width() / 2, dc->height() - 3);
        check(bg.lightness() < 128, QStringLiteral("in a dark theme a note is dark, with light writing"), bg.name());
        shot(&w, QStringLiteral("sticky-dark-open"));
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(dc, &leave);
    }
    shot(&w, QStringLiteral("sticky-dark"));
    as.theme = QStringLiteral("light");
    theme::apply();
    settle(300);
    shot(&w, QStringLiteral("sticky-light"));

    // ---- deleting
    {
        // items 196 and 197: from the list; the question has "Do not ask again", the list's check box brings it back
        bool ok = false, defaultNo = false, askOff = false, gone = false;
        QTimer::singleShot(400, [&] {
            auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            auto *list = dlg ? dlg->findChild<QTreeWidget *>(QStringLiteral("stickyNotesProject")) : nullptr;
            for (int i = 0; list && i < list->topLevelItemCount(); ++i) {
                QTreeWidgetItem *it = list->topLevelItem(i);
                if (it->data(0, Qt::UserRole).toString() != fileNote)
                    continue;
                auto *b = list->itemWidget(it, 2) ? list->itemWidget(it, 2)->findChild<QToolButton *>(QStringLiteral("stickyNoteListDelete")) : nullptr;
                const int before = list->topLevelItemCount();
                QTimer::singleShot(300, [&] {
                    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                    if (!box)
                        return;
                    ok = box->objectName() == QLatin1String("stickyNoteDeleteQuestion") && box->checkBox();
                    defaultNo = box->defaultButton() == box->button(QMessageBox::No);
                    if (box->checkBox())
                        box->checkBox()->setChecked(true);
                    box->button(QMessageBox::Yes)->click();
                });
                if (b)
                    b->click();
                settle(200);
                gone = list->topLevelItemCount() == before - 1;
                break;
            }
            auto *ask = dlg ? dlg->findChild<QCheckBox *>(QStringLiteral("stickyNotesAsk")) : nullptr;
            askOff = ask && !ask->isChecked() && !QSettings().value(QStringLiteral("tools/sticky-notes/askBeforeDelete"), true).toBool();
            if (ask)
                ask->click();
            if (dlg)
                dlg->reject();
        });
        aList->trigger();
        settle(200);
        check(ok && defaultNo, QStringLiteral("deleting from the list asks first, No is the default, with Do not ask again"));
        check(gone, QStringLiteral("... and the note leaves the list"));
        check(askOff, QStringLiteral("... Do not ask again unticks the list's Ask before a note is deleted"));
        check(QSettings().value(QStringLiteral("tools/sticky-notes/askBeforeDelete"), false).toBool(), QStringLiteral("... which turns the question on again"));
        check(ok && !QFile::exists(noteFile(p, fileNote)) && !notes().contains(fileNote) && !card(area, fileNote),
              QStringLiteral("a deleted note leaves the project's files and the editor"));
    }

    // ---- closing writes what waits; a moved project keeps its notes
    {
        stickynotes::Card *last = card(area, projectNote);
        if (last) {
            QMetaObject::invokeMethod(g_part, "setNoteText", Qt::DirectConnection, Q_ARG(QString, projectNote),
                                      Q_ARG(QString, QStringLiteral("Typed just before closing.")));
        }
        const QString folder = p->folderPath();
        check(w.closeProject(), QStringLiteral("(closed)"));
        settle(300);
        check(readAll(folder + QStringLiteral("/tooldata/sticky-notes/") + projectNote + QStringLiteral(".json")).contains(QStringLiteral("just before closing")),
              QStringLiteral("what was typed just before closing is in the note's file (written as the project closes)"));
        check(shown().size() <= 2, QStringLiteral("without a project only the program's notes can be shown"), shown().join(QLatin1Char(' ')));
        const QString moved = work.path() + QStringLiteral("/Moved Elsewhere.qbproj");
        check(QDir().rename(folder, moved), QStringLiteral("(the project's folder moved)"));
        QString qbx;
        for (const QString &f : QDir(moved).entryList({QStringLiteral("*.qbx")}))
            qbx = moved + QLatin1Char('/') + f;
        check(w.openProject(qbx.isEmpty() ? moved : qbx), QStringLiteral("(the moved project opens)"));
        settle(500);
        p = w.project();
        pane = visiblePane(w);
        if (p)
            pane->showItems({p->item(docAId)}, false, int(ViewMode::Single));
        settle(500);
        const QJsonObject n2 = notes();
        check(p && n2.contains(projectNote) && n2.contains(textNote)
                  && n2.value(projectNote).toObject().value(QStringLiteral("text")).toString() == QLatin1String("Typed just before closing."),
              QStringLiteral("a moved project keeps its notes (they are in its own folder)"));
    }

    // ---- a backup restored brings the notes back
    if (p) {
        QTemporaryDir backups, restoreTo;
        QString zip, e3;
        check(backup::backupProject(p, backups.path(), 5, &zip, &e3), QStringLiteral("(backup made)"), e3);
        QString pf;
        const QString restored = backup::restore(zip, restoreTo.path(), &pf, &e3);
        const QString restoredNote = QFileInfo(pf).absolutePath() + QStringLiteral("/tooldata/sticky-notes/") + projectNote + QStringLiteral(".json");
        check(!restored.isEmpty() && QFile::exists(restoredNote), QStringLiteral("a restored backup has the project's notes"), e3 + QLatin1Char(' ') + pf);
    }

    // ---- the old add-on's notes taken over once
    {
        check(w.closeProject(), QStringLiteral("(closed again)"));
        settle(200);
        // a project of its own for the old notes, keyed by its project file
        auto old = templates::createProject(blank, work.path(), QStringLiteral("Old Notes"), &err);
        QString oldFolder = old ? old->folderPath() : QString();
        BinderItem *od = old ? old->model()->createItem(old->draft(), -1, ItemType::Text, QStringLiteral("Old")) : nullptr;
        const QString oldDoc = od ? od->id : QString();
        if (old)
            old->save(&err);
        old.reset();
        QString oldQbx;
        for (const QString &f : QDir(oldFolder).entryList({QStringLiteral("*.qbx")}))
            oldQbx = oldFolder + QLatin1Char('/') + f;
        check(w.openProject(oldQbx), QStringLiteral("(the old notes' project opens)"));
        settle(400);
        QString file;
        for (const tools::ProjectInfo &info : host.openProjects())
            if (info.thisWindow)
                file = QDir::cleanPath(info.file);
        check(w.closeProject(), QStringLiteral("(closed once more)"));
        const QString ini = stickynotes::oldNotesFile(host.dataDir(QStringLiteral("sticky-notes")));
        QDir().mkpath(QFileInfo(ini).absolutePath());
        {
            QSettings s(ini, QSettings::IniFormat);
            s.setValue(QStringLiteral("11111111-2222-3333-4444-555555555555"),
                       QVariantMap{{QStringLiteral("text"), QStringLiteral("An old program note")}, {QStringLiteral("scope"), 2},
                                   {QStringLiteral("color"), 1}, {QStringLiteral("right"), false}, {QStringLiteral("height"), 30.0}});
            s.setValue(QStringLiteral("66666666-7777-8888-9999-000000000000"),
                       QVariantMap{{QStringLiteral("text"), QStringLiteral("An old file note")}, {QStringLiteral("scope"), 0},
                                   {QStringLiteral("project"), file}, {QStringLiteral("file"), oldDoc}, {QStringLiteral("color"), 3},
                                   {QStringLiteral("right"), true}, {QStringLiteral("height"), 10.0}});
            s.sync();
        }
        // the program's old notes are taken when the part starts; here, as a start would
        QMetaObject::invokeMethod(g_part, "takeOver", Qt::DirectConnection);
        QMetaObject::invokeMethod(g_part, "takeOver", Qt::DirectConnection); // (twice: nothing is taken twice)
        settle(300);
        check(notes().contains(QStringLiteral("11111111-2222-3333-4444-555555555555"))
                  && notes().value(QStringLiteral("11111111-2222-3333-4444-555555555555")).toObject().value(QStringLiteral("scope")).toString()
                         == QLatin1String("program"),
              QStringLiteral("the old add-on's program note is taken over"));
        check(w.openProject(oldQbx), QStringLiteral("(the old notes' project opens again)"));
        settle(500);
        p = w.project();
        check(p && QFile::exists(noteFile(p, QStringLiteral("66666666-7777-8888-9999-000000000000")))
                  && readAll(noteFile(p, QStringLiteral("66666666-7777-8888-9999-000000000000"))).contains(QStringLiteral("An old file note")),
              QStringLiteral("the old add-on's note of a document goes into its project when that project opens"));
        const QStringList taken = QSettings().value(QStringLiteral("tools/sticky-notes/takenOver")).toStringList();
        check(taken.size() == 2, QStringLiteral("both are marked as taken over"), taken.join(QLatin1Char(' ')));
        // removed here, never taken again
        bool ok = false;
        QMetaObject::invokeMethod(g_part, "removeNote", Qt::DirectConnection, Q_RETURN_ARG(bool, ok),
                                  Q_ARG(QString, QStringLiteral("66666666-7777-8888-9999-000000000000")));
        w.closeProject();
        settle(200);
        w.openProject(oldQbx);
        settle(500);
        p = w.project();
        check(p && !QFile::exists(noteFile(p, QStringLiteral("66666666-7777-8888-9999-000000000000"))),
              QStringLiteral("a taken note deleted here does not come back from the old file"));
        w.closeProject();
        settle(200);
    }

    // ---- an encrypted project: no note text in plain in its files
    if (crypto::available()) {
        KeyRing &ring = KeyRing::device();
        const QByteArray pass = "a passphrase for the sticky notes test";
        const QString writer = ring.createKey(QStringLiteral("Test Writer"), pass);
        const QString recovery = ring.createKey(QStringLiteral("Test Recovery"), "a recovery passphrase for the test");
        ring.unlock(writer, pass);
        ring.save(KeyRing::deviceDir());
        auto enc = templates::createProject(blank, work.path(), QStringLiteral("Secret Notes"), &err);
        const QString encFolder = enc ? enc->folderPath() : QString();
        BinderItem *ed1 = enc ? enc->model()->createItem(enc->draft(), -1, ItemType::Text, QStringLiteral("Secret")) : nullptr;
        const QString encDoc = ed1 ? ed1->id : QString();
        if (enc) {
            enc->docs()->text(encDoc)->setPlainText(QStringLiteral("Hidden words."));
            enc->save(&err);
        }
        enc.reset();
        check(encryptFolder(encFolder, Recipients{writer, recovery}, {}, &err), QStringLiteral("(the project is encrypted)"), err);
        QString encQbx;
        for (const QString &f : QDir(encFolder).entryList({QStringLiteral("*.qbx")}))
            encQbx = encFolder + QLatin1Char('/') + f;
        check(w.openProject(encQbx), QStringLiteral("(the encrypted project opens)"));
        settle(500);
        p = w.project();
        if (p) {
            visiblePane(w)->showItems({p->item(encDoc)}, false, int(ViewMode::Single));
            settle(500);
            v = host.editorView();
            const QString secret = place(v.viewport.right() - 30, v.viewport.top() + 100, QStringLiteral("file"));
            QMetaObject::invokeMethod(g_part, "setNoteText", Qt::DirectConnection, Q_ARG(QString, secret),
                                      Q_ARG(QString, QStringLiteral("PLAINWORD-IN-A-SECRET-NOTE")));
            flush();
            settle(300);
            QFile raw(noteFile(p, secret));
            const QByteArray bytes = raw.open(QIODevice::ReadOnly) ? raw.readAll() : QByteArray();
            check(!bytes.isEmpty() && !bytes.contains("PLAINWORD") && vault::isSealedData(bytes),
                  QStringLiteral("in an encrypted project the note's file is encrypted"));
            check(host.projectData(QStringLiteral("sticky-notes"), secret).contains("PLAINWORD"),
                  QStringLiteral("and the program reads it with the project's key"));
            bool plainSomewhere = false;
            QDirIterator it(encFolder, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QFile f(it.next());
                if (f.open(QIODevice::ReadOnly) && f.readAll().contains("PLAINWORD"))
                    plainSomewhere = true;
            }
            check(!plainSomewhere, QStringLiteral("no file of the encrypted project holds the note's text in plain"));
            w.closeProject();
        }
    } else {
        check(false, QStringLiteral("this build has the encryption (tools/get-crypto.sh before configure)"));
    }

    // ---- a bad name for a tool's data is refused
    {
        QString e4;
        check(!host.setProjectData(QStringLiteral("sticky-notes"), QStringLiteral("../escape"), "{}", &e4) && !e4.isEmpty(),
              QStringLiteral("a tool's data with a name that is no id is refused"), e4);
        check(toolhost::Host::projectDataPath(QStringLiteral("a/b"), QStringLiteral("x")).isEmpty()
                  && toolhost::Host::projectDataPath(QStringLiteral("sticky-notes"), QStringLiteral("x")) == QLatin1String("tooldata/sticky-notes/x.json"),
              QStringLiteral("the data's path: tooldata/<tool>/<name>.json, ids only"));
    }

    // ---- the plug-in file itself (Linux and Windows build it; the Android app carries it inside the APK)
#ifndef Q_OS_ANDROID
    {
        const QString dir = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tool-plugins");
        QString lib;
        for (const QString &f : QDir(dir).entryList({QStringLiteral("*qb-sticky-notes*")}, QDir::Files))
            lib = dir + QLatin1Char('/') + f;
        check(!lib.isEmpty(), QStringLiteral("the plug-in is built (tool-plugins)"), dir);
    }
#endif

    delete wp;
    std::printf("%d failure(s)\n", failures);
    return failures;
}
