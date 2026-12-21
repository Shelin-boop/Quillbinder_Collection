// The changes of Linux 0.109.2, on Windows 0.109.1 (qb_v0109b_tests.exe <shots>; exit code = number of failed checks):
//   - the quick search as the writer chose it on 2026-12-21: the typed text is one phrase ("old house" finds no "the house was
//     old"), one entry per document; Down and Up leave the typed text in the field; the arrows inside the field (shown while
//     there is more than one match to go to) step from match to match in the open document, then on to the next document of
//     the list at its first match, and around from the end to the start (Previous the same way back, into a document at its
//     last match); a document found by its title or synopsis alone is opened by one press and left by the next; while more is
//     typed the old list and the marks stay until the new list is there; the X empties the field and the list and takes the
//     marks and the arrows away
//   - the daily writing history (as Windows 0.109.0): the first change of a day counts, and a computer that starts the day on
//     a project that has today's totals from another computer goes on from them instead of overwriting them with zero
//   - Import and Split (as Windows 0.109.0): a separator at the end of the file, followed only by empty lines, makes no empty
//     last document
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/Search.h"
#include "import/FileImporter.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCompleter>
#include <QDate>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QLineEdit>
#include <QScrollBar>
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

// the editor that shows a text with `needle`
static TextEditor *editorShowing(MainWindow &w, const QString &needle)
{
    for (EditorPane *ep : w.findChildren<EditorPane *>())
        if (ep->isVisible())
            for (TextEditor *e : ep->findChildren<TextEditor *>())
                if (e->isVisible() && e->toPlainText().contains(needle))
                    return e;
    return nullptr;
}

// the findings the list shows (the rows that can be chosen), by their titles
static QStringList findings(QCompleter *c)
{
    QStringList out;
    for (int i = 0; c && i < c->model()->rowCount(); ++i) {
        const QModelIndex idx = c->model()->index(i, 0);
        if (idx.flags() & Qt::ItemIsSelectable)
            out << idx.data().toString();
    }
    return out;
}

// the button inside the field that shows `action`
static QToolButton *buttonOf(QLineEdit *field, const QAction *action)
{
    for (QToolButton *b : field->findChildren<QToolButton *>())
        if (action && b->defaultAction() == action)
            return b;
    return nullptr;
}

static QString selectedTitle(MainWindow &w)
{
    BinderPanel *binder = w.findChild<BinderPanel *>();
    const QList<BinderItem *> sel = binder ? binder->selectedItems() : QList<BinderItem *>();
    return sel.size() == 1 ? sel.first()->title : QString();
}

static const QString kA = QStringLiteral("They came to the old house at dusk. The Old House was dark at dusk. Later the old house burned.");
static const QString kB = QStringLiteral("The house was old and its roof was gone.");
static const QString kC = QStringLiteral("Far away an old house stands by the sea.");

// ---------------------------------------------------------------- the quick search

