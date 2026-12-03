#pragma once
// 0.99.0 (item 114): Read Aloud, the program's own reading of the text with a speech model (ai::Model of the AI engine; since
// 0.100.0 only Qwen3-TTS 1.7B Base Q8_0, "qwen3-tts-1.7b-q8"; the table of models and the Voice/Output interfaces stay open for a
// second engine such as Kokoro). Built into the program on every system, off by default: nothing is installed and nothing loaded until the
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
//  - 0.100.0 (item 141): Kokoro-82M (int8, ONNX Runtime, espeak-ng for the phonemes; the package "kokoro-engine", core/KokoroEngine.h) for
//    low-end computers, English and German, one female and one male voice per language. The setting `engine` ("auto", "qwen", "kokoro")
//    decides: Automatic takes Qwen3-TTS and Kokoro when the speed test found Qwen3-TTS slower than real time or the memory rule refuses it
//    (chooseEngine()); a load that the memory rule refuses while reading falls back to Kokoro in the same reading. With Kokoro the
//    controls it cannot do are not offered (controlsFor()).
//  - The pronunciation list of the project (core/Pronunciation.h) is applied to the text of each sentence before it is given to
//    the engine (Session::setPronunciations).
//  - Session reads sentence by sentence on one worker thread at low priority; it generates only a few sentences ahead of what is
//    playing (lookAheadFor()), never a whole chapter, and tells (waiting()) when the speech falls behind the playing. The audio is
//    only played (Output), never written to a file.
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Pronunciation.h"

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
    QString engine = QStringLiteral("auto");   // "auto" (Automatic), "qwen" (Qwen3-TTS) or "kokoro" (Kokoro): the writer's override of the program's choice
    StylePoint point() const { return emotion >= 1 && expression >= 1 ? StylePoint{emotion, expression} : stylePoint(style); }
    bool barShown = true;                // the toolbar (View > Toolbars > Read Aloud): Android off, else on
    bool settingsOpened = false;         // the first click of Play has opened File > Options > Read Aloud
    static Settings defaults(bool android);
    static Settings load();      // also the switch of a 0.99.0 setting to the one model (migrateSettings)
    void save() const;
    // the values brought into their ranges
    void clamp();
    // "Female 2 · Calm · Medium"
    QString summary() const;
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

// 0.100.0: the setting `engine`: "auto", "qwen", "kokoro" (the page's Automatic / Qwen3-TTS / Kokoro)
QStringList engineIds();
QString engineLabel(const QString &id);

// ---- languages and models ----------------------------------------------------------------------------------------------
// The languages some speech model of the catalog speaks (the program's other languages are greyed on the page)
bool languageHasModel(const QString &code);
// the language of a Settings: its own, else the program's language when a model and a voice can be had for it (languageHasVoice),
// else English
QString effectiveLanguage(const Settings &s);
// A speech model of the catalog speaks the language and its voices are there or can be downloaded: Qwen3-TTS with a published voice
// pack or style pack of that language (installed already, or in the catalog)
bool languageHasVoice(const QString &code, const ai::Catalog &catalog = ai::Catalog::builtIn());
// The order of the models, best sounding first: ids (or the beginning of ids). Since 0.100.0 one entry.
const QStringList &modelOrder();
// The id of the one model Read Aloud uses since 0.100.0: Qwen3-TTS 1.7B Base Q8_0
QString modelId();
// 0.100.0: "the Read Aloud model is installed and usable": the AI engine package is installed and usable and the model's files are
// there and checked. Cheap (no library is loaded, no model touched), for the struck-through Play button; `why` gets the reason
// ("engine", "model" or "") in words for a tool tip.
bool modelUsable(QString *why = nullptr, const ai::Catalog &catalog = ai::Catalog::builtIn());
// a model of 0.99.0 that is gone from the catalog (Pocket TTS, Qwen3-TTS 0.6B, Qwen3-TTS 1.7B Q4)
bool isRetiredModel(const QString &id);
// The files that models of 0.99.0 that are gone left on the disk, to be offered for removal by the download window: path, size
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
// ---- Kokoro (0.100.0, item 141) ----------------------------------------------------------------------------------------
// Catalog entries with engine "kokoro": "kokoro-en" (American English: af_heart, female 1, and am_michael, male 1), "kokoro-de-victoria"
// and "kokoro-de-martin" (German: one model per voice, as the voices are fine-tuned models). Kokoro has one female and one male voice
// per language: the voices "Female 1" and "Male 1" of the page; the other four are not offered with Kokoro.
bool isKokoroModel(const ai::CatalogModel *m);
QStringList kokoroVoiceIds();                                 // "female1", "male1"
// the entry that holds the Kokoro voice of the gender of `voiceId` (female2 is a female voice) in `language`; null: none (the language
// has no Kokoro voice)
const ai::CatalogModel *kokoroModelFor(const QString &language, const QString &voiceId, const ai::Catalog &catalog = ai::Catalog::builtIn());
// the voice's name inside the model ("af_heart"); "" when the model has none of that gender
QString kokoroVoiceName(const ai::CatalogModel &m, const QString &voiceId);
// the language has a Kokoro voice in the catalog
bool languageHasKokoro(const QString &language, const ai::Catalog &catalog = ai::Catalog::builtIn());
// Kokoro can read now: the package "kokoro-engine" and the AI engine (sound output, pitch) are usable and a model with a voice of `voiceId`'s
// gender is installed for `language`; `why` gets the reason in words
bool kokoroUsable(const QString &language, const QString &voiceId, QString *why = nullptr, const ai::Catalog &catalog = ai::Catalog::builtIn());

