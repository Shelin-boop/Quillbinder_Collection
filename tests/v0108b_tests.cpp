// The fixes of the audit of 2026-12-18 at the level of functions (Linux 0.109.0 rc10) (xvfb-run -a ./qb_v0108b_tests /tmp/shots;
// exit code = number of failed checks):
//   - 374: Import > Files reads in a worker thread; a slow file shows a window with Cancel, and Cancel imports nothing more
//   - 375: the auto-map keeps a note the writer changed when its document leaves the board's folder
//   - 376: New Text, New Folder, Duplicate, Split and the binder's moves can be undone with the keyboard in the binder
//   - 377: a project folder copied by hand gets a backup ID of its own
//   - 378: a very large Combined Text shows a note while it is put together
//   - 379: File > Options has a search over the settings; Help > Find Command leads to it
//   - 380: the documents the panes show go with the automatic save (this computer's file of the layout)
//   - 381: Help > Uninstall names the personal dictionary and the own compile formats and copies them on request
//   - 390: the First Start window has no empty band above its first line and says that the server sees the address
//   - 391: with no text open the format bar's font, size and spacing fields stay empty
#include "AppInfo.h"
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MindMap.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "import/FileImporter.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/CommandFinder.h"
#include "ui/EditorPane.h"
#include "ui/FirstStartDialog.h"
#include "ui/MainWindow.h"
#include "ui/MindMapDoc.h"
#include "ui/OptionsDialog.h"
#include "ui/TextEditor.h"
#include "ui/TextColumnView.h"
#include "core/crypto/Vault.h"
#include "ui/Theme.h"
#include "ui/UninstallDialog.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFontComboBox>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QCompleter>
#include <QToolButton>
#include <QListWidget>
#include <QProgressDialog>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUndoStack>
#include <cstdio>

using namespace qb;

static int failures = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(600)));
    }
}

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

// the editor pane of the window that is shown (one pane in these checks; the second one is hidden)
static EditorPane *paneOf(MainWindow &w)
{
    for (EditorPane *ep : w.findChildren<EditorPane *>())
        if (ep->isVisible())
            return ep;
    return nullptr;
}

static bool waitFor(const std::function<bool()> &f, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (f())
            return true;
        settle(30);
    }
    return f();
}

static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }

static void writeFile(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(bytes);
}

static QAction *actionOf(MainWindow &w, const char *name) { return w.findChild<QAction *>(QLatin1String(name)); }

// the binder's item view, with the keyboard
static void binderKeyboard(MainWindow &w)
{
    BinderPanel *b = w.findChild<BinderPanel *>();
    if (b && b->tree()) {
        b->tree()->setFocus(Qt::OtherFocusReason);
        settle(80);
    }
}

// ---------------------------------------------------------------- 374

