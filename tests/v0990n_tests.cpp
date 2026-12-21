// Read Aloud (0.99.0, item 114): the toolbar with Play/Pause, Stop and the Voice menu, the first click that opens File > Options >
// Read Aloud, the reading (marked text, from the cursor, the sentence marked in the editor), the voices and styles with the reasons
// of the greyed ones, the settings page (languages, models, fit, device, speed test), the memory rule, cancel, and that no sound is
// written to disk. A fake libqbai makes the "speech" and a fake output stands in for the media add-on (nothing is played).
//
//   xvfb-run -a ./qb_v0990n_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "ui/ToolHost.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
#include <QSlider>
#include "core/ReadAloudPresets.h"
#include "core/Zip.h"
#include "core/BinderModel.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/MainWindow.h"
#include "ui/MessageLine.h"
#include "ui/OptionsDialog.h"
#include <QSplitter>
#include "ui/AiEngineBar.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QMenu>
#include <QSettings>
#include <QSignalSpy>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QStandardItemModel>
#include <QDialog>
#include <QStyleFactory>
#include <QTimer>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <cstdio>

using namespace qb;
using modelmem::ModelMemory;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}
static void settle(int ms = 200)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static void shot(QWidget *w, const QString &name)
{
    settle(250);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}
static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
    return cond();
}
static const qint64 MB = 1024 * 1024;

static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

// ---- the sound output is the fake engine's (nothing is played; its clock runs `scale` times faster than real time)
typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef void (*OutScale)(double);
static OutStats g_outStats = nullptr;
static OutScale g_outScale = nullptr;
static void setScale(double x) { if (g_outScale) g_outScale(x); }
static int outOpens() { int v = 0; g_outStats(&v, nullptr, nullptr, nullptr, nullptr, nullptr); return v; }
static long long outWritten() { long long v = 0; g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }
static bool outPaused() { int v = 0; g_outStats(nullptr, nullptr, &v, nullptr, nullptr, nullptr); return v != 0; }
static bool outStopped() { int v = 0; g_outStats(nullptr, nullptr, nullptr, &v, nullptr, nullptr); return v != 0; }
static int outRate() { int v = 0; g_outStats(nullptr, nullptr, nullptr, nullptr, &v, nullptr); return v; }
static int outLive() { int v = 0; g_outStats(nullptr, nullptr, nullptr, nullptr, nullptr, &v); return v; }