static void quickSearch(MainWindow &w)
{
    std::printf("== the quick search: one phrase, the field keeps the typed text, the arrows go from match to match\n");
    auto *quick = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    QCompleter *comp = quick ? quick->completer() : nullptr;
    QAction *prev = quick ? quick->findChild<QAction *>(QStringLiteral("quickSearchPrev")) : nullptr;
    QAction *next = quick ? quick->findChild<QAction *>(QStringLiteral("quickSearchNext")) : nullptr;
    if (!prev && quick)
        for (QAction *a : quick->actions())
            if (a->objectName() == QLatin1String("quickSearchPrev"))
                prev = a;
            else if (a->objectName() == QLatin1String("quickSearchNext"))
                next = a;
    check(quick && comp && prev && next, QStringLiteral("(the field with its list and its two arrows)"));
    if (!quick || !comp || !prev || !next)
        return;
    QToolButton *prevBtn = buttonOf(quick, prev), *nextBtn = buttonOf(quick, next);
    check(prevBtn && nextBtn && !prevBtn->isVisible() && !nextBtn->isVisible(), QStringLiteral("no arrows while the field is empty"));
    QAbstractItemView *pop = comp->popup();

    // one phrase: "old house" finds "old house" (any case, also in "old housekeeper"), not "the house was old"
    quick->setFocus();
    QTest::keyClicks(quick, QStringLiteral("old house"));
    const QStringList want = {QStringLiteral("The Old House"), QStringLiteral("Keeper"), QStringLiteral("Dusk"), QStringLiteral("Sea")};
    check(waitFor([&] { return pop->isVisible() && findings(comp) == want; }, 3000),
          QStringLiteral("the typed text is one phrase: the title, the synopsis (\"old housekeeper\") and two texts, one entry each; "
                         "\"The house was old\" is not listed"),
          findings(comp).join(QLatin1String(", ")));
    check(prevBtn && nextBtn && prevBtn->isVisible() && nextBtn->isVisible(), QStringLiteral("the arrows show: there is more than one finding"));
    // where they are: inside the field at its right end, the X before them (Qt keeps the X leftmost of the buttons), then
    // previous and next
    QToolButton *xBtn = nullptr;
    if (QAction *clear = quick->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction")))
        xBtn = buttonOf(quick, clear);
    check(prevBtn && nextBtn && xBtn && xBtn->geometry().right() <= prevBtn->geometry().left() + 1
              && prevBtn->geometry().right() <= nextBtn->geometry().left() + 1 && quick->rect().contains(nextBtn->geometry())
              && nextBtn->geometry().right() >= quick->width() - 12,
          QStringLiteral("the arrows are inside the field at its right end: the X, previous, next"),
          QStringLiteral("prev %1, next %2, X %3").arg(prevBtn ? prevBtn->x() : -1).arg(nextBtn ? nextBtn->x() : -1).arg(xBtn ? xBtn->x() : -1));
    shot(&w, QStringLiteral("qs-list"));
    shot(quick, QStringLiteral("qs-field"));
    shot(pop, QStringLiteral("qs-popup"));
    check(pop->verticalScrollBar()->maximum() == 0 && pop->height() >= pop->sizeHintForRow(1) * pop->model()->rowCount(),
          QStringLiteral("the list is as tall as its seven rows (its headings are as high as a finding; about five showed before)"),
          QStringLiteral("height %1, row %2, rows %3").arg(pop->height()).arg(pop->sizeHintForRow(1)).arg(pop->model()->rowCount()));

    // Down and Up: the field keeps what was typed (never a title)
    QTest::keyClick(pop, Qt::Key_Down);
    settle(80);
    const QString afterDown = quick->text();
    QTest::keyClick(pop, Qt::Key_Down);
    settle(80);
    const QString afterDown2 = quick->text();
    QTest::keyClick(pop, Qt::Key_Up);
    QTest::keyClick(pop, Qt::Key_Up);
    settle(80);
    check(afterDown == QLatin1String("old house") && afterDown2 == QLatin1String("old house") && quick->text() == QLatin1String("old house"),
          QStringLiteral("Down and Up skip the headings and the field keeps showing what was typed"),
          afterDown + QLatin1String(" / ") + afterDown2 + QLatin1String(" / ") + quick->text());

    // a click on "Dusk": its document opens, every match is marked and the first one is selected
    QModelIndex dusk;
    for (int i = 0; i < pop->model()->rowCount(); ++i)
        if (pop->model()->index(i, 0).data().toString() == QLatin1String("Dusk"))
            dusk = pop->model()->index(i, 0);
    if (!pop->isVisible())
        quick->completer()->complete();
    settle(100);
    const QPoint at = pop->visualRect(dusk).center();
    QTest::mouseClick(pop->viewport(), Qt::LeftButton, {}, at);
    settle(500);
    w.activateWindow();
    settle(200);
    TextEditor *a = editorShowing(w, QStringLiteral("came to the old house"));
    const int m1 = int(kA.indexOf(QLatin1String("old house"))), m2 = int(kA.indexOf(QLatin1String("Old House"))),
              m3 = int(kA.lastIndexOf(QLatin1String("old house")));
    auto selAt = [&](TextEditor *e) { return e ? e->textCursor().selectionStart() : -1; };
    check(selectedTitle(w) == QLatin1String("Dusk") && a && a->searchMatchCount() == 3 && selAt(a) == m1
              && a->textCursor().selectedText().compare(QLatin1String("old house"), Qt::CaseInsensitive) == 0,
          QStringLiteral("a click opens the document, selects it in the binder, marks all three matches and selects the first"),
          QStringLiteral("binder '%1', matches %2, at %3").arg(selectedTitle(w)).arg(a ? a->searchMatchCount() : -1).arg(selAt(a)));
    check(quick->text() == QLatin1String("old house") && !pop->isVisible(), QStringLiteral("the list folds up, the field keeps the text"),
          quick->text());
    shot(&w, QStringLiteral("qs-opened"));

    auto press = [&](QToolButton *b) {
        QTest::mouseClick(b, Qt::LeftButton, {}, b->rect().center());
        settle(250);
    };
    // Next: from match to match in the document ...
    press(nextBtn);
    const int s2 = selAt(a);
    press(nextBtn);
    const int s3 = selAt(a);
    check(s2 == m2 && s3 == m3 && selectedTitle(w) == QLatin1String("Dusk"),
          QStringLiteral("Next goes to the second and the third match inside the open document"),
          QStringLiteral("%1 %2 (want %3 %4)").arg(s2).arg(s3).arg(m2).arg(m3));
    shot(&w, QStringLiteral("qs-next-in-document"));
    // ... then to the next document of the list at its first match
    press(nextBtn);
    TextEditor *c = editorShowing(w, QStringLiteral("stands by the sea"));
    check(selectedTitle(w) == QLatin1String("Sea") && c && selAt(c) == int(kC.indexOf(QLatin1String("old house"))),
          QStringLiteral("after the last match Next opens the next document of the list at its first match"), selectedTitle(w));
    // after the last match of the last document: around to the first entry (found by its title: opened by one press)
    press(nextBtn);
    check(selectedTitle(w) == QLatin1String("The Old House") && w.statusNote().contains(QLatin1String("first match")),
          QStringLiteral("after the last match of the last document Next goes around to the first document (the status bar says so)"),
          selectedTitle(w) + QLatin1String(" / ") + w.statusNote());
    press(nextBtn);
    check(selectedTitle(w) == QLatin1String("Keeper"), QStringLiteral("a document found by its title alone is left by the next press"),
          selectedTitle(w));
    press(nextBtn);
    a = editorShowing(w, QStringLiteral("came to the old house"));
    check(selectedTitle(w) == QLatin1String("Dusk") && selAt(a) == m1,
          QStringLiteral("... and one found by its synopsis too: Next opens the next one at its first match"), selectedTitle(w));
    // Previous: the other way, into a document at its last match
    press(prevBtn);
    check(selectedTitle(w) == QLatin1String("Keeper"), QStringLiteral("Previous from the first match goes to the document before"),
          selectedTitle(w));
    press(prevBtn);
    press(prevBtn);
    c = editorShowing(w, QStringLiteral("stands by the sea"));
    check(selectedTitle(w) == QLatin1String("Sea") && c && selAt(c) == int(kC.indexOf(QLatin1String("old house"))),
          QStringLiteral("Previous goes around from the first document to the last one"), selectedTitle(w));
    press(prevBtn);
    a = editorShowing(w, QStringLiteral("came to the old house"));
    check(selectedTitle(w) == QLatin1String("Dusk") && selAt(a) == m3,
          QStringLiteral("Previous opens the document before at its last match"), QStringLiteral("at %1 (want %2)").arg(selAt(a)).arg(m3));
    press(prevBtn);
    check(selAt(a) == m2, QStringLiteral("... and goes back match by match"), QString::number(selAt(a)));
    check(quick->text() == QLatin1String("old house") && !pop->isVisible(),
          QStringLiteral("the arrows leave the field's text as it is and drop no list down"), quick->text());

    // typing more: the old list and the marks stay until the new list is there
    const QStringList before = findings(comp);
    quick->setFocus();
    quick->end(false);
    QTest::keyClicks(quick, QStringLiteral(" at"));
    const bool oldListKept = findings(comp) == before;
    const bool marksKept = a && a->searchMatchCount() == 3;
    check(oldListKept && marksKept, QStringLiteral("while more is typed the old list and the marks in the editor stay"),
          QStringLiteral("list %1, marks %2").arg(findings(comp).join(QLatin1String(", "))).arg(a ? a->searchMatchCount() : -1));
    check(waitFor([&] { return findings(comp) == QStringList{QStringLiteral("Dusk")}; }, 2000),
          QStringLiteral("... then the new list comes (\"old house at\": one document)"), findings(comp).join(QLatin1String(", ")));
    check(nextBtn->isHidden() && prevBtn->isHidden(), QStringLiteral("one document with one match: no arrows"));
    if (pop->isVisible())
        QTest::keyClick(pop, Qt::Key_Escape);
    settle(100);
    // one document with two matches: the arrows are there
    quick->setFocus();
    quick->selectAll();
    QTest::keyClicks(quick, QStringLiteral("at dusk"));
    check(waitFor([&] { return findings(comp) == QStringList{QStringLiteral("Dusk")} && nextBtn->isVisible(); }, 2000),
          QStringLiteral("one document with two matches: the arrows show"),
          quick->text() + QLatin1String(": ") + findings(comp).join(QLatin1String(", ")));
    if (pop->isVisible())
        QTest::keyClick(pop, Qt::Key_Escape);
    settle(100);
    // with less than two letters there is no list and there are no arrows
    quick->selectAll();
    QTest::keyClicks(quick, QStringLiteral("o"));
    check(waitFor([&] { return comp->model()->rowCount() == 0; }, 2000) && nextBtn->isHidden(),
          QStringLiteral("one letter: no list and no arrows"));

    // the X: the field and the list empty, the marks and the arrows go
    quick->selectAll();
    QTest::keyClicks(quick, QStringLiteral("old house"));
    waitFor([&] { return findings(comp).size() == 4; }, 2000);
    if (pop->isVisible())
        QTest::keyClick(pop, Qt::Key_Escape);
    press(nextBtn); // (marked again: Dusk is still open and the cursor at its second match)
    a = editorShowing(w, QStringLiteral("came to the old house"));
    const int marked = a ? a->searchMatchCount() : -1;
    if (xBtn)
        QTest::mouseClick(xBtn, Qt::LeftButton, {}, xBtn->rect().center());
    settle(400);
    a = editorShowing(w, QStringLiteral("came to the old house"));
    check(marked == 3 && quick->text().isEmpty() && comp->model()->rowCount() == 0 && !pop->isVisible() && nextBtn->isHidden()
              && prevBtn->isHidden() && a && a->searchMatchCount() == 0,
          QStringLiteral("the X empties the field and the list, and removes the marks and the arrows"),
          QStringLiteral("marked before %1, text '%2', rows %3, arrows %4, marks %5")
              .arg(marked).arg(quick->text()).arg(comp->model()->rowCount()).arg(int(nextBtn->isVisible())).arg(a ? a->searchMatchCount() : -1));
    shot(&w, QStringLiteral("qs-cleared"));
}

// ---------------------------------------------------------------- the daily writing history

static void addWords(Project *p, BinderItem *it, const QString &words)
{
    QTextCursor c(p->docs()->text(it->id));
    c.movePosition(QTextCursor::End);
    c.insertText(QLatin1Char(' ') + words);
    p->docs()->flushCounts();
}

static void writingHistory(Project *p)
{
    std::printf("== the daily writing history\n");
    BinderItem *doc = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Diary"));
    p->docs()->text(doc->id)->setPlainText(QStringLiteral("one two three four five six seven eight nine ten"));
    p->docs()->flushCounts();
    const QDate today = QDate::currentDate();
    auto todays = [&]() { return !p->history.isEmpty() && p->history.last().date == today ? p->history.last() : WritingDay{}; };

    // a new day (the baseline of yesterday): the first change counts
    p->uiState[QStringLiteral("dayStartDate")] = today.addDays(-1);
    if (!p->history.isEmpty() && p->history.last().date == today)
        p->history.removeLast();
    addWords(p, doc, QStringLiteral("eleven twelve"));
    check(todays().draftWords == 2, QStringLiteral("the first change of a day counts (2 words written)"),
          QString::number(todays().draftWords));
    addWords(p, doc, QStringLiteral("thirteen"));
    check(todays().draftWords == 3, QStringLiteral("... and the next ones are added to it"), QString::number(todays().draftWords));

    // a second computer on the same day: the project has today's totals (5 words), this computer has no baseline of its own
    WritingDay other;
    other.date = today;
    other.draftWords = 5;
    other.draftChars = 30;
    p->history.last() = other;
    p->uiState.remove(QStringLiteral("dayStartDate"));
    p->uiState.remove(QStringLiteral("dayStartDraft"));
    p->uiState.remove(QStringLiteral("dayStartTotal"));
    p->uiState.remove(QStringLiteral("dayStartDraftChars"));
    p->uiState.remove(QStringLiteral("dayStartTotalChars"));
    addWords(p, doc, QStringLiteral("fourteen"));
    const WritingDay t = todays();
    check(t.draftWords == 6 && t.otherWords == 0 && t.draftChars > 30,
          QStringLiteral("another computer goes on from the day's saved totals (5 + 1 words), it does not start them at zero"),
          QStringLiteral("%1 words, %2 other, %3 characters").arg(t.draftWords).arg(t.otherWords).arg(t.draftChars));
}

// ---------------------------------------------------------------- Import and Split

static void importSplit(Project *p, const QString &work)
{
    std::printf("== Import and Split: no empty last document\n");
    auto write = [&](const QString &name, const QByteArray &text) {
        QFile f(work + QLatin1Char('/') + name);
        f.open(QIODevice::WriteOnly);
        f.write(text);
        f.close();
        return f.fileName();
    };
    QString err;
    const QString a = write(QStringLiteral("parts.txt"), "First part.\n***\nSecond part.\n***\n\n\n");
    const auto items = importer::importAndSplit(p, a, QStringLiteral("***"), false, p->draft(), -1, &err);
    QStringList texts;
    for (BinderItem *it : items)
        texts << p->docs()->plainText(it->id).trimmed();
    check(items.size() == 2 && texts == QStringList({QStringLiteral("First part."), QStringLiteral("Second part.")}),
          QStringLiteral("a separator at the end followed by empty lines makes no empty last document"),
          QStringLiteral("%1 documents: %2 %3").arg(items.size()).arg(texts.join(QLatin1String(" | ")), err));
    const QString b = write(QStringLiteral("blank.txt"), "One.\n\n\nTwo.\n\n\n\n\n");
    const auto byBlank = importer::importAndSplit(p, b, QString(), false, p->draft(), -1, &err);
    check(byBlank.size() == 2, QStringLiteral("... also when two empty lines are the separator"), QString::number(byBlank.size()));
    const QString c = write(QStringLiteral("tail.txt"), "One.\n***\nTwo.\n\n\n");
    const auto tail = importer::importAndSplit(p, c, QStringLiteral("***"), false, p->draft(), -1, &err);
    check(tail.size() == 2 && p->docs()->plainText(tail.last()->id).trimmed() == QLatin1String("Two."),
          QStringLiteral("a last part with text and empty lines after it stays a document"), QString::number(tail.size()));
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0109bTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0109bTest"));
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

    // the core of the phrase search, without a window
    {
        const QRegularExpression re = search::quickPattern(QStringLiteral("  old house "));
        check(search::countMatches(kA, re) == 3 && search::countMatches(kB, re) == 0 && search::countMatches(kA, re, 2) == 2
                  && search::countMatches(QStringLiteral("an old housekeeper"), re) == 1,
              QStringLiteral("the quick search's pattern: the typed text as one phrase, any case, also inside a longer word"));
    }

    QString err;
    auto proj = Project::create(tmp.path() + QStringLiteral("/main"), QStringLiteral("Phrase Suite"), &err);
    check(proj != nullptr, QStringLiteral("(the project is made)"), err);
    if (!proj)
        return failures;
    BinderModel *m = proj->model();
    BinderItem *title = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("The Old House"));
    proj->docs()->text(title->id)->setPlainText(QStringLiteral("Nothing of it here."));
    BinderItem *keeper = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Keeper"));
    keeper->synopsis = QStringLiteral("About an old housekeeper.");
    proj->docs()->text(keeper->id)->setPlainText(QStringLiteral("She kept the keys."));
    BinderItem *dusk = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Dusk"));
    proj->docs()->text(dusk->id)->setPlainText(kA);
    BinderItem *roof = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Roof"));
    proj->docs()->text(roof->id)->setPlainText(kB);
    BinderItem *sea = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Sea"));
    proj->docs()->text(sea->id)->setPlainText(kC);
    proj->save(&err);
    Project *p = proj.get();

    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1280, 860);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(the project is open)"));
    settle(400);

    quickSearch(w);
    writingHistory(p);
    importSplit(p, tmp.path());

    std::printf("%d failure(s)\n", failures);
    return failures;
}