static void importInWorker(MainWindow &w, const QString &tmp)
{
    std::printf("== 374: Import > Files reads in a worker thread, with Cancel\n");
    Project *p = w.project();
    const QString a = tmp + QStringLiteral("/import/one.md"), b = tmp + QStringLiteral("/import/two.md");
    writeFile(a, "# One\n\nThe first file.\n");
    writeFile(b, "# Two\n\nThe second file.\n\n- a list\n- with two points\n\n| a | table |\n|---|---|\n| 1 | 2 |\n");
    // a slow file: the window comes, and the program goes on meanwhile (a timer fires while the file is read)
    qputenv("QB_TEST_IMPORT_DELAY_MS", "2500");
    bool sawWindow = false, ticked = false;
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &tick, [&] {
        ticked = true;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (auto *dlg = qobject_cast<QProgressDialog *>(top); dlg && dlg->objectName() == QLatin1String("importProgress") && dlg->isVisible()) {
                sawWindow = true;
                shot(dlg, QStringLiteral("import-progress"));
                if (QPushButton *cancel = dlg->findChild<QPushButton *>()) // what the writer does: the button Cancel
                    cancel->click();
            }
    });
    tick.start(400);
    // the document is filled where it is read: Qt warns when objects are made for a document of another thread
    static bool otherThread = false;
    otherThread = false;
    const QtMessageHandler before0 = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &m) {
        if (m.contains(QLatin1String("different thread")))
            otherThread = true;
    });
    QStringList warnings;
    const int before = int(p->research()->children.size());
    const QList<BinderItem *> got = importer::importFiles(p, {a, b}, p->research(), -1, &warnings);
    tick.stop();
    qunsetenv("QB_TEST_IMPORT_DELAY_MS");
    check(sawWindow && ticked, QStringLiteral("374: a slow file shows the window \"Importing ...\" with Cancel, and the program goes on meanwhile"));
    check(got.isEmpty() && int(p->research()->children.size()) == before && warnings.join(QLatin1Char(' ')).contains(QLatin1String("cancelled")),
          QStringLiteral("374: Cancel imports neither that file nor the ones after it, and says so"), warnings.join(QLatin1Char(' ')));
    warnings.clear();
    const QList<BinderItem *> both = importer::importFiles(p, {a, b}, p->research(), -1, &warnings);
    check(both.size() == 2 && p->docs()->text(both.value(1)->id)->toPlainText().contains(QLatin1String("second file")),
          QStringLiteral("374: files that read quickly are imported as before (no window)"));
    qInstallMessageHandler(before0);
    check(!otherThread, QStringLiteral("374: the read document is made in the thread that reads it (no object of another thread)"));
    settle(300); // (the read that was left ends meanwhile)
}

// ---------------------------------------------------------------- 375

static void autoMapKeeps(MainWindow &w)
{
    std::printf("== 375: the auto-map keeps a note the writer changed\n");
    mindmap::Board b;
    mindmap::Note model;
    const QList<mindmap::Board::MapEntry> all{{QStringLiteral("F"), QString(), QStringLiteral("Folder")},
                                               {QStringLiteral("A"), QStringLiteral("F"), QStringLiteral("Scene A")},
                                               {QStringLiteral("B"), QStringLiteral("F"), QStringLiteral("Scene B")},
                                               {QStringLiteral("C"), QStringLiteral("F"), QStringLiteral("Scene C")}};
    b.updateAutoMap(all, model);
    auto noteFor = [&b](const QString &item) -> mindmap::Note * {
        for (mindmap::Note &n : b.notes)
            if (n.item == item)
                return &n;
        return nullptr;
    };
    check(noteFor(QStringLiteral("B")) && noteFor(QStringLiteral("C")) && b.autoNotes().size() == 4, QStringLiteral("(the auto-map made four notes)"));
    noteFor(QStringLiteral("B"))->logic = mindmap::Logic::And;   // the writer's own: story logic
    noteFor(QStringLiteral("B"))->text += QStringLiteral("\nWhat happens here.");
    const int bId = noteFor(QStringLiteral("B"))->id;
    b.updateAutoMap({all.at(0), all.at(1)}, model);              // B and C left the folder
    const mindmap::Note *kept = b.note(bId);
    check(kept && !kept->autoNode && kept->logic == mindmap::Logic::And && kept->text.contains(QLatin1String("What happens here.")),
          QStringLiteral("375: a note the writer changed stays, as an ordinary note, with its text and story logic"));
    check(!noteFor(QStringLiteral("C")), QStringLiteral("375: a note the writer did not change goes, as before"));

    // in the program: a document leaves the folder, and the board follows
    Project *p = w.project();
    BinderModel *m = p->model();
    BinderItem *folder = m->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Mapped Part"));
    BinderItem *s1 = m->createItem(folder, -1, ItemType::Text, QStringLiteral("Mapped One"));
    m->createItem(folder, -1, ItemType::Text, QStringLiteral("Mapped Two"));
    MindMapDoc *doc = mindmaps::docFor(p, folder->id);
    check(doc != nullptr, QStringLiteral("(the folder's board)"));
    if (!doc)
        return;
    doc->setAutoMap(true);
    settle(300);
    const int notesBefore = int(doc->board.notes.size());
    m->moveToTrash({s1});
    const bool followed = waitFor([&] { return int(doc->board.notes.size()) == notesBefore - 1; }, 6000);
    check(followed, QStringLiteral("375: in the program, the note of an unchanged document goes when it leaves the folder"),
          QStringLiteral("%1 -> %2 notes").arg(notesBefore).arg(doc->board.notes.size()));
}

