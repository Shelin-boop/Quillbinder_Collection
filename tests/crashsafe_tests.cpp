// The system test (crash safety and usability): every case of the procedure in one list
// (crashsafe/cs_list.cpp; stages 1 and 2 merged 2026-11-09). Runs only when the writer asks for it:
// not part of tools/run-all-tests.sh, not in tests/check-counts.txt, never in the 10 % sample.
// Specification: the project document claude/quillbinder-test-procedure-crashsafe.md.
// Started by tools/run-crashsafe.sh:
//
//   qb_crashsafe_tests --list                  the cases: id, quick and full estimate (s), needs, title
//   qb_crashsafe_tests --fixtures <dir>        builds the golden fixtures (FX-1, FX-2)
//   qb_crashsafe_tests --case <id> <dir>       runs one case (a child process of its own)
//   qb_crashsafe_tests --verify <dir>          a fresh process: G1, G2 (reports), G3, G4 (the project left)
//
// Environment: QB_CS_FIXTURES (the fixtures), QB_CS_PROFILE=quick|full|smoke, QB_CS_SEED=<n>.
// smoke (2026-11-09): the quick profile with the shortest typing runs and loops, for a shakedown of the harness.
#include "core/TestPreload.h"
#include "core/Platform.h"
#include "engine_names.h"
#include "crashsafe/cs.h"

#include "AppInfo.h"
#include "core/Addons.h"
#include "core/AsrCheck.h"
#include "core/CrashGuard.h"
#include "core/Portable.h"
#include "ui/MainWindow.h"

#include <QDir>
#include <QMenu>
#include <QMenuBar>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

#include <cstdio>
#ifdef Q_OS_ANDROID
#include <unistd.h>
#endif

#ifdef Q_OS_ANDROID
// (one harness since Android 0.100.0) the test program is an app there, started once per case by
// packaging/android/android-system-test.sh (tests/android)
#include "st_android.h"
#include "childrun.h"
#include "ui/ToolHost.h"
#endif

using namespace cs;

static void common(const QString &dir)
{
    Ctx &c = ctx();
    c.dir = dir;
    c.work = dir + QStringLiteral("/work");
    QDir().mkpath(c.work);
    c.fixtures = QString::fromLocal8Bit(qgetenv("QB_CS_FIXTURES"));
    c.buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    c.sourceDir = QStringLiteral(QB_TEST_SOURCE_DIR);
#ifdef Q_OS_ANDROID
    // (the tablet's folders that stand in for the build machine's)
    c.buildDir = cs_android::folder("QB_CS_BUILD", c.buildDir);
    c.sourceDir = cs_android::folder("QB_CS_SOURCE", c.sourceDir);
#endif
    c.quick = qgetenv("QB_CS_PROFILE") != "full";
    c.smoke = qgetenv("QB_CS_PROFILE") == "smoke";
}

#ifdef Q_OS_ANDROID
extern "C" int qbfault_install(void);   // (tests/crashsafe/faultinject_android.cpp)
int qb_program_main(int argc, char **argv);   // the program's own main() (src/main.cpp, renamed in this app: tests/android/CMakeLists.txt)
#endif

static int csMain(int argc, char **argv);

// the build folder: on a tablet the one the script names (QB_CS_BUILD), where it put what the cases read
static QString buildDirOf()
{
#ifdef Q_OS_ANDROID
    return cs_android::folder("QB_CS_BUILD", QStringLiteral(QB_TEST_BUILD_DIR));
#else
    return QStringLiteral(QB_TEST_BUILD_DIR);
#endif
}

// (Android 0.106.0, items 340 to 344) the app's own first process answers the launchers of its second processes; a second process
// ends through its slot, with its exit code (tests/android/childrun.h)
int main(int argc, char **argv)
{
#ifdef Q_OS_ANDROID
    const int slot = qbchild::slotOf(argc, argv);
    if (slot == 0)
        qbchild::startServer();
    const int rc = csMain(argc, argv);
    if (slot > 0)
        qbchild::end(slot, rc);
    // (Android 0.106.0) the process ends here, without the libraries' own ends: on Android 16 those ran while Android's drawing
    // thread still waited and aborted the app (a crash report after "END <case>": the probe of 2026-12-15, C-01 and 9 more);
    // the case's files are written by now (the suites' app ends the same way, tests/android/suites/launcher.cpp)
    std::fflush(nullptr);
    ::_exit(rc);
#else
    return csMain(argc, argv);
#endif
}

