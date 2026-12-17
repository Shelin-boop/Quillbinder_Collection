#include "AppInfo.h"
#include "core/TestSwitches.h"
#include "ui/Zoom.h"
#include "compile/PluginManager.h"
#include "core/SettingsLayer.h"
#include "ui/FirstStartDialog.h"
#include "ui/FullInstallWindow.h"
#include "core/Addons.h"
#include "core/Backup.h"
#include "core/AsrCheck.h"
#include "core/CrashGuard.h"
#include "core/Launcher.h"
#include "core/Platform.h"
#include "core/Portable.h"
#include "text/FontFaces.h"
#include "ui/AppSettings.h"
#include "ui/FontInstall.h"
#include "ui/WinKeys.h"
#include "core/TestPreload.h"
#include "ui/Language.h"
#include "ui/CrashDialogs.h"
#include "ui/LiveSyncStatusWindow.h"
#include "ui/MainWindow.h"
#include "ui/UpdateChecker.h"
#include "ui/MediaPlayback.h"
#include "ui/ToolHost.h"
#include "core/collab/JoinCode.h"
#include "ui/JoinLinks.h"
#include "ui/LiveSyncControl.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#ifdef Q_OS_ANDROID
#include "android/Mobile.h"
#endif

#include <QAction>
#include "text/PageLayout.h"
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QTextDocument>
#include <QThread>

#include <cstdlib>
#include <QHash>
#include <QCommandLineParser>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QJsonObject>
#include <QJsonDocument>
#include <QLocalServer>
#include <QMessageBox>
#include <QSet>
#include <QSettings>
#include <QStyleFactory>
#include <QTimer>

#include <cstdio>
#ifdef Q_OS_ANDROID
#include <unistd.h>
// (Android 0.106.0) defined only in the test apps (tests/android/childrun.cpp)
extern "C" __attribute__((weak)) void qb_android_ending(int rc);
#endif

static bool isKde()
{
    const QByteArray d = qgetenv("XDG_CURRENT_DESKTOP").toUpper();
    return d.contains("KDE") || !qgetenv("KDE_FULL_SESSION").isEmpty();
}

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#endif

