#include "LanguageEngine.h"

#include "QbAi.h"

#include <QCoreApplication>
#include <QFile>
#include <QMutexLocker>
#include <QSet>
#include <QVector>

#include <vector>

namespace tp {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("tp::LanguageEngine", text);
}

bool fail(QString *error, const QString &e)
{
    if (error)
        *error = e;
    return false;
}

struct Call {
    const std::atomic_bool *cancel = nullptr;
    QStringList answers;
};

int askCancel(void *user)
{
    const auto *c = static_cast<const Call *>(user);
    return c->cancel && c->cancel->load() ? 1 : 0;
}

void takeAnswer(int, const char *text, void *user)
{
    static_cast<Call *>(user)->answers << QString::fromUtf8(text);
}

} // namespace

LanguageEngine::Model::~Model()
{
    if (api && handle)
        api->unload(handle);
}

bool LanguageEngine::load(const QString &slot, const ModelFiles &model, int threads, QString *error)
{
    {
        QMutexLocker l(&m_mutex);
        const auto it = m_slots.find(slot);
        if (it != m_slots.end() && it->second->files.id == model.id && it->second->files.dir == model.dir)
            return true;
        m_slots.erase(slot);   // the model loaded there before goes first
    }
    QString why;
    const qbai_api *api = m_source ? m_source(&why) : nullptr;
    if (!api || api->version < 4 || !api->answer)
        return fail(error, why.isEmpty() ? tr("The AI engine is missing or too old for this model.") : why);
    if (threads > 0)
        api->set_threads(threads);
    const QByteArray path = QFile::encodeName(model.dir + QLatin1Char('/') + model.weights);
    qbai_load_params p{};
    p.size = int(sizeof p);
    p.kind = QBAI_LANGUAGE;
    p.model_path = path.constData();
    p.device = 0;   // the processor, as the helper's other models
    p.threads = threads;
    auto m = std::make_shared<Model>();
    m->files = model;
    m->api = api;
    m->handle = api->load(&p);
    if (!m->handle)
        return fail(error, QString::fromUtf8(api->last_error()));
    QMutexLocker l(&m_mutex);
    m_slots[slot] = std::move(m);
    return true;
}

void LanguageEngine::unload(const QString &slot)
{
    std::shared_ptr<Model> gone;   // (freed outside the lock: it gives back gigabytes)
    QMutexLocker l(&m_mutex);
    const auto it = m_slots.find(slot);
    if (it == m_slots.end())
        return;
    gone = it->second;
    m_slots.erase(it);
    l.unlock();
}

QString LanguageEngine::loaded(const QString &slot) const
{
    QMutexLocker l(&m_mutex);
    const auto it = m_slots.find(slot);
    return it == m_slots.end() ? QString() : it->second->files.id;
}

std::shared_ptr<LanguageEngine::Model> LanguageEngine::modelFor(const QString &slot, QString *error) const
{
    QMutexLocker l(&m_mutex);
    const auto it = m_slots.find(slot);
    if (it == m_slots.end()) {
        fail(error, QStringLiteral("no model loaded"));
        return nullptr;
    }
    return it->second;
}

bool LanguageEngine::ask(Model &m, const QString &text, const QString &begin, const RunOptions &o, int choices, QStringList *answers,
                         QString *error)
{
    const QByteArray t = text.toUtf8(), b = begin.toUtf8();
    // a dash between words in every form the model writes it; a hyphen inside a word stays allowed
    QVector<const char *> banned;
    if (o.banDashes)
        banned << "\xe2\x80\x94" << " \xe2\x80\x93";
    if (o.banStars)
        banned << "*";
    banned << nullptr;
    Call call;
    call.cancel = o.cancel;
    qbai_answer_params p{};
    p.size = int(sizeof p);
    p.text = t.constData();
    p.begin = b.isEmpty() ? nullptr : b.constData();
    p.max_tokens = o.maxPieces;
    p.lines = o.lines;
    p.choices = choices;
    p.banned = banned.constData();
    p.cancel = askCancel;
    p.answer = takeAnswer;
    p.user = &call;
    const int status = m.api->answer(m.handle, &p);
    if (status == QBAI_CANCELLED)
        return fail(error, QString());
    if (status != QBAI_OK)
        return fail(error, QString::fromUtf8(m.api->last_error()));
    *answers = call.answers;
    return true;
}