// ---------------------------------------------------------------- 376

static void binderUndo(MainWindow &w)
{
    std::printf("== 376: the binder's steps can be undone\n");
    Project *p = w.project();
    BinderPanel *panel = w.findChild<BinderPanel *>();
    QAction *undo = actionOf(w, "undo"), *redo = actionOf(w, "redo");
    // New Text
    BinderItem *place = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Anchor"));
    panel->select({place}, true);
    settle(100);
    actionOf(w, "newText")->trigger();
    settle(300);
    BinderItem *made = nullptr;
    for (BinderItem *c : place->parent->children)
        if (c->title == QLatin1String("Untitled"))
            made = c;
    check(made != nullptr, QStringLiteral("(New Text made a document)"));
    if (!made)
        return;
    const QString madeId = made->id;
    QApplication::focusWidget() ? QApplication::focusWidget()->clearFocus() : void();
    binderKeyboard(w);
    settle(150);
    check(undo->isEnabled() && undo->text().contains(QLatin1String("New Text")), QStringLiteral("376: Edit > Undo names New Text while the binder has the keyboard"),
          undo->text());
    undo->trigger();
    settle(200);
    check(p->item(madeId) && p->isInTrash(p->item(madeId)), QStringLiteral("376: Undo takes the new document into the Trash"));
    binderKeyboard(w);
    redo->trigger();
    settle(200);
    check(p->item(madeId) && !p->isInTrash(p->item(madeId)) && p->item(madeId)->parent == place->parent,
          QStringLiteral("376: Redo brings it back to its place"));
    // Duplicate
    panel->select({place}, true);
    settle(100);
    actionOf(w, "duplicate")->trigger();
    settle(300);
    BinderItem *copy = nullptr;
    for (BinderItem *c : place->parent->children)
        if (c->title.startsWith(QLatin1String("Anchor")) && c != place)
            copy = c;
    binderKeyboard(w);
    undo->trigger();
    settle(200);
    check(copy && p->isInTrash(copy), QStringLiteral("376: Duplicate can be undone (the copy goes into the Trash)"));
    // a move
    BinderItem *first = p->model()->createItem(p->draft(), 0, ItemType::Text, QStringLiteral("Mover"));
    const int row = first->row();
    panel->select({first}, true);
    settle(100);
    actionOf(w, "moveDown")->trigger();
    settle(200);
    const bool moved = first->row() == row + 1;
    binderKeyboard(w);
    undo->trigger();
    settle(200);
    check(moved && first->row() == row, QStringLiteral("376: a move (Move Down) can be undone"), QStringLiteral("%1 -> %2").arg(row).arg(first->row()));
    // Split (Ctrl+K)
    BinderItem *whole = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Whole"));
    QTextDocument text;
    text.setPlainText(QStringLiteral("The first half.\nThe second half."));
    p->docs()->setContent(whole->id, &text);
    panel->select({whole}, true);
    settle(300);
    TextEditor *e = paneOf(w)->currentEditor();
    check(e && e->item() == whole, QStringLiteral("(the document is in the editor)"));
    if (!e)
        return;
    QTextCursor c = e->textCursor();
    c.setPosition(int(QStringLiteral("The first half.\n").size()));
    e->setTextCursor(c);
    actionOf(w, "split")->trigger();
    settle(300);
    const bool split = !p->docs()->text(whole->id)->toPlainText().contains(QLatin1String("second"));
    binderKeyboard(w);
    undo->trigger();
    settle(300);
    check(split && p->docs()->text(whole->id)->toPlainText().contains(QLatin1String("The second half.")),
          QStringLiteral("376: Split can be undone: the first document has its whole text again"), p->docs()->text(whole->id)->toPlainText());
}

// ---------------------------------------------------------------- 377

