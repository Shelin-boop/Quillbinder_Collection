// Read Aloud's Kokoro (0.100.0, item 141), without a window: the catalog entries, the automatic choice of the engine (a slow speed test or the
// memory rule take Kokoro; the setting overrides), the voices and the controls Kokoro cannot do, the phonemizer on fixed English and German
// sentences (stable phoneme strings; every symbol is one of Kokoro's vocabulary), the respelling of the pronunciation list before
// phonemizing, the model route through libqbkokoro and ONNX Runtime with a tiny stand-in for Kokoro's ONNX file (tests/data/fake-kokoro.onnx:
// one sample per token, so the tokens, the speed and the style row can be read back from the PCM), a reading through the Session (the fake
// libqbai makes the sound), and the fall back to Kokoro when Qwen3-TTS cannot be loaded. Needs <build>/qbkokoro/libqbkokoro.so.1, ONNX Runtime
// (<build>/onnxruntime) and espeak-ng's data (<build>/espeak-ng/data-min, or the system's); a part whose files are not there prints a SKIP line.
// One real-model check (QB_V0100I_REAL_DIR: a folder with the model's ONNX file (kokoro-v1.0.int8.onnx or kokoro.onnx) and its voices
// (voices-v1.0.bin or voices.npz), voices af_heart and am_michael) lets each voice read a sentence; skipped with a line when the folder is not
// set. For the German voices QB_V0100I_REAL_DE_DIR holds kokoro-de-victoria.int8.onnx, voices-de-victoria.npz and the same for martin.
//
//   xvfb-run -a ./qb_v0100i_tests /tmp/shots
#include "engine_names.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/KokoroEngine.h"
#include "core/ModelMemory.h"
#include "core/Pronunciation.h"
#include "core/ReadAloud.h"
#include "core/Zip.h"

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
#include <cstring>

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
static void info(const QString &s)
{
    std::printf("%s\n", qPrintable(s));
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

// ---- a voices file the engine reads: a NumPy .npz (stored zip) with one array of 510 x 1 x 256 floats per voice; row r holds r * 1e-4
static QByteArray npyOf(const QByteArray &rows)
{
    QByteArray header = "{'descr': '<f4', 'fortran_order': False, 'shape': (510, 1, 256), }";
    while ((10 + header.size() + 1) % 64 != 0)
        header += ' ';
    header += '\n';
    QByteArray out("\x93NUMPY\x01\x00", 8);
    out.append(char(header.size() & 0xff)).append(char(header.size() >> 8));
    return out + header + rows;
}
static QByteArray styleRows()
{
    QByteArray rows(510 * 256 * 4, '\0');
    for (int r = 0; r < 510; ++r)
        for (int k = 0; k < 256; ++k) {
            const float v = float(r) * 1e-4f;
            std::memcpy(rows.data() + (r * 256 + k) * 4, &v, 4);
        }
    return rows;
}
static bool writeNpz(const QString &path, const QStringList &voices, bool compress = false)
{
    ZipWriter z(path);
    const QByteArray npy = npyOf(styleRows());
    for (const QString &v : voices)
        if (!z.addFile(v + QStringLiteral(".npy"), npy, compress))
            return false;
    return z.close();
}

// ---- Kokoro's vocabulary (a copy of its config.json is tools/models/kokoro-config.json)
static QHash<uint, int> vocab(const QString &sourceDir)
{
    QHash<uint, int> v;
    const QJsonObject o = QJsonDocument::fromJson(readAll(sourceDir + QStringLiteral("/tools/models/kokoro-config.json"))).object().value(QStringLiteral("vocab")).toObject();
    for (auto it = o.begin(); it != o.end(); ++it)
        v.insert(it.key().toUcs4().value(0), it.value().toInt());
    return v;
}
static QList<int> tokensOf(const QString &phonemes, const QHash<uint, int> &v)
{
    QList<int> out;
    for (uint cp : phonemes.toUcs4())
        if (v.contains(cp))
            out << v.value(cp);
    return out;
}

// the entries of the checks' catalog
static QJsonObject fileEntry(const QString &name, qint64 size)
{
    return QJsonObject{{"name", name}, {"asset", name}, {"size", size}, {"sha256", QString(64, QLatin1Char('0'))}};
}
static QJsonObject kokoroEntry(const QString &id, const QString &language, const QStringList &voices, const QString &onnx, qint64 onnxSize, const QString &npz, qint64 npzSize)
{
    return QJsonObject{{"id", id}, {"title", id}, {"kinds", QJsonArray{"tts"}}, {"engine", "kokoro"}, {"languages", QJsonArray{language}},
                       {"voices", QJsonArray::fromStringList(voices)}, {"memoryMB", 50}, {"sizeMB", 1}, {"model", onnx}, {"extra", npz}, {"license", "Apache-2.0"},
                       {"release", "models-7"}, {"files", QJsonArray{fileEntry(onnx, onnxSize), fileEntry(npz, npzSize)}}};
}
static void installFiles(const QString &id, const QString &onnxName, const QString &onnxFrom, const QString &npzName, const QString &npzFrom)
{
    QDir().mkpath(ai::modelDir(id));
    QFile::remove(ai::modelDir(id) + QLatin1Char('/') + onnxName);
    QFile::remove(ai::modelDir(id) + QLatin1Char('/') + npzName);
    QFile::copy(onnxFrom, ai::modelDir(id) + QLatin1Char('/') + onnxName);
    QFile::copy(npzFrom, ai::modelDir(id) + QLatin1Char('/') + npzName);
    writeFile(ai::modelDir(id) + QStringLiteral("/.checked"), "ok");
}

static QString g_source, g_build, g_work, g_fakeLib, g_kokoroLib, g_data, g_ort;

// ======================================================================================================== the catalog

static void catalogTests()
{
    std::printf("== the catalog's Kokoro entries (resources/ai/models.json) and tools/models/models-7.json\n");
    QString err;
    const ai::Catalog cat = ai::Catalog::fromJson(readAll(g_source + QStringLiteral("/resources/ai/models.json")), &err);
    QJsonObject defsRoot = QJsonDocument::fromJson(readAll(g_source + QStringLiteral("/tools/models/models-7.json"))).object();
    defsRoot.insert(QStringLiteral("format"), 1);   // (the workflow's definitions carry no format; the catalog made from them does)
    const ai::Catalog defs = ai::Catalog::fromJson(QJsonDocument(defsRoot).toJson(), &err);
    check(!cat.models.isEmpty() && defs.models.size() == 3, QStringLiteral("(both catalogs are read)"), err);
    for (const QString &id : {QStringLiteral("kokoro-en"), QStringLiteral("kokoro-de-victoria"), QStringLiteral("kokoro-de-martin")}) {
        const ai::CatalogModel *m = cat.model(id);
        const ai::CatalogModel *d = defs.model(id);
        check(m && d && m->engine == QLatin1String("kokoro") && m->engineKind() == QBAI_TTS_KOKORO && m->is(QStringLiteral("tts")) && m->license == QLatin1String("Apache-2.0")
                  && m->release == QLatin1String("models-7") && m->memoryMB > 0 && m->files.size() == 3 && !m->model.isEmpty() && !m->extra.isEmpty() && m->nonCommercial == false,
              QStringLiteral("%1: a speech model of the engine kokoro, kind 4, Apache-2.0, release models-7, an ONNX file, voices and a license text").arg(id));
        check(m && d && m->languages == d->languages && m->voices == d->voices && m->model == d->model && m->extra == d->extra && m->memoryMB == d->memoryMB,
              QStringLiteral("%1: the program's entry and the workflow's definition agree").arg(id));
        check(m && m->published() && !ai::isInstalled(*m), QStringLiteral("%1: published (the size and SHA-256 of the release's files are filled in), not installed here").arg(id));
    }
    const ai::CatalogModel *en = cat.model(QStringLiteral("kokoro-en"));
    check(en && en->languages == QStringList{QStringLiteral("en")} && en->voices == QStringList({QStringLiteral("af_heart"), QStringLiteral("am_michael")}),
          QStringLiteral("English: the best rated female voice (af_heart, A) and a best rated male voice (am_michael, C+)"));
    const ai::CatalogModel *v = cat.model(QStringLiteral("kokoro-de-victoria")), *mt = cat.model(QStringLiteral("kokoro-de-martin"));
    check(v && mt && v->languages == QStringList{QStringLiteral("de")} && v->voices == QStringList{QStringLiteral("victoria")} && mt->voices == QStringList{QStringLiteral("martin")},
          QStringLiteral("German: Victoria (female) and Martin (male), one model each"));
    // the English files are pinned (the sizes and SHA-256 of the facts of kokoro-onnx's release)
    const QJsonObject pins = QJsonDocument::fromJson(readAll(g_source + QStringLiteral("/tools/models/models-7-sources.json"))).object().value(QStringLiteral("groups")).toObject()
                                 .value(QStringLiteral("github-kokoro-onnx")).toObject();
    const QJsonArray pf = pins.value(QStringLiteral("files")).toArray();
    check(pf.size() == 2 && pf[0].toObject().value(QStringLiteral("size")).toInteger() == 114119327
              && pf[0].toObject().value(QStringLiteral("sha256")).toString() == QLatin1String("ae315a79b623f244700e4afb9246c46a26066782e049ba174bf3ba433970ee9c")
              && pf[1].toObject().value(QStringLiteral("size")).toInteger() == 28214398
              && pf[1].toObject().value(QStringLiteral("sha256")).toString() == QLatin1String("bca610b8308e8d99f32e6fe4197e7ec01679264efed0cac9140fe9c29f1fbf7d"),
          QStringLiteral("the English files are pinned by the sizes and SHA-256 of kokoro-onnx's release"));
    // the vocabulary file is Kokoro-82M's: 114 symbols, the pad token 0 is not one of them
    const QHash<uint, int> voc = vocab(g_source);
    check(voc.size() == 114 && voc.value(uint(' ')) == 16 && voc.value(0x2C8u) == 156 && !voc.values().contains(0), QStringLiteral("tools/models/kokoro-config.json: Kokoro's 114 symbols (space 16, stress mark 156)"));
}

// ======================================================================================================== the choice

static void choiceTests()
{
    std::printf("== which engine reads: Automatic, the speed test, the memory rule, the setting\n");
    ai::Engine::instance();
    const ai::Catalog &cat = ai::Catalog::builtIn();
    const ai::CatalogModel *qwen = cat.model(modelId());
    check(qwen && cat.model(QStringLiteral("kokoro-en")) && cat.model(QStringLiteral("kokoro-de-victoria")) && cat.model(QStringLiteral("kokoro-de-martin")),
          QStringLiteral("(the checks' catalog has Qwen3-TTS and the three Kokoro entries)"));
    if (!qwen)
        return;
    QList<ai::Device> none;
    Settings s;
    s.language = QStringLiteral("en");
    s.device = QStringLiteral("cpu");
    auto reasonOf = [&](const Settings &st, bool onlyInstalled, bool *kokoro = nullptr, QString *id = nullptr) {
        const EngineChoice c = chooseEngine(st, none, onlyInstalled);
        if (kokoro)
            *kokoro = c.kokoro;
        if (id)
            *id = c.model ? c.model->id : QString();
        return c.reason;
    };
    bool k = false;
    QString id;
    check(reasonOf(s, true, &k, &id) == QLatin1String("none") && !resolveModel(s, none, true), QStringLiteral("nothing installed: no model, reason none"));
    check(reasonOf(s, false, &k, &id) == QLatin1String("default") && id == modelId() && !k, QStringLiteral("... for the page (not only installed) the one that would be downloaded: Qwen3-TTS"));

    auto install = [&](const QString &mid) {
        if (const ai::CatalogModel *m = cat.model(mid)) {
            QDir().mkpath(ai::modelDir(mid));
            for (const ai::CatalogFile &f : m->files)
                writeFile(ai::modelDir(mid) + QLatin1Char('/') + f.name, QByteArray(int(f.size), 'x'));
            writeFile(ai::modelDir(mid) + QStringLiteral("/.checked"), "ok");
        }
    };
    install(modelId());
    check(reasonOf(s, true, &k, &id) == QLatin1String("default") && id == modelId() && !k, QStringLiteral("Qwen3-TTS installed, Automatic: Qwen3-TTS"));
    install(QStringLiteral("kokoro-en"));
    check(reasonOf(s, true, &k, &id) == QLatin1String("default") && id == modelId(), QStringLiteral("both installed, no speed measured: still Qwen3-TTS"));
    rememberSpeed(modelId(), s.device, 0.8);
    check(reasonOf(s, true, &k, &id) == QLatin1String("default") && id == modelId(), QStringLiteral("a speed test of 0.8 (faster than real time): Qwen3-TTS"));
    rememberSpeed(modelId(), s.device, 1.4);
    check(reasonOf(s, true, &k, &id) == QLatin1String("slow") && id == QLatin1String("kokoro-en") && k, QStringLiteral("a speed test of 1.4 (slower than real time): Kokoro"));
    check(resolveModel(s, none, true) && resolveModel(s, none, true)->id == QLatin1String("kokoro-en"), QStringLiteral("... and resolveModel gives it to the toolbar and the page"));
    {
        Settings o = s;
        o.engine = QStringLiteral("qwen");
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == modelId(), QStringLiteral("the setting Qwen3-TTS overrides the slow speed test"));
        o.engine = QStringLiteral("kokoro");
        rememberSpeed(modelId(), s.device, 0.5);
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == QLatin1String("kokoro-en") && k, QStringLiteral("the setting Kokoro overrides a fast speed test"));
        check(reasonOf(s, true, &k, &id) == QLatin1String("default") && id == modelId(), QStringLiteral("(Automatic with the fast speed test: Qwen3-TTS again)"));
        rememberSpeed(modelId(), s.device, 1.4);
    }
    // a model named in `model` (an older setting) is the writer's word
    {
        Settings o = s;
        o.model = modelId();
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == modelId(), QStringLiteral("a model named in the settings is used as named"));
    }
    // the memory rule: a model that does not fit this computer
    {
        // (the checks' catalog is read once: a second catalog object with a huge Qwen entry is passed)
        QJsonObject big = QJsonDocument::fromJson(readAll(QSettings().value(QStringLiteral("unused")).toString().isEmpty() ? g_work + QStringLiteral("/catalog.json") : QString())).object();
        QJsonArray models = big.value(QStringLiteral("models")).toArray();
        for (int i = 0; i < models.size(); ++i) {
            QJsonObject m = models[i].toObject();
            if (m.value(QStringLiteral("id")).toString() == modelId())
                m.insert(QStringLiteral("memoryMB"), 900000000);
            models[i] = m;
        }
        big.insert(QStringLiteral("models"), models);
        const ai::Catalog huge = ai::Catalog::fromJson(QJsonDocument(big).toJson());
        rememberSpeed(modelId(), s.device, 0.0);
        const EngineChoice c = chooseEngine(s, none, true, huge);
        check(c.reason == QLatin1String("memory") && c.kokoro && c.model && c.model->id == QLatin1String("kokoro-en"), QStringLiteral("Qwen3-TTS does not fit the memory: Kokoro (reason memory)"), c.reason);
        Settings o = s;
        o.engine = QStringLiteral("qwen");
        {
            // audit READALOUD-6: the setting Qwen3-TTS still names the installed model; the load rule says why it cannot load
            const EngineChoice q = chooseEngine(o, none, true, huge);
            check(q.model && !q.kokoro && q.model->id == chooseEngine(o, none, false, huge).model->id,
                  QStringLiteral("... the setting Qwen3-TTS keeps its installed model (the memory rule says why it cannot load, READALOUD-6)"));
        }
        check(!c.text.isEmpty(), QStringLiteral("the choice comes with its reason in words"));
        rememberSpeed(modelId(), s.device, 1.4);
    }
    // only Kokoro installed
    {
        QDir(ai::modelDir(modelId())).removeRecursively();
        check(reasonOf(s, true, &k, &id) == QLatin1String("only-kokoro") && id == QLatin1String("kokoro-en"), QStringLiteral("only Kokoro installed: Kokoro (reason only-kokoro)"));
        Settings o = s;
        o.engine = QStringLiteral("qwen");
        check(reasonOf(o, true) == QLatin1String("none"), QStringLiteral("... the setting Qwen3-TTS has no model then"));
        install(modelId());
    }
    // the speed test measures Qwen3-TTS even when Automatic would use Kokoro
    {
        check(speedTestModel(s) && speedTestModel(s)->id == modelId(), QStringLiteral("the speed test measures Qwen3-TTS (even while Automatic uses Kokoro, or it could never find out it is fast again)"));
        Settings o = s;
        o.engine = QStringLiteral("kokoro");
        check(speedTestModel(o) && speedTestModel(o)->id == QLatin1String("kokoro-en"), QStringLiteral("... and Kokoro when the setting is Kokoro"));
        QDir(ai::modelDir(modelId())).removeRecursively();
        check(speedTestModel(s) && speedTestModel(s)->id == QLatin1String("kokoro-en"), QStringLiteral("... and Kokoro when Qwen3-TTS is not installed"));
        install(modelId());
    }
    // voices and languages
    {
        install(QStringLiteral("kokoro-de-victoria"));
        install(QStringLiteral("kokoro-de-martin"));
        Settings o = s;
        o.language = QStringLiteral("de");
        o.engine = QStringLiteral("kokoro");
        o.voice = QStringLiteral("female1");
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == QLatin1String("kokoro-de-victoria"), QStringLiteral("German, Female 1: Victoria's model"));
        o.voice = QStringLiteral("male1");
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == QLatin1String("kokoro-de-martin"), QStringLiteral("German, Male 1: Martin's model"));
        o.voice = QStringLiteral("female3");
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == QLatin1String("kokoro-de-victoria"), QStringLiteral("a voice of the other Qwen3-TTS (Female 3) reads with the female Kokoro voice"));
        o.language = QStringLiteral("en");
        o.voice = QStringLiteral("male2");
        check(reasonOf(o, true, &k, &id) == QLatin1String("setting") && id == QLatin1String("kokoro-en"), QStringLiteral("English: one model with both voices"));
        const ai::CatalogModel *en = cat.model(QStringLiteral("kokoro-en"));
        check(en && kokoroVoiceName(*en, QStringLiteral("female1")) == QLatin1String("af_heart") && kokoroVoiceName(*en, QStringLiteral("male1")) == QLatin1String("am_michael")
                  && kokoroVoiceName(*cat.model(QStringLiteral("kokoro-de-victoria")), QStringLiteral("male1")).isEmpty(),
              QStringLiteral("Female 1 is af_heart and Male 1 is am_michael; Victoria's model has no male voice"));
        o.language = QStringLiteral("es");
        check(reasonOf(o, true) == QLatin1String("none") && !languageHasKokoro(QStringLiteral("es")) && languageHasKokoro(QStringLiteral("de")) && languageHasKokoro(QStringLiteral("en")),
              QStringLiteral("Kokoro speaks English and German only: Spanish with the setting Kokoro has no model"));
        o.engine = QStringLiteral("auto");
        check(chooseEngine(o, none, true).model && chooseEngine(o, none, true).model->id == modelId(), QStringLiteral("... Automatic uses Qwen3-TTS for Spanish (Kokoro has no Spanish)"));
        check(languageHasVoice(QStringLiteral("de")) && languageHasVoice(QStringLiteral("en")), QStringLiteral("languageHasVoice counts Kokoro's voices"));
    }
}