QStringList LanguageEngine::run(const QString &slot, const QStringList &texts, const RunOptions &o,
                                const std::function<bool(int, int)> &progress, QString *error)
{
    const std::shared_ptr<Model> m = modelFor(slot, error);
    if (!m)
        return {};
    QMutexLocker work(&m->work);
    QStringList out;
    for (const QString &t : texts) {
        QStringList answers;
        QString why;
        if (!ask(*m, t, o.begin, o, 1, &answers, &why)) {
            if (!why.isEmpty()) {
                fail(error, why);
                return {};
            }
            break;   // stopped: this text and the rest come back empty ("not done")
        }
        out << answers.value(0).trimmed();
        if ((progress && !progress(int(out.size()), int(texts.size()))) || (o.cancel && o.cancel->load()))
            break;
    }
    while (out.size() < texts.size())
        out << QString();
    return out;
}

QList<Alternative> LanguageEngine::alternatives(const QString &slot, const QString &source, const QString &current, int wordIndex,
                                                const RunOptions &o, int count, QString *error)
{
    QList<Alternative> out;
    const std::shared_ptr<Model> m = modelFor(slot, error);
    if (!m || wordIndex < 0)
        return out;
    QMutexLocker work(&m->work);
    // the answer up to the word: the words before it, as the model would have written them
    const QString before = current.split(QLatin1Char(' '), Qt::SkipEmptyParts).mid(0, wordIndex).join(QLatin1Char(' '));
    QStringList answers;
    if (!ask(*m, source, o.begin + before, o, qBound(2, count + 1, 8), &answers, error))
        return out;
    QSet<QString> seen;
    for (const QString &a : std::as_const(answers)) {
        // after other words a new word begins with a space; without one the piece belongs to the word before ("How" - "'s")
        if (!before.isEmpty() && !a.startsWith(QLatin1Char(' ')))
            continue;
        const QString rest = a.simplified();
        const QString word = rest.section(QLatin1Char(' '), 0, 0);
        if (word.isEmpty() || seen.contains(word))
            continue;
        seen.insert(word);
        out << Alternative{word, before.isEmpty() ? rest : before + QLatin1Char(' ') + rest};
        if (out.size() >= count)
            break;
    }
    return out;
}

QStringList LanguageEngine::variants(const QString &slot, const QString &text, const RunOptions &o, int, QString *error)
{
    return run(slot, {text}, o, nullptr, error);
}

QString LanguageEngine::version() const
{
    QString why;
    const qbai_api *api = m_source ? m_source(&why) : nullptr;
    return api ? QString::fromUtf8(api->engine_version()) : QString();
}

// ---------------------------------------------------------------- both engines as one

bool EngineChoice::load(const QString &slot, const ModelFiles &model, int threads, QString *error)
{
    // the slot's model of the other engine goes first: two large models never lie in the memory side by side
    EngineInterface *e = model.type == QLatin1String("gguf") ? m_language : model.type == QLatin1String("server") ? m_server : m_first;
    for (EngineInterface *other : {m_first, m_language, m_server})
        if (other != e)
            other->unload(slot);
    return e->load(slot, model, threads, error);
}

void EngineChoice::unload(const QString &slot)
{
    for (EngineInterface *e : {m_language, m_server, m_first})
        e->unload(slot);
}

QString EngineChoice::loaded(const QString &slot) const
{
    return of(slot)->loaded(slot);
}

} // namespace tp