static void copyId(const QString &tmp)
{
    std::printf("== 377: a project folder copied by hand gets a backup ID of its own\n");
    QString err;
    auto a = Project::create(tmp + QStringLiteral("/ids/Original"), QStringLiteral("Original"), &err);
    check(a != nullptr, QStringLiteral("(the project is made)"), err);
    if (!a)
        return;
    a->save(&err);
    const QString idA = backup::projectId(a.get());
    check(backup::claimId(a.get()).isEmpty(), QStringLiteral("377: the first folder with an ID takes it without a word"));
    // a copy made outside the program (every file, as a file manager copies)
    const QString from = a->folderPath(), to = tmp + QStringLiteral("/ids/Copy");
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        const QString target = to + QLatin1Char('/') + QDir(from).relativeFilePath(f);
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile::copy(f, target);
    }
    auto b = Project::open(to, &err);
    check(b && backup::projectId(b.get()) == idA, QStringLiteral("(the copy carries the original's ID)"), err);
    if (!b)
        return;
    const QString told = backup::claimId(b.get());
    check(!told.isEmpty() && backup::projectId(b.get()) != idA && told.contains(backup::projectId(b.get())),
          QStringLiteral("377: the second folder gets an ID of its own, and the writer is told"), told);
    check(backup::claimId(a.get()).isEmpty() && backup::projectId(a.get()) == idA, QStringLiteral("377: the first keeps its ID"));
    // a folder moved (the first one gone): the ID goes with it
    b.reset();
    const QString moved = tmp + QStringLiteral("/ids/Moved");
    a.reset();
    QDir().rename(from, moved);
    auto c = Project::open(moved, &err);
    check(c && backup::claimId(c.get()).isEmpty() && backup::projectId(c.get()) == idA, QStringLiteral("377: a folder that was moved keeps its ID"));
}

// ---------------------------------------------------------------- 378

static void combinedNote(MainWindow &w)
{
    std::printf("== 378: a very large Combined Text shows a note meanwhile\n");
    Project *p = w.project();
    BinderItem *folder = p->model()->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Big Part"));
    QList<BinderItem *> parts;
    for (int i = 0; i < 150; ++i) {
        BinderItem *it = p->model()->createItem(folder, -1, ItemType::Text, QStringLiteral("Big %1").arg(i));
        QTextDocument d;
        d.setPlainText(QStringLiteral("Words of a long book. ").repeated(179));
        p->docs()->setContent(it->id, &d);
        it->wordCount = 895;
        parts << it;
    }
    bool saw = false;
    QTimer::singleShot(0, &w, [&saw] {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top->objectName() == QLatin1String("combinedProgress") && top->isVisible())
                saw = true;
    });
    auto *pane = paneOf(w);
    QElapsedTimer timer;
    timer.start();
    pane->showItems(parts, false, int(ViewMode::Combined));
    QApplication::processEvents();
    const auto cold = timer.elapsed();
    settle(200);
    check(saw, QStringLiteral("378: putting 134,250 words together shows the note \"Putting ... together as one text\""));
    bool none = true;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (top->objectName() == QLatin1String("combinedProgress") && top->isVisible())
            none = false;
    check(none && paneOf(w)->mode() == ViewMode::Combined, QStringLiteral("378: ... and it goes when the text is there"));
    auto *view = pane->textView();
    QPointer<TextEditor> first = view->editors().value(0);
    pane->showItems({parts.first()}, false, int(ViewMode::Single));
    settle(100);
    auto *doc = p->docs()->text(parts.first()->id);
    const int before = doc->characterCount();
    QTextCursor cursor(doc);
    cursor.insertText(QStringLiteral("XYZ"));
    check(first && first->document() == doc && view->editors().size() == 1,
          QStringLiteral("Combined: parked editors share live text and stay outside the active list"));
    timer.restart();
    pane->showItems(parts, false, int(ViewMode::Combined));
    QApplication::processEvents();
    const auto warm = timer.elapsed();
    std::printf("COMBINED docs=150 words=134250 cold_ms=%lld warm_ms=%lld\n",
                static_cast<long long>(cold), static_cast<long long>(warm));
    check(first && first.data() == view->editors().value(0) && first->document() == doc &&
              doc->characterCount() == before + 3 && doc->toPlainText().startsWith(QStringLiteral("XYZ")),
          QStringLiteral("Combined: same editor returns with the single-view edit"));
    doc->undo();
    check(doc->characterCount() == before, QStringLiteral("Combined: undo survives switching"));
    doc->redo();
    check(doc->characterCount() == before + 3, QStringLiteral("Combined: redo survives switching"));
    pane->showItems({folder}, false, int(ViewMode::Outliner));
    check(view->canReuse(parts), QStringLiteral("Combined: list view keeps the last group"));
    auto reversed = parts;
    reversed.swapItemsAt(0, 1);
    check(!view->canReuse(reversed), QStringLiteral("Combined: changed order never matches"));
    pane->setLocked(true);
    check(!first && !view->canReuse(parts), QStringLiteral("Combined: lock releases the parked view"));
    pane->setLocked(false);
    {
        TextColumnView isolated;
        isolated.setProject(p);
        isolated.setItems(parts.mid(0, 32), true);
        QPointer<TextEditor> parked = isolated.editors().value(0);
        isolated.clear(true);
        check(bool(parked), QStringLiteral("Combined: eligible group parked"));
        isolated.setProject(nullptr);
        check(!parked, QStringLiteral("Combined: project detach releases parked editors"));
    }
    QTemporaryDir vaultDir;
    if (vaultDir.isValid()) {
        vault::add(vaultDir.path(), {});
        view->setItems(parts, true);
        QPointer<TextEditor> guarded = view->editors().value(0);
        check(guarded && !view->canReuse(parts), QStringLiteral("Combined: active vault bypasses reuse"));
        view->clear(true);
        check(!guarded, QStringLiteral("Combined: no retained editor with vault active"));
        vault::remove(vaultDir.path());
    } else {
        check(false, QStringLiteral("Combined: temporary vault available"));
    }
    pane->showItems({parts.first()}, false, int(ViewMode::Single));
}

