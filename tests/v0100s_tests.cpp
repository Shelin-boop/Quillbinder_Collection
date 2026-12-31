// The fallbacks of a reading (0.100.0, audit KOKORO-6 and 7; since 0.102.0 with the small voices): Automatic does not take a small voice
// whose engine package is not usable, a failed load of the chosen model lets another read in the same reading, the reason of a switch is
// "memory" only for a refusal by the memory rule, and when both loads fail both reasons are told. With the fake libqbai and the
// stand-in for libqbvoice.
//
//   xvfb-run -a ./qb_v0100s_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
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
// (the model that is really asked for here is a small one: with 2500 MB it did not fit when 38 % of an emulated tablet's 6 GB were in use, run 53023740028)
static QJsonObject testCatalog(int bigMB = 5000, int middleMB = 1200)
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

// 0.103.0, items 206 and 207: the speed test never stands in the way of a reading, and it ends; a reading that fails or hangs leaves
// the others working
static void readingAndSpeedTest(Session &session, const Settings &cpu)
{
    std::printf("== the speed test and the readings (0.103.0)\n");
    uninstallAll();
    install(QLatin1String(kMiddle));
    install(QStringLiteral("pocket-en"));
    forgetSpeeds();
    Settings q = cpu;
    q.engine = QStringLiteral("qwen");
    auto fresh = [] {
        modelmem::ModelMemory::instance().reset();
        Session::forgetModels();
    };
    fresh();
    QSignalSpy told(&session, &Session::speedMeasured);
    auto lastTold = [&] { return told.isEmpty() ? QString() : told.last().value(0).toString() + QLatin1Char('|') + told.last().value(1).toString() + QLatin1Char('|') + told.last().value(2).toString(); };
    QString e;
    // a reading while the model is measured
    qputenv("QBAI_FAKE_SLOW_MS", "200");
    check(session.measureSpeed(q, &e), QStringLiteral("(the speed test starts)"), e);
    QTest::qWait(300);
    qunsetenv("QBAI_FAKE_SLOW_MS");
    Run r = readText(session, QStringLiteral("One short sentence."), q);
    check(r.ok, QStringLiteral("item 207: Play while the speed is measured reads (the test is ended)"), r.error);
    check(!told.isEmpty() && told.last().value(1).toDouble() == 0.0 && told.last().value(2).toString().isEmpty() && measuredSpeed(QLatin1String(kMiddle), QStringLiteral("cpu")) <= 0,
          QStringLiteral("... the page is told that the test ended, and no speed is kept"), lastTold());
    // another model is measured while one is
    qputenv("QBAI_FAKE_SLOW_MS", "200");
    told.clear();
    check(session.measureSpeed(q, &e), QStringLiteral("(the speed test starts again)"), e);
    QTest::qWait(100);
    Settings small = cpu;
    small.engine = QStringLiteral("pocket");
    check(session.measureSpeed(small, &e), QStringLiteral("item 207: another model chosen while one is measured: it is measured instead"), e);
    check(waitFor([&] { return !told.isEmpty() && told.last().value(0).toString() == QLatin1String("pocket-en"); }, 20000), QStringLiteral("... and its speed is told"), lastTold());
    // canceled by the writer
    told.clear();
    check(session.measureSpeed(q, &e), QStringLiteral("(once more)"), e);
    QTest::qWait(150);
    session.cancelMeasure();
    check(told.size() == 1 && told.last().value(1).toDouble() == 0.0 && told.last().value(2).toString().isEmpty(), QStringLiteral("the writer ends the test with Cancel"), lastTold());
    // it ends by itself
    qputenv("QB_READ_ALOUD_PROBE_MS", "500");
    told.clear();
    check(session.measureSpeed(q, &e) && waitFor([&] { return !told.isEmpty(); }, 10000) && !told.last().value(2).toString().isEmpty(),
          QStringLiteral("item 206: a test that takes too long is stopped, with a sentence"), lastTold());
    qunsetenv("QB_READ_ALOUD_PROBE_MS");
    qunsetenv("QBAI_FAKE_SLOW_MS");
    check(measuredSpeed(QLatin1String(kMiddle), QStringLiteral("cpu")) > 1.0 && !measuredOn(QLatin1String(kMiddle), QStringLiteral("cpu")).isEmpty(),
          QStringLiteral("... and the model counts as slower than real time, on the device it ran on"), measuredOn(QLatin1String(kMiddle), QStringLiteral("cpu")));
    forgetSpeeds();
    // 0.103.1 (item 224): the first sentence after a load is slow (a real model's on a card: 7.9 times its length, then 1.8): the
    // test makes the sentence twice and measures the second one
    fresh();
    qputenv("QBAI_FAKE_FIRST_SLOW_MS", "4000");
    told.clear();
    check(session.measureSpeed(q, &e) && waitFor([&] { return !told.isEmpty(); }, 30000) && told.last().value(1).toDouble() > 0.0
              && told.last().value(1).toDouble() < 1.0,
          QStringLiteral("(224) the speed test measures how a reading goes on: a slow first sentence after the load does not count"), lastTold());
    qunsetenv("QBAI_FAKE_FIRST_SLOW_MS");
    forgetSpeeds();
    // a reading that fails leaves nothing behind
    qputenv("QBAI_FAKE_SYNTH_FAIL", "1");
    r = readText(session, QStringLiteral("One short sentence."), q);
    qunsetenv("QBAI_FAKE_SYNTH_FAIL");
    check(!r.ok && !r.error.isEmpty() && !modelmem::ModelMemory::instance().isLoaded(QStringLiteral("read-aloud:") + QLatin1String(kMiddle)),
          QStringLiteral("item 207: a model that fails while it speaks is unloaded, and the reason is told"), r.error);
    r = readText(session, QStringLiteral("One short sentence."), q);
    check(r.ok, QStringLiteral("... and the next Play reads"), r.error);
    // an engine call that does not come back: the model of it is told busy, another one reads
    qputenv("QB_READ_ALOUD_BUSY_MS", "400");
    qputenv("QBAI_FAKE_HANG_MS", "3000");
    check(session.start(QStringLiteral("This one hangs in the driver."), 0, q, &e), QStringLiteral("(a reading that hangs)"), e);
    QTest::qWait(300);
    session.stop();
    qunsetenv("QBAI_FAKE_HANG_MS");
    r = readText(session, QStringLiteral("One short sentence."), q, 10000);
    check(!r.ok && r.error.contains(QLatin1String("still busy")), QStringLiteral("item 207: the same model while an earlier reading hangs in it: told, not waited for without end"), r.error);
    r = readText(session, QStringLiteral("One short sentence."), small, 10000);
    check(r.ok, QStringLiteral("... another model reads meanwhile"), r.error);
    QTest::qWait(3000);
    r = readText(session, QStringLiteral("One short sentence."), q, 10000);
    check(r.ok, QStringLiteral("... and when the engine came back, that model reads again"), r.error);
    qunsetenv("QB_READ_ALOUD_BUSY_MS");

    std::printf("== the voices' order and loudness (items 204, 205)\n");
    QFile catalogFile(g_source + QStringLiteral("/resources/ai/models.json"));
    check(catalogFile.open(QIODevice::ReadOnly), QStringLiteral("(the program's catalog)"), catalogFile.fileName());
    const ai::Catalog real = ai::Catalog::fromJson(catalogFile.readAll());
    int six = 0, packs = 0;
    QStringList bad;
    for (const ai::CatalogModel &m : real.models) {
        const bool pack = m.is(QStringLiteral("voicepack")) || m.is(QStringLiteral("stylepack"));
        if (!isSmallVoice(&m) && !pack)
            continue;
        (pack ? packs : six) += 1;
        bool fine = m.voices.size() == 6 && m.gains.size() == 6 && QSet<QString>(m.voices.cbegin(), m.voices.cend()).size() == 6;
        for (double g : m.gains)
            fine = fine && g >= -12 && g <= 12;
        if (pack) // (a pack's clips: its female voices are Female 1 to 3, its male voices Male 1 to 3)
            for (int i = 0; i < 6; ++i)
                fine = fine && m.voices.value(i).startsWith(i < 3 ? QLatin1String("female") : QLatin1String("male"));
        if (!fine)
            bad << m.id;
    }
    // (0.108.0, the Android line since 0.109.0, item 369: English and German: Pocket TTS en and de, Phonon en; the voice and style packs
    // of both)
    check(six == 3 && packs == 4 && bad.isEmpty(), QStringLiteral("every voice of Read Aloud has its place and its loudness (%1 small models, %2 packs)").arg(six).arg(packs), bad.join(QLatin1Char(' ')));
    ai::CatalogModel pack;
    pack.voices = QStringList{"female3", "female2", "female1", "male1", "male3", "male2"};
    pack.gains = QList<double>{1.5, -2, 0, 0, 0, 3};
    check(packVoiceName(&pack, QStringLiteral("female1")) == QLatin1String("female3") && packVoiceName(&pack, QStringLiteral("male3")) == QLatin1String("male2")
              && packVoiceName(nullptr, QStringLiteral("male3")) == QLatin1String("male3") && qFuzzyCompare(voiceGain(&pack, QStringLiteral("female1")), 1.5)
              && qFuzzyCompare(voiceGain(&pack, QStringLiteral("male3")), 3.0) && voiceGain(nullptr, QStringLiteral("male3")) == 0.0,
          QStringLiteral("Female 1 is the first of a pack's list, with its own loudness; without a list the voice keeps its name"));
    // 0.106.2 (item 275): a Qwen3-TTS model's own gain for a voice of a language wins over the packs'; the others keep the packs'
    const ai::Catalog own = ai::Catalog::fromJson(R"({"format": 1, "release": "models-1", "models": [
        {"id": "voices-xx", "kinds": ["voicepack"], "languages": ["xx"], "voices": ["female1","female2","female3","male1","male2","male3"], "gains": [1, 2, 3, 4, 5, 6]},
        {"id": "styles-xx", "kinds": ["stylepack"], "languages": ["xx"], "voices": ["female1","female2","female3","male1","male2","male3"], "gains": [1, 2, 3, 4, 5, 7]},
        {"id": "qwen-a", "kinds": ["tts"], "engine": "qwen3-tts", "languages": ["xx"], "voiceGains": {"xx-male2": 11.0, "xx-female1": -2.5, "yy-male2": 9}},
        {"id": "qwen-b", "kinds": ["tts"], "engine": "qwen3-tts", "languages": ["xx"]}]})");
    const ai::CatalogModel *qa = own.model(QStringLiteral("qwen-a")), *qb = own.model(QStringLiteral("qwen-b"));
    check(qa && qb && qFuzzyCompare(qwenVoiceGain(*qa, QStringLiteral("xx"), QStringLiteral("male2"), false, own), 11.0)
              && qFuzzyCompare(qwenVoiceGain(*qa, QStringLiteral("xx"), QStringLiteral("male2"), true, own), 11.0)
              && qFuzzyCompare(qwenVoiceGain(*qa, QStringLiteral("xx"), QStringLiteral("female1"), false, own), -2.5)
              && qFuzzyCompare(qwenVoiceGain(*qa, QStringLiteral("xx"), QStringLiteral("male3"), false, own), 6.0)
              && qFuzzyCompare(qwenVoiceGain(*qa, QStringLiteral("xx"), QStringLiteral("male3"), true, own), 7.0)
              && qFuzzyCompare(qwenVoiceGain(*qb, QStringLiteral("xx"), QStringLiteral("male2"), false, own), 5.0),
          QStringLiteral("a Qwen3-TTS model's own loudness for a voice wins over the voice pack's and the style pack's (item 275)"));
    QStringList badOwn;
    for (const ai::CatalogModel &m : real.models)
        for (auto it = m.voiceGains.cbegin(); it != m.voiceGains.cend(); ++it) {
            const QString lang = it.key().section(QLatin1Char('-'), 0, 0), voice = it.key().section(QLatin1Char('-'), 1);
            if (m.engine != QLatin1String("qwen3-tts") || !m.languages.contains(lang) || !voiceIds().contains(voice) || it.value() < -12 || it.value() > 18)
                badOwn << m.id + QLatin1Char(':') + it.key();
        }
    check(badOwn.isEmpty(), QStringLiteral("every model's own loudness is for a voice and a language of a Qwen3-TTS model, within -12 to 18 dB"), badOwn.join(QLatin1Char(' ')));
    QVector<float> pcm(2400);
    for (int i = 0; i < pcm.size(); ++i)
        pcm[i] = 0.1f * float(std::sin(i * 0.2));
    QVector<float> loud = pcm, much = pcm, same = pcm;
    readaloud::audio::gain(loud, 6.0);
    readaloud::audio::gain(much, 30.0);
    readaloud::audio::gain(same, 0.0);
    float top = 0, most = 0;
    for (int i = 0; i < pcm.size(); ++i) {
        top = qMax(top, std::abs(loud[i]));
        most = qMax(most, std::abs(much[i]));
    }
    check(qAbs(top - 0.1995f) < 0.004f && same == pcm && most <= 1.0f && most > 0.8f, QStringLiteral("louder by 6 dB is twice the sound, and no sample goes over the limit"),
          QStringLiteral("%1 %2").arg(top).arg(most));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool engines = setUp(home);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100sTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100sTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    Config::forceAndroid(0);
    QLibrary fake(qEnvironmentVariable("QB_AI_ENGINE_LIB"));
    auto setScale = reinterpret_cast<void (*)(double)>(fake.resolve("qbai_fake_out_set_scale"));
    if (!engines || !setScale) {
        std::printf("FAIL  (the stand-in engines)\n1 failure(s)\n");
        return 1;
    }
    setScale(200);
    QString why;
    if (!ai::Engine::instance().ensureLoaded(&why))
        std::printf("NOTE  the fake engine did not load: %s\n", qPrintable(why));
    // (a catalog whose Qwen3-TTS fits every computer the checks run on)
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    const ai::CatalogModel *qwen = ai::Catalog::builtIn().model(QLatin1String(kMiddle));
    const QList<ai::Device> none;
    Settings s = quietSettings();
    installClips();

    std::printf("== Automatic without the small voices' engine\n");
    install(QLatin1String(kMiddle));
    install(QStringLiteral("pocket-en"));
    rememberSpeed(QLatin1String(kMiddle), s.device, 1.4);   // slower than real time here: Automatic wants the small voice
    {
        const EngineChoice c = chooseEngine(s, none, true);
        check(c.small && c.reason == QLatin1String("slow"), QStringLiteral("(with the engine in place a slow Qwen3-TTS makes way for the small voice)"), c.reason);
        qputenv("QB_VOICE_ENGINE_LIB", QByteArray("/nonexistent/" QB_TEST_QBVOICE ""));   // the package removed, switched off or built for other libraries
        const EngineChoice n = chooseEngine(s, none, true);
        check(n.model && !n.small && n.model->id == QLatin1String(kMiddle), QStringLiteral("KOKORO-6: the voice is installed but its engine is not usable: Qwen3-TTS (slow) reads and nothing fails"), n.reason);
        check(chooseEngine(s, none, false).model != nullptr, QStringLiteral("... the page's choice (not only installed) is not changed"));
        uninstall(QLatin1String(kMiddle));
        check(!chooseEngine(s, none, true).model, QStringLiteral("... Qwen3-TTS not installed either: no model (the page says so before Play)"));
        qputenv("QB_VOICE_ENGINE_LIB", g_voiceLib.toUtf8());
    }

    std::printf("== the reasons of a refused load\n");
    {
        install(QLatin1String(kMiddle), QByteArray("FAIL"));
        ai::Model m(QStringLiteral("read-aloud:v0100s-q"), &mm);
        ai::ModelFiles f = ai::modelFiles(*qwen);
        f.memoryBytes = qint64(50) << 20;
        QString err;
        check(!m.load(f, QStringLiteral("cpu"), &err) && !m.lastLoadRefused(), QStringLiteral("KOKORO-7: a load that fails inside the engine is not a refusal by the memory rule"), err);
        f.memoryBytes = qint64(1) << 60;
        install(QLatin1String(kMiddle));
        check(!m.load(f, QStringLiteral("cpu"), &err) && m.lastLoadRefused(), QStringLiteral("KOKORO-7: a load the memory rule refuses is told so (lastLoadRefused)"), err);
    }

    std::printf("== another model takes over in the same reading\n");
    Session session;
    auto fresh = [&] {
        mm.reset();
        Session::forgetModels();
    };
    const QString sentence = QStringLiteral("One short sentence.");
    {
        // the small voice's weights are damaged: Automatic picks it (a slow Qwen3-TTS), and Qwen3-TTS reads instead
        install(QStringLiteral("pocket-en"), QByteArray("FAIL"));
        install(QLatin1String(kMiddle));
        fresh();
        QSignalSpy changed(&session, &Session::engineChanged);
        const Run r = readText(session, sentence, s);
        check(r.ok && session.usedModelId() == QLatin1String(kMiddle) && session.engineReason() == QLatin1String("load") && changed.size() == 1,
              QStringLiteral("KOKORO-6: the small voice cannot be loaded: Qwen3-TTS reads the same reading, the reason is load"), r.error + QLatin1Char(' ') + session.engineReason());
    }
    {
        // Qwen3-TTS fails to load for another reason than the memory: the small voice reads, the reason is load
        install(QStringLiteral("pocket-en"));
        install(QLatin1String(kMiddle), QByteArray("FAIL"));
        rememberSpeed(QLatin1String(kMiddle), s.device, 0.5);
        fresh();
        QSignalSpy changed(&session, &Session::engineChanged);
        const Run r = readText(session, sentence, s);
        check(r.ok && session.usedModelId() == QLatin1String("pocket-en") && session.engineReason() == QLatin1String("load") && changed.size() == 1,
              QStringLiteral("KOKORO-7: Qwen3-TTS's file is damaged (not the memory rule): the small voice reads, the reason is load"), r.error + QLatin1Char(' ') + session.engineReason());
        Settings q = s;
        q.engine = QStringLiteral("qwen");
        fresh();
        const Run only = readText(session, sentence, q);
        check(!only.ok && !only.error.isEmpty(), QStringLiteral("... with the setting Qwen3-TTS nothing takes over: the reading fails with the reason"), only.error);
    }
    {
        // both fail
        install(QStringLiteral("pocket-en"), QByteArray("FAIL"));
        fresh();
        const Run r = readText(session, sentence, s);
        check(!r.ok && r.error.contains(QLatin1String("damaged")) && r.error.contains(QLatin1String("other model")) && r.error.size() > 40,
              QStringLiteral("KOKORO-7: when both loads fail the error tells both reasons"), r.error);
    }
    readingAndSpeedTest(session, s);
    std::printf("%d failure(s)\n", failures);
    return failures;
}
