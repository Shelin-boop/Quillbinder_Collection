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
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/Uninstall.h"
#include "core/ProjectTypes.h"
#include "core/collab/Registry.h"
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
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonObject>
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

#include <windows.h>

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
    const QString dir = QCoreApplication::applicationDirPath() + QStringLiteral("/fonts");
    const bool hadDir = QDir(dir).exists();
    const bool before = QFontDatabase::families().contains(QStringLiteral("Noto Serif"), Qt::CaseInsensitive);
    QDir().mkpath(dir);
    QStringList copied;
    for (const char *n : {"NotoSerif-Regular.ttf", "NotoSerif-Bold.ttf", "NotoSerif-Italic.ttf", "NotoSerif-BoldItalic.ttf"}) {
        const QString to = dir + QLatin1Char('/') + QLatin1String(n);
        if (QFile::exists(to) || QFile::copy(QStringLiteral(QB_TEST_SOURCE_DIR "/packaging/windows/fonts/") + QLatin1String(n), to))
            copied << to;
    }
    check(copied.size() == 4, QStringLiteral("(the four Noto Serif files are beside the suite, in fonts)"), copied.join(QLatin1String(", ")));
    if (before)
        std::printf("      (Noto Serif was known before: this machine has it)\n");
    fontinstall::reload();
    check(QFontDatabase::families().contains(QStringLiteral("Noto Serif"), Qt::CaseInsensitive),
          QStringLiteral("300: the text font beside the program (fonts\\Noto Serif) is loaded"));
    Formatting f;
    check(display::resolvedFontFamily(f) == QLatin1String("Noto Serif"), QStringLiteral("300: the automatic font is Noto Serif on Windows, as on Linux"),
          display::resolvedFontFamily(f));
    if (!hadDir)
        QDir(dir).removeRecursively();
}