// ======================================================================================================== the controls and the setting

static void controlsTests()
{
    std::printf("== the controls Kokoro cannot do are hidden; the setting\n");
    const Controls q = controlsFor(false), k = controlsFor(true);
    check(q.style && q.emotionExpression && q.liveliness && q.seed && q.speed && q.pitch && q.pauses && q.innerPauses && q.voices == voiceIds(),
          QStringLiteral("Qwen3-TTS: every control, six voices"));
    check(!k.style && !k.emotionExpression && !k.liveliness && !k.seed, QStringLiteral("Kokoro: no style, emotion, expression (no reference clips), no liveliness (it does not sample) and no seed (the same text always reads the same)"));
    check(k.speed && k.pitch && k.pauses && k.innerPauses, QStringLiteral("... the speed (its own input), the pitch (Sonic works after any engine) and the pauses stay"));
    check(k.voices == QStringList({QStringLiteral("female1"), QStringLiteral("male1")}) && kokoroVoiceIds() == k.voices, QStringLiteral("... and two voices: Female 1 and Male 1"));
    check(engineIds() == QStringList({QStringLiteral("auto"), QStringLiteral("qwen"), QStringLiteral("kokoro")}) && engineLabel(QStringLiteral("auto")) == QLatin1String("Automatic")
              && engineLabel(QStringLiteral("kokoro")) == QLatin1String("Kokoro") && engineLabel(QStringLiteral("qwen")) == QLatin1String("Qwen3-TTS"),
          QStringLiteral("the page's three choices: Automatic, Qwen3-TTS, Kokoro"));
    Settings d;
    check(d.engine == QLatin1String("auto"), QStringLiteral("the default is Automatic"));
    Settings s;
    s.engine = QStringLiteral("kokoro");
    s.save();
    check(Settings::load().engine == QLatin1String("kokoro"), QStringLiteral("the setting is kept (readaloud/engine)"));
    s.engine = QStringLiteral("nonsense");
    s.clamp();
    check(s.engine == QLatin1String("auto"), QStringLiteral("a value that is no engine becomes Automatic"));
    QSettings q2;
    q2.setValue(QStringLiteral("readaloud/engine"), QStringLiteral("rubbish"));
    check(Settings::load().engine == QLatin1String("auto"), QStringLiteral("... also when the file holds one"));
    q2.remove(QStringLiteral("readaloud/engine"));
}

