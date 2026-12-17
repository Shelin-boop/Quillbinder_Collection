// Read Aloud's small voices (0.102.0, item 199; Kokoro before), without a window: the program's catalog entries, which model reads
// (Automatic by the graphics card, the speed test and the memory; the settings), the controls a small voice cannot do, the model
// through a stand-in for libqbvoice (tests/fakeqbvoice), a reading through the Session (the fake libqbai makes the sound).
// Real voices: QB_V0100I_REAL_LIB names a built libqbvoice, QB_V0100I_REAL_DIR a folder with a folder per catalog id (pocket-en,
// phonon-en, ...) that holds the model's files: every voice of each reads a sentence; skipped with a line when they are not set.
//
//   xvfb-run -a ./qb_v0100i_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/SystemMemory.h"
#include "core/VoiceEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstdio>

using namespace qb;
using namespace qb::readaloud;

static int failures = 0;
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
static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
    return cond();
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QByteArray wavFile(int rate, int samples)
{
    QByteArray d;
    auto le = [&](quint32 v, int n) { for (int i = 0; i < n; ++i) d.append(char((v >> (8 * i)) & 0xff)); };
    d += "RIFF"; le(36 + samples * 2, 4); d += "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(rate, 4); le(rate * 2, 4); le(2, 2); le(16, 2);
    d += "data"; le(samples * 2, 4);
    for (int i = 0; i < samples; ++i) le(quint16(qint16(3000 * ((i / 20) % 2 ? 1 : -1))), 2);
    return d;
}

// ---- the entries of the checks' catalog
static QJsonObject fileEntry(const QString &name, qint64 size)
{
    return QJsonObject{{"name", name}, {"asset", name}, {"size", size}, {"sha256", QString(64, QLatin1Char('0'))}};
}
static const QStringList kVoices = {QStringLiteral("anna"), QStringLiteral("bella"), QStringLiteral("cora"), QStringLiteral("dan"), QStringLiteral("eric"), QStringLiteral("finn")};
static QJsonObject smallEntry(const QString &id, const QString &engine, const QString &language)
{
    const QString weights = engine == QLatin1String("phonon") ? QStringLiteral("model.q8.gguf") : QStringLiteral("model.safetensors");
    QJsonArray files{fileEntry(weights, 1000), fileEntry(QStringLiteral("tokenizer.json"), 20)};
    for (const QString &v : kVoices)
        files.append(fileEntry(QStringLiteral("voice-%1.safetensors").arg(v), 30));
    return QJsonObject{{"id", id}, {"title", id}, {"kinds", QJsonArray{"tts"}}, {"engine", engine}, {"languages", QJsonArray{language}},
                       {"voices", QJsonArray::fromStringList(kVoices)}, {"memoryMB", 50}, {"sizeMB", 1}, {"model", weights}, {"license", "CC-BY-4.0"},
                       {"files", files}};
}
static QJsonObject qwenEntry(const QString &id, int memoryMB)
{
    return QJsonObject{{"id", id}, {"title", id}, {"kinds", QJsonArray{"tts"}}, {"engine", "qwen3-tts"},
                       {"languages", QJsonArray{"en", "de", "es", "fr", "pt", "it", "ru"}}, {"memoryMB", memoryMB}, {"sizeMB", 2}, {"model", "talker.gguf"},
                       {"extra", "tok.gguf"}, {"license", "Apache-2.0"},
                       {"files", QJsonArray{fileEntry(QStringLiteral("talker.gguf"), 2000), fileEntry(QStringLiteral("tok.gguf"), 500)}}};
}
static const char *const kBig = "qwen3-tts-1.7b-q8", *const kMiddle = "qwen3-tts-0.6b-q8";
static QJsonObject testCatalog(int bigMB = 5000, int middleMB = 2500)
{
    return QJsonObject{{"format", 1}, {"release", "models-5"},
                       {"models", QJsonArray{qwenEntry(QLatin1String(kBig), bigMB), qwenEntry(QLatin1String(kMiddle), middleMB),
                                             smallEntry(QStringLiteral("pocket-en"), QStringLiteral("pocket-tts"), QStringLiteral("en")),
                                             smallEntry(QStringLiteral("pocket-de"), QStringLiteral("pocket-tts"), QStringLiteral("de")),
                                             smallEntry(QStringLiteral("phonon-en"), QStringLiteral("phonon"), QStringLiteral("en"))}}};
}
static void install(const QString &id, const QByteArray &head = QByteArray())
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(id);
    if (!m)
        return;
    QDir(ai::modelDir(id)).removeRecursively();
    for (const ai::CatalogFile &f : m->files)
        writeFile(ai::modelDir(id) + QLatin1Char('/') + f.name, (f.name == m->model ? head : QByteArray()).leftJustified(int(f.size), 'x'));
    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
}
static void uninstall(const QString &id) { QDir(ai::modelDir(id)).removeRecursively(); }
static void uninstallAll()
{
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        uninstall(m.id);
}
static void forgetSpeeds()
{
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        for (const char *d : {"auto", "cpu"})
            rememberSpeed(m.id, QLatin1String(d), 0.0);
}