// Which engine reads for these settings and why.
//  reason: "setting"      the writer chose it (engine "qwen" or "kokoro", or a model named in `model`)
//          "only-kokoro"  Automatic, and Qwen3-TTS is not installed (or has no model for the language) while Kokoro is
//          "slow"         Automatic, and the speed test found Qwen3-TTS slower than real time (measuredSpeed above 1)
//          "memory"       Automatic, and Qwen3-TTS does not fit this computer's memory (fitOf)
//          "default"      Automatic, Qwen3-TTS
//          "none"         no model at all
struct EngineChoice {
    const ai::CatalogModel *model = nullptr;
    bool kokoro = false;
    QString reason;
    QString text;               // the reason in words for the page ("Kokoro reads because Qwen3-TTS is slower than real time here.")
};
// `onlyInstalled`: as resolveModel (a model that is not installed does not count; for reading); without it the one that would be
// downloaded is named (for the page)
EngineChoice chooseEngine(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled,
                          const ai::Catalog &catalog = ai::Catalog::builtIn());
// The model the speed test measures: a model named in `model`, else (engine "kokoro") Kokoro, else Qwen3-TTS when it is installed, else
// Kokoro. So that Automatic can find out that Qwen3-TTS is too slow, the test never measures the engine that Automatic has picked instead.
const ai::CatalogModel *speedTestModel(const Settings &s, const ai::Catalog &catalog = ai::Catalog::builtIn());

// The controls an engine offers (the page hides what is false; the toolbar's menus follow):
//  Qwen3-TTS: all. Kokoro: no style, emotion or expression (it has no reference clips), no liveliness (it does not sample) and no seed (the
//  same text always gives the same reading); the speed, the pitch (Sonic works after any engine), the pauses and the gaps inside a
//  sentence work as before; two voices.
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
Controls controlsFor(bool kokoro);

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
// measured. Kept per device with the model.
double measuredSpeed(const QString &modelId, const QString &deviceChoice);
void rememberSpeed(const QString &modelId, const QString &deviceChoice, double ratio);
// The model that Read Aloud uses for these settings: the chosen one, or the default. `onlyInstalled`: a model that is not
// installed does not count (for reading); without it the best candidate is named (for the page). Null: no model at all.
const ai::CatalogModel *resolveModel(const Settings &s, const QList<ai::Device> &devices, bool onlyInstalled,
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
    // 0.100.0: the project's pronunciation list for the readings that start from now on (core/Pronunciation.h; the caller passes
    // Project::pronunciations); applied to each sentence's text before it goes to the engine, never to the places in the document
    void setPronunciations(const pronunciation::List &list) { m_pronunciations = list; }
    const pronunciation::List &pronunciations() const { return m_pronunciations; }
    void pause();
    void resume();
    void stop();
    // The speed test of a model: loads it (the writer's device choice), makes one test sentence and measures the work against
    // the audio. The result is remembered (measuredSpeed) and told by speedMeasured(). false when busy.
    bool measureSpeed(const Settings &s, QString *error);
    bool measuring() const { return m_probe != nullptr; }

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
    // "memory" / "load" when the load of the first choice failed and Automatic fell back to Kokoro)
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
    void engineChanged(const QString &modelId, const QString &reason);   // 0.100.0: the model that reads is another than chosen (the fallback to Kokoro)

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
    Output *m_out = nullptr;
    QTimer *m_timer = nullptr;
    int m_rate = 0;
    QList<qint64> m_endMs;          // the end of each written sentence in the output's time (cumulative)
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