// ---------------------------------------------------------------- 310
static void ctrlAltKeys()
{
    HKL de = LoadKeyboardLayoutW(L"00000407", KLF_NOTELLSHELL);
    HKL us = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
    check(de && us, QStringLiteral("(the German and US layouts are there)"));
    auto typed = [](HKL l, UINT vk) {
        return winkeys::typedWithCtrlAlt(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, l), false, quintptr(l));
    };
    const QString de7 = typed(de, '7'), de8 = typed(de, '8'), de9 = typed(de, '9'), de0 = typed(de, '0');
    check(de7 == QLatin1String("{") && de8 == QLatin1String("[") && de9 == QLatin1String("]") && de0 == QLatin1String("}"),
          QStringLiteral("310: German Ctrl+Alt+7, 8, 9, 0 type { [ ] }"), de7 + de8 + de9 + de0);
    QString letters;
    for (UINT vk : {UINT('B'), UINT('I'), UINT('K'), UINT('P'), UINT('C'), UINT('V'), UINT('R'), UINT('F'), UINT('Y'), UINT('N')})
        letters += typed(de, vk);
    check(letters.isEmpty(), QStringLiteral("310: German Ctrl+Alt+B, I, K, P, C, V, R, F, Y, N type nothing (the commands stay)"), letters);
    QString usAll;
    for (UINT vk : {UINT('7'), UINT('8'), UINT('9'), UINT('0'), UINT('B'), UINT('I')})
        usAll += typed(us, vk);
    check(usAll.isEmpty(), QStringLiteral("310: US Ctrl+Alt+digits and letters type nothing (every command stays)"), usAll);
    // the German Q is AltGr+Q (@): Ctrl+Alt+Q types it too
    check(typed(de, 'Q') == QLatin1String("@"), QStringLiteral("310: German Ctrl+Alt+Q types @"), typed(de, 'Q'));

    // the filter itself on a text field, with the German layout on this thread: the key events as Windows' Qt gives them (Ctrl+Alt,
    // the key's virtual-key and scan codes); a shortcut of the window on Ctrl+Alt+7 must not fire
    HKL fr = LoadKeyboardLayoutW(L"0000040C", KLF_NOTELLSHELL);
    HKL before = GetKeyboardLayout(0);
    ActivateKeyboardLayout(de, 0);
    QWidget win;
    auto *field = new QLineEdit(&win);
    bool fired = false;
    auto *act = new QAction(&win);
    act->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_7));
    QObject::connect(act, &QAction::triggered, [&] { fired = true; });
    win.addAction(act);
    win.show();
    field->setFocus();
    settle(200);
    // (Windows 0.111.0) once more: a window that gets the keyboard gets the machine's own layout with it
    ActivateKeyboardLayout(de, 0);
    check((quintptr(GetKeyboardLayout(0)) & 0xffff) == 0x0407, QStringLiteral("(the German layout is on)"), QString::number(quintptr(GetKeyboardLayout(0)), 16));
    auto press = [&](int key, UINT vk) {
        const quint32 scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, GetKeyboardLayout(0));
        // as Windows' Qt delivers a key: first the ShortcutOverride with the key's native codes (QWindowSystemInterface), then the
        // key press as a spontaneous event (a key press that is not spontaneous gets a second ShortcutOverride from QApplication,
        // without native codes, which no filter can read: the window's command then ran and the { was lost in this check)
        QKeyEvent over(QEvent::ShortcutOverride, key, Qt::ControlModifier | Qt::AltModifier, scan, vk, 0, QString());
        over.ignore();
        const bool taken = QApplication::sendEvent(field, &over) && over.isAccepted();
        // (the second round's log: sendEvent makes every event non-spontaneous again, so the press got the second ShortcutOverride
        // without native codes, which the window's command took; notify() delivers it as Qt's test functions do, spontaneous)
        QKeyEvent down(QEvent::KeyPress, key, Qt::ControlModifier | Qt::AltModifier, scan, vk, 0, QString());
        QSpontaneKeyEvent::setSpontaneous(&down);
        qApp->notify(field, &down);
        QKeyEvent up(QEvent::KeyRelease, key, Qt::ControlModifier | Qt::AltModifier, scan, vk, 0, QString());
        QSpontaneKeyEvent::setSpontaneous(&up);
        qApp->notify(field, &up);
        return taken;
    };
    winkeys::install(qApp);
    // (Windows 0.106.0: what reached whom, for a failure: the key events and shortcuts in order, and where the command ran; the
    // first round with spontaneous presses still lost the { and ran the command)
    struct Log : QObject {
        QStringList lines;
        bool eventFilter(QObject *o, QEvent *e) override
        {
            if (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress || e->type() == QEvent::Shortcut) {
                QString what = QString::fromLatin1(o->metaObject()->className());
                if (e->type() == QEvent::Shortcut)
                    lines << QStringLiteral("Shortcut>%1").arg(what);
                else {
                    auto *k = static_cast<QKeyEvent *>(e);
                    lines << QStringLiteral("%1>%2 key %3 mods %4 vk %5 spont %6 text '%7' acc %8")
                                 .arg(e->type() == QEvent::KeyPress ? QStringLiteral("Press") : QStringLiteral("Override"), what)
                                 .arg(k->key(), 0, 16).arg(int(k->modifiers()), 0, 16).arg(k->nativeVirtualKey()).arg(e->spontaneous())
                                 .arg(k->text()).arg(e->isAccepted());
                }
            }
            return false;
        }
    } log;
    qApp->installEventFilter(&log);
    QObject::connect(act, &QAction::triggered, [&] { log.lines << QStringLiteral("COMMAND RAN"); });
    const bool over7 = press(Qt::Key_7, '7');
    press(Qt::Key_8, '8');
    qApp->removeEventFilter(&log);
    if (field->text() != QLatin1String("{[") || fired)
        std::printf("      (the events: %s)\n", qPrintable(log.lines.join(QLatin1String(" | ")).left(3000)));
    check(over7, QStringLiteral("310: Ctrl+Alt+7 on the German layout: the key is the text field's (ShortcutOverride taken), no shortcut"));
    check(field->text() == QLatin1String("{["), QStringLiteral("310: Ctrl+Alt+7 and 8 type { and [ into a text field"), field->text());
    settle();
    check(!fired, QStringLiteral("310: the window's command on Ctrl+Alt+7 does not run"));
    field->clear();
    const bool overB = press(Qt::Key_B, 'B');
    check(!overB || field->text().isEmpty(), QStringLiteral("310: Ctrl+Alt+B (no character) types nothing"), field->text());
    // a dead key (French Ctrl+Alt+2 is the dead ~): nothing typed yet, Windows puts the accent on the next key (item 315, found by the
    // audit: the filter typed the bare ~)
    if (fr) {
        ActivateKeyboardLayout(fr, 0);
        field->clear();
        check(typed(fr, '2') == QLatin1String("~"), QStringLiteral("(French Ctrl+Alt+2 is the dead ~)"), typed(fr, '2'));
        press(Qt::Key_2, '2');
        check(field->text().isEmpty(), QStringLiteral("315: a dead key with Ctrl+Alt types nothing by itself (French ~)"), field->text());
    } else {
        skip(QStringLiteral("315: no French layout on this machine"));
    }
    ActivateKeyboardLayout(before, 0);
}