static QString g_source, g_build, g_work, g_voiceLib;

struct Run {
    bool ok = false;
    QString error;
    QStringList spoken;
};
static Run readText(Session &session, const QString &text, const Settings &s, int timeoutMs = 30000)
{
    Run r;
    QSignalSpy fin(&session, &Session::finished), failed(&session, &Session::failed);
    r.ok = session.start(text, 0, s, &r.error);
    if (!r.ok)
        return r;
    const bool done = waitFor([&] { return !fin.isEmpty() || !failed.isEmpty(); }, timeoutMs);
    r.ok = done && failed.isEmpty() && fin.value(0).value(0).toBool();
    if (!failed.isEmpty())
        r.error = failed.value(0).value(0).toString();
    r.spoken = session.spokenTexts();
    return r;
}
static Settings quietSettings(const QString &engine = QStringLiteral("auto"), const QString &language = QStringLiteral("en"))
{
    Settings s;
    s.language = language;
    s.device = QStringLiteral("cpu");
    s.sentencePauseMs = 0;
    s.paragraphPauseMs = 0;
    s.engine = engine;
    return s;
}
// a reading of Qwen3-TTS needs a reference clip
static void installClips()
{
    writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 300));
    writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.txt"), "Voice pack text neutral");
}
// the settings every check of this file starts from; returns false without the stand-in engines
static bool setUp(const QTemporaryDir &home)
{
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QLatin1String("/run")).toUtf8());
    QDir().mkpath(home.path() + QLatin1String("/run"));
    QFile::setPermissions(home.path() + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    g_source = QStringLiteral(QB_TEST_SOURCE_DIR);
    g_build = QStringLiteral(QB_TEST_BUILD_DIR);
    g_work = home.path() + QStringLiteral("/work");
    g_voiceLib = g_build + QStringLiteral("/tests/fake-voice-engine/" QB_TEST_QBVOICE "");
    qputenv("QB_VOICE_ENGINE_LIB", g_voiceLib.toUtf8());
    qputenv("QB_AI_ENGINE_LIB", (g_build + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "")).toUtf8());
    const QString catalogFile = g_work + QStringLiteral("/catalog.json");
    writeFile(catalogFile, QJsonDocument(testCatalog()).toJson());
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    return QFileInfo::exists(g_voiceLib);
}

typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
static OutStats g_outStats = nullptr;
static long long outWritten() { long long v = 0; g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }
typedef const char *(*FakeLast)();
static FakeLast g_last = nullptr, g_lastText = nullptr;
static QStringList lastCall() { return QString::fromUtf8(g_last()).split(QLatin1Char('|')); }   // family, language, voice, liveliness, seed

// ======================================================================================================== the catalog