static int csMain(int argc, char **argv)
{
    // Windows 0.106.0 (item 303): the fault hooks of a sub-run (QB_TEST_PRELOAD, as LD_PRELOAD on Linux), first thing
    qb::testpreload::load();
    // 0.100.0 (S-R07): this program stands in for the program in the test transcription of the add-on "Transcription Model"
    // (`<program> --check-asr-model <model> <wav>`, core/AsrCheck.h), as src/main.cpp answers it: before anything else
    if (argc >= 4 && QByteArray(argv[1]) == "--check-asr-model") {
        QCoreApplication core(argc, argv);
        return qb::ai::runCheckAsrModelCommand(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]));
    }
#ifdef Q_OS_ANDROID
    cs_android::arguments(argc, argv); // the arguments and the environment from the script's file; the output into a file
    // Android 0.106.0 (item 342): a sub-run with faults (QB_TEST_PRELOAD=qbfault, cs_faults.cpp): the fault rules go into the call
    // tables of the app's libraries now, before anything is written (tests/crashsafe/faultinject_android.cpp)
    if (qEnvironmentVariable("QB_TEST_PRELOAD").contains(QLatin1String("qbfault")))
        std::printf("fault hooks: %d call table entries\n", qbfault_install());
    // (Android 0.106.0) the launcher asked for the program itself (a test's QProcess of "quillbinder": plat::programPath)
    if (cs_android::programMode())
        return qb_program_main(argc, argv);
