#include "Work.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace tp {

namespace {

QString tr(const char *text)
{
    // (the context the translation file has these texts under; "tp::Work", used up to 2.0, left all of them in English)
    return QCoreApplication::translate("tp", text);
}

// The sentence the models are shown, in each language (plain quotes; no dash: the rule "no em-dashes" bans one).
const QHash<QString, QString> &exampleSentences()
{
    static const QHash<QString, QString> h = {
        {QStringLiteral("en"), QStringLiteral("\"Are you coming?\" she asked. He shook his head and looked away.")},
        {QStringLiteral("de"), QStringLiteral("\"Kommst du mit?\", fragte sie. Er schüttelte den Kopf und sah weg.")},
    };
    return h;
}

// One text with errors and the text as it should be, in each language (texts of our own; the model gets plain quotes).
struct ProofExample {
    const char *wrong;
    const char *right;
};
const QHash<QString, ProofExample> &proofExamples()
{
    static const QHash<QString, ProofExample> h = {
        {QStringLiteral("en"), {"Their was no answer, so she knocked again and waited for there reply.",
                                "There was no answer, so she knocked again and waited for their reply."}},
        {QStringLiteral("de"), {"Das ist das Haus, dass er letztes Jahr gekauft hat, und wir haben dort gearbeited.",
                                "Das ist das Haus, das er letztes Jahr gekauft hat, und wir haben dort gearbeitet."}},
    };
    return h;
}

QString englishName(const QString &code)
{
    for (const Language &l : languages())
        if (l.code == code)
            return l.english;   // the prompt is in English whatever language the program speaks
    return code;
}

QString targetName(const QString &code)
{
    return code == QLatin1String("en") ? QStringLiteral("American English") : englishName(code);
}

QString toneForTranslation(const QString &tone)
{
    if (tone == QLatin1String("formal"))
        return QStringLiteral("Use a formal register.");
    if (tone == QLatin1String("informal"))
        return QStringLiteral("Use an informal, everyday register.");
    return QStringLiteral("Use the register of literary prose, as in a novel: keep the author's voice.");
}

QString toneForProofreading(const QString &tone)
{
    if (tone == QLatin1String("formal"))
        return QStringLiteral("Hold the text to the standard of formal written language.");
    if (tone == QLatin1String("informal"))
        return QStringLiteral("The text is informal: leave colloquial words, contractions, slang and sentence fragments alone.");
    return QStringLiteral("The text is fiction: keep the author's voice, and keep dialogue as written, including dialect, slang "
                          "and sentence fragments in speech.");
}

// 2.1: this model only translates and is asked in words of its own (askTranslation)
bool onlyTranslates(const ModelFiles &m)
{
    return m.prompt == QLatin1String("hy-mt");
}

bool wordsOnly(const QString &text, QString *word)
{
    return isSingleWord(text.trimmed(), word);
}

} // namespace

QString exampleSentence(const QString &lang)
{
    return exampleSentences().value(lang);
}

QString systemPrompt(const Request &r)
{
    if (r.task == Task::Translate) {
        QString p = QStringLiteral("You are a professional literary translator. Translate the user's text from %1 into %2. ")
                        .arg(englishName(r.from), targetName(r.to));
        p += r.style == QLatin1String("meaning")
                 ? QStringLiteral("Translate by meaning: give the sense in free, natural %1; the wording and the sentence structure may "
                                  "differ from the original. ").arg(targetName(r.to))
                 : QStringLiteral("Stay close to the text: follow its wording and sentence structure as far as %1 allows. ")
                       .arg(targetName(r.to));
        p += toneForTranslation(r.tone);
        p += QStringLiteral(" Keep the meaning, tense and paragraph breaks, and keep dialogue as dialogue with the same quotation "
                            "marks. Do not add, explain or leave out anything. Answer with the translation only.");
        return p;
    }
    QString p = QStringLiteral("You are a careful proofreader of %1 text. Correct only clear errors of spelling, grammar and "
                               "punctuation%2. Do not change the meaning. Keep the author's words, style and sentence structure. ")
                    .arg(targetName(r.from), r.from == QLatin1String("en") ? QStringLiteral(", in American English") : QString());
    p += toneForProofreading(r.tone);
    p += QStringLiteral(" Do not add, move or remove quotation marks. Do not rephrase, explain or comment. If there is nothing to "
                        "correct, repeat the text unchanged. Answer with the text only.");
    return p;
}