static void catalogTests()
{
    std::printf("== the program's catalog (resources/ai/models.json)\n");
    QString err;
    const ai::Catalog cat = ai::Catalog::fromJson(readAll(g_source + QStringLiteral("/resources/ai/models.json")), &err);
    check(!cat.models.isEmpty(), QStringLiteral("(the catalog is read)"), err);
    const QStringList languages = {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("fr"), QStringLiteral("es"), QStringLiteral("it"), QStringLiteral("pt"), QStringLiteral("nl")};
    for (const QString &l : languages) {
        const ai::CatalogModel *m = cat.model(QStringLiteral("pocket-") + l);
        check(m && m->engine == QLatin1String("pocket-tts") && m->engineKind() == QBAI_TTS_POCKET && m->is(QStringLiteral("tts")) && m->languages == QStringList{l} && m->license == QLatin1String("CC-BY-4.0")
                  && !m->nonCommercial && m->memoryMB > 0 && m->published(),
              QStringLiteral("Pocket TTS has a model for \"%1\": CC BY 4.0, published with checksums").arg(l));
    }
    const ai::CatalogModel *ph = cat.model(QStringLiteral("phonon-en"));
    check(ph && ph->engineKind() == QBAI_TTS_PHONON && ph->languages == QStringList{QStringLiteral("en")} && ph->license == QLatin1String("Apache-2.0") && ph->published(),
          QStringLiteral("Phonon: English, Apache-2.0, published with checksums"));
    for (const ai::CatalogModel &m : cat.models) {
        if (!isSmallVoice(&m))
            continue;
        QStringList names;
        bool https = true;
        for (const ai::CatalogFile &f : m.files) {
            names << f.name;
            https = https && f.url.startsWith(QLatin1String("https://huggingface.co/")) && f.url.contains(QLatin1String("/resolve/")) && !f.url.contains(QLatin1String("/resolve/main/")) && f.size > 0;
        }
        bool voices = m.voices.size() == 6 && QSet<QString>(m.voices.cbegin(), m.voices.cend()).size() == 6;
        for (const QString &v : m.voices)
            voices = voices && names.contains(QStringLiteral("voice-%1.safetensors").arg(v));
        check(voices && names.contains(m.model) && names.contains(QStringLiteral("tokenizer.json")), QStringLiteral("%1: six voices, each with its file, the weights and the tokenizer").arg(m.id), names.join(QLatin1Char(' ')));
        check(https, QStringLiteral("%1: every file at an address that names a fixed state of the model (no \"main\")").arg(m.id));
        // (voices whose recordings may not be used commercially, or that have no stated license, are never offered)
        bool clean = true;
        for (const char *never : {"cosette", "jean", "juergen", "rafael", "giovanni", "lola", "daan"})
            clean = clean && !m.voices.contains(QLatin1String(never)) && !names.contains(QStringLiteral("voice-%1.safetensors").arg(QLatin1String(never)));
        check(clean, QStringLiteral("%1: no voice without a license that allows it").arg(m.id));
    }
    const ai::CatalogModel *big = cat.model(QLatin1String(kBig)), *middle = cat.model(QLatin1String(kMiddle));
    check(big && middle && middle->engine == QLatin1String("qwen3-tts") && middle->memoryMB < 3300 && middle->memoryMB < big->memoryMB && middle->languages == big->languages && middle->published(),
          QStringLiteral("Qwen3-TTS 0.6B is there again, for a graphics card of 4 GB (it needs %1 MB)").arg(middle ? middle->memoryMB : 0));
    bool gone = true;
    for (const ai::CatalogModel &m : cat.models)
        gone = gone && !m.id.startsWith(QLatin1String("kokoro")) && m.engine != QLatin1String("kokoro");
    check(gone && isRetiredModel(QStringLiteral("kokoro-en")) && isRetiredModel(QStringLiteral("pocket-tts-en")) && !isRetiredModel(QStringLiteral("pocket-en")) && !isRetiredModel(QLatin1String(kMiddle)),
          QStringLiteral("Kokoro is gone, and what it left on the disk counts as a model that is gone"));
    check(languageHasModel(QStringLiteral("nl")) && languageHasVoice(QStringLiteral("nl"), cat) && !languageHasVoice(QStringLiteral("pl"), cat), QStringLiteral("Read Aloud speaks Dutch now, and Polish not"));
}

// ======================================================================================================== the choice