// ======================================================================================================== the phonemizer

static void phonemizerTests()
{
    std::printf("== the phonemizer (libqbkokoro with espeak-ng)\n");
    if (g_kokoroLib.isEmpty() || g_data.isEmpty()) {
        info(QStringLiteral("SKIP  (phonemizer) libqbkokoro (<build>/qbkokoro) or espeak-ng's data (<build>/espeak-ng/data-min or the system's) is not there"));
        return;
    }
    QString why;
    check(ai::kokoroEngineUsable(&why) && ai::KokoroEngine::instance().ensureLoaded(&why), QStringLiteral("libqbkokoro loads"), why);
    const QHash<uint, int> voc = vocab(g_source);
    auto ph = [&](const QString &lang, const QString &text) {
        QString out, err;
        const bool ok = ai::kokoroPhonemize(lang, text, &out, &err);
        return ok ? out : QStringLiteral("ERROR ") + err;
    };
    struct Case {
        const char *lang, *text, *expect;
    };
    const Case cases[] = {
        {"en", "Hello world, this is a test.", "həlˈO wˈɜɹld, ðɪs ɪz ə tˈɛst."},
        {"en", "The quick brown fox jumped over 12 lazy dogs! It's 3.14, isn't it?", "ðə kwˈɪk bɹˈWn fˈɑks ʤˈʌmpt ˌOvəɹ twˈɛlv lˈAzi dˈɑɡz! ɪts θɹˈi pYnt wˈʌn fˈoɹ, ˈɪzənt ɪt?"},
        {"de", "Guten Tag, das ist ein Test.", "ɡˈuːtən tˈɑːk, das ɪst In tˈɛst."},
        {"de", "Über die Brücke ging der Pfarrer, ich bin müde.", "ˌyːbɜ diː bɾˈykə ɡˈɪŋ dɛɾ pfˈarɜ, ɪç bɪn mˈyːdə."},
    };
    for (const Case &c : cases) {
        const QString got = ph(QString::fromLatin1(c.lang), QString::fromUtf8(c.text));
        const QString expect = QString::fromUtf8(c.expect);
        check(got == expect, QStringLiteral("%1: \"%2\" -> %3").arg(QString::fromLatin1(c.lang), QString::fromUtf8(c.text), expect), got);
        bool all = true;
        for (uint cp : got.toUcs4())
            all = all && voc.contains(cp);
        check(all, QStringLiteral("... every symbol is one of Kokoro's 114"));
    }
    check(ph(QStringLiteral("en"), QStringLiteral("Hello.   World")) == ph(QStringLiteral("en"), QStringLiteral("Hello. World")), QStringLiteral("runs of blanks make no difference"));
    check(ph(QStringLiteral("en"), QStringLiteral("")) == QLatin1String("") && ph(QStringLiteral("en"), QStringLiteral("...")) == QLatin1String("..."),
          QStringLiteral("an empty text has no phonemes; punctuation alone stays"));
    check(ph(QStringLiteral("de"), QString::fromUtf8("\xe2\x80\x9e" "Hallo\xe2\x80\x9c")).startsWith(QString::fromUtf8("\xe2\x80\x9c")), QStringLiteral("German quotation marks are written as the vocabulary's"));
    // the pronunciation list: the respelling is applied to the text before it is phonemized
    {
        pronunciation::List list;
        list.append({QStringLiteral("Quillbinder"), QStringLiteral("Kwil binder")});
        const QString text = QStringLiteral("Open Quillbinder now.");
        const QString spoken = pronunciation::apply(text, list);
        check(spoken == QLatin1String("Open Kwil binder now.") && ph(QStringLiteral("en"), spoken) == ph(QStringLiteral("en"), QStringLiteral("Open Kwil binder now."))
                  && ph(QStringLiteral("en"), spoken) != ph(QStringLiteral("en"), text),
              QStringLiteral("the pronunciation list works with Kokoro: the respelling is phonemized, not the written word"));
    }
}

