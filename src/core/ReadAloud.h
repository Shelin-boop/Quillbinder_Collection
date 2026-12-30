#pragma once
// 0.99.0 (item 114): Read Aloud, the program's own reading of the text with a speech model (ai::Model of the AI engine; since
// 0.102.0 Qwen3-TTS 1.7B and 0.6B, Pocket TTS and Phonon). Built into the program on every system, off by default: nothing is installed and nothing loaded until the
// writer installs the engine and a model on File > Options > Read Aloud and presses Play. This file is the part without
// windows: the choices, the models, the voices, the sentences and the reading itself (Session). The toolbar and the page are
// in ui/ReadAloud*.h.
//
//  - The choices (Settings, kept per device in the program's settings, never in a project): language, model ("" = the one model),
//    device ("auto", "cpu", "gpu:<name>"), voice (Female 1 to 3, Male 1 to 3), style (Calm, Neutral, Action, or a point of the
//    emotion x expression grid), speed (Slow, Medium, Fast), and since 0.100.0 the liveliness (temperature), a fixed seed, the
//    pitch and the pauses (after a sentence, after a paragraph, inside a sentence).
//  - The model: the one of modelOrder() (kModelOrder, ONE table in ReadAloud.cpp) that is installed, has the language and fits this
//    computer's memory. A setting of 0.99.0 that chose Pocket TTS or another size switches to the one model when it is loaded
//    (Settings::load); removedModelFiles() lists what the removed models left on the disk. modelUsable(): "the model is installed
//    and the engine can run it" for the struck-through Play button.
//  - Voices: Qwen3-TTS Base reads with a reference clip. The style pack of the language (release models-6, "styles-<lang>": per
//    voice 25 clips, emotion 1..5 x expression 1..5; styleClipFile()) is the source; until it is installed the clips of the voice
//    pack (0.99.0, qwenClipFile()) are read. The built-in styles are points of the grid (stylePoint(): calm 3/1, neutral 3/3,
//    action 3/5).
//  - Speed and pitch: the finished audio of a sentence is stretched (ai::stretch, Sonic): Medium is the model's own pace, Slow and
//    Fast about 15 % slower and faster. Pauses: the model's own silence at both ends of a sentence is cut down and the pause the
//    writer chose is put after it; gaps inside a sentence are scaled (core/ReadAloudAudio.h).
//  - 0.102.0 (item 199): the models by hardware: Qwen3-TTS 1.7B and 0.6B for a graphics card, and two small voices that read on the
//    processor (the package "voice-engine", core/VoiceEngine.h): Pocket TTS (seven languages) and Phonon (English, for very slow
//    computers). The setting `engine` ("auto", "qwen", "pocket", "phonon") decides: Automatic takes the biggest that this computer
//    can run in real time (chooseEngine()); a load that the memory rule refuses while reading falls back to a small voice in the
//    same reading. With a small voice the controls it cannot do are not offered (controlsFor()). Kokoro (0.100.0) is gone.
//  - The pronunciation list of the project (core/Pronunciation.h) is applied to the text of each sentence before it is given to
//    the engine (Session::setPronunciations).
//  - Session reads sentence by sentence on one worker thread at low priority; it generates only a few sentences ahead of what is
//    playing (lookAheadFor()), never a whole chapter, and tells (waiting()) when the speech falls behind the playing. The audio is
//    only played (Output), never written to a file.
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Pronunciation.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <functional>
#include <memory>

class QThread;
class QTimer;