static void choiceTests()
{
    std::printf("== which model reads\n");
    sysmem::setFakeRam(sysmem::Figures{qint64(16) << 30, qint64(12) << 30}); // (the same on every machine)
    QList<ai::Device> none;
    ai::Device cpu, card;
    cpu.name = QStringLiteral("Processor (CPU)");
    card.gpu = true;
    card.id = QStringLiteral("Vulkan0");
    card.name = QStringLiteral("Test Card");
    card.total = qint64(8192) << 20;
    auto cards = [&](int freeMB) {
        card.free = qint64(freeMB) << 20;
        return QList<ai::Device>{cpu, card};
    };
    Settings s = quietSettings();
    s.device = QStringLiteral("auto");
    auto choice = [&](const Settings &st, const QList<ai::Device> &devices, bool onlyInstalled) {
        const EngineChoice c = chooseEngine(st, devices, onlyInstalled);
        return QStringLiteral("%1 %2%3").arg(c.model ? c.model->id : QStringLiteral("-"), c.reason, c.small ? QStringLiteral(" small") : QString());
    };
    auto is = [&](const QString &got, const char *want, const QString &what) { check(got == QLatin1String(want), what, got); };
    uninstallAll();
    forgetSpeeds();
    is(choice(s, none, true), "- none", QStringLiteral("nothing installed: no model"));
    // what the page would download
    is(choice(s, cards(7000), false), "qwen3-tts-1.7b-q8 default", QStringLiteral("for a card with 7 GB free: Qwen3-TTS 1.7B"));
    is(choice(s, cards(3200), false), "qwen3-tts-0.6b-q8 default", QStringLiteral("for a card of 4 GB (3.2 GB free): Qwen3-TTS 0.6B"));
    is(choice(s, cards(1500), false), "pocket-en memory small", QStringLiteral("for a card with 1.5 GB free: Pocket TTS on the processor"));
    is(choice(s, none, false), "pocket-en memory small", QStringLiteral("without a graphics card: Pocket TTS"));
    {
        rememberSpeed(QStringLiteral("pocket-en"), QStringLiteral("cpu"), 1.3);
        is(choice(s, none, false), "phonon-en memory small", QStringLiteral("a very slow computer (Pocket TTS slower than real time), English: Phonon"));
        Settings d = s;
        d.language = QStringLiteral("de");
        rememberSpeed(QStringLiteral("pocket-de"), QStringLiteral("cpu"), 1.3);
        is(choice(d, none, false), "pocket-de memory small", QStringLiteral("... German: Pocket TTS all the same (Phonon speaks English only)"));
        d.language = QStringLiteral("ru");
        is(choice(d, none, false), "qwen3-tts-0.6b-q8 default", QStringLiteral("Russian without a graphics card: the smaller Qwen3-TTS (no small voice speaks it)"));
        forgetSpeeds();
    }
    // what reads with everything installed
    for (const ai::CatalogModel &m : ai::Catalog::builtIn().models)
        install(m.id);
    is(choice(s, cards(7000), true), "qwen3-tts-1.7b-q8 default", QStringLiteral("everything installed, a card with 7 GB free: 1.7B reads"));
    is(choice(s, cards(3200), true), "qwen3-tts-0.6b-q8 default", QStringLiteral("... with 3.2 GB free: 0.6B"));
    is(choice(s, none, true), "pocket-en memory small", QStringLiteral("... no card: Pocket TTS"));
    rememberSpeed(QLatin1String(kBig), QStringLiteral("auto"), 1.4);
    is(choice(s, cards(7000), true), "qwen3-tts-0.6b-q8 default", QStringLiteral("1.7B measured slower than real time: 0.6B"));
    rememberSpeed(QLatin1String(kMiddle), QStringLiteral("auto"), 1.2);
    is(choice(s, cards(7000), true), "pocket-en slow small", QStringLiteral("both measured slower: Pocket TTS, and the reason says so"));
    check(chooseEngine(s, cards(7000), true).text.contains(QLatin1String("Pocket TTS")), QStringLiteral("... in words"), chooseEngine(s, cards(7000), true).text);
    forgetSpeeds();
    {
        Settings c = s;
        c.device = QStringLiteral("cpu");
        rememberSpeed(QLatin1String(kBig), QStringLiteral("cpu"), 0.7);
        is(choice(c, none, true), "qwen3-tts-1.7b-q8 default", QStringLiteral("a processor that was measured fast enough for 1.7B: 1.7B reads on it"));
        forgetSpeeds();
    }
    // the writer's choice
    for (const auto &[engine, want] : {std::pair("qwen", "qwen3-tts-0.6b-q8 setting"), std::pair("pocket", "pocket-en setting small"), std::pair("phonon", "phonon-en setting small")}) {
        Settings o = s;
        o.engine = QLatin1String(engine);
        is(choice(o, cards(3200), true), want, QStringLiteral("the setting \"%1\" is followed").arg(QLatin1String(engine)));
    }
    {
        Settings o = s;
        o.engine = QStringLiteral("qwen");
        o.model = QLatin1String(kBig);
        is(choice(o, cards(3200), true), "qwen3-tts-1.7b-q8 setting", QStringLiteral("the size of Qwen3-TTS the writer chose is used, whatever fits"));
        o.model.clear();
        is(choice(o, cards(500), true), choice(o, cards(500), true).toUtf8().constData(), QStringLiteral("(a card without room)"));
        check(chooseEngine(o, cards(500), true).model != nullptr, QStringLiteral("... and Qwen3-TTS chosen without room on the card keeps an installed model: the load rule says why (READALOUD-6)"));
        o.engine = QStringLiteral("phonon");
        o.language = QStringLiteral("de");
        is(choice(o, none, true), "- none", QStringLiteral("Phonon chosen and a German text: no model"));
        o.engine = QStringLiteral("kokoro");
        o.clamp();
        check(o.engine == QLatin1String("auto"), QStringLiteral("an older setting \"kokoro\" becomes Automatic"));
    }
    // only some are there
    uninstallAll();
    install(QLatin1String(kBig));
    is(choice(s, none, true), "qwen3-tts-1.7b-q8 default", QStringLiteral("only 1.7B installed and no card: it reads all the same, as before"));
    install(QStringLiteral("phonon-en"));
    is(choice(s, none, true), "phonon-en memory small", QStringLiteral("1.7B and Phonon: Phonon"));
    uninstallAll();
    install(QStringLiteral("phonon-en"));
    is(choice(s, none, true), "phonon-en default small", QStringLiteral("only Phonon: Phonon"));
    check(speedTestModel(s) && speedTestModel(s)->id == QLatin1String("phonon-en"), QStringLiteral("the speed test measures the model that reads"));
    {
        QString why;
        check(modelUsable(&why), QStringLiteral("Play is there with a small voice alone"), why);
        qputenv("QB_VOICE_ENGINE_LIB", QByteArray("/nonexistent/" QB_TEST_QBVOICE ""));
        check(!modelUsable(&why) && !why.isEmpty() && !chooseEngine(s, none, true).model, QStringLiteral("... not without the engine of the small voices, and the reason is told"), why);
        qputenv("QB_VOICE_ENGINE_LIB", g_voiceLib.toUtf8());
    }
    // the voices and the controls
    const ai::CatalogModel *pe = ai::Catalog::builtIn().model(QStringLiteral("pocket-en"));
    check(pe && smallVoiceName(*pe, QStringLiteral("female1")) == QLatin1String("anna") && smallVoiceName(*pe, QStringLiteral("female3")) == QLatin1String("cora")
              && smallVoiceName(*pe, QStringLiteral("male1")) == QLatin1String("dan") && smallVoiceName(*pe, QStringLiteral("male3")) == QLatin1String("finn"),
          QStringLiteral("the six voices of the page are the model's six voices, in their order"));
    const Controls small = controlsFor(true), all = controlsFor(false);
    check(!small.style && !small.emotionExpression && small.liveliness && small.seed && small.speed && small.pitch && small.pauses && small.innerPauses && small.voices == voiceIds(),
          QStringLiteral("a small voice: no style, emotion and expression; all voices and everything else"));
    check(all.style && all.emotionExpression && all.voices == voiceIds(), QStringLiteral("Qwen3-TTS: everything"));
    check(engineIds() == QStringList({QStringLiteral("auto"), QStringLiteral("qwen"), QStringLiteral("pocket"), QStringLiteral("phonon")}), QStringLiteral("the choices are Automatic, Qwen3-TTS, Pocket TTS and Phonon"));
}

