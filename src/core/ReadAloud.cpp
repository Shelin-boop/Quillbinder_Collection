#include "core/ReadAloud.h"
#include "core/PathSafety.h"
#include "core/Power.h"

#include "core/ReadAloudPresets.h"

#include "core/VoiceEngine.h"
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
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <QWaitCondition>
#include <cmath>
#include <cstring>

namespace qb {
namespace readaloud {

static QString tr(const char *text)
{
    return QCoreApplication::translate("qb::readaloud", text);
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

QStringList engineIds()
{
    return {QStringLiteral("auto"), QStringLiteral("qwen"), QStringLiteral("pocket"), QStringLiteral("phonon")};
}
QString engineLabel(const QString &id)
{
    if (id == QLatin1String("qwen")) return tr("Qwen3-TTS");
    if (id == QLatin1String("pocket")) return tr("Pocket TTS");
    if (id == QLatin1String("phonon")) return tr("Phonon");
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
    volume = qBound(0, volume, 200);
    if (!engineIds().contains(engine))
        engine = QStringLiteral("auto");
}

// What a setting of an older version may name that is gone now: the Pocket TTS of 0.99.0 (in another form), Qwen3-TTS 1.7B in 4 bits and
// Kokoro (0.100.0). The settings switch to Automatic's model (an empty name).
bool isRetiredModel(const QString &id)
{
    return id.startsWith(QLatin1String("pocket-tts-")) || id == QLatin1String("qwen3-tts-1.7b-q4") || id.startsWith(QLatin1String("kokoro-"));
}

static void migrateSettings(QSettings &q)
{
    // q is inside the group "readaloud"
    const QString m = q.value(QStringLiteral("model")).toString();
    const ai::Catalog &cat = ai::Catalog::builtIn();
    if (!m.isEmpty() && !cat.model(m))   // (a model of an older version)
        q.setValue(QStringLiteral("model"), QString());
    q.remove(QStringLiteral("rtf"));   // (the speeds an older version measured: see measuredSpeed)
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
    s.volume = q.value(QStringLiteral("volume"), q.value(QStringLiteral("volumePercent"), s.volume)).toInt();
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
    // 0.114.0: Read Aloud starts with the program's language (effectiveLanguage()). Whoever has read before in the language of the
    // computer's number format, without choosing one, keeps that language: an update must not change the voice. Looked at once.
    if (!programLanguage().isEmpty() && !q.contains(QStringLiteral("firstLanguage"))) {
        q.setValue(QStringLiteral("firstLanguage"), programLanguage());
        const QString old = QLocale().name().left(2);
        if (s.language.isEmpty() && old != programLanguage() && languageHasModel(old) && languageCanRead(old)) {
            s.language = old;
            q.setValue(QStringLiteral("language"), old);
        }
        if (hadPreset && s.language.isEmpty())   // (the same voice in the language it starts with now)
            s.presetId = presets::counterpart(s.presetId, effectiveLanguage(s));
    }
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
    q.setValue(QStringLiteral("volume"), volume);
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
    return false;
}
void Config::forceAndroid(int on) { androidForce = on; }

Config::Config() { m_s = Settings::load(); }
Config &Config::instance()
{
    static Config c;
    return c;
}
bool Settings::readsLike(const Settings &o) const
{
    return language == o.language && model == o.model && device == o.device && voice == o.voice && style == o.style && speed == o.speed
           && emotion == o.emotion && expression == o.expression && qFuzzyCompare(1.0 + temperature, 1.0 + o.temperature) && seed == o.seed
           && qFuzzyCompare(pitch, o.pitch) && sentencePauseMs == o.sentencePauseMs && paragraphPauseMs == o.paragraphPauseMs
           && qFuzzyCompare(innerPauseFactor, o.innerPauseFactor) && qFuzzyCompare(1.0 + speedRate, 1.0 + o.speedRate)
           && presetId == o.presetId && engine == o.engine;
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
    // 0.108.0 (the user, 2026-12-17): English and German only
    static const QStringList spoken = {QStringLiteral("en"), QStringLiteral("de")};
    return spoken.contains(code);
}

QString effectiveLanguage(const Settings &s)
{
    // (0.108.0: a language of an earlier version that is not English or German counts as not chosen)
    if (!s.language.isEmpty() && languageHasModel(s.language))
        return s.language;
    const QString own = programLanguage().isEmpty() ? QLocale().name().left(2) : programLanguage();
    return languageHasModel(own) && languageHasVoice(own) ? own : QStringLiteral("en");
}

static QString &programLanguageCode()
{
    static QString c;
    return c;
}
void setProgramLanguage(const QString &code) { programLanguageCode() = code; }
QString programLanguage() { return programLanguageCode(); }

static bool isQwen(const ai::CatalogModel *m);

bool languageCanRead(const QString &code, const ai::Catalog &catalog)
{
    for (const ai::CatalogModel *m : modelsFor(code, catalog))
        if (ai::isInstalled(*m) && (!isQwen(m) || voicePackInstalled(code) || stylePackInstalled(code)))
            return true;
    return false;
}

bool languageHasVoice(const QString &code, const ai::Catalog &catalog)
{
    if (!languageHasModel(code))
        return false;
    if (languageHasSmallVoice(code, catalog))
        return true;
    const ai::CatalogModel *pack = voicePackModel(code, catalog);
    const ai::CatalogModel *styles = stylePackModel(code, catalog);
    for (const ai::CatalogModel *m : modelsFor(code, catalog))
        if (isQwen(m) && ((pack && pack->published()) || (styles && styles->published()) || voicePackInstalled(code) || stylePackInstalled(code)))
            return true;
    return false;
}

// THE ONE TABLE of the models, best sounding first (the first that is installed and that this computer runs in real time reads). An
// entry is an id or the beginning of ids.
static const char *const kModelOrder[] = {"qwen3-tts-1.7b-q8", "qwen3-tts-0.6b-q8", "pocket-", "phonon-"};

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

// a speech model's engine as the setting `engine` names it
static QString engineOf(const ai::CatalogModel &m)
{
    return m.engine == QLatin1String("pocket-tts") ? QStringLiteral("pocket") : m.engine == QLatin1String("phonon") ? QStringLiteral("phonon") : QStringLiteral("qwen");
}

bool modelUsable(QString *why, const ai::Catalog &catalog)
{
    auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    const Settings &s = Config::instance().get();
    // a model counts when its files are there and checked, and for a small voice its engine package too (any language)
    bool any = false, small = false;
    QString smallWhy;
    for (const ai::CatalogModel &m : catalog.models) {
        if (!m.is(QStringLiteral("tts")) || !ai::isInstalled(m) || ai::modelFile(m, QStringLiteral("model")).isEmpty())
            continue;
        const QString engine = engineOf(m);
        if (s.engine != QLatin1String("auto") && s.engine != engine)
            continue;
        if (isSmallVoice(&m)) {
            small = true;
            if (!ai::voiceEngineUsable(&smallWhy))
                continue;
        }
        any = true;
        break;
    }
    if (!catalog.model(modelId()))
        return no(tr("The speech model is not part of this version."));
    if (!ai::Engine::instance().isInstalled())
        return no(tr("The AI engine is not installed."));
    if (!any)
        return no(small ? smallWhy : tr("The speech model is not installed."));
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
            // 0.103.0 (item 215): only where the writer wants it now: on another device it is loaded anew
            if (choice == QLatin1String("cpu") ? lm.where != QLatin1String("ram")
                                               : choice.startsWith(QLatin1String("gpu:")) && lm.where != ai::pickDevice(devices, choice, f.need).where())
                break;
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
    return QStringLiteral("readaloud/measured/") + id + QLatin1Char('/') + d;
}
double measuredSpeed(const QString &modelId, const QString &deviceChoice)
{
    return QSettings().value(speedKey(modelId, deviceChoice), 0.0).toDouble();
}
QString measuredOn(const QString &modelId, const QString &deviceChoice)
{
    return QSettings().value(speedKey(modelId, deviceChoice) + QStringLiteral("-on")).toString();
}
void rememberSpeed(const QString &modelId, const QString &deviceChoice, double ratio, const QString &ranOn)
{
    QSettings().setValue(speedKey(modelId, deviceChoice), ratio);
    QSettings().setValue(speedKey(modelId, deviceChoice) + QStringLiteral("-on"), ranOn);
    QSettings().remove(speedKey(modelId, deviceChoice) + QStringLiteral("-doubt"));
}

// ---- 0.114.0: the speed of a reading

void ReadingSpeed::add(double workSeconds, double audioSeconds)
{
    if (!(workSeconds > 0) || !(audioSeconds > 0))
        return;
    if (m_all.size() >= kMost)
        m_all.removeFirst();
    m_all.append({workSeconds, audioSeconds});
}

double ReadingSpeed::audioSeconds() const
{
    double sum = 0;
    for (const One &o : m_all)
        sum += o.audio;
    return sum;
}

double ReadingSpeed::ratio() const
{
    QList<One> l = m_all;
    std::sort(l.begin(), l.end(), [](const One &a, const One &b) { return a.work * b.audio < b.work * a.audio; });
    const double half = audioSeconds() / 2;
    double sum = 0;
    for (const One &o : std::as_const(l)) {
        sum += o.audio;
        if (sum >= half)
            return o.work / o.audio;
    }
    return 0;
}

bool learnSpeed(const QString &modelId, const QString &deviceChoice, const ReadingSpeed &heard, double before, bool atEnd, const QString &ranOn)
{
    const double r = heard.ratio();
    if (r <= 0)
        return false;
    const double known = measuredSpeed(modelId, deviceChoice);
    auto keep = [&] {
        if (known > 0 && std::fabs(known - r) < 0.03 * known)
            return false;   // (nothing new: nothing is written)
        rememberSpeed(modelId, deviceChoice, r, ranOn);
        return true;
    };
    if (before <= 0) {
        if (!atEnd && known > 0)
            return false;   // (this reading gave the first figure already; its end brings it up to date)
        return r <= 1.0 || heard.enough() ? keep() : false;
    }
    if (!atEnd || heard.sentences() < 3)
        return false;
    const QString doubt = speedKey(modelId, deviceChoice) + QStringLiteral("-doubt");
    if (before <= 1.0 && r > 1.0) {
        if (!heard.enough() || r <= 1.1)
            return false;
        if (QSettings().value(doubt).toBool())
            return keep();
        QSettings().setValue(doubt, true);
        return false;
    }
    if (before > 1.0 && r <= 1.0)
        return heard.enough() && r <= 0.9 ? keep() : false;
    if (before <= 1.0 && heard.enough() && QSettings().contains(doubt))
        QSettings().remove(doubt);
    return keep();
}

// ---- the small voices (0.102.0, item 199)

double speechSeconds(const QVector<float> &pcm, int rate, double gainDb)
{
    if (rate <= 0)
        return 0;
    const int frame = qMax(1, rate / 100);
    const double threshold = 0.01 / std::pow(10.0, gainDb / 20.0); // (-40 dBFS as the piece will be played)
    int loud = 0;
    for (qint64 start = 0; start + frame <= pcm.size(); start += frame) {
        double sum = 0;
        for (qint64 i = start; i < start + frame; ++i)
            sum += double(pcm[i]) * pcm[i];
        if (std::sqrt(sum / frame) > threshold)
            ++loud;
    }
    return loud * double(frame) / rate;
}

double leastSpeech(const QString &text)
{
    const int words = int(text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size());
    return qMax(0.1, 0.05 * words);
}

bool synthesizeSentence(ai::Model &model, const QString &text, const QString &language, const ai::Voice &voice, const std::atomic_bool *cancel,
                        QVector<float> *pcm, QString *error, ai::SynthOptions options, bool retry, int *takes)
{
    const double least = leastSpeech(text);
    QVector<float> best;
    double bestSpeech = -1;
    int made = 0;
    // takes 1 to 3: the voice as it is, each with another fixed seed. Take 4, for a voice that speaks after a reference clip with its
    // text (Qwen3-TTS): the clip without its text, that is the voice's sound alone, with the first seed (rc8: Qwen3-TTS 1.7B gave
    // nothing at all for "Yes." after some clips, with every seed, and reads it this way)
    const ai::SynthOptions first = options;
    ai::Voice bare = voice;
    bare.clipText.clear();
    const int clipTakes = retry ? 3 : 1, all = clipTakes + (retry && !voice.clipText.isEmpty() ? 1 : 0);
    for (int take = 0; take < all; ++take) {
        if (take > 0) {
            if (cancel && cancel->load())
                break;
            if (options.seed >= 0)
                options.seed += 7919 * take; // (another fixed seed: the same reading every time still reads the same)
            if (take == clipTakes)
                options = first;
        }
        QVector<float> one;
        if (!model.synthesize(text, language, take < clipTakes ? voice : bare, nullptr, cancel, &one, error, options)) {
            if (take == 0)
                return false; // (a failure is told as before; a later take that fails keeps the first one)
            break;
        }
        ++made;
        const double speech = speechSeconds(one, model.sampleRate(), voice.gainDb);
        if (speech > bestSpeech) {
            bestSpeech = speech;
            best = std::move(one);
        }
        if (bestSpeech >= least)
            break;
    }
    if (takes)
        *takes = made;
    *pcm = std::move(best);
    return true;
}

bool isSmallVoice(const ai::CatalogModel *m)
{
    return m && (m->engine == QLatin1String("pocket-tts") || m->engine == QLatin1String("phonon"));
}

const ai::CatalogModel *smallVoiceFor(const QString &engine, const QString &language, const ai::Catalog &catalog)
{
    for (const ai::CatalogModel &m : catalog.models)
        if (isSmallVoice(&m) && engineOf(m) == engine && m.languages.contains(language))
            return &m;
    return nullptr;
}

QString smallVoiceName(const ai::CatalogModel &m, const QString &voiceId)
{
    return m.voices.value(int(voiceIds().indexOf(voiceId)));
}

QString packVoiceName(const ai::CatalogModel *pack, const QString &voiceId)
{
    const QString name = pack ? pack->voices.value(int(voiceIds().indexOf(voiceId))) : QString();
    return name.isEmpty() ? voiceId : name;
}

double voiceGain(const ai::CatalogModel *entry, const QString &voiceId)
{
    return entry ? entry->gains.value(int(voiceIds().indexOf(voiceId)), 0.0) : 0.0;
}

double qwenVoiceGain(const ai::CatalogModel &m, const QString &language, const QString &voiceId, bool styleClip, const ai::Catalog &catalog)
{
    const QString own = language + QLatin1Char('-') + voiceId;
    if (m.voiceGains.contains(own))
        return m.voiceGains.value(own);
    return voiceGain(styleClip ? stylePackModel(language, catalog) : voicePackModel(language, catalog), voiceId);
}

bool languageHasSmallVoice(const QString &language, const ai::Catalog &catalog)
{
    for (const ai::CatalogModel &m : catalog.models)
        if (isSmallVoice(&m) && m.languages.contains(language))
            return true;
    return false;
}

bool smallVoiceUsable(const ai::CatalogModel *m, QString *why)
{
    auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    if (!m)
        return no(tr("There is no small voice for this language."));
    if (!ai::isInstalled(*m))
        return no(tr("The small voice is not installed."));
    if (!ai::Engine::instance().isInstalled())
        return no(tr("The AI engine is not installed."));
    QString e;
    if (!ai::voiceEngineUsable(&e))
        return no(e);
    if (why)
        why->clear();
    return true;
}

const ai::CatalogModel *usableSmallVoice(const QString &language, const ai::Catalog &catalog)
{
    for (const char *engine : {"pocket", "phonon"}) {
        const ai::CatalogModel *m = smallVoiceFor(QLatin1String(engine), language, catalog);
        if (m && smallVoiceUsable(m))
            return m;
    }
    return nullptr;
}

QString speedDeviceOf(const ai::CatalogModel *m, const QString &device) { return isSmallVoice(m) ? QStringLiteral("cpu") : device; }

Controls controlsFor(bool small)
{
    Controls c;
    if (small)
        c.style = c.emotionExpression = false;
    c.voices = voiceIds();
    return c;
}

EngineChoice chooseEngine(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled, const ai::Catalog &catalog)
{
    EngineChoice r;
    const QString lang = effectiveLanguage(s);
    // "can read": for a reading, installed (a small voice: with its engine); for the page, in the catalog
    auto usable = [&](const ai::CatalogModel *m) {
        return m && (!onlyInstalled || (isSmallVoice(m) ? smallVoiceUsable(m) : ai::isInstalled(*m)));
    };
    auto speaks = [&](const ai::CatalogModel *m) { return m && (m->languages.contains(lang) || m->languages.contains(QStringLiteral("*"))); };
    auto give = [&](const ai::CatalogModel *m, const QString &reason, const QString &text) {
        r.model = m;
        r.small = isSmallVoice(m);
        r.reason = reason;
        r.text = text;
        return r;
    };
    auto label = [](const ai::CatalogModel *m) { return engineLabel(engineOf(*m)); };
    // 0.104.0 (item 233): the energy-saving mode: the small voice (Pocket TTS, else Phonon) whatever the setting, when one can read
    if (power::savingActive()) {
        for (const ai::CatalogModel *m : modelsFor(lang, catalog))
            if (isSmallVoice(m) && usable(m))
                return give(m, QStringLiteral("saving"), tr("%1 reads because the energy-saving mode is on.").arg(label(m)));
    }
    // a model named in the settings (the size of Qwen3-TTS that the writer chose, the checks)
    if (!s.model.isEmpty()) {
        const ai::CatalogModel *m = catalog.model(s.model);
        if (speaks(m) && usable(m))
            return give(m, QStringLiteral("setting"), tr("%1 reads because you chose it.").arg(label(m)));
    }
    // the models of the language that can read, biggest first
    QList<const ai::CatalogModel *> all, qwen, small;
    for (const ai::CatalogModel *m : modelsFor(lang, catalog)) {
        if (!usable(m))
            continue;
        all << m;
        (isSmallVoice(m) ? small : qwen) << m;
    }
    auto fits = [&](const ai::CatalogModel *m) { return fitOf(*m, s.device, devices); };
    if (s.engine != QLatin1String("auto")) {
        // (one that a graphics card holds before a bigger one that would read on the processor)
        const ai::CatalogModel *first = nullptr, *fitting = nullptr, *onCard = nullptr;
        for (const ai::CatalogModel *m : all) {
            if (engineOf(*m) != s.engine)
                continue;
            if (!first)
                first = m;
            const Fit f = fits(m);
            if (!fitting && f.fits)
                fitting = m;
            if (!onCard && f.fits && f.where != QLatin1String("ram"))
                onCard = m;
        }
        // (audit READALOUD-6: an installed model whose memory is not free right now is still chosen; the load rule says why it cannot
        // load, and then a small voice takes over when it is installed)
        const ai::CatalogModel *m = onCard ? onCard : fitting ? fitting : first;
        return m ? give(m, QStringLiteral("setting"), tr("%1 reads because you chose it.").arg(label(m))) : give(nullptr, QStringLiteral("none"), QString());
    }
    if (all.isEmpty())
        return give(nullptr, QStringLiteral("none"), QString());
    auto slow = [&](const ai::CatalogModel *m) { return measuredSpeed(m->id, speedDeviceOf(m, s.device)) > 1.0; };
    // Automatic. 1: the biggest Qwen3-TTS that a graphics card holds (or that is known to be fast enough here) and that is not slower
    // than real time
    bool noCard = false, tooSlow = false;
    for (const ai::CatalogModel *m : std::as_const(qwen)) {
        const Fit f = fits(m);
        const double speed = measuredSpeed(m->id, s.device);
        if (speed > 1.0)
            tooSlow = true;
        else if (!f.fits || (f.where == QLatin1String("ram") && speed <= 0))
            noCard = true;
        else
            return give(m, QStringLiteral("default"), tr("%1 reads.").arg(label(m)));
    }
    // 2: a small voice on the processor: Pocket TTS, or Phonon where that is slower than real time
    for (const ai::CatalogModel *m : std::as_const(small)) {
        if (slow(m) && m != small.last())
            continue;
        if (tooSlow)
            return give(m, QStringLiteral("slow"), tr("%1 reads because Qwen3-TTS is slower than real time on this computer.").arg(label(m)));
        if (noCard)
            return give(m, QStringLiteral("memory"), tr("%1 reads: Qwen3-TTS needs a graphics card with enough free memory.").arg(label(m)));
        return give(m, QStringLiteral("default"), tr("%1 reads.").arg(label(m)));
    }
    // 3: only Qwen3-TTS is there: one that fits and is not slow, then the smallest that fits (it is the fastest), then the smallest
    for (const ai::CatalogModel *m : std::as_const(qwen))
        if (fits(m).fits && measuredSpeed(m->id, s.device) > 0 && !slow(m))
            return give(m, QStringLiteral("default"), tr("%1 reads.").arg(label(m)));
    for (auto it = qwen.crbegin(); it != qwen.crend(); ++it)
        if (fits(*it).fits)
            return give(*it, QStringLiteral("default"), tr("%1 reads.").arg(label(*it)));
    return give(qwen.last(), QStringLiteral("default"), tr("%1 reads.").arg(label(qwen.last())));
}

const ai::CatalogModel *speedTestModel(const Settings &s, const ai::Catalog &catalog)
{
    ai::Engine &e = ai::Engine::instance();
    return chooseEngine(s, e.devicesKnown() ? e.knownDevices() : e.devices(), true, catalog).model;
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

const ai::CatalogModel *readingModel(const Settings &s, const QList<ai::Device> &devices, const ai::Catalog &catalog)
{
    const ai::CatalogModel *m = resolveModel(s, devices, true, catalog);
    return m ? m : resolveModel(s, devices, false, catalog);
}

// ============================================================================================ models that are gone

QList<RemovedFile> removedModelFiles()
{
    QList<RemovedFile> out;
    const QString root = ai::modelsRoot();
    const QFileInfoList dirs = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &d : dirs) {
        if (!isRetiredModel(d.fileName()) || ai::Catalog::builtIn().model(d.fileName()) || pathsafety::isLink(d))
            continue;
        // (Windows 0.106.0, item 319) only files that really lie in the folder: none through a link (a junction) inside it
        const QString base = QFileInfo(d.absoluteFilePath()).canonicalFilePath() + QLatin1Char('/');
        QDirIterator it(d.absoluteFilePath(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (pathsafety::isLink(it.fileInfo()) || !it.fileInfo().canonicalFilePath().startsWith(base))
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
    qb::pathsafety::removeTree(tmp);
    if (!QDir().mkpath(tmp))
        return fail(tr("%1 could not be made.").arg(QDir::toNativeSeparators(tmp)));
    for (const QString &n : names) {
        QString why;
        if (!zip.extractFile(n, tmp + QLatin1Char('/') + n, &why)) {
            qb::pathsafety::removeTree(tmp);
            return fail(why.isEmpty() ? tr("%1 could not be written.").arg(n) : why);
        }
    }
    qb::pathsafety::removeTree(target);
    if (!QDir().rename(tmp, target)) {
        qb::pathsafety::removeTree(tmp);
        return fail(tr("%1 could not be written.").arg(QDir::toNativeSeparators(target)));
    }
    return true;
}

bool installStylePack(const QString &zipFile, const QString &language, QString *error)
{
    if (!plainLanguage(language) || !languageHasModel(language)) { // (0.108.0: English and German only)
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
    if (!plainLanguage(language) || !languageHasModel(language)) // (0.108.0: English and German only)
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
    qb::pathsafety::removeTree(tmp);
    if (!QDir().mkpath(tmp))
        return fail(tr("%1 could not be made.").arg(QDir::toNativeSeparators(tmp)));
    for (const QString &n : names) {
        QString why;
        if (!zip.extractFile(n, tmp + QLatin1Char('/') + n, &why)) {
            qb::pathsafety::removeTree(tmp);
            return fail(why.isEmpty() ? tr("%1 could not be written.").arg(n) : why);
        }
    }
    qb::pathsafety::removeTree(target);
    if (!QDir().rename(tmp, target)) {
        qb::pathsafety::removeTree(tmp);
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
    // the other languages' folders too: an installation from before 0.108.0 may still hold them
    for (const QString &l : QStringList{QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"),
                                        QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("ru")})
    {
        if (QFileInfo::exists(voicesDir(l))) {
            qb::pathsafety::removeTree(voicesDir(l));
            any = true;
        }
        if (QFileInfo::exists(stylesDir(l))) {
            qb::pathsafety::removeTree(stylesDir(l));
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
    Q_UNUSED(styleId)
    // (0.103.0: the catalog says which clip of a pack is the voice; a pack without that clip: the one that has the voice's own name)
    QString names[2] = {packVoiceName(stylePackModel(language), voiceId), voiceId};
    QString inPack[2] = {packVoiceName(voicePackModel(language), voiceId), voiceId};
    for (int i = 0; i < 2; ++i) {
        const QString own = styleClipFile(language, names[i], point);
        if (!own.isEmpty())
            return own;
        // until the style pack is installed: the voice pack's clip of the built-in style that is this point (0.99.0's clips)
        for (const QString &id : styleIds())
            if (stylePoint(id) == point) {
                const QString f = qwenClipFile(language, inPack[i], id);
                if (QFileInfo::exists(f))
                    return f;
            }
    }
    return QString();
}

Availability voiceAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, const QString &)
{
    Availability a;
    if (isSmallVoice(m)) {
        if (smallVoiceName(*m, voiceId).isEmpty()) {
            a.ok = false;
            a.reason = tr("This model has no voice of this kind.");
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
    if (isSmallVoice(&m)) {
        out->preset = smallVoiceName(m, voiceId);   // no reference clips: the style, emotion and expression do not apply
        out->gainDb = voiceGain(&m, voiceId);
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
        out->gainDb = qwenVoiceGain(m, language, voiceId, file.startsWith(stylesDir(language) + QLatin1Char('/')));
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
        {QStringLiteral("de"), QStringLiteral("Der schnelle braune Fuchs springt über den faulen Hund.")}};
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
    // 0.100.0: Automatic with Qwen3-TTS: when its load is refused (the memory rule) or fails, a small voice reads instead (an installed
    // one), and the other way round
    struct Fallback {
        ai::Model *model = nullptr;
        QString id;
        ai::ModelFiles files;
        ai::Voice voice;
        QString device;
    } fallback;
    std::function<void(const QString &, const QString &)> switched;     // (model id, reason); called on the worker thread
    std::atomic_bool cancel{false};
    std::atomic<int> consumed{0};
    std::function<void(int, const QVector<float> &, int)> ready;     // called on the worker thread
    std::function<void(bool, const QString &, double)> done;
    std::function<void()> loaded;                                    // the model is there (called on the worker thread)
    std::function<void(double, double)> measured;                    // 0.114.0: a reading's sentence: its work and its sound in seconds
    QString modelId;
    // 0.103.0 (item 207): set when run() ends; `before` are the workers that were told to stop: this one begins after them
    std::shared_ptr<std::atomic_bool> ended = std::make_shared<std::atomic_bool>(false);
    QList<Busy> before;
    int busyMs = Session::kBusyMs;
    QString ranOn;                  // the device's name, for the speed test

    void wake()
    {
        QMutexLocker g(&m_mutex);
        m_cond.wakeAll();
    }

protected:
    void run() override
    {
        modelmem::ModelMemory::lowerThreadPriority();
        read();
        ended->store(true);
    }

    // Waits until the workers that were told to stop are out of the engine; false when one that uses this worker's model never is
    // (a graphics card's driver that hangs, for example): nothing can be done with that model then, but the others still read.
    bool othersEnded()
    {
        QElapsedTimer t;
        t.start();
        for (const Busy &b : std::as_const(before))
            while (!b.ended->load()) {
                if (cancel.load())
                    return true;
                if (t.elapsed() > (b.probe ? 4 : 1) * qint64(busyMs)) {
                    if (b.modelId == modelId)
                        return false;
                    break;
                }
                QThread::msleep(10);
            }
        return true;
    }

    void read()
    {
        QString err;
        if (!othersEnded()) {
            done(false, readaloud::tr("The voice model is still busy with an earlier text. Choose another voice model, or start Quillbinder again."), 0);
            return;
        }
        if (cancel.load()) {
            done(true, QString(), 0);
            return;
        }
        // (a model that is loaded already, for this device, is loaded at once)
        if (!model->load(files, device, &err)) {
            if (!fallback.model || cancel.load()) {
                done(false, err, 0);
                return;
            }
            // the chosen model cannot be loaded (most often the memory rule says no): the other one takes over
            const QString first = err;
            const bool refused = model->lastLoadRefused();
            model = fallback.model;
            files = fallback.files;
            voice = fallback.voice;
            device = fallback.device;
            fallback.model = nullptr;
            if (!model->load(files, device, &err)) {
                // both loads failed: the writer and a support log see both reasons
                done(false, readaloud::tr("%1 The other model could not be loaded either: %2").arg(first, err), 0);
                return;
            }
            if (switched)
                switched(fallback.id, refused ? QStringLiteral("memory") : QStringLiteral("load"));
        }
        if (cancel.load()) {
            done(true, QString(), 0);
            return;
        }
        ranOn = model->device().name;
        if (loaded)
            loaded();
        if (const int ms = QB_TEST_ENV("QB_READ_ALOUD_START_MS").toInt())   // tests (STF4c): a moment between the look and the reading
            QThread::msleep(ms);
        int rate = model->sampleRate();
        double ratio = 0;
        bool warmed = false;   // 0.103.1 (item 224): the speed test's first sentence is not measured (see below)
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
            // (0.106.2, item 221: a take without speech is made again; the speed test measures one take)
            int takes = 0;
            bool loadedAnew = false;
            bool made = synthesizeSentence(*model, texts[i], language, voice, &cancel, &pcm, &err, options, !probe, &takes);
            if (!made && !cancel.load() && !model->isLoaded()) {
                // (STF4c) the registry's idle rule freed the model between two sentences: it is loaded again, once per sentence
                loadedAnew = true;
                made = model->load(files, device, &err) && synthesizeSentence(*model, texts[i], language, voice, &cancel, &pcm, &err, options, !probe);
                rate = model->sampleRate();
            }
            if (!made) {
                if (cancel.load())
                    break;
                model->unload();   // 0.103.0 (item 207): nothing of a model that failed stays behind for the next reading
                done(false, err, 0);
                return;
            }
            const double work = double(t.nsecsElapsed()) / 1e9;
            readaloud::audio::sanitize(pcm);   // a card that overflowed gives NaN: never into the analysis, Sonic or the sound output
            if (probe) {
                // 0.103.1 (item 224): the first sentence after a load is several times slower than the ones after it (the voice's
                // reference clip is worked out and taken in, a graphics card prepares its programs): on a small graphics card with 4 GB Qwen3-TTS 0.6B
                // took 7.9 times the sentence's length for it and 1.8 times for each sentence after it. The test says how a reading
                // goes on, so the same sentence is made twice and the second one is measured.
                if (!warmed && !QB_TEST_ENV_SET("QB_READ_ALOUD_PROBE_ONCE")) {
                    warmed = true;
                    --i;
                    if (loaded)
                        loaded(); // (the measured sentence gets the test's whole time limit again: the timer starts anew)
                    continue;
                }
                ratio = pcm.isEmpty() ? 0 : work / (double(pcm.size()) / double(rate));
                break;
            }
            // 0.114.0: the reading measures the speed by the way. Not the first sentence after a load (see above), and not one that was
            // made more than once
            if (measured && i > 0 && !loadedAnew && takes == 1 && rate > 0 && !pcm.isEmpty())
                measured(work, double(pcm.size()) / double(rate));
            readaloud::audio::gain(pcm, voice.gainDb);   // 0.103.0 (item 204): all voices equally loud
            readaloud::audio::normalizeLoudness(pcm, rate); // 0.108.0 (item 331): each sentence at -21 LUFS (at most 6 dB)
            // gaps inside the sentence, then speed and pitch, then the model's own silence at both ends cut down and the pause the
            // writer chose put after it (the sentence's pause is silence in real time: speed does not stretch it)
            if (i < inner.size() && inner[i] && !qFuzzyCompare(innerFactor, 1.0))
                pcm = readaloud::audio::scaleGaps(pcm, rate, innerFactor);
            if (!qFuzzyCompare(speed, 1.0) || !qFuzzyCompare(pitch, 1.0)) {
                QVector<float> out;
                if (!ai::stretch(pcm, rate, speed, pitch, &out, &err)) {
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
    m_probeTimer = new QTimer(this);
    m_probeTimer->setSingleShot(true);
    connect(m_probeTimer, &QTimer::timeout, this, &Session::onProbeTimeout);
}

Session::~Session()
{
    m_alive->store(false);
    dropProbe();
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
    Worker *w = m_worker;
    m_worker = nullptr;
    letGo(w);
}

void Session::letGo(Worker *w)
{
    w->cancel = true;
    w->wake();
    m_busy = busyWorkers();
    m_busy.append({w->ended, w->modelId, w->probe});
    connect(w, &QThread::finished, w, &QObject::deleteLater);
    if (w->isFinished())   // (its signal is past)
        w->deleteLater();
}

QList<Session::Busy> Session::busyWorkers()
{
    m_busy.removeIf([](const Busy &b) { return b.ended->load(); });
    return m_busy;
}

bool Session::dropProbe()
{
    m_probeTimer->stop();
    if (!m_probe)
        return false;
    Worker *w = m_probe;
    m_probe = nullptr;
    letGo(w);
    return true;
}

QString Session::busyText() { return tr("Read Aloud is reading or paused. Press Stop first."); }

void Session::cancelMeasure()
{
    m_owed.clear();
    if (dropProbe())
        emit speedMeasured(m_probeId, 0.0, QString());
}

// The speed test did not end in its time (item 207): it is ended. A model that was loaded and did not speak its sentence counts as
// slower than real time, so that Automatic takes a smaller one.
void Session::onProbeTimeout()
{
    if (!m_probe)
        return;
    const int seconds = m_probeTimer->interval() / 1000;
    const bool spoke = m_probeSpeaks;
    if (spoke) {
        const double audio = qMax(1.0, double(m_probe->texts.value(0).size()) / 14.0);   // (about 14 letters a second)
        rememberSpeed(m_probeId, m_probeDevice, qMax(1.1, double(m_probeTimer->interval()) / 1000.0 / audio), m_probe->ranOn);
    }
    dropProbe();
    const QString why = spoke ? tr("it was stopped after %1 seconds. This model is much slower than real time on this device.").arg(seconds)
                              : tr("the model was not loaded after %1 seconds.").arg(seconds);
    m_speedProblems.insert(probeKey(m_probeId, m_probeDevice), why);
    emit speedMeasured(m_probeId, 0.0, why);
}

// a sentence is at most 280 characters; with respellings it may grow, but not past this (then it is split again)
static const int kMaxSpokenPiece = 600;

bool Session::start(const QString &text, int offset, const Settings &s, QString *error)
{
    bool ended = false;   // a speed test was ended: told when this reading runs, or cannot run
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        if (ended)
            emit speedMeasured(m_probeId, 0.0, QString());
        return false;
    };
    if (m_state != Idle)
        return fail(tr("Read Aloud is busy."));
    ended = dropProbe();   // 0.103.0 (item 207): reading goes before the speed test
    if (ended)
        m_owed = probeKey(m_probeId, m_probeDevice);   // (0.114.0: it is taken up again when nothing is read)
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
    // Automatic: another model waits as the fallback of a refused or failed load: a small voice for Qwen3-TTS, and Qwen3-TTS (one that
    // fits) or the other small voice for a small voice (audit KOKORO-6)
    const ai::CatalogModel *fb = nullptr;
    ai::Voice fbVoice;
    if (s.engine == QLatin1String("auto"))
        for (const ai::CatalogModel *m : modelsFor(lang)) {
            const bool small = isSmallVoice(m);
            if (m == cm || !(small ? smallVoiceUsable(m) : isSmallVoice(cm) && ai::isInstalled(*m) && fitOf(*m, s.device, devices).fits))
                continue;
            if (makeVoice(*m, lang, s, &fbVoice, nullptr)) {
                fb = m;
                break;
            }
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
    m_writtenPcm.clear();
    m_baseMs = 0;
    m_volume = qBound(0, s.volume, 200);
    m_pending.clear();
    m_written = 0;
    m_playing = -1;
    m_generated = 0;
    m_maxAhead = 0;
    m_workerDone = false;
    m_started = false;
    m_look = lookAheadFor(measuredSpeed(cm->id, speedDeviceOf(cm, s.device)));
    m_usedModel = cm->id;
    m_usedDevice = speedDeviceOf(cm, s.device);
    m_heard.clear();
    m_heardBefore = measuredSpeed(m_usedModel, m_usedDevice);
    m_engineReason = choice.reason;

    auto *w = new Worker;
    w->setParent(this);
    w->model = modelFor(cm->id, m_memory, true);
    w->modelId = cm->id;
    w->before = busyWorkers();
    if (const int ms = QB_TEST_ENV("QB_READ_ALOUD_BUSY_MS").toInt())   // tests
        w->busyMs = ms;
    w->files = ai::modelFiles(*cm);
    w->device = speedDeviceOf(cm, s.device);
    w->language = lang;
    w->voice = voice;
    w->speed = m_settings.speedValue();
    w->pitch = m_settings.pitch;
    w->options.temperature = m_settings.temperature;
    w->options.seed = m_settings.seed;
    if (fb) {
        w->fallback.model = modelFor(fb->id, m_memory, true);
        w->fallback.id = fb->id;
        w->fallback.files = ai::modelFiles(*fb);
        w->fallback.voice = fbVoice;
        w->fallback.device = speedDeviceOf(fb, s.device);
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
    w->measured = [this, guard, alive](double work, double audio) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, work, audio] {
            if (guard && guard == m_worker)
                onSentenceMeasured(work, audio, guard->ranOn);
        }, Qt::QueuedConnection);
    };
    w->switched = [this, guard, alive, device = s.device](const QString &id, const QString &reason) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, id, reason, device] {
            if (guard && guard == m_worker) {
                m_usedModel = id;
                m_usedDevice = speedDeviceOf(ai::Catalog::builtIn().model(id), device);
                m_heard.clear();
                m_heardBefore = measuredSpeed(m_usedModel, m_usedDevice);
                m_engineReason = reason;
                emit engineChanged(id, reason);
            }
        }, Qt::QueuedConnection);
    };
    setState(Loading);
    m_timer->start();
    w->start();
    if (ended)
        emit speedMeasured(m_probeId, 0.0, QString());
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

void Session::onSentenceMeasured(double work, double audio, const QString &ranOn)
{
    if (power::savingActive())
        return;   // (the computer saves energy: slower than it is)
    m_heard.add(work, audio);
    m_heardOn = ranOn;
    learn(false);
}

void Session::learn(bool atEnd)
{
    if (m_usedModel.isEmpty() || m_heard.sentences() == 0 || !learnSpeed(m_usedModel, m_usedDevice, m_heard, m_heardBefore, atEnd, m_heardOn))
        return;
    const QString key = probeKey(m_usedModel, m_usedDevice);
    m_speedProblems.remove(key);
    if (m_owed == key)
        m_owed.clear();
    emit readingMeasured(m_usedModel, measuredSpeed(m_usedModel, m_usedDevice));
}

void Session::flushPending()
{
    const int total = int(m_spans.size());
    const bool ready = int(m_pending.size()) + m_written >= qMin(m_look.prebuffer, total) || m_workerDone;
    if (!m_started && !ready)
        return;
    while (!m_pending.isEmpty()) {
        const Ready r = m_pending.takeFirst();
        // 0.109.1 (item 408): played at the reading's volume; kept as it came until it has played (a volume change queues it anew)
        QVector<float> pcm = r.pcm;
        audio::applyVolume(pcm, m_rate, m_volume);
        m_out->write(pcm.constData(), pcm.size());
        m_writtenPcm.append(r.pcm);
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
        m_owed.clear();   // (0.114.0: no speed test right after a reading that failed: it would stand in the way of the next Play)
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
    const qint64 p = m_baseMs + m_out->playedMs();
    int k = -1;
    for (int i = 0; i < int(m_endMs.size()); ++i)
        if (p + 30 < m_endMs[i]) {   // (a few ms of rounding between the output's clock and the lengths)
            k = i;
            break;
        }
    // (0.109.1: what played more than a second ago is not needed for a volume change any more)
    for (int i = 0; i < int(m_writtenPcm.size()) && m_endMs.value(i) + 1000 < p; ++i)
        if (!m_writtenPcm[i].isEmpty())
            m_writtenPcm[i] = QVector<float>();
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

void Session::setVolume(int percent)
{
    percent = qBound(0, percent, 200);
    if (percent == m_volume)
        return;
    const int was = m_volume;
    m_volume = percent;
    if (!m_out || m_rate <= 0 || m_written == 0 || (m_state != Playing && m_state != Paused))
        return;   // (nothing queued yet: the sentences are written at the new volume)
    const qint64 p = m_baseMs + m_out->playedMs();
    const audio::ResumePoint at = audio::resumeAt(m_endMs, p, m_rate);
    if (at.sentence < 0 || at.sentence >= int(m_writtenPcm.size()) || m_writtenPcm[at.sentence].isEmpty())
        return;   // (all that was written has played: the next sentence comes at the new volume)
    // the output drops what it has queued and starts its clock at 0 again; the rest is written anew from where it stands (a paused
    // output stays paused)
    m_out->stop();
    m_baseMs = p;
    qint64 samples = 0;
    for (int j = at.sentence; j < m_written && j < int(m_writtenPcm.size()); ++j) {
        QVector<float> pcm = j == at.sentence ? m_writtenPcm[j].mid(at.sample) : m_writtenPcm[j];
        audio::applyVolume(pcm, m_rate, m_volume, j == at.sentence ? was : -1);
        m_out->write(pcm.constData(), pcm.size());
        samples += pcm.size();
        m_endMs[j] = p + qint64(std::llround(1000.0 * double(samples) / double(m_rate)));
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
    learn(true);
    m_heard.clear();
    dropWorker();
    if (m_out) {
        m_out->stop();
        delete m_out;
        m_out = nullptr;
    }
    m_pending.clear();
    m_writtenPcm.clear();
    m_baseMs = 0;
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
    ai::Engine &engine = ai::Engine::instance();
    QString why;
    if (!engine.ensureLoaded(&why))
        return fail(why.isEmpty() ? tr("The AI engine is not installed.") : why);
    const ai::CatalogModel *cm = speedTestModel(s);
    if (!cm)
        return fail(tr("No speech model is installed for this language."));
    const QString lang = effectiveLanguage(s);
    ai::Voice voice;
    if (!makeVoice(*cm, lang, s, &voice, &why))
        return fail(why);
    const QString id = cm->id, device = speedDeviceOf(cm, s.device);
    if (m_state != Idle) {
        m_owed = probeKey(id, device);   // (0.114.0: made up for when nothing is read)
        return fail(busyText());
    }
    if (m_probe && m_probeId == id && m_probeDevice == device)
        return true;   // it is being measured
    dropProbe();
    m_owed.clear();
    m_speedProblems.remove(probeKey(id, device));
    auto *w = new Worker;
    w->setParent(this);
    w->probe = true;
    w->model = modelFor(cm->id, m_memory, true);
    w->modelId = id;
    w->before = busyWorkers();
    if (const int ms = QB_TEST_ENV("QB_READ_ALOUD_BUSY_MS").toInt())   // tests
        w->busyMs = ms;
    w->files = ai::modelFiles(*cm);
    w->device = speedDeviceOf(cm, s.device);
    w->language = lang;
    w->voice = voice;
    w->options.temperature = s.temperature;
    w->options.seed = s.seed;
    w->texts = {testSentence(lang)};
    m_probe = w;
    m_probeId = id;
    m_probeDevice = device;
    m_probeSpeaks = false;
    QPointer<Worker> guard(w);
    w->ready = [](int, const QVector<float> &, int) {};
    const auto alive = m_alive;
    const int limit = QB_TEST_ENV("QB_READ_ALOUD_PROBE_MS").toInt();   // tests
    w->loaded = [this, guard, alive, limit] {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, limit] {
            if (!guard || guard != m_probe)
                return;
            m_probeSpeaks = true;
            m_probeTimer->start(limit > 0 ? limit : kProbeSpeakMs);
        }, Qt::QueuedConnection);
    };
    w->done = [this, guard, id, device, alive](bool ok, const QString &err, double ratio) {
        if (!alive->load())
            return;
        QMetaObject::invokeMethod(this, [this, guard, id, device, ok, err, ratio] {
            if (!guard || guard != m_probe)
                return;   // (the test was ended meanwhile)
            const QString ranOn = guard->ranOn;
            dropProbe();
            if (ok && ratio > 0)
                rememberSpeed(id, device, ratio, ranOn);
            else if (!ok)
                m_speedProblems.insert(probeKey(id, device), err);
            emit speedMeasured(id, ok ? ratio : 0.0, ok ? QString() : err);
        }, Qt::QueuedConnection);
    };
    m_probeTimer->start(limit > 0 ? limit : kProbeLoadMs);
    w->start();
    return true;
}

} // namespace readaloud
} // namespace qb