// The forms are the ones its makers describe for Hy-MT3 (the model card of tencent/Hy-MT3-7B); the words for the style are ours.
QString askTranslation(const Request &r, const QString &text)
{
    const QString how = QStringLiteral("ranslate the following text into %1. ").arg(targetName(r.to));
    // Correct in the tone of a novel, the helper's settings at the start, is what the model does by itself: a style named to it makes
    // it choose rarer words ("It was weary" for "Es war müde"), so only another style or tone is named
    if (r.style != QLatin1String("meaning") && r.tone != QLatin1String("formal") && r.tone != QLatin1String("informal"))
        return QLatin1Char('T') + how
               + QStringLiteral("Note that you should **only output the translated result without any additional explanation**:\n\n") + text;
    const QString manner = (r.tone == QLatin1String("formal")     ? QStringLiteral("formal")
                            : r.tone == QLatin1String("informal") ? QStringLiteral("informal, everyday language")
                                                                  : QStringLiteral("literary prose, as in a novel"))
                           + (r.style == QLatin1String("meaning") ? QStringLiteral(", free and natural")
                                                                  : QStringLiteral(", close to the wording of the original"));
    return QStringLiteral("Please t") + how
           + QStringLiteral("Note that the translation style must strictly conform to [**%1**]:\n\n").arg(manner) + text;
}

// (the language of a single word is named: "lief" alone was taken for the English "love")
QString askWord(const Request &r, const QString &word)
{
    return QStringLiteral("Translate the following %1 word into %2. Note that you should **only output the translated word without any "
                          "additional explanation**:\n\n%3").arg(englishName(r.from), englishName(r.to), word);
}

namespace {

int wordCount(const QString &s)
{
    static const QRegularExpression space(QStringLiteral("\\s+"));
    return int(s.split(space, Qt::SkipEmptyParts).size());
}

} // namespace

int firstBeside(const QStringList &lines, int line, int maxWords)
{
    int from = line, words = 0;
    while (from > 0) {
        words += wordCount(lines.at(from - 1));
        if (words > maxWords && from < line)
            break;
        --from;
    }
    return from;
}

int endBeside(const QStringList &lines, int line, int maxWords)
{
    int end = line, words = 0;
    while (end < lines.size()) {
        words += wordCount(lines.at(end));
        if (words > maxWords && end > line)
            break;
        ++end;
    }
    return end;
}

bool lineFits(const QString &line, const QString &answer)
{
    const int in = wordCount(line), out = wordCount(answer);
    return out > 0 && out <= 3 * in + 8 && in <= 4 * out + 8;
}

QStringList promptExamples(const Request &r)
{
    if (r.task == Task::Translate) {
        const QString from = exampleSentence(r.from), to = exampleSentence(r.to);
        if (from.isEmpty() || to.isEmpty() || r.from == r.to)
            return {};
        return {from, to};
    }
    QStringList out;
    const auto it = proofExamples().constFind(r.from);
    if (it != proofExamples().constEnd())
        out << QString::fromUtf8(it->wrong) << QString::fromUtf8(it->right);
    // a sentence that is right stays as it is, and dialogue is left alone
    const QString sentence = exampleSentence(r.from);
    if (!sentence.isEmpty())
        out << sentence << sentence;
    return out;
}

QString resolveLanguage(const QString &setting, const QString &text, const QHash<QString, QString> &dictionaries)
{
    ensureEnglishData();
    if (isLanguage(setting))
        return setting;
    QString word;
    int score = 0;
    const QString byWords = detectLanguageOf(text, &score);
    if (score > 0 || !wordsOnly(text, &word))
        return byWords;
    // a single word with no clue of its own: English by the word list, else a downloaded dictionary that knows it
    if (knownWord(word) || isWordNetEntry(word.toLower()))
        return QStringLiteral("en");
    for (const QString &code : languageCodes()) {
        if (code == QLatin1String("en") || !dictionaries.contains(code))
            continue;
        // a dictionary that was read only to look for this word is let go again when it does not know it (TRANSLATION-4)
        const bool wasLoaded = dictionaryLoaded(code);
        if (ensureDictionary(code, dictionaries.value(code)) && !lookupWord(code, word).isEmpty())
            return code;
        if (!wasLoaded)
            unloadDictionary(code);
    }
    return QStringLiteral("en");
}

Request resolveRequest(const Request &r)
{
    Request o = r;
    o.from = resolveLanguage(r.from, r.text, r.dictionaries);
    if (!isLanguage(o.to))
        o.to = QStringLiteral("en");
    if (r.taskChoice == QLatin1String("proofread")) {
        o.task = Task::Proofread;
    } else if (o.from == o.to) {
        o.task = Task::Proofread;
        if (r.taskChoice == QLatin1String("translate"))
            o.notes << tr("The text is in the output language already: it is proofread instead.");
    } else {
        o.task = Task::Translate;
    }
    // 2.1: a model that only translates leaves the proofreading to the other one (none: runRequest says so)
    if (o.task == Task::Proofread && onlyTranslates(o.model)) {
        o.model = o.proofModel;
        o.modelTitle = o.proofTitle;
    }
    if (o.task == Task::Proofread && o.online && o.send)
        o.notes = QStringList{tr("The text is proofread, which is done on this computer: nothing was sent to DeepL.")};
    o.online = o.online && o.task == Task::Translate;
    return o;
}

// ---------------------------------------------------------------- the model