int main(int argc, char **argv)
{
    // 0.108.0 (item 358, security issue #59): PCRE2 10.49 inside Qt 6.12.1 has two out-of-bounds writes in its JIT compiler
    // (GHSA-46fg-xrp3-pq67, GHSA-xp6h-2mfg-88g9; fixed in PCRE2 10.50). Qt reads this variable once, at the first regular
    // expression it optimizes, so it is set before anything else; regular expressions then run in PCRE2's interpreter.
    // Back to Qt's default with the Qt release that brings PCRE2 10.50 or later.
    qputenv("QT_ENABLE_REGEXP_JIT", "0");
    // Windows 0.106.0 (items 302, 303): a test build loads the system test's driver and fault hooks that QB_TEST_PRELOAD names,
    // before anything else (and before the search for libraries is narrowed below: they find Qt where the test program does);
    // nothing in a release build or on Linux and Android
    qb::testpreload::load();
#if defined(Q_OS_WIN)
    // Windows 0.100.0 (audit WINwinpack-9): a library that is loaded by name (ggml's compute modules load vulkan-1.dll) is
    // looked for in the program's folder and System32 only, never in the current folder (a project folder) or the PATH;
    // the program's own loads name their folder (LoadLibraryExW with LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR)
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
#endif
    // (Windows 0.100.0: the instance link's check, a second start that did not end) how far the end of a run comes
    if (qEnvironmentVariableIsSet("QB_DEBUG_LINK"))
        std::atexit([] { std::fprintf(stderr, "exit: the static objects of the program are gone\n"); });
    struct ExitTrace {
        ~ExitTrace()
        {
            if (qEnvironmentVariableIsSet("QB_DEBUG_LINK"))
                std::fprintf(stderr, "exit: the application object is gone\n");
        }
    } exitTrace;
#ifdef Q_OS_ANDROID
    // Android (1.0): the same check in the program's service of a process of its own (ModelCheckService, core/AsrCheck.h): Qt
    // starts main() there with this argument; the process ends when the result is written
    for (int i = 1; i < argc; ++i)
        if (QByteArray(argv[i]) == qb::ai::kAsrCheckServiceArgument) {
            // the program's names, as below: the app's folders are the same in both processes
            QCoreApplication::setOrganizationName(QStringLiteral(QB_APP_NAME));
            QCoreApplication::setApplicationName(QStringLiteral(QB_APP_NAME));
            QCoreApplication service(argc, argv);
            return qb::ai::runAsrCheckService();
        }
#endif
    // 0.100.0 (item 140, TRANSCRIPTION-1): the add-on "Transcription Model" checks a model file in a process of its own
    // (core/AsrCheck.h). It runs before the loader below: a check is no start of a program update, so it must neither change the
    // loader's state (a version counted as "active" would be switched off) nor count as a start that failed.
    for (int i = 1; i + 2 < argc; ++i) {
        if (QByteArray(argv[i]) == "--check-asr-model") {
            QCoreApplication core(argc, argv);
            const QStringList args = QCoreApplication::arguments();
            return qb::ai::runCheckAsrModelCommand(args.value(i + 1), args.value(i + 2));
        }
    }

    // An installed program update takes over here (see core/Launcher.h).
    qb::launcher::maybeRunInstalledCore(argc, argv);

    // Names first: QSettings (~/.config/<name>/<name>.conf) works before QApplication.
#ifdef Q_OS_WIN
    QSettings::setDefaultFormat(QSettings::IniFormat); // a file, not the registry (W3)
    qb::portable::useProgramFolder(); // W4b: that file in the program folder (data\settings), portable
#endif
    QCoreApplication::setOrganizationName(QStringLiteral(QB_APP_NAME));
    QCoreApplication::setApplicationName(QStringLiteral(QB_APP_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(QB_APP_VERSION));

    // 0.99.0 (Live Sync): the service of this device, without a window of the program (design 4.1)
    for (int i = 1; i < argc; ++i)
        if (QByteArray(argv[i]) == "--live-sync-service")
            return qb::ui::runLiveSyncService(argc, argv);

    // --version / --help work without a display
    for (int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        // these exit before a window opens: they count as a successful start
        if (a == "--version" || a == "-v" || a == "--help" || a == "-h" || a == "--install" || a == "--versions")
            qb::launcher::confirmStart();
        if (a == "--version" || a == "-v") {
            std::printf("%s %s\n", QB_APP_NAME, QB_APP_VERSION);
            return 0;
        }
        if (a == "--help" || a == "-h") {
            std::printf("Usage: %s [--no-restore] [project | package.qbpkg]\n\n"
                        "  project            project folder or %s file to open\n"
                        "  package.qbpkg      update or add-on to install\n"
                        "  --no-restore       do not reopen the last project\n"
                        "  --install <file>   install a package without opening a window\n"
                        "  --install-folder <folder>  install the packages of a folder once per version (the full AppImage)\n"
                        "  --install-builtin-folder <folder>  the same for the program's own parts (every AppImage)\n"
                        "  --allow-unsigned   with --install: also a package not signed by the project\n"
                        "  --versions         list the installed program versions\n"
                        "  --check-asr-model <model> <wav>  test a speech model file (used by the add-on Transcription Model)\n"
                        "  --tool <key>       run a command of a writing tool without the main window\n"
                        "  --scratch-pad      the scratch pad (same as --tool scratch-pad.show)\n",
                        QB_APP_ID, QB_PROJECT_FILE_SUFFIX);
            return 0;
        }
        if (a == "--install" && i + 1 < argc) {
            QCoreApplication core(argc, argv); // the self-test of a program update starts a process
            QStringList log;
            QString error;
            bool restart = false;
            // Windows: the wide command line, so that any letter in the path works (argv is the ANSI code page)
            const QString file = QCoreApplication::arguments().value(i + 1, QString::fromLocal8Bit(argv[i + 1]));
            // 0.65.0 (audit F12): without the project's signature only with --allow-unsigned (no window to warn in)
            bool allowUnsigned = false;
            for (int k = 1; k < argc; ++k)
                allowUnsigned = allowUnsigned || QByteArray(argv[k]) == "--allow-unsigned";
            const bool ok = qb::addons::install(file, &log, &error, &restart,
                                                allowUnsigned ? qb::addons::Unsigned::AllowAll : qb::addons::Unsigned::Refuse);
            for (const QString &l : log)
                std::printf("%s\n", qPrintable(l));
            if (!ok)
                std::fprintf(stderr, "%s\n", qPrintable(error));
            return ok ? 0 : 1;
        }
        if (a == "--install-folder" && i + 1 < argc) {
            // 0.94.0: the full AppImage's start script: every package of a folder, once per version, with a window
            // (audit BUILTIN-2: no confirmStart(): a run of the helper is no successful start of a program update)
            return qb::runInstallFolder(argc, argv, QString::fromLocal8Bit(argv[i + 1]));
        }
        if (a == "--install-builtin-folder" && i + 1 < argc) {
            // 0.100.0 (item 145): the AppImage's start script: the program's own parts, once per version, with a window.
            // Audit BUILTIN-2: no confirmStart() (this is no successful start of a program update; the start script runs it
            // with QB_NO_UPDATES, so it is the AppImage's own program)
            return qb::runInstallFolder(argc, argv, QString::fromLocal8Bit(argv[i + 1]), true);
        }
        if (a == "--versions") {
            if (qEnvironmentVariableIsSet("QB_DEBUG_ENV")) // developer check: nothing of the loader leaks to child processes
                std::printf("LD_LIBRARY_PATH=[%s] QB_CORE_ACTIVE=[%s]\n", qgetenv("LD_LIBRARY_PATH").constData(),
                            qgetenv("QB_CORE_ACTIVE").constData());
#ifdef Q_OS_WIN
            // the update loader's check on the Windows runner (packaging/windows/win-ci.sh)
            if (qEnvironmentVariableIsSet("QB_DEBUG_ENV"))
                std::printf("overlay=[%d] base=[%s] program=[%s] QB_CORE_APPDIR=[%s] path-starts-with-program=[%d]\n",
                            int(qb::launcher::isOverlay()), qPrintable(qb::launcher::builtInVersion()),
                            qPrintable(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())),
                            qgetenv("QB_CORE_APPDIR").constData(),
                            int(qEnvironmentVariable("PATH").startsWith(QDir::toNativeSeparators(qb::launcher::appDir()),
                                                                        Qt::CaseInsensitive)));
#endif
            for (const qb::addons::CoreVersion &cv : qb::addons::coreVersions())
                std::printf("%s%s%s%s\n", qPrintable(cv.version), cv.builtIn ? " (built in)" : "",
                            cv.running ? " (running)" : "", cv.active ? " (active)" : "");
            return 0;
        }
    }

    // KDE: native (Plasma) file dialogs through the desktop portal. Must be
    // decided before the QApplication exists.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME") && isKde()) {
        QSettings s;
        if (s.value(QStringLiteral("app/portal"), true).toBool())
            qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
    }