// ======================================================================================================== the model

static void modelTests(const QString &fakeOnnx, const QString &voicesFile)
{
    std::printf("== the Kokoro model through libqbkokoro and ONNX Runtime (a stand-in model: one sample per token)\n");
    if (g_kokoroLib.isEmpty() || g_data.isEmpty() || g_ort.isEmpty()) {
        info(QStringLiteral("SKIP  (model) libqbkokoro, ONNX Runtime (<build>/onnxruntime) or espeak-ng's data is not there"));
        return;
    }
    const ai::CatalogModel *cm = ai::Catalog::builtIn().model(QStringLiteral("kokoro-en"));
    if (!cm)
        return;
    installFiles(cm->id, cm->model, fakeOnnx, cm->extra, voicesFile);
    check(ai::isInstalled(*cm), QStringLiteral("(the stand-in files are installed as kokoro-en)"));
    modelmem::ModelMemory mm;
    ai::Model model(QStringLiteral("read-aloud:") + cm->id, &mm);
    QString err;
    const ai::ModelFiles files = ai::modelFiles(*cm);
    check(files.kind == QBAI_TTS_KOKORO && files.memoryBytes == qint64(50) * 1024 * 1024, QStringLiteral("modelFiles: kind 4 and the catalog's memory figure"));
    check(model.load(files, QStringLiteral("auto"), &err), QStringLiteral("the model loads (kind 4 goes to libqbkokoro, the processor)"), err);
    check(model.isLoaded() && model.sampleRate() == 24000 && model.voices() == QStringList({QStringLiteral("af_heart"), QStringLiteral("am_michael")}) && !model.device().gpu && !model.canCloneVoice(),
          QStringLiteral("24,000 Hz, the two voices of the voices file, on the processor, no voice cloning"));
    check(mm.isLoaded(QStringLiteral("read-aloud:kokoro-en")), QStringLiteral("it is registered with the memory rule like every model"));
    const QHash<uint, int> voc = vocab(g_source);
    ai::Voice voice;
    voice.preset = QStringLiteral("af_heart");
    auto speak = [&](const QString &text, double speed, QVector<float> *pcm, const std::atomic_bool *cancel = nullptr, const QString &preset = QStringLiteral("af_heart")) {
        ai::SynthOptions o;
        o.speed = speed;
        ai::Voice v;
        v.preset = preset;
        return model.synthesize(text, QStringLiteral("en"), v, nullptr, cancel, pcm, &err, o);
    };
    QVector<float> pcm;
    check(speak(QStringLiteral("Hello world, this is a test."), 1.0, &pcm), QStringLiteral("one sentence is made"), err);
    QString phon;
    ai::kokoroPhonemize(QStringLiteral("en"), QStringLiteral("Hello world, this is a test."), &phon, &err);
    const QList<int> ids = tokensOf(phon, voc);
    check(pcm.size() == ids.size() + 2, QStringLiteral("one sample per token and the two pad tokens (%1 tokens)").arg(ids.size()), QStringLiteral("%1 samples").arg(pcm.size()));
    const double mean = std::min<int>(ids.size(), 509) * 1e-4;
    bool tokensOk = pcm.size() == ids.size() + 2 && std::fabs(pcm.first() - mean) < 1e-5 && std::fabs(pcm.last() - mean) < 1e-5;
    for (int i = 0; tokensOk && i < ids.size(); ++i)
        tokensOk = std::fabs(pcm[i + 1] - (ids[i] * 0.001 + mean)) < 1e-5;
    check(tokensOk, QStringLiteral("the model got the tokens of the phonemes (sample = id x speed x 0.001 + the style row's mean) and the style row of the token count (%1)").arg(ids.size()));
    QVector<float> fast;
    speak(QStringLiteral("Hello world, this is a test."), 1.5, &fast);
    bool speedOk = fast.size() == pcm.size();
    for (int i = 0; speedOk && i < ids.size(); ++i)
        speedOk = std::fabs(fast[i + 1] - (ids[i] * 0.001 * 1.5 + mean)) < 1e-5;
    check(speedOk, QStringLiteral("the speed reaches the model's speed input (1.5)"));
    QVector<float> male;
    speak(QStringLiteral("Hello world, this is a test."), 1.0, &male, nullptr, QStringLiteral("am_michael"));
    check(male.size() == pcm.size() && !male.isEmpty(), QStringLiteral("the other voice reads too"));
    QVector<float> again;
    speak(QStringLiteral("Hello world, this is a test."), 1.0, &again);
    check(again == pcm, QStringLiteral("the same text again: the same audio (Kokoro does not sample)"));
    check(!speak(QStringLiteral("Hello."), 1.0, &pcm, nullptr, QStringLiteral("nobody")) && err.contains(QLatin1String("nobody")), QStringLiteral("an unknown voice is refused with its name"), err);
    {
        std::atomic_bool stop{true};
        check(!speak(QStringLiteral("Hello world."), 1.0, &pcm, &stop) && err == QLatin1String("Stopped."), QStringLiteral("a cancelled reading stops"), err);
    }
    {
        // a sentence of more than 510 tokens is made in pieces
        QString longText;
        for (int i = 0; i < 40; ++i)
            longText += QStringLiteral("The quick brown fox jumped over the lazy dog. ");
        QVector<float> big;
        const bool ok = speak(longText, 1.0, &big);
        QString lp;
        ai::kokoroPhonemize(QStringLiteral("en"), longText, &lp, &err);
        const int total = tokensOf(lp, voc).size();
        check(ok && total > 510 && big.size() > 512 && big.size() <= total + 2 * (total / 400 + 2), QStringLiteral("more than 510 tokens (%1) are cut at blanks and made in pieces (%2 samples)").arg(total).arg(big.size()), err);
    }
    {
        // a text of only punctuation or blanks: nothing to say, no failure
        QVector<float> none;
        check(speak(QStringLiteral("   "), 1.0, &none) && none.isEmpty(), QStringLiteral("a text without anything to say makes no audio and no error"), err);
    }
    model.unload();
    check(!model.isLoaded() && !mm.isLoaded(QStringLiteral("read-aloud:kokoro-en")), QStringLiteral("unload frees it and the memory rule knows"));
    // an unreadable voices file: the load says why
    {
        const QString bad = g_work + QStringLiteral("/bad-voices.npz");
        writeNpz(bad, {QStringLiteral("af_heart")}, true);   // compressed entries: refused with a reason
        ai::ModelFiles f = files;
        f.extra = bad;
        check(!model.load(f, QStringLiteral("cpu"), &err) && err.contains(QLatin1String("compressed")), QStringLiteral("voices that are compressed are refused with the reason"), err);
        writeFile(bad, "not a zip file at all");
        check(!model.load(f, QStringLiteral("cpu"), &err) && !err.isEmpty() && !mm.isLoaded(QStringLiteral("read-aloud:kokoro-en")), QStringLiteral("a file that is no voices file is refused, nothing stays registered"), err);
    }
}