bool prepareModel(const Request &r, const CancelFlag &cancel, const Report &report, QString *error)
{
    if (r.model.id.isEmpty()) {   // (2.1) the chosen model only translates (or DeepL does), and no other one is downloaded
        if (error)
            *error = tr("Proofreading needs Qwen3 1.7B or Qwen3 4B on this computer. Download one of them in "
                        "File > Options > Translation Helper.");
        return false;
    }
    if (!r.engine || !r.localProblem.isEmpty()) {
        if (error)
            *error = r.localProblem.isEmpty() ? tr("The engine cannot be used.") : r.localProblem;
        return false;
    }
    if (r.engine->loaded(r.slot) != r.model.id) {
        if (report)
            report(tr("Loading %1...").arg(r.modelTitle.isEmpty() ? r.model.id : r.modelTitle), 0, 0);
        if (!r.engine->load(r.slot, r.model, r.threads, error))
            return false;
    }
    if (cancel && cancel->load()) {
        if (error)
            error->clear();
        return false;   // stopped while the model was loading: it is loaded now and stays for the next job
    }
    return true;
}

// ---------------------------------------------------------------- dictionaries

namespace {

const QStringList &classOrder()
{
    static const QStringList order = {QStringLiteral("noun"), QStringLiteral("verb"), QStringLiteral("adjective"),
                                      QStringLiteral("adverb")};
    return order;
}

void addUnique(QStringList *list, const QString &w, const QString &except, int max)
{
    if (list->size() >= max || w.isEmpty() || w.compare(except, Qt::CaseInsensitive) == 0)
        return;
    for (const QString &x : std::as_const(*list))
        if (x.compare(w, Qt::CaseInsensitive) == 0)
            return;
    *list << w;
}

WordInfo describeEnglish(const QString &word)
{
    WordInfo info;
    info.lang = QStringLiteral("en");
    info.word = word;
    QString base;
    const QList<EnglishClass> meanings = englishMeanings(word, &base);
    const QList<Similar> similar = similarWords(word);
    const QList<Related> related = relatedWords(word);
    QStringList order = classOrder();
    for (const EnglishClass &c : meanings)
        if (!order.contains(c.pos))
            order << c.pos;
    for (const QString &pos : std::as_const(order)) {
        WordClass wc;
        wc.pos = pos;
        for (const EnglishClass &c : meanings)
            if (c.pos == pos)
                for (const QString &m : c.meanings)
                    addUnique(&wc.meanings, m, QString(), 6);
        for (const Similar &s : similar)
            if (s.pos == pos)
                for (const QString &w : s.words)
                    addUnique(&wc.similar, w, word, 12);
        for (const Related &rel : related)
            if (rel.pos == pos)
                for (const QString &w : rel.all())
                    addUnique(&wc.related, w, word, 14);
        if (!wc.meanings.isEmpty() || !wc.similar.isEmpty() || !wc.related.isEmpty())
            info.classes << wc;
    }
    info.known = !info.classes.isEmpty() || knownWord(word);
    if (!info.known)
        info.spelling = spellingSuggestions(word);
    return info;
}

WordInfo describeOther(const QString &lang, const QString &word, const QHash<QString, QString> &dictionaries)
{
    WordInfo info;
    info.lang = lang;
    info.word = word;
    const QString file = dictionaries.value(lang);
    if (file.isEmpty()) {
        info.note = tr("The %1 dictionary is not downloaded (File > Options > Translation Helper).").arg(languageName(lang));
        return info;
    }
    QString error;
    if (!ensureDictionary(lang, file, &error)) {
        info.note = tr("The %1 dictionary cannot be read: %2").arg(languageName(lang), error);
        return info;
    }
    const QList<DictEntry> entries = lookupWord(lang, word);
    if (entries.isEmpty()) {
        info.known = false;
        return info;
    }
    QStringList order;
    for (const DictEntry &e : entries)
        if (!order.contains(e.pos))
            order << e.pos;
    for (const QString &pos : std::as_const(order)) {
        WordClass wc;
        wc.pos = pos;
        QStringList english;
        for (const DictEntry &e : entries) {
            if (e.pos != pos)
                continue;
            if (wc.gender.isEmpty())
                wc.gender = e.gender;
            for (const DictMeaning &m : e.meanings) {
                const QString text = !m.definition.isEmpty() ? m.definition : m.english.join(QStringLiteral(", "));
                addUnique(&wc.meanings, text, QString(), 6);
                for (const QString &w : m.english)
                    if (!english.contains(w))
                        english << w;
            }
            if (e.viaForm)
                addUnique(&wc.related, e.headword, word, 14);
        }
        if (!english.isEmpty()) {
            for (const GermanReverse &rv : reverseLookup(lang, english, pos, 24)) {
                if (rv.pos != pos)
                    continue;
                bool isHeadword = false;
                for (const DictEntry &e : entries)
                    isHeadword = isHeadword || e.headword.compare(rv.headword, Qt::CaseInsensitive) == 0;
                if (!isHeadword || rv.rank > 0)
                    addUnique(&wc.similar, rv.headword, word, 12);
            }
        }
        info.classes << wc;
    }
    return info;
}

} // namespace

