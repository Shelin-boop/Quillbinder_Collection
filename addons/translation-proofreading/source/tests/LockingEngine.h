#pragma once
// A stand-in for the real engine with the real engine's locking (item 144, 2026-12-03): one non-recursive mutex that
// load, loaded, unload and every run take, and a run that calls the progress function while it holds the mutex
// ("legacy" mode, as the engine did up to 1.6). With legacy off the engine works as the fixed one does: the model
// is fetched under the mutex, the work and its callbacks run outside it.
// It can also be slowed down and made to wait (to stand still inside a load or a batch), so that a check can cancel
// during a load or change a setting while a model loads.
#include "EngineApi.h"

#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QWaitCondition>

#include <atomic>
#include <functional>

class LockingEngine : public tp::EngineInterface
{
public:
    bool legacy = false;                 // the old locking: callbacks under the mutex
    int loadMs = 0;                      // how long a load takes (milliseconds, cancel-aware sleep)
    int batchMs = 0;                     // how long a batch takes
    std::function<QString(const QString &model, const QString &text)> answer;
    // the same with what the model was told (the system message): the answer may depend on the task and the languages
    std::function<QString(const QString &model, const QString &system, const QString &text)> answerFor;
    std::atomic_int loads{0}, runs{0}, batches{0};
    QStringList loadLog;                 // model ids in the order they were loaded (loads that finished)
    struct Call {
        QString slot, model, system;
        QStringList texts, examples;
        bool cancelled = false;          // the run was asked to stop (its cancel flag was set at the end)
    };
    QList<Call> calls() const
    {
        QMutexLocker l(&m_mutex);
        return m_calls;
    }
    void clearCalls()
    {
        QMutexLocker l(&m_mutex);
        m_calls.clear();
    }

    // a load or a batch waits here until the check opens the gate (when gate is set)
    std::atomic_bool gate{false};
    void openGate()
    {
        QMutexLocker l(&m_gateMutex);
        gate = false;
        m_gateCond.wakeAll();
    }
    std::atomic_int waitingInLoad{0}, waitingInBatch{0};

    bool load(const QString &slot, const tp::ModelFiles &model, int, QString *) override
    {
        if (legacy) {
            QMutexLocker l(&m_mutex);
            return loadLocked(slot, model);
        }
        {
            QMutexLocker l(&m_mutex);
            if (m_slots.value(slot) == model.id)
                return true;
        }
        ++waitingInLoad;
        wait(loadMs, true);
        --waitingInLoad;
        QMutexLocker l(&m_mutex);
        m_slots.insert(slot, model.id);
        ++loads;
        loadLog << model.id;
        return true;
    }
    void unload(const QString &slot) override
    {
        QMutexLocker l(&m_mutex);
        m_slots.remove(slot);
    }
    QString loaded(const QString &slot) const override
    {
        QMutexLocker l(&m_mutex);
        return m_slots.value(slot);
    }
    QStringList run(const QString &slot, const QStringList &texts, const tp::RunOptions &o,
                    const std::function<bool(int, int)> &progress, QString *error) override
    {
        ++runs;
        QString id;
        {
            QMutexLocker l(&m_mutex);
            m_calls << Call{slot, m_slots.value(slot), o.system, texts, o.examples, false};
        }
        if (legacy) {
            // the engine's run held its mutex for the whole run, progress callback included
            QMutexLocker l(&m_mutex);
            id = m_slots.value(slot);
            if (id.isEmpty()) {
                if (error)
                    *error = QStringLiteral("no model loaded");
                return {};
            }
            return work(id, texts, o, progress);
        }
        {
            QMutexLocker l(&m_mutex);
            id = m_slots.value(slot);
        }
        if (id.isEmpty()) {
            if (error)
                *error = QStringLiteral("no model loaded");
            return {};
        }
        return work(id, texts, o, progress);
    }
    QList<tp::Alternative> alternatives(const QString &, const QString &, const QString &current, int wordIndex,
                                        const tp::RunOptions &, int, QString *) override
    {
        QList<tp::Alternative> out;
        out << tp::Alternative{QStringLiteral("other"), current + QStringLiteral(" ") + QString::number(wordIndex)};
        return out;
    }
    QStringList variants(const QString &, const QString &text, const tp::RunOptions &, int, QString *) override
    {
        return {text};
    }
    QString version() const override { return QStringLiteral("locking stand-in"); }

private:
    bool loadLocked(const QString &slot, const tp::ModelFiles &model)
    {
        if (m_slots.value(slot) == model.id)
            return true;
        ++waitingInLoad;
        wait(loadMs, true);
        --waitingInLoad;
        m_slots.insert(slot, model.id);
        ++loads;
        loadLog << model.id;
        return true;
    }
    QStringList work(const QString &id, const QStringList &texts, const tp::RunOptions &o,
                     const std::function<bool(int, int)> &progress)
    {
        const int batch = qMax(1, o.batch);
        QStringList out;
        for (int start = 0; start < texts.size(); start += batch) {
            ++waitingInBatch;
            wait(batchMs, false);
            --waitingInBatch;
            ++batches;
            for (const QString &t : texts.mid(start, batch))
                out << (answerFor ? answerFor(id, o.system, t) : answer ? answer(id, t) : t);
            if ((progress && !progress(int(out.size()), int(texts.size()))) || (o.cancel && o.cancel->load())) {
                while (out.size() < texts.size())
                    out << QString();
                break;
            }
        }
        return out;
    }
    void wait(int ms, bool)
    {
        QElapsedTimer t;
        t.start();
        QMutexLocker l(&m_gateMutex);
        while (gate)
            m_gateCond.wait(&m_gateMutex, 20);
        l.unlock();
        while (t.elapsed() < ms)
            QThread::msleep(5);
    }

    mutable QMutex m_mutex;
    QList<Call> m_calls;
    QMutex m_gateMutex;
    QWaitCondition m_gateCond;
    QHash<QString, QString> m_slots;
};