// ======================================================================================================== reading with the Session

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

typedef void (*OutStats)(int *, long long *, int *, int *, int *, int *);
typedef double (*LastPitch)();
static OutStats g_outStats = nullptr;
static LastPitch g_lastPitch = nullptr;
static long long outWritten() { long long v = 0; g_outStats(nullptr, &v, nullptr, nullptr, nullptr, nullptr); return v; }

static void sessionTests()
{
    std::printf("== reading with Kokoro through the Session (the sound is the fake engine's)\n");
    if (g_kokoroLib.isEmpty() || g_data.isEmpty() || g_ort.isEmpty()) {
        info(QStringLiteral("SKIP  (session) libqbkokoro, ONNX Runtime or espeak-ng's data is not there"));
        return;
    }
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    mm.reset();
    Session::forgetModels();
    Session session;
    Settings s;
    s.language = QStringLiteral("en");
    s.device = QStringLiteral("cpu");
    s.sentencePauseMs = 0;
    s.paragraphPauseMs = 0;
    s.engine = QStringLiteral("kokoro");
    s.temperature = 0.7;   // (Kokoro takes neither of the two)
    s.seed = 11;
    Run r = readText(session, QStringLiteral("One short sentence."), s);
    check(r.ok && session.usedModelId() == QLatin1String("kokoro-en") && session.engineReason() == QLatin1String("setting"), QStringLiteral("the setting Kokoro: a reading with Kokoro's model (the stand-in)"), r.error);
    check(outWritten() > 0 && r.spoken == QStringList{QStringLiteral("One short sentence.")}, QStringLiteral("... its sound reached the output (%1 frames)").arg(outWritten()));
    // Automatic, Qwen3-TTS not installed
    s.engine = QStringLiteral("auto");
    const ai::CatalogModel *qwen = ai::Catalog::builtIn().model(modelId());
    QDir(ai::modelDir(modelId())).removeRecursively();
    r = readText(session, QStringLiteral("One short sentence."), s);
    check(r.ok && session.usedModelId() == QLatin1String("kokoro-en") && session.engineReason() == QLatin1String("only-kokoro"), QStringLiteral("Automatic and no Qwen3-TTS installed: Kokoro reads"), r.error);
    // the pronunciation list reaches Kokoro's text too
    {
        pronunciation::List list;
        list.append({QStringLiteral("Zyx"), QStringLiteral("Zicks")});
        session.setPronunciations(list);
        r = readText(session, QStringLiteral("Say Zyx."), s);
        check(r.ok && r.spoken == QStringList{QStringLiteral("Say Zicks.")}, QStringLiteral("the pronunciation list is applied before the text goes to Kokoro"), r.spoken.join(QLatin1Char('|')));
        session.setPronunciations({});
    }
    // pitch goes through Sonic after Kokoro; the speed does not (Kokoro's own input)
    {
        Settings p = s;
        p.engine = QStringLiteral("kokoro");
        p.pitch = 1.25;
        p.speed = QStringLiteral("fast");
        r = readText(session, QStringLiteral("A pitched sentence."), p);
        check(r.ok && std::fabs(g_lastPitch() - 1.25) < 1e-9, QStringLiteral("the pitch reaches Sonic after Kokoro"), r.error);
    }
    // Automatic with Qwen3-TTS whose model cannot be loaded: Kokoro takes over in the same reading
    {
        if (qwen) {
            writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.wav"), wavFile(24000, 300));
            writeFile(voicesDir(QStringLiteral("en")) + QStringLiteral("/female1-neutral.txt"), "Voice pack text neutral");
            QDir().mkpath(ai::modelDir(modelId()));
            writeFile(ai::modelDir(modelId()) + QStringLiteral("/talker.gguf"), QByteArray("FAIL").leftJustified(2000, 'm'));
            writeFile(ai::modelDir(modelId()) + QStringLiteral("/tok.gguf"), QByteArray(500, 't'));
            writeFile(ai::modelDir(modelId()) + QStringLiteral("/.checked"), "ok");
        }
        rememberSpeed(modelId(), s.device, 0.0);
        QSignalSpy changed(&session, &Session::engineChanged);
        Session::forgetModels();
        mm.reset();
        r = readText(session, QStringLiteral("One short sentence."), s);
        check(r.ok && session.usedModelId() == QLatin1String("kokoro-en") && session.engineReason() == QLatin1String("load") && changed.size() == 1,
              QStringLiteral("Qwen3-TTS cannot be loaded (a damaged model file, not the memory rule): Kokoro reads in the same reading, and the Session says so (reason load, KOKORO-7)"), r.error);
        s.engine = QStringLiteral("qwen");
        r = readText(session, QStringLiteral("One short sentence."), s);
        check(!r.ok && !r.error.isEmpty(), QStringLiteral("... with the setting Qwen3-TTS there is no fallback: the reading fails with the reason"), r.error);
    }
}