WordInfo describeWord(const QString &lang, const QString &word, const QHash<QString, QString> &dictionaries)
{
    if (word.trimmed().isEmpty())
        return WordInfo();
    ensureEnglishData();
    return lang == QLatin1String("en") ? describeEnglish(word) : describeOther(lang, word, dictionaries);
}

QList<WordClass> similarFor(const QString &lang, const QString &word, const QHash<QString, QString> &dictionaries)
{
    QList<WordClass> out;
    const WordInfo info = describeWord(lang, word, dictionaries);
    for (const WordClass &c : info.classes)
        if (!c.similar.isEmpty())
            out << c;
    return out;
}

// ---------------------------------------------------------------- a run

namespace {

// 2.1: the longest answer to a text of so many words, in pieces of the model's vocabulary: German has up to three to a word, and
// an answer that goes past this has lost its way
int piecesFor(const QString &text)
{
    return int(text.split(QLatin1Char(' '), Qt::SkipEmptyParts).size()) * 4 + 64;
}

RunOptions optionsFor(const Request &r)
{
    RunOptions o;
    if (onlyTranslates(r.model)) {   // (what it is told is in every text: askTranslation)
        o.batch = 1;
        o.banDashes = r.rules.noEmDash;
        o.banStars = !r.text.contains(QLatin1Char('*'));
        return o;
    }
    o.system = systemPrompt(r);
    o.examples = promptExamples(r);
    o.batch = 4;
    o.beam = r.beam;
    o.banDashes = r.rules.noEmDash;
    return o;
}

// The rules for the language the output is in: the English-only ones (American spelling) stay English-only, and the
// quotation marks are those of the language.
Rules rulesFor(const Request &r, const QString &outLang)
{
    Rules rules = r.rules;
    rules.american = rules.american && outLang == QLatin1String("en");
    rules.curlyQuotes = false;   // done by toLocalQuotes below
    return rules;
}

QString finishText(const QString &raw, const Request &r, const QString &outLang, const QString &original, bool proofread,
                   QStringList *notes)
{
    QString shown = afterModel(raw, rulesFor(r, outLang), notes);
    if (proofread)
        shown = keepDialogue(original, shown);
    if (r.rules.curlyQuotes && !(proofread && shown.contains(QRegularExpression(QStringLiteral("[„“”«»‚‘’]")))))
        shown = toLocalQuotes(toPlainQuotes(shown), outLang);
    return shown;
}

Outcome singleWord(const Request &r, const QString &word, const CancelFlag &cancel, const Report &report)
{
    Outcome out;
    out.request = r;
    out.single = true;
    QElapsedTimer clock;
    clock.start();
    QString lang = r.task == Task::Proofread ? r.from : r.to;
    QString main = word;
    if (r.online && !r.translator) {
        // 2.1: a word for DeepL that the writer has not sent: what the dictionaries on this computer have for it
        lang = r.from;
        out.held = true;
        out.characters = int(word.toUcs4().size());
    } else if (r.online) {
        if (report)
            report(tr("DeepL is translating..."), 0, 0);
        OnlineTranslator::Job job;
        job.texts = QStringList{word};
        job.from = r.from;
        job.to = r.to;
        job.tone = r.tone;
        QString error;
        const QString w = r.translator->translate(job, cancel, &error).value(0).trimmed();
        if (w.isEmpty()) {
            out.cancelled = cancel && cancel->load();
            out.error = out.cancelled || !error.isEmpty() ? error : tr("no result");
            return out;
        }
        main = w;
        out.online = true;
        out.characters = int(word.toUcs4().size());
    } else if (r.task == Task::Translate && (r.model.id.isEmpty() || !r.engine)) {
        // no model: the word itself, with what the dictionaries have for it in its own language
        lang = r.from;
        out.notes << tr("Translating needs the model: download it in File > Options > Translation Helper.");
    } else if (r.task == Task::Proofread) {
        if (r.from == QLatin1String("en")) {
            if (!knownWord(word) && !isWordNetEntry(word.toLower())) {
                const QStringList s = spellingSuggestions(word);
                if (!s.isEmpty())
                    main = s.first();
            }
        } else if (r.dictionaries.contains(r.from) && ensureDictionary(r.from, r.dictionaries.value(r.from))
                   && lookupWord(r.from, word).isEmpty() && !r.model.id.isEmpty() && r.engine) {
            // a word the dictionary does not know: the model may know what was meant
            QString error;
            if (!prepareModel(r, cancel, report, &error)) {
                out.cancelled = cancel && cancel->load();
                out.error = error;
                return out;
            }
            Request sub = r;
            RunOptions o;
            o.system = QStringLiteral("You are a careful proofreader of %1 text. The user gives one word. If it is misspelled, answer "
                                      "with the word spelled correctly; otherwise repeat it. Answer with the word only.")
                           .arg(targetName(r.from));
            o.batch = 1;
            o.banDashes = true;
            o.cacheSystem = false;   // used once: its state is not kept (TRANSLATION-14)
            o.cancel = cancel.get();
            if (report)
                report(tr("Working..."), 0, 1);
            const QStringList res = r.engine->run(r.slot, {word}, o, nullptr, &error);
            const QString w = res.value(0).trimmed();
            if (!w.isEmpty() && !w.contains(QLatin1Char(' ')))
                main = w;
        }
    } else {
        QString error;
        if (!prepareModel(r, cancel, report, &error)) {
            out.cancelled = cancel && cancel->load();
            out.error = error;
            return out;
        }
        RunOptions o;
        const bool plain = onlyTranslates(r.model);
        o.system = QStringLiteral("You translate single words from %1 into %2. The user gives one word; answer with its best "
                                  "translation as one word in the same word class (the dictionary form), without explanation.")
                       .arg(englishName(r.from), targetName(r.to));
        const QString from = exampleSentence(r.from);
        static const QHash<QString, QString> house = {
            {QStringLiteral("en"), QStringLiteral("house")},    {QStringLiteral("de"), QStringLiteral("Haus")}};
        Q_UNUSED(from)
        if (r.from != r.to)
            o.examples = {house.value(r.from), house.value(r.to)};
        o.batch = 1;
        o.banDashes = true;
        o.cacheSystem = false;   // (TRANSLATION-14)
        o.cancel = cancel.get();
        if (report)
            report(tr("Working..."), 0, 1);
        o.maxPieces = plain ? 32 : 0;
        const QStringList res = r.engine->run(r.slot, {plain ? askWord(r, word) : word}, o, nullptr, &error);
        if (cancel && cancel->load()) {
            out.cancelled = true;
            return out;
        }
        if (!error.isEmpty()) {
            out.error = error;
            return out;
        }
        QString w = res.value(0).trimmed();
        while (!w.isEmpty() && (w.endsWith(QLatin1Char('.')) || w.endsWith(QLatin1Char('"'))))
            w.chop(1);
        if (!w.isEmpty())
            main = w;
    }
    if (cancel && cancel->load()) {
        out.cancelled = true;
        return out;
    }
    if (report)
        report(tr("Looking the word up..."), 0, 0);
    out.main = main;
    out.info = describeWord(lang, main, r.dictionaries);
    if (main != word && r.task == Task::Proofread)
        out.notes << tr("%1 is not a word; %2 may be what you meant.").arg(word, main);
    out.ok = true;
    out.seconds = clock.elapsed() / 1000.0;
    return out;
}

} // namespace

