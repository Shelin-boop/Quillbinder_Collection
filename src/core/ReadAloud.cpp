#include "core/ReadAloud.h"

#include "core/ReadAloudPresets.h"

#include "core/KokoroEngine.h"
#include "core/ModelMemory.h"
#include "core/ReadAloudAudio.h"
#include "core/TestSwitches.h"
#include "core/Zip.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMutex>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QWaitCondition>
#include <cmath>
#include <cstring>

namespace qb {
namespace readaloud {

static QString tr(const char *text)
{
    return QCoreApplication::translate("readaloud", text);
}

// ======================================================================================================== the choices

QStringList voiceIds()
{
    return {QStringLiteral("female1"), QStringLiteral("female2"), QStringLiteral("female3"),
            QStringLiteral("male1"),   QStringLiteral("male2"),   QStringLiteral("male3")};
}
QStringList styleIds() { return {QStringLiteral("calm"), QStringLiteral("neutral"), QStringLiteral("action")}; }
QStringList speedIds() { return {QStringLiteral("slow"), QStringLiteral("medium"), QStringLiteral("fast")}; }

QString voiceLabel(const QString &id)
{
    if (id == QLatin1String("female1")) return tr("Female 1");
    if (id == QLatin1String("female2")) return tr("Female 2");
    if (id == QLatin1String("female3")) return tr("Female 3");
    if (id == QLatin1String("male1")) return tr("Male 1");
    if (id == QLatin1String("male2")) return tr("Male 2");
    if (id == QLatin1String("male3")) return tr("Male 3");
    return id;
}
QString styleLabel(const QString &id)
{
    if (id == QLatin1String("calm")) return tr("Calm");
    if (id == QLatin1String("neutral")) return tr("Neutral");
    if (id == QLatin1String("action")) return tr("Action");
    return id;
}
QString speedLabel(const QString &id)
{
    if (id == QLatin1String("slow")) return tr("Slow");
    if (id == QLatin1String("medium")) return tr("Medium");
    if (id == QLatin1String("fast")) return tr("Fast");
    return id;
}
double speedFactor(const QString &id)
{
    if (id == QLatin1String("slow")) return 0.85;
    if (id == QLatin1String("fast")) return 1.15;
    return 1.0;
}

QStringList engineIds() { return {QStringLiteral("auto"), QStringLiteral("qwen"), QStringLiteral("kokoro")}; }
QString engineLabel(const QString &id)
{
    if (id == QLatin1String("qwen")) return tr("Qwen3-TTS");
    if (id == QLatin1String("kokoro")) return tr("Kokoro");
    return tr("Automatic");
}

StylePoint stylePoint(const QString &styleId)
{
    if (styleId == QLatin1String("calm"))
        return {3, 1};
    if (styleId == QLatin1String("action"))
        return {3, 5};
    return {3, 3};
}

Settings Settings::defaults(bool android)
{
    Settings s;
    s.barShown = !android;   // shown on Linux and Windows, hidden on Android
    return s;
}

static QString pick(const QString &v, const QStringList &allowed, const QString &fallback)
{
    return allowed.contains(v) ? v : fallback;
}

void Settings::clamp()
{
    if (emotion < 1 || emotion > 5 || expression < 1 || expression > 5)
        emotion = expression = 0;
    temperature = temperature > 0 ? qBound(0.1, temperature, 2.0) : 0.0;
    seed = seed >= 0 ? qMin<qint64>(seed, 2147483647) : -1;
    pitch = qBound(0.5, pitch, 2.0);
    sentencePauseMs = qBound(0, sentencePauseMs, 5000);
    paragraphPauseMs = qBound(0, paragraphPauseMs, 5000);
    innerPauseFactor = qBound(0.25, innerPauseFactor, 4.0);
    speedRate = speedRate > 0 ? qBound(0.7, speedRate, 1.4) : 0.0;
    if (!engineIds().contains(engine))
        engine = QStringLiteral("auto");
}

// 0.100.0: what a setting of 0.99.0 may name that is gone now: Pocket TTS and the other sizes of Qwen3-TTS. The settings switch to the
// one model (an empty name), and the speed measured for a gone model is forgotten.
bool isRetiredModel(const QString &id)
{
    return id.startsWith(QLatin1String("pocket-tts-")) || id == QLatin1String("qwen3-tts-0.6b-q8") || id == QLatin1String("qwen3-tts-1.7b-q4");
}

static void migrateSettings(QSettings &q)
{
    // q is inside the group "readaloud"
    const QString m = q.value(QStringLiteral("model")).toString();
    const ai::Catalog &cat = ai::Catalog::builtIn();
    if (!m.isEmpty() && !cat.model(m))   // (the catalog of this version has no Pocket TTS and only the one Qwen3-TTS)
        q.setValue(QStringLiteral("model"), QString());
    if (q.childGroups().contains(QStringLiteral("rtf"))) {
        q.beginGroup(QStringLiteral("rtf"));
        for (const QString &id : q.childGroups())
            if (isRetiredModel(id) && !cat.model(id))
                q.remove(id);
        q.endGroup();
    }
}

Settings Settings::load()
{
    Settings s = defaults(Config::isAndroid());
    QSettings q;
    q.beginGroup(QStringLiteral("readaloud"));
    migrateSettings(q);
    s.language = q.value(QStringLiteral("language"), s.language).toString();
    s.model = q.value(QStringLiteral("model"), s.model).toString();
    s.device = q.value(QStringLiteral("device"), s.device).toString();
    s.voice = pick(q.value(QStringLiteral("voice"), s.voice).toString(), voiceIds(), s.voice);
    s.style = pick(q.value(QStringLiteral("style"), s.style).toString(), styleIds(), s.style);
    s.speed = pick(q.value(QStringLiteral("speed"), s.speed).toString(), speedIds(), s.speed);
    s.barShown = q.value(QStringLiteral("barShown"), s.barShown).toBool();
    s.settingsOpened = q.value(QStringLiteral("settingsOpened"), false).toBool();
    s.emotion = q.value(QStringLiteral("emotion"), s.emotion).toInt();
    s.expression = q.value(QStringLiteral("expression"), s.expression).toInt();
    s.temperature = q.value(QStringLiteral("temperature"), s.temperature).toDouble();
    s.seed = q.value(QStringLiteral("seed"), s.seed).toLongLong();
    s.pitch = q.value(QStringLiteral("pitch"), s.pitch).toDouble();
    s.sentencePauseMs = q.value(QStringLiteral("sentencePauseMs"), s.sentencePauseMs).toInt();
    s.paragraphPauseMs = q.value(QStringLiteral("paragraphPauseMs"), s.paragraphPauseMs).toInt();
    s.innerPauseFactor = q.value(QStringLiteral("innerPauseFactor"), s.innerPauseFactor).toDouble();
    s.speedRate = q.value(QStringLiteral("speedRate"), s.speedRate).toDouble();
    const bool hadPreset = q.contains(QStringLiteral("presetId"));
    s.presetId = q.value(QStringLiteral("presetId")).toString();
    s.engine = pick(q.value(QStringLiteral("engine"), s.engine).toString(), engineIds(), s.engine);
    q.endGroup();
    s.clamp();
    if (!hadPreset)   // the settings of 0.99.0 (a voice and a style): the built-in preset of that voice and style
        s.presetId = presets::builtInId(effectiveLanguage(s), s.voice, s.style);
    return s;
}

void Settings::save() const
{
    QSettings q;
    q.beginGroup(QStringLiteral("readaloud"));
    q.setValue(QStringLiteral("language"), language);
    q.setValue(QStringLiteral("model"), model);
    q.setValue(QStringLiteral("device"), device);
    q.setValue(QStringLiteral("voice"), voice);
    q.setValue(QStringLiteral("style"), style);
    q.setValue(QStringLiteral("speed"), speed);
    q.setValue(QStringLiteral("barShown"), barShown);
    q.setValue(QStringLiteral("settingsOpened"), settingsOpened);
    q.setValue(QStringLiteral("emotion"), emotion);
    q.setValue(QStringLiteral("expression"), expression);
    q.setValue(QStringLiteral("temperature"), temperature);
    q.setValue(QStringLiteral("seed"), seed);
    q.setValue(QStringLiteral("pitch"), pitch);
    q.setValue(QStringLiteral("sentencePauseMs"), sentencePauseMs);
    q.setValue(QStringLiteral("paragraphPauseMs"), paragraphPauseMs);
    q.setValue(QStringLiteral("innerPauseFactor"), innerPauseFactor);
    q.setValue(QStringLiteral("speedRate"), speedRate);
    q.setValue(QStringLiteral("presetId"), presetId);
    q.setValue(QStringLiteral("engine"), engine);
    q.endGroup();
}

QString Settings::summary() const
{
    if (const presets::Preset p = presets::byId(presetId); !p.id.isEmpty())
        return p.name;
    return QStringLiteral("%1 · %2 · %3").arg(voiceLabel(voice), styleLabel(style), speedLabel(speed));
}

static int androidForce = -1;
bool Config::isAndroid()
{
    if (androidForce >= 0)
        return androidForce != 0;
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}
void Config::forceAndroid(int on) { androidForce = on; }

Config::Config() { m_s = Settings::load(); }
Config &Config::instance()
{
    static Config c;
    return c;
}
void Config::set(const Settings &s)
{
    m_s = s;
    m_s.clamp();
    m_s.save();
    emit changed();
}
void Config::reload()
{
    m_s = Settings::load();
    emit changed();
}

// ================================================================================================ languages and models

bool languageHasModel(const QString &code)
{
    static const QStringList spoken = {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"),
                                       QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru")};
    return spoken.contains(code);
}

QString effectiveLanguage(const Settings &s)
{
    if (!s.language.isEmpty())
        return s.language;
    const QString own = QLocale().name().left(2);
    return languageHasModel(own) && languageHasVoice(own) ? own : QStringLiteral("en");
}

static bool isQwen(const ai::CatalogModel *m);

bool languageHasVoice(const QString &code, const ai::Catalog &catalog)
{
    if (!languageHasModel(code))
        return false;
    if (languageHasKokoro(code, catalog))
        return true;
    const ai::CatalogModel *pack = voicePackModel(code, catalog);
    const ai::CatalogModel *styles = stylePackModel(code, catalog);
    for (const ai::CatalogModel *m : modelsFor(code, catalog))
        if (isQwen(m) && ((pack && pack->published()) || (styles && styles->published()) || voicePackInstalled(code) || stylePackInstalled(code)))
            return true;
    return false;
}

// THE ONE TABLE of the models, best sounding first (the first that is installed and fits the memory becomes the model). An entry
// is an id or the beginning of ids. Since 0.100.0 there is one model: Qwen3-TTS 1.7B Base Q8_0. A second engine (Kokoro) is added here.
static const char *const kModelOrder[] = {"qwen3-tts-1.7b-q8"};

const QStringList &modelOrder()
{
    static const QStringList order = [] {
        QStringList l;
        for (const char *e : kModelOrder)
            l << QString::fromLatin1(e);
        return l;
    }();
    return order;
}

QString modelId() { return QString::fromLatin1(kModelOrder[0]); }

bool modelUsable(QString *why, const ai::Catalog &catalog)
{
    auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    // Qwen3-TTS: the AI engine and the model's files
    QString qwenWhy;
    bool qwenOk = true;
    const ai::CatalogModel *m = catalog.model(modelId());
    if (!m) {
        qwenOk = false;
        qwenWhy = tr("The speech model is not part of this version.");
    } else if (!ai::Engine::instance().isInstalled()) {
        qwenOk = false;
        qwenWhy = tr("The AI engine is not installed.");
    } else if (!ai::isInstalled(*m) || ai::modelFile(*m, QStringLiteral("model")).isEmpty()) {
        qwenOk = false;
        qwenWhy = tr("The speech model is not installed.");
    }
    // Kokoro (0.100.0): its package, the AI engine (sound) and an installed model; the voice of the settings' gender, any language
    const Settings &s = Config::instance().get();
    QString kokoroWhy;
    bool kokoroOk = false;
    for (const ai::CatalogModel &km : catalog.models)
        if (isKokoroModel(&km) && ai::isInstalled(km)) {
            kokoroOk = true;
            break;
        }
    if (!kokoroOk)
        kokoroWhy = tr("No Kokoro voice is installed.");
    else if (!ai::Engine::instance().isInstalled()) {
        kokoroOk = false;
        kokoroWhy = tr("The AI engine is not installed.");
    } else if (!ai::kokoroEngineUsable(&kokoroWhy)) {
        kokoroOk = false;
    }
    const bool ok = s.engine == QLatin1String("kokoro") ? kokoroOk : s.engine == QLatin1String("qwen") ? qwenOk : (qwenOk || kokoroOk);
    if (!ok)
        return no(s.engine == QLatin1String("kokoro") ? kokoroWhy : qwenWhy);
    if (why)
        why->clear();
    return true;
}

static int rankOf(const QString &id)
{
    const QStringList &o = modelOrder();
    for (int i = 0; i < o.size(); ++i)
        if (id == o[i] || id.startsWith(o[i]))
            return i;
    return int(o.size());
}

QList<const ai::CatalogModel *> modelsFor(const QString &language, const ai::Catalog &catalog)
{
    QList<const ai::CatalogModel *> out;
    for (const ai::CatalogModel &m : catalog.models)
        if (m.is(QStringLiteral("tts")) && (m.languages.contains(language) || m.languages.contains(QStringLiteral("*"))))
            out << &m;
    std::stable_sort(out.begin(), out.end(), [](const ai::CatalogModel *a, const ai::CatalogModel *b) { return rankOf(a->id) < rankOf(b->id); });
    return out;
}

Fit fitOf(const ai::CatalogModel &m, const QString &choice, const QList<ai::Device> &devices)
{
    Fit f;
    f.need = qint64(m.memoryMB) * 1024 * 1024;
    auto size = [](qint64 b) { return QLocale().formattedDataSize(b, 1, QLocale::DataSizeSIFormat); };
    // audit READALOUD-6: a model this program has loaded already is in the memory it needs: the system's free memory does not
    // count it, so it would look as if there were no room for the model that is there
    for (const modelmem::LoadedModel &lm : modelmem::ModelMemory::instance().models())
        if (lm.id == QStringLiteral("read-aloud:") + m.id) {
            f.fits = true;
            f.where = lm.where;
            f.text = tr("loaded");
            return f;
        }
    if (choice == QLatin1String("auto") || choice.startsWith(QLatin1String("gpu:"))) {
        const ai::Device d = ai::pickDevice(devices, choice, f.need);
        if (d.gpu && d.free >= f.need) {
            f.fits = true;
            f.where = d.where();
            f.text = tr("fits on %1").arg(d.name);
            return f;
        }
        if (choice.startsWith(QLatin1String("gpu:")) && d.gpu) {
            f.where = d.where();
            f.text = tr("does not fit (needs %1)").arg(size(f.need));
            return f;
        }
    }
    f.where = QStringLiteral("ram");
    const modelmem::DeviceFigures ram = modelmem::ModelMemory::instance().device(QStringLiteral("ram"));
    if (!ram.valid() || f.need <= 0 || ram.available >= f.need) {
        f.fits = true;
        f.text = tr("fits in RAM");
    } else {
        f.text = tr("does not fit (needs %1)").arg(size(f.need));
    }
    return f;
}

static QString speedKey(const QString &id, const QString &device)
{
    QString d = device;
    d.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QLatin1Char(':'), QLatin1Char('_'));
    return QStringLiteral("readaloud/rtf/") + id + QLatin1Char('/') + d;
}
double measuredSpeed(const QString &modelId, const QString &deviceChoice)
{
    return QSettings().value(speedKey(modelId, deviceChoice), 0.0).toDouble();
}
void rememberSpeed(const QString &modelId, const QString &deviceChoice, double ratio)
{
    QSettings().setValue(speedKey(modelId, deviceChoice), ratio);
}

// ---- Kokoro (0.100.0, item 141)

namespace {
struct KokoroVoiceGender {
    const char *name;
    bool female;
};
// the voices of the catalog's Kokoro entries and their gender (the English two are the best rated of Kokoro's American English voices:
// af_heart A and am_michael C+, tied with am_fenrir and am_puck; the German two are the voices Victoria and Martin of kikiri-tts)
const KokoroVoiceGender kKokoroVoices[] = {{"af_heart", true}, {"am_michael", false}, {"victoria", true}, {"martin", false}};

bool isFemaleId(const QString &voiceId) { return voiceId.startsWith(QLatin1String("female")); }
} // namespace

bool isKokoroModel(const ai::CatalogModel *m) { return m && m->engine == QLatin1String("kokoro"); }

QStringList kokoroVoiceIds() { return {QStringLiteral("female1"), QStringLiteral("male1")}; }

QString kokoroVoiceName(const ai::CatalogModel &m, const QString &voiceId)
{
    const bool female = isFemaleId(voiceId);
    for (const QString &v : m.voices)
        for (const KokoroVoiceGender &g : kKokoroVoices)
            if (v == QLatin1String(g.name) && g.female == female)
                return v;
    return QString();
}

const ai::CatalogModel *kokoroModelFor(const QString &language, const QString &voiceId, const ai::Catalog &catalog)
{
    for (const ai::CatalogModel &m : catalog.models)
        if (isKokoroModel(&m) && m.languages.contains(language) && !kokoroVoiceName(m, voiceId).isEmpty())
            return &m;
    return nullptr;
}

bool languageHasKokoro(const QString &language, const ai::Catalog &catalog)
{
    for (const ai::CatalogModel &m : catalog.models)
        if (isKokoroModel(&m) && m.languages.contains(language))
            return true;
    return false;
}

bool kokoroUsable(const QString &language, const QString &voiceId, QString *why, const ai::Catalog &catalog)
{
    auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    const ai::CatalogModel *m = kokoroModelFor(language, voiceId, catalog);
    if (!m)
        return no(tr("Kokoro has no voice for this language."));
    if (!ai::isInstalled(*m))
        return no(tr("The Kokoro voice is not installed."));
    if (!ai::Engine::instance().isInstalled())
        return no(tr("The AI engine is not installed."));
    QString e;
    if (!ai::kokoroEngineUsable(&e))
        return no(e);
    if (why)
        why->clear();
    return true;
}

Controls controlsFor(bool kokoro)
{
    Controls c;
    if (kokoro) {
        c.style = c.emotionExpression = c.liveliness = c.seed = false;
        c.voices = kokoroVoiceIds();
    } else {
        c.voices = voiceIds();
    }
    return c;
}

EngineChoice chooseEngine(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled, const ai::Catalog &catalog)
{
    EngineChoice r;
    const QString lang = effectiveLanguage(s);
    auto usable = [&](const ai::CatalogModel *m) { return m && (!onlyInstalled || ai::isInstalled(*m)); };
    auto speaks = [&](const ai::CatalogModel *m) { return m && (m->languages.contains(lang) || m->languages.contains(QStringLiteral("*"))); };
    auto give = [&](const ai::CatalogModel *m, const QString &reason, const QString &text) {
        r.model = m;
        r.kokoro = isKokoroModel(m);
        r.reason = reason;
        r.text = text;
        return r;
    };
    // a model named in the settings (an older setting, the checks)
    if (!s.model.isEmpty()) {
        const ai::CatalogModel *m = catalog.model(s.model);
        if (speaks(m) && usable(m))
            return give(m, QStringLiteral("setting"), tr("The model was chosen in the settings."));
    }
    const ai::CatalogModel *qwen = catalog.model(modelId());
    if (!speaks(qwen))
        qwen = nullptr;
    const ai::CatalogModel *kokoro = kokoroModelFor(lang, s.voice, catalog);
    if (s.engine == QLatin1String("kokoro"))
        return usable(kokoro) ? give(kokoro, QStringLiteral("setting"), tr("Kokoro reads because you chose it.")) : give(nullptr, QStringLiteral("none"), QString());
    if (s.engine == QLatin1String("qwen")) {
        if (!usable(qwen))
            return give(nullptr, QStringLiteral("none"), QString());
        // (audit READALOUD-6: an installed model whose memory is not free right now is still chosen; the load rule says why it
        // cannot load, and then Kokoro takes over when it is installed)
        return give(qwen, QStringLiteral("setting"), tr("Qwen3-TTS reads because you chose it."));
    }
    // Automatic: Kokoro counts only when its engine package works too (a reading with Kokoro must not fail when Qwen3-TTS would read)
    auto kokoroReads = [&] { return usable(kokoro) && (!onlyInstalled || kokoroUsable(lang, s.voice, nullptr, catalog)); };
    if (!usable(qwen)) {
        if (kokoroReads())
            return give(kokoro, QStringLiteral("only-kokoro"), tr("Kokoro reads because Qwen3-TTS is not installed."));
        return give(nullptr, QStringLiteral("none"), QString());
    }
    const bool fits = fitOf(*qwen, s.device, devices).fits;
    const bool slow = measuredSpeed(qwen->id, s.device) > 1.0;
    if (!fits || slow) {
        if (kokoroReads())
            return give(kokoro, fits ? QStringLiteral("slow") : QStringLiteral("memory"),
                        fits ? tr("Kokoro reads because Qwen3-TTS is slower than real time on this computer.")
                             : tr("Kokoro reads because Qwen3-TTS does not fit this computer's memory."));
    }
    if (qwen && fits && !slow)
        return give(qwen, QStringLiteral("default"), tr("Qwen3-TTS reads."));
    // as before 0.100.0: another model of the language that fits and is not slower than real time comes first, then any that fits
    const QList<const ai::CatalogModel *> all = modelsFor(lang, catalog);
    for (int pass = 0; pass < 2; ++pass)
        for (const ai::CatalogModel *m : all) {
            if (isKokoroModel(m) || (onlyInstalled && !ai::isInstalled(*m)) || !fitOf(*m, s.device, devices).fits)
                continue;
            if (pass == 0 && measuredSpeed(m->id, s.device) > 1.0)
                continue;
            return give(m, QStringLiteral("default"), tr("Qwen3-TTS reads."));
        }
    return give(qwen, QStringLiteral("default"), tr("Qwen3-TTS reads."));
}

const ai::CatalogModel *speedTestModel(const Settings &s, const ai::Catalog &catalog)
{
    const QString lang = effectiveLanguage(s);
    if (!s.model.isEmpty()) {
        const ai::CatalogModel *m = catalog.model(s.model);
        if (m && ai::isInstalled(*m) && (m->languages.contains(lang) || m->languages.contains(QStringLiteral("*"))))
            return m;
    }
    const ai::CatalogModel *kokoro = kokoroModelFor(lang, s.voice, catalog);
    if (kokoro && !ai::isInstalled(*kokoro))
        kokoro = nullptr;
    if (s.engine == QLatin1String("kokoro"))
        return kokoro;
    const ai::CatalogModel *qwen = catalog.model(modelId());
    if (qwen && ai::isInstalled(*qwen))
        return qwen;
    return s.engine == QLatin1String("qwen") ? nullptr : kokoro;
}

const ai::CatalogModel *resolveModel(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled,
                                     const ai::Catalog &catalog)
{
    const EngineChoice c = chooseEngine(s, devices, onlyInstalled, catalog);
    if (c.model || onlyInstalled)
        return c.model;
    // for the page: the model that would be downloaded; without any candidate the first model of the language
    const QList<const ai::CatalogModel *> all = modelsFor(effectiveLanguage(s), catalog);
    return all.isEmpty() ? nullptr : all.first();
}

// ============================================================================================ models that are gone

QList<RemovedFile> removedModelFiles()
{
    QList<RemovedFile> out;
    const QString root = ai::modelsRoot();
    const QFileInfoList dirs = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &d : dirs) {
        if (!isRetiredModel(d.fileName()) || ai::Catalog::builtIn().model(d.fileName()) || d.isSymLink())
            continue;
        QDirIterator it(d.absoluteFilePath(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (it.fileInfo().isSymLink())
                continue;
            out.append({it.filePath(), it.fileInfo().size(), d.fileName()});
        }
    }
    std::sort(out.begin(), out.end(), [](const RemovedFile &a, const RemovedFile &b) { return a.path < b.path; });
    return out;
}

bool removeRemovedFiles(const QList<RemovedFile> &files, QString *error)
{
    // only what removedModelFiles() lists now is touched, whatever the caller passes
    QStringList allowed;
    for (const RemovedFile &f : removedModelFiles())
        allowed << f.path;
    bool ok = true;
    QStringList dirs;
    for (const RemovedFile &f : files) {
        if (!allowed.contains(f.path))
            continue;
        if (!QFile::remove(f.path)) {
            ok = false;
            if (error)
                *error = tr("%1 could not be removed.").arg(QDir::toNativeSeparators(f.path));
            continue;
        }
        dirs << QFileInfo(f.path).absolutePath();
    }
    // the folders the removal emptied (the model's own folder and its subfolders); a folder that still holds something stays
    for (const QString &d : std::as_const(dirs)) {
        QDir dir(d);
        while (dir.absolutePath().size() > ai::modelsRoot().size() + 1 && dir.absolutePath().startsWith(ai::modelsRoot() + QLatin1Char('/'))
               && dir.isEmpty() && QDir().rmdir(dir.absolutePath()))
            dir.cdUp();
    }
    return ok;
}

// ================================================================================================ voices and styles

QString qwenClipFile(const QString &language, const QString &voiceId, const QString &styleId)
{
    const QString name = voiceId + QLatin1Char('-') + styleId + QStringLiteral(".wav");
    const QString own = voicesDir(language) + QLatin1Char('/') + name;
    if (QFileInfo::exists(own))
        return own;
    const QString flat = ai::modelsRoot() + QStringLiteral("/read-aloud-voices/") + name;
    return QFileInfo::exists(flat) ? flat : own;
}

// ================================================================================================ the voice packs

static bool plainLanguage(const QString &l)
{
    return l.size() == 2 && l[0] >= QLatin1Char('a') && l[0] <= QLatin1Char('z') && l[1] >= QLatin1Char('a') && l[1] <= QLatin1Char('z');
}
QString voicePackId(const QString &language) { return QStringLiteral("voices-") + language; }
QString voicesDir(const QString &language)
{
    return ai::modelsRoot() + QStringLiteral("/read-aloud-voices/") + (plainLanguage(language) ? language : QStringLiteral("xx"));
}
const ai::CatalogModel *voicePackModel(const QString &language, const ai::Catalog &catalog)
{
    const ai::CatalogModel *m = catalog.model(voicePackId(language));
    return m && m->is(QStringLiteral("voicepack")) ? m : nullptr;
}
bool voicePackInstalled(const QString &language)
{
    return !QDir(voicesDir(language)).entryList({QStringLiteral("*.wav")}, QDir::Files).isEmpty();
}
QStringList voicePackNames()
{
    QStringList n = {QStringLiteral("voices.json")};
    for (const QString &v : voiceIds())
        for (const QString &s : styleIds())
            n << v + QLatin1Char('-') + s + QStringLiteral(".wav") << v + QLatin1Char('-') + s + QStringLiteral(".txt");
    return n;
}

// ---- the style packs (0.100.0)

QString stylePackId(const QString &language) { return QStringLiteral("styles-") + language; }
QString stylesDir(const QString &language)
{
    return ai::modelsRoot() + QStringLiteral("/read-aloud-styles/") + (plainLanguage(language) ? language : QStringLiteral("xx"));
}
const ai::CatalogModel *stylePackModel(const QString &language, const ai::Catalog &catalog)
{
    const ai::CatalogModel *m = catalog.model(stylePackId(language));
    return m && m->is(QStringLiteral("stylepack")) ? m : nullptr;
}
bool stylePackInstalled(const QString &language)
{
    return !QDir(stylesDir(language)).entryList({QStringLiteral("*.wav")}, QDir::Files).isEmpty();
}
static QString clipName(const QString &voiceId, StylePoint p)
{
    return QStringLiteral("%1-e%2x%3.wav").arg(voiceId).arg(p.emotion).arg(p.expression);
}
QStringList stylePackNames()
{
    QStringList n = {QStringLiteral("styles.json")};
    for (const QString &v : voiceIds())
        for (int e = 1; e <= 5; ++e)
            for (int x = 1; x <= 5; ++x)
                n << clipName(v, {e, x});
    return n;
}
QString styleClipFile(const QString &language, const QString &voiceId, StylePoint point)
{
    if (point.emotion < 1 || point.emotion > 5 || point.expression < 1 || point.expression > 5)
        return QString();
    const QString f = stylesDir(language) + QLatin1Char('/') + clipName(voiceId, point);
    return QFileInfo::exists(f) ? f : QString();
}
QString styleClipText(const QString &language)
{
    QFile f(stylesDir(language) + QStringLiteral("/styles.json"));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("text")).toString().trimmed();
}

// unpacks `zipFile` into `target` (a name outside `allowed`, a path or a name twice refuses the whole pack: nothing changes)
static bool installPackInto(const QString &zipFile, const QString &target, const QStringList &allowed, const QString &notZip,
                            const QString &notBelong, const QString &empty, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const ZipReader zip(zipFile);
    if (!zip.isValid())
        return fail(notZip);
    const QStringList names = zip.fileNames();
    QStringList seen;
    for (const QString &n : names) {
        if (!allowed.contains(n) || seen.contains(n))
            return fail(notBelong.arg(n));
        seen << n;
    }
    if (names.isEmpty())
        return fail(empty);
    const QString tmp = target + QStringLiteral(".new");
    QDir(tmp).removeRecursively();
    if (!QDir().mkpath(tmp))
        return fail(tr("%1 could not be made.").arg(QDir::toNativeSeparators(tmp)));
    for (const QString &n : names) {
        QString why;
        if (!zip.extractFile(n, tmp + QLatin1Char('/') + n, &why)) {
            QDir(tmp).removeRecursively();
            return fail(why.isEmpty() ? tr("%1 could not be written.").arg(n) : why);
        }
    }
    QDir(target).removeRecursively();
    if (!QDir().rename(tmp, target)) {
        QDir(tmp).removeRecursively();
        return fail(tr("%1 could not be written.").arg(QDir::toNativeSeparators(target)));
    }
    return true;
}

bool installStylePack(const QString &zipFile, const QString &language, QString *error)
{
    if (!plainLanguage(language)) {
        if (error)
            *error = tr("The language of the style pack is not valid.");
        return false;
    }
    return installPackInto(zipFile, stylesDir(language), stylePackNames(), tr("The style pack cannot be read as a zip file."),
                           tr("The style pack holds a file that does not belong to it (%1), so it was not installed."),
                           tr("The style pack is empty."), error);
}

bool installStylePackModel(const ai::CatalogModel &pack, QString *error)
{
    if (pack.files.isEmpty() || pack.languages.isEmpty()) {
        if (error)
            *error = tr("The style pack has no file.");
        return false;
    }
    return installStylePack(ai::modelDir(pack.id) + QLatin1Char('/') + pack.files.first().name, pack.languages.first(), error);
}

const ai::CatalogModel *stylePackWanted(const QString &language, const ai::Catalog &catalog)
{
    const ai::CatalogModel *p = stylePackModel(language, catalog);
    if (!p || !p->published() || !anyQwenInstalled(catalog) || (ai::isInstalled(*p) && stylePackInstalled(language)))
        return nullptr;
    return p;
}

bool installVoicePack(const QString &zipFile, const QString &language, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!plainLanguage(language))
        return fail(tr("The language of the voice pack is not valid."));
    const ZipReader zip(zipFile);
    if (!zip.isValid())
        return fail(tr("The voice pack cannot be read as a zip file."));
    const QStringList names = zip.fileNames();
    const QStringList allowed = voicePackNames();
    QStringList seen;
    for (const QString &n : names) {
        if (!allowed.contains(n) || seen.contains(n))
            return fail(tr("The voice pack holds a file that does not belong to it (%1), so it was not installed.").arg(n));
        seen << n;
    }
    if (names.isEmpty())
        return fail(tr("The voice pack is empty."));
    const QString target = voicesDir(language);
    const QString tmp = target + QStringLiteral(".new");
    QDir(tmp).removeRecursively();
    if (!QDir().mkpath(tmp))
        return fail(tr("%1 could not be made.").arg(QDir::toNativeSeparators(tmp)));
    for (const QString &n : names) {
        QString why;
        if (!zip.extractFile(n, tmp + QLatin1Char('/') + n, &why)) {
            QDir(tmp).removeRecursively();
            return fail(why.isEmpty() ? tr("%1 could not be written.").arg(n) : why);
        }
    }
    QDir(target).removeRecursively();
    if (!QDir().rename(tmp, target)) {
        QDir(tmp).removeRecursively();
        return fail(tr("%1 could not be written.").arg(QDir::toNativeSeparators(target)));
    }
    return true;
}

