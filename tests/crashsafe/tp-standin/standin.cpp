// The Translation Helper's engine in the system test (S-A08): the add-on's own stand-in with the real engine's locking
// (tests/LockingEngine.h of the add-on), loaded by the add-on from QB_TP_DIR as it loads its engine. It answers by what the model is
// told (a translation between English and German of a few sentences, a proofreading of two, and the text in brackets otherwise); the case
// sets how long a load and a batch take and reads what the engine was asked.
#include "EngineApi.h"
#include "LockingEngine.h"

#include <cstring>

// (Windows 0.106.0, item 304) the three functions exported as MSVC does it, as the compilers of Linux and Android do with visibility
#ifdef _WIN32
#define QB_STANDIN_EXPORT extern "C" __declspec(dllexport)
#else
#define QB_STANDIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {

LockingEngine *g_engine = nullptr;
int g_loadMs = 0, g_batchMs = 0;   // (set before the add-on makes its engine, too)

QString answer(const QString &model, const QString &system, const QString &text)
{
    const QString tag = model == QLatin1String("qwen3-4b") ? QStringLiteral("4B ") : QString();
    if (system.contains(QLatin1String("single words"))) {
        static const QHash<QString, QString> words = {{"house", "Haus"}, {"Haus", "house"}, {"lantern", "Laterne"}};
        return words.value(text, text);
    }
    if (system.contains(QLatin1String("from English into German"))) {
        if (text.startsWith(QLatin1String("The house is old")))
            return tag + QStringLiteral("Das Haus ist alt.");
        if (text.startsWith(QLatin1String("The lantern burns")))
            return tag + QStringLiteral("Die Laterne brennt.");
        return tag + QStringLiteral("DE<%1>").arg(text);
    }
    if (system.contains(QLatin1String("German into"))) {
        if (text.startsWith(QLatin1String("Das Haus ist alt")))
            return tag + QStringLiteral("The house is old.");
        return tag + QStringLiteral("EN<%1>").arg(text);
    }
    if (system.contains(QLatin1String("proofreader"))) {
        static const QHash<QString, QString> fixes = {{"Their was no answer.", "There was no answer."}, {"He didnt look back.", "He didn't look back."}};
        return tag + fixes.value(text, text);
    }
    return tag + QStringLiteral("<%1>").arg(text);
}

} // namespace

QB_STANDIN_EXPORT tp::EngineInterface *qb_tp_engine_create()
{
    auto *e = new LockingEngine;
    e->answerFor = answer;
    e->loadMs = g_loadMs;
    e->batchMs = g_batchMs;
    g_engine = e;
    return e;
}

// the case: how long a load and a batch take (milliseconds)
QB_STANDIN_EXPORT void qb_tp_standin_set(int loadMs, int batchMs)
{
    g_loadMs = loadMs;
    g_batchMs = batchMs;
    if (g_engine) {
        g_engine->loadMs = loadMs;
        g_engine->batchMs = batchMs;
    }
}

// the case: the loads and runs so far, whether a load waits now, and the last run's system message and first text
QB_STANDIN_EXPORT int qb_tp_standin_state(int *loads, int *runs, int *loading, char *system, int systemSize, char *text, int textSize)
{
    if (!g_engine)
        return 0;
    if (loads)
        *loads = g_engine->loads.load();
    if (runs)
        *runs = g_engine->runs.load();
    if (loading)
        *loading = g_engine->waitingInLoad.load();
    const QList<LockingEngine::Call> calls = g_engine->calls();
    auto put = [](const QString &s, char *out, int size) {
        if (!out || size <= 0)
            return;
        const QByteArray b = s.toUtf8().left(size - 1);
        std::memcpy(out, b.constData(), size_t(b.size()));
        out[b.size()] = 0;
    };
    put(calls.isEmpty() ? QString() : calls.last().system, system, systemSize);
    put(calls.isEmpty() ? QString() : calls.last().texts.value(0), text, textSize);
    return 1;
}
