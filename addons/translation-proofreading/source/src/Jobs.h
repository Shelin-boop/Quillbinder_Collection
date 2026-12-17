#pragma once
// 2.0 (item 144): the Translation Helper's one job queue. All work that can take long (a model load, a run over the
// sentences, other words for a word, the lists under a single word) goes through it:
//  - one worker thread, one job at a time, so one model is in use at a time and no two loads race;
//  - every job has a cancel flag; a new job replaces the one that waits (it is dropped) and asks the running one to stop;
//  - cancelling a job never waits for it: the panel shows "Stopped" at once; the worker finishes the step it is in (a model
//    that is loading cannot be interrupted, it finishes loading and stays loaded for the next job) and goes on with the next job.
// Qt Core only; the checks compile it alone.
#include <QObject>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

namespace tp {

using CancelFlag = std::shared_ptr<std::atomic_bool>;

class JobQueue : public QObject
{
    Q_OBJECT
public:
    // A job's work runs in the worker thread. It looks at `cancel` between its steps (and passes it on to the engine).
    using Work = std::function<void(const CancelFlag &cancel)>;
    explicit JobQueue(QObject *parent = nullptr);
    ~JobQueue() override;

    // Replaces the waiting job, asks the running one to stop, and runs this one next. Returns its number (1, 2, ...).
    quint64 submit(Work work, const QString &kind = QString());
    // Stops the running job and drops the waiting one.
    void cancelAll();
    // Stops one job (the running one, or the waiting one: it is dropped); false: it is gone already.
    bool cancel(quint64 id);
    // The worker has a job (running or waiting). Main thread.
    bool busy() const;
    quint64 runningId() const;     // 0: none
    QString runningKind() const;
    // Waits (the event loop runs) until nothing runs or waits, at most `ms`; for shutdown and the checks.
    bool waitIdle(int ms);
    // Stops everything and waits for the worker's current step for at most `ms` (the event loop runs meanwhile, so that a step
    // that waits for an answer of the main thread can end); the queue takes no more jobs. True: the worker has ended.
    bool shutdown(int ms);
    // The worker thread has ended (after shutdown).
    bool ended() const;

signals:
    // main thread: the worker took the job / ended it (cancelled: it was asked to stop, its work may have ended early)
    void started(quint64 id, const QString &kind);
    void finished(quint64 id, bool cancelled);

private:
    struct State;
    std::shared_ptr<State> m_state;
};

} // namespace tp