namespace qb {
namespace modelmem {
class ModelMemory;
}
namespace readaloud {

// ---- the choices -------------------------------------------------------------------------------------------------------
QStringList voiceIds();                  // "female1" .. "female3", "male1" .. "male3"
QStringList styleIds();                  // "calm", "neutral", "action"
QStringList speedIds();                  // "slow", "medium", "fast"
QString voiceLabel(const QString &id);   // "Female 1"
QString styleLabel(const QString &id);
QString speedLabel(const QString &id);
double speedFactor(const QString &id);   // 0.85, 1.0, 1.15 (Sonic's speed: more is faster)

// 0.100.0: the style as a point of the grid: emotion 1 (whiny) .. 5 (happy), expression 1 (calm) .. 5 (active)
struct StylePoint {
    int emotion = 3;
    int expression = 3;
    bool operator==(const StylePoint &o) const { return emotion == o.emotion && expression == o.expression; }
};
// the built-in styles as points: calm 3/1, neutral 3/3, action 3/5 (an unknown id: neutral)
StylePoint stylePoint(const QString &styleId);

struct Settings {
    QString language;                    // "" = the program's language (effectiveLanguage())
    QString model;                       // "" = the one model (a name that is no speech model of the catalog is reset by load())
    QString device = QStringLiteral("auto");
    QString voice = QStringLiteral("female1");
    QString style = QStringLiteral("neutral");
    QString speed = QStringLiteral("medium");
    // ---- 0.100.0 (item 138)
    int emotion = 0;                     // 1 .. 5: with `expression`, a point of the grid instead of `style` (0: from the style)
    int expression = 0;
    double temperature = 0;              // "liveliness": 0 = the engine's default; else 0.1 .. 2.0 (the page offers a few steps around the default)
    qint64 seed = -1;                    // -1: random; >= 0: "Same reading every time"
    double pitch = 1.0;                  // 0.5 .. 2.0 (Sonic)
    int sentencePauseMs = 250;           // silence after a sentence (the model's own is cut away first), 0 .. 5000
    int paragraphPauseMs = 700;          // after a paragraph
    double innerPauseFactor = 1.0;       // the gaps inside a sentence (at commas, colons, dashes) times this: 0.25 .. 4.0; 1 = as the model made them
    // ---- 0.100.0 (item 138, the settings page): the speed as a number (the page's slider; 0: from `speed`) and the preset the
    // choices came from (core/ReadAloudPresets.h; "" is migrated from voice and style when the settings are loaded)
    double speedRate = 0;                // 0.7 .. 1.4 (Sonic's speed: more is faster); 0 = speedFactor(speed)
    QString presetId;
    double speedValue() const { return speedRate > 0 ? speedRate : speedFactor(speed); }
    // ---- 0.100.0 (item 141)
    QString engine = QStringLiteral("auto");   // "auto" (Automatic), "qwen" (Qwen3-TTS), "pocket" (Pocket TTS) or "phonon" (Phonon): the writer's override of the program's choice
    StylePoint point() const { return emotion >= 1 && expression >= 1 ? StylePoint{emotion, expression} : stylePoint(style); }
    bool barShown = true;                // the toolbar (View > Toolbars > Read Aloud): Android off, else on
    int volume = 100;                    // 0.109.1 (item 408): the loudness of the reading, 0 .. 200 % (the toolbar's volume button)
    bool settingsOpened = false;         // the first click of Play has opened File > Options > Read Aloud
    static Settings defaults(bool android);
    static Settings load();      // also the switch of a 0.99.0 setting to the one model (migrateSettings)
    void save() const;
    // the values brought into their ranges
    void clamp();
    // "Female 2 · Calm · Medium"
    QString summary() const;
    // 0.106.2 (item 271): whether a reading made with these settings would sound different with the other ones (the toolbar's switch
    // and the first-Play mark do not count; 0.109.1: nor the volume, which a running reading takes at once)
    bool readsLike(const Settings &o) const;
};

class Config : public QObject
{
    Q_OBJECT
public:
    static Config &instance();
    const Settings &get() const { return m_s; }
    void set(const Settings &s);          // saves and tells
    void reload();                        // from QSettings (the checks change the settings' place)
    static bool isAndroid();
    static void forceAndroid(int on);     // -1: the real system; 0 / 1: the checks
signals:
    void changed();

private:
    Config();
    Settings m_s;
};

// 0.100.0: the setting `engine`: "auto", "qwen", "pocket", "phonon" (the page's Automatic / Qwen3-TTS / Pocket TTS / Phonon)
QStringList engineIds();
QString engineLabel(const QString &id);

// ---- languages and models ----------------------------------------------------------------------------------------------
// The languages some speech model of the catalog speaks (the program's other languages are greyed on the page)
bool languageHasModel(const QString &code);
// the language of a Settings: its own, else the program's language when a model and a voice can be had for it (languageHasVoice),
// else English
QString effectiveLanguage(const Settings &s);
// 0.114.0: the program's language ("en", "de"), told by ui/Language when it is installed. Before, the computer's number format stood for it
// (German numbers with the English program: Read Aloud began in German). Without it (a check without a window) that is still taken.
void setProgramLanguage(const QString &code);
QString programLanguage();
// a model of the language is installed and has its voices: a reading in that language can start
bool languageCanRead(const QString &code, const ai::Catalog &catalog = ai::Catalog::builtIn());
// A speech model of the catalog speaks the language and its voices are there or can be downloaded: a small voice, or Qwen3-TTS with a published voice
// pack or style pack of that language (installed already, or in the catalog)
bool languageHasVoice(const QString &code, const ai::Catalog &catalog = ai::Catalog::builtIn());
// The order of the models, best sounding first: ids (or the beginning of ids).
const QStringList &modelOrder();
// The id of the biggest model: Qwen3-TTS 1.7B Base Q8_0
QString modelId();
// 0.100.0: "the Read Aloud model is installed and usable": the AI engine package is installed and usable and the model's files are
// there and checked. Cheap (no library is loaded, no model touched), for the struck-through Play button; `why` gets the reason
// ("engine", "model" or "") in words for a tool tip.
bool modelUsable(QString *why = nullptr, const ai::Catalog &catalog = ai::Catalog::builtIn());
// a model of an older version that is gone from the catalog (the Pocket TTS of 0.99.0, Qwen3-TTS 1.7B Q4, Kokoro)
bool isRetiredModel(const QString &id);
// The files that models of older versions that are gone left on the disk, to be offered for removal under the list of the AI models: path, size
// and the model they belong to. Empty when there are none. Only files below the models folder.
struct RemovedFile {
    QString path;
    qint64 size = 0;
    QString model;
};
QList<RemovedFile> removedModelFiles();
// Removes those files (and their emptied folders); only a path that removedModelFiles() lists is touched. false with the reason
// when one could not be removed (the others are removed anyway).
bool removeRemovedFiles(const QList<RemovedFile> &files, QString *error = nullptr);
// ---- the small voices (0.102.0, item 199) -------------------------------------------------------------------------------
// Catalog entries with the engines "pocket-tts" (one model per language: "pocket-en", "pocket-de", ...) and "phonon" ("phonon-en"). Each
// has six voices, in the order female 1 to 3, male 1 to 3 of its list `voices`: the voices of the page.
bool isSmallVoice(const ai::CatalogModel *m);
// the entry of `engine` ("pocket" or "phonon") for `language`; null: it does not speak it
const ai::CatalogModel *smallVoiceFor(const QString &engine, const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// the voice's name inside the model ("anna"); "" when the model has none for this voice
QString smallVoiceName(const ai::CatalogModel &m, const QString &voiceId);
// 0.103.0 (items 204 and 205): the name the clips of `voiceId` have in a voice pack or style pack (its entry's `voices`; without
// them, or without an entry, the voice's own id), and how much louder the voice of an entry is played (its `gains`; 0 without)
QString packVoiceName(const ai::CatalogModel *pack, const QString &voiceId);
double voiceGain(const ai::CatalogModel *entry, const QString &voiceId);
// 0.106.2 (item 275): how much louder a Qwen3-TTS voice is played: the model's own gain for the voice of the language when the catalog
// gives one (its `voiceGains`), otherwise the style pack's (a clip of the style pack) or the voice pack's
double qwenVoiceGain(const ai::CatalogModel &m, const QString &language, const QString &voiceId, bool styleClip,
                     const ai::Catalog &catalog = ai::Catalog::builtIn());
// the language has a small voice in the catalog
bool languageHasSmallVoice(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// 0.106.2 (item 221): one sentence made by `model`, as Read Aloud makes it: when what comes back has (almost) no speech for the text
// (less than leastSpeech(), measured as the voice's gain will play it), it is made again with another seed, at most twice, and the
// take with the most speech is kept. A voice that speaks after a reference clip with its text (Qwen3-TTS) gets a fourth take then:
// the clip without its text (the voice's sound alone). The real-voice check of rc8 (v0106c) found Qwen3-TTS 0.6B's Spanish "Sí." with
// no speech at all, Pocket TTS's Dutch "Ja." with 0.13 s, and Qwen3-TTS 1.7B giving nothing at all for "Yes." after some clips, with
// every seed. `retry` false: one take (the speed test). `takes` (when given) gets how many takes were made.
bool synthesizeSentence(ai::Model &model, const QString &text, const QString &language, const ai::Voice &voice, const std::atomic_bool *cancel,
                        QVector<float> *pcm, QString *error, ai::SynthOptions options, bool retry = true, int *takes = nullptr);
// the least speech a sentence must give: 0.05 s for each word, at least 0.1 s (a model's "no sound" is 0 to a few hundredths)
double leastSpeech(const QString &text);
// the seconds of speech in a piece (10 ms frames whose loudness, after `gainDb`, is above -40 dBFS): what synthesizeSentence() measures
double speechSeconds(const QVector<float> &pcm, int rate, double gainDb = 0);
// this model can read now: it is installed, and so are the packages "voice-engine" and "ai-engine" (the sound output, speed and pitch);
// `why` gets the reason in words
bool smallVoiceUsable(const ai::CatalogModel *m, QString *why = nullptr);
// the small voice that can read `language` now: Pocket TTS, else Phonon; null: none
const ai::CatalogModel *usableSmallVoice(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// where a model's speed is measured: the processor for a small voice, else the writer's device
QString speedDeviceOf(const ai::CatalogModel *m, const QString &device);

// Which engine reads for these settings and why.
//  reason: "setting"      the writer chose it (an engine, or a model named in `model`)
//          "slow"         Automatic, and the speed test found a bigger one slower than real time (measuredSpeed above 1)
//          "memory"       Automatic, and no graphics card holds Qwen3-TTS (fitOf): a small voice on the processor
//          "default"      Automatic, the biggest model there is, or the only one
//          "saving"       the energy-saving mode is on (0.104.0, item 233): the small voice, whatever the setting
//          "none"         no model at all
struct EngineChoice {
    const ai::CatalogModel *model = nullptr;
    bool small = false;         // a small voice (isSmallVoice)
    QString reason;
    QString text;               // the reason in words for the page ("Pocket TTS reads because ...")
};
// `onlyInstalled`: as resolveModel (a model that is not installed does not count; for reading); without it the one that would be
// downloaded is named (for the page)
EngineChoice chooseEngine(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled,
                          const ai::Catalog &catalog = ai::Catalog::builtIn());
// The model the speed test measures: the one that reads now. Automatic goes on to the next smaller one when it is too slow.
const ai::CatalogModel *speedTestModel(const Settings &s, const ai::Catalog &catalog = ai::Catalog::builtIn());

// The controls an engine offers (the page hides what is false; the toolbar's menus follow):
//  Qwen3-TTS: all. A small voice: no style, emotion or expression (it has no reference clips of them); everything else works.
struct Controls {
    bool style = true;            // the styles Calm, Neutral, Action
    bool emotionExpression = true;
    bool liveliness = true;       // temperature
    bool seed = true;
    bool speed = true;
    bool pitch = true;
    bool pauses = true;           // after a sentence and a paragraph
    bool innerPauses = true;
    QStringList voices;           // the voice ids the engine offers
};
Controls controlsFor(bool small);

// the catalog's speech models of a language, in modelOrder() (then the others)
QList<const ai::CatalogModel *> modelsFor(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());

struct Fit {
    bool fits = false;
    qint64 need = 0;          // bytes (the catalog's figure)
    QString where;            // ModelMemory's name of the place: "ram", "gpu:<name>"
    QString text;             // "fits on <card>", "fits in RAM", "does not fit (needs 4.2 GB)"
};
// On this computer: `choice` is a device setting; `devices` is ai::Engine::devices() (empty without an engine: RAM only)
Fit fitOf(const ai::CatalogModel &m, const QString &choice, const QList<ai::Device> &devices);

// The measured speed of a model on a device: seconds of work per second of audio (below 1: faster than real time); 0 = never
// measured. Kept per device with the model (since 0.103.0 in a place of its own: the figures of older versions were measured with
// an engine several times slower, and some on another device than the one they are kept under).
double measuredSpeed(const QString &modelId, const QString &deviceChoice);
// the device the model really ran on when it was measured, in words ("" when not known)
QString measuredOn(const QString &modelId, const QString &deviceChoice);
void rememberSpeed(const QString &modelId, const QString &deviceChoice, double ratio, const QString &ranOn = QString());

// 0.114.0: what a reading tells about the speed of its model: the work and the sound of each sentence after the first one (that one is
// several times slower: the voice's clip is taken in, a graphics card prepares its programs)
class ReadingSpeed
{
public:
    void clear() { m_all.clear(); }
    void add(double workSeconds, double audioSeconds);
    int sentences() const { return int(m_all.size()); }
    double audioSeconds() const;
    // the middle ratio, each sentence weighted by its length: neither one slow moment nor a row of very short sentences moves it (0: none)
    double ratio() const;
    // so much was heard that it may change what Automatic chooses
    bool enough() const { return sentences() >= kEnoughSentences && audioSeconds() >= kEnoughSeconds; }
    static constexpr int kEnoughSentences = 5;
    static constexpr double kEnoughSeconds = 15;

private:
    struct One {
        double work = 0, audio = 0;
    };
    QList<One> m_all;   // the last kMost sentences
    static constexpr int kMost = 40;
};
// Keeps the figure of a reading (rememberSpeed) when it is good for it; true when it was kept. `before` is the figure the model had when
// the reading began (0: none), `atEnd`: the reading is over. Automatic chooses the engine by this figure (above 1: slower than real
// time), so one slow moment must not switch it:
//  - no figure yet: a fast reading gives it from its second sentence on, a slow one only when enough() was heard;
//  - a figure that stays on its side of 1 is brought up to date at the end of a reading;
//  - fast so far, and now clearly slow (enough(), above 1.1): only the second such reading in a row changes the figure;
//  - slow so far, and now clearly fast (enough(), at most 0.9): changed at the end of the reading.
bool learnSpeed(const QString &modelId, const QString &deviceChoice, const ReadingSpeed &heard, double before, bool atEnd,
                const QString &ranOn = QString());
// The model that Read Aloud uses for these settings: the chosen one, or the default. `onlyInstalled`: a model that is not
// installed does not count (for reading); without it the best candidate is named (for the page). Null: no model at all.
const ai::CatalogModel *resolveModel(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled,
                                     const ai::Catalog &catalog = ai::Catalog::builtIn());
// The model to judge the voices and styles by (the voice menu, the page): the one that reads, or when none can read yet the one that
// would be downloaded.
const ai::CatalogModel *readingModel(const Settings &s, const QList<ai::Device> &devices,
                                     const ai::Catalog &catalog = ai::Catalog::builtIn());
// ---- voices and styles -------------------------------------------------------------------------------------------------
// Where the reference clips of Qwen3-TTS' voices are: <models>/read-aloud-voices/<lang>/<voice>-<style>.wav with the spoken
// text in <voice>-<style>.txt beside it (they come with the voice pack of the language, release models-5); the flat place
// <models>/read-aloud-voices/<voice>-<style>.wav of the first trial builds still counts when the language's folder has no such clip
QString qwenClipFile(const QString &language, const QString &voiceId, const QString &styleId);

// ---- the style packs (0.100.0; release models-6, catalog entries of kind "stylepack", id "styles-<lang>": read-aloud-styles-<lang>.zip
// holds per voice 25 clips <voice>-e<E>x<X>.wav (emotion 1..5, expression 1..5) and styles.json, whose "text" is what every clip
// says and whose "presets" name the built-in styles as points). They are unpacked into <models>/read-aloud-styles/<lang>/.
QString stylePackId(const QString &language);                 // "styles-de"
QString stylesDir(const QString &language);                   // <models>/read-aloud-styles/<lang>
const ai::CatalogModel *stylePackModel(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
bool stylePackInstalled(const QString &language);             // the folder has clips
QStringList stylePackNames();                                 // the names a pack may hold
bool installStylePack(const QString &zipFile, const QString &language, QString *error);
bool installStylePackModel(const ai::CatalogModel &pack, QString *error);
// the style pack of `language` is wanted (the model is installed) and published but not installed: its entry, else null
const ai::CatalogModel *stylePackWanted(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// <stylesDir>/<voice>-e<E>x<X>.wav; "" when the style pack of the language does not have it
QString styleClipFile(const QString &language, const QString &voiceId, StylePoint point);
// what the clips of the style pack say ("" when it is not installed)
QString styleClipText(const QString &language);

// ---- the voice packs (catalog entries of kind "voicepack": read-aloud-voices-<lang>.zip with the 36 clips and their texts,
// and voices.json). Installing a Qwen model installs the pack of the Read Aloud language, and choosing another language
// installs its pack; removing the last Qwen model removes the packs (and the style packs). Since 0.100.0 the voice pack is the
// fallback until the style pack of the language is installed.
QString voicePackId(const QString &language);                 // "voices-de"
QString voicesDir(const QString &language);                   // <models>/read-aloud-voices/<lang>
const ai::CatalogModel *voicePackModel(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
bool voicePackInstalled(const QString &language);             // the folder has clips
// the names a pack may hold: "<voice>-<style>.wav", "<voice>-<style>.txt" and "voices.json"
QStringList voicePackNames();
// Unpacks a pack's zip file (the program's own reader) into voicesDir(language): a name outside voicePackNames() (a path, a
// folder, a name twice) refuses the whole pack and changes nothing
bool installVoicePack(const QString &zipFile, const QString &language, QString *error);
// the checksummed zip of an installed pack-model (ai-models/voices-<lang>/): unpacks it; the download calls this
bool installVoicePackModel(const ai::CatalogModel &pack, QString *error);
bool anyQwenInstalled(const ai::Catalog &catalog = ai::Catalog::builtIn());
// the pack of `language` is wanted (a Qwen model is installed) and published but not installed: its model, else null
const ai::CatalogModel *voicePackWanted(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// after a model was removed: when no Qwen model is left, every pack goes (folders and zips, style packs too); true when something was removed
bool removeVoicePacksIfNoQwen(const ai::Catalog &catalog = ai::Catalog::builtIn());
bool readWav(const QString &file, QVector<float> *mono, int *rate);

struct Availability {
    bool ok = true;
    QString reason;           // when not ok: the words of the greyed menu entry's tool tip
};
Availability voiceAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, const QString &styleId);
Availability styleAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, const QString &styleId);
// 0.100.0: the same for a point of the grid (a point outside the three built-in ones needs the style pack)
Availability pointAvailability(const ai::CatalogModel *m, const QString &language, const QString &voiceId, StylePoint point);
// The reference clip of (voice, point): the style pack's, else for a built-in style the voice pack's (the flat folder of the first
// trial builds too); "" when there is none
QString referenceClip(const QString &language, const QString &voiceId, const QString &styleId, StylePoint point);
// What synthesize() takes for these choices; false with the reason when the voice cannot be made
bool makeVoice(const ai::CatalogModel &m, const QString &language, const QString &voiceId, const QString &styleId, ai::Voice *out,
               QString *why);
// The same for the Settings (its grid point when it has one, else its style)
bool makeVoice(const ai::CatalogModel &m, const QString &language, const Settings &s, ai::Voice *out, QString *why);

// ---- sentences ---------------------------------------------------------------------------------------------------------
struct Span {
    int start = 0, length = 0;     // in the text that was split
};
// The sentences of a text with their places; sentences longer than `maxLength` are cut at a comma or a blank.
QList<Span> splitSentences(const QString &text, int maxLength = 280);
// 0.100.0: what follows a piece of the text: the end of a sentence, the end of a paragraph (a line break after it), or nothing (the
// piece was cut inside a sentence, or the text ends without a full stop)
enum class PauseKind { None, Sentence, Paragraph };
// one entry per span of splitSentences(text)
QList<PauseKind> pauseKinds(const QString &text, const QList<Span> &spans);
// the silence after a piece, in milliseconds, for these settings
int pauseMs(PauseKind kind, const Settings &s);
// whether the piece has a comma, colon, semicolon or dash inside (the places where the gaps scale)
bool hasInnerPause(const QString &piece);

// ---- where the sound goes ----------------------------------------------------------------------------------------------
// Mono float PCM that is only played, through the AI engine's sound output (libqbai, miniaudio): no other add-on is needed.
class Output
{
public:
    virtual ~Output() = default;
    virtual bool open(int rate, QString *error) = 0;
    virtual void write(const float *samples, qint64 count) = 0;   // queued, never blocks
    virtual qint64 playedMs() const = 0;                          // of what was written, played so far
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual void stop() = 0;                                      // drops what is queued
};
// the engine's output (null with the reason when the engine is missing, too old or has no sound device)
Output *makeOutput(QString *why);

// ---- reading -----------------------------------------------------------------------------------------------------------
// How many sentences are made ahead of the one that plays and how many are ready before the sound starts: a model that
// reaches real time needs little, a slower one more (never more than a few)
struct LookAhead {
    int ahead = 2;
    int prebuffer = 1;
};
LookAhead lookAheadFor(double ratio);   // ratio: seconds of work per second of audio (0: not measured)

class Session : public QObject
{
    Q_OBJECT
public:
    enum State { Idle, Loading, Playing, Paused };
    Q_ENUM(State)
    explicit Session(modelmem::ModelMemory *memory = nullptr, QObject *parent = nullptr);
    ~Session() override;

    // the one the toolbar and the settings page share (made on first use; a child of the application)
    static Session &shared();
    State state() const { return m_state; }
    // Reads `text` (the document's characters from `offset` on: the signals name places in the document). The sentences are
    // made one by one on a worker thread. false with the reason when nothing can start.
    bool start(const QString &text, int offset, const Settings &s, QString *error);
    // 0.109.1 (item 408): the loudness of the reading, 0 .. 200 % (a reading starts with its settings' volume). A change while it
    // reads is heard at once: what is queued and not yet played is queued again at the new loudness, from where it stands.
    void setVolume(int percent);
    int volume() const { return m_volume; }
    // 0.100.0: the project's pronunciation list for the readings that start from now on (core/Pronunciation.h; the caller passes
    // Project::pronunciations); applied to each sentence's text before it goes to the engine, never to the places in the document
    void setPronunciations(const pronunciation::List &list) { m_pronunciations = list; }
    const pronunciation::List &pronunciations() const { return m_pronunciations; }
    void pause();
    void resume();
    void stop();
    // The speed test of a model: loads it (the writer's device choice), makes one test sentence and measures the work against
    // the audio. The result is remembered (measuredSpeed) and told by speedMeasured(). false when a text is read.
    // 0.103.0 (item 207): a test never stands in the way: start() ends it, a test of another model or device takes its place,
    // cancelMeasure() ends it (speedMeasured() with 0 and no error), and it ends by itself when the model is not loaded after
    // kProbeLoadMs or the sentence is not spoken kProbeSpeakMs after that (then it counts as slower than real time).
    bool measureSpeed(const Settings &s, QString *error);
    void cancelMeasure();
    bool measuring() const { return m_probe != nullptr; }
    // 0.114.0: for a page that was opened later: this model is being measured on this device; why its last test failed ("" when it did
    // not); a test of it was ended by a reading, or refused because of one, and has not been made up for
    bool measuring(const QString &modelId, const QString &device) const { return m_probe && m_probeId == modelId && m_probeDevice == device; }
    QString speedProblem(const QString &modelId, const QString &device) const { return m_speedProblems.value(probeKey(modelId, device)); }
    bool testOwed(const QString &modelId, const QString &device) const { return !m_owed.isEmpty() && m_owed == probeKey(modelId, device); }
    static QString busyText();      // "Read Aloud is reading or paused. Press Stop first."
    static constexpr int kProbeLoadMs = 120000;
    static constexpr int kProbeSpeakMs = 45000;
    // how long a new reading waits for one that was told to stop and is still busy in the engine; for a speed test (0.114.0) four times
    // as long: on a processor Qwen3-TTS takes half a minute and more to take in a voice and cannot be stopped in the middle of it, and
    // the reading would have to do just that itself
    static constexpr int kBusyMs = 30000;

    // what the checks look at
    int generated() const { return m_generated; }          // sentences made in this reading
    int maxAhead() const { return m_maxAhead; }            // the most sentences that were made and not yet played
    int sentenceCount() const { return int(m_spans.size()); }
    // 0.100.0: the speech falls behind the playing: everything made is played and the next sentence is not ready (the sound is
    // silent meanwhile); told by waiting()
    bool isWaiting() const { return m_waiting; }
    // the texts as they were given to the engine (after the pronunciation list), for the checks
    QStringList spokenTexts() const { return m_spoken; }
    // 0.100.0: the catalog id of the model that reads now (or read last), and the reason of the engine's choice (EngineChoice::reason, or
    // "memory" / "load" when the load of the first choice failed and Automatic fell back to another)
    QString usedModelId() const { return m_usedModel; }
    QString engineReason() const { return m_engineReason; }
    LookAhead lookAhead() const { return m_look; }
    // One model per id is kept (registered with ModelMemory as "read-aloud:<id>"); null: none made yet
    static ai::Model *modelFor(const QString &catalogId, modelmem::ModelMemory *memory = nullptr, bool create = false);
    static void forgetModels();   // the checks: drops the objects (after unloading them)

signals:
    void stateChanged(qb::readaloud::Session::State state);
    void sentence(int start, int length);      // the sentence that plays now (document places); (-1, 0): none
    void finished(bool completed);             // the end of the text (true) or stop() (false)
    void failed(const QString &message);
    void waiting(bool waiting);                // true: the speech is not ready (say so); false: it goes on
    void speedMeasured(const QString &modelId, double ratio, const QString &error);
    void readingMeasured(const QString &modelId, double ratio);          // 0.114.0: a reading gave the model's speed (learnSpeed)
    void engineChanged(const QString &modelId, const QString &reason);   // 0.100.0: the model that reads is another than chosen (the fallback)

private:
    class Worker;
    struct Ready {
        int index = 0;
        QVector<float> pcm;
    };
    void setState(State s);
    void onReady(int index, const QVector<float> &pcm, int rate);
    void onWorkerDone(bool ok, const QString &error);
    void poll();
    void flushPending();
    void endReading(bool completed);
    void dropWorker();
    void setWaiting(bool on);
    void letGo(Worker *w);          // told to stop; it ends when the engine lets it, and deletes itself
    bool dropProbe();               // ends the speed test without a word; false when there was none
    static QString probeKey(const QString &modelId, const QString &device) { return modelId + QLatin1Char('\n') + device; }
    void onSentenceMeasured(double work, double audio, const QString &ranOn);
    void learn(bool atEnd);         // 0.114.0: the speed of the reading so far, kept when it is good for it
    void onProbeTimeout();

    modelmem::ModelMemory *m_memory = nullptr;
    State m_state = Idle;
    QList<Span> m_spans;            // in document places
    int m_offset = 0;
    Settings m_settings;
    LookAhead m_look;
    // 0.100.0: false from the start of the destructor on; a worker that is still busy at the end of the program (it cannot be
    // waited for without limit) then calls nothing of this session any more
    std::shared_ptr<std::atomic_bool> m_alive = std::make_shared<std::atomic_bool>(true);
    Worker *m_worker = nullptr;
    Worker *m_probe = nullptr;
    QString m_probeId, m_probeDevice;
    bool m_probeSpeaks = false;     // its model is loaded
    QTimer *m_probeTimer = nullptr;
    QString m_owed;                 // 0.114.0 (testOwed)
    QHash<QString, QString> m_speedProblems;
    ReadingSpeed m_heard;           // the reading's own speed (learnSpeed)
    double m_heardBefore = 0;       // the figure of its model when it began
    QString m_usedDevice, m_heardOn;
    // 0.103.0: the workers that were told to stop and may still be busy inside the engine, with their model
    struct Busy {
        std::shared_ptr<std::atomic_bool> ended;
        QString modelId;
        bool probe = false;         // 0.114.0: a speed test: it loads the model and takes in the voice, which the reading needs as well
    };
    QList<Busy> m_busy;
    QList<Busy> busyWorkers();      // m_busy without those that have ended
    Output *m_out = nullptr;
    QTimer *m_timer = nullptr;
    int m_rate = 0;
    QList<qint64> m_endMs;          // the end of each written sentence in the output's time (cumulative)
    QList<QVector<float>> m_writtenPcm;   // 0.109.1 (item 408): each written sentence before the volume (emptied once it has played)
    qint64 m_baseMs = 0;            // 0.109.1: the time played before the output was last filled anew (a volume change)
    int m_volume = 100;
    QList<Ready> m_pending;         // ready, not yet written (the sound starts with the prebuffer)
    int m_written = 0;              // sentences written to the output
    int m_playing = -1;             // the sentence that plays now
    int m_generated = 0, m_maxAhead = 0;
    bool m_workerDone = false;
    bool m_started = false;         // the output got its first data
    bool m_waiting = false;
    pronunciation::List m_pronunciations;
    QStringList m_spoken;
    QString m_usedModel, m_engineReason;
};

} // namespace readaloud
} // namespace qb