bool installVoicePackModel(const ai::CatalogModel &pack, QString *error)
{
    if (pack.files.isEmpty() || pack.languages.isEmpty()) {
        if (error)
            *error = tr("The voice pack has no file.");
        return false;
    }
    return installVoicePack(ai::modelDir(pack.id) + QLatin1Char('/') + pack.files.first().name, pack.languages.first(), error);
}

bool anyQwenInstalled(const ai::Catalog &catalog)
{
    for (const ai::CatalogModel &m : catalog.models)
        if (isQwen(&m) && ai::isInstalled(m))
            return true;
    return false;
}

const ai::CatalogModel *voicePackWanted(const QString &language, const ai::Catalog &catalog)
{
    const ai::CatalogModel *p = voicePackModel(language, catalog);
    if (!p || !p->published() || !anyQwenInstalled(catalog) || (ai::isInstalled(*p) && voicePackInstalled(language)))
        return nullptr;
    return p;
}

bool removeVoicePacksIfNoQwen(const ai::Catalog &catalog)
{
    if (anyQwenInstalled(catalog))
        return false;
    bool any = false;
    for (const ai::CatalogModel &m : catalog.models)
        if ((m.is(QStringLiteral("voicepack")) || m.is(QStringLiteral("stylepack"))) && QFileInfo::exists(ai::modelDir(m.id))) {
            ai::removeModel(m);
            any = true;
        }
    for (const QString &l : QStringList{QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"),
                                        QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru")})
    {
        if (QFileInfo::exists(voicesDir(l))) {
            QDir(voicesDir(l)).removeRecursively();
            any = true;
        }
        if (QFileInfo::exists(stylesDir(l))) {
            QDir(stylesDir(l)).removeRecursively();
            any = true;
        }
    }
    return any;
}

static quint32 le32(const QByteArray &b, int p) { return quint32(uchar(b[p])) | quint32(uchar(b[p + 1])) << 8 | quint32(uchar(b[p + 2])) << 16 | quint32(uchar(b[p + 3])) << 24; }
static quint16 le16(const QByteArray &b, int p) { return quint16(uchar(b[p]) | uchar(b[p + 1]) << 8); }

bool readWav(const QString &file, QVector<float> *mono, int *rate)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray b = f.readAll();
    if (b.size() < 44 || b.mid(0, 4) != "RIFF" || b.mid(8, 4) != "WAVE")
        return false;
    int format = 0, channels = 1, bits = 16, hz = 0;
    int pos = 12;
    while (pos + 8 <= b.size()) {
        const QByteArray id = b.mid(pos, 4);
        const qint64 size = le32(b, pos + 4);
        const int body = pos + 8;
        if (id == "fmt " && body + 16 <= b.size()) {
            format = le16(b, body);
            channels = qMax<int>(1, le16(b, body + 2));
            hz = int(le32(b, body + 4));
            bits = le16(b, body + 14);
        } else if (id == "data") {
            const qint64 n = qMin<qint64>(size, b.size() - body);
            const int bytes = bits / 8;
            if (hz <= 0 || bytes <= 0 || !((format == 1 && bits == 16) || (format == 3 && bits == 32)))
                return false;
            const qint64 frames = n / (bytes * channels);
            QVector<float> out;
            out.resize(int(frames));
            for (qint64 i = 0; i < frames; ++i) {
                const int p = body + int(i) * bytes * channels;
                if (format == 1) {
                    out[int(i)] = float(qint16(le16(b, p))) / 32768.0f;
                } else {
                    const quint32 u = le32(b, p);
                    float v;
                    std::memcpy(&v, &u, 4);
                    out[int(i)] = v;
                }
            }
            if (mono)
                *mono = out;
            if (rate)
                *rate = hz;
            return !out.isEmpty();
        }
        pos = body + int(size) + int(size & 1);
    }
    return false;
}

static bool isQwen(const ai::CatalogModel *m) { return m && m->engine == QLatin1String("qwen3-tts"); }

QString referenceClip(const QString &language, const QString &voiceId, const QString &styleId, StylePoint point)
{
    const QString own = styleClipFile(language, voiceId, point);
    if (!own.isEmpty())
        return own;
    // until the style pack is installed: the voice pack's clip of the built-in style that is this point (0.99.0's clips)
    Q_UNUSED(styleId)
    for (const QString &id : styleIds())
        if (stylePoint(id) == point) {
            const QString f = qwenClipFile(language, voiceId, id);
            if (QFileInfo::exists(f))
                return f;
        }
    return QString();
}

Availability voiceAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, const QString &)
{
    Availability a;
    if (isKokoroModel(m)) {
        // (Kokoro has one female and one male voice per language: Female 2 and 3 read with the female one when Automatic falls
        // back to Kokoro; the page offers only controlsFor(true).voices)
        if (kokoroVoiceName(*m, voiceId).isEmpty()) {
            a.ok = false;
            a.reason = tr("This Kokoro model has no voice of this kind.");
        }
        return a;
    }
    if (isQwen(m) && referenceClip(language, voiceId, QStringLiteral("neutral"), stylePoint(QStringLiteral("neutral"))).isEmpty()) {
        a.ok = false;
        a.reason = tr("Voice not installed yet.");
    }
    return a;
}

