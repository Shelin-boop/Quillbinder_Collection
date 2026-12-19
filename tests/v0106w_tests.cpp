// The fixes of Windows 0.106.0 (xvfb-run -a ./qb_v0106w_tests /tmp/shots; exit code = number of failed checks). The parts that
// rest on Windows itself say SKIP on the other systems; their real-program forms are the system test's W-D01 and S-W17:
//   - 311: the built-in themes and compile formats show their names in the program's language (German here); the stored names
//     stay the English keys: the theme list, a theme loaded, the formats, the compile window's list, and the name a project
//     keeps after the compile window's Save
//   - 300 (Windows): the text font beside the program (<program>/fonts, Noto Serif) is loaded with the writer's fonts and is the
//     automatic font
//   - 310 (Windows): which keys type a character with Ctrl+Alt: German 7, 8, 9, 0 give { [ ] }, the letters give none; US none;
//     the filter on a text field types { [ and keeps a window's Ctrl+Alt+7 command from running; 315: a dead key types nothing by itself
//   - 312 (Windows): the link folder of the writing tools: a junction is refused, a folder open to everyone is closed to the
//     user and SYSTEM, the user's own closed folder is kept
//   - 319: the uninstall takes a link in the data folder (a junction on Windows) as a link: the files it points to stay
//   - S-F02 (Windows): a save puts a file in place that a reader holds open for a moment (Windows refuses the replacement while
//     it is open), once the reader has let it go
//   - C-34 (Windows): a save in a folder whose files' paths are longer than 260 characters (Windows' old limit for its own file
//     functions; a Scrivener project's working copy in a deep data folder)
#include "AppInfo.h"
#include "compile/CompileFormat.h"
#include "core/PathSafety.h"
#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/Uninstall.h"
#include "core/ProjectTypes.h"
#include "text/DisplayFormat.h"
#include "ui/AppSettings.h"
#include "ui/CompileDialog.h"
#include "ui/FontInstall.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"
#include "ui/WinKeys.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QtTest/qtestspontaneevent.h>
#include <QTranslator>

#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>


using namespace qb;

static int failures = 0;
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
static void skip(const QString &what) { std::printf("SKIP  %s\n", qPrintable(what)); }
static void settle(int ms = 150) { QTest::qWait(ms); }