// ---------------------------------------------------------------- 379

static void settingsSearch(MainWindow &w)
{
    std::printf("== 379: a search over the settings\n");
    {
        OptionsDialog dlg(&w);
        dlg.show();
        settle(200);
        auto *field = dlg.findChild<QLineEdit *>(QStringLiteral("optSearch"));
        auto *hits = dlg.findChild<QListWidget *>(QStringLiteral("optSearchHits"));
        check(field && hits && !hits->isVisible(), QStringLiteral("379: File > Options has a search field (no list while it is empty)"));
        if (!field || !hits)
            return;
        QTest::keyClicks(field, QStringLiteral("backup folder"));
        settle(200);
        const QList<OptionsDialog::SettingHit> found = dlg.findSettings(QStringLiteral("backup folder"));
        bool backup = false;
        for (const OptionsDialog::SettingHit &h : found)
            backup = backup || h.section == OptionsDialog::SBackup;
        check(hits->isVisible() && hits->count() >= 1 && backup, QStringLiteral("379: typing \"backup folder\" lists the setting, on the Backup point"),
              QString::number(hits->count()));
        check(!found.isEmpty() && found.first().text.size() <= 80 && hits->height() < 8 * (hits->fontMetrics().height() + 12),
              QStringLiteral("379: the settings come first, explanations after them, and the list is as high as its rows"),
              found.isEmpty() ? QString() : found.first().text);
        shot(&dlg, QStringLiteral("options-search"));
        for (const OptionsDialog::SettingHit &h : found)
            if (h.section == OptionsDialog::SBackup) {
                dlg.showSetting(h);
                break;
            }
        settle(150);
        auto *stack = dlg.findChild<QStackedWidget *>();
        check(stack && stack->currentIndex() == OptionsDialog::SBackup, QStringLiteral("379: choosing a hit shows its section"));
        check(dlg.findSettings(QStringLiteral("zzqq nothing")).isEmpty(), QStringLiteral("379: words no setting holds find nothing"));
    }
    {
        auto *finder = new CommandFinder(w.menuBar(), &w);
        finder->show();
        finder->setFilter(QStringLiteral("backup folder"));
        settle(100);
        auto *list = finder->findChild<QListWidget *>(QStringLiteral("commandList"));
        const int last = list ? list->count() - 1 : -1;
        check(last >= 0 && list->item(last)->data(Qt::UserRole).toInt() == CommandFinder::kSettingsRow,
              QStringLiteral("379: Help > Find Command offers to find the words in the settings"));
        QSignalSpy spy(finder, &CommandFinder::settingsSearch);
        finder->runRow(CommandFinder::kSettingsRow);
        check(spy.count() == 1 && spy.at(0).at(0).toString() == QLatin1String("backup folder"),
              QStringLiteral("379: ... which opens File > Options with the search"));
        delete finder;
        settle(100);
        // the window the finder opened
        for (QWidget *top : QApplication::topLevelWidgets())
            if (auto *o = qobject_cast<OptionsDialog *>(top))
                o->reject();
        settle(100);
    }
}