Availability pointAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, StylePoint point)
{
    Availability a;
    if (isQwen(m) && referenceClip(language, voiceId, QString(), point).isEmpty()) {
        a.ok = false;
        a.reason = stylePackInstalled(language) ? tr("This style is not in the style pack.") : tr("Voice not installed yet.");
    }
    return a;
}

Availability styleAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, const QString &styleId)
{
    Availability a;
    if (isQwen(m) && referenceClip(language, voiceId, styleId, stylePoint(styleId)).isEmpty()) {
        a.ok = false;
        a.reason = tr("Voice not installed yet.");
    }
    return a;
}

// the clip's text: the style pack's one text for all its clips, or the .txt beside a voice pack's clip
static QString clipTextOf(const QString &file, const QString &language)
{
    if (file.startsWith(stylesDir(language) + QLatin1Char('/')))
        return styleClipText(language);
    QFile t(file.left(file.size() - 4) + QStringLiteral(".txt"));
    return t.open(QIODevice::ReadOnly) ? QString::fromUtf8(t.readAll()).trimmed() : QString();
}

static bool makeVoiceAt(const ai::CatalogModel &m, const QString &language, const QString &voiceId, const QString &styleId, StylePoint point,
                        ai::Voice *out, QString *why)
{
    *out = ai::Voice();
    const Availability va = voiceAvailability(&m, language, voiceId, styleId);
    if (!va.ok) {
        if (why)
            *why = va.reason;
        return false;
    }
    if (isKokoroModel(&m)) {
        out->preset = kokoroVoiceName(m, voiceId);   // Kokoro has no reference clips: the style, emotion and expression do not apply
        return true;
    }
    if (isQwen(&m)) {
        QString file = referenceClip(language, voiceId, styleId, point);
        if (file.isEmpty())   // a style that has no clip yet: the neutral one
            file = referenceClip(language, voiceId, QStringLiteral("neutral"), stylePoint(QStringLiteral("neutral")));
        if (!readWav(file, &out->clip, &out->clipRate)) {
            if (why)
                *why = tr("The voice's reference clip cannot be read.");
            return false;
        }
        out->clipText = clipTextOf(file, language);
    }
    return true;
}