// ======================================================================================================== the real models

static void realTests()
{
    std::printf("== the real models (QB_V0100I_REAL_DIR, QB_V0100I_REAL_DE_DIR)\n");
    const QString dir = qEnvironmentVariable("QB_V0100I_REAL_DIR"), deDir = qEnvironmentVariable("QB_V0100I_REAL_DE_DIR");
    if (g_kokoroLib.isEmpty() || g_data.isEmpty() || g_ort.isEmpty() || (dir.isEmpty() && deDir.isEmpty())) {
        info(QStringLiteral("SKIP  (real models) QB_V0100I_REAL_DIR (the English files) and/or QB_V0100I_REAL_DE_DIR (the German ones) and libqbkokoro, ONNX Runtime and espeak-ng's data are needed; this runs on a VM"));
        return;
    }
    modelmem::ModelMemory mm;
    auto readOne = [&](const QString &onnx, const QString &voices, const QString &voiceName, const QString &lang, const QString &text) {
        ai::Model model(QStringLiteral("read-aloud:real-") + voiceName, &mm);
        ai::ModelFiles f;
        f.kind = QBAI_TTS_KOKORO;
        f.model = onnx;
        f.extra = voices;
        f.name = voiceName;
        f.memoryBytes = qint64(500) * 1024 * 1024;
        QString err;
        const bool loaded = model.load(f, QStringLiteral("cpu"), &err);
        QVector<float> pcm;
        ai::Voice v;
        v.preset = voiceName;
        ai::SynthOptions o;
        o.speed = 1.0;
        const bool ok = loaded && model.synthesize(text, lang, v, nullptr, nullptr, &pcm, &err, o);
        double sum = 0, peak = 0;
        for (float x : pcm) {
            sum += double(x) * x;
            peak = std::max(peak, double(std::fabs(x)));
        }
        const double seconds = pcm.size() / 24000.0, rms = pcm.isEmpty() ? 0 : std::sqrt(sum / pcm.size());
        check(ok && seconds > 1.0 && seconds < 12.0 && rms > 0.01 && peak < 0.999,
              QStringLiteral("%1 (%2) reads a sentence: %3 s, loudness %4, peak %5").arg(voiceName, lang).arg(seconds, 0, 'f', 1).arg(rms, 0, 'f', 3).arg(peak, 0, 'f', 2), err);
        model.unload();
    };
    auto first = [](const QString &d, const QStringList &names) {
        for (const QString &n : names)
            if (QFileInfo::exists(d + QLatin1Char('/') + n))
                return d + QLatin1Char('/') + n;
        return QString();
    };
    if (!dir.isEmpty()) {
        const QString onnx = first(dir, {QStringLiteral("kokoro-v1.0.int8.onnx"), QStringLiteral("kokoro.onnx")}), voices = first(dir, {QStringLiteral("voices-v1.0.bin"), QStringLiteral("voices.npz")});
        if (onnx.isEmpty() || voices.isEmpty()) {
            check(false, QStringLiteral("the English files are in QB_V0100I_REAL_DIR"));
        } else {
            readOne(onnx, voices, QStringLiteral("af_heart"), QStringLiteral("en"), QStringLiteral("The quick brown fox jumped over the lazy dog."));
            readOne(onnx, voices, QStringLiteral("am_michael"), QStringLiteral("en"), QStringLiteral("The quick brown fox jumped over the lazy dog."));
        }
    }
    if (!deDir.isEmpty()) {
        for (const QString &v : {QStringLiteral("victoria"), QStringLiteral("martin")}) {
            const QString onnx = deDir + QStringLiteral("/kokoro-de-") + v + QStringLiteral(".int8.onnx"), voices = deDir + QStringLiteral("/voices-de-") + v + QStringLiteral(".npz");
            if (!QFileInfo::exists(onnx) || !QFileInfo::exists(voices))
                check(false, QStringLiteral("the German files of %1 are in QB_V0100I_REAL_DE_DIR").arg(v));
            else
                readOne(onnx, voices, v, QStringLiteral("de"), QStringLiteral("Der schnelle braune Fuchs springt über den faulen Hund."));
        }
    }
}