#endif
    const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    if (mode == QLatin1String("--list")) {
        for (const Case &k : cases())
            std::printf("%s %d %d %s %s\n", qPrintable(k.id), k.estQuickSec, k.estFullSec, k.needs.isEmpty() ? "-" : qPrintable(k.needs),
                        qPrintable(k.title));
        return 0;
    }
    const QString caseId = mode == QLatin1String("--case") && argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
    // (0.100.0, STF2: also the encrypted variant S-D01e, whose "saves while typing" fact was empty, so a stall of its typing
    // gate could not be matched to a save)
    if (caseId == QLatin1String("S-D01") || caseId == QLatin1String("S-D01e"))
        qputenv("QB_TIMING", "1");   // the save times while typing (read before the first save)
    // 0.100.0 (STF4): S-R02 records the steps of the model's load and the window thread's late moments (QB_TIMING lines)
    if (caseId == QLatin1String("S-R02"))
        qputenv("QB_TIMING", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    qputenv("QB_NO_DIALOGS", "1");
#ifdef Q_OS_WIN
    // (Windows 0.100.0) Qt's own file dialogs, as the Linux runs have them: Windows' own are no Qt windows, so the cases could not
    // answer them (the first Windows system test: S-C01, S-P02 "the expected window did not open")
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    // (Windows 0.100.0) the settings where the program keeps them, <data folder>\settings (src/main.cpp: portable): the
    // cases' settings (corrections off, first start done ...) reach the programs they start, and the programs' settings
    // reach the cases (system test round 5: the started programs had smart quotes on, X-07 read another file)
    QSettings::setDefaultFormat(QSettings::IniFormat);
    qb::portable::useProgramFolder();
    // (Windows 0.106.0, items 304, 310) the keyboard as the program has it (src/main.cpp): AltGr is AltGr, not Ctrl+Alt
    {
        const QByteArray withAltGr = qb::platform::qpaWithAltGr(qgetenv("QT_QPA_PLATFORM"));
        if (!withAltGr.isEmpty())
            qputenv("QT_QPA_PLATFORM", withAltGr);
    }
#endif
#ifdef Q_OS_ANDROID
    // as the program's main() on Android: Qt's own dialogs, and the menu bar as a part of the window (the first
    // shakedown had neither: no menu opened, and a case stood still at a window of Android's own)
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
#endif
    CsApp app(argc, argv);

    if (mode == QLatin1String("--fixtures") && argc > 2) {
        common(QString::fromLocal8Bit(argv[2]));
        setUpProgram();
        const bool ok = buildFixtures(QString::fromLocal8Bit(argv[2]));
        std::printf("fixtures %s\n", ok ? "made" : "FAILED");
        return ok ? 0 : 1;
    }
    if (mode == QLatin1String("--menus") && argc > 2) {
        // every entry of the menu bar with its command name: the coverage check of the procedure
        common(QString::fromLocal8Bit(argv[2]));
        setUpProgram();
        MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
        std::function<void(QMenu *, const QString &)> walk = [&](QMenu *m, const QString &path) {
            emit m->aboutToShow();
            for (QAction *a : m->actions()) {
                if (a->isSeparator())
                    continue;
                const QString label = a->text().remove(QLatin1Char('&'));
                const QString here = path + QStringLiteral(" > ") + label;
                if (a->menu())
                    walk(a->menu(), here);
                else {
                    QObject *target = a->property("qbAliasOf").value<QObject *>();
                    std::printf("%s\t%s\n", qPrintable(here.mid(3)), qPrintable(target ? target->objectName() : a->objectName()));
                }
            }
        };
        for (QAction *top : w->menuBar()->actions())
            if (top->menu())
                walk(top->menu(), QStringLiteral(" > ") + top->text().remove(QLatin1Char('&')));
        dropWindow(w);
        return 0;
    }
    if (mode == QLatin1String("--verify") && argc > 2) {
        common(QString::fromLocal8Bit(argv[2]));
        const int f = verifyCase(ctx().dir);
        std::printf("\n%d failure(s)\nEND verify\n", f);
        return f;
    }
    if (mode == QLatin1String("--remote-agent") && argc > 3) {
        // rc8 (items 272 to 274): this computer's device for a case that runs on another computer (tools/run-two-computers.sh)
        common(QString::fromLocal8Bit(argv[3]));
        ctx().id = QStringLiteral("agent");
        return remoteAgent(quint16(QString::fromLocal8Bit(argv[2]).toUInt()));
    }
    if (caseId.isEmpty() || argc < 4) {
        std::printf("usage: %s --list | --fixtures <dir> | --menus <dir> | --case <id> <dir> | --verify <dir>\n", argv[0]);
        return 2;
    }
    const Case *k = nullptr;
    for (const Case &c : cases())
        if (c.id == caseId)
            k = &c;
    if (!k) {
        std::printf("no case %s\n", qPrintable(caseId));
        return 2;
    }
    if (caseId == QLatin1String("U-23")) {   // 0.99.0: the speech add-on of the build with the fake AI engine
        const QString b = buildDirOf();
        qputenv("QB_AI_ENGINE_LIB", plat::fakeAiEngine(b).toUtf8());
        qputenv("QBAI_FAKE_CARDS", "Card A,8192,6000;Card B,2048,1500");
#ifndef Q_OS_ANDROID
        qputenv("QB_PLUGIN_PATH", (b + QStringLiteral("/tool-plugins")).toUtf8());
        qputenv("QB_SPEECH_DIR", (b + QStringLiteral("/tool-plugins/speech")).toUtf8());
#endif
        qputenv("QB_SPEECH_FAST", "1");
    }
    if (caseId.startsWith(QLatin1String("S-J"))) {   // 0.99.0: Read Aloud through the fake AI engine and a catalog of the case
        const QString b = buildDirOf();
        qputenv("QB_AI_ENGINE_LIB", plat::fakeAiEngine(b).toUtf8());
        qputenv("QBAI_FAKE_CARDS", "Big Card,8192,8000;Small Card,1024,40");
        qputenv("QB_AI_CATALOG", (QString::fromLocal8Bit(argv[3]) + QStringLiteral("/work/catalog.json")).toUtf8());
    }
    if (caseId == QLatin1String("S-G05")) {   // 0.100.0: the download window with the fake AI engine (its cards) and a catalog of the case
        const QString b = buildDirOf();
        qputenv("QB_AI_ENGINE_LIB", plat::fakeAiEngine(b).toUtf8());
        qputenv("QBAI_FAKE_CARDS", "Big Card,8192,8000;Small Card,1024,40");
        qputenv("QB_AI_CATALOG", (QString::fromLocal8Bit(argv[3]) + QStringLiteral("/work/catalog.json")).toUtf8());
    }
    if (caseId == QLatin1String("S-A08")) {   // 0.100.0: the Translation Helper's plug-in and its stand-in engine (tests/crashsafe/tp-standin)
        const QString b = buildDirOf();
#ifdef Q_OS_ANDROID
        // (Android 0.106.0, item 343) the plug-in and the stand-in built for the tablet (android-system-test.sh), copied into the app's own
        // folder first: a library on the shared storage cannot be loaded (Android mounts it without the right to run code)
        const QString own = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/tp-st");
        QDir(own).removeRecursively();
        for (const QString &sub : {QStringLiteral("/addon/plugins"), QStringLiteral("/engine")}) {
            QDir().mkpath(own + sub);
            for (const QFileInfo &fi : QDir(b + QStringLiteral("/tp-st") + sub).entryInfoList(QDir::Files))
                QFile::copy(fi.absoluteFilePath(), own + sub + QLatin1Char('/') + fi.fileName());
        }
        qputenv("QB_PLUGIN_PATH", (own + QStringLiteral("/addon/plugins")).toUtf8());
        qputenv("QB_TP_DIR", (own + QStringLiteral("/engine")).toUtf8());
#else
        qputenv("QB_PLUGIN_PATH", (b + QStringLiteral("/plugins") + QDir::listSeparator() + b + QStringLiteral("/tp-st/addon/plugins")).toUtf8());
        qputenv("QB_TP_DIR", (b + QStringLiteral("/tp-st/engine")).toUtf8());
#endif
#ifdef Q_OS_ANDROID
        // (Android 0.106.0, the Android phase: S-A08 found "No model is downloaded yet" on the tablet) the catalog from the repository's
        // files on the tablet (QB_CS_SOURCE, put there by android-system-test.sh); the build machine's path does not exist there
        qputenv("TP_TEST_CATALOG", (cs_android::folder("QB_CS_SOURCE", QStringLiteral(QB_TEST_SOURCE_DIR))
                                    + QStringLiteral("/tests/crashsafe/tp-standin/catalog.json")).toUtf8());
#else
        qputenv("TP_TEST_CATALOG", QStringLiteral(QB_TEST_SOURCE_DIR "/tests/crashsafe/tp-standin/catalog.json").toUtf8());
#endif
    }
    if (caseId == QLatin1String("S-R06") || caseId == QLatin1String("S-R07")) {   // 0.100.0: Speech Transcription 1.11 of the build, the fake engine
        const QString b = buildDirOf();
        qputenv("QB_AI_ENGINE_LIB", plat::fakeAiEngine(b).toUtf8());
        qputenv("QBAI_FAKE_CARDS", "Card A,8192,6000");
#ifndef Q_OS_ANDROID
        qputenv("QB_PLUGIN_PATH", (b + QStringLiteral("/tool-plugins")).toUtf8());
        qputenv("QB_SPEECH_DIR", (b + QStringLiteral("/tool-plugins/speech")).toUtf8());
#else
        // (Android 0.106.0, the Android phase: S-R06 found "the speech engine is missing") the tool and its engine are the part of
        // this build that the case installs into the app's own folder (Speech Transcription 1.11, packaging/android/android-speech.sh):
        // the build folder lies on the shared storage, which has neither of them and cannot load a library
#endif
        qputenv("QB_SPEECH_FAST", "1");
    }
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, items 341, 344) S-F12 and S-F14's real parts: libqbwan and libqbvoice of the app's library folder, when the
    // build put them there (packaging/android/android-system-test.sh) and the run named none
    if (caseId == QLatin1String("S-F12") || caseId == QLatin1String("S-F14")) {
        const QString libs = QFileInfo(qbchild::launcherPath()).absolutePath();
        if (qEnvironmentVariableIsEmpty("QB_WAN_LIB") && QFileInfo::exists(libs + QStringLiteral("/libqbwan.so")))
            qputenv("QB_WAN_LIB", (libs + QStringLiteral("/libqbwan.so")).toUtf8());
        if (caseId == QLatin1String("S-F14") && qEnvironmentVariableIsEmpty("QB_VOICE_ENGINE_LIB") && QFileInfo::exists(libs + QStringLiteral("/libqbvoice.so")))
            qputenv("QB_VOICE_ENGINE_LIB", (libs + QStringLiteral("/libqbvoice.so")).toUtf8());
    }