bool makeVoice(const ai::CatalogModel &m, const QString &language, const QString &voiceId, const QString &styleId, ai::Voice *out,
               QString *why)
{
    return makeVoiceAt(m, language, voiceId, styleId, stylePoint(styleId), out, why);
}

bool makeVoice(const ai::CatalogModel &m, const QString &language, const Settings &s, ai::Voice *out, QString *why)
{
    return makeVoiceAt(m, language, s.voice, s.style, s.point(), out, why);
}

// ======================================================================================================== sentences

QList<PauseKind> pauseKinds(const QString &text, const QList<Span> &spans)
{
    QList<PauseKind> out;
    for (int i = 0; i < spans.size(); ++i) {
        const int end = spans[i].start + spans[i].length;
        const int next = i + 1 < spans.size() ? spans[i + 1].start : int(text.size());
        bool paragraph = i + 1 >= spans.size();   // the end of the text ends a paragraph
        for (int k = end; k < next && k < text.size(); ++k)
            if (text[k] == QLatin1Char('\n') || text[k] == QChar(0x2029))
                paragraph = true;
        if (paragraph) {
            out << PauseKind::Paragraph;
            continue;
        }
        // a piece that was cut inside a sentence does not end with a sentence's final mark (a closing quote or bracket may follow it)
        int k = end;
        while (k > spans[i].start && (text[k - 1] == QLatin1Char('"') || text[k - 1] == QLatin1Char('\'') || text[k - 1] == QLatin1Char(')')
                                      || text[k - 1] == QChar(0x201D) || text[k - 1] == QChar(0x2019) || text[k - 1] == QChar(0x00BB)))
            --k;
        const QChar last = k > spans[i].start ? text[k - 1] : QChar();
        out << (last == QLatin1Char('.') || last == QLatin1Char('!') || last == QLatin1Char('?') || last == QChar(0x2026) ? PauseKind::Sentence
                                                                                                                         : PauseKind::None);
    }
    return out;
}

