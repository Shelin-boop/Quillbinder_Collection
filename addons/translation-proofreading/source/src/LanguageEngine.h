#pragma once
// The second engine of the Translation Helper: a language model as one .gguf file (ModelFiles::type "gguf": Hy-MT3 7B), run by
// the program's AI engine (the package "ai-engine", llama.cpp in it) through the table the program hands out
// (ToolHost::aiEngine, tools/QbAi.h version 4). The add-on links nothing of it. EngineChoice puts both engines behind the one
// EngineInterface the rest of the add-on knows: the model's type says which one works.
#include "EngineApi.h"

#include <QMutex>
#include <functional>
#include <map>
#include <memory>

struct qbai_api;
struct qbai_model;

namespace tp {

class LanguageEngine : public EngineInterface
{
public:
    // The program's engine, or null with the reason (it is not installed, or older than version 4). Asked at the first load,
    // in the thread that loads.
    using Source = std::function<const qbai_api *(QString *error)>;
    explicit LanguageEngine(Source source) : m_source(std::move(source)) {}

    bool load(const QString &slot, const ModelFiles &model, int threads, QString *error) override;
    void unload(const QString &slot) override;
    QString loaded(const QString &slot) const override;
    // The texts are what the model is asked, whole (Work.cpp puts the instruction and the background around the writer's
    // sentences); RunOptions::system, examples, prefix and beam do not apply. One text after the other.
    QStringList run(const QString &slot, const QStringList &texts, const RunOptions &options,
                    const std::function<bool(int, int)> &progress, QString *error) override;
    QList<Alternative> alternatives(const QString &slot, const QString &source, const QString &current, int wordIndex,
                                    const RunOptions &options, int count, QString *error) override;
    QStringList variants(const QString &slot, const QString &text, const RunOptions &options, int count, QString *error) override;
    QString version() const override;

private:
    struct Model {
        ModelFiles files;
        const qbai_api *api = nullptr;
        qbai_model *handle = nullptr;
        QMutex work;                 // one piece of work at a time on this model (not the table's lock)
        ~Model();
    };
    // the answers to one text (one, or `choices` of them); false with the reason, or with an empty one when it was stopped
    static bool ask(Model &m, const QString &text, const QString &begin, const RunOptions &o, int choices, QStringList *answers,
                    QString *error);
    std::shared_ptr<Model> modelFor(const QString &slot, QString *error) const;

    Source m_source;
    mutable QMutex m_mutex;          // the table of slots only
    std::map<QString, std::shared_ptr<Model>> m_slots;
};

// The engines as one: a slot holds one model, of one of them. The third (2.1) is a LanguageEngine too, on the table of the writer's own
// translation server (ToolHost::translationServerEngine): its model, type "server", works on that computer.
class EngineChoice : public EngineInterface
{
public:
    EngineChoice(EngineInterface *first, EngineInterface *language, EngineInterface *server) : m_first(first), m_language(language), m_server(server) {}

    bool load(const QString &slot, const ModelFiles &model, int threads, QString *error) override;
    void unload(const QString &slot) override;
    QString loaded(const QString &slot) const override;
    QStringList run(const QString &slot, const QStringList &texts, const RunOptions &options,
                    const std::function<bool(int, int)> &progress, QString *error) override
    {
        return of(slot)->run(slot, texts, options, progress, error);
    }
    QList<Alternative> alternatives(const QString &slot, const QString &source, const QString &current, int wordIndex,
                                    const RunOptions &options, int count, QString *error) override
    {
        return of(slot)->alternatives(slot, source, current, wordIndex, options, count, error);
    }
    QStringList variants(const QString &slot, const QString &text, const RunOptions &options, int count, QString *error) override
    {
        return of(slot)->variants(slot, text, options, count, error);
    }
    QString version() const override { return m_first->version(); }

private:
    EngineInterface *of(const QString &slot) const
    {
        return !m_language->loaded(slot).isEmpty() ? m_language : !m_server->loaded(slot).isEmpty() ? m_server : m_first;
    }
    EngineInterface *m_first;        // CTranslate2 (libqb-tp-engine)
    EngineInterface *m_language;
    EngineInterface *m_server;
};

} // namespace tp