bool settleUnit(Unit &u, const QString &raw, const Request &r, bool check, QStringList *notes)
{
    const bool proofread = r.task == Task::Proofread;
    const QString outLang = proofread ? r.from : r.to;
    bool kept = false;
    u.raw = raw;
    u.flag.clear();
    if (proofread && check) {
        if (changedTooMuch(u.modelInput, raw)) {
            u.flag = tr("The model rewrote this sentence too much; your sentence was kept. (It wrote: %1)").arg(raw);
            u.raw = u.modelInput;
            kept = true;
        } else if (newDoubledWord(u.modelInput, raw)) {
            u.flag = tr("The model repeated a word; your sentence was kept. (It wrote: %1)").arg(raw);
            u.raw = u.modelInput;
            kept = true;
        }
    }
    const QString shown = finishText(u.raw, r, outLang, u.original, proofread, notes);
    u.segments.clear();
    if (proofread) {
        u.segments = compareWords(u.original, shown);
    } else {
        Segment s;
        s.before = s.after = words(tidyPunctuation(shown));
        u.segments = {s};
    }
    return kept;
}

QHash<QString, QString> ResultCache::entries(const QString &key)
{
    QMutexLocker l(&m_mutex);
    if (m_key != key) {
        m_key = key;
        m_raw.clear();
    }
    return m_raw;
}

void ResultCache::add(const QString &key, const QString &modelInput, const QString &raw)
{
    QMutexLocker l(&m_mutex);
    if (m_key == key && m_raw.size() < kMost)
        m_raw.insert(modelInput, raw);
}

// everything that decides what the model writes for a sentence
static QString cacheKeyOf(const Request &r, const RunOptions &o)
{
    return QStringList{r.model.id, r.model.dir, r.from, r.to, QString::number(int(r.task)), r.style, r.tone, QString::number(o.beam),
                       QString::number(int(o.banDashes)), o.prefix, o.system, o.examples.join(QChar(0x1e))}
        .join(QChar(0x1f));
}