int pauseMs(PauseKind kind, const Settings &s)
{
    return kind == PauseKind::Sentence ? s.sentencePauseMs : kind == PauseKind::Paragraph ? s.paragraphPauseMs : 0;
}

bool hasInnerPause(const QString &piece)
{
    // not the last character: a comma at the end of a piece is a cut, not a pause inside
    for (int i = 0; i + 1 < piece.size(); ++i) {
        const QChar c = piece[i];
        if (c == QLatin1Char(',') || c == QLatin1Char(':') || c == QLatin1Char(';') || c == QChar(0x2013) || c == QChar(0x2014)
            || c == QChar(0x2015) || (c == QLatin1Char('-') && i > 0 && piece[i - 1].isSpace() && piece[i + 1].isSpace()))
            return true;
    }
    return false;
}

QList<Span> splitSentences(const QString &text, int maxLength)
{
    QList<Span> out;
    const int n = int(text.size());
    auto add = [&](int a, int b) {   // [a, b) trimmed; cut when too long
        while (a < b && text[a].isSpace())
            ++a;
        while (b > a && text[b - 1].isSpace())
            --b;
        while (b - a > maxLength) {
            int cut = -1;
            for (int i = a + maxLength; i > a + maxLength / 2; --i)
                if (text[i - 1] == QLatin1Char(',') || text[i - 1] == QLatin1Char(';') || text[i - 1] == QLatin1Char(':')) {
                    cut = i;
                    break;
                }
            if (cut < 0)
                for (int i = a + maxLength; i > a + maxLength / 2; --i)
                    if (text[i - 1].isSpace()) {
                        cut = i;
                        break;
                    }
            if (cut < 0)
                cut = a + maxLength;
            int e = cut;
            while (e > a && text[e - 1].isSpace())
                --e;
            out.append({a, e - a});
            a = cut;
            while (a < b && text[a].isSpace())
                ++a;
        }
        if (b > a)
            out.append({a, b - a});
    };
    int start = 0;
    int i = 0;
    while (i < n) {
        const QChar c = text[i];
        if (c == QLatin1Char('\n') || c == QChar(0x2029)) {
            add(start, i);
            start = ++i;
            continue;
        }
        if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QChar(0x2026)) {
            int j = i + 1;
            while (j < n && (text[j] == QLatin1Char('.') || text[j] == QLatin1Char('!') || text[j] == QLatin1Char('?')))
                ++j;
            while (j < n && (text[j] == QLatin1Char('"') || text[j] == QLatin1Char('\'') || text[j] == QLatin1Char(')') || text[j] == QChar(0x201D)
                             || text[j] == QChar(0x2019) || text[j] == QChar(0x00BB)))
                ++j;
            bool boundary = j >= n || text[j].isSpace();
            if (boundary && j < n && c == QLatin1Char('.')) {
                int k = j;
                while (k < n && text[k].isSpace() && text[k] != QLatin1Char('\n'))
                    ++k;
                // "etc. and", "Dr. smith": a lower-case letter goes on; a word of one or two letters before the dot (Dr, Mr, St) too
                int w = i;
                while (w > start && text[w - 1].isLetter())
                    --w;
                const int wordLen = i - w;
                if (k < n && text[k].isLower())
                    boundary = false;
                else if (wordLen >= 1 && wordLen <= 2 && text[w].isUpper() && k < n && text[k].isUpper() && wordLen == 2)
                    boundary = false;
            }
            if (boundary) {
                add(start, j);
                start = j;
            }
            i = j;
            continue;
        }
        ++i;
    }
    add(start, n);
    return out;
}

