// Scripted run for 0.99.0, Speech Transcription 1.10: the recognition through the program's AI engine (a fake libqbai stands in
// for it: tests/fakeqbai), the device list with the graphics cards, the one place for the AI settings, the model registry
// (ToolModels::unloadModel), "Insert at Cursor" (one undo step), "Write into the text as I speak", keepRunning around a
// recording, Android's default (a test switch), and what the add-on's minApp means for the update file.
// Needs <build>/tool-plugins (the add-on's two libraries) and <build>/tests/fake-ai-engine/libqbai.so.1.
// Saves screenshots into the folder given as first argument. Exit code = number of failed checks.
//
//   xvfb-run -a ./qb_v0990m_tests /tmp/shots
#include "engine_names.h"
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/KeepAlive.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/UpdateCheck.h"
#include "speech_test_model.h"
#include "tools/ToolApi.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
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
            std::printf("      %s\n", qPrintable(detail.left(3000)));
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
template <typename F>
static bool waitFor(F cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(20);
    }
    return cond();
}

static QObject *speechTool()
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("speech-transcription"))
#ifdef Q_OS_ANDROID
            // (Android 0.106.0, the Android phase: v0100p found no tool though it was loaded) a cast across the plug-in's library
            // does not hold on the tablet: the program's own record of the tool's object, as the system test has it (cs_common.cpp)
            return compile::PluginManager::instance().toolObject(t);
#else
            return dynamic_cast<QObject *>(t);