// ======================================================================================================== the model

static void modelTests()
{
    std::printf("== the model through the stand-in for libqbvoice\n");
    uninstallAll();
    install(QStringLiteral("pocket-de"));
    install(QStringLiteral("phonon-en"));
    const ai::CatalogModel *cm = ai::Catalog::builtIn().model(QStringLiteral("pocket-de"));
    modelmem::ModelMemory mm;
    ai::Model model(QStringLiteral("read-aloud:pocket-de"), &mm);
    QString err;
    const ai::ModelFiles files = ai::modelFiles(*cm);
    check(files.kind == QBAI_TTS_POCKET && files.language == QLatin1String("de") && files.memoryBytes == qint64(50) << 20, QStringLiteral("the files of a small voice: kind 5, its language, the catalog's memory figure"));
    check(model.load(files, QStringLiteral("auto"), &err), QStringLiteral("it loads"), err);
    QStringList names = model.voices();
    check(model.isLoaded() && model.sampleRate() == 24000 && names == kVoices && !model.device().gpu && !model.canCloneVoice() && model.languages() == QStringList{QStringLiteral("de")},
          QStringLiteral("24,000 Hz, its six voices, on the processor"), names.join(QLatin1Char(' ')));
    check(mm.isLoaded(QStringLiteral("read-aloud:pocket-de")), QStringLiteral("it is registered with the memory rule like every model"));
    ai::Voice voice;
    voice.preset = QStringLiteral("eric");
    QVector<float> pcm;
    ai::SynthOptions o;
    check(model.synthesize(QStringLiteral("Zwei Wörter"), QStringLiteral("de"), voice, nullptr, nullptr, &pcm, &err, o) && pcm.size() == 4800, QStringLiteral("a text is made"), err);
    check(lastCall() == QStringList({QStringLiteral("pocket"), QStringLiteral("de"), QStringLiteral("eric"), QStringLiteral("1.00"), QStringLiteral("-1")}) && QString::fromUtf8(g_lastText()) == QStringLiteral("Zwei Wörter"),
          QStringLiteral("the engine got the language, the voice, the model's own liveliness and no seed"), lastCall().join(QLatin1Char('|')));
    o.temperature = 1.2;
    o.seed = 7;
    model.synthesize(QStringLiteral("Wort"), QStringLiteral("de"), voice, nullptr, nullptr, &pcm, &err, o);
    check(lastCall().value(3) == QLatin1String("1.33") && lastCall().value(4) == QLatin1String("7"), QStringLiteral("the liveliness in relation to Qwen3-TTS' own (1.2 of 0.9), and the fixed seed"), lastCall().join(QLatin1Char('|')));
    {
        int pieces = 0;
        const bool ok = model.synthesize(QStringLiteral("ein zwei drei"), QStringLiteral("de"), voice, [&](const float *, qint64 n) { pieces += int(n); return true; }, nullptr, nullptr, &err, o);
        check(ok && pieces == 7200, QStringLiteral("in pieces, as it is made"), err);
        std::atomic_bool stop{true};
        check(!model.synthesize(QStringLiteral("ein"), QStringLiteral("de"), voice, nullptr, &stop, &pcm, &err, o) && err == QLatin1String("Stopped."), QStringLiteral("a cancelled text stops"), err);
        ai::Voice nobody;
        nobody.preset = QStringLiteral("nobody");
        check(!model.synthesize(QStringLiteral("ein"), QStringLiteral("de"), nobody, nullptr, nullptr, &pcm, &err, o) && err.contains(QLatin1String("nobody")), QStringLiteral("an unknown voice is refused with its name"), err);
    }
    {
        // 0.106.2 (item 221): a take with no speech is made again with another seed; the take with speech is the one read
        qputenv("QBVOICE_FAKE_SILENT", "2");
        o.seed = 3;
        int takes = 0;
        QVector<float> said;
        const QString six = QStringLiteral("ein zwei drei vier fünf sechs"); // (the stand-in: 0.1 s for each word)
        const bool ok = readaloud::synthesizeSentence(model, six, QStringLiteral("de"), voice, nullptr, &said, &err, o, true, &takes);
        const double speech = readaloud::speechSeconds(said, 24000, voice.gainDb);
        check(ok && takes == 3 && speech >= 0.55 && lastCall().value(4) != QLatin1String("3"),
              QStringLiteral("221: a sentence without speech is made again with another seed, and the take with speech is read"),
              QStringLiteral("%1 takes, %2 s of speech, seed %3").arg(takes).arg(speech).arg(lastCall().value(4)));
        qputenv("QBVOICE_FAKE_SILENT", "0");
        takes = 0;
        readaloud::synthesizeSentence(model, six, QStringLiteral("de"), voice, nullptr, &said, &err, o, true, &takes);
        check(takes == 1, QStringLiteral("... and a sentence with speech is made once"), QString::number(takes));
        o.seed = 7;
    }
    const ai::ModelFiles phonon = ai::modelFiles(*ai::Catalog::builtIn().model(QStringLiteral("phonon-en")));
    check(model.load(phonon, QStringLiteral("auto"), &err) && model.files().kind == QBAI_TTS_PHONON, QStringLiteral("loading Phonon's files in its place unloads the first"), err);
    model.synthesize(QStringLiteral("word"), QStringLiteral("en"), voice, nullptr, nullptr, &pcm, &err, o);
    check(lastCall().value(0) == QLatin1String("phonon") && lastCall().value(1) == QLatin1String("en"), QStringLiteral("... and Phonon reads"), lastCall().join(QLatin1Char('|')));
    model.unload();
    check(!model.isLoaded() && !mm.isLoaded(QStringLiteral("read-aloud:pocket-de")), QStringLiteral("unload frees it and the memory rule knows"));
    install(QStringLiteral("pocket-de"), QByteArray("FAIL"));
    check(!model.load(files, QStringLiteral("cpu"), &err) && err.contains(QLatin1String("damaged")) && !mm.isLoaded(QStringLiteral("read-aloud:pocket-de")),
          QStringLiteral("damaged weights: the load says why and nothing stays registered"), err);
    install(QStringLiteral("pocket-de"));
    for (const QString &v : kVoices)
        QFile::remove(ai::modelDir(QStringLiteral("pocket-de")) + QStringLiteral("/voice-%1.safetensors").arg(v));
    check(!model.load(files, QStringLiteral("cpu"), &err) && err.contains(QLatin1String("no voices")), QStringLiteral("a folder without voices is refused"), err);
}