// ---------------------------------------------------------------- 312
static QString acl(const QString &dir)
{
    QProcess p;
    p.start(QStringLiteral("icacls"), {QDir::toNativeSeparators(dir)});
    p.waitForFinished(30000);
    return QString::fromLocal8Bit(p.readAllStandardOutput());
}
static bool icacls(const QStringList &args)
{
    QProcess p;
    p.start(QStringLiteral("icacls"), args);
    return p.waitForFinished(30000) && p.exitCode() == 0;
}

static void linkFolder(const QString &tmp)
{
    // a folder of the user's own: kept, and closed to others (everyone, users) when it was open
    const QString open = tmp + QStringLiteral("/link-open");
    QDir().mkpath(open);
    check(icacls({QDir::toNativeSeparators(open), QStringLiteral("/grant"), QStringLiteral("*S-1-1-0:(OI)(CI)F")}),
          QStringLiteral("(the folder is opened to everyone)"));
    check(acl(open).contains(QLatin1String("Everyone")) || acl(open).contains(QLatin1String("S-1-1-0")),
          QStringLiteral("(everyone may enter the folder)"), acl(open));
    check(toolhost::Host::linkDirSafe(open), QStringLiteral("312: the user's own folder is kept as the link folder"));
    const QString after = acl(open);
    check(!after.contains(QLatin1String("Everyone")) && !after.contains(QLatin1String("S-1-1-0")) && !after.contains(QLatin1String("BUILTIN\\Users")),
          QStringLiteral("312: a link folder open to everyone is closed to the user and SYSTEM first"), after);
    // a junction to another folder: refused
    const QString target = tmp + QStringLiteral("/link-target"), junction = tmp + QStringLiteral("/link-junction");
    QDir().mkpath(target);
    QProcess mk;
    mk.start(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), QDir::toNativeSeparators(junction),
                                     QDir::toNativeSeparators(target)});
    mk.waitForFinished(30000);
    const DWORD attr = GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(junction).utf16()));
    check(attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT), QStringLiteral("(the junction is made)"));
    check(!toolhost::Host::linkDirSafe(junction), QStringLiteral("312: a junction is refused as the link folder"));
    check(!toolhost::Host::linkDirSafe(tmp + QStringLiteral("/no-such-folder")), QStringLiteral("312: a folder that is not there is refused"));
    // the folder the program takes is one it may use
    const QString dir = toolhost::Host::linkDir();
    check(!dir.isEmpty() && toolhost::Host::linkDirSafe(dir), QStringLiteral("312: the program's link folder passes its own check"), dir);
}