#endif
    return nullptr;
}
static bool callBool(QObject *o, const char *slot)
{
    bool r = false;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(bool, r));
    return r;
}
static QString callString(QObject *o, const char *slot)
{
    QString r;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(QString, r));
    return r;
}
static void setSpeech(const QString &key, const QVariant &v)
{
    toolhost::host().setSetting(QStringLiteral("speech-transcription"), key, v);
}
static QString readFile(const QString &f)
{
    QFile file(f);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

using StatsFn = void (*)(int *, int *, int *, int *);
static StatsFn statsFn;
struct Stats {
    int loaded = 0, loads = 0, device = -1, threads = 0;
};
static Stats stats()
{
    Stats s;
    if (statsFn)
        statsFn(&s.loaded, &s.loads, &s.device, &s.threads);
    return s;
}

// 0.100.0: a recording made from the sample (the whole sample, fast) and its text written with Transcribe, both run to their end; true
// when both started. The text file of the last one: g_lastText.
static QString g_lastText;
static bool runLive(QObject *tool, const QString &wav, bool *keepSeen = nullptr)
{
    bool started = false;
    QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav));
    const QString future = callString(tool, "recordingFile");   // where the text goes
    waitFor([&] {
        if (keepSeen && keepalive::reasons().contains(QStringLiteral("recording")))
            *keepSeen = true;
        return !callBool(tool, "isBusy") && started;
    }, 60000);
    settle(200);
    bool transcribing = false;
    QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, transcribing),
                              Q_ARG(QString, future.left(future.size() - 4) + QStringLiteral(".wav")));
    waitFor([&] { return QFileInfo::exists(future) && !callBool(tool, "isBusy"); }, 60000);
    settle(200);
    g_lastText = future;
    return started && transcribing;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_SPEECH_FAST", "1");
    const QString buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    const QString fakeLib = buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    // (the model check of the add-on refuses English-only models, so the tiny English model is used for a live recording only)
    // QB_V0990M_REAL=<whisper ggml model>: one real transcription through the real engine (<build>/qbai/libqbai.so.1) instead
    // of the fake one (the tiny English model is enough; never committed)
    const QString realModel = qEnvironmentVariable("QB_V0990M_REAL");
    const QString realLib = buildDir + QStringLiteral("/qbai/" QB_TEST_QBAI "");
    qputenv("QB_AI_ENGINE_LIB", (realModel.isEmpty() ? fakeLib : realLib).toUtf8());
    qputenv("QBAI_FAKE_CARDS", "Card A,8192,6000;Card B,2048,1500");
    qputenv("QB_PLUGIN_PATH", (buildDir + QStringLiteral("/tool-plugins")).toUtf8());
    qputenv("QB_SPEECH_DIR", (buildDir + QStringLiteral("/tool-plugins/speech")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0990mTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0990mTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    QLibrary fake(fakeLib);
    statsFn = reinterpret_cast<StatsFn>(fake.resolve("qbai_fake_stats"));
    check(QFile::exists(fakeLib) && statsFn, QStringLiteral("(the fake AI engine is built)"));

    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.save();
    theme::apply();
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) on the tablet Speech Transcription is a part that comes as a package (the app installs it from its
    // assets at a version's first start, with its engine in the part's folder): the suites' app installs this build's package of it
    // (packaging/android/android-addons.sh), as the app would; the engine is then the part's own
    {
        qunsetenv("QB_SPEECH_DIR");
        QStringList log;
        QString err;
        bool restart = false;
        check(addons::install(buildDir + QStringLiteral("/addons-dist/speech-transcription.qbpkg"), &log, &err, &restart),
              QStringLiteral("Android: the part Speech Transcription installs from its package"), err);
    }
#endif
    compile::PluginManager::instance().load();
    QObject *tool = speechTool();
    check(tool != nullptr, QStringLiteral("the writing tool \"Speech Transcription\" is loaded"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    if (!tool)
        return failures ? failures : 1;
    auto *ti = dynamic_cast<tools::ToolInterface *>(tool);
    auto *tm = qobject_cast<tools::ToolModels *>(tool);
    check(ti && ti->version() == QLatin1String("1.11") && tm && toolhost::host().apiVersion() >= 140,
          QStringLiteral("version 1.11; it answers the program's model registry (ToolModels); the program offers interface 1.4"),
          ti ? ti->version() : QString());

    if (!realModel.isEmpty()) {
        toolhost::host().attachTools();   // as the window does at its start
        // the real model through the add-on route (a folder named like the add-on's among the content folders, and its settings)
        QTemporaryDir content;
        QDir().mkpath(content.path() + QStringLiteral("/transcription-model"));
        qputenv("QB_TOOL_DATA", content.path().toUtf8());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("file"), realModel);
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("size"), QFileInfo(realModel).size());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("mtime"),
                                    QFileInfo(realModel).lastModified().toMSecsSinceEpoch());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("checked"), true);
        setSpeech(QStringLiteral("device"), QStringLiteral("cpu"));
        setSpeech(QStringLiteral("main"), QStringLiteral("en"));
        setSpeech(QStringLiteral("fallback"), qEnvironmentVariable("QB_V0990M_FALLBACK"));
        setSpeech(QStringLiteral("hint"), qEnvironmentVariable("QB_V0990M_HINT"));
        const QString sample = buildDir + QStringLiteral("/tool-plugins/speech/samples/jfk.wav");
        const bool started = runLive(tool, sample);
        const QString text = readFile(g_lastText);
        check(started && text.contains(QLatin1String("country"), Qt::CaseInsensitive),
              QStringLiteral("real engine, real tiny model: the test recording is written as text by Transcribe"),
              text + callString(tool, "lastError"));
        std::printf("NOTE  %s\n", qPrintable(text.simplified()));
        std::printf("\n%d failure(s)\n", failures);
        return failures;
    }

    // ---- minApp: the package, and what the update file does with it
    {
        QFile mf(QStringLiteral(QB_TEST_SOURCE_DIR "/addons/speech-transcription/manifest.json"));
        check(mf.open(QIODevice::ReadOnly) && mf.readAll().contains("\"minApp\": \"0.100.0\""),
              QStringLiteral("the add-on's manifest needs Quillbinder 0.100.0 (1.11: the tool interface 1.4, the one model; the program's version is raised by another package)"));
        using namespace updates;
        auto fileEntry = [](const QString &name) {
            return QJsonObject{{"url", QStringLiteral("https://example.org/") + name}, {"name", name}, {"sha256", QString(64, QLatin1Char('a'))},
                               {"size", 10}};
        };
        auto feedFor = [&](const QString &programVersion) {
            QJsonObject program{{"version", programVersion}, {"runtime", QStringLiteral(QB_RUNTIME_ID)}, {"update", fileEntry(QStringLiteral("u.qbpkg"))},
                                {"appimage", fileEntry(QStringLiteral("a.AppImage"))}};
            QJsonObject addon{{"id", QStringLiteral("speech-transcription")}, {"name", QStringLiteral("Speech Transcription")},
                              {"version", QStringLiteral("1.10")}, {"minApp", QStringLiteral("0.99.0")}, {"file", fileEntry(QStringLiteral("s.qbpkg"))}};
            Feed f;
            f.format = 1;
            f.systems.insert(systemName(), QJsonObject{{"program", program}, {"addons", QJsonArray{addon}}});
            return f;
        };
        auto speechOffered = [](const QList<Offer> &o) {
            for (const Offer &x : o)
                if (x.id == QLatin1String("speech-transcription"))
                    return true;
            return false;
        };
        Installed here;
        here.runtime = QStringLiteral(QB_RUNTIME_ID);
        here.addons = {{QStringLiteral("speech-transcription"), QStringLiteral("1.9")}};
        here.appVersion = QStringLiteral("0.95.0");
        const bool oldKeeps = !speechOffered(offersFor(feedFor(QStringLiteral("0.95.0")), systemName(), here));
        const bool oldWithProgram = speechOffered(offersFor(feedFor(QStringLiteral("0.99.0")), systemName(), here));
        Installed other = here;
        other.runtime = QStringLiteral("another-runtime");
        const bool newImage = !speechOffered(offersFor(feedFor(QStringLiteral("0.99.0")), systemName(), other));
        here.appVersion = QStringLiteral("0.99.0");
        const bool current = speechOffered(offersFor(feedFor(QStringLiteral("0.99.0")), systemName(), here));
        check(oldKeeps && oldWithProgram && newImage && current,
              QStringLiteral("update file: 1.10 (minApp 0.99.0) is offered to 0.99.0, and to 0.95.0 only together with the program "
                             "update to 0.99.0; a 0.95.0 user without it, or whose program needs a new AppImage, keeps 1.9"),
              QStringLiteral("%1 %2 %3 %4").arg(oldKeeps).arg(oldWithProgram).arg(newImage).arg(current));
    }

    // ---- a project and its editor
    QTemporaryDir work;
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;
    QString err;
    auto proj = templates::createProject(blank, work.path(), QStringLiteral("Dictation"), &err);
    if (!proj) {
        check(false, QStringLiteral("(project made)"), err);
        return failures;
    }
    Project *p = proj.get();
    BinderItem *doc = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter"));
    QTextCursor(p->docs()->text(doc->id)).insertText(QStringLiteral("The lamp. "));
    p->save(&err);
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.move(0, 0);
    w.resize(1500, 900);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(600);
    TextEditor *editor = nullptr;
    for (EditorPane *ep : w.findChildren<EditorPane *>())
        if (ep->isVisible()) {
            ep->showItems({doc}, false, int(ViewMode::Single));
            settle(300);
            editor = ep->currentEditor();
        }
    check(editor != nullptr, QStringLiteral("(an editor is open)"));
    toolhost::host().runCommand(QStringLiteral("speech-transcription.show"));
    settle(300);
    auto *panel = w.findChild<QWidget *>(QStringLiteral("speechPanel"));
    check(panel != nullptr, QStringLiteral("(the Transcriptions tab is there)"));

    // ---- the options: the program's panel, the one place for the AI settings, the device list
    {
        QWidget host;
        // 0.100.0 (STF4b): the AI engine is loaded and its cards read in a work thread, not while the page is made (an engine that
        // takes 1.5 s to load here); the list says "Checking ..." meanwhile and fills by itself
        ai::Engine::instance().unloadForTests();
        qputenv("QB_AI_ENGINE_LOAD_MS", "1500");
        QElapsedTimer made;
        made.start();
        tools::OptionsSection *sec = ti->createOptions(&host);
        const qint64 makeMs = made.elapsed();
        QWidget *page = sec ? sec->widget() : nullptr;
        check(page != nullptr, QStringLiteral("(the options page is made)"));
        if (page) {
            auto *dev = page->findChild<QComboBox *>(QStringLiteral("speechDevice"));
            const QString first = dev ? dev->currentText() : QString();
            const bool off = dev && !dev->isEnabled();
            host.resize(900, 700);
            host.show();
            settle(100);
            host.grab().save(outDir + QStringLiteral("/00-options-checking.png"));
            check(makeMs < 700 && off && first == QLatin1String("Checking ..."),
                  QStringLiteral("STF4b: Options > Speech is made without loading the AI engine in the window's thread; the device list says Checking ..."),
                  QStringLiteral("%1 ms, \"%2\"").arg(makeMs).arg(first));
            check(waitFor([dev] { return dev && dev->isEnabled() && dev->count() == 4; }, 10000),
                  QStringLiteral("... and fills by itself when the engine's cards are known"));
            host.hide();
        }
        qunsetenv("QB_AI_ENGINE_LOAD_MS");
        if (page) {
            host.resize(900, 700);
            auto *aiPanel = page->findChild<QWidget *>(QStringLiteral("speechAiPanel"));
            check(aiPanel != nullptr, QStringLiteral("the options show the program's AI panel (engine and models of the catalog)"));
            auto *shared = page->findChild<QLabel *>(QStringLiteral("speechSharedSettings"));
            check(!page->findChild<QSpinBox *>(QStringLiteral("speechThreads")) && !page->findChild<QSpinBox *>(QStringLiteral("speechUnload"))
                      && shared
                      && shared->text().contains(QLatin1String("File > Options > General > AI Models")),
                  QStringLiteral("no fields of its own for the cores and the time to free the model: the page points to General > AI Models"));
            auto *accuracy = page->findChild<QComboBox *>(QStringLiteral("speechAccuracy"));
            check(accuracy && accuracy->count() == 2 && accuracy->currentIndex() == 0, QStringLiteral("Accuracy: Fast, or Careful (restored in 1.10), Fast at first"));
            if (accuracy)
                accuracy->setCurrentIndex(1);
            sec->apply();
            check(toolhost::host().setting(QStringLiteral("speech-transcription"), QStringLiteral("careful")).toBool(), QStringLiteral("... Careful is kept by the options"));
            if (accuracy)
                accuracy->setCurrentIndex(0);
            auto *device = page->findChild<QComboBox *>(QStringLiteral("speechDevice"));
            QStringList data, names;
            for (int i = 0; device && i < device->count(); ++i) {
                data << device->itemData(i).toString();
                names << device->itemText(i);
            }
            check(device && data == QStringList({QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu:Card A"), QStringLiteral("gpu:Card B")})
                      && names.value(0) == QLatin1String("Automatic") && names.value(2) == QLatin1String("Card A"),
                  QStringLiteral("compute on: Automatic, the processor and the graphics cards of the engine's device list"),
                  names.join(QLatin1String(" | ")) + QLatin1String(" / ") + data.join(QLatin1String(" | ")));
            check(device && device->currentData().toString() == QLatin1String("auto"), QStringLiteral("... Automatic at first"));
            if (device)
                device->setCurrentIndex(device->findData(QStringLiteral("gpu:Card B")));
            check(!page->findChild<QCheckBox *>(QStringLiteral("speechWriteIntoText")),
                  QStringLiteral("0.100.0: \"Write into the text as I speak\" is gone from the options (there is no live transcription)"));
            sec->apply();
            check(toolhost::host().setting(QStringLiteral("speech-transcription"), QStringLiteral("device")).toString() == QLatin1String("gpu:Card B"),
                  QStringLiteral("Apply keeps the chosen card"));
            host.show();
            settle(300);
            host.grab().save(outDir + QStringLiteral("/01-options.png"));
            if (device)
                device->setCurrentIndex(device->findData(QStringLiteral("auto")));
            sec->apply();
        }
        delete sec;
    }

    // ---- the model (the engine is the fake: any file that does not begin with FAIL loads): the catalog's, as if downloaded
    speechtest::installCatalogModel();
    const QString wav = buildDir + QStringLiteral("/tool-plugins/speech/samples/jfk.wav");
    check(QFile::exists(wav), QStringLiteral("(the test recording is there)"), wav);

    // ---- a live recording through the engine, Automatic: the card with the most free memory; keepRunning; the registry
    {
        bool keep = false;
        const bool started = runLive(tool, wav, &keep);
        const QString text = readFile(g_lastText);
        const Stats s = stats();
        check(started && text.contains(QLatin1String("quick brown fox")),
              QStringLiteral("a recording is written as text through the AI engine with Transcribe (the fake's text)"), text.left(200) + callString(tool, "lastError"));
        check(s.loads == 1 && s.loaded == 1 && s.device == 1,
              QStringLiteral("Automatic: the model is on the graphics card with the most free memory (device 1)"),
              QStringLiteral("loads %1 loaded %2 device %3").arg(s.loads).arg(s.loaded).arg(s.device));
        check(modelmem::ModelMemory::instance().isLoaded(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8")),
              QStringLiteral("the model is in the program's list of loaded models, under the add-on's name"));
        check(keep && !keepalive::reasons().contains(QStringLiteral("recording")),
              QStringLiteral("keepRunning(\"recording\") is on while recording and off after it"));
        check(s.threads >= 1, QStringLiteral("the engine runs with the program's shared number of cores"), QString::number(s.threads));
        // a second recording: the model stays loaded (not loaded again)
        runLive(tool, wav);
        check(stats().loads == 1, QStringLiteral("the next recording uses the loaded model"), QString::number(stats().loads));
        // the program's rule asks to unload it
        check(tm->unloadModel(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8")) && stats().loaded == 0,
              QStringLiteral("the program's request to unload the model frees it (ToolModels::unloadModel)"));
        modelmem::ModelMemory::instance().modelUnloaded(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        check(tm->unloadModel(QStringLiteral("speech-transcription:other")),
              QStringLiteral("... and a request for a model it does not hold is answered \"gone\""));
    }
    // ---- the chosen card, and the processor
    {
        setSpeech(QStringLiteral("device"), QStringLiteral("gpu:Card B"));
        runLive(tool, wav);
        check(stats().device == 2 && stats().loaded == 1, QStringLiteral("a chosen card is used (device 2)"), QString::number(stats().device));
        tm->unloadModel(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        modelmem::ModelMemory::instance().modelUnloaded(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        setSpeech(QStringLiteral("device"), QStringLiteral("cpu"));
        runLive(tool, wav);
        check(stats().device == 0, QStringLiteral("the processor when chosen (device 0)"), QString::number(stats().device));
        tm->unloadModel(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        modelmem::ModelMemory::instance().modelUnloaded(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        setSpeech(QStringLiteral("device"), QStringLiteral("auto"));
    }
    // ---- Careful (beam search) and the two-language choice by the engine's language probabilities (interface 2)
    {
        using DetectFn = int (*)();
        auto detects = reinterpret_cast<DetectFn>(fake.resolve("qbai_fake_detects"));
        auto lastText = [&] { return readFile(g_lastText); };
        setSpeech(QStringLiteral("main"), QStringLiteral("en"));
        setSpeech(QStringLiteral("fallback"), QStringLiteral("de"));
        setSpeech(QStringLiteral("careful"), false);
        runLive(tool, wav);
        const QString fast = lastText();
        check(!fast.contains(QLatin1String("(beam")) && fast.contains(QLatin1String("(no-speech limit)")) && detects && detects() > 0,
              QStringLiteral("Fast: greedy decoding, the no-speech limit of the silence guard goes to the engine; the model does not translate (0.100.0), so the language of each piece is found"), fast.left(200));
        setSpeech(QStringLiteral("careful"), true);
        qputenv("QBAI_FAKE_LANG", "de");
        runLive(tool, wav);
        const QString careful = lastText();
        check(careful.contains(QLatin1String("(beam 5)")) && careful.contains(QLatin1String("[de]")) && detects && detects() > 0,
              QStringLiteral("Careful: beam search with 5 beams, and the language of each piece is found by the engine's probabilities (German)"),
              careful.left(300));
        qputenv("QBAI_FAKE_LANG", "en");
        runLive(tool, wav);
        check(lastText().contains(QLatin1String("[en]")), QStringLiteral("... English when the probabilities say English"), lastText().left(200));
        setSpeech(QStringLiteral("careful"), false);
        qunsetenv("QBAI_FAKE_LANG");
        setSpeech(QStringLiteral("fallback"), QStringLiteral("de"));
        tm->unloadModel(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
        modelmem::ModelMemory::instance().modelUnloaded(QStringLiteral("speech-transcription:whisper-large-v3-turbo-q8"));
    }

    // ---- Insert at Cursor
    {
        auto *edit = panel ? panel->findChild<QPlainTextEdit *>(QStringLiteral("speechText")) : nullptr;
        auto *insert = panel ? panel->findChild<QToolButton *>(QStringLiteral("speechInsert")) : nullptr;
        check(insert != nullptr && edit != nullptr, QStringLiteral("the Transcriptions tab has the button Insert at Cursor"));
        if (insert && edit && editor) {
            QMetaObject::invokeMethod(panel, "setText", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("First part. Second part.\n\nThird part.")));
            settle(200);
            editor->setFocus();
            QTextCursor c = editor->textCursor();
            c.movePosition(QTextCursor::End);
            editor->setTextCursor(c);
            const QString before = editor->toPlainText();
            // the whole text (nothing marked)
            QMetaObject::invokeMethod(panel, "insertAtCursor", Qt::DirectConnection);
            settle(150);
            check(editor->toPlainText() == before + QStringLiteral("First part. Second part.\n\nThird part."),
                  QStringLiteral("Insert at Cursor puts the whole text at the cursor when nothing is marked"), editor->toPlainText());
            editor->undo();
            check(editor->toPlainText() == before, QStringLiteral("... as one undo step (a paragraph break inside included)"), editor->toPlainText());
            // a marked part
            QTextCursor sel = edit->textCursor();
            sel.setPosition(12);
            sel.setPosition(24, QTextCursor::KeepAnchor);
            edit->setTextCursor(sel);
            const QString marked = sel.selectedText();
            c = editor->textCursor();
            c.movePosition(QTextCursor::End);
            editor->setTextCursor(c);
            insert->click();
            settle(150);
            check(!marked.isEmpty() && editor->toPlainText().startsWith(before.trimmed()) && editor->toPlainText().endsWith(marked.trimmed()) && !editor->toPlainText().contains(QLatin1String("First part")), QStringLiteral("... only the marked part when something is marked"),
                  editor->toPlainText().toUtf8().toHex() + QLatin1String(" / ") + marked.toUtf8().toHex() + QLatin1String(" / ") + before.toUtf8().toHex());
            editor->undo();
            check(editor->toPlainText() == before, QStringLiteral("... also one undo step"), editor->toPlainText());
            w.grab().save(outDir + QStringLiteral("/02-insert.png"));
        }
    }

    // ---- 0.100.0: no writing into the text as it is spoken, whatever an old setting says
    if (editor) {
        const QString before = editor->toPlainText();
        editor->setFocus();
        setSpeech(QStringLiteral("writeIntoText"), true);
        runLive(tool, wav);
        check(readFile(g_lastText).contains(QLatin1String("quick brown fox")) && editor->toPlainText() == before,
              QStringLiteral("0.100.0: the text in the editor stays as it was (no \"Write into the text as I speak\"), the transcription is kept in the tab"),
              editor->toPlainText());
        setSpeech(QStringLiteral("writeIntoText"), QVariant());
    }

    delete wp;
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