// ============================================================================================= where the sound goes

namespace {
// the sound output of the AI engine (libqbai, miniaudio): mono float PCM, only played
class EngineOutput : public Output
{
public:
    ~EngineOutput() override
    {
        if (m_out)
            m_api->output_close(m_out);
    }
    bool init(const qbai_api *api) { m_api = api; return api && api->size >= int(QBAI_API_V2_SIZE) && api->output_open; }
    bool open(int rate, QString *error) override
    {
        m_rate = rate;
        m_out = m_api->output_open(rate, 1);
        if (!m_out) {
            if (error)
                *error = QString::fromUtf8(m_api->last_error());
            return false;
        }
        return true;
    }
    void write(const float *samples, qint64 count) override { if (m_out) m_api->output_write(m_out, samples, count); }
    qint64 playedMs() const override { return m_out && m_rate > 0 ? m_api->output_played(m_out) * 1000 / m_rate : 0; }
    void pause() override { if (m_out) m_api->output_pause(m_out); }
    void resume() override { if (m_out) m_api->output_resume(m_out); }
    void stop() override { if (m_out) m_api->output_stop(m_out); }

private:
    const qbai_api *m_api = nullptr;
    qbai_output *m_out = nullptr;
    int m_rate = 0;
};
} // namespace

Output *makeOutput(QString *why)
{
    ai::Engine &e = ai::Engine::instance();
    if (!e.ensureLoaded(why))
        return nullptr;
    auto *o = new EngineOutput;
    if (!o->init(e.apiFor(2))) {   // the sound output is part of version 2 (a version 3 engine answers it with its older table)
        delete o;
        if (why)
            *why = tr("The installed AI engine cannot play sound; install its newest version.");
        return nullptr;
    }
    return o;
}

// ============================================================================================================ reading

LookAhead lookAheadFor(double ratio)
{
    LookAhead l;
    if (ratio > 1.0) {
        l.ahead = 4;
        l.prebuffer = 3;
    }
    return l;
}

static QString testSentence(const QString &lang)
{
    static const QHash<QString, QString> t = {
        {QStringLiteral("en"), QStringLiteral("The quick brown fox jumps over the lazy dog.")},
        {QStringLiteral("de"), QStringLiteral("Der schnelle braune Fuchs springt über den faulen Hund.")},
        {QStringLiteral("es"), QStringLiteral("El rápido zorro marrón salta sobre el perro perezoso.")},
        {QStringLiteral("fr"), QStringLiteral("Le rapide renard brun saute par-dessus le chien paresseux.")},
        {QStringLiteral("pt"), QStringLiteral("A rápida raposa marrom pula sobre o cão preguiçoso.")},
        {QStringLiteral("it"), QStringLiteral("La rapida volpe marrone salta sopra il cane pigro.")},
        {QStringLiteral("ru"), QStringLiteral("Быстрая коричневая лиса прыгает через ленивую собаку.")}};
    return t.value(lang, t.value(QStringLiteral("en")));
}

static QHash<QString, ai::Model *> &models()
{
    static QHash<QString, ai::Model *> m;
    return m;
}

ai::Model *Session::modelFor(const QString &catalogId, modelmem::ModelMemory *memory, bool create)
{
    const QString id = QStringLiteral("read-aloud:") + catalogId;
    ai::Model *m = models().value(id);
    if (!m && create) {
        m = new ai::Model(id, memory);
        models().insert(id, m);
    }
    return m;
}

void Session::forgetModels()
{
    for (ai::Model *m : std::as_const(models())) {
        m->unload();
        delete m;
    }
    models().clear();
}

// The worker thread: loads the model (when it is not loaded) and makes the sentences one after the other, no more than `ahead`
// before the one that plays.
class Session::Worker : public QThread
{
public:
    ai::Model *model = nullptr;
    ai::ModelFiles files;
    QString device, language;
    ai::Voice voice;
    double speed = 1.0;
    double pitch = 1.0;
    ai::SynthOptions options;
    double innerFactor = 1.0;
    QStringList texts;
    QList<bool> inner;              // per text: it has a comma, colon or dash inside (the gaps there are scaled)
    QList<int> pauses;              // per text: the silence after it (ms)
    int ahead = 2;
    bool probe = false;
    bool nativeSpeed = false;       // Kokoro: the model's own speed input; Sonic then leaves the speed alone (the pitch still goes through it)
    // 0.100.0: Automatic with Qwen3-TTS: when its load is refused (the memory rule) or fails, Kokoro reads instead (an installed one)
    struct Fallback {
        ai::Model *model = nullptr;
        QString id;
        ai::ModelFiles files;
        ai::Voice voice;
        ai::SynthOptions options;
        bool nativeSpeed = false;   // the fallback is Kokoro
        QString device;
    } fallback;
    std::function<void(const QString &, const QString &)> switched;     // (model id, reason); called on the worker thread
    std::atomic_bool cancel{false};
    std::atomic<int> consumed{0};
    std::function<void(int, const QVector<float> &, int)> ready;     // called on the worker thread
    std::function<void(bool, const QString &, double)> done;