#ifdef Q_OS_WIN
    // W4a (2026-11-11): Qt's offscreen platform on Windows reads fonts with FreeType from one folder only
    // (QT_QPA_FONTDIR, else "fonts" beside Qt's libraries), so it found none, and the self-test before an update
    // (launcher::selfTest starts the new version offscreen) refused every update. Point it at Windows' fonts.
    {
        bool offscreen = qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QLatin1String("offscreen"));
        for (int i = 1; i + 1 < argc; ++i)
            if (qstrcmp(argv[i], "-platform") == 0 && qstrncmp(argv[i + 1], "offscreen", 9) == 0)
                offscreen = true;
        const QString windir = qEnvironmentVariable("WINDIR");
        if (offscreen && qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR") && !windir.isEmpty())
            qputenv("QT_QPA_FONTDIR", QDir::toNativeSeparators(windir + QStringLiteral("/Fonts")).toLocal8Bit());
        // 0.90.4 (Windows requirement W-03): AltGr types its character and no longer runs the command on Ctrl+Alt
        // plus that key (platform::qpaWithAltGr). A platform named on the command line is left alone.
        bool named = false;
        for (int i = 1; i < argc; ++i)
            if (qstrcmp(argv[i], "-platform") == 0)
                named = true;
        const QByteArray withAltGr = named ? QByteArray() : qb::platform::qpaWithAltGr(qgetenv("QT_QPA_PLATFORM"));
        if (!withAltGr.isEmpty())
            qputenv("QT_QPA_PLATFORM", withAltGr);
    }
#endif

#ifdef Q_OS_ANDROID
    // Android (A0, 2026-11-14, the trial build): Qt's own file dialogs. Android's file picker gives addresses
    // ("content://...") that are no folders or files for the program; projects are folders.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    // The menu bar as a part of the window. Qt hands a "native" menu bar to Android's options menu, which
    // today's Android shows nowhere: the first start on an emulated tablet (run 5) had no menus at all.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
#endif
    QApplication app(argc, argv);
    // 0.100.0 (STF4c): the AI's own threads end before the program does (the model registry's unloads, the engine's load); the
    // windows' close does it before the tools shut down, this catches every other way out
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] {
        qb::modelmem::ModelMemory::instance().shutdown();
        qb::ai::Engine::instance().shutdown();
    });
    // ... and when main() returns without the event loop (the self-test, an early way out): the same, before the
    // application object and the program's static objects go (the release's check of the full AppImage: a self-test
    // that returned while the engine was still being loaded in its thread ended with "double free or corruption")
    struct AiThreadsEnd {
        ~AiThreadsEnd()
        {
            const bool trace = qEnvironmentVariableIsSet("QB_DEBUG_LINK");
            if (trace)
                std::fprintf(stderr, "exit: the AI's threads end\n");
            qb::modelmem::ModelMemory::instance().shutdown();
            qb::ai::Engine::instance().shutdown();
            if (trace)
                std::fprintf(stderr, "exit: the AI's threads have ended\n");
        }
    } aiThreadsEnd;