// a link to a folder: a junction on Windows, a symbolic link elsewhere
static bool folderLink(const QString &target, const QString &link)
{
    QDir().mkpath(QFileInfo(link).absolutePath());
    QProcess mk;
    mk.start(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), QDir::toNativeSeparators(link),
                                     QDir::toNativeSeparators(target)});
    mk.waitForFinished(30000);
    return QFileInfo(link).isJunction();
}

static void uninstallLinks(const QString &tmp)
{
    // the data folder (Windows: QB_DATA_DIR; Linux: $XDG_DATA_HOME/Quillbinder) holds a kept place, a file of its own and a link
    // to a folder elsewhere
    const QString outside = tmp + QStringLiteral("/u319-outside");
    QDir().mkpath(outside);
    QFile f(outside + QStringLiteral("/precious.txt"));
    if (f.open(QIODevice::WriteOnly))
        f.write("must stay");
    f.close();
    const QString data = tmp + QStringLiteral("/u319-data");
    const QByteArray oldData = qgetenv("QB_DATA_DIR");
    qputenv("QB_DATA_DIR", QDir::toNativeSeparators(data).toUtf8());
    QDir().mkpath(tmp + QStringLiteral("/u319-no-program"));
    qputenv("QB_TEST_UNINSTALL_PROGRAM_DIR", QDir::toNativeSeparators(tmp + QStringLiteral("/u319-no-program")).toUtf8());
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
    qputenv("QB_DATA_DIR", oldData);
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

// (Windows 0.111.0) the same for a file that is written alone: Live Sync's side files, a question, the registry
static void writeWhileRead(const QString &tmp)
{
    const auto holdOpen = [](const QString &file) {
        return std::thread([file] {
            QFile reader(file);
            reader.open(QIODevice::ReadOnly);
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
        });
    };
    const auto textOf = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QString file = tmp + QStringLiteral("/alone.json");
    QString err;
    check(safesave::writeFile(file, "old", &err), QStringLiteral("(a file is written)"), err);
    std::thread reader = holdOpen(file);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const bool done = safesave::writeFile(file, "new", &err);
    reader.join();
    check(done && textOf(file) == "new", QStringLiteral("a file that a reader holds open for a moment is written all the same"), err);
    QFile always(file);
    always.open(QIODevice::ReadOnly);
    QElapsedTimer t;
    t.start();
    err.clear();
    const bool refused = !safesave::writeFile(file, "never", &err);
    check(refused && !err.isEmpty() && t.elapsed() < 5000 && textOf(file) == "new", QStringLiteral("... and one that stays open is told as not written, soon"),
          QStringLiteral("%1 ms %2").arg(t.elapsed()).arg(err));
    always.close();
    // Live Sync's numbers outside the project folder: a number that is lost there would be given out twice
    const QString uuid = QStringLiteral("11111111-2222-3333-4444-555555555555"), dir = tmp + QStringLiteral("/registry");
    QDir().mkpath(dir);
    collab::Registry registry(dir);
    registry.noteCount(uuid, 1, 5, QJsonObject());
    const QStringList count = QDir(dir).entryList({QStringLiteral("count-*.json")}, QDir::Files);
    std::thread scanner([f = dir + QLatin1Char('/') + count.value(0)] {
        QFile r(f);
        r.open(QIODevice::ReadOnly);
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    registry.noteCount(uuid, 1, 6, QJsonObject());
    scanner.join();
    qint64 epoch = 0, seq = 0;
    check(count.size() == 1 && registry.lastCount(uuid, &epoch, &seq) && seq == 6, QStringLiteral("... and so are Live Sync's commit numbers"), QString::number(seq));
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
    writeWhileRead(tmp.path());
    longPathSave(tmp.path());
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