    void wake()
    {
        QMutexLocker g(&m_mutex);
        m_cond.wakeAll();
    }

protected:
    void run() override
    {
        modelmem::ModelMemory::lowerThreadPriority();
        QString err;
        const ai::ModelFiles cur = model->files();
        if (!model->isLoaded() || cur.model != files.model || cur.extra != files.extra) {
            if (!model->load(files, device, &err)) {
                if (!fallback.model || cancel.load()) {
                    done(false, err, 0);
                    return;
                }
                // Qwen3-TTS cannot be loaded (most often the memory rule says no): Kokoro takes over
                const QString first = err;
                const bool refused = model->lastLoadRefused();
                model = fallback.model;
                files = fallback.files;
                voice = fallback.voice;
                options = fallback.options;
                nativeSpeed = fallback.nativeSpeed;
                device = fallback.device;
                fallback.model = nullptr;
                if (!model->isLoaded() && !model->load(files, device, &err)) {
                    // both loads failed: the writer and a support log see both reasons
                    done(false, readaloud::tr("%1 Kokoro could not be loaded either: %2").arg(first, err), 0);
                    return;
                }
                if (switched)
                    switched(fallback.id, refused ? QStringLiteral("memory") : QStringLiteral("load"));
            }
        }
        if (cancel.load()) {
            done(true, QString(), 0);
            return;
        }
        if (const int ms = QB_TEST_ENV("QB_READ_ALOUD_START_MS").toInt())   // tests (STF4c): a moment between the look and the reading
            QThread::msleep(ms);
        int rate = model->sampleRate();
        double ratio = 0;
        for (int i = 0; i < int(texts.size()) && !cancel.load(); ++i) {
            {
                QMutexLocker g(&m_mutex);
                while (!cancel.load() && !probe && i >= consumed.load() + ahead)
                    m_cond.wait(&m_mutex, 100);
            }
            if (cancel.load())
                break;
            QVector<float> pcm;
            QElapsedTimer t;
            t.start();
            bool made = model->synthesize(texts[i], language, voice, nullptr, &cancel, &pcm, &err, options);
            if (!made && !cancel.load() && !model->isLoaded()) {
                // (STF4c) the registry's idle rule freed the model between two sentences: it is loaded again, once per sentence
                made = model->load(files, device, &err) && model->synthesize(texts[i], language, voice, nullptr, &cancel, &pcm, &err, options);
                rate = model->sampleRate();
            }
            if (!made) {
                if (cancel.load())
                    break;
                done(false, err, 0);
                return;
            }
            const double work = double(t.nsecsElapsed()) / 1e9;
            readaloud::audio::sanitize(pcm);   // a card that overflowed gives NaN: never into the analysis, Sonic or the sound output
            if (probe) {
                ratio = pcm.isEmpty() ? 0 : work / (double(pcm.size()) / double(rate));
                break;
            }
            // gaps inside the sentence, then speed and pitch, then the model's own silence at both ends cut down and the pause the
            // writer chose put after it (the sentence's pause is silence in real time: speed does not stretch it)
            if (i < inner.size() && inner[i] && !qFuzzyCompare(innerFactor, 1.0))
                pcm = readaloud::audio::scaleGaps(pcm, rate, innerFactor);
            const double sonicSpeed = nativeSpeed ? 1.0 : speed;
            if (!qFuzzyCompare(sonicSpeed, 1.0) || !qFuzzyCompare(pitch, 1.0)) {
                QVector<float> out;
                if (!ai::stretch(pcm, rate, sonicSpeed, pitch, &out, &err)) {
                    done(false, err, 0);
                    return;
                }
                pcm = out;
            }
            if (i < pauses.size()) {
                pcm = readaloud::audio::trimSilence(pcm, rate);
                pcm += readaloud::audio::silence(rate, pauses[i]);
            }
            ready(i, pcm, rate);
        }
        done(true, QString(), ratio);
    }

private:
    QMutex m_mutex;
    QWaitCondition m_cond;
};

Session &Session::shared()
{
    static Session *s = new Session(nullptr, QCoreApplication::instance());
    return *s;
}

Session::Session(modelmem::ModelMemory *memory, QObject *parent) : QObject(parent), m_memory(memory)
{
    if (!m_memory)
        m_memory = &modelmem::ModelMemory::instance();
    m_timer = new QTimer(this);
    m_timer->setInterval(40);
    connect(m_timer, &QTimer::timeout, this, &Session::poll);
}

Session::~Session()
{
    m_alive->store(false);
    stop();
    // a worker that still loads waits for the main thread: keep it going while we wait. 0.100.0: not without limit (an engine
    // that is inside a slow synthesis does not look at the cancel flag at once): after 3 s the worker is let go; it deletes
    // itself when it ends, and its callbacks do nothing any more (m_alive)
    for (QThread *t : findChildren<QThread *>()) {
        auto *w = static_cast<Worker *>(t);
        w->cancel = true;
        w->wake();
        QElapsedTimer waited;
        waited.start();
        while (!w->wait(10)) {
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            if (waited.elapsed() > 3000) {
                w->setParent(nullptr);
                connect(w, &QThread::finished, w, &QObject::deleteLater);
                break;
            }
        }
    }
}

void Session::setState(State s)
{
    if (s == m_state)
        return;
    m_state = s;
    emit stateChanged(s);
}

void Session::dropWorker()
{
    if (!m_worker)
        return;
    m_worker->cancel = true;
    m_worker->wake();
    connect(m_worker, &QThread::finished, m_worker, &QObject::deleteLater);
    m_worker = nullptr;
}

// a sentence is at most 280 characters; with respellings it may grow, but not past this (then it is split again)
static const int kMaxSpokenPiece = 600;

bool Session::start(const QString &text, int offset, const Settings &s, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (m_state != Idle || m_probe)
        return fail(tr("Read Aloud is busy."));
    ai::Engine &engine = ai::Engine::instance();
    QString why;
    if (!engine.ensureLoaded(&why))   // (STF4b: the window's Play has it loaded in a work thread first: this returns at once)
        return fail(why.isEmpty() ? tr("The AI engine is not installed.") : why);
    const QList<ai::Device> devices = engine.devicesKnown() ? engine.knownDevices() : engine.devices();
    const EngineChoice choice = chooseEngine(s, devices, true);
    const ai::CatalogModel *cm = choice.model;
    if (!cm)
        return fail(tr("No speech model is installed for this language."));
    const QString lang = effectiveLanguage(s);
    ai::Voice voice;
    if (!makeVoice(*cm, lang, s, &voice, &why))
        return fail(why);
    // Automatic with Qwen3-TTS and Kokoro installed too: Kokoro waits as the fallback of a refused load
    const ai::CatalogModel *fb = nullptr;
    ai::Voice fbVoice;
    if (s.engine == QLatin1String("auto") && !isKokoroModel(cm) && kokoroUsable(lang, s.voice, nullptr)) {
        fb = kokoroModelFor(lang, s.voice);
        if (fb && !makeVoice(*fb, lang, s, &fbVoice, nullptr))
            fb = nullptr;
    }
    // (audit KOKORO-6) Automatic chose Kokoro and Qwen3-TTS is installed and fits: it waits as the fallback of a failed Kokoro load
    if (!fb && s.engine == QLatin1String("auto") && isKokoroModel(cm)) {
        const ai::CatalogModel *q = ai::Catalog::builtIn().model(modelId());
        if (q && !isKokoroModel(q) && (q->languages.contains(lang) || q->languages.contains(QStringLiteral("*"))) && ai::isInstalled(*q) &&
            fitOf(*q, s.device, devices).fits && makeVoice(*q, lang, s, &fbVoice, nullptr))
            fb = q;
    }
    const QList<Span> spans = splitSentences(text);
    if (spans.isEmpty())
        return fail(tr("There is no text to read."));
    QString outWhy;
    Output *out = makeOutput(&outWhy);
    if (!out)
        return fail(outWhy);

    m_settings = s;
    m_settings.clamp();
    m_spans.clear();
    QStringList texts;
    QList<bool> inner;
    QList<int> pauses;
    const QList<PauseKind> kinds = pauseKinds(text, spans);
    m_spoken.clear();
    for (int i = 0; i < spans.size(); ++i) {
        const Span &sp = spans[i];
        m_spans.append({sp.start + offset, sp.length});
        const QString piece = text.mid(sp.start, sp.length);
        const int pause = pauseMs(kinds.value(i, PauseKind::None), m_settings);
        // the pronunciation list changes what the engine gets, never the places in the document
        const QString spoken = pronunciation::apply(piece, m_pronunciations);
        if (spoken.size() <= kMaxSpokenPiece) {
            inner << hasInnerPause(piece);
            pauses << pause;
            texts << spoken;
            continue;
        }
        // the respellings made the sentence far longer than a sentence is allowed to be: it is split again (audit READALOUD-8);
        // every piece belongs to the same place of the document, and the pause follows the last one
        QList<Span> parts = splitSentences(spoken);
        if (parts.isEmpty())
            parts.append({0, int(spoken.size())});
        for (int k = 0; k < parts.size(); ++k) {
            if (k > 0)
                m_spans.append({sp.start + offset, sp.length});
            const QString sub = spoken.mid(parts[k].start, parts[k].length);
            inner << hasInnerPause(sub);
            pauses << (k == parts.size() - 1 ? pause : 0);
            texts << sub;
        }
    }
    m_spoken = texts;
    m_waiting = false;
    m_offset = offset;
    m_out = out;
    m_rate = 0;
    m_endMs.clear();
    m_pending.clear();
    m_written = 0;
    m_playing = -1;
    m_generated = 0;
    m_maxAhead = 0;
    m_workerDone = false;
    m_started = false;
    m_look = lookAheadFor(measuredSpeed(cm->id, s.device));
    m_usedModel = cm->id;
    m_engineReason = choice.reason;

    auto *w = new Worker;
    w->setParent(this);
    w->model = modelFor(cm->id, m_memory, true);
    w->files = ai::modelFiles(*cm);
    w->device = isKokoroModel(cm) ? QStringLiteral("cpu") : s.device;
    w->language = lang;
    w->voice = voice;
    w->speed = m_settings.speedValue();
    w->pitch = m_settings.pitch;
    w->nativeSpeed = isKokoroModel(cm);
    if (w->nativeSpeed) {
        w->options.speed = w->speed;   // Kokoro: its own speed input; no temperature (it does not sample), no seed (it is deterministic)
    } else {
        w->options.temperature = m_settings.temperature;
        w->options.seed = m_settings.seed;
    }
    if (fb) {
        w->fallback.model = modelFor(fb->id, m_memory, true);
        w->fallback.id = fb->id;
        w->fallback.files = ai::modelFiles(*fb);
        w->fallback.voice = fbVoice;
        w->fallback.nativeSpeed = isKokoroModel(fb);
        w->fallback.device = isKokoroModel(fb) ? QStringLiteral("cpu") : s.device;
        if (w->fallback.nativeSpeed) {
            w->fallback.options.speed = w->speed;
        } else {
            w->fallback.options.temperature = m_settings.temperature;
            w->fallback.options.seed = m_settings.seed;
        }
    }
    w->innerFactor = m_settings.innerPauseFactor;
    w->texts = texts;
    w->inner = inner;
    w->pauses = pauses;
    w->ahead = m_look.ahead;
    m_worker = w;
    QPointer<Worker> guard(w);
    const auto alive = m_alive;
    w->ready = [this, guard, alive](int i, const QVector<float> &pcm, int rate) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, i, pcm, rate] {
            if (guard && guard == m_worker)
                onReady(i, pcm, rate);
        }, Qt::QueuedConnection);
    };
    w->done = [this, guard, alive](bool ok, const QString &err, double) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, ok, err] {
            if (guard && guard == m_worker)
                onWorkerDone(ok, err);
        }, Qt::QueuedConnection);
    };
    w->switched = [this, guard, alive](const QString &id, const QString &reason) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, id, reason] {
            if (guard && guard == m_worker) {
                m_usedModel = id;
                m_engineReason = reason;
                emit engineChanged(id, reason);
            }
        }, Qt::QueuedConnection);
    };
    setState(Loading);
    m_timer->start();
    w->start();
    return true;
}