#ifdef Q_OS_WIN
    // W4b: the program keeps everything in its own folder; one it cannot write to (Program Files, a read-only stick)
    // is refused before anything is written elsewhere
    {
        const QString why = qb::portable::folderProblem();
        if (!why.isEmpty()) {
            const QString text = QCoreApplication::translate(
                                     "main", "Quillbinder keeps its settings, add-ons and updates in its own folder, and it "
                                             "cannot work there because %1.\n\nMove the whole Quillbinder folder to a place of "
                                             "your own, for example C:\\Users\\<your name>\\Quillbinder, and start it "
                                             "from there. Program Files and other protected folders do not work, because "
                                             "the program needs no administrator rights.")
                                     .arg(why);
            std::fprintf(stderr, "%s\n", qPrintable(text));
            if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::critical(nullptr, QStringLiteral(QB_APP_NAME), text);
            return 2;
        }
    }
    qb::portable::followProgramFolder();
    // W4b: fonts installed through the program are files in data\fonts, loaded for this program at each start
    // (nothing in Windows' font folder or the registry)
    qb::fontinstall::reload();
#endif
    qb::language::install(); // 0.70.0: English or German (File > Options > General > Startup), before any window
    // fonts with several designs in one family (Sitka: Small ... Banner) get a family per
    // design, so that Bold and Italic stay within the design (0.40.1, text/FontFaces.h)
    qb::fontfaces::install();
    QGuiApplication::setApplicationDisplayName(QStringLiteral(QB_APP_NAME));
    QGuiApplication::setDesktopFileName(QStringLiteral(QB_APP_ID));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/app/" QB_APP_ID ".svg")));

    // Icons: the desktop theme (Breeze on KDE) first, the bundled Breeze
    // subset when an icon is missing or no theme is installed.
    QStringList themePaths = QIcon::themeSearchPaths();
    themePaths << QStringLiteral(":/icons");
    QIcon::setThemeSearchPaths(themePaths);
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == QLatin1String("hicolor"))
        QIcon::setThemeName(QStringLiteral("qbicons"));

    // Fusion is the Qt style that follows the KDE colour scheme best and
    // looks identical everywhere (the AppImage cannot load system styles).
    // Windows 0.106.0 (item 299): Fusion on Windows too, so that themes and Dark Mode reach every part as on Linux (with
    // Windows 11's own controls, Qt's style "windows11" of W4b, the menu bar and the toolbars stayed light in Dark Mode).
    QStyle *style = QStyleFactory::create(QStringLiteral("Fusion"));
    if (style)
        QApplication::setStyle(style);
#ifdef Q_OS_WIN
    qb::winkeys::install(&app); // Windows 0.106.0 (item 310): a character the layout types with Ctrl+Alt wins over a shortcut
#endif
#ifdef Q_OS_ANDROID
    qb::mobile::installCare(); // Back, Close rows, windows that fit, menus that scroll, Ctrl with the mouse (android/MobileCare.cpp)
#endif

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("%1 - a writing studio for long texts").arg(QStringLiteral(QB_APP_NAME)));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("project"), QStringLiteral("Project to open (folder or %1 file).")
                                                                .arg(QStringLiteral(QB_PROJECT_FILE_SUFFIX)));
    QCommandLineOption noRestore(QStringLiteral("no-restore"), QStringLiteral("Do not reopen the last project."));
    parser.addOption(noRestore);
    parser.addOption(QCommandLineOption(QStringLiteral("selftest"), QStringLiteral("Start invisibly and exit (used by the update routine).")));
    QCommandLineOption toolOpt(QStringLiteral("tool"), QStringLiteral("Run a command of a writing tool without the main window."),
                               QStringLiteral("key"));
    parser.addOption(toolOpt);
    QCommandLineOption scratchOpt(QStringLiteral("scratch-pad"), QStringLiteral("Show the scratch pad (--tool scratch-pad.show)."));
    parser.addOption(scratchOpt);
    parser.process(app);

    qb::AppSettings::instance().load();
    qb::theme::apply();
    qb::zoom::install(); // Ctrl + mouse wheel zooms the area under the mouse (0.21)
#ifdef Q_OS_ANDROID
    qb::mobile::installTouch(); // a finger scrolls and taps, two fingers zoom (android/MobileTouch.cpp)
    qb::mobile::tabletBeforeWindow(); // the tablet's shared folders, dictionaries out of the APK (android/MobileStart.cpp)
    // 1.0 (card N4): an invitation's link (quillbinder://join?...) that Android hands to the app (the activity alias JoinLink,
    // switched on while sync over the internet is on) opens the Join window filled in
    QDesktopServices::setUrlHandler(QStringLiteral("quillbinder"), &qb::joinlink::Notifier::instance(), "openUrl");
#ifdef QB_HAVE_QR_SCANNER
    qb::mobile::installQrScanner(); // (the Join window's Scan QR Code...)
#endif
#endif
    // crash reports with a snapshot of the program and the system (0.19); not for the
    // self-test of a program update, which runs invisibly and only once
    const bool selftest = app.arguments().contains(QStringLiteral("--selftest"));
    if (!selftest) {
        qb::crash::install();
        qb::crash::prune(qBound(1, qb::AppSettings::instance().keepReports, 200)); // File > Options > Extras (0.21)
        qb::sysinfo::installActivityRecorder();
    }
