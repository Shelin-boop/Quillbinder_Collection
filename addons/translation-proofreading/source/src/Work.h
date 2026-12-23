#pragma once
// 2.0: the work of the Translation Helper that needs no widgets: what the model is told, a run over the sentences, a single
// word with its lists, other words for a word. Every function here runs in the job queue's worker thread (Jobs.h) with the
// cancel flag of its job. Qt Core only (and the engine's interface); the checks compile it with a stand-in engine.
#include "Dictionary.h"
#include "EngineApi.h"
#include "Jobs.h"
#include "Languages.h"
#include "Logic.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace tp {

enum class Task { Proofread, Translate };

// 2.1 (item 200): what the model wrote for each sentence, kept while the panel is open: a sentence that did not change since
// the last run is not worked on again at every pause in typing. It holds for one model with one set of settings (`key`); any
// other starts it empty. In memory only: the panel drops it when it closes.
struct ResultCache {
    static constexpr int kMost = 5000; // sentences
    // the entries of `key` (others are dropped first)
    QHash<QString, QString> entries(const QString &key);
    void add(const QString &key, const QString &modelInput, const QString &raw);

private:
    QMutex m_mutex;
    QString m_key;
    QHash<QString, QString> m_raw;
};

// 2.1 (the DeepL choice): a translation service on the internet in the place of the model on this computer. Its translate() is called in
// the worker thread; DeepL.h has the one there is, the checks another.
class OnlineTranslator
{
public:
    virtual ~OnlineTranslator() = default;
    struct Job {
        QStringList texts;         // each is translated on its own ...
        QString context;           // ... with this text around all of them in mind (in their language; it is not translated)
        QString from, to;          // language codes
        QString tone;              // Request::tone
    };
    // As many results as texts, or an empty list with *error (empty too: the job was stopped).
    virtual QStringList translate(const Job &job, const CancelFlag &cancel, QString *error) = 0;
};

// Everything a job needs, copied in the main thread (the worker reads no widget and no setting).
struct Request {
    QString text;
    QString from = QStringLiteral("auto");   // a language code, or "auto": the language the text is in is detected
    QString to = QStringLiteral("en");       // the language of the output (Proofread works in `from`)
    QString taskChoice = QStringLiteral("auto");   // "proofread", "translate", or "auto": proofreading when the text is in `to`
    Task task = Task::Proofread;             // resolved by resolveRequest()
    QString style = QStringLiteral("correct");   // translating: "correct" (close to the text) or "meaning" (free, natural)
    QString tone = QStringLiteral("novel");      // "formal", "informal" or "novel"
    Rules rules;
    int beam = 4;
    int threads = 0;
    ModelFiles model;
    QString modelTitle;
    // 2.1: the model for proofreading, when `model` only translates (Hy-MT3): resolveRequest puts it into `model` for a text that
    // is proofread; an empty id: none is downloaded
    ModelFiles proofModel;
    QString proofTitle;
    QHash<QString, QString> dictionaries;        // language code -> the dictionary file (downloaded ones)
    EngineInterface *engine = nullptr;
    // 2.1, the context option, for a model that takes it (Hy-MT3): each part of the text goes to it with the text around it, the
    // parts beside it and, at the start and the end, what stands around the whole text in the editor
    bool context = true;
    Around around;
    QString slot = QStringLiteral("main");       // the one slot: one model is in use at a time
    QStringList notes;                           // notes the panel adds to the result (a rule could not be applied ...)
    std::shared_ptr<ResultCache> cache;          // the panel's kept results (none: every sentence goes to the model)
    // 2.1: DeepL translates (the writer switched it on). Nothing goes to it unless `send`: the writer pressed Translate for exactly this
    // text. Proofreading stays with the model on this computer.
    bool online = false;
    bool send = false;
    std::shared_ptr<OnlineTranslator> translator;   // with `send` only
    QString localProblem;                        // why the model on this computer cannot be loaded (for a text to proofread)
};

// One sentence (or a few) of the text: what the writer wrote, what the model got, what it wrote.
struct Unit {
    QString original;
    QString modelInput;
    QString asked;                 // what the model is asked, when that is more than modelInput (Hy-MT3: askTranslation)
    QString begin;                 // ... and what its answer begins with: the translation of the lines before this one
    QString raw;
    QString flag;                  // why the original was kept
    QList<Segment> segments;       // proofreading: the changes word by word; translating: one segment
};