void Session::onReady(int index, const QVector<float> &pcm, int rate)
{
    if (!m_out || m_state == Idle)
        return;
    ++m_generated;
    m_maxAhead = qMax(m_maxAhead, index - (m_worker ? m_worker->consumed.load() : 0) + 1);
    if (m_rate == 0) {
        m_rate = rate;
        QString err;
        if (!m_out->open(rate, &err)) {
            const QString msg = err;
            stop();
            emit failed(msg);
            return;
        }
    }
    Ready r;
    r.index = index;
    r.pcm = pcm;
    m_pending.append(r);
    flushPending();
}

void Session::flushPending()
{
    const int total = int(m_spans.size());
    const bool ready = int(m_pending.size()) + m_written >= qMin(m_look.prebuffer, total) || m_workerDone;
    if (!m_started && !ready)
        return;
    while (!m_pending.isEmpty()) {
        const Ready r = m_pending.takeFirst();
        m_out->write(r.pcm.constData(), r.pcm.size());
        const qint64 prev = m_endMs.isEmpty() ? 0 : m_endMs.last();
        m_endMs.append(prev + qint64(std::llround(1000.0 * double(r.pcm.size()) / double(m_rate))));
        ++m_written;
    }
    if (!m_started) {
        m_started = true;
        if (m_state == Loading)
            setState(Playing);
        poll();
    }
}

void Session::setWaiting(bool on)
{
    if (on == m_waiting)
        return;
    m_waiting = on;
    emit waiting(on);
}

void Session::onWorkerDone(bool ok, const QString &error)
{
    m_workerDone = true;
    if (!ok) {
        stop();
        emit failed(error);
        return;
    }
    flushPending();
    if (m_written == 0 && m_pending.isEmpty() && m_state != Idle)
        endReading(true);
}

void Session::poll()
{
    if (!m_out || m_state == Idle)
        return;
    if (m_state != Playing && m_state != Paused)
        return;
    const qint64 p = m_out->playedMs();
    int k = -1;
    for (int i = 0; i < int(m_endMs.size()); ++i)
        if (p + 30 < m_endMs[i]) {   // (a few ms of rounding between the output's clock and the lengths)
            k = i;
            break;
        }
    const bool underrun = k < 0;
    if (k < 0) {
        if (m_workerDone && m_written >= int(m_spans.size())) {
            endReading(true);
            return;
        }
        k = m_playing < 0 ? 0 : m_playing;   // waiting for the next sentence: the last one stays marked
        if (m_endMs.isEmpty())
            return;
        setWaiting(m_state == Playing && !m_workerDone);
    } else {
        setWaiting(false);
    }
    // the worker may make sentences up to `ahead` past the one that plays (all written sentences are played: the next one)
    if (m_worker) {
        const int consumed = underrun ? int(m_endMs.size()) : k;
        if (m_worker->consumed.load() != consumed) {
            m_worker->consumed = consumed;
            m_worker->wake();
        }
    }
    if (k != m_playing) {
        m_playing = k;
        emit sentence(m_spans[k].start, m_spans[k].length);
    }
}

void Session::pause()
{
    if (m_state != Playing || !m_out)
        return;
    m_out->pause();
    setState(Paused);
}

void Session::resume()
{
    if (m_state != Paused || !m_out)
        return;
    m_out->resume();
    setState(Playing);
}

void Session::endReading(bool completed)
{
    setWaiting(false);
    m_timer->stop();
    dropWorker();
    if (m_out) {
        m_out->stop();
        delete m_out;
        m_out = nullptr;
    }
    m_pending.clear();
    const bool was = m_state != Idle;
    setState(Idle);
    emit sentence(-1, 0);
    if (was)
        emit finished(completed);
}

void Session::stop()
{
    if (m_state == Idle && !m_out && !m_worker)
        return;
    endReading(false);
}

bool Session::measureSpeed(const Settings &s, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (m_state != Idle || m_probe)
        return fail(tr("Read Aloud is busy."));
    ai::Engine &engine = ai::Engine::instance();
    QString why;
    if (!engine.ensureLoaded(&why))
        return fail(why.isEmpty() ? tr("The AI engine is not installed.") : why);
    const ai::CatalogModel *cm = speedTestModel(s);   // (Qwen3-TTS even when Automatic would use Kokoro: see speedTestModel)
    if (!cm)
        return fail(tr("No speech model is installed for this language."));
    const QString lang = effectiveLanguage(s);
    ai::Voice voice;
    if (!makeVoice(*cm, lang, s, &voice, &why))
        return fail(why);
    auto *w = new Worker;
    w->setParent(this);
    w->probe = true;
    w->model = modelFor(cm->id, m_memory, true);
    w->files = ai::modelFiles(*cm);
    w->device = isKokoroModel(cm) ? QStringLiteral("cpu") : s.device;
    w->language = lang;
    w->voice = voice;
    if (!isKokoroModel(cm)) {
        w->options.temperature = s.temperature;
        w->options.seed = s.seed;
    }
    w->texts = {testSentence(lang)};
    m_probe = w;
    const QString id = cm->id, device = isKokoroModel(cm) ? QStringLiteral("cpu") : s.device;
    QPointer<Worker> guard(w);
    w->ready = [](int, const QVector<float> &, int) {};
    const auto alive = m_alive;
    w->done = [this, guard, id, device, alive](bool ok, const QString &err, double ratio) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, id, device, ok, err, ratio] {
            if (!guard)
                return;
            m_probe = nullptr;
            connect(guard.data(), &QThread::finished, guard.data(), &QObject::deleteLater);
            if (ok && ratio > 0)
                rememberSpeed(id, device, ratio);
            emit speedMeasured(id, ok ? ratio : 0.0, ok ? QString() : err);
        }, Qt::QueuedConnection);
    };
    w->start();
    return true;
}

} // namespace readaloud
} // namespace qb