#ifdef Q_OS_WIN
    // The full version for Windows (W3): the add-ons in full-addons\ beside the program are installed
    // once per version before the plugins load (on Linux the full AppImage's start script does this)
    if (!selftest) {
        QStringList log;
        QString error;
        // Windows 0.100.0 (audit WINwincode-5): full-addons\ holds the add-ons of the version the program folder was installed
        // with; an installed program update (which brings its own add-ons) does not install those older ones again
        const QString full = qb::launcher::isOverlay() ? QString() : qb::launcher::appDir() + QStringLiteral("/full-addons");
        if (!full.isEmpty() && !qb::addons::installBundled(full, &log, &error))
            qWarning("full version: not every add-on could be installed: %s", qPrintable(error));
        for (const QString &l : log)
            qb::crash::note(QStringLiteral("full version: ") + l);
    }
#endif
#ifdef Q_OS_ANDROID
    // Android 0.92.0: the APK is the full version; the add-ons it carries (the translator) are installed once per
    // version before the plug-ins load (android/MobileStart.cpp)
    if (!selftest)
        qb::mobile::installFullAddons(QStringLiteral("assets:/full-addons"));
#endif
    // 0.100.0 (item 145): the program's own parts (the former official add-ons) are installed once per version, before the
    // plug-ins load. The AppImage's start script has done it already, with a window; this is for a program update, which
    // carries them beside its program file, and for a start without that script.
    if (!selftest) {
        // audit BUILTIN-8: a writer who had add-ons before (0.99.0) is told which parts came back, switched on
        const bool hadAddons = QDir(qb::addons::addonsRoot()).exists();
        QSet<QString> before;
        for (const qb::addons::Installed &in : qb::addons::installedAddons())
            before.insert(in.manifest.id);
        QStringList problems;
        for (const QString &dir : qb::addons::builtinFolders()) {
            QStringList log;
            QString error;
            int count = 0;
            qint64 bytes = 0;
            bool ok = false;
            // audit BUILTIN-9: a window while the packages are unpacked (the AppImage's pre-run shows one as well)
            if (qb::addons::installBuiltinDue(dir, &count, &bytes) && !QB_TEST_ENV_SET("QB_NO_DIALOGS")
                && (QGuiApplication::platformName() != QLatin1String("offscreen"))) {
                qb::FullInstallWindow win(count, bytes);
                win.show();
                QCoreApplication::processEvents();
                ok = qb::addons::installBuiltin(dir, &log, &error, [&win](int done, int total, const QString &name, qint64 doneBytes) {
                    win.setProgress(done, total, name, doneBytes);
                    QCoreApplication::processEvents();
                });
            } else {
                ok = qb::addons::installBuiltin(dir, &log, &error);
            }
            if (!ok) {
                qWarning("built-in parts: not every part could be installed: %s", qPrintable(error));
                problems << error;
            }
            for (const QString &l : log)
                qb::crash::note(QStringLiteral("built-in parts: ") + l);
        }
        QStringList added;
        if (hadAddons)
            for (const qb::addons::Installed &in : qb::addons::installedAddons())
                if (in.builtIn && !before.contains(in.manifest.id))
                    added << in.manifest.name;
        added.sort();
        qb::addons::addStartNotice(qb::addons::partsInstalledNotice(added));
        // audit BUILTIN-4: a part that could not be installed is told, with the way to repair it
        if (!problems.isEmpty())
            qb::addons::addStartNotice(QCoreApplication::translate("main", "Not every part of the program could be installed:\n%1\n\nHelp > "
                                                                           "Add-ons and Updates > Add-on Manager > Repair Parts tries again.")
                                           .arg(problems.join(QLatin1Char('\n'))));
        qb::addons::pruneOldPartCopies();
        qb::addons::pruneLanguageAddons();
    }
    qb::compile::PluginManager::instance().load();

    // ---- a writing tool on its own (a desktop-wide shortcut starts this)
    QString toolKey = parser.value(toolOpt);
    if (parser.isSet(scratchOpt))
        toolKey = QStringLiteral("scratch-pad.show");
    if (!toolKey.isEmpty()) {
        qb::launcher::confirmStart(); // a tool window counts as a successful start
        qb::toolhost::Host &host = qb::toolhost::host();
        // (Windows 0.100.0) a start that ends here without the event loop shuts its tools down first. On Windows the tools'
        // objects are destroyed only when the process unloads their libraries, after Windows has ended their threads: a tool
        // that waits for its worker thread then (Translation Helper, up to 60 s) kept the process alive (the instance link's
        // check: the second scratch pad did not end). Linux takes it with its next version (to-do list)
        auto endTools = [&host] {
#ifdef Q_OS_WIN
            host.shutdownTools();
#else
            Q_UNUSED(host);
#endif
        };
        host.setStandaloneCommand(toolKey);
        // one standalone window per command: an open one comes to the front
        for (const QString &peer : host.peers()) {
            const QJsonObject info = qb::toolhost::Host::query(peer, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("info")}}, 1500);
            if (info.value(QStringLiteral("standalone")).toString() == toolKey) {
                const QJsonObject r = qb::toolhost::Host::query(peer, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("run")}, {QStringLiteral("key"), toolKey}});
                if (qEnvironmentVariableIsSet("QB_DEBUG_LINK")) // (Windows 0.100.0: the instance link's check, a start that did not end)
                    std::fprintf(stderr, "link: the open window of %s answered %s; this start ends\n", qPrintable(toolKey),
                                 QJsonDocument(r).toJson(QJsonDocument::Compact).constData());
                endTools();
                return 0;
            }
        }
        bool standalone = false;
        for (const qb::tools::Command &c : host.allCommands())
            if (c.key == toolKey)
                standalone = c.standalone;
        if (!standalone) {
            const QString msg = host.toolFor(toolKey)
                ? QStringLiteral("The command %1 needs the main window.").arg(toolKey)
                : QStringLiteral("No writing tool with the command %1 is installed and switched on (Help > Add-ons and Updates > Add-on Manager).").arg(toolKey);
            std::fprintf(stderr, "%s\n", qPrintable(msg));
            if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::warning(nullptr, QStringLiteral(QB_APP_NAME), msg);
            endTools();
            return 2;
        }
        host.startLink();
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] { qb::toolhost::host().shutdownTools(); });
        qb::sysinfo::refresh(nullptr);
        qb::crash::note(QStringLiteral("started as a writing tool: %1").arg(toolKey));
        qb::crash::onTermination([] {
            qb::toolhost::host().shutdownTools();
            QLocalServer::removeServer(qb::toolhost::host().linkPath());
#ifdef Q_OS_WIN
            QFile::remove(qb::toolhost::host().linkPath()); // (Windows 0.106.0, item 316) the link's marker file
#endif
        });
        host.runCommand(toolKey);
        if (host.openToolWindows() == 0) {
            endTools();
            return 0;
        }
        return app.exec();
    }

    // 0.64.2: started again with a project that a running window of this program shows: that window
    // comes to the front and this start ends (before, it asked the lock question "open in another window")
    // 1.0 (card N4): started with an invitation's link (quillbinder://join?...): a running window of this program takes it and this
    // start ends; otherwise the Join window opens with it once the window is there
    QString joinLinkArg;
    if (!parser.positionalArguments().isEmpty() && qb::collab::isJoinLink(parser.positionalArguments().constFirst()))
        joinLinkArg = parser.positionalArguments().constFirst();
    if (!selftest && !joinLinkArg.isEmpty() && qb::joinlink::handToRunning(joinLinkArg)) {
        std::fprintf(stderr, "The invitation link was handed to a running window of %s.\n", QB_APP_NAME);
        qb::launcher::confirmStart();
#ifdef Q_OS_WIN
        qb::toolhost::host().shutdownTools();
#endif
        return 0;
    }
    if (!selftest && !parser.positionalArguments().isEmpty() && joinLinkArg.isEmpty()) {
        const QString arg = QFileInfo(parser.positionalArguments().constFirst()).absoluteFilePath();
        if (!arg.endsWith(QLatin1String(".qbpkg"), Qt::CaseInsensitive))
            for (const QString &peer : qb::toolhost::host().peers()) {
                const QJsonObject r = qb::toolhost::Host::query(
                    peer, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("showProject")}, {QStringLiteral("path"), arg}}, 3000);
                if (r.value(QStringLiteral("ok")).toBool()) {
                    std::fprintf(stderr, "%s is open in a running window of %s; that window was brought to the front.\n",
                                 qPrintable(arg), QB_APP_NAME);
                    qb::launcher::confirmStart();
#ifdef Q_OS_WIN
                    qb::toolhost::host().shutdownTools();   // (Windows 0.100.0: as for a tool's start that ends early, above)
#endif
                    return 0;
                }
            }
    }
    qb::MainWindow w;
    if (selftest) {
        // Used before a program update is installed: everything loaded, window built.
        // The page view relies on the Qt this program runs on (text/PageLayout.cpp): try it.
        QTextDocument probe;
        probe.setPlainText(QString(QStringLiteral("Page view self-test. ")).repeated(400));
        const qb::PageMetrics pm = qb::PageMetrics::from(qb::PageSetup(), 1.0);
        if (!qb::pagelayout::apply(&probe, pm) || qb::pagelayout::pageCount(&probe) < 2 || probe.isUndoAvailable()
            || !qb::pagelayout::clear(&probe, 600) || probe.pageCount() != 1) {
            std::printf("selftest failed: page layout\n");
            return 3;
        }
        // 0.70.0 (audit A S-08): the font code works on Qt's private font list as well: the list is there, a family
        // is found by its own name, and a face name of a family is found again (text/FontFaces.cpp)
        {
            const QStringList families = QFontDatabase::families();
            if (families.isEmpty()) {
                std::printf("selftest failed: no fonts\n");
                return 3;
            }
            QString any = families.first();
            bool common = false;
            for (const char *f : {"DejaVu Sans", "Liberation Serif", "Noto Sans", "FreeSerif", "DejaVu Serif"})
                if (families.contains(QLatin1String(f))) {
                    any = QLatin1String(f);
                    common = true;
                    break;
                }
            const qb::fontfaces::Resolved r = qb::fontfaces::resolve(any);
            const qb::fontfaces::Resolved bold = qb::fontfaces::resolve(QString(any).remove(QLatin1Char(' ')) + QStringLiteral("-Bold"));
            if (r.family != any || (common && (bold.family != any || !bold.bold))) {
                std::printf("selftest failed: fonts (%s)\n", qPrintable(any));
                return 3;
            }
        }
        // 0.108.0 (item 358): the regular expressions run without PCRE2's JIT
        if (qgetenv("QT_ENABLE_REGEXP_JIT") != "0") {
            std::printf("selftest failed: the JIT of regular expressions is on\n");
            return 3;
        }
        std::printf("selftest ok %s\n", QB_APP_VERSION);
        std::fflush(stdout);
        // the tools end as at a normal quit (their own threads), then the AI threads (aiThreadsEnd)
        qb::toolhost::host().shutdownTools();
        return 0;
    }
    if (qEnvironmentVariableIsSet("QB_DEBUG_SHORTCUTS")) {
        // Developer check: report shortcuts used by more than one action.
        QHash<QString, QStringList> seen;
        for (QAction *ac : w.findChildren<QAction *>())
            for (const QKeySequence &ks : ac->shortcuts())
                seen[ks.toString()] << ac->text();
        for (auto it = seen.cbegin(); it != seen.cend(); ++it)
            if (it.value().size() > 1)
                std::fprintf(stderr, "shortcut %s: %s\n", qPrintable(it.key()), qPrintable(it.value().join(QStringLiteral(" | "))));
        return 0;
    }
    // how the sessions before this one ended (a crash, a power cut ...); this one starts
    qb::sysinfo::refresh(nullptr);
    const QList<qb::crash::PreviousEnd> previous = qb::crash::beginSession();
    // log out, shutdown or a kill command: save first, then end
    qb::crash::onTermination([&w] { w.saveForTermination(); });
    // 0.94.0: the first start shows its page and makes the welcome project without an empty main window behind or before
    // them (the window comes when the project is open)
    bool windowLater = false;