static QByteArray wavFile(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

// File > Options opens modal: look at it and close it
static int g_dialogs = 0;
static bool g_pageShown = false;
static void armDialog(const QString &shotName)
{
    QTimer::singleShot(500, [shotName] {
        QWidget *m = QApplication::activeModalWidget();
        if (!m) {
            QTimer::singleShot(500, [shotName] { armDialog(shotName); });
            return;
        }
        ++g_dialogs;
        for (QWidget *pg : m->findChildren<QWidget *>(QStringLiteral("readAloudPage")))
            g_pageShown = g_pageShown || pg->isVisible();
        m->grab().save(outDir + QLatin1Char('/') + shotName + QLatin1String(".png"));
        static_cast<QDialog *>(m)->reject();
    });
}

static BinderItem *firstDocument(BinderItem *it)
{
    for (BinderItem *c : it->children) {
        if (!c->isFolder())
            return c;
        if (BinderItem *d = firstDocument(c))
            return d;
    }
    return nullptr;
}

static QAction *findAction(QMenu *m, const QString &name)
{
    for (QAction *a : m->actions())
        if (a->objectName() == name)
            return a;
    return nullptr;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QBAI_FAKE_CARDS", "Big Card,8192,8000;Small Card,1024,40");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    const QString catalogFile = work + QStringLiteral("/catalog.json");
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    const QString fakeLib = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    g_outStats = reinterpret_cast<OutStats>(QLibrary(fakeLib).resolve("qbai_fake_out_stats"));
    g_outScale = reinterpret_cast<OutScale>(QLibrary(fakeLib).resolve("qbai_fake_out_set_scale"));
    if (!g_outStats || !g_outScale) {
        std::printf("FAIL  (the fake engine's sound functions)\n");
        return 1;
    }
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0990nTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0990nTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.welcomeShown = true;
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    using namespace readaloud;
    ModelMemory &mm = ModelMemory::instance();

    // ======================================================================== the plain parts
    std::printf("== the choices, sentences, models\n");
    {
        check(Settings::defaults(false).volume == 100, QStringLiteral("Read Aloud starts at unity gain"));
        QVector<float> pcm{-0.8f, -0.25f, 0.0f, 0.25f, 0.8f};
        const auto original = pcm;
        readaloud::audio::applyVolume(pcm, 24000, 100);
        check(pcm == original, QStringLiteral("100 percent preserves normalized samples"));
        readaloud::audio::applyVolume(pcm, 24000, 200);
        check(qAbs(pcm.first() + 0.891f) < 0.001f && qAbs(pcm.last() - 0.891f) < 0.001f
                  && pcm[1] < 0 && pcm[2] == 0 && pcm[3] > 0, QStringLiteral("200 percent limits peaks at -1 dBFS"));
        QVector<float> quiet{-0.25f, 0.25f};
        readaloud::audio::applyVolume(quiet, 24000, 200);
        check(quiet == QVector<float>({-0.5f, 0.5f}), QStringLiteral("200 percent doubles quiet audio"));
        readaloud::audio::applyVolume(pcm, 24000, 0);
        check(pcm == QVector<float>(5, 0.0f), QStringLiteral("0 percent mutes the output"));
        check(Settings::defaults(false).barShown && !Settings::defaults(true).barShown,
              QStringLiteral("the toolbar is shown by default on Linux and Windows, hidden on Android"));
        Settings s;
        s.voice = QStringLiteral("female2");
        s.style = QStringLiteral("calm");
        s.speed = QStringLiteral("medium");
        check(s.summary() == QString::fromUtf8("Female 2 · Calm · Medium"), QStringLiteral("the summary of the choices: Female 2 · Calm · Medium"), s.summary());
        check(voiceIds().size() == 6 && styleIds().size() == 3 && speedIds().size() == 3, QStringLiteral("six voices, three styles, three speeds"));
        check(speedFactor(QStringLiteral("medium")) == 1.0 && speedFactor(QStringLiteral("slow")) < 0.9 && speedFactor(QStringLiteral("slow")) > 0.8
                  && speedFactor(QStringLiteral("fast")) > 1.1 && speedFactor(QStringLiteral("fast")) < 1.2,
              QStringLiteral("speed: Medium is the model's own pace, Slow and Fast about 15 % slower and faster"));
        check(modelOrder().value(0) == QLatin1String("qwen3-tts-1.7b-q8") && modelOrder().size() == 4 && modelId() == QLatin1String("qwen3-tts-1.7b-q8"),
              QStringLiteral("the table of the models: the big one first, four kinds since 0.102.0"));
        check(languageHasModel(QStringLiteral("en")) && languageHasModel(QStringLiteral("de")) && !languageHasModel(QStringLiteral("ru"))
                  && !languageHasModel(QStringLiteral("nl")) && !languageHasModel(QStringLiteral("fr")),
              QStringLiteral("English and German have a model, no other language (0.108.0)"));

        const QString text = QStringLiteral("First one. Second one here! Is the third? \"Yes,\" he said. Dr. Smith agreed.\nNew line");
        const QList<Span> sp = splitSentences(text);
        QStringList parts;
        for (const Span &x : sp)
            parts << text.mid(x.start, x.length);
        check(parts.size() == 6 && parts[0] == QLatin1String("First one.") && parts[2] == QLatin1String("Is the third?")
                  && parts[3] == QLatin1String("\"Yes,\" he said.") && parts[4] == QLatin1String("Dr. Smith agreed.") && parts[5] == QLatin1String("New line"),
              QStringLiteral("sentences: full stops, questions, quotes, an abbreviation, a new line"), parts.join(QLatin1Char('|')));
        const QString longText = QString(QStringLiteral("word, ")).repeated(120);
        const QList<Span> cut = splitSentences(longText, 100);
        bool short100 = !cut.isEmpty();
        for (const Span &x : cut)
            short100 = short100 && x.length <= 100;
        check(cut.size() > 5 && short100, QStringLiteral("a very long sentence is cut at commas"));
        check(lookAheadFor(0.5).ahead == 2 && lookAheadFor(0.5).prebuffer == 1 && lookAheadFor(3).ahead == 4 && lookAheadFor(3).prebuffer == 3,
              QStringLiteral("a few sentences ahead: 2 (4 and 3 before the start when slower than real time)"));
    }

    // ======================================================================== the fixtures
    // the catalog: the one model (small here), Qwen 0.6B (another model of the checks), Qwen 1.7B Q4 (too big)
    auto modelJson = [](const QString &id, const QString &title, const QString &engine, const QStringList &langs, const QStringList &voices,
                        int memoryMB) {
        QJsonArray ls, vs;
        for (const QString &l : langs) ls << l;
        for (const QString &v : voices) vs << v;
        return QJsonObject{{"id", id}, {"title", title}, {"kinds", QJsonArray{"tts"}}, {"engine", engine}, {"languages", ls}, {"voices", vs},
                           {"memoryMB", memoryMB}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "MIT"},
                           {"files", QJsonArray{QJsonObject{{"name", "talker.gguf"}, {"asset", id + "--t"}, {"size", 2000}, {"sha256", "00"}},
                                                QJsonObject{{"name", "tok.gguf"}, {"asset", id + "--k"}, {"size", 500}, {"sha256", "00"}}}}};
    };
    const QJsonArray models{
        modelJson(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("Qwen3-TTS 1.7B Q8"), QStringLiteral("qwen3-tts"),
                  {QStringLiteral("en"), QStringLiteral("de")}, {}, 50),
        modelJson(QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("Qwen3-TTS 0.6B"), QStringLiteral("qwen3-tts"),
                  {QStringLiteral("en"), QStringLiteral("de")}, {}, 80),
        modelJson(QStringLiteral("qwen3-tts-1.7b-q4"), QStringLiteral("Qwen3-TTS 1.7B Q4"), QStringLiteral("qwen3-tts"),
                  {QStringLiteral("en"), QStringLiteral("de")}, {}, 100000000)};
    writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-5"}, {"models", models}}).toJson());
    const ai::Catalog &cat = ai::Catalog::builtIn();
    check(cat.models.size() == 3, QStringLiteral("(the catalog of the checks is read)"), QString::number(cat.models.size()));
    if (cat.models.size() != 3)
        return 1; // do not dereference missing fixtures after a catalog failure
    // Settings migration reads the process-wide catalog on first load.
    {
        QSettings saved;
        saved.beginGroup(QStringLiteral("readaloud"));
        const auto prior = saved.value(QStringLiteral("volume"));
        const auto legacy = saved.value(QStringLiteral("volumePercent"));
        saved.remove(QStringLiteral("volume"));
        saved.setValue(QStringLiteral("volumePercent"), 135);
        check(Settings::load().volume == 135, QStringLiteral("the earlier Windows volume setting is retained"));
        saved.setValue(QStringLiteral("volume"), 85);
        check(Settings::load().volume == 85, QStringLiteral("a new volume setting supersedes the earlier one"));
        auto restore = [&saved](const QString &key, const QVariant &value) {
            if (value.isValid())
                saved.setValue(key, value);
            else
                saved.remove(key);
        };
        restore(QStringLiteral("volume"), prior);
        restore(QStringLiteral("volumePercent"), legacy);
    }
    auto install = [&](const QString &id) {
        writeFile(ai::modelDir(id) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        writeFile(ai::modelDir(id) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
        writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
    };
    auto uninstall = [&](const QString &id) { QDir(ai::modelDir(id)).removeRecursively(); };

    Config::forceAndroid(0);
    Config::instance().reload();
    std::printf("== no engine: the first click, every click\n");
    ai::Engine &engine = ai::Engine::instance();
    {
        check(!engine.isInstalled(), QStringLiteral("(no engine is installed)"));
        const ai::CatalogModel *def = resolveModel(Settings(), {}, false);
        check(def && def->id == QLatin1String("qwen3-tts-0.6b-q8") && resolveModel(Settings(), {}, true) == nullptr,
              QStringLiteral("the best candidate is named (the smaller one without a graphics card), no model counts while none is installed"), def ? def->id : QString());
    }

    // ======================================================================== the window
    QTemporaryDir projDir;
    templates::Info novel;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            novel = t;
    QString err;
    auto proj = templates::createProject(novel, projDir.path(), QStringLiteral("Lamp"), &err);
    check(proj != nullptr, QStringLiteral("(project made)"), err);
    if (!proj)
        return 1;
    proj->save(&err);
    Project *projectPtr = proj.get();

    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.setWindowState(Qt::WindowNoState);
    w.move(0, 0);
    w.resize(1400, 800);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    w.adoptProject(std::move(proj));
    settle(400);
    readaloud::Controller *ctl = w.readAloud();
    check(ctl && w.readAloudBar(), QStringLiteral("the window has the Read Aloud toolbar"));
    if (!ctl)
        return 1;
    // the install of the engine is simulated by the fake library (QB_AI_ENGINE_LIB) later; first: no engine
    std::printf("== the toolbar\n");
    {
        check(w.readAloudBar()->isVisible() && w.findChild<QAction *>(QStringLiteral("showBarReadAloud"))->isChecked(),
              QStringLiteral("Linux and Windows: the toolbar is shown by default (View > Toolbars > Read Aloud is checked)"));
        auto *volume = w.findChild<QToolButton *>(QStringLiteral("readAloudVolume"));
        auto *slider = volume ? volume->findChild<QSlider *>(QStringLiteral("readAloudVolumeSlider")) : nullptr;
        check(volume && volume->menu() && volume->popupMode() == QToolButton::InstantPopup && slider
                  && slider->minimum() == 0 && slider->maximum() == 200 && slider->value() == 100,
              QStringLiteral("volume button drops down a 0 to 200 percent slider at 100"));
        if (volume && volume->menu() && slider) {
            volume->menu()->popup(volume->mapToGlobal(QPoint(0, volume->height())));
            settle(150);
            check(slider->isVisible(), QStringLiteral("volume slider is visible in the menu"));
            slider->setValue(173);
            volume->menu()->close();
            Config::instance().reload();
            check(Config::instance().get().volume == 173 && slider->value() == 173,
                  QStringLiteral("volume survives a settings reload"));
            volume->menu()->popup(volume->mapToGlobal(QPoint(0, volume->height())));
            slider->setValue(100);
            volume->menu()->close();
        }
        QToolButton *voice = ctl->voiceButton();
        check(voice && voice->popupMode() == QToolButton::InstantPopup && voice->menu() == ctl->voiceMenu(),
              QStringLiteral("a small Voice button with a menu"));
        check(ctl->playAction() && ctl->stopAction() && !ctl->stopAction()->isEnabled(), QStringLiteral("Play/Pause and Stop; Stop is off while nothing is read"));
        check(ctl->tooltip() == QString::fromUtf8("Female 1 · Neutral") && voice->toolTip() == ctl->tooltip(),
              QStringLiteral("the Voice button's tool tip shows the choice"), voice->toolTip());
        shot(&w, QStringLiteral("toolbar-window"));
        QPixmap p = w.readAloudBar()->grab();
        p.save(outDir + QStringLiteral("/toolbar.png"));

        QSignalSpy spy(ctl, &Controller::settingsRequested);
        armDialog(QStringLiteral("options-read-aloud"));
        ctl->playAction()->trigger();
        check(spy.size() == 1 && Config::instance().get().settingsOpened && g_dialogs == 1 && g_pageShown,
              QStringLiteral("the first click opens File > Options > Read Aloud (the page is shown)"));
        armDialog(QStringLiteral("options-read-aloud-2"));
        ctl->playAction()->trigger();
        check(spy.size() == 2 && g_dialogs == 2, QStringLiteral("every click while no engine is installed opens it again"));
        check(ctl->session().state() == Session::Idle && outOpens() == 0, QStringLiteral("nothing was loaded, no sound opened"));
    }

    // the engine and the models
    qputenv("QB_AI_ENGINE_LIB", fakeLib.toUtf8());
    install(QStringLiteral("qwen3-tts-1.7b-q8"));
    install(QStringLiteral("qwen3-tts-0.6b-q8"));
    install(QStringLiteral("qwen3-tts-1.7b-q4"));
    typedef void (*Stats)(int *, int *, int *, int *);
    QString why;
    check(engine.ensureLoaded(&why), QStringLiteral("(the fake engine loads)"), why);
    Stats stats = reinterpret_cast<Stats>(QLibrary(fakeLib).resolve("qbai_fake_stats"));
    const QList<ai::Device> devices = engine.devices(true);

    std::printf("== models and devices\n");
    {
        Settings s;
        const ai::CatalogModel *def = resolveModel(s, devices, true);
        check(def && def->id == QLatin1String("qwen3-tts-1.7b-q8"), QStringLiteral("default for English: the one model (first in the order, installed, fits)"));
        s.language = QStringLiteral("de");
        def = resolveModel(s, devices, true);
        check(def && def->id == QLatin1String("qwen3-tts-1.7b-q8"),
              QStringLiteral("German: the one model too (the 1.7B Q4 of the checks that does not fit comes last anyway)"), def ? def->id : QString());
        s.language = QStringLiteral("en");
        rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("auto"), 3.0);
        def = resolveModel(s, devices, true);
        check(def && def->id == QLatin1String("qwen3-tts-0.6b-q8"), QStringLiteral("a model that is measured slower than real time gives way to the next that fits"));
        rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("auto"), 0.0);
        s.model = QStringLiteral("qwen3-tts-0.6b-q8");
        def = resolveModel(s, devices, true);
        check(def && def->id == QLatin1String("qwen3-tts-0.6b-q8"), QStringLiteral("a model the writer chose is used"));

        const ai::CatalogModel &pocket = *cat.model(QStringLiteral("qwen3-tts-1.7b-q8"));
        const ai::CatalogModel &big = *cat.model(QStringLiteral("qwen3-tts-1.7b-q4"));
        Fit f1 = fitOf(pocket, QStringLiteral("auto"), devices);
        check(f1.fits && f1.text == QLatin1String("fits on Big Card"), QStringLiteral("Automatic: the card whose free memory holds the model"), f1.text);
        Fit f2 = fitOf(pocket, QStringLiteral("cpu"), devices);
        check(f2.fits && f2.text == QLatin1String("fits in RAM"), QStringLiteral("the processor: fits in RAM"), f2.text);
        Fit f3 = fitOf(pocket, QStringLiteral("gpu:Small Card"), devices);
        check(!f3.fits && f3.text.startsWith(QLatin1String("does not fit (needs")), QStringLiteral("a fixed card without room: does not fit, with the size"), f3.text);
        Fit f4 = fitOf(big, QStringLiteral("auto"), devices);
        check(!f4.fits && f4.text.contains(QLatin1String("needs")), QStringLiteral("a model larger than the memory: does not fit"), f4.text);
        QStringList choices;
        for (const auto &p : ai::deviceChoices(devices))
            choices << p.first;
        check(choices.contains(QStringLiteral("auto")) && choices.contains(QStringLiteral("cpu")) && choices.contains(QStringLiteral("gpu:Big Card")),
              QStringLiteral("the device choices: Automatic, the processor, each card"), choices.join(QLatin1Char(' ')));
    }

    std::printf("== the voice menu (0.100.0: the ticked presets)\n");
    {
        readaloud::presets::resetAll();
        Settings s = Config::instance().get();
        const QString lang = effectiveLanguage(s);
        auto pid = [&](const QString &v, const QString &st) { return readaloud::presets::builtInId(lang, v, st); };
        auto act = [&](const QString &v, const QString &st) { return findAction(ctl->voiceMenu(), QStringLiteral("readAloudPreset:") + pid(v, st)); };
        s.voice = QStringLiteral("female2");
        s.style = QStringLiteral("calm");
        s.emotion = s.expression = 0;
        s.presetId = pid(QStringLiteral("female2"), QStringLiteral("calm"));
        Config::instance().set(s);
        check(ctl->voiceButton()->toolTip() == QString::fromUtf8("Female 2 · Calm"), QStringLiteral("the tool tip names the preset chosen"), ctl->voiceButton()->toolTip());
        readaloud::presets::setToolbar(s.presetId, true);
        ctl->fillMenu();
        QMenu *m = ctl->voiceMenu();
        QStringList heads;
        bool noSub = true;
        for (QAction *a : m->actions()) {
            if (a->isSeparator() && !a->text().isEmpty())
                heads << a->text();
            noSub = noSub && !a->menu();
        }
        check(heads == QStringList({QStringLiteral("Voice")}) && noSub && m->actions().size() >= 8,
              QStringLiteral("one group with a heading (the ticked presets: the six neutral ones and Female 2 Calm), no submenus"), heads.join(QLatin1Char(' ')));
        check(m->actions().last()->text() == QString::fromUtf8("Read Aloud Settings…"), QStringLiteral("\"Read Aloud Settings...\" at the bottom"));
        check(act(QStringLiteral("female2"), QStringLiteral("calm"))->isChecked() && !act(QStringLiteral("female1"), QStringLiteral("neutral"))->isChecked(),
              QStringLiteral("the current preset is checked"));
        // 0.100.0: Qwen3-TTS is the only model. Before any clip is installed every voice is greyed
        {
            s = Config::instance().get();
            s.model.clear();
            Config::instance().set(s);
            ctl->fillMenu();
            bool allGrey = true;
            for (const QString &v : voiceIds())
                allGrey = allGrey && !act(v, QStringLiteral("neutral"))->isEnabled() && act(v, QStringLiteral("neutral"))->toolTip() == QLatin1String("Voice not installed yet.");
            check(allGrey, QStringLiteral("before its voices exist: every preset greyed \"Voice not installed yet.\""));
            writeFile(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.wav"), wavFile(24000, 24000));
            writeFile(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.txt"), "A reference sentence.");
            ctl->fillMenu();
            check(act(QStringLiteral("female1"), QStringLiteral("neutral"))->isEnabled() && !act(QStringLiteral("female2"), QStringLiteral("neutral"))->isEnabled()
                      && !act(QStringLiteral("female2"), QStringLiteral("calm"))->isEnabled(),
                  QStringLiteral("with the clip of Female 1 (Neutral): that preset is on, the others greyed"));
            ctl->voiceMenu()->popup(ctl->voiceButton()->mapToGlobal(QPoint(0, ctl->voiceButton()->height())));
            settle(200);
            ctl->voiceMenu()->grab().save(outDir + QStringLiteral("/voice-menu-qwen.png"));
            ctl->voiceMenu()->hide();
            QVector<float> clip;
            int rate = 0;
            check(readWav(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.wav"), &clip, &rate) && rate == 24000 && clip.size() == 24000,
                  QStringLiteral("a reference clip (WAV) is read"));
            // a voice pack of English with four voices (three styles each): the others are greyed with the reason
            QFile::remove(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.wav"));
            QFile::remove(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.txt"));
            for (const QString &v : {QStringLiteral("female1"), QStringLiteral("female2"), QStringLiteral("female3"), QStringLiteral("male1")})
                for (const QString &st : styleIds())
                    writeFile(voicesDir(QStringLiteral("en")) + QLatin1Char('/') + v + QLatin1Char('-') + st + QStringLiteral(".wav"), wavFile(24000, 24000));
            ctl->fillMenu();
            bool voicesOn = true;
            for (const QString &v : {QStringLiteral("female1"), QStringLiteral("female2"), QStringLiteral("female3"), QStringLiteral("male1")})
                voicesOn = voicesOn && act(v, QStringLiteral("neutral"))->isEnabled();
            check(voicesOn && act(QStringLiteral("female2"), QStringLiteral("calm"))->isEnabled() && !act(QStringLiteral("male2"), QStringLiteral("neutral"))->isEnabled()
                      && act(QStringLiteral("male2"), QStringLiteral("neutral"))->toolTip() == QLatin1String("Voice not installed yet."),
                  QStringLiteral("a pack with four voices: their presets are on, a voice the pack lacks is greyed with the reason"));
            ctl->voiceMenu()->popup(ctl->voiceButton()->mapToGlobal(QPoint(0, ctl->voiceButton()->height())));
            settle(200);
            ctl->voiceMenu()->grab().save(outDir + QStringLiteral("/voice-menu-pack.png"));
            ctl->voiceMenu()->hide();
            act(QStringLiteral("male1"), QStringLiteral("neutral"))->trigger();
            check(Config::instance().get().voice == QLatin1String("male1") && QSettings().value(QStringLiteral("readaloud/voice")).toString() == QLatin1String("male1")
                      && Config::instance().get().presetId == pid(QStringLiteral("male1"), QStringLiteral("neutral")),
                  QStringLiteral("a choice is kept per device (the program's settings)"));
            QDir(voicesDir(QStringLiteral("en"))).removeRecursively();
            writeFile(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.wav"), wavFile(24000, 24000));
            writeFile(ai::modelsRoot() + QStringLiteral("/read-aloud-voices/female1-neutral.txt"), "A reference sentence.");
        }

        // ---- 0.99.0: the voice packs (one folder per language; the flat place of the first builds only as a fallback)
        std::printf("== voice packs: a folder per language, the zip refused when it is not a pack\n");
        {
            const QString root = ai::modelsRoot() + QStringLiteral("/read-aloud-voices");
            const ai::CatalogModel *qwen = ai::Catalog::builtIn().model(QStringLiteral("qwen3-tts-0.6b-q8"));
            check(qwen && qwenClipFile(QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")) == root + QStringLiteral("/female1-neutral.wav"),
                  QStringLiteral("the language has no clip: the flat place of the first builds is the fallback"));
            check(voiceAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).ok,
                  QStringLiteral("German with only a flat clip: the fallback keeps working"));
            QFile::remove(root + QStringLiteral("/female1-neutral.wav"));
            QFile::remove(root + QStringLiteral("/female1-neutral.txt"));
            check(!voiceAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).ok
                      && voiceAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).reason == QLatin1String("Voice not installed yet."),
                  QStringLiteral("German without its pack: \"Voice not installed yet.\""));

            QTemporaryDir zips;
            auto makeZip = [&](const QString &name, const QList<QPair<QString, QByteArray>> &entries) {
                const QString path = zips.filePath(name);
                ZipWriter z(path);
                for (const auto &e : entries)
                    z.addFile(e.first, e.second);
                z.close();
                return path;
            };
            QString why;
            const QByteArray wav12000 = wavFile(24000, 12000);
            const QString bad1 = makeZip(QStringLiteral("bad1.zip"), {{QStringLiteral("female1-neutral.wav"), wav12000}, {QStringLiteral("../evil.wav"), wav12000}});
            const QString bad2 = makeZip(QStringLiteral("bad2.zip"), {{QStringLiteral("female9-neutral.wav"), wav12000}});
            const QString bad3 = makeZip(QStringLiteral("bad3.zip"), {{QStringLiteral("sub/female1-neutral.wav"), wav12000}});
            const QString bad4 = makeZip(QStringLiteral("bad4.zip"), {{QStringLiteral("female1-neutral.wav"), wav12000}, {QStringLiteral("female1-neutral.wav"), wav12000}});
            const QString notZip = zips.filePath(QStringLiteral("not.zip"));
            writeFile(notZip, "this is not a zip file");
            bool refused = true;
            for (const QString &b : {bad1, bad2, bad3, bad4, notZip}) {
                why.clear();
                refused = refused && !installVoicePack(b, QStringLiteral("de"), &why) && !why.isEmpty();
            }
            check(refused && !voicePackInstalled(QStringLiteral("de")) && !QFileInfo::exists(root + QStringLiteral("/evil.wav"))
                      && !QFileInfo::exists(root + QStringLiteral("/de/evil.wav")) && !QFileInfo::exists(root + QStringLiteral("/de.new")),
                  QStringLiteral("a zip with a path outside the folder, a wrong or twice-used name, a folder, or no zip: refused, nothing written"));
            check(!installVoicePack(bad2, QStringLiteral("../de"), &why) && !installVoicePack(bad2, QStringLiteral("deu"), &why),
                  QStringLiteral("a language that is not two letters is refused"));

            const QString good = makeZip(QStringLiteral("good.zip"), {{QStringLiteral("female1-neutral.wav"), wav12000},
                                                                     {QStringLiteral("female1-neutral.txt"), "Das ist ein Satz."},
                                                                     {QStringLiteral("voices.json"), "{}"}});
            check(installVoicePack(good, QStringLiteral("de"), &why) && voicePackInstalled(QStringLiteral("de")) && !voicePackInstalled(QStringLiteral("ru")),
                  QStringLiteral("a good pack is unpacked into read-aloud-voices/de/"), why);
            check(!installVoicePack(good, QStringLiteral("ru"), &why) && !voicePackInstalled(QStringLiteral("ru"))
                      && !installStylePack(good, QStringLiteral("fr"), &why),
                  QStringLiteral("a pack of a language other than English and German is refused (0.108.0)"));
            check(QFileInfo::exists(root + QStringLiteral("/de/female1-neutral.wav")) && QFileInfo::exists(root + QStringLiteral("/de/voices.json")),
                  QStringLiteral("its files are there under their names"));
            check(voiceAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).ok
                      && styleAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).ok
                      && !styleAvailability(qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("calm")).ok
                      && !voiceAvailability(qwen, QStringLiteral("en"), QStringLiteral("female1"), QStringLiteral("neutral")).ok
                      && voiceAvailability(qwen, QStringLiteral("en"), QStringLiteral("female1"), QStringLiteral("neutral")).reason == QLatin1String("Voice not installed yet."),
                  QStringLiteral("German voices are available with the pack; English (no pack) still says \"Voice not installed yet.\""));
            ai::Voice v;
            check(makeVoice(*qwen, QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral"), &v, &why) && v.clip.size() == 12000
                      && v.clipText == QLatin1String("Das ist ein Satz.")
                      && qwenClipFile(QStringLiteral("de"), QStringLiteral("female1"), QStringLiteral("neutral")).contains(QLatin1String("/read-aloud-voices/de/")),
                  QStringLiteral("the clip and the words of the right language are used"), why);

            // the program's own catalog (the resource; the checks above use a made-up one): two packs, each of its language,
            // a kind of its own (so they are in no model list)
            QFile resCat(QStringLiteral(":/ai/models.json"));
            const ai::Catalog own = resCat.open(QIODevice::ReadOnly) ? ai::Catalog::fromJson(resCat.readAll()) : ai::Catalog();
            int packs = 0;
            QStringList langs;
            for (const ai::CatalogModel &m : own.models)
                if (m.is(QStringLiteral("voicepack"))) {
                    ++packs;
                    langs << m.languages;
                    if (m.id != voicePackId(m.languages.value(0)) || m.files.size() != 1 || m.files[0].name != QLatin1String("read-aloud-voices-") + m.languages.value(0) + QLatin1String(".zip"))
                        packs += 100;
                }
            langs.sort();
            check(packs == 2 && langs == QStringList({"de", "en"}) && [&] { int n = 0; for (const ai::CatalogModel &m : own.ofKinds({QStringLiteral("tts")})) n += m.engine == QLatin1String("qwen3-tts"); return n; }() == 2
                      && own.ofKinds({QStringLiteral("voicepack")}).size() == 2,
                  QStringLiteral("the catalog has two voice packs, English and German, and they are no \"tts\" models"), QString::number(packs));

            // the default language: the system language when a model and a voice are there for it, else English
            const QLocale keepLocale = QLocale();
            QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
            Settings none;
            check(voicePackInstalled(QStringLiteral("de")) && effectiveLanguage(none) == QLatin1String("de"),
                  QStringLiteral("a German system with the German pack: Read Aloud reads German"));
            QDir(root + QStringLiteral("/de")).removeRecursively();
            QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));
            check(!languageHasVoice(QStringLiteral("ru")) && effectiveLanguage(none) == QLatin1String("en"),
                  QStringLiteral("a Russian system: English"));
            const ai::Catalog withPack = ai::Catalog::fromJson(QJsonDocument(QJsonObject{
                {"format", 1}, {"release", "models-5"},
                {"models", QJsonArray{QJsonObject{{"id", "qwen3-tts-0.6b-q8"}, {"engine", "qwen3-tts"}, {"kinds", QJsonArray{"tts"}}, {"languages", QJsonArray{"ru"}},
                                                  {"files", QJsonArray{QJsonObject{{"name", "a"}, {"asset", "a"}, {"size", 1}, {"sha256", QString(64, QLatin1Char('a'))}}}}},
                                      QJsonObject{{"id", "voices-ru"}, {"kinds", QJsonArray{"voicepack"}}, {"languages", QJsonArray{"ru"}},
                                                  {"files", QJsonArray{QJsonObject{{"name", "read-aloud-voices-ru.zip"}, {"asset", "read-aloud-voices-ru.zip"}, {"size", 5}, {"sha256", QString(64, QLatin1Char('b'))}}}}}}}}).toJson());
            check(!languageHasVoice(QStringLiteral("ru"), withPack), QStringLiteral("Russian with a published pack in a catalog: still no voice (English and German only)"));
            QLocale::setDefault(keepLocale);

            // removing the last Qwen model removes the packs (no Qwen model is installed in this check)
            const QStringList qwenIds = {QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("qwen3-tts-0.6b-q8"), QStringLiteral("qwen3-tts-1.7b-q4")};
            const bool qwenWas = ai::isInstalled(*qwen);
            check(installVoicePack(good, QStringLiteral("en"), &why) && (!qwenWas || (!removeVoicePacksIfNoQwen() && voicePackInstalled(QStringLiteral("en")))),
                  QStringLiteral("a Qwen model is still installed: the packs stay"));
            for (const QString &id : qwenIds)
                QDir(ai::modelDir(id)).removeRecursively();
            check(removeVoicePacksIfNoQwen() && !voicePackInstalled(QStringLiteral("en")),
                  QStringLiteral("no Qwen model left: the packs are removed"));
            if (qwenWas)
                for (const QString &id : qwenIds) {
                    writeFile(ai::modelDir(id) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
                    writeFile(ai::modelDir(id) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
                    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
                }
            // (the later checks read the flat clip of the first builds)
            writeFile(root + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 24000));
            writeFile(root + QStringLiteral("/female1-neutral.txt"), "A reference sentence.");
        }
        s.model.clear();
        s.voice = QStringLiteral("female1");
        s.style = QStringLiteral("neutral");
        s.speed = QStringLiteral("medium");
        Config::instance().set(s);
    }

    // ======================================================================== the reading in the window
    std::printf("== reading: marked text, from the cursor, the marked sentence\n");
    {
        BinderPanel *binder = nullptr;
        for (BinderPanel *b : w.findChildren<BinderPanel *>()) {
            QWidget *par = b->parentWidget();
            if (par && par->inherits("qb::PaneFrame")) // (0.106.0, item 254)
                par = par->parentWidget();
            if (par == static_cast<QWidget *>(w.paneSplitter()) || par == static_cast<QWidget *>(w.sideSplitter()))
                binder = b;
        }
        BinderItem *doc = firstDocument(projectPtr->draft());
        if (binder && doc)
            binder->select({doc}, true);
        settle(400);
    }
    TextEditor *ed = w.handwritingEditor();
    check(ed != nullptr, QStringLiteral("(an editor is there)"));
    if (!ed)
        return 1;
    const QString body = QStringLiteral("Alpha is first. Beta is second. Gamma is third.");
    ed->setPlainText(body);
    ed->setFocus();
    settle(100);
    // the data folder before reading, to see that nothing is written (no sound files)
    auto listing = [&] {
        QStringList l;
        QDirIterator it(home.path(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            if (!f.contains(QLatin1String("/config/")))
                l << f;
        }
        l.sort();
        return l;
    };
    const QStringList before = listing();
    QObject::connect(ctl, &Controller::message, [](const QString &t) { std::printf("      (message: %s)\n", qPrintable(t)); });
    struct Seen { QList<QPair<int, int>> sentences; };
    Seen seen;
    QMetaObject::Connection c = QObject::connect(&ctl->session(), &Session::sentence, [&](int a, int b) { if (b > 0) seen.sentences << qMakePair(a, b); });
    {
        QTextCursor cur = ed->textCursor();
        cur.setPosition(body.indexOf(QLatin1String("Beta")));
        ed->setTextCursor(cur);
        QSignalSpy fin(&ctl->session(), &Session::finished);
        setScale(8);
        // 0.100.0 (STF4b): the first Play loads the AI engine and reads its devices in a work thread (an engine that takes 1.5 s
        // to load here): the window's thread does not wait, the button says "Checking ...", and the reading starts by itself
        engine.unloadForTests();
        qputenv("QB_AI_ENGINE_LOAD_MS", "1500");
        // 0.106.2 (item 269): Play reads at once when an engine and a model are installed, also the first Play of all (the settings
        // were never opened by it)
        {
            Settings first = Config::instance().get();
            first.settingsOpened = false;
            Config::instance().set(first);
        }
        QSignalSpy askedSettings(ctl, &Controller::settingsRequested);
        QElapsedTimer pt;
        pt.start();
        ctl->playAction()->trigger();
        const qint64 playMs = pt.elapsed();
        const QString checkingText = ctl->playAction()->text();
        const bool checking = ctl->isChecking() && !ctl->playAction()->isEnabled() && ctl->session().state() == Session::Idle;
        shot(&w, QStringLiteral("play-checking"));
        check(playMs < 500 && checking && checkingText == QLatin1String("Checking ..."),
              QStringLiteral("STF4b: the first Play does not load the AI engine in the window's thread; the button says Checking ..."),
              QStringLiteral("%1 ms, \"%2\"").arg(playMs).arg(checkingText));
        // STF4c: a quit now (the window's close shuts the tools down first) waits for the engine's load in its work thread
        QElapsedTimer qt;
        qt.start();
        toolhost::host().shutdownTools();
        const qint64 quitMs = qt.elapsed();
        check(!engine.prepareThreadRunning() && quitMs >= 700,
              QStringLiteral("STF4c: at quit the engine's load in its work thread ends before the program does"), QStringLiteral("%1 ms").arg(quitMs));
        check(waitFor([&] { return ctl->session().state() != Session::Idle || !fin.isEmpty(); }, 10000) && !ctl->isChecking()
                  && ctl->playAction()->isEnabled(),
              QStringLiteral("Play with nothing marked starts reading (when the engine is there)"));
        check(askedSettings.isEmpty(), QStringLiteral("269: the first Play of all reads at once when an engine and a model are installed (no settings)"),
              QString::number(askedSettings.size()));
        qunsetenv("QB_AI_ENGINE_LOAD_MS");
        check(waitFor([&] { return !fin.isEmpty(); }), QStringLiteral("(the reading ends)"));
        check(seen.sentences.size() == 2 && seen.sentences[0].first == body.indexOf(QLatin1String("Beta")) && seen.sentences[1].first == body.indexOf(QLatin1String("Gamma"))
                  && fin.value(0).value(0).toBool(),
              QStringLiteral("with nothing marked: from the cursor to the end (Beta, Gamma), the sentences' places are the document's"),
              QString::number(seen.sentences.size()));
        check(ed->readingLength() == 0 && ctl->session().state() == Session::Idle && !ctl->stopAction()->isEnabled(),
              QStringLiteral("the mark is gone at the end, the buttons are back"));
        check(outWritten() > 0 && outRate() == 24000, QStringLiteral("sound reached the output (24 kHz)"));
        seen.sentences.clear();
        QTextCursor sel = ed->textCursor();
        sel.setPosition(body.indexOf(QLatin1String("Gamma")));
        sel.setPosition(body.size(), QTextCursor::KeepAnchor);
        ed->setTextCursor(sel);
        fin.clear();
        ctl->playAction()->trigger();
        check(waitFor([&] { return !fin.isEmpty(); }) && seen.sentences.size() == 1 && seen.sentences[0].first == body.indexOf(QLatin1String("Gamma")),
              QStringLiteral("marked text: only the marked sentence is read"));
        seen.sentences.clear();
        // STF4c: the registry frees the model in its work thread after the worker found it loaded and before its first sentence: the
        // worker loads it again and the reading goes on
        {
            QTextCursor c0 = ed->textCursor();
            c0.setPosition(0);
            ed->setTextCursor(c0);
            qputenv("QB_READ_ALOUD_START_MS", "700");
            fin.clear();
            ctl->playAction()->trigger();
            QTest::qWait(150);
            QStringList freed;
            for (const modelmem::LoadedModel &lm : modelmem::ModelMemory::instance().models())
                if (lm.id.startsWith(QLatin1String("read-aloud:")) && modelmem::ModelMemory::instance().unloadInBackground(lm.id))
                    freed << lm.id;
            const bool ended = waitFor([&] { return !fin.isEmpty(); }, 15000);
            qunsetenv("QB_READ_ALOUD_START_MS");
            check(!freed.isEmpty() && ended && fin.value(0).value(0).toBool() && seen.sentences.size() == 3,
                  QStringLiteral("STF4c: a model freed between the worker's look and its first sentence is loaded again; the reading goes on"),
                  QStringLiteral("freed %1, ended %2, ok %3, sentences %4").arg(freed.join(QLatin1Char(','))).arg(ended).arg(ended && fin.value(0).value(0).toBool()).arg(seen.sentences.size()));
            seen.sentences.clear();
        }
    }
    QObject::disconnect(c);

    std::printf("== the marked sentence moves; pause; stop\n");
    {
        QTextCursor cur = ed->textCursor();
        cur.setPosition(0);
        ed->setTextCursor(cur);
        setScale(2);   // slow: a sentence takes a moment
        QList<int> marks;
        QMetaObject::Connection c2 = QObject::connect(&ctl->session(), &Session::sentence, [&](int a, int b) { if (b > 0) marks << ed->readingStart(); (void)a; });
        // 0.103.1 (item 225): a status that lasts from Play to the end of the reading, in the bottom line (item 227)
        QStringList statuses;
        QMetaObject::Connection c3 = QObject::connect(ctl, &readaloud::Controller::statusChanged, [&](const QString &s) { statuses << s; });
        ctl->playAction()->trigger();
        check(waitFor([&] { return ctl->session().state() == Session::Playing; }), QStringLiteral("(playing)"));
        if (auto *gain = w.findChild<QSlider *>(QStringLiteral("readAloudVolumeSlider"))) {
            gain->setValue(0);
            check(ctl->session().state() == Session::Playing && ctl->session().volume() == 0,
                  QStringLiteral("muting keeps the reading in progress"));
            gain->setValue(100);
        }
        check(statuses.value(0) == QLatin1String("Preparing Voice") && w.readAloudStatus() == QLatin1String("Playing Voice"),
              QStringLiteral("(225) Preparing Voice until the first sound, then Playing Voice, in the bottom line"), statuses.join(QLatin1String(" | ")));
        if (MessageLine *line = w.statusLine())
            check(line->shownStanding() == QLatin1String("Playing Voice") || !line->shownText().isEmpty(),
                  QStringLiteral("(227) the status stands at the right of the bottom line"), line->shownStanding());
        check(waitFor([&] { return ed->readingLength() > 0; }) && ed->readingStart() == 0, QStringLiteral("the first sentence is marked in the editor"));
        bool sel = false;
        for (const QTextEdit::ExtraSelection &x : ed->extraSelections())
            sel = sel || (x.cursor.selectionStart() == 0 && x.cursor.selectedText() == QLatin1String("Alpha is first."));
        check(sel, QStringLiteral("the mark is a highlight of exactly that sentence"));
        shot(&w, QStringLiteral("reading-marked-sentence"));
        check(ctl->playAction()->text() == QLatin1String("Pause"), QStringLiteral("while it plays the button is Pause"));
        ctl->playAction()->trigger();
        check(ctl->session().state() == Session::Paused && outPaused() && ctl->playAction()->text() == QLatin1String("Resume"),
              QStringLiteral("Pause pauses the sound"));
        const int at = ed->readingStart();
        settle(300);
        check(ed->readingStart() == at, QStringLiteral("the mark stands still while paused"));
        ctl->playAction()->trigger();
        check(ctl->session().state() == Session::Playing && !outPaused(), QStringLiteral("Play again goes on"));
        setScale(8);
        check(waitFor([&] { return ctl->session().state() == Session::Idle; }) && marks.size() >= 3 && marks[0] == 0 && marks[1] == body.indexOf(QLatin1String("Beta"))
                  && marks[2] == body.indexOf(QLatin1String("Gamma")),
              QStringLiteral("the mark moves sentence by sentence"), QString::number(marks.size()));
        check(statuses.contains(QStringLiteral("Voice Paused")) && statuses.value(statuses.size() - 1).isEmpty() && w.readAloudStatus().isEmpty(),
              QStringLiteral("(225) Voice Paused while paused; the status ends with the reading"), statuses.join(QLatin1String(" | ")));
        QObject::disconnect(c2);
        QObject::disconnect(c3);
        // stop
        setScale(1);
        QSignalSpy fin(&ctl->session(), &Session::finished);
        ctl->playAction()->trigger();
        check(waitFor([&] { return ed->readingLength() > 0; }), QStringLiteral("(reading again)"));
        ctl->stopAction()->trigger();
        check(ctl->session().state() == Session::Idle && ed->readingLength() == 0 && outStopped() && !fin.isEmpty() && !fin.last().value(0).toBool(),
              QStringLiteral("Stop ends the reading, clears the mark and the sound"));
        setScale(40);
        // typing in the text stops a reading
        ctl->playAction()->trigger();
        check(waitFor([&] { return ctl->session().state() == Session::Playing; }), QStringLiteral("(reading, to be changed)"));
        setScale(0);
        ed->textCursor().insertText(QStringLiteral("x"));
        check(ctl->session().state() == Session::Idle, QStringLiteral("a change in the text stops the reading (the places would be wrong)"));
        // 0.106.2 (item 271): OK in File > Options ends a reading only when a Read Aloud setting changed; a change of the text's format
        // alone (an option applied to the editor) does not end it
        setScale(40);
        ctl->playAction()->trigger();
        check(waitFor([&] { return ctl->session().state() == Session::Playing; }), QStringLiteral("(reading, while the options are applied)"));
        setScale(0);
        {
            const Settings was = Config::instance().get();
            OptionsDialog d(&w, 0);
            d.apply();
            d.reject();
            check(Config::instance().get().readsLike(was) && Config::instance().get().presetId == was.presetId
                      && Config::instance().get().language == was.language,
                  QStringLiteral("271: OK with nothing changed on the page writes nothing (before: the language, the preset's mark and the speed)"));
        }
        settle(100);
        check(ctl->session().state() != Session::Idle, QStringLiteral("271: OK in File > Options with no Read Aloud setting changed: the reading goes on"));
        {
            QTextCursor fc(ed->document());
            fc.select(QTextCursor::Document);
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            fc.mergeCharFormat(bold);
        }
        settle(50);
        check(ctl->session().state() != Session::Idle, QStringLiteral("271: a change of the text's format only: the reading goes on"));
        {
            Settings ch = Config::instance().get();
            ch.sentencePauseMs += 100;
            Config::instance().set(ch);
            settle(50);
            check(ctl->session().state() == Session::Idle, QStringLiteral("271: a Read Aloud setting changed (as OK in Options writes it): the reading ends"));
            ch.sentencePauseMs -= 100;
            Config::instance().set(ch);
        }
        setScale(40);
    }
    check(listing() == before, QStringLiteral("nothing is written to disk while reading (no sound file, no cache)"));
    {
        QStringList sounds;
        QDirIterator it(QDir::tempPath(), {QStringLiteral("*.wav"), QStringLiteral("*.ogg"), QStringLiteral("*.flac")}, QDir::Files);
        while (it.hasNext())
            sounds << it.next();
        check(sounds.isEmpty(), QStringLiteral("... and no sound file in the temporary folder"), sounds.join(QLatin1Char(' ')));
    }

    check(outLive() == 0 && outOpens() > 0, QStringLiteral("the sound goes through the AI engine's output; it is closed when the reading ends"),
          QStringLiteral("%1 open, %2 opened").arg(outLive()).arg(outOpens()));

    // ======================================================================== the model registry and the unload
    std::printf("== the memory rule\n");
    {
        int loaded = 0, loads = 0, dev = 0, thr = 0;
        stats(&loaded, &loads, &dev, &thr);
        const int loadsBefore = loads;
        check(mm.isLoaded(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8")) && loaded == 1, QStringLiteral("the model stays loaded after reading and is registered as \"read-aloud:qwen3-tts-1.7b-q8\""));
        check(mm.models().value(0).name == QLatin1String("Qwen3-TTS 1.7B Q8") && mm.models().value(0).where.startsWith(QLatin1String("gpu:")),
              QStringLiteral("ModelMemory knows it by its title, on the card (Automatic)"), mm.models().value(0).where);
        qint64 clockMs = 0;
        mm.setClock([&] { return clockMs; });
        mm.setIdleMs(1000);
        mm.modelUsed(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8"));
        settle(300);   // (the worker of the reading that just ended lets go of the model a moment after finished())
        clockMs += 5000;
        const QStringList gone = mm.unloadIdle();
        stats(&loaded, &loads, &dev, &thr);
        check(gone.contains(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8")) && loaded == 0 && !mm.isLoaded(QStringLiteral("read-aloud:qwen3-tts-1.7b-q8")),
              QStringLiteral("unused for the set time (here 1 s instead of 10 minutes): the model is unloaded"));
        mm.setIdleMs(-1);
        mm.setClock(nullptr);
        QSignalSpy fin(&ctl->session(), &Session::finished);
        ed->setPlainText(QStringLiteral("One short sentence."));
        ctl->playAction()->trigger();
        check(waitFor([&] { return !fin.isEmpty(); }), QStringLiteral("(read again)"));
        stats(&loaded, &loads, &dev, &thr);
        check(loads == loadsBefore + 1 && dev > 0, QStringLiteral("the next Play loads it again, on the card"));
        ModelMemory::lowerThreadPriority();   // (no effect on the main thread's work below; only that the call exists)
    }

    // ======================================================================== look-ahead and cancel (the session by itself)
    std::printf("== a few sentences ahead; cancel\n");
    {
        Session::forgetModels();
        mm.reset();
        Session session;
        const QString text = QStringLiteral("One. Two. Three. Four. Five. Six. Seven. Eight. Nine. Ten.");
        Settings s;
        setScale(0);
        QString e1;
        check(session.start(text, 0, s, &e1), QStringLiteral("(a long text starts)"), e1);
        check(waitFor([&] { return session.generated() >= 2; }), QStringLiteral("(two sentences are made)"));
        settle(600);
        check(session.generated() == 2 && session.maxAhead() <= 2 && session.sentenceCount() == 10,
              QStringLiteral("with the sound standing still only 2 of 10 sentences are made ahead (never the whole text)"),
              QString::number(session.generated()));
        setScale(200);
        QSignalSpy fin(&session, &Session::finished);
        check(waitFor([&] { return !fin.isEmpty(); }) && session.generated() == 10 && session.maxAhead() <= 2,
              QStringLiteral("then the rest follows as the sound plays, never more than 2 ahead"),
              QStringLiteral("generated %1 maxAhead %2 state %3").arg(session.generated()).arg(session.maxAhead()).arg(int(session.state())));

        rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("auto"), 2.5);
        s.model = QStringLiteral("qwen3-tts-1.7b-q8");
        setScale(0);
        check(session.start(text, 0, s, &e1), QStringLiteral("(starts again, the model is slower than real time)"), e1);
        check(session.lookAhead().ahead == 4 && session.lookAhead().prebuffer == 3, QStringLiteral("a model slower than real time: 4 ahead, 3 ready before the sound"));
        check(waitFor([&] { return session.generated() >= 4; }), QStringLiteral("(four are made)"));
        settle(600);
        check(session.generated() == 4 && session.maxAhead() <= 4 && outWritten() >= 3 * 4800, QStringLiteral("it makes 4 ahead and no more; the sound started with 3 ready"),
              QStringLiteral("%1 %2").arg(session.generated()).arg(outWritten()));
        rememberSpeed(QStringLiteral("qwen3-tts-1.7b-q8"), QStringLiteral("auto"), 0.0);
        // cancel while the worker is busy
        session.stop();
        check(session.state() == Session::Idle, QStringLiteral("stop() ends it"));
        qputenv("QBAI_FAKE_SLOW_MS", "150");
        setScale(40);
        QSignalSpy marks(&session, &Session::sentence);
        s.model.clear();
        check(session.start(text, 0, s, &e1), QStringLiteral("(starts with a slow engine)"), e1);
        settle(250);
        QElapsedTimer t;
        t.start();
        session.stop();
        const int n = int(marks.size());
        const qint64 took = t.elapsed();
        settle(1500);
        check(session.state() == Session::Idle && int(marks.size()) == n && took < 1000,
              QStringLiteral("cancel while a sentence is being made: stops at once, no further sentence is announced"),
              QStringLiteral("state %1, signals %2 then %3, took %4 ms").arg(int(session.state())).arg(n).arg(marks.size()).arg(took));
        // 0.100.0: a session that ends while the engine is inside a slow synthesis (the end of the program) is not waited for without limit
        {
            qputenv("QBAI_FAKE_SLOW_MS", "400");
            auto *ending = new Session;
            QString e3;
            const bool started = ending->start(text, 0, s, &e3);
            settle(250);
            QElapsedTimer te;
            te.start();
            delete ending;
            const qint64 gone = te.elapsed();
            check(started && gone < 4500, QStringLiteral("a session deleted while the engine is slow ends within a few seconds (no endless wait)"),
                  QStringLiteral("started %1, %2 ms %3").arg(started).arg(gone).arg(e3));
            qputenv("QBAI_FAKE_SLOW_MS", "150");
        }
        qunsetenv("QBAI_FAKE_SLOW_MS");
        int loaded = 0, loads = 0, dev = 0, thr = 0;
        stats(&loaded, &loads, &dev, &thr);
        check(loaded <= 1, QStringLiteral("(no model is loaded twice)"), QString::number(loaded));
        // no sound device: told, nothing keeps running
        qputenv("QBAI_FAKE_NO_SOUND", "1");
        QSignalSpy failed(&session, &Session::failed);
        setScale(200);
        check(session.start(QStringLiteral("Short one."), 0, s, &e1) && waitFor([&] { return !failed.isEmpty(); }) && session.state() == Session::Idle
                  && failed.value(0).value(0).toString().contains(QLatin1String("no sound output")),
              QStringLiteral("no sound output: the reading ends and the reason is told"), failed.value(0).value(0).toString());
        qunsetenv("QBAI_FAKE_NO_SOUND");
        // an unknown voice of the model: told
        s.voice = QStringLiteral("male2");
        QString e2;
        check(!session.start(text, 0, s, &e2) && e2.contains(QLatin1String("Voice not installed yet")), QStringLiteral("a voice without a clip cannot start; the reason is told"), e2);
        s.voice = QStringLiteral("female1");
        // the device choice reaches the model
        s.device = QStringLiteral("cpu");
        Session::forgetModels();
        mm.reset();
        QSignalSpy fin2(&session, &Session::finished);
        setScale(200);
        check(session.start(QStringLiteral("Short one."), 0, s, &e2) && waitFor([&] { return !fin2.isEmpty(); }), QStringLiteral("(reads on the processor)"), e2);
        stats(&loaded, &loads, &dev, &thr);
        check(dev == 0, QStringLiteral("the device choice \"cpu\" is used"), QString::number(dev));
        s.device = QStringLiteral("gpu:Big Card");
        Session::forgetModels();
        mm.reset();
        fin2.clear();
        check(session.start(QStringLiteral("Short one."), 0, s, &e2) && waitFor([&] { return !fin2.isEmpty(); }), QStringLiteral("(reads on a chosen card)"), e2);
        stats(&loaded, &loads, &dev, &thr);
        check(dev > 0, QStringLiteral("a fixed card is used"), QString::number(dev));
        // 0.103.0 (item 215): another device chosen while the model is loaded: until 0.102.0 it stayed where it was
        const int loadsOnCard = loads;
        s.device = QStringLiteral("cpu");
        s.model = session.usedModelId(); // (the same model: Automatic takes a smaller one for the processor)
        fin2.clear();
        check(session.start(QStringLiteral("Short one."), 0, s, &e2) && waitFor([&] { return !fin2.isEmpty(); }), QStringLiteral("(reads with the model that is loaded)"), e2);
        stats(&loaded, &loads, &dev, &thr);
        check(dev == 0 && loads == loadsOnCard + 1 && loaded == 1, QStringLiteral("item 215: the device changed while the model is loaded: it is loaded again, on the new device"),
              QStringLiteral("device %1, %2 loads, %3 loaded").arg(dev).arg(loads - loadsOnCard).arg(loaded));
        const int loadsThen = loads;
        const QString usedBefore = session.usedModelId();
        fin2.clear();
        check(session.start(QStringLiteral("Short one."), 0, s, &e2) && waitFor([&] { return !fin2.isEmpty(); }), QStringLiteral("(reads once more)"), e2);
        stats(&loaded, &loads, &dev, &thr);
        check(loads == loadsThen, QStringLiteral("... and it stays loaded while the device is the same"), QStringLiteral("%1 loads, %2 loaded, device %3, model %4 (%5)").arg(loads - loadsThen).arg(loaded).arg(dev).arg(session.usedModelId(), usedBefore));
        s.model.clear();
        Session::forgetModels();
        mm.reset();
    }

    // ======================================================================== the page
    std::printf("== the settings page\n");
    {
        Config::instance().reload();
        Settings s = Config::instance().get();
        s.device = QStringLiteral("auto");
        s.model = QStringLiteral("qwen3-tts-1.7b-q8");   // (this catalog has three models; the page names none: the one in use is the setting's)
        s.language.clear();
        Config::instance().set(s);
        auto *page = new ReadAloudPage;
        page->resize(900, 760);
        page->show();
        settle(400);
        QComboBox *lang = page->findChild<QComboBox *>(QStringLiteral("raLanguage"));
        QComboBox *device = page->findChild<QComboBox *>(QStringLiteral("raDevice"));
        QLabel *speed = page->findChild<QLabel *>(QStringLiteral("raSpeed"));
        check(lang && device && speed && !page->findChild<QComboBox *>(QStringLiteral("raModel")) && page->findChild<QWidget *>(QStringLiteral("aiModelForm"))
                  && page->findChild<AiEngineBar *>(),
              QStringLiteral("the page has language, the short model form with the engine line (no model menu of its own), device and the speed (0.100.0)"));
        QStringList greyed;
        for (int i = 0; i < lang->count(); ++i)
            if (!(lang->model()->flags(lang->model()->index(i, 0)) & Qt::ItemIsEnabled))
                greyed << lang->itemData(i).toString();
        greyed.sort();
        bool says = true;
        for (int i = 0; i < lang->count(); ++i)
            if (greyed.contains(lang->itemData(i).toString()))
                says = says && lang->itemText(i).contains(QLatin1String("no model for this language yet"));
        QStringList listed;
        for (int i = 0; i < lang->count(); ++i)
            listed << lang->itemData(i).toString();
        check(greyed.isEmpty() && says && listed == QStringList({QStringLiteral("en"), QStringLiteral("de")}),
              QStringLiteral("languages: English and German, none greyed (0.108.0)"), listed.join(QLatin1Char(' ')));
        // the speed test of the model in use
        qputenv("QBAI_FAKE_SLOW_MS", "80");   // (a piece of 50 ms of sound takes 80 ms)
        page->measure();
        check(waitFor([&] { return speed->text().contains(QLatin1String("Slower than real time")); }, 60000),
              QStringLiteral("the test sentence is measured; slower than real time is said, with the consequence"), speed->text());
        check(speed->text().contains(QLatin1String("a few sentences")), QStringLiteral("... \"generates a few sentences ahead before it plays\""));
        shot(page, QStringLiteral("settings-page-slow"));
        qunsetenv("QBAI_FAKE_SLOW_MS");
        page->measure();
        check(waitFor([&] { return speed->text().startsWith(QLatin1String("Faster than real time")); }), QStringLiteral("a fast model: faster than real time"), speed->text());
        // device
        QStringList dv;
        for (int i = 0; i < device->count(); ++i)
            dv << device->itemData(i).toString();
        check(dv.contains(QStringLiteral("auto")) && dv.contains(QStringLiteral("cpu")) && dv.contains(QStringLiteral("gpu:Small Card")), QStringLiteral("the device list: Automatic, processor, the fake cards"), dv.join(QLatin1Char(' ')));
        device->setCurrentIndex(device->findData(QStringLiteral("gpu:Small Card")));
        settle(300);
        device->setCurrentIndex(device->findData(QStringLiteral("auto")));
        settle(200);
        bool hint = false;
        // 0.100.0 (item 143): the pointer moved from a line of text into the device row's tooltip
        for (QWidget *w : page->findChildren<QWidget *>())
            hint = hint || w->toolTip().contains(QLatin1String("General > AI Models"));
        for (QLabel *l : page->findChildren<QLabel *>())
            hint = hint || l->text().contains(QLatin1String("General > AI Models"));
        check(hint, QStringLiteral("a pointer to the shared AI settings (cores, unload)"));
        shot(page, QStringLiteral("settings-page"));
        lang->setCurrentIndex(lang->findData(QStringLiteral("de")));
        settle(200);
        page->apply();
        check(Config::instance().get().language == QLatin1String("de") && Config::instance().get().voice == presets::byId(Config::instance().get().presetId).voice
                  && presets::byId(Config::instance().get().presetId).language == QLatin1String("de")
                  && QSettings().value(QStringLiteral("readaloud/language")).toString() == QLatin1String("de"),
              QStringLiteral("OK keeps the page's choices per device (the language, and the same voice as a preset of that language, 0.100.0)"));
        delete page;
        s = Config::instance().get();
        s.language.clear();
        s.model.clear();
        Config::instance().set(s);
    }

    // ======================================================================== the toolbar by system and size
    std::printf("== the toolbar by system and size\n");
    {
        QAction *large = w.findChild<QAction *>(QStringLiteral("toolbarSizeLarge"));
        if (large) {
            large->trigger();
            settle(300);
            bool all = w.readAloudBar()->iconSize() == QSize(32, 32) && ctl->voiceButton()->iconSize() == QSize(32, 32);
            check(all, QStringLiteral("the buttons follow the toolbar size setting"), QStringLiteral("%1").arg(w.readAloudBar()->iconSize().width()));
            shot(&w, QStringLiteral("toolbar-large"));
            w.findChild<QAction *>(QStringLiteral("toolbarSizeNormal"))->trigger();
            settle(200);
        }
        QAction *show = w.findChild<QAction *>(QStringLiteral("showBarReadAloud"));
        show->trigger();
        settle(200);
        check(!w.readAloudBar()->isVisible() && !Config::instance().get().barShown, QStringLiteral("View > Toolbars > Read Aloud hides the toolbar"));
        show->trigger();
        settle(200);
        check(w.readAloudBar()->isVisible(), QStringLiteral("... and shows it again"));
    }
    delete wp;
    settle(200);
    {
        QSettings().remove(QStringLiteral("readaloud"));
        Config::forceAndroid(1);
        Config::instance().reload();
        auto *wa = new MainWindow;
        wa->resize(1400, 800);
        wa->show();
        settle(500);
        check(wa->readAloudBar() && !wa->readAloudBar()->isVisible() && !wa->findChild<QAction *>(QStringLiteral("showBarReadAloud"))->isChecked(),
              QStringLiteral("Android (forced by the test switch): the toolbar is hidden by default; the switch is unchecked"));
        wa->findChild<QAction *>(QStringLiteral("showBarReadAloud"))->trigger();
        settle(200);
        check(wa->readAloudBar()->isVisible(), QStringLiteral("... and can be shown"));
        delete wa;
        Config::forceAndroid(-1);
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