// ---------------------------------------------------------------- 380

static void openDocumentKept(MainWindow &w)
{
    std::printf("== 380: the open document goes with the automatic save\n");
    Project *p = w.project();
    BinderItem *doc = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Being Written"));
    w.findChild<BinderPanel *>()->select({doc}, true);
    settle(300);
    QString err;
    p->autosave(&err);
    settle(300);
    QFile f(p->uiStateFile());
    const QByteArray ui = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    check(ui.contains(doc->id.toUtf8()), QStringLiteral("380: the automatic save keeps the document being written in (this computer's layout file)"),
          QString::fromUtf8(ui.left(300)));
}

// ---------------------------------------------------------------- 381

static void uninstallOwn(MainWindow &w, const QString &tmp)
{
    std::printf("== 381: Uninstall names the writer's own files and copies them\n");
    writeFile(dataDir() + QStringLiteral("/personal-dictionary.txt"), "Quillbinder\nInkwords\n");
    writeFile(dataDir() + QStringLiteral("/CompileFormats/My Format.qbformat"), "{\"name\": \"My Format\"}");
    const QStringList own = UninstallDialog::ownFiles();
    check(own.size() == 2, QStringLiteral("381: the personal dictionary and the own compile format are found"), own.join(QLatin1Char(' ')));
    uninstall::Plan plan;
    UninstallDialog dlg(plan, false, &w);
    dlg.show();
    settle(150);
    auto *label = dlg.findChild<QLabel *>(QStringLiteral("uninstallOwn"));
    check(label && label->text().contains(QLatin1String("personal-dictionary.txt")) && label->text().contains(QLatin1String("My Format.qbformat"))
              && dlg.findChild<QWidget *>(QStringLiteral("uninstallSaveOwn")),
          QStringLiteral("381: the window names them, with Save a Copy..."));
    shot(&dlg, QStringLiteral("uninstall-own"));
    QString made;
    const bool copied = dlg.copyOwnFiles(tmp, &made);
    check(copied && QFile::exists(made + QStringLiteral("/personal-dictionary.txt")) && QFile::exists(made + QStringLiteral("/CompileFormats/My Format.qbformat")),
          QStringLiteral("381: Save a Copy... copies them into a folder of their own"), made);
}

// ---------------------------------------------------------------- 390

static void firstStartWindow()
{
    std::printf("== 390: the First Start window\n");
    // Only the dialog constructor reads this flag. Restore offline mode before
    // processing events or creating any main window or automatic update checker.
    qunsetenv("QB_NO_UPDATE_CHECK");
    FirstStartDialog dlg(nullptr, false);
    qputenv("QB_NO_UPDATE_CHECK", "1");
    dlg.show();
    settle(300);
    auto *intro = dlg.findChild<QLabel *>(QStringLiteral("firstStartIntro"));
    const int top = intro ? intro->mapTo(&dlg, QPoint(0, 0)).y() : -1;
    check(intro && top >= 0 && top <= 24, QStringLiteral("390: its first line stands at the top (no empty band above it)"), QString::number(top));
    shot(&dlg, QStringLiteral("first-start"));
    auto *note = dlg.findChild<QLabel *>(QStringLiteral("firstUpdatesNote"));
    check(note && note->isVisible() && note->text().contains(QLatin1String("internet address")),
          QStringLiteral("390: the first check notice explains that the server sees the address"));
    dlg.reject();
}