// A word class of a word with what the dictionaries have for it.
struct WordClass {
    QString pos;                   // "noun", "verb", "adjective", "adverb", ...
    QString gender;                // "m", "f", "n" (nouns of some languages)
    QStringList meanings;          // the most likely first
    QStringList similar;           // the most used first
    QStringList related;           // WordNet's related forms, broader and narrower words; a dictionary's own relations
};
struct WordInfo {
    QString lang, word;
    bool known = true;             // the dictionary (or WordNet) has the word
    QStringList spelling;          // English: when it is not a word, what it may have meant
    QString note;                  // what the writer should know (the dictionary is not downloaded ...)
    QList<WordClass> classes;
};

// What a run gives back.
struct Outcome {
    bool ok = false;
    bool cancelled = false;
    QString error;
    // a text of more than one word
    Plan plan;
    QList<Unit> units;
    // a single word
    bool single = false;
    QString main;                  // the top output of a single word
    WordInfo info;                 // the lists under it
    QStringList notes;
    double seconds = 0;
    Request request;               // what it was made for (the panel keeps it for Translate back and other words)
    int sentToModel = 0;
    bool withAround = false;       // 2.1: the text around it in the editor went along
    bool held = false;             // 2.1: a text for DeepL that waits for the writer to press Translate; nothing was sent
    bool online = false;           // 2.1: DeepL translated it
    int characters = 0;            // held: how many characters would go to DeepL; online: how many went (DeepL counts them)
};

// progress(text, done, total): the status line and the bar of the Explanation pane (total 0: no bar steps)
using Report = std::function<void(const QString &, int, int)>;

// What the model is told for a request (public for the checks).
QString systemPrompt(const Request &r);
QStringList promptExamples(const Request &r);
// 2.1: Hy-MT3 takes no system message: what it is asked for a text, in the words of its makers' description (its style from the
// request's style and tone).
QString askTranslation(const Request &r, const QString &text);
QString askWord(const Request &r, const QString &word);
// The context option (Hy-MT3): the text goes to the model as lines, one for each unit, between the lines around it. The answer begins
// with what the lines before were translated to, so the model goes on in the same words ("Er", when the letter became "der Brief"),
// and it ends after the lines that were asked for.
// The first line that goes along before `line`: at most `maxWords` words, but always the one right before it.
int firstBeside(const QStringList &lines, int line, int maxWords = 40);
// The line behind the last one that goes along from `line` on: at most `maxWords` words, but always the first one.
int endBeside(const QStringList &lines, int line, int maxWords = 15);
// An answer line can be the translation of the line (else the model joined or cut lines, and each is asked for on its own).
bool lineFits(const QString &line, const QString &answer);
// The one sentence the models are shown, in each language (examples of the work).
QString exampleSentence(const QString &lang);

// Settles one sentence from what the model wrote: the checks that keep the writer's sentence when the model went too far
// (proofreading, when `check`), the rules, the writer's quotation marks, and the word-by-word changes. Returns true when the
// writer's sentence was kept.
bool settleUnit(Unit &u, const QString &raw, const Request &r, bool check, QStringList *notes);

// A text of two words or more, or one word, as the request says. Loads the model when it is not loaded (the report says so),
// runs, and applies the rules. Never throws.
Outcome runRequest(const Request &r, const CancelFlag &cancel, const Report &report);

// The meanings, similar and related words of a word in a language (no model).
WordInfo describeWord(const QString &lang, const QString &word, const QHash<QString, QString> &dictionaries);
// The words of a similar meaning for the input's click: by class, the most used first (no model).
QList<WordClass> similarFor(const QString &lang, const QString &word, const QHash<QString, QString> &dictionaries);

// Other words for the word number `word` (counted at spaces) of `current`, what the output says for the unit now.
struct AltOutcome {
    bool ok = false;
    bool cancelled = false;
    QString error;
    QList<Alternative> alternatives;
};
AltOutcome runAlternatives(const Request &r, const Unit &unit, const QString &current, int word, const CancelFlag &cancel,
                           const Report &report);

// Makes the model ready (loads it unless it is the loaded one), saying so; false with *error (also when cancelled while it
// was loading: *cancelledOut).
bool prepareModel(const Request &r, const CancelFlag &cancel, const Report &report, QString *error);

// The request with `from` and `task` settled: the detected language of the text, and for "auto" proofreading when it is the
// output language, else translating (translating into the language the text is in is proofreading, with a note).
Request resolveRequest(const Request &r);

// The language the text is in: `from` of the request when it is not "auto"; else the detected one (a single word also asks
// the downloaded dictionaries).
QString resolveLanguage(const QString &setting, const QString &text, const QHash<QString, QString> &dictionaries);

} // namespace tp