// ======================================================================================================== a reading

static void sessionTests()
{
    std::printf("== a reading with a small voice (the sound is the fake engine's)\n");
    uninstallAll();
    forgetSpeeds();
    install(QStringLiteral("pocket-en"));
    modelmem::ModelMemory::instance().reset();
    Session::forgetModels();
    Session session;
    Settings s = quietSettings(QStringLiteral("pocket"));
    s.voice = QStringLiteral("male2");
    s.temperature = 0.6;
    s.seed = 11;
    Run r = readText(session, QStringLiteral("One short sentence."), s);
    check(r.ok && session.usedModelId() == QLatin1String("pocket-en") && session.engineReason() == QLatin1String("setting"), QStringLiteral("the setting Pocket TTS: it reads"), r.error);
    check(outWritten() > 0 && r.spoken == QStringList{QStringLiteral("One short sentence.")}, QStringLiteral("... its sound reached the output (%1 frames)").arg(outWritten()));
    check(lastCall().value(2) == QLatin1String("eric") && lastCall().value(3) == QLatin1String("0.67") && lastCall().value(4) == QLatin1String("11"),
          QStringLiteral("... with the voice Male 2, the liveliness and the seed of the settings"), lastCall().join(QLatin1Char('|')));
    s = quietSettings();
    r = readText(session, QStringLiteral("One short sentence."), s);
    check(r.ok && session.usedModelId() == QLatin1String("pocket-en") && session.engineReason() == QLatin1String("default"), QStringLiteral("Automatic with Pocket TTS alone: it reads"), r.error);
    {
        pronunciation::List list;
        list.append({QStringLiteral("Zyx"), QStringLiteral("Zicks")});
        session.setPronunciations(list);
        r = readText(session, QStringLiteral("Say Zyx."), s);
        check(r.ok && r.spoken == QStringList{QStringLiteral("Say Zicks.")}, QStringLiteral("the pronunciation list is applied before the text goes to the voice"), r.spoken.join(QLatin1Char('|')));
        session.setPronunciations({});
    }
    {
        // the speed test
        QSignalSpy measured(&session, &Session::speedMeasured);
        QString err;
        const bool ok = session.measureSpeed(s, &err) && waitFor([&] { return !measured.isEmpty(); });
        check(ok && measured.value(0).value(0).toString() == QLatin1String("pocket-en") && measuredSpeed(QStringLiteral("pocket-en"), QStringLiteral("cpu")) > 0,
              QStringLiteral("the speed test measures it, and the result is kept for the processor"), err);
    }
}