// ======================================================================================================== main

static QString firstExisting(const QStringList &paths, bool dir = false)
{
    for (const QString &p : paths)
        if (!p.isEmpty() && (dir ? QFileInfo(p).isDir() : QFileInfo::exists(p)))
            return QFileInfo(p).absoluteFilePath();
    return QString();
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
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
    QDir().mkpath(g_work);
    g_kokoroLib = firstExisting({g_build + QStringLiteral("/qbkokoro/" QB_TEST_QBKOKORO "")});
    g_data = firstExisting({g_build + QStringLiteral("/espeak-ng/data-min"), QStringLiteral("/usr/lib/x86_64-linux-gnu/espeak-ng-data"), QStringLiteral("/usr/share/espeak-ng-data")}, true);
    g_ort = firstExisting({g_build + QStringLiteral("/onnxruntime/lib/" QB_TEST_ORT "")});
    g_fakeLib = g_build + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "");
    if (!g_kokoroLib.isEmpty())
        qputenv("QB_KOKORO_ENGINE_LIB", g_kokoroLib.toUtf8());
    if (!g_data.isEmpty())
        qputenv("QB_KOKORO_ESPEAK_DATA", g_data.toUtf8());
    if (!g_ort.isEmpty())
        qputenv("QB_KOKORO_ORT_LIB", g_ort.toUtf8());
    // Automatic counts Kokoro only when its engine is usable (KOKORO-6): where the real engine is not built, files that are only
    // there stand in for it (the checks that load the real engine have their own skip lines above; they use g_kokoroLib etc.)
    {
        const QString standIn = g_work + QStringLiteral("/kokoro-engine");
        QDir().mkpath(standIn + QStringLiteral("/data"));
        auto touch = [&](const char *n) {
            QFile kf(standIn + QLatin1Char('/') + QLatin1String(n));
            (void)kf.open(QIODevice::WriteOnly);
            return standIn + QLatin1Char('/') + QLatin1String(n);
        };
        if (g_kokoroLib.isEmpty())
            qputenv("QB_KOKORO_ENGINE_LIB", touch("" QB_TEST_QBKOKORO "").toUtf8());
        if (g_data.isEmpty())
            qputenv("QB_KOKORO_ESPEAK_DATA", (standIn + QStringLiteral("/data")).toUtf8());
        if (g_ort.isEmpty())
            qputenv("QB_KOKORO_ORT_LIB", touch("" QB_TEST_ORT "").toUtf8());
    }
    qputenv("QB_AI_ENGINE_LIB", g_fakeLib.toUtf8());
    QLibrary fake(g_fakeLib);
    g_outStats = reinterpret_cast<OutStats>(fake.resolve("qbai_fake_out_stats"));
    g_lastPitch = reinterpret_cast<LastPitch>(fake.resolve("qbai_fake_last_pitch"));
    auto setScale = reinterpret_cast<void (*)(double)>(fake.resolve("qbai_fake_out_set_scale"));
    if (!g_outStats || !g_lastPitch || !setScale) {
        std::printf("FAIL  (the fake engine's functions)\n");
        return 1;
    }
    setScale(200);

    // the stand-in files and the checks' catalog
    const QString fakeOnnx = g_source + QStringLiteral("/tests/data/fake-kokoro.onnx");
    const QString voicesEn = g_work + QStringLiteral("/voices-en.npz"), voicesVictoria = g_work + QStringLiteral("/voices-victoria.npz"), voicesMartin = g_work + QStringLiteral("/voices-martin.npz");
    writeNpz(voicesEn, {QStringLiteral("af_heart"), QStringLiteral("am_michael")});
    writeNpz(voicesVictoria, {QStringLiteral("victoria")});
    writeNpz(voicesMartin, {QStringLiteral("martin")});
    const qint64 onnxSize = QFileInfo(fakeOnnx).size();
    const QString catalogFile = g_work + QStringLiteral("/catalog.json");
    qputenv("QB_AI_CATALOG", catalogFile.toUtf8());
    {
        QJsonArray langs{"en", "de", "es", "fr", "pt", "it", "ru"};
        const QJsonObject qwen{{"id", "qwen3-tts-1.7b-q8"}, {"title", "Qwen3-TTS 1.7B (8-bit)"}, {"kinds", QJsonArray{"tts"}}, {"engine", "qwen3-tts"}, {"languages", langs},
                               {"memoryMB", 80}, {"sizeMB", 2}, {"model", "talker.gguf"}, {"extra", "tok.gguf"}, {"license", "Apache-2.0"},
                               {"files", QJsonArray{fileEntry(QStringLiteral("talker.gguf"), 2000), fileEntry(QStringLiteral("tok.gguf"), 500)}}};
        const QJsonArray models{qwen,
            kokoroEntry(QStringLiteral("kokoro-en"), QStringLiteral("en"), {QStringLiteral("af_heart"), QStringLiteral("am_michael")}, QStringLiteral("kokoro.onnx"), onnxSize, QStringLiteral("voices.npz"), QFileInfo(voicesEn).size()),
            kokoroEntry(QStringLiteral("kokoro-de-victoria"), QStringLiteral("de"), {QStringLiteral("victoria")}, QStringLiteral("kokoro.onnx"), onnxSize, QStringLiteral("voices.npz"), QFileInfo(voicesVictoria).size()),
            kokoroEntry(QStringLiteral("kokoro-de-martin"), QStringLiteral("de"), {QStringLiteral("martin")}, QStringLiteral("kokoro.onnx"), onnxSize, QStringLiteral("voices.npz"), QFileInfo(voicesMartin).size())};
        writeFile(catalogFile, QJsonDocument(QJsonObject{{"format", 1}, {"release", "models-7"}, {"models", models}}).toJson());
    }
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100iTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100iTest"));
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    Config::forceAndroid(0);

    // libqbai refuses to load once a libsonic from outside the engine's folder is loaded (the system's libespeak-ng, used when
    // <build>/espeak-ng is missing, brings one; the packaged engine's static espeak-ng has none): load it first
    {
        QString why;
        if (!ai::Engine::instance().ensureLoaded(&why))
            info(QStringLiteral("NOTE  the fake engine did not load first: ") + why);
    }
    catalogTests();
    controlsTests();
    choiceTests();
    phonemizerTests();
    // the stand-in model of the English entry is installed by modelTests; the Session checks need it too
    modelTests(fakeOnnx, voicesEn);
    sessionTests();
    realTests();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