namespace {

// 2.1: the units for a model that only translates (Hy-MT3), with the context option between the lines around them (Work.h,
// firstBeside): what the model wrote for each unit; empty: stopped before it. Lines that stand together go together, up to
// kTogether words, which costs no more time than one by one without anything around them.
QStringList translateLines(const Request &r, RunOptions o, Outcome *out, const CancelFlag &cancel, const Report &report, QString *error)
{
    constexpr int kTogether = 60;
    auto stopped = [&cancel] { return cancel && cancel->load(); };
    const Around around = r.context ? r.around : Around();
    QStringList lines = toPlainQuotes(around.before).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const int first = int(lines.size()), total = int(out->units.size()), end = first + total;
    for (const Unit &u : std::as_const(out->units))
        lines << u.modelInput;
    lines += toPlainQuotes(around.after).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    out->withAround = lines.size() > total;
    auto from = [&](int line) { return r.context ? firstBeside(lines, line) : line; };
    auto to = [&](int line) { return r.context ? endBeside(lines, line) : line; };

    // what the last run wrote for a line stays while the line and those before it stay (a line that follows does not count: who types
    // on at the end does not make the model work on the earlier ones again)
    const QString cacheKey = r.cache ? cacheKeyOf(r, o) : QString();
    const QHash<QString, QString> kept = r.cache ? r.cache->entries(cacheKey) : QHash<QString, QString>();
    auto keyOf = [&](int line) {
        const int a = from(line);
        QString key = lines.mid(a, line - a + 1).join(QLatin1Char('\n'));
        if (a == line && end == 1 && end < lines.size())   // (a text with nothing before it: what follows it is all there is)
            key += QChar(0x1e) + lines.mid(end).join(QLatin1Char('\n'));
        return key;
    };
    QStringList done;
    for (int i = 0; i < end; ++i)
        done << kept.value(keyOf(i));
    QList<bool> wanted(end, false);
    for (int i = end - 1; i >= 0; --i) {
        wanted[i] = done.at(i).isEmpty() && (i >= first || wanted.at(i));
        for (int k = wanted.at(i) ? from(i) : i; k < i; ++k)
            wanted[k] = wanted.at(k) || done.at(k).isEmpty();
    }
    int ready = 0;
    for (int i = first; i < end; ++i)
        ready += wanted.at(i) ? 0 : 1;
    out->sentToModel = total - ready;
    auto tell = [&] {
        if (report)
            report(tr("Working: %1 of %2 sentences...").arg(ready).arg(total), ready, total);
    };
    // (a line before it that has no translation, after a stop, ends what goes along)
    auto start = [&](int line) {
        int a = line;
        while (a > from(line) && !done.at(a - 1).isEmpty())
            --a;
        return a;
    };
    auto begin = [&](int line) {
        QString text;
        for (int k = start(line); k < line; ++k)
            text += done.at(k) + QLatin1Char('\n');
        return text;
    };
    auto ask = [&](const QString &text) {
        QStringList answer;
        for (const QString &l : r.engine->run(r.slot, {askTranslation(r, text)}, o, nullptr, error).value(0).split(QLatin1Char('\n')))
            if (!l.trimmed().isEmpty())
                answer << l.trimmed();
        return answer;
    };

    if (ready < total && !prepareModel(r, cancel, report, error))
        return done.mid(first);
    if (ready < total)
        tell();
    int alone = 0;   // the lines before this one are asked for one by one
    for (int i = 0; i < end && ready < total;) {
        if (!wanted.at(i)) {
            ++i;
            continue;
        }
        int next = i + 1, words = wordCount(lines.at(i));
        while (r.context && i >= alone && next < end && wanted.at(next) && words + wordCount(lines.at(next)) <= kTogether)
            words += wordCount(lines.at(next++));
        o.begin = begin(i);
        o.lines = next - i;
        o.maxPieces = 0;
        for (int k = i; k < next; ++k)
            o.maxPieces += piecesFor(lines.at(k));
        QStringList answer = ask(lines.mid(start(i), to(next) - start(i)).join(QLatin1Char('\n')));
        if (!error->isEmpty() || stopped())
            break;
        bool fits = answer.size() == next - i;
        for (int k = 0; fits && k < answer.size(); ++k)
            fits = lineFits(lines.at(i + k), answer.at(k));
        if (!fits && next - i > 1) {   // lines joined or cut: each of them on its own place, one after the other
            alone = next;
            continue;
        }
        if (!fits && r.context) {      // (one line, and an answer that cannot be its translation: without anything around it)
            o.begin.clear();
            answer = ask(lines.at(i));
            if (!error->isEmpty() || stopped())
                break;
        }
        for (int k = i; k < next; ++k) {
            done[k] = answer.value(k - i);
            wanted[k] = false;
            if (k >= first)
                ++ready;
            if (r.cache && !done.at(k).isEmpty())
                r.cache->add(cacheKey, keyOf(k), done.at(k));
        }
        i = next;
        tell();
    }
    // other words for a word of the result are asked for in the same place
    for (int i = first; i < end; ++i) {
        Unit &u = out->units[i - first];
        u.asked = askTranslation(r, lines.mid(start(i), to(i + 1) - start(i)).join(QLatin1Char('\n')));
        u.begin = begin(i);
    }
    return done.mid(first);
}

// 2.1: the paragraphs that go to DeepL, with the context option with the text around them: what it wrote for each; empty: not sent (a
// stop, an error). A paragraph that was sent before, and the one before it, are kept: they do not go again.
QStringList translateOnline(const Request &r, Outcome *out, const CancelFlag &cancel, const Report &report, QString *error)
{
    // (DeepL takes 128 KiB in a request: the texts, the same texts in the context and the text around them, in UTF-8)
    constexpr int kTexts = 40, kCharacters = 16000, kBefore = 3000, kAfter = 1500;
    const int total = int(out->units.size());
    QStringList inputs, done;
    for (const Unit &u : std::as_const(out->units))
        inputs << u.modelInput;
    const Around around = r.context ? r.around : Around();
    const QString before = toPlainQuotes(around.before), after = toPlainQuotes(around.after);
    const QString cacheKey = QStringList{QStringLiteral("deepl"), r.from, r.to, r.tone, QString::number(int(r.context))}.join(QChar(0x1f));
    const QHash<QString, QString> kept = r.cache ? r.cache->entries(cacheKey) : QHash<QString, QString>();
    auto keyOf = [&](int i) { return (r.context ? (i > 0 ? inputs.at(i - 1) : before) + QLatin1Char('\n') : QString()) + inputs.at(i); };
    int ready = 0;
    for (int i = 0; i < total; ++i) {
        done << kept.value(keyOf(i));
        ready += done.last().isEmpty() ? 0 : 1;
    }
    out->sentToModel = total - ready;
    for (int i = 0; i < total && !(cancel && cancel->load());) {
        if (!done.at(i).isEmpty()) {
            ++i;
            continue;
        }
        if (report)
            report(tr("DeepL is translating..."), ready, total);
        OnlineTranslator::Job job;
        job.from = r.from;
        job.to = r.to;
        job.tone = r.tone;
        QList<int> at;
        int size = 0, end = i;
        for (; end < total && at.size() < kTexts; ++end) {
            if (!done.at(end).isEmpty())
                continue;
            if (!at.isEmpty() && size + inputs.at(end).size() > kCharacters)
                break;
            size += int(inputs.at(end).size());
            job.texts << inputs.at(end);
            at << end;
        }
        if (r.context) {
            const QString lead = (before.isEmpty() ? QString() : before + QLatin1Char('\n')) + inputs.mid(0, i).join(QLatin1Char('\n'));
            const QString rest = inputs.mid(end).join(QLatin1Char('\n')) + (after.isEmpty() ? QString() : QLatin1Char('\n') + after);
            job.context = (lead.right(kBefore) + QLatin1Char('\n') + inputs.mid(i, end - i).join(QLatin1Char('\n')).left(2 * kCharacters)
                           + QLatin1Char('\n') + rest.left(kAfter)).trimmed();
            if (job.context == job.texts.join(QLatin1Char('\n')) && job.texts.size() == 1)
                job.context.clear();   // (the text alone)
        }
        const QStringList results = r.translator->translate(job, cancel, error);
        if (results.size() != at.size())
            break;
        for (int k = 0; k < at.size(); ++k) {
            const QString t = results.at(k).simplified();
            if (t.isEmpty())
                *error = tr("no result");
            done[at.at(k)] = t;
            out->characters += int(job.texts.at(k).toUcs4().size());
            ++ready;
            if (r.cache && !t.isEmpty())
                r.cache->add(cacheKey, keyOf(at.at(k)), t);
        }
        i = end;
        if (!error->isEmpty())
            break;
        if (report)
            report(tr("DeepL is translating..."), ready, total);
    }
    out->withAround = r.context && !(before.isEmpty() && after.isEmpty());
    return done;
}

} // namespace