// ======================================================================================================== the real voices

static void realTests()
{
    std::printf("== the real voices (QB_V0100I_REAL_LIB, QB_V0100I_REAL_DIR)\n");
    const QString lib = qEnvironmentVariable("QB_V0100I_REAL_LIB"), dir = qEnvironmentVariable("QB_V0100I_REAL_DIR");
    if (lib.isEmpty() || dir.isEmpty()) {
        std::printf("SKIP  (real voices) QB_V0100I_REAL_LIB and QB_V0100I_REAL_DIR are not set\n");
        return;
    }
    ai::VoiceEngine::instance().unloadForTests();
    qputenv("QB_VOICE_ENGINE_LIB", lib.toUtf8());
    QString err;
    check(ai::VoiceEngine::instance().ensureLoaded(&err), QStringLiteral("the real engine loads (%1)").arg(ai::VoiceEngine::instance().version()), err);
    const ai::Catalog cat = ai::Catalog::fromJson(readAll(g_source + QStringLiteral("/resources/ai/models.json")), &err);
    const QHash<QString, QString> texts = {{QStringLiteral("en"), QStringLiteral("The quick brown fox jumped over the lazy dog.")},
                                           {QStringLiteral("de"), QStringLiteral("Der schnelle braune Fuchs springt über den faulen Hund.")},
                                           {QStringLiteral("fr"), QStringLiteral("Le rapide renard brun saute par-dessus le chien paresseux.")},
                                           {QStringLiteral("es"), QStringLiteral("El rápido zorro marrón salta sobre el perro perezoso.")},
                                           {QStringLiteral("it"), QStringLiteral("La rapida volpe marrone salta sopra il cane pigro.")},
                                           {QStringLiteral("pt"), QStringLiteral("A rápida raposa marrom pula sobre o cão preguiçoso.")},
                                           {QStringLiteral("nl"), QStringLiteral("De snelle bruine vos springt over de luie hond.")}};
    modelmem::ModelMemory mm;
    for (const ai::CatalogModel &m : cat.models) {
        if (!isSmallVoice(&m))
            continue;
        ai::Model model(QStringLiteral("read-aloud:real-") + m.id, &mm);
        ai::ModelFiles f;
        f.kind = m.engineKind();
        f.model = dir + QLatin1Char('/') + m.id + QLatin1Char('/') + m.model;
        f.language = m.languages.value(0);
        f.name = m.id;
        f.memoryBytes = qint64(m.memoryMB) << 20;
        const bool loaded = model.load(f, QStringLiteral("cpu"), &err);
        check(loaded, QStringLiteral("%1 loads").arg(m.id), err);
        for (const QString &v : m.voices) {
            QVector<float> pcm;
            ai::Voice voice;
            voice.preset = v;
            ai::SynthOptions o;
            o.seed = 1;
            QElapsedTimer t;
            t.start();
            const bool ok = loaded && model.synthesize(texts.value(f.language), f.language, voice, nullptr, nullptr, &pcm, &err, o);
            const double work = double(t.elapsed()) / 1000.0, seconds = double(pcm.size()) / 24000.0;
            double sum = 0, peak = 0;
            for (float x : std::as_const(pcm)) {
                sum += double(x) * x;
                peak = std::max(peak, double(std::fabs(x)));
            }
            const double rms = pcm.isEmpty() ? 0 : std::sqrt(sum / double(pcm.size()));
            check(ok && seconds > 1.5 && seconds < 9.0 && rms > 0.01 && peak < 1.2,
                  QStringLiteral("%1 %2 reads a sentence: %3 s of sound in %4 s, loudness %5, peak %6").arg(m.id, v).arg(seconds, 0, 'f', 1).arg(work, 0, 'f', 1).arg(rms, 0, 'f', 3).arg(peak, 0, 'f', 2), err);
        }
        model.unload();
    }
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool engines = setUp(home);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100iTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100iTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    Config::forceAndroid(0);
    QLibrary fake(qEnvironmentVariable("QB_AI_ENGINE_LIB")), fakeVoice(g_voiceLib);
    g_outStats = reinterpret_cast<OutStats>(fake.resolve("qbai_fake_out_stats"));
    auto setScale = reinterpret_cast<void (*)(double)>(fake.resolve("qbai_fake_out_set_scale"));
    g_last = reinterpret_cast<FakeLast>(fakeVoice.resolve("qbvoice_fake_last"));
    g_lastText = reinterpret_cast<FakeLast>(fakeVoice.resolve("qbvoice_fake_last_text"));
    if (!engines || !g_outStats || !setScale || !g_last || !g_lastText) {
        std::printf("FAIL  (the stand-in engines)\n1 failure(s)\n");
        return 1;
    }
    setScale(200);
    QString why;
    if (!ai::Engine::instance().ensureLoaded(&why))
        std::printf("NOTE  the fake engine did not load: %s\n", qPrintable(why));
    catalogTests();
    choiceTests();
    modelTests();
    sessionTests();
    realTests();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