// ---------------------------------------------------------------- 311
static void builtInNames(const QString &tmp)
{
    QTranslator de;
    const bool loaded = de.load(QStringLiteral(QB_TEST_SOURCE_DIR "/translations/quillbinder_de.qm"));
    check(loaded, QStringLiteral("(the German translation is loaded)"));
    QCoreApplication::installTranslator(&de);

    // the themes
    const QMap<QString, QString> themes = {{QStringLiteral("Light"), QStringLiteral("Hell")},
                                           {QStringLiteral("Dark Mode"), QStringLiteral("Dunkelmodus")},
                                           {QStringLiteral("Slate"), QStringLiteral("Schiefer")},
                                           {QStringLiteral("Midnight"), QStringLiteral("Mitternacht")},
                                           {QStringLiteral("Ocean"), QStringLiteral("Ozean")},
                                           {QStringLiteral("High Contrast"), QStringLiteral("Hoher Kontrast")},
                                           {QStringLiteral("Default (Follow the Desktop)"), QStringLiteral("Standard (wie der Desktop)")}};
    QStringList shown, ids, english;
    QString lightId;
    for (const theme::Entry &e : theme::available()) {
        if (e.kind != theme::Kind::BuiltIn)
            continue;
        shown << e.name;
        ids << e.id;
        if (e.name == QLatin1String("Hell"))
            lightId = e.id;
    }
    for (auto it = themes.begin(); it != themes.end(); ++it) {
        check(shown.contains(it.value()), QStringLiteral("311: the built-in theme \"%1\" shows as \"%2\" in German").arg(it.key(), it.value()),
              shown.join(QLatin1String(", ")));
        if (shown.contains(it.key()))
            english << it.key();
    }
    check(english.isEmpty(), QStringLiteral("311: no built-in theme shows its English name in German"), english.join(QLatin1String(", ")));
    check(shown.contains(QStringLiteral("Shelin's Dark Theme")), QStringLiteral("311: Shelin's Dark Theme keeps its name"),
          shown.join(QLatin1String(", ")));
    check(lightId == QLatin1String("light"), QStringLiteral("311: the theme's id stays the English key (light)"), lightId);
    theme::Theme t;
    check(theme::load(QStringLiteral("light"), &t) && t.name == QLatin1String("Hell"), QStringLiteral("311: a built-in theme loaded shows its German name"),
          t.name);

    // the compile formats
    const QMap<QString, QString> formats = {{QStringLiteral("Manuscript (Times)"), QStringLiteral("Manuskript (Times)")},
                                            {QStringLiteral("Manuscript (Courier)"), QStringLiteral("Manuskript (Courier)")},
                                            {QStringLiteral("Paperback (6 x 9 in)"), QStringLiteral("Taschenbuch (6 x 9 Zoll)")},
                                            {QStringLiteral("E-book"), QStringLiteral("E-Book")},
                                            {QStringLiteral("Default (Editor Formatting)"), QStringLiteral("Standard (Formatierung im Editor)")},
                                            {QStringLiteral("Outline (Synopses)"), QStringLiteral("Gliederung (Synopsen)")}};
    const QList<compile::Format> built = compile::builtinFormats();
    QStringList storedNames;
    for (const compile::Format &f : built)
        storedNames << f.name;
    for (auto it = formats.begin(); it != formats.end(); ++it) {
        check(storedNames.contains(it.key()), QStringLiteral("311: the built-in format keeps its stored name \"%1\"").arg(it.key()),
              storedNames.join(QLatin1String(", ")));
        QString got;
        for (const compile::Format &f : built)
            if (f.name == it.key())
                got = compile::shownName(f);
        check(got == it.value(), QStringLiteral("311: \"%1\" shows as \"%2\" in German").arg(it.key(), it.value()), got);
    }
    compile::Format own;
    own.name = QStringLiteral("Manuscript (Times)");
    own.builtin = false;
    check(compile::shownName(own) == own.name, QStringLiteral("311: a format of the writer's own keeps its name, even a built-in's"),
          compile::shownName(own));

    // the compile window: the list shows the German names; Save keeps the English one in the project
    QString err;
    std::unique_ptr<Project> p = Project::create(tmp + QStringLiteral("/names"), QStringLiteral("Names"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        QCoreApplication::removeTranslator(&de);
        return;
    }
    {
        CompileDialog dlg(p.get());
        dlg.show();
        settle(300);
        auto *list = dlg.findChild<QListWidget *>(QStringLiteral("compileFormats"));
        QStringList rows;
        int times = -1;
        for (int r = 0; list && r < list->count(); ++r) {
            rows << list->item(r)->text();
            if (list->item(r)->text() == QLatin1String("Manuskript (Times)"))
                times = r;
        }
        check(times >= 0, QStringLiteral("311: the compile window lists \"Manuskript (Times)\""), rows.join(QLatin1String(" | ")));
        check(!rows.contains(QStringLiteral("Manuscript (Times)")), QStringLiteral("311: the compile window shows no English built-in name"),
              rows.join(QLatin1String(" | ")));
        if (list && times >= 0)
            list->setCurrentRow(times);
        settle();
        if (auto *save = dlg.findChild<QPushButton *>(QStringLiteral("compileSave")))
            save->click();
        settle();
    }
    check(p->compile.formatName == QLatin1String("Manuscript (Times)"),
          QStringLiteral("311: the project keeps the English name of the format chosen in German (Save)"), p->compile.formatName);
    QCoreApplication::removeTranslator(&de);
}

// ---------------------------------------------------------------- 300
static void textFont()
{
    skip(QStringLiteral("300: the text font beside the program is Windows' own (Linux: the AppImage's fonts)"));
}

// ---------------------------------------------------------------- 310
static void ctrlAltKeys()
{
    check(winkeys::typedWithCtrlAlt('7', 8, false).isEmpty(), QStringLiteral("310: no key filter outside Windows (nothing typed)"));
    skip(QStringLiteral("310: Windows' layouts with Ctrl+Alt (Windows only)"));
}

// ---------------------------------------------------------------- 312

static void linkFolder(const QString &tmp)
{
    Q_UNUSED(tmp)
    skip(QStringLiteral("312: the link folder's Windows check (Linux: owner and mode, since 0.64.1)"));
}

// a link to a folder: a junction on Windows, a symbolic link elsewhere
static bool folderLink(const QString &target, const QString &link)
{
    QDir().mkpath(QFileInfo(link).absolutePath());
    return QFile::link(target, link);
}

static void uninstallLinks(const QString &tmp)
{
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) the program has no Uninstall on Android (Help has none there: an app is removed through Android's own
    // settings, which take its folders with it), so a link in its data folder is never followed by it
    Q_UNUSED(tmp);
    skip(QStringLiteral("319: the uninstall and links: Android removes an app through its own settings; the program has no Uninstall there"));
    return;
#endif
    // the data folder (Windows: QB_DATA_DIR; Linux: $XDG_DATA_HOME/Quillbinder) holds a kept place, a file of its own and a link
    // to a folder elsewhere
    const QString outside = tmp + QStringLiteral("/u319-outside");
    QDir().mkpath(outside);
    QFile f(outside + QStringLiteral("/precious.txt"));
    if (f.open(QIODevice::WriteOnly))
        f.write("must stay");
    f.close();
    // (in the home folder: the uninstall plans only places there on Linux)
    const QString data = QDir::homePath() + QStringLiteral("/u319-xdg/" QB_APP_NAME);
    const QByteArray oldData = qgetenv("XDG_DATA_HOME");
    qputenv("XDG_DATA_HOME", (QDir::homePath() + QStringLiteral("/u319-xdg")).toUtf8());
    QDir().mkpath(data + QStringLiteral("/Backups"));
    QFile own(data + QStringLiteral("/own.txt"));
    if (own.open(QIODevice::WriteOnly))
        own.write("goes");
    own.close();
    const QString link = QDir::cleanPath(data + QStringLiteral("/linked"));
    check(folderLink(outside, link), QStringLiteral("(a link to a folder elsewhere in the data folder: a junction on Windows)"));
    const uninstall::Plan all = uninstall::plan({});
    uninstall::Plan pl;   // (only the data folder's part: the suite's own settings and the system's lists stay)
    pl.keep = all.keep;
    bool through = false;
    for (const QString &r : all.remove) {
        if (r.startsWith(QDir::cleanPath(data) + QLatin1Char('/')))
            pl.remove << r;
        through = through || r.startsWith(link + QLatin1Char('/'));
    }
    check(pl.remove.contains(link) && !through, QStringLiteral("319: the uninstall lists a link in the data folder as a link, nothing through it"),
          pl.remove.join(QLatin1String(", ")));
    QStringList failed;
    uninstall::run(pl, &failed);
    check(!pathsafety::isLink(QFileInfo(link)) && !QFileInfo::exists(data + QStringLiteral("/own.txt"))
              && QFileInfo::exists(outside + QStringLiteral("/precious.txt")),
          QStringLiteral("319: the uninstall removes the link and the data folder's files, never the files the link points to"),
          failed.join(QLatin1String(", ")));
    qputenv("XDG_DATA_HOME", oldData);
}

static void replaceWhileRead(const QString &tmp)
{
    const QString folder = tmp + QStringLiteral("/sf02-batch");
    QDir().mkpath(folder);
    const QString a = folder + QStringLiteral("/a.md"), b = folder + QStringLiteral("/b.md");
    for (const QString &f : {a, b}) {
        QFile w(f);
        if (w.open(QIODevice::WriteOnly))
            w.write("old");
    }
    auto *reader = new QFile(a);   // (a reader of the program: QFile shares reading and writing, not deleting)
    check(reader->open(QIODevice::ReadOnly), QStringLiteral("(a reader holds the file open)"));
    std::thread closer([reader] {
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        reader->close();
    });
    savebatch::Batch batch(folder, folder + QStringLiteral("/save-journal.json"));
    QString err;
    const bool staged = batch.stage(a, "new a", QStringLiteral("A"), QString(), &err) && batch.stage(b, "new b", QStringLiteral("B"), QString(), &err);
    const bool done = staged && batch.commit(&err);
    closer.join();
    delete reader;
    QFile ra(a), rb(b);
    const QByteArray ta = ra.open(QIODevice::ReadOnly) ? ra.readAll() : QByteArray();
    const QByteArray tb = rb.open(QIODevice::ReadOnly) ? rb.readAll() : QByteArray();
    check(done && ta == "new a" && tb == "new b",
          QStringLiteral("S-F02: a save puts a file in place that a reader held open for a moment"), err + QLatin1Char(' ') + QString::fromUtf8(ta));
}

static void longPathSave(const QString &tmp)
{
    QString folder = tmp + QStringLiteral("/c34-deep");
    while (QDir::toNativeSeparators(folder).size() < 250)
        folder += QStringLiteral("/a-folder-of-the-deep-path");
    QDir().mkpath(folder);
    const QString a = folder + QStringLiteral("/notes.rtf"), b = folder + QStringLiteral("/content.rtf");
    savebatch::Batch batch(folder, folder + QStringLiteral("/save-journal.json"));
    QString err;
    const bool done = batch.stage(a, "notes", QStringLiteral("A"), QString(), &err) && batch.stage(b, "text", QStringLiteral("B"), QString(), &err)
                      && batch.commit(&err);
    QFile ra(a);
    const QByteArray ta = ra.open(QIODevice::ReadOnly) ? ra.readAll() : QByteArray();
    check(done && ta == "notes", QStringLiteral("C-34: a save in a folder whose paths are past 260 characters (%1) works").arg(QDir::toNativeSeparators(a).size()), err);
    QDir(tmp + QStringLiteral("/c34-deep")).removeRecursively();
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106wTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106wTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    textFont();   // (first: the automatic font is worked out once per process)
    builtInNames(tmp.path());
    ctrlAltKeys();
    linkFolder(tmp.path());
    uninstallLinks(tmp.path());
    replaceWhileRead(tmp.path());
    longPathSave(tmp.path());
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