// ---------------------------------------------------------------- 391

static void emptyFormatBar(MainWindow &w)
{
    std::printf("== 391: the format bar with no text open\n");
    Project *p = w.project();
    BinderItem *folder = p->model()->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Cork Folder"));
    p->model()->createItem(folder, -1, ItemType::Text, QStringLiteral("On the Board"));
    paneOf(w)->showItems({folder}, false, int(ViewMode::Corkboard));
    settle(300);
    w.updateFormatBar();
    settle(100);
    QFontComboBox *font = w.findChild<QFontComboBox *>();
    QDoubleSpinBox *size = nullptr;
    for (QDoubleSpinBox *s : w.findChildren<QDoubleSpinBox *>())
        if (s->minimum() == 6 && s->maximum() == 96)
            size = s;
    QComboBox *line = nullptr;
    for (QComboBox *c : w.findChildren<QComboBox *>())
        if (c->findText(QStringLiteral("1.0x")) >= 0 || c->findText(QStringLiteral("1.0×")) >= 0)
            line = c;
    check(font && font->currentText().isEmpty(), QStringLiteral("391: the font field stays empty"), font ? font->currentText() : QString());
    check(size && size->text().isEmpty(), QStringLiteral("391: the size field stays empty"), size ? size->text() : QString());
    check(!line || line->currentText().isEmpty(), QStringLiteral("391: the spacing field stays empty"), line ? line->currentText() : QString());
}