Outcome runRequest(const Request &request, const CancelFlag &cancel, const Report &report)
{
    const Request r = resolveRequest(request);
    Outcome out;
    out.request = r;
    out.request.cache.reset(); // (what the panel keeps of the run holds no results of earlier ones)
    out.request.translator.reset(); // (nor DeepL's key)
    out.notes = r.notes;
    QString word;
    if (wordsOnly(r.text, &word))
        return singleWord(r, word, cancel, report);

    QElapsedTimer clock;
    clock.start();
    QString error;
    const bool proofread = r.task == Task::Proofread;
    const QString outLang = proofread ? r.from : r.to;
    const Rules rules = rulesFor(r, outLang);
    // (2.1) DeepL gets whole paragraphs: it cuts them into sentences by itself
    out.plan = makePlan(r.text, !proofread, r.online ? 1500 : 60);
    if (r.online && !r.translator) {   // the text waits for the writer
        out.held = true;
        for (const QString &u : std::as_const(out.plan.units))
            out.characters += int(u.toUcs4().size());
        out.ok = true;
        return out;
    }
    int dashes = 0;
    for (const QString &u : std::as_const(out.plan.units)) {
        Unit unit;
        unit.original = u;
        int n = 0;
        unit.modelInput = toPlainQuotes(beforeModel(u, rules, &n));
        dashes += n;
        out.units << unit;
    }
    if (dashes)
        out.notes << (dashes == 1 ? tr("1 dash replaced by a comma (rule: no em-dashes).")
                                  : tr("%1 dashes replaced (rule: no em-dashes).").arg(dashes));
    RunOptions o = optionsFor(r);
    o.cancel = cancel.get();
    QStringList raws;
    if (r.online) {
        raws = translateOnline(r, &out, cancel, report, &error);
        out.online = true;
        if (error.isEmpty() && std::all_of(raws.cbegin(), raws.cend(), [](const QString &s) { return s.isEmpty(); })) {
            out.cancelled = cancel && cancel->load();
            out.error = out.cancelled ? QString() : tr("no result");
            return out;
        }
    } else if (onlyTranslates(r.model)) {
        raws = translateLines(r, o, &out, cancel, report, &error);
    } else {
        // item 200: the sentences that did not change since the last run keep what the model wrote for them then
        const QString cacheKey = r.cache ? cacheKeyOf(r, o) : QString();
        const QHash<QString, QString> kept = r.cache ? r.cache->entries(cacheKey) : QHash<QString, QString>();
        QStringList texts;
        QList<int> at; // which sentence each text for the model is
        for (int i = 0; i < out.units.size(); ++i) {
            const QString in = out.units.at(i).modelInput;
            raws << kept.value(in);
            if (raws.last().isEmpty()) {
                texts << in;
                at << i;
            }
        }
        const int total = int(out.units.size()), before = total - int(texts.size());
        if (!texts.isEmpty()) {
            if (!prepareModel(r, cancel, report, &error)) {
                out.cancelled = cancel && cancel->load();
                out.error = error;
                return out;
            }
            if (report)
                report(tr("Working: %1 of %2 sentences...").arg(before).arg(total), before, total);
            const QStringList results = r.engine->run(
                r.slot, texts, o,
                [&](int done, int) {
                    if (report)
                        report(tr("Working: %1 of %2 sentences...").arg(before + done).arg(total), before + done, total);
                    return !(cancel && cancel->load());
                },
                &error);
            if (results.size() == texts.size() || (cancel && cancel->load()))
                for (int i = 0; i < int(qMin(results.size(), texts.size())); ++i) {
                    raws[at.at(i)] = results.at(i);
                    // (a sentence that a stop cut off is not kept)
                    if (r.cache && error.isEmpty() && !results.at(i).isEmpty() && !(cancel && cancel->load()))
                        r.cache->add(cacheKey, texts.at(i), results.at(i));
                }
            else if (error.isEmpty())
                error = tr("no result");
        }
        out.sentToModel = int(texts.size());
    }
    out.seconds = clock.elapsed() / 1000.0;
    out.cancelled = cancel && cancel->load();
    if (!error.isEmpty()) {
        out.error = error;
        return out;
    }
    int asWritten = 0;
    for (int i = 0; i < out.units.size(); ++i) {
        QString raw = raws.at(i);
        if (raw.isEmpty())   // stopped before this sentence
            raw = out.units.at(i).modelInput;
        if (settleUnit(out.units[i], raw, r, true, &out.notes))
            ++asWritten;
    }
    if (asWritten)
        out.notes << (asWritten == 1 ? tr("1 sentence kept as you wrote it: the model's version did not look right (point at the "
                                     "sentence to see what it wrote).")
                                : tr("%1 sentences kept as you wrote them: the model's versions did not look right (point at a "
                                     "sentence to see what it wrote).").arg(asWritten));
    out.ok = true;
    return out;
}

AltOutcome runAlternatives(const Request &r, const Unit &unit, const QString &current, int word, const CancelFlag &cancel,
                           const Report &report)
{
    AltOutcome out;
    QString error;
    if (!prepareModel(r, cancel, report, &error)) {
        out.cancelled = cancel && cancel->load();
        out.error = error;
        return out;
    }
    if (report)
        report(tr("Looking for other words..."), 0, 0);
    RunOptions o = optionsFor(r);
    o.cacheSystem = false;   // used once for this word (TRANSLATION-14)
    o.cancel = cancel.get();
    const QString source = unit.asked.isEmpty() ? unit.modelInput : unit.asked;
    if (onlyTranslates(r.model)) {
        o.maxPieces = piecesFor(current);
        o.begin = unit.begin;
        o.lines = 1;
    }
    out.alternatives = r.engine->alternatives(r.slot, source, current, word, o, 7, &error);
    out.cancelled = cancel && cancel->load();
    out.error = error;
    out.ok = error.isEmpty() && !out.cancelled;
    return out;
}

} // namespace tp
