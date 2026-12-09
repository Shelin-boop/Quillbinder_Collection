#include "Work.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSet>

namespace tp {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("tp::Work", text);
}

// The sentence the models are shown, in the eleven languages (plain quotes; no dash: the rule "no em-dashes" bans one).
const QHash<QString, QString> &exampleSentences()
{
    static const QHash<QString, QString> h = {
        {QStringLiteral("en"), QStringLiteral("\"Are you coming?\" she asked. He shook his head and looked away.")},
        {QStringLiteral("de"), QStringLiteral("\"Kommst du mit?\", fragte sie. Er schüttelte den Kopf und sah weg.")},
        {QStringLiteral("es"), QStringLiteral("\"¿Vienes?\", preguntó ella. Él negó con la cabeza y apartó la mirada.")},
        {QStringLiteral("fr"), QStringLiteral("\"Tu viens ?\", demanda-t-elle. Il secoua la tête et détourna le regard.")},
        {QStringLiteral("pt"), QStringLiteral("\"Você vem?\", perguntou ela. Ele balançou a cabeça e desviou o olhar.")},
        {QStringLiteral("it"), QStringLiteral("\"Vieni?\", chiese lei. Lui scosse la testa e distolse lo sguardo.")},
        {QStringLiteral("ru"), QStringLiteral("\"Ты идёшь?\" спросила она. Он покачал головой и отвёл взгляд.")},
        {QStringLiteral("id"), QStringLiteral("\"Kamu ikut?\" tanyanya. Dia menggelengkan kepala dan memalingkan muka.")},
        {QStringLiteral("tr"), QStringLiteral("\"Geliyor musun?\" diye sordu kadın. Adam başını salladı ve gözlerini kaçırdı.")},
        {QStringLiteral("pl"), QStringLiteral("\"Idziesz z nami?\", zapytała. Pokręcił głową i odwrócił wzrok.")},
        {QStringLiteral("nl"), QStringLiteral("\"Kom je mee?\", vroeg ze. Hij schudde zijn hoofd en keek weg.")},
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
        {QStringLiteral("es"), {"Ayer fuimos al mercado y compramos fruta, pero no habia nada de pescdo.",
                                "Ayer fuimos al mercado y compramos fruta, pero no había nada de pescado."}},
        {QStringLiteral("fr"), {"Elle a manger une pomme et il à regardé par la fenêtre.",
                                "Elle a mangé une pomme et il a regardé par la fenêtre."}},
        {QStringLiteral("pt"), {"Ontem nós fomos ao mercado e compramos frutas, mas nao havia peixe.",
                                "Ontem nós fomos ao mercado e compramos frutas, mas não havia peixe."}},
        {QStringLiteral("it"), {"Ieri siamo andati al mercato e abbiamo comprato della frutta, ma non cera pesce.",
                                "Ieri siamo andati al mercato e abbiamo comprato della frutta, ma non c'era pesce."}},
        {QStringLiteral("ru"), {"Вчера мы пошли на рынок и купили фрукты, но рыбы там небыло.",
                                "Вчера мы пошли на рынок и купили фрукты, но рыбы там не было."}},
        {QStringLiteral("id"), {"Kemarin kami pergi ke pasar dan membeli buah, tetapi tidak ada ikan disana.",
                                "Kemarin kami pergi ke pasar dan membeli buah, tetapi tidak ada ikan di sana."}},
        {QStringLiteral("tr"), {"Dün pazara gittik ve meyve aldık, fakat balık yokdu.",
                                "Dün pazara gittik ve meyve aldık, fakat balık yoktu."}},
        {QStringLiteral("pl"), {"Wczoraj poszliśmy na targ i kupiliśmy owoce, ale nie było tam rzyby.",
                                "Wczoraj poszliśmy na targ i kupiliśmy owoce, ale nie było tam ryby."}},
        {QStringLiteral("nl"), {"Gisteren hebben wij een boek gelezen dat heel mooi was, maar het was al te laat gewoorden.",
                                "Gisteren hebben wij een boek gelezen dat heel mooi was, maar het was al te laat geworden."}},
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
    return o;
}

// ---------------------------------------------------------------- the model

bool prepareModel(const Request &r, const CancelFlag &cancel, const Report &report, QString *error)
{
    if (!r.engine) {
        if (error)
            *error = tr("The engine cannot be used.");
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

RunOptions optionsFor(const Request &r)
{
    RunOptions o;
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
    if (r.task == Task::Translate && (r.model.id.isEmpty() || !r.engine)) {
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
        o.system = QStringLiteral("You translate single words from %1 into %2. The user gives one word; answer with its best "
                                  "translation as one word in the same word class (the dictionary form), without explanation.")
                       .arg(englishName(r.from), targetName(r.to));
        const QString from = exampleSentence(r.from);
        static const QHash<QString, QString> house = {
            {QStringLiteral("en"), QStringLiteral("house")},    {QStringLiteral("de"), QStringLiteral("Haus")},
            {QStringLiteral("es"), QStringLiteral("casa")},     {QStringLiteral("fr"), QStringLiteral("maison")},
            {QStringLiteral("pt"), QStringLiteral("casa")},     {QStringLiteral("it"), QStringLiteral("casa")},
            {QStringLiteral("ru"), QStringLiteral("дом")},      {QStringLiteral("id"), QStringLiteral("rumah")},
            {QStringLiteral("tr"), QStringLiteral("ev")},       {QStringLiteral("pl"), QStringLiteral("dom")},
            {QStringLiteral("nl"), QStringLiteral("huis")}};
        Q_UNUSED(from)
        if (r.from != r.to)
            o.examples = {house.value(r.from), house.value(r.to)};
        o.batch = 1;
        o.banDashes = true;
        o.cacheSystem = false;   // (TRANSLATION-14)
        o.cancel = cancel.get();
        if (report)
            report(tr("Working..."), 0, 1);
        const QStringList res = r.engine->run(r.slot, {word}, o, nullptr, &error);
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

Outcome runRequest(const Request &request, const CancelFlag &cancel, const Report &report)
{
    const Request r = resolveRequest(request);
    Outcome out;
    out.request = r;
    out.request.cache.reset(); // (what the panel keeps of the run holds no results of earlier ones)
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
    out.plan = makePlan(r.text, !proofread);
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
    // item 200: the sentences that did not change since the last run keep what the model wrote for them then
    const QString cacheKey = r.cache ? cacheKeyOf(r, o) : QString();
    const QHash<QString, QString> kept = r.cache ? r.cache->entries(cacheKey) : QHash<QString, QString>();
    QStringList raws, texts;
    QList<int> at; // which sentence each text for the model is
    for (int i = 0; i < out.units.size(); ++i) {
        const QString &in = out.units.at(i).modelInput;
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

AltOutcome runAlternatives(const Request &r, const QString &source, const QString &current, int word, const CancelFlag &cancel,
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
    out.alternatives = r.engine->alternatives(r.slot, source, current, word, o, 7, &error);
    out.cancelled = cancel && cancel->load();
    out.error = error;
    out.ok = error.isEmpty() && !out.cancelled;
    return out;
}

} // namespace tp