#endif
    common(QString::fromLocal8Bit(argv[3]));
    ctx().id = caseId;
    ctx().encrypted = caseId.endsWith(QLatin1Char('e'));
    // 0.99.0: a case that rests on something only Linux has says so on Windows (cs_plat.cpp; none on Linux)
    if (const QString why = plat::notOnThisPlatform(caseId); !why.isEmpty()) {
        std::printf("SKIP  [platform] %s\n%d failure(s)\nEND %s\n", qPrintable(why), 0, qPrintable(caseId));
        return 0;
    }
    ctx().seed = qEnvironmentVariableIsSet("QB_CS_SEED") ? quint32(qEnvironmentVariableIntValue("QB_CS_SEED")) : quint32(qHash(caseId)) % 1000000u;
    std::printf("case %s: %s (seed %u, profile %s)\n", qPrintable(caseId), qPrintable(k->title), ctx().seed, ctx().smoke ? "smoke" : ctx().quick ? "quick" : "full");
    if (k->needs.contains(QLatin1Char('S'))) {
        // the add-on Speech Transcription, installed as the writer installs it
        const QString pkg = ctx().buildDir + QStringLiteral("/addons-dist/speech-transcription.qbpkg");
        QStringList log;
        QString err;
        bool restart = false;
        const bool ok = QFileInfo::exists(pkg) && addons::install(pkg, &log, &err, &restart);
        if (!ok) {
            std::printf("SKIP  [S] the add-on Speech Transcription is not built (%s)\n%d failure(s)\nEND %s\n", qPrintable(err.isEmpty() ? pkg : err), 0,
                        qPrintable(caseId));
            return 0;
        }
    }
    // 0.100.0 (S-A09): the program's own parts are installed once per version before the plug-ins load, as src/main.cpp does
    // (the folders of builtinFolders(): QB_BUILTIN_ADDONS in the cases)
    if (qEnvironmentVariableIsSet("QB_BUILTIN_ADDONS"))
        for (const QString &dir : addons::builtinFolders()) {
            QStringList log;
            QString error;
            if (!addons::installBuiltin(dir, &log, &error))
                std::printf("NOTE  built-in parts: %s\n", qPrintable(error));
            for (const QString &l : log)
                std::printf("NOTE  built-in parts: %s\n", qPrintable(l));
        }
    setUpProgram();
    crash::note(QStringLiteral("case %1").arg(caseId));
    k->run();
#ifdef Q_OS_ANDROID
    // (from the Android copy) the writing tools end as in the program when it quits (main.cpp: shutdownTools on aboutToQuit);
    // without it a tool's threads ran on into the end of the process (A-A01 on the desktop, 2026-11-16)
    toolhost::host().shutdownTools();
#endif
    finishMessages();
    writeText(ctx().dir + QStringLiteral("/facts.json"), QJsonDocument(ctx().facts).toJson(QJsonDocument::Indented));
    std::printf("\n%d failure(s)\nEND %s\n", ctx().failures, qPrintable(caseId));
    std::fflush(stdout);
    return ctx().failures;
}