#ifndef Q_OS_ANDROID
    windowLater = (parser.positionalArguments().isEmpty() || !joinLinkArg.isEmpty()) && !QB_TEST_ENV_SET("QB_NO_DIALOGS")
                  && (qb::FirstStartDialog::due()
                      || (!qb::AppSettings::instance().welcomeShown && !QB_TEST_ENV_SET("QB_NO_WELCOME")
                          && qb::AppSettings::instance().recentProjects.isEmpty()));
#endif
    if (!windowLater)
        w.show();
#ifdef Q_OS_ANDROID
    qb::mobile::installTouch();  // (again: before the filters the window made)
    qb::mobile::fitToolbars(&w); // toolbar rows that follow the screen's width (android/MobileBars.cpp)
    qb::mobile::startTablet(&w); // the question about the shared folders, saving when Android puts the app away
#endif
    // other instances (and standalone tools) reach this window through a local socket
    qb::toolhost::host().startLink();

    QString toOpen, toInstall;
    if (!joinLinkArg.isEmpty())
        qb::livesync::setPendingJoinCode(joinLinkArg); // (the window's Live Sync opens the Join window with it)
    if (!parser.positionalArguments().isEmpty() && joinLinkArg.isEmpty()) {
        const QString arg = QFileInfo(parser.positionalArguments().constFirst()).absoluteFilePath();
        if (arg.endsWith(QLatin1String(".qbpkg"), Qt::CaseInsensitive))
            toInstall = arg;
        else
            toOpen = arg;
    }
    bool reopening = false;
    if (!toOpen.isEmpty()) {
    } else if (!parser.isSet(noRestore) && qb::AppSettings::instance().openLastProject
             && !qb::AppSettings::instance().recentProjects.isEmpty()) {
        const QString last = qb::AppSettings::instance().recentProjects.constFirst();
        if (QFileInfo::exists(last)) {
            toOpen = last;
            reopening = true;
        }
    }

    auto *begin = new QTimer(&w);
    QObject::connect(begin, &QTimer::timeout, &w, [&w, begin, toOpen, toInstall, previous, reopening, joinLinkArg]() mutable {
        begin->stop();
        begin->deleteLater();
        if (!joinLinkArg.isEmpty()) // (once the window is shown: the Join window filled in)
            QTimer::singleShot(500, &w, [] { emit qb::joinlink::Notifier::instance().linkOpened(); });
        w.showStartNotice();
        qb::backup::sweepLeftovers(); // item 193: what a crash left of a backup (an encrypted one's content is plain there)
        w.showEmergencyNotice(); // 0.65.0 (audit F07): the last end could not save
        if (!previous.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS")
            && qb::showPreviousEnds(&w, previous, reopening))
            toOpen.clear(); // the last session ended right after the start: not the last project this time
        // 0.62: backups and which settings come first, once (also after an update from an older version)
        if (qb::FirstStartDialog::due()) {
            qb::FirstStartDialog first(&w);
            first.exec();
            first.take();
            // 0.94.0: the application menu and the check for updates were asked on the same page
            if (first.hasUpdateQuestion() && w.updateChecker())
                w.updateChecker()->firstStartAnswered(first.checkForUpdates());
            if (first.hasMenuQuestion())
                w.applyFirstStartMenuChoice(first.addToMenu(), first.moveAppImage());
            else
                w.offerDesktopIntegration();
        } else {
            w.offerDesktopIntegration();
        }
        if (!toInstall.isEmpty()) {
            if (!w.isVisible())
                w.show();
            w.installPackage(toInstall);
            if (w.isClosing())
                return; // restarting to finish the installation
        }
        // The first start (also the first start of 0.40 after an older version) opens the
        // welcome project, unless a project file was given; the last project comes back next time.
        if (!(toOpen.isEmpty() || reopening) || !w.openWelcomeOnFirstStart()) {
            if (!w.isVisible())
                w.show();
            if (toOpen.isEmpty() || !w.openProject(toOpen))
                w.showStartDialog(false);
        }
        if (!w.isVisible())
            w.show(); // (the welcome project is open)
        if (!w.project())
            w.close(); // start window cancelled: nothing to show
    });
    begin->start(0);
    // 0.92.0: the check for updates, a few seconds after the start (the first start shows its note before any
    // contact; switched off in the Help menu, or with QB_NO_UPDATE_CHECK set, the program contacts nothing)
    if (!qEnvironmentVariableIsSet("QB_NO_UPDATE_CHECK") && !QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        // (not while a window of the start is open: the note must be reachable)
        auto *later = new QTimer(&w);
        later->setInterval(4000);
        QObject::connect(later, &QTimer::timeout, &w, [&w, later] {
            if (QApplication::activeModalWidget() || !w.isVisible())
                return;
            later->stop();
            later->deleteLater();
            if (w.updateChecker())
                w.updateChecker()->startAutomatic();
        });
        later->start();
    }
    // The window is up: tell the start-up loader that this version works.
    QTimer::singleShot(1000, &app, [] { qb::launcher::confirmStart(); });
    // a freeze report when the window does not respond for 30 s (an endless loop ...);
    // the time is set in File > Options > Extras > Crash Reports (0.21)
    qb::crash::startWatchdog(qBound(10, qb::AppSettings::instance().freezeSeconds, 600));