// 0.109.1 (item 363): the combined quick search of all systems: one entry per document, the arrows step from match to match and
// then on to the next document, the X takes everything away
static void quickFindings(MainWindow &w)
{
    std::printf("== 363: the quick search's entries, its arrows and its X (0.109.1)\n");
    auto *field = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    auto *prev = actionOf(w, "quickSearchPrev"), *next = actionOf(w, "quickSearchNext");
    check(field && field->completer() && prev && next, QStringLiteral("quick search controls exist"));
    if (!field || !field->completer() || !prev || !next)
        return;
    check(prev->text() == QLatin1String("Previous match") && next->text() == QLatin1String("Next match"),
          QStringLiteral("the arrows are named Previous match and Next match"));
    Project *p = w.project();
    auto add = [p](const QString &title, const QString &body) {
        auto *item = p->model()->createItem(p->draft(), -1, ItemType::Text, title);
        QTextDocument doc;
        doc.setPlainText(body);
        p->docs()->setContent(item->id, &doc);
        return item;
    };
    const QString query = QStringLiteral("saffron quay");
    const QString line = query + QStringLiteral(" here.\n");
    auto *one = add(QStringLiteral("Harbor"), line + line + QStringLiteral("saffron and the quay apart."));
    auto *two = add(QStringLiteral("Arrival"), query + QStringLiteral(" once"));
    settle(300);
    auto *popup = field->completer()->popup();
    auto count = [&] { return field->completer()->model()->rowCount(); };
    field->setFocus();
    QTest::keyClicks(field, QStringLiteral("s"));
    settle(400);
    check(!popup->isVisible() && count() == 0 && !next->isVisible(), QStringLiteral("one letter: no list and no arrows"));
    QTest::keyClicks(field, query.mid(1));
    check(QTest::qWaitFor([&] { return popup->isVisible() && count() == 3; }, 3000) && prev->isVisible() && next->isVisible(),
          QStringLiteral("one heading and one entry per document (the words as one phrase), both arrows"), QString::number(count()));
    check(popup->sizeHintForRow(0) == popup->sizeHintForRow(1) && popup->sizeHintForRow(1) > 0,
          QStringLiteral("a heading is as tall as an entry (the popup is sized from its first row)"),
          QStringLiteral("%1 / %2").arg(popup->sizeHintForRow(0)).arg(popup->sizeHintForRow(1)));
    const QModelIndex first = popup->model()->index(1, 0);
    check(first.data().toString() == QLatin1String("Harbor") && first.data(Qt::ToolTipRole).toString().contains(query),
          QStringLiteral("an entry shows the title; the words around the match are in its tooltip"), first.data().toString());
    if (!first.isValid() || !popup->isVisible()) {
        field->clear();
        return;
    }
    QTest::mouseClick(popup->viewport(), Qt::LeftButton, Qt::NoModifier, popup->visualRect(first).center());
    auto selected = [&](BinderItem *item, int pos) {
        auto *pane = paneOf(w);
        auto *e = pane ? pane->currentEditor() : nullptr;
        return e && e->item() == item && e->textCursor().selectionStart() == pos && e->textCursor().selectedText() == query
               && e->hasCurrentHit() && field->text() == query && !popup->isVisible();
    };
    check(QTest::qWaitFor([&] { return selected(one, 0); }, 3000), QStringLiteral("a click opens the document at its first match and keeps the phrase"));
    next->trigger();
    check(QTest::qWaitFor([&] { return selected(one, int(line.size())); }, 3000), QStringLiteral("Next: the next match in the same document"));
    next->trigger();
    check(QTest::qWaitFor([&] { return selected(two, 0); }, 3000), QStringLiteral("Next after the document's last match: the next document"));
    next->trigger();
    check(QTest::qWaitFor([&] { return selected(one, 0); }, 3000), QStringLiteral("Next after the last document: the first match of the first one"));
    prev->trigger();
    check(QTest::qWaitFor([&] { return selected(two, 0); }, 3000), QStringLiteral("Previous from the first match: back to the last document"));
    prev->trigger();
    check(QTest::qWaitFor([&] { return selected(one, int(line.size())); }, 3000),
          QStringLiteral("Previous from a document's first match: the previous document at its last match"));
    if (selected(one, int(line.size())))
        paneOf(w)->currentEditor()->insertPlainText(QStringLiteral("replaced"));
    settle(400);
    check(count() == 3 && !popup->isVisible() && next->isVisible(), QStringLiteral("editing updates the entries without opening the list"));
    QTest::mouseClick(field, Qt::LeftButton);
    check(QTest::qWaitFor([&] { return popup->isVisible() && count() == 3; }, 3000), QStringLiteral("a click into the field drops the list down again"));
    field->selectAll();
    QTest::keyClicks(field, QStringLiteral("quay once"));
    check(QTest::qWaitFor([&] { return count() == 2 && popup->isVisible(); }, 3000) && !prev->isVisible() && !next->isVisible(),
          QStringLiteral("one entry with one match: no arrows"));
    QTest::keyClick(popup, Qt::Key_Escape);
    settle(250);
    for (auto *button : field->findChildren<QToolButton *>())
        if (button->isVisible() && button->defaultAction() != prev && button->defaultAction() != next) {
            QTest::mouseClick(button, Qt::LeftButton);
            break;
        }
    settle(500);
    check(field->text().isEmpty() && count() == 0 && !popup->isVisible() && !next->isVisible() && !prev->isVisible(),
          QStringLiteral("the X empties the field and the list and hides the arrows"));
    field->clear();
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0108bTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0108bTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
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

    firstStartWindow();
    copyId(tmp.path());

    QString err;
    auto proj = Project::create(tmp.path() + QStringLiteral("/main"), QStringLiteral("Run Suite"), &err);
    check(proj != nullptr, QStringLiteral("(the project is made)"), err);
    if (!proj)
        return failures;
    proj->save(&err);
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1280, 860);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(the project is open)"));
    settle(400);

    importInWorker(w, tmp.path());
    autoMapKeeps(w);
    binderUndo(w);
    combinedNote(w);
    settingsSearch(w);
    openDocumentKept(w);
    quickFindings(w);
    emptyFormatBar(w);
    uninstallOwn(w, tmp.path());

    std::printf("%d failure(s)\n", failures);
    return failures;
}
