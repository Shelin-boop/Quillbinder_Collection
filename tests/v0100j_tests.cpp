// Read Aloud's settings page, presets and the pronunciation dialog (0.100.0, items 136 and 138): the page's controls reach the engine's
// parameters (a fake libqbai, tests/fakeqbai), the presets (built-in ones protected, add / change / copy / remove / hide, the tick that
// fills the toolbar's drop-down, per language, kept per computer), the emotion x expression grid picks the right style clip, the
// pronunciation list and its dialog (the project's list, the hints per language, Play reads the respelling; struck through without a
// model and a click then opens the download window), the 12 points of File > Options (Read Aloud has its own, the icons are smaller,
// the row fits the small interface), the update from 0.99.0's settings (voice and style -> a built-in preset) and the crash that was
// once seen with Play after opening the page (item 134).
//
//   xvfb-run -a ./qb_v0100j_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/AiModelInfo.h"
#include "core/ModelMemory.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudPresets.h"
#include "core/Zip.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/PronunciationDialog.h"
#include "ui/PronunciationPage.h"
#include "ui/BinderPanel.h"
#include "ui/TextEditor.h"
#include "ui/ReadAloudController.h"
#include "ui/ReadAloudPage.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSlider>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <cmath>
#include <QTimer>
#include <QMessageBox>
#include <QAbstractButton>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::readaloud;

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
static bool waitFor(const std::function<bool()> &cond, int ms = 15000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
    return cond();
}
static void shot(QWidget *w, const QString &name)
{
    settle(250);
    w->grab().save(outDir + QLatin1Char('/') + name + QLatin1String(".png"));
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}
static QByteArray wavFile(int rate, int samples, int amplitude = 3000)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(amplitude * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef void (*OutScale)(double);
typedef void (*LastSynth)(int *, double *, long long *, int *);
typedef long long (*LastVoice)(char *, int, char *, int);
typedef double (*LastPitch)();
static OutStats g_outStats = nullptr;
static OutScale g_outScale = nullptr;
static LastSynth g_lastSynth = nullptr;
static LastVoice g_lastVoice = nullptr;
static LastPitch g_lastPitch = nullptr;
static long long outWritten() { long long v = 0; g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }

struct Run {
    bool ok = false;
    QString error;
    QStringList spoken;
    long long frames = 0;
};
static Run readText(Session &session, const QString &text, const Settings &s, int timeoutMs = 20000)
{
    Run r;
    QSignalSpy fin(&session, &Session::finished), failed(&session, &Session::failed);
    const long long before = outWritten();
    r.ok = session.start(text, 0, s, &r.error);
    if (!r.ok)
        return r;
    const bool done = waitFor([&] { return !fin.isEmpty() || !failed.isEmpty(); }, timeoutMs);
    r.ok = done && failed.isEmpty() && fin.value(0).value(0).toBool();
    if (!failed.isEmpty())
        r.error = failed.value(0).value(0).toString();
    r.spoken = session.spokenTexts();
    r.frames = outWritten() - before;
    return r;
}

template <class T> static T *child(QWidget *w, const char *name) { return w->findChild<T *>(QLatin1String(name)); }

static QAction *findAction(QMenu *m, const QString &name)
{
    for (QAction *a : m->actions())
        if (a->objectName() == name)
            return a;
    return nullptr;
}

static const QString kQwen = QStringLiteral("qwen3-tts-1.7b-q8");

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    const QString work = home.path() + QStringLiteral("/work");
    QDir().mkpath(work);
    const QString catalogFile = work + QStringLiteral("/catalog.json");
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    {
        QJsonArray langs{"en", "de", "es", "fr", "pt", "it", "ru"};
        const QString zero(64, QLatin1Char('0'));
        const QJsonObject model{{"id", kQwen}, {"title", "Qwen3-TTS 1.7B (8-bit)"}, {"kinds", QJsonArray{"tts"}}, {"engine", "qwen3-tts"}, {"languages", langs},
                                {"memoryMB", 80}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "Apache-2.0"},
                                {"files", QJsonArray{QJsonObject{{"name", "talker.gguf"}, {"asset", "t"}, {"size", 2000}, {"sha256", zero}},
                                                     QJsonObject{{"name", "tok.gguf"}, {"asset", "k"}, {"size", 500}, {"sha256", zero}}}}};
        const QJsonObject styles{{"id", "styles-en"}, {"title", "Styles"}, {"kinds", QJsonArray{"stylepack"}}, {"engine", ""}, {"languages", QJsonArray{"en"}}, {"sizeMB", 1},
                                 {"model", "read-aloud-styles-en.zip"}, {"files", QJsonArray{QJsonObject{{"name", "read-aloud-styles-en.zip"}, {"asset", "s"}, {"size", 10}, {"sha256", zero}}}}};
        writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-6"}, {"models", QJsonArray{model, styles}}}).toJson());
    }
    const QString fakeLib = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    QLibrary fake(fakeLib);
    g_outStats = reinterpret_cast<OutStats>(fake.resolve("qbai_fake_out_stats"));
    g_outScale = reinterpret_cast<OutScale>(fake.resolve("qbai_fake_out_set_scale"));
    g_lastSynth = reinterpret_cast<LastSynth>(fake.resolve("qbai_fake_last_synth"));
    g_lastVoice = reinterpret_cast<LastVoice>(fake.resolve("qbai_fake_last_voice"));
    g_lastPitch = reinterpret_cast<LastPitch>(fake.resolve("qbai_fake_last_pitch"));
    if (!g_outStats || !g_outScale || !g_lastSynth || !g_lastVoice || !g_lastPitch) {
        std::printf("FAIL  (the fake engine's functions)\n");
        return 1;
    }
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100jTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100jTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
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
    Config::forceAndroid(0);
    auto install = [&](const QString &id) {
        writeFile(ai::modelDir(id) + QStringLiteral("/talker.gguf"), QByteArray(2000, 'm'));
        writeFile(ai::modelDir(id) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
        writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
    };
    auto uninstall = [&](const QString &id) { QDir(ai::modelDir(id)).removeRecursively(); };

    // ============================================================================================ the update from 0.99.0
    std::printf("== the update from 0.99.0's settings\n");
    {
        QSettings q;
        q.beginGroup(QStringLiteral("readaloud"));
        q.setValue(QStringLiteral("voice"), QStringLiteral("male2"));
        q.setValue(QStringLiteral("style"), QStringLiteral("calm"));
        q.setValue(QStringLiteral("speed"), QStringLiteral("slow"));
        q.endGroup();
        Config::instance().reload();
        const Settings &s = Config::instance().get();
        check(s.presetId == QLatin1String("builtin:en:male2:calm") && s.voice == QLatin1String("male2") && s.point() == StylePoint({3, 1})
                  && std::fabs(s.speedValue() - 0.85) < 1e-6,
              QStringLiteral("a 0.99.0 voice (Male 2) and style (Calm) become the built-in preset of both; the slow speed is kept"), s.presetId);
        check(presets::byId(s.presetId).name == QString::fromUtf8("Male 2 · Calm") && s.summary() == QString::fromUtf8("Male 2 · Calm"),
              QStringLiteral("... and the toolbar's tool tip names it"), s.summary());
        QSettings q2;
        q2.remove(QStringLiteral("readaloud"));
        Config::instance().reload();
        check(Config::instance().get().presetId == QLatin1String("builtin:en:female1:neutral"),
              QStringLiteral("no setting at all: the first voice, neutral"), Config::instance().get().presetId);
    }

    // ============================================================================================ the presets (no window)
    std::printf("== the presets\n");
    presets::resetAll();
    {
        const QList<presets::Preset> b = presets::builtIns(QStringLiteral("en"));
        check(b.size() == 18 && b[0].builtIn && !b[0].hidden, QStringLiteral("today's six voices in three styles are 18 built-in presets per language"), QString::number(b.size()));
        const QList<presets::Preset> tb = presets::toolbarList(QStringLiteral("en"));
        check(tb.size() == 6 && tb[0].name == QString::fromUtf8("Female 1 · Neutral"), QStringLiteral("the neutral ones have the tick from the start"), QString::number(tb.size()));
        const presets::Preset calm = presets::byId(QStringLiteral("builtin:de:female2:calm"));
        check(calm.language == QLatin1String("de") && calm.voice == QLatin1String("female2") && calm.emotion == 3 && calm.expression == 1,
              QStringLiteral("a built-in preset holds its language, voice and the grid point of its style (calm 3/1)"));
        check(presets::byId(QStringLiteral("builtin:en:female1:action")).expression == 5 && presets::byId(QStringLiteral("builtin:en:female1:neutral")).expression == 3,
              QStringLiteral("action is 3/5, neutral 3/3"));
        check(!presets::change(calm) && !presets::remove(calm.id) && presets::byId(calm.id).isValid(), QStringLiteral("a built-in preset can be neither changed nor removed"));
        check(presets::setToolbar(calm.id, true) && presets::toolbarList(QStringLiteral("de")).size() == 7 && presets::toolbarList(QStringLiteral("en")).size() == 6,
              QStringLiteral("its tick can be set, for its language only"));
        check(presets::setHidden(calm.id, true) && presets::byId(calm.id).hidden && presets::toolbarList(QStringLiteral("de")).size() == 6
                  && presets::all(QStringLiteral("de")).size() == 17 && presets::all(QStringLiteral("de"), true).size() == 18,
              QStringLiteral("a built-in preset can be hidden: not in the toolbar, not in the list (but with the hidden ones), and shown again"));
        presets::setHidden(calm.id, false);
        presets::Preset own;
        own.name = QStringLiteral("Narrator");
        own.language = QStringLiteral("en");
        own.voice = QStringLiteral("male1");
        own.emotion = 4;
        own.expression = 2;
        own.speed = 0.9;
        own.pitch = 0.8;
        own.temperature = 0.75;
        own.seed = 42;
        own.sentencePauseMs = 400;
        own.paragraphPauseMs = 1200;
        own.innerPauseFactor = 1.5;
        const QString id = presets::add(own);
        const presets::Preset back = presets::byId(id);
        check(id.startsWith(QLatin1String("own:")) && back.name == QLatin1String("Narrator") && !back.builtIn && back.voice == QLatin1String("male1") && back.emotion == 4
                  && back.expression == 2 && std::fabs(back.speed - 0.9) < 1e-9 && std::fabs(back.pitch - 0.8) < 1e-9 && back.seed == 42 && back.sentencePauseMs == 400
                  && back.paragraphPauseMs == 1200 && std::fabs(back.innerPauseFactor - 1.5) < 1e-9 && std::fabs(back.temperature - 0.75) < 1e-9,
              QStringLiteral("an own preset keeps the voice, the steps, the sliders and the tick"));
        check(presets::all(QStringLiteral("en")).size() == 19 && presets::all(QStringLiteral("de")).size() == 18 && presets::toolbarList(QStringLiteral("en")).last().id == id,
              QStringLiteral("it belongs to its language (not in the German list) and, ticked, is in the toolbar's list"));
        presets::Preset changed = back;
        changed.name = QStringLiteral("Narrator Quiet");
        changed.pitch = 0.9;
        changed.toolbar = false;
        check(presets::change(changed) && presets::byId(id).name == QLatin1String("Narrator Quiet") && std::fabs(presets::byId(id).pitch - 0.9) < 1e-9
                  && !presets::byId(id).toolbar && presets::toolbarList(QStringLiteral("en")).size() == 6,
              QStringLiteral("an own preset can be changed, and its tick switched off takes it out of the toolbar's list"));
        const QString twin = presets::add(own);
        check(presets::byId(twin).name == QLatin1String("Narrator") && presets::copy(id) != QString() && presets::all(QStringLiteral("en")).size() == 21,
              QStringLiteral("two presets never share a name in a language; a copy is an own preset (21 now)"));
        const QString cp = presets::copy(QStringLiteral("builtin:en:female3:action"));
        check(presets::byId(cp).name == QString::fromUtf8("Female 3 · Action copy") && !presets::byId(cp).builtIn && presets::byId(cp).voice == QLatin1String("female3")
                  && presets::byId(cp).expression == 5,
              QStringLiteral("a built-in preset can be copied (the copy is an own one)"), presets::byId(cp).name);
        check(presets::remove(twin) && !presets::byId(twin).isValid() && presets::remove(cp), QStringLiteral("an own preset can be removed"));
        // kept per computer: a new read of the settings finds it
        QSettings().sync();
        check(presets::byId(id).isValid() && QSettings().value(QStringLiteral("readaloud/presets/own")).toString().contains(QLatin1String("Narrator Quiet")),
              QStringLiteral("the presets are kept in the program's settings (per computer)"));
        Settings s;
        presets::apply(s, back);
        check(s.voice == QLatin1String("male1") && s.point() == StylePoint({4, 2}) && std::fabs(s.speedValue() - 0.9) < 1e-9 && s.seed == 42 && s.presetId == id
                  && s.sentencePauseMs == 400 && s.paragraphPauseMs == 1200,
              QStringLiteral("choosing a preset puts its values into the settings that Read Aloud reads with"));
        check(presets::counterpart(QStringLiteral("builtin:en:male2:action"), QStringLiteral("de")) == QLatin1String("builtin:de:male2:action")
                  && presets::counterpart(id, QStringLiteral("de")) == QLatin1String("builtin:de:male1:neutral"),
              QStringLiteral("another language: the same voice and style (an own preset: the same voice, neutral)"));
        presets::remove(id);
    }

    // ============================================================================================ the engine, the clips, the page
    std::printf("== the page's controls reach the engine\n");
    qputenv("QB_AI_ENGINE_LIB", fakeLib.toUtf8());
    install(kQwen);
    // a style pack with a clip per point of the voices used here; each clip's length tells its point
    {
        const QString zip = work + QStringLiteral("/styles-en.zip");
        ZipWriter zw(zip);
        for (const QString &v : {QStringLiteral("female1"), QStringLiteral("male1")})
            for (int e = 1; e <= 5; ++e)
                for (int x = 1; x <= 5; ++x)
                    zw.addFile(QStringLiteral("%1-e%2x%3.wav").arg(v).arg(e).arg(x), wavFile(24000, 1000 + 100 * e + 10 * x + (v == QLatin1String("male1") ? 5 : 0)));
        zw.addFile(QStringLiteral("styles.json"), QJsonDocument(QJsonObject{{"format", 1}, {"text", "The reference text of every clip."}}).toJson());
        zw.close();
        QString err;
        check(installStylePack(zip, QStringLiteral("en"), &err) && stylePackInstalled(QStringLiteral("en")), QStringLiteral("(a style pack with a clip for every point is installed)"), err);
    }
    {
        // the 0.99.0 voice pack: every voice in the three styles (the clips of the toolbar's built-in presets)
        const QString vdir = voicesDir(QStringLiteral("en"));
        for (const QString &v : voiceIds())
            for (const QString &st : styleIds()) {
                writeFile(vdir + QStringLiteral("/") + v + QStringLiteral("-") + st + QStringLiteral(".wav"), wavFile(24000, 500));
                writeFile(vdir + QStringLiteral("/") + v + QStringLiteral("-") + st + QStringLiteral(".txt"), QByteArray("Voice pack text"));
            }
    }
    Config::instance().reload();
    {
        Settings s = Config::instance().get();
        s.language = QStringLiteral("en");
        Config::instance().set(s);
    }
    Session session;
    g_outScale(200);
    {
        auto *page = new ReadAloudPage;
        page->resize(900, 900);
        page->show();
        settle(500);
        waitFor([] { return !Session::shared().measuring(); }, 8000);
        QSlider *emo = child<QSlider>(page, "raEmotion"), *exp = child<QSlider>(page, "raExpression"), *spd = child<QSlider>(page, "raSpeedSlider"),
                *pit = child<QSlider>(page, "raPitch"), *sp = child<QSlider>(page, "raSentencePause"), *pp = child<QSlider>(page, "raParagraphPause"),
                *inn = child<QSlider>(page, "raInnerPause"), *liv = child<QSlider>(page, "raLively");
        QCheckBox *same = child<QCheckBox>(page, "raSameReading");
        QComboBox *voice = child<QComboBox>(page, "raVoice");
        check(emo && exp && spd && pit && sp && pp && inn && liv && same && voice && child<QListWidget>(page, "raPresets") && child<QComboBox>(page, "raLanguage")
                  && child<QWidget>(page, "aiModelForm") && !child<QComboBox>(page, "raModel"),
              QStringLiteral("the page has the language, the model form, the presets list, the voice and the sliders (and no model size menu of its own)"));
        check(!child<QWidget>(page, "aiFormEngine")->isVisible() && !child<QWidget>(page, "aiFormSize")->isVisible() && !child<QWidget>(page, "aiFormLanguage")->isVisible(),
              QStringLiteral("the model part is the short form: no engine, size or language menu while the catalog has one model"));
        check(emo->minimum() == 1 && emo->maximum() == 5 && exp->minimum() == 1 && exp->maximum() == 5, QStringLiteral("emotion and expression have five steps each"));
        shot(page, QStringLiteral("page-default"));

        // the sliders -> Settings
        emo->setValue(2);
        exp->setValue(4);
        spd->setValue(28);   // 1.4
        pit->setValue(18);   // 0.9
        sp->setValue(8);     // 400 ms
        pp->setValue(20);    // 2000 ms
        inn->setValue(5);    // 2.0
        liv->setValue(3);    // 1.05
        same->setChecked(true);
        Settings s = page->shown();
        check(s.point() == StylePoint({2, 4}) && std::fabs(s.speedValue() - 1.4) < 1e-9 && std::fabs(s.pitch - 0.9) < 1e-9 && s.sentencePauseMs == 400 && s.paragraphPauseMs == 2000
                  && std::fabs(s.innerPauseFactor - 2.0) < 1e-9 && std::fabs(s.temperature - ReadAloudPage::livelySteps()[3]) < 1e-9 && s.seed >= 0,
              QStringLiteral("every slider and the tick are in the settings the page shows"));
        check(ReadAloudPage::livelySteps()[2] == 0.0 && ReadAloudPage::livelySteps().size() == 5, QStringLiteral("liveliness: five steps, the middle one the engine's own temperature"));
        page->apply();
        const Settings kept = Config::instance().get();
        check(kept.point() == StylePoint({2, 4}) && std::fabs(kept.pitch - 0.9) < 1e-9 && kept.seed == s.seed, QStringLiteral("OK / Apply keeps them (per computer)"));

        // ... and the engine gets them
        Settings base = kept;
        base.sentencePauseMs = 0;
        base.paragraphPauseMs = 0;
        Run r = readText(session, QStringLiteral("One short sentence."), base);
        int size = 0, calls = 0;
        double temp = -9;
        long long seed = -9;
        g_lastSynth(&size, &temp, &seed, &calls);
        check(r.ok && std::fabs(temp - ReadAloudPage::livelySteps()[3]) < 1e-6 && seed == kept.seed, QStringLiteral("the liveliness step and the fixed seed reach the engine"),
              QStringLiteral("%1 temperature %2 seed %3").arg(r.error).arg(temp).arg(seed));
        check(std::fabs(g_lastPitch() - 0.9) < 1e-6, QStringLiteral("the pitch reaches the engine"), QString::number(g_lastPitch()));
        char clipText[10] = {};
        char said[100] = {};
        const long long clip = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
        check(clip == 1000 + 200 + 40, QStringLiteral("emotion 2 / expression 4 reads with the clip of that point of the voice's 25 style clips"), QString::number(clip));
        Settings fast = base, slow = base;
        fast.speedRate = 1.4;
        slow.speedRate = 0.7;
        const Run rf = readText(session, QStringLiteral("One short sentence."), fast), rs = readText(session, QStringLiteral("One short sentence."), slow);
        check(rf.ok && rs.ok && rs.frames > rf.frames * 3 / 2, QStringLiteral("the speed slider changes how long the reading is (0.7 against 1.4)"),
              QStringLiteral("%1 and %2 frames").arg(rs.frames).arg(rf.frames));
        Settings p0 = base, p1 = base;
        p1.sentencePauseMs = 1500;
        const Run ra = readText(session, QStringLiteral("One. Two. Three."), p0), rb = readText(session, QStringLiteral("One. Two. Three."), p1);
        check(ra.ok && rb.ok && rb.frames > ra.frames + 24000, QStringLiteral("the pause after a sentence reaches the reading (1.5 s of silence per sentence)"),
              QStringLiteral("%1 and %2 frames").arg(ra.frames).arg(rb.frames));
        Settings q0 = base, q1 = base;
        q1.paragraphPauseMs = 3000;
        const Run rc = readText(session, QStringLiteral("One.\nTwo."), q0), rd = readText(session, QStringLiteral("One.\nTwo."), q1);
        check(rc.ok && rd.ok && rd.frames > rc.frames + 24000, QStringLiteral("the pause after a paragraph reaches the reading"), QStringLiteral("%1 and %2 frames").arg(rc.frames).arg(rd.frames));
        // the style clip by the grid: every point of the grid reads with its own clip
        bool all = true;
        QStringList wrong;
        for (int e = 1; e <= 5; ++e)
            for (int x = 1; x <= 5; ++x) {
                emo->setValue(e);
                exp->setValue(x);
                Settings g = page->shown();
                g.sentencePauseMs = g.paragraphPauseMs = 0;
                const Run rr = readText(session, QStringLiteral("Grid."), g);
                const long long c = g_lastVoice(clipText, sizeof clipText, said, sizeof said);
                const QString file = styleClipFile(QStringLiteral("en"), g.voice, g.point());
                if (!rr.ok || c != 1000 + 100 * e + 10 * x || !file.endsWith(QStringLiteral("-e%1x%2.wav").arg(e).arg(x))) {
                    all = false;
                    wrong << QStringLiteral("%1/%2:%3").arg(e).arg(x).arg(c);
                }
            }
        check(all, QStringLiteral("all 25 points of the emotion x expression grid pick their own clip"), wrong.join(QLatin1Char(' ')));
        // the voice menu of the page
        voice->setCurrentIndex(voice->findData(QStringLiteral("male1")));
        emo->setValue(3);
        exp->setValue(3);
        Settings mv = page->shown();
        mv.sentencePauseMs = mv.paragraphPauseMs = 0;
        readText(session, QStringLiteral("Voice."), mv);
        check(g_lastVoice(clipText, sizeof clipText, said, sizeof said) == 1000 + 300 + 30 + 5, QStringLiteral("another voice reads with its own clips"));
        delete page;
    }

    // ============================================================================================ the page's preset buttons and the toolbar
    std::printf("== the presets on the page, the toolbar's drop-down\n");
    presets::resetAll();
    {
        QSettings q;
        q.remove(QStringLiteral("readaloud"));
        Config::instance().reload();
        Settings s = Config::instance().get();
        s.language = QStringLiteral("en");
        Config::instance().set(s);
    }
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
    {
        // the removed models' files reach the list of all models
        writeFile(ai::modelDir(QStringLiteral("pocket-tts-en")) + QStringLiteral("/pocket-tts.gguf"), QByteArray(100, 'p'));
        const QList<ai::RemovedFile> list = ai::removedModelFiles();
        check(list.size() == 1 && list[0].size == 100 && list[0].label.contains(QLatin1String("pocket-tts-en")),
              QStringLiteral("the files that removed models left are in the list of all models"), QString::number(list.size()));
        QDir(ai::modelDir(QStringLiteral("pocket-tts-en"))).removeRecursively();
    }
    {
        ctl->fillMenu();
        int n = 0;
        for (QAction *a : ctl->voiceMenu()->actions())
            n += a->objectName().startsWith(QLatin1String("readAloudPreset:")) ? 1 : 0;
        check(n == 6 && findAction(ctl->voiceMenu(), QStringLiteral("readAloudPreset:builtin:en:female1:neutral"))->isChecked() && findAction(ctl->voiceMenu(), QStringLiteral("readAloudSettings")),
              QStringLiteral("the toolbar's drop-down lists the ticked presets (the six neutral ones), the chosen one checked, and the settings entry"), QString::number(n));
        check(!findAction(ctl->voiceMenu(), QStringLiteral("readAloud:female1")) && !findAction(ctl->voiceMenu(), QStringLiteral("readAloud:fast")),
              QStringLiteral("... and no separate voice, style and speed groups any more"));
        findAction(ctl->voiceMenu(), QStringLiteral("readAloudPreset:builtin:en:female3:neutral"))->trigger();
        check(Config::instance().get().voice == QLatin1String("female3") && Config::instance().get().presetId == QLatin1String("builtin:en:female3:neutral"),
              QStringLiteral("choosing an entry sets the voice and its values"));
        check(ctl->tooltip() == QString::fromUtf8("Female 3 · Neutral"), QStringLiteral("the button's tool tip names the preset"), ctl->tooltip());
    }
    {
        auto *page = new ReadAloudPage;
        page->resize(900, 1000);
        page->show();
        settle(400);
        QListWidget *list = child<QListWidget>(page, "raPresets");
        auto row = [&](const QString &id) {
            for (int i = 0; i < list->count(); ++i)
                if (list->item(i)->data(Qt::UserRole).toString() == id)
                    return i;
            return -1;
        };
        QPushButton *add = child<QPushButton>(page, "raPresetAdd"), *save = child<QPushButton>(page, "raPresetSave"), *copy = child<QPushButton>(page, "raPresetCopy"),
                    *remove = child<QPushButton>(page, "raPresetRemove"), *hide = child<QPushButton>(page, "raPresetHide");
        QLineEdit *name = child<QLineEdit>(page, "raPresetName");
        check(list->count() == 18 && page->currentPresetId() == QLatin1String("builtin:en:female3:neutral") && list->currentRow() == row(page->currentPresetId()),
              QStringLiteral("the list shows the 18 built-in presets of the language with the chosen one selected"), QString::number(list->count()));
        check(!save->isEnabled() && !remove->isEnabled() && copy->isEnabled() && hide->isEnabled(), QStringLiteral("a built-in preset: no Save Changes, no Remove; Copy and Hide are there"));
        // a tick in the list = the toolbar's drop-down
        QListWidgetItem *calm = list->item(row(QStringLiteral("builtin:en:female2:calm")));
        check(calm->checkState() == Qt::Unchecked, QStringLiteral("Calm presets start without the tick"));
        calm->setCheckState(Qt::Checked);
        ctl->fillMenu();
        check(findAction(ctl->voiceMenu(), QStringLiteral("readAloudPreset:builtin:en:female2:calm")) != nullptr, QStringLiteral("a tick puts the preset into the toolbar's drop-down"));
        calm->setCheckState(Qt::Unchecked);
        ctl->fillMenu();
        check(findAction(ctl->voiceMenu(), QStringLiteral("readAloudPreset:builtin:en:female2:calm")) == nullptr, QStringLiteral("... and taking the tick away takes it out again"));
        // Add: from the controls and the name
        child<QSlider>(page, "raPitch")->setValue(16);
        child<QSlider>(page, "raEmotion")->setValue(5);
        child<QSlider>(page, "raExpression")->setValue(2);
        child<QSlider>(page, "raInnerPause")->setValue(1);
        name->setText(QStringLiteral("Bright Reader"));
        add->click();
        const QString id = page->currentPresetId();
        const presets::Preset p = presets::byId(id);
        check(id.startsWith(QLatin1String("own:")) && p.name == QLatin1String("Bright Reader") && p.voice == QLatin1String("female3") && p.emotion == 5 && p.expression == 2
                  && std::fabs(p.pitch - 0.8) < 1e-9 && std::fabs(p.innerPauseFactor - 0.5) < 1e-9 && list->count() == 19 && list->currentRow() == row(id),
              QStringLiteral("Add keeps the voice, the steps and the sliders under the name, and selects it"));
        check(save->isEnabled() && remove->isEnabled() && !hide->isEnabled(), QStringLiteral("an own preset: Save Changes and Remove are there, Hide is not"));
        shot(page, QStringLiteral("page-presets"));
        // change
        child<QSlider>(page, "raPitch")->setValue(22);
        name->setText(QStringLiteral("Bright Reader 2"));
        save->click();
        check(presets::byId(id).name == QLatin1String("Bright Reader 2") && std::fabs(presets::byId(id).pitch - 1.1) < 1e-9, QStringLiteral("Save Changes changes the own preset"));
        // select a built-in one, then back: its values load
        list->setCurrentRow(row(QStringLiteral("builtin:en:male2:action")));
        check(child<QSlider>(page, "raExpression")->value() == 5 && child<QSlider>(page, "raEmotion")->value() == 3 && child<QComboBox>(page, "raVoice")->currentData().toString() == QLatin1String("male2"),
              QStringLiteral("choosing a preset loads its voice and steps into the controls"));
        list->setCurrentRow(row(id));
        check(child<QSlider>(page, "raEmotion")->value() == 5 && child<QSlider>(page, "raPitch")->value() == 22, QStringLiteral("... an own one too"));
        // copy a built-in
        list->setCurrentRow(row(QStringLiteral("builtin:en:female1:calm")));
        copy->click();
        const QString copyId = page->currentPresetId();
        check(presets::byId(copyId).name == QString::fromUtf8("Female 1 · Calm copy") && !presets::byId(copyId).builtIn && list->count() == 20, QStringLiteral("Copy of a built-in preset makes an own one"));
        QTimer::singleShot(150, [] { // Remove asks first (REST-10)
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                if (QAbstractButton *b = box->button(QMessageBox::Yes))
                    b->click();
        });
        remove->click();
        check(!presets::byId(copyId).isValid() && list->count() == 19, QStringLiteral("Remove takes an own preset away (19 left)"), QString::number(list->count()));
        // hide / show
        list->setCurrentRow(row(QStringLiteral("builtin:en:female1:action")));
        hide->click();
        check(row(QStringLiteral("builtin:en:female1:action")) < 0 && list->count() == 18, QStringLiteral("Hide takes a built-in preset out of the list"));
        child<QCheckBox>(page, "raShowHidden")->setChecked(true);
        const int hr = row(QStringLiteral("builtin:en:female1:action"));
        check(hr >= 0 && list->item(hr)->text().contains(QLatin1String("hidden")), QStringLiteral("\"Show hidden\" lists it, marked"));
        list->setCurrentRow(hr);
        check(hide->text() == QLatin1String("Show"), QStringLiteral("... and the button says Show"));
        hide->click();
        child<QCheckBox>(page, "raShowHidden")->setChecked(false);
        check(row(QStringLiteral("builtin:en:female1:action")) >= 0 && !presets::byId(QStringLiteral("builtin:en:female1:action")).hidden, QStringLiteral("Show brings it back"));
        // the language: the same voice of another language, own presets are per language
        QComboBox *lang = child<QComboBox>(page, "raLanguage");
        lang->setCurrentIndex(lang->findData(QStringLiteral("de")));
        settle(200);
        check(page->currentPresetId().startsWith(QLatin1String("builtin:de:")) && list->count() == 18 && row(id) < 0, QStringLiteral("another language: its presets (the same voice), not the own ones of the first"),
              page->currentPresetId());
        delete page;
        w.setFocus();
    }

    // ============================================================================================ the pronunciation list
    std::printf("== the pronunciation list\n");
    {
        Settings s = Config::instance().get();
        s.language = QStringLiteral("en");
        s.voice = QStringLiteral("female1");
        s.emotion = s.expression = 0;
        Config::instance().set(s);
        uninstall(kQwen);
        PronunciationPage page(projectPtr);
        page.resize(600, 400);
        page.show();
        settle(200);
        auto *tbl = page.findChild<QWidget *>(QStringLiteral("pronTable"));
        check(tbl && tbl->isEnabled() && !page.findChild<QWidget *>(QStringLiteral("pronNoProject"))->isVisible(), QStringLiteral("with a project open the page lets the list be edited"));
        page.addEntry({QStringLiteral("Hermione"), QStringLiteral("Her my oh nee")});
        page.addEntry({QStringLiteral("Zoe"), QStringLiteral("Zoh ee")});
        check(page.entries().size() == 2 && projectPtr->pronunciations.isEmpty(), QStringLiteral("entries are added to the page's list; the project gets them with OK / Apply"));
        page.apply();
        check(projectPtr->pronunciations.size() == 2 && Session::shared().pronunciations().size() == 2, QStringLiteral("apply() writes the project's list (and the next reading uses it)"));
        page.removeEntry(0);
        page.apply();
        check(projectPtr->pronunciations.size() == 1 && projectPtr->pronunciations[0].word == QLatin1String("Zoe"), QStringLiteral("an entry can be removed"));
        PronunciationPage none(nullptr);
        none.show();
        check(!none.findChild<QWidget *>(QStringLiteral("pronTable"))->isEnabled() && none.findChild<QWidget *>(QStringLiteral("pronNoProject"))->isVisible(), QStringLiteral("without a project: nothing to edit and a line that says why"));
    }
    {
        // 0.104.0 (item 229): the project is closed while the Options window is open (Live Sync switched on there closes it and opens
        // it again). rc3 wrote into the closed project and crashed; now apply() writes into the same project opened again, or nowhere.
        QString e2;
        auto other = Project::open(projectPtr->folderPath(), &e2);
        check(other != nullptr, QStringLiteral("(the project opened a second time)"), e2);
        if (other) {
            PronunciationPage page(other.get());
            page.addEntry({QStringLiteral("Quill"), QStringLiteral("Kwill")});
            other.reset();
            projectPtr->setPronunciations({});
            page.apply();
            check(projectPtr->pronunciations.size() == 1 && projectPtr->pronunciations[0].word == QLatin1String("Quill"),
                  QStringLiteral("closed and opened again while Options is open: Apply writes into the project open now (229)"));
        }
        QTemporaryDir d3;
        QString e3;
        auto lone = templates::createProject(novel, d3.path(), QStringLiteral("Other"), &e3);
        if (lone) {
            PronunciationPage page(lone.get());
            page.addEntry({QStringLiteral("Ink"), QStringLiteral("Inck")});
            lone.reset();
            const auto before = projectPtr->pronunciations;
            page.apply();
            check(projectPtr->pronunciations == before, QStringLiteral("a page whose project was closed and not opened again writes nowhere (229)"));
        } else {
            check(false, QStringLiteral("(a second project made)"), e3);
        }
    }
    {
        // the dialog: hints per language, edits, Play without a model, with a model
        PronunciationDialog dlg({QStringLiteral("Hermione"), QStringLiteral("Her my oh nee")});
        dlg.show();
        settle(200);
        auto *word = dlg.findChild<QLineEdit *>(QStringLiteral("pronWord"));
        auto *spoken = dlg.findChild<QLineEdit *>(QStringLiteral("pronSpoken"));
        auto *hl = dlg.findChild<QComboBox *>(QStringLiteral("pronHintLanguage"));
        auto *hint = dlg.findChild<QTextBrowser *>(QStringLiteral("pronHint"));
        auto *play = dlg.findChild<QPushButton *>(QStringLiteral("pronPlay"));
        check(word && spoken && hl && hint && play && word->text() == QLatin1String("Hermione") && spoken->text() == QLatin1String("Her my oh nee"), QStringLiteral("the dialog has the word, the respelling, the hints and Play"));
        QSet<QString> texts;
        bool each = true;
        for (int i = 0; i < hl->count(); ++i) {
            hl->setCurrentIndex(i);
            texts.insert(hint->toPlainText());
            each = each && hint->toPlainText().size() > 150;
        }
        check(hl->count() == 2 && texts.size() == 2 && each, QStringLiteral("a help text for English and for German, each its own (0.108.0; Android 0.109.0)"), QString::number(texts.size()));
        hl->setCurrentIndex(hl->findData(QStringLiteral("de")));
        check(hint->toPlainText().contains(QLatin1String("sch")) && PronunciationDialog::hintFor(QStringLiteral("xx")).size() > 50, QStringLiteral("the German hint speaks of German spellings; another language gets the general hint"));
        shot(&dlg, QStringLiteral("pronunciation-dialog"));
        // no model installed: struck through, the click opens File > Options > Read Aloud, where it is downloaded (0.114.0)
        check(!modelUsable() && play->font().strikeOut() && dlg.playStruckThrough(), QStringLiteral("no Read Aloud model installed: Play is struck through"));
        QString section;
        QTimer::singleShot(600, &dlg, [&section] {
            if (OptionsDialog *open = OptionsDialog::shown()) {
                if (auto *p = open->findChild<ReadAloudPage *>(); p && p->isVisible())
                    section = open->windowTitle() + QStringLiteral(", Read Aloud");
                shot(open, QStringLiteral("play-opens-options"));
                open->reject();
            }
        });
        play->click();
        settle(300);
        check(!section.isEmpty() && !OptionsDialog::shown(), QStringLiteral("... and a click on it opens File > Options with the page Read Aloud"), section);
        // the model installed: not struck through, Play reads the respelling (the project's list is not applied to it)
        install(kQwen);
        settle(100);
        dlg.play();   // (refreshes)
        check(modelUsable() && !play->font().strikeOut(), QStringLiteral("the model installed: Play is not struck through"));
        Session::shared().setPronunciations({{QStringLiteral("Her"), QStringLiteral("Hurrr")}});
        QSignalSpy fin(&Session::shared(), &Session::finished);
        spoken->setText(QStringLiteral("Her my oh nee"));
        play->click();
        const bool done = waitFor([&] { return !fin.isEmpty(); });
        check(done && Session::shared().spokenTexts() == QStringList({QStringLiteral("Her my oh nee")}), QStringLiteral("Play reads the respelling as it is with the current voice (not changed by the project's list)"),
              Session::shared().spokenTexts().join(QLatin1Char('|')));
        check(Session::shared().pronunciations().size() == 1, QStringLiteral("... and the project's list is back for the next reading"));
        Session::shared().setPronunciations({});
        shot(&dlg, QStringLiteral("pronunciation-dialog-playing"));
        spoken->setText(QStringLiteral("Her mye oh nee"));
        check(dlg.entry().spoken == QLatin1String("Her mye oh nee") && dlg.entry().word == QLatin1String("Hermione"), QStringLiteral("the dialog gives the edited entry"));
        // the toolbar's reading uses the project's list
        projectPtr->setPronunciations({{QStringLiteral("Lamp"), QStringLiteral("Lump")}});
    }

    // ============================================================================================ File > Options: twelve points
    std::printf("== File > Options\n");
    {
        auto checkRow = [&](const QString &where) {
            OptionsDialog od(&w, 0);
            od.show();
            settle(300);
            auto *icons = od.findChild<QListWidget *>(QStringLiteral("optionPages"));
            QStringList names;
            for (int i = 0; icons && i < icons->count(); ++i)
                names << icons->item(i)->text();
            check(names == QStringList({QStringLiteral("General"), QStringLiteral("Editing"), QStringLiteral("Behaviors"), QStringLiteral("Appearance"), QStringLiteral("Corrections"),
                                        QStringLiteral("Keyboard"), QStringLiteral("Sharing"), QStringLiteral("Backup"), QStringLiteral("Encryption"), QStringLiteral("Live Sync"),
                                        QStringLiteral("Read Aloud"), QStringLiteral("Extras")}),
                  QStringLiteral("%1: the icon row has twelve points, Read Aloud its own before Extras").arg(where), names.join(QLatin1String(", ")));
            check(icons->iconSize().width() < 32, QStringLiteral("%1: the icons are smaller than before (32 px)").arg(where), QString::number(icons->iconSize().width()));
            QFontMetrics fm(icons->font());
            bool fits = true;
            QString wide;
            for (int i = 0; i < icons->count(); ++i)
                if (fm.horizontalAdvance(icons->item(i)->text()) > icons->item(i)->sizeHint().width() - 8) {
                    fits = false;
                    wide = icons->item(i)->text();
                }
            check(fits, QStringLiteral("%1: every name fits its cell").arg(where), wide);
            const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
            check(icons->minimumWidth() <= 700 && od.minimumSizeHint().width() <= 900 && od.minimumSizeHint().width() <= screen.width(),
                  QStringLiteral("%1: the row needs at most 700 px (it scrolls beyond), the window %2 px (the screen has %3)").arg(where).arg(od.minimumSizeHint().width()).arg(screen.width()));
            // 0.103.0 (item 209): the whole row is seen, without a scroll bar; only a window that is too narrow even for small names scrolls it
            check(!icons->horizontalScrollBar()->isVisible() && icons->visualItemRect(icons->item(icons->count() - 1)).right() <= icons->viewport()->width(),
                  QStringLiteral("%1: all points are seen at once, without a scroll bar").arg(where),
                  QStringLiteral("the last ends at %1 of %2").arg(icons->visualItemRect(icons->item(icons->count() - 1)).right()).arg(icons->viewport()->width()));
            od.resize(qMax(400, od.minimumSizeHint().width()), 600);
            settle(200);
            check(icons->horizontalScrollBarPolicy() == Qt::ScrollBarAsNeeded || icons->visualItemRect(icons->item(icons->count() - 1)).right() <= icons->viewport()->width(),
                  QStringLiteral("%1: in a narrow window the row fits or scrolls").arg(where));
            od.resize(1080, 760);
            settle(200);
            const QStringList general = od.pageNames(OptionsDialog::SGeneral);
            check(!general.contains(QStringLiteral("Read Aloud")) && od.pageNames(OptionsDialog::SReadAloud) == QStringList({QStringLiteral("Voice"), QStringLiteral("Pronunciation")}),
                  QStringLiteral("%1: Read Aloud is no page of General; its point has Voice and Pronunciation").arg(where), od.pageNames(OptionsDialog::SReadAloud).join(QLatin1Char(',')));
            od.showSection(OptionsDialog::SReadAloud, QStringLiteral("Voice"));
            settle(300);
            shot(&od, QStringLiteral("options-read-aloud-") + where.left(5).trimmed().replace(QLatin1Char(' '), QLatin1Char('_')));
            od.showSection(OptionsDialog::SReadAloud, QStringLiteral("Pronunciation"));
            settle(300);
            auto *pp = od.findChild<PronunciationPage *>(QStringLiteral("pronunciationPage"));
            check(pp && pp->isVisible() && pp->findChild<QWidget *>(QStringLiteral("pronTable"))->isEnabled(), QStringLiteral("%1: Pronunciation shows the open project's list").arg(where));
            shot(&od, QStringLiteral("options-pronunciation-") + where.left(5).trimmed().replace(QLatin1Char(' '), QLatin1Char('_')));
            od.reject();
        };
        checkRow(QStringLiteral("normal interface"));
        w.setSmallInterface(true);
        settle(400);
        checkRow(QStringLiteral("small interface"));
        w.setSmallInterface(false);
        settle(300);
    }

    // ============================================================================================ item 134: the page and Play
    std::printf("== the page and Play (item 134)\n");
    {
        Settings s = Config::instance().get();
        s.settingsOpened = true;
        Config::instance().set(s);
        // the window opens File > Options when Play finds no model (modal): answered by a timer
        auto closeModal = std::make_shared<std::function<void()>>();
        *closeModal = [closeModal] {
            if (QWidget *m = QApplication::activeModalWidget())
                m->close();
            QTimer::singleShot(400, [closeModal] { (*closeModal)(); });
        };
        QTimer::singleShot(400, [closeModal] { (*closeModal)(); });
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 0)
                uninstall(kQwen);
            else
                install(kQwen);
            OptionsDialog od(&w, 0);
            od.show();
            od.showSection(OptionsDialog::SReadAloud, QStringLiteral("Voice"));
            settle(400);
            ctl->playAction()->trigger();   // Play pressed with the new page open
            settle(1200);
            ctl->stopReading();
            settle(300);
            od.showSection(OptionsDialog::SReadAloud, QStringLiteral("Pronunciation"));
            settle(200);
            od.reject();
            check(true, pass == 0 ? QStringLiteral("the page opened and Play pressed with the model absent: no crash")
                                  : QStringLiteral("... and with the model present: no crash"));
        }
        *closeModal = [] {};   // (a timer that is still queued calls it)
        waitFor([] { return Session::shared().state() == Session::Idle; }, 8000);
    }
    // 0.100.0: closing the project ends a reading that its window started
    {
        install(kQwen);
        qputenv("QBAI_FAKE_SLOW_MS", "200");
        BinderItem *textItem = nullptr;
        projectPtr->root()->forEach([&](BinderItem *it) {
            if (!textItem && it->hasText() && !it->isFolder())
                textItem = it;
        });
        if (auto *binder = w.findChild<BinderPanel *>(); binder && textItem) {
            binder->select({textItem}, true);
            settle(300);
        }
        if (TextEditor *ed = w.handwritingEditor())
            ed->document()->setPlainText(QStringLiteral("One sentence here. Another sentence there. A third one follows. And a fourth. A fifth ends it."));
        if (TextEditor *ed = w.handwritingEditor()) {
            QTextCursor c = ed->textCursor();
            c.setPosition(0);
            ed->setTextCursor(c);
        }
        settle(100);
        QSignalSpy said(ctl, &readaloud::Controller::message);
        ctl->playAction()->trigger();
        const bool reading = waitFor([] { return Session::shared().state() != Session::Idle; }, 5000);
        check(reading, QStringLiteral("(a reading runs before the project is closed)"),
              QStringLiteral("item %1 editor %2 ready %3 text '%4'").arg(textItem != nullptr).arg(w.handwritingEditor() != nullptr).arg(ctl->ready())
                  .arg(w.handwritingEditor() ? w.handwritingEditor()->document()->toPlainText().left(30) : QString()) + (said.isEmpty() ? QString() : said.first().value(0).toString()));
        check(w.closeProject() && Session::shared().state() == Session::Idle,
              QStringLiteral("closing the project stops the reading that its window started"), QString::number(int(Session::shared().state())));
        // ... and so does the end of the window while it reads (the program's one session goes on with no window to show it)
        QTemporaryDir projDir2;
        QString err2;
        auto proj2 = templates::createProject(novel, projDir2.path(), QStringLiteral("Lamp2"), &err2);
        if (proj2) {
            w.adoptProject(std::move(proj2));
            settle(300);
            BinderItem *item2 = nullptr;
            w.project()->root()->forEach([&](BinderItem *it) {
                if (!item2 && it->hasText() && !it->isFolder())
                    item2 = it;
            });
            if (auto *binder = w.findChild<BinderPanel *>(); binder && item2) {
                binder->select({item2}, true);
                settle(300);
            }
            if (TextEditor *ed = w.handwritingEditor()) {
                ed->document()->setPlainText(QStringLiteral("One sentence here. Another sentence there. A third one follows. And a fourth. A fifth ends it."));
                QTextCursor c = ed->textCursor();
                c.setPosition(0);
                ed->setTextCursor(c);
            }
            ctl->playAction()->trigger();
            const bool again = waitFor([] { return Session::shared().state() != Session::Idle; }, 5000);
            delete wp;
            wp = nullptr;
            check(again && Session::shared().state() == Session::Idle, QStringLiteral("closing the window stops the reading that it started"),
                  QStringLiteral("started %1, state %2").arg(again).arg(int(Session::shared().state())));
        }
        qunsetenv("QBAI_FAKE_SLOW_MS");
    }
    if (wp) {
        shot(&w, QStringLiteral("window"));
        delete wp;
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
