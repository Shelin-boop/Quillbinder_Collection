// The personal dictionary ("Add to Dictionary") of several project windows, and names that look alike
// (qb_v1000b_tests.exe <shots>; exit code = number of failed checks):
//   - a word added in one window stays when another window adds one of its own, and both windows know both words
//   - many windows adding at the same time lose no word; one that removes a word removes only that one
//   - a list that cannot be written now is written later
//   - the apostrophe straight or curly, an umlaut stored in two ways, capitals: one word
// A second window is a process of its own, as in the program: this program started again with --window.
#include "core/Paths.h"
#include "ui/AppSettings.h"
#include "ui/OptionsDialog.h"
#include "ui/SpellChecker.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QLockFile>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <cstdio>
#include <vector>

using namespace qb;

// (proof only, Windows 0.109.2: the program before the fix has no removePersonalWords; this removes the words as the
// program's word list did then, by setting the whole list without them. The fix commit brings back Linux's suite as it is.)
static void removeWordsBefore(SpellChecker &c, const QStringList &words)
{
    QStringList all = c.personalWords();
    for (const QString &w : words)
        all.removeAll(w);
    c.setPersonalWords(all);
}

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

static QString listFile() { return dataDir() + QStringLiteral("/personal-dictionary.txt"); }
static QStringList listed()
{
    QFile f(listFile());
    if (!f.open(QIODevice::ReadOnly))
        return {QStringLiteral("(not readable)")};
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

// another project window: it starts (and reads the list) and then adds or removes the words
static bool otherWindow(const QString &what, const QStringList &words)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(QCoreApplication::applicationFilePath(), QStringList{QStringLiteral("--window"), what} + words);
    return p.waitForFinished(30000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
static int runAsWindow(const QStringList &args)
{
    SpellChecker &c = SpellChecker::instance();
    c.setLanguage(QStringLiteral("en_US"));
    const QStringList words = args.mid(3);
    if (args.value(2) == QLatin1String("remove"))
        removeWordsBefore(c, words);
    const bool late = args.value(2) == QLatin1String("add-late"); // (nothing can be written until just before it is closed)
    if (late)
        qputenv("QB_TEST_WRITE_FAILS", "28|No space left on device|personal-dictionary.txt");
    if (args.value(2).startsWith(QLatin1String("add")))
        for (const QString &w : words)
            c.addToPersonal(w);
    if (late)
        qunsetenv("QB_TEST_WRITE_FAILS");
    QTimer::singleShot(0, qApp, &QCoreApplication::quit); // (closed as the program is: what is not saved yet is saved then)
    return QCoreApplication::exec();
}
// the writer comes back to this window from another one
static void activate() { emit qGuiApp->applicationStateChanged(Qt::ApplicationActive); }

static bool marked(const QTextDocument &d, int line)
{
    for (const QTextLayout::FormatRange &r : d.findBlockByNumber(line).layout()->formats())
        if (r.format.underlineStyle() != QTextCharFormat::NoUnderline)
            return true;
    return false;
}

static void windowsTests()
{
    std::printf("== two project windows\n");
    SpellChecker &c = SpellChecker::instance();
    QTextDocument d;
    d.setPlainText(QStringLiteral("Kayelqx\nMirabethqx\nTorvaldqx"));
    SpellChecker::attach(&d);
    SpellChecker::setEnabled(true);
    SpellChecker::rehighlightAll();
    check(marked(d, 0) && marked(d, 1) && marked(d, 2), QStringLiteral("three names that no dictionary has are marked"));

    c.addToPersonal(QStringLiteral("Kayelqx"));
    check(!marked(d, 0) && marked(d, 1) && listed() == QStringList{QStringLiteral("Kayelqx")}, QStringLiteral("a name added here is no longer marked here, and is in the list"));
    check(otherWindow(QStringLiteral("add"), {QStringLiteral("Mirabethqx")}), QStringLiteral("(another window adds a name)"));
    activate();
    check(!marked(d, 1) && marked(d, 2), QStringLiteral("back in this window, the name added in the other one is no longer marked"));
    // the fault as it was reported: the other window's name, then one of this window's own
    otherWindow(QStringLiteral("add"), {QStringLiteral("Sefarinqx")});
    c.addToPersonal(QStringLiteral("Torvaldqx"));
    const QStringList all = listed();
    check(all.contains(QLatin1String("Kayelqx")) && all.contains(QLatin1String("Mirabethqx")) && all.contains(QLatin1String("Sefarinqx")) && all.contains(QLatin1String("Torvaldqx")),
          QStringLiteral("a name added in another window stays in the list when this window adds one"), all.join(QLatin1Char(' ')));
    check(c.isCorrect(QStringLiteral("Sefarinqx")), QStringLiteral("... and this window knows it at once"));

    otherWindow(QStringLiteral("remove"), {QStringLiteral("Mirabethqx")});
    activate();
    check(marked(d, 1) && !marked(d, 0) && !c.personalWords().contains(QLatin1String("Mirabethqx")), QStringLiteral("a name removed in another window is marked here again, the others are not"));
    c.addToPersonal(QStringLiteral("Ysoldeqx"));
    check(!listed().contains(QLatin1String("Mirabethqx")), QStringLiteral("... and does not come back when this window adds one"), listed().join(QLatin1Char(' ')));
}

static void manyWindowsTests()
{
    std::printf("== many windows at the same time\n");
    const QStringList before = listed();
    std::vector<std::unique_ptr<QProcess>> windows;
    QStringList expected = before;
    for (int i = 0; i < 6; ++i) {
        QStringList args{QStringLiteral("--window"), QStringLiteral("add")};
        for (int k = 0; k < 15; ++k)
            args << QStringLiteral("name%1x%2").arg(QChar(ushort('a' + i))).arg(QChar(ushort('a' + k)));
        expected << args.mid(2);
        windows.push_back(std::make_unique<QProcess>());
        windows.back()->setProcessChannelMode(QProcess::ForwardedChannels);
        windows.back()->start(QCoreApplication::applicationFilePath(), args);
    }
    bool ended = true;
    for (auto &w : windows)
        ended = w->waitForFinished(60000) && w->exitStatus() == QProcess::NormalExit && w->exitCode() == 0 && ended;
    QStringList now = listed(), missing;
    for (const QString &w : std::as_const(expected))
        if (!now.contains(w))
            missing << w;
    check(ended && missing.isEmpty() && now.size() == expected.size(), QStringLiteral("six windows add 15 names each at the same time: all %1 are in the list").arg(expected.size()),
          QStringLiteral("%1 in the list, missing: %2").arg(now.size()).arg(missing.join(QLatin1Char(' '))));
    check(!QFile::exists(listFile() + QLatin1String(".lock")), QStringLiteral("no lock file stays behind"));
}

static void dialogTests()
{
    std::printf("== File > Options > Corrections > Spelling > View Personal Word List...\n");
    SpellChecker &c = SpellChecker::instance();
    c.addToPersonal(QStringLiteral("Quillwortqx"));
    otherWindow(QStringLiteral("add"), {QStringLiteral("Earlierqx")});
    OptionsDialog od(nullptr, 0);
    auto *open = od.findChild<QPushButton *>(QStringLiteral("optPersonalWords"));
    check(open, QStringLiteral("(the button is there)"));
    if (!open)
        return;
    bool showed = false, removed = false;
    QTimer::singleShot(0, &od, [&] {
        auto *dlg = od.findChild<QDialog *>(QStringLiteral("personalWordsDialog"));
        auto *list = dlg ? dlg->findChild<QListWidget *>() : nullptr;
        if (!list)
            return;
        showed = !list->findItems(QStringLiteral("Earlierqx"), Qt::MatchExactly).isEmpty();
        dlg->grab().save(outDir + QStringLiteral("/personal-word-list.png"));
        // while the window is open, another one adds a name, and this program becomes active again
        otherWindow(QStringLiteral("add"), {QStringLiteral("Meanwhileqx")});
        activate();
        const QList<QListWidgetItem *> own = list->findItems(QStringLiteral("Quillwortqx"), Qt::MatchExactly);
        if (own.size() == 1) {
            list->setCurrentItem(own.first());
            for (QPushButton *b : dlg->findChildren<QPushButton *>())
                if (b->text() == QLatin1String("Remove"))
                    b->click();
            removed = list->findItems(QStringLiteral("Quillwortqx"), Qt::MatchExactly).isEmpty();
        }
        dlg->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    open->click();
    const QStringList now = listed();
    check(showed, QStringLiteral("the list shows a name added in another window"));
    check(removed && !now.contains(QLatin1String("Quillwortqx")) && !c.isCorrect(QStringLiteral("Quillwortqx")), QStringLiteral("a name removed there is gone and counts as a mistake again"));
    check(now.contains(QLatin1String("Meanwhileqx")) && now.contains(QLatin1String("Earlierqx")) && now.contains(QLatin1String("Kayelqx")),
          QStringLiteral("a name added in another window while the list was open stays"), now.join(QLatin1Char(' ')).left(400));
}

static void notWritableTests()
{
    std::printf("== a list that cannot be written now\n");
    SpellChecker &c = SpellChecker::instance();
    qputenv("QB_TEST_WRITE_FAILS", "28|No space left on device|personal-dictionary.txt");
    c.addToPersonal(QStringLiteral("Laterqx"));
    check(c.isCorrect(QStringLiteral("Laterqx")) && !listed().contains(QLatin1String("Laterqx")), QStringLiteral("the disk is full: the name counts in this window, the list is as it was"));
    qunsetenv("QB_TEST_WRITE_FAILS");
    otherWindow(QStringLiteral("add"), {QStringLiteral("Betweenqx")});
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive); // (the writer leaves the window)
    check(listed().contains(QLatin1String("Laterqx")) && listed().contains(QLatin1String("Betweenqx")), QStringLiteral("it is saved as soon as that works again, beside the other window's"));
    check(c.isCorrect(QStringLiteral("Laterqx")) && c.isCorrect(QStringLiteral("Betweenqx")), QStringLiteral("... and both count here"));
    {
        QLockFile busy(listFile() + QLatin1String(".lock"));
        check(busy.tryLock(5000), QStringLiteral("(another window is writing the list, and does not end)"));
        c.addToPersonal(QStringLiteral("Waitingqx"));
        check(c.isCorrect(QStringLiteral("Waitingqx")) && !listed().contains(QLatin1String("Waitingqx")), QStringLiteral("while another window writes, a name counts here and nothing is written between"));
    }
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
    check(listed().contains(QLatin1String("Waitingqx")), QStringLiteral("... and it is saved once the other one is done"));
    check(otherWindow(QStringLiteral("add-late"), {QStringLiteral("Closingqx")}) && listed().contains(QLatin1String("Closingqx")),
          QStringLiteral("... at the latest when the program is closed"));
    // the file is gone (removed by hand): the names in use come back with the next one
    QFile::remove(listFile());
    activate();
    check(c.isCorrect(QStringLiteral("Laterqx")), QStringLiteral("the file is gone: the names still count in this window"));
    c.addToPersonal(QStringLiteral("Afterqx"));
    check(listed().contains(QLatin1String("Laterqx")) && listed().contains(QLatin1String("Afterqx")), QStringLiteral("... and are in the list again with the next one"));
}

// one word in the ways it can be stored, with this dictionary (`name`: another one for each, as Ignore lasts for the whole run)
static void formsTests(const QString &dictionary, const QString &name)
{
    std::printf("== names that look alike (%s)\n", qPrintable(dictionary));
    SpellChecker &c = SpellChecker::instance();
    if (!c.setLanguage(dictionary)) {
        check(false, QStringLiteral("(the dictionary %1 is there)").arg(dictionary));
        return;
    }
    const QString curly = name + QStringLiteral("\u2019s"), straight = name + QStringLiteral("'s");
    const QString one = QStringLiteral("J\u00F6rgundq"), two = QStringLiteral("Jo\u0308rgundq");
    QTextDocument d;
    d.setPlainText(QStringList{curly, straight, one, two, name.toUpper(), name, name.toLower()}.join(QLatin1Char('\n')));
    SpellChecker::attach(&d);
    SpellChecker::rehighlightAll();
    bool all = true;
    for (int i = 0; i < d.blockCount(); ++i)
        all = all && marked(d, i);
    check(all, QStringLiteral("all are marked at first"));
    c.addToPersonal(curly);
    check(!marked(d, 0) && !marked(d, 1), QStringLiteral("added with a curly apostrophe: known with a straight one too"));
    check(marked(d, 5), QStringLiteral("... the name without its ending is a word of its own"));
    removeWordsBefore(c, {curly});
    check(marked(d, 0) && marked(d, 1), QStringLiteral("removed: both marked again"));
    c.addToPersonal(straight);
    check(!marked(d, 0) && !marked(d, 1), QStringLiteral("added with a straight apostrophe: known with a curly one too"));
    c.addToPersonal(two);
    check(!marked(d, 2) && !marked(d, 3), QStringLiteral("an umlaut stored as two characters: known stored as one too"));
    removeWordsBefore(c, {two});
    c.addToPersonal(one);
    check(!marked(d, 2) && !marked(d, 3), QStringLiteral("an umlaut stored as one character: known stored as two too"));
    c.addToPersonal(name);
    check(!marked(d, 5) && !marked(d, 4), QStringLiteral("a name in capitals is known as soon as the name is added"));
    check(marked(d, 6), QStringLiteral("... written small it is still a mistake"));
    removeWordsBefore(c, {straight, one, name});
    bool again = true;
    for (int i = 0; i < d.blockCount(); ++i)
        again = again && marked(d, i);
    check(again, QStringLiteral("all removed: all marked again"));
    c.ignore(curly);
    check(!marked(d, 0) && !marked(d, 1) && marked(d, 2) && !listed().contains(curly), QStringLiteral("Ignore covers both apostrophes too and adds nothing to the list"));
}

static void menuTests()
{
    std::printf("== the right-click menu\n");
    SpellChecker::instance().setLanguage(QStringLiteral("en_US"));
    TextEditor e;
    e.resize(500, 300);
    QTextDocument *d = e.document();
    d->setPlainText(QStringLiteral("Vanterqx walked home."));
    SpellChecker::attach(d);
    SpellChecker::rehighlightAll();
    e.show();
    QTest::qWait(100);
    QTextCursor c(d);
    c.setPosition(3);
    e.setTextCursor(c);
    const QPoint at = e.cursorRect(c).center();
    QContextMenuEvent ev(QContextMenuEvent::Mouse, at, e.viewport()->mapToGlobal(at));
    QApplication::sendEvent(e.viewport(), &ev);
    QTest::qWait(100);
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QAction *add = nullptr;
    if (menu)
        for (QAction *a : menu->actions())
            if (a->text() == QLatin1String("Add \"Vanterqx\" to Dictionary"))
                add = a;
    check(add && marked(*d, 0), QStringLiteral("a marked name offers Add to Dictionary"));
    if (add)
        add->trigger();
    if (menu)
        menu->close();
    check(!marked(*d, 0) && listed().contains(QLatin1String("Vanterqx")), QStringLiteral("... which adds it"));
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    const bool asWindow = argc > 2 && qstrcmp(argv[1], "--window") == 0; // (with the folders of the test that started it)
    QTemporaryDir home;
    if (!asWindow) {
        qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("QB_KEYBOARD_LAYOUT", "us");
        qputenv("QB_NO_DIALOGS", "1");
    }
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV1000bTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV1000bTest"));
    QApplication app(argc, argv);
    if (asWindow)
        return runAsWindow(app.arguments());
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    // a small German dictionary in the encoding the usual ones have (ISO 8859-1): the letters pass through it
    writeFile(dataDir() + QStringLiteral("/dictionaries/de_QB.aff"), "SET ISO8859-1\nWORDCHARS '\n");
    writeFile(dataDir() + QStringLiteral("/dictionaries/de_QB.dic"), "3\nHaus\nsch\xF6n\nM\xFChle\n");
    check(SpellChecker::instance().setLanguage(QStringLiteral("en_US")), QStringLiteral("(the American English dictionary is there)"));
    windowsTests();
    manyWindowsTests();
    dialogTests();
    notWritableTests();
    formsTests(QStringLiteral("en_US"), QStringLiteral("Zyrel"));
    formsTests(QStringLiteral("de_QB"), QStringLiteral("Vyrel"));
    check(SpellChecker::instance().isCorrect(QStringLiteral("scho\u0308n")) && !SpellChecker::instance().isCorrect(QStringLiteral("scho\u0308m")),
          QStringLiteral("a word of the dictionary is known, too, when its umlaut is stored as two characters"));
    menuTests();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