#ifdef Q_OS_WIN
    // Checks of the crash guard on the Windows runner (packaging/windows/win-ci.sh; Linux sends signals instead).
    // Nothing happens without the variable: QB_TEST_CRASH=access|abort|freeze|quit.
    const QByteArray crashTest = QB_TEST_ENV_BYTES("QB_TEST_CRASH");
    if (!crashTest.isEmpty())
        QTimer::singleShot(4000, &app, [crashTest] {
            qb::crash::note(QStringLiteral("check of the crash guard: %1").arg(QString::fromLatin1(crashTest)));
            if (crashTest == "access") {
                volatile int *nowhere = nullptr;
                *nowhere = 42;
            } else if (crashTest == "abort") {
                std::abort();
            } else if (crashTest == "media") { // the media add-on starts: Qt Multimedia and its backend load
                QString error;
                const bool ok = qb::playback::start(&error);
                std::fprintf(stderr, "media: %s %s\n", ok ? "started" : "failed", qPrintable(ok ? qb::playback::status() : error));
                std::fflush(stderr);
                QCoreApplication::quit();
            } else if (crashTest == "freeze") {
                qb::crash::setFreezeSeconds(10);
                QThread::msleep(14000);
                QTimer::singleShot(3000, qApp, &QCoreApplication::quit);
            } else {
                QCoreApplication::quit();
            }
        });
#endif
    const int rc = app.exec();
    qb::settingslayer::sync(); // the last changes to the program's or the project's own file (0.62)
    qb::crash::endSession(); // a normal end
#ifdef Q_OS_ANDROID
    // (Android 0.106.0) the app ends here, without the libraries' own ends: on Android 16 they ran while Android's drawing thread
    // still waited, which aborted the app after File > Quit, and the next start reported a crash (the system test's probe of
    // 2026-12-15). Everything is saved by now (the window's close, the settings above).
    if (qb_android_ending)
        qb_android_ending(rc); // (a test app's second process: its exit code to the test first, tests/android/childrun.cpp)
    std::fflush(nullptr);
    ::_exit(rc);
#endif
    return rc;
}
