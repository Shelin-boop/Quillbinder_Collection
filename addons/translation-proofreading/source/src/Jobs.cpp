#include "Jobs.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QThread>
#include <QWaitCondition>

#include <deque>

namespace tp {

struct JobQueue::State {
    struct Job {
        quint64 id = 0;
        QString kind;
        Work work;
        CancelFlag cancel;
    };
    QMutex mutex;
    QWaitCondition wake;
    std::deque<Job> waiting;      // at most one
    Job running;
    bool hasRunning = false;
    bool quit = false;
    bool threadEnded = false;
    quint64 next = 1;
    QPointer<JobQueue> owner;
    std::atomic_int pendingSignals{0};    // started/finished posted and not yet delivered
};

JobQueue::JobQueue(QObject *parent)
    : QObject(parent)
    , m_state(std::make_shared<State>())
{
    m_state->owner = this;
    std::shared_ptr<State> st = m_state;
    // the worker owns its state: the queue object may be gone while a step ends (a model load cannot be interrupted)
    QThread *t = QThread::create([st] {
        for (;;) {
            State::Job job;
            {
                QMutexLocker l(&st->mutex);
                while (st->waiting.empty() && !st->quit)
                    st->wake.wait(&st->mutex);
                if (st->quit && st->waiting.empty())
                    break;
                job = st->waiting.front();
                st->waiting.pop_front();
                st->running = job;
                st->hasRunning = true;
            }
            auto post = [st](std::function<void(JobQueue *)> f) {
                // (TRANSLATION-1) the application object may be gone when a step ends late: then nothing is posted
                QCoreApplication *app = QCoreApplication::instance();
                if (!app)
                    return;
                ++st->pendingSignals;
                QMetaObject::invokeMethod(app, [st, f] {
                    --st->pendingSignals;
                    if (st->owner)
                        f(st->owner);
                }, Qt::QueuedConnection);
            };
            if (!job.cancel->load())
                post([job](JobQueue *q) { emit q->started(job.id, job.kind); });
            if (!job.cancel->load())
                job.work(job.cancel);
            {
                QMutexLocker l(&st->mutex);
                st->hasRunning = false;
            }
            post([job](JobQueue *q) { emit q->finished(job.id, job.cancel->load()); });
        }
        QMutexLocker l(&st->mutex);
        st->threadEnded = true;
        st->wake.wakeAll();
    });
    t->setObjectName(QStringLiteral("tpJobs"));
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

JobQueue::~JobQueue()
{
    shutdown(0);
}

quint64 JobQueue::submit(Work work, const QString &kind)
{
    QMutexLocker l(&m_state->mutex);
    if (m_state->quit)
        return 0;
    // the job that waits is dropped: it never started, and it ends as cancelled
    for (State::Job &j : m_state->waiting)
        j.cancel->store(true);
    std::deque<State::Job> dropped;
    dropped.swap(m_state->waiting);
    if (m_state->hasRunning)
        m_state->running.cancel->store(true);
    State::Job job;
    job.id = m_state->next++;
    job.kind = kind;
    job.work = std::move(work);
    job.cancel = std::make_shared<std::atomic_bool>(false);
    m_state->waiting.push_back(job);
    m_state->wake.wakeAll();
    const quint64 id = job.id;
    l.unlock();
    for (const State::Job &j : dropped)
        emit finished(j.id, true);
    return id;
}

void JobQueue::cancelAll()
{
    std::deque<State::Job> dropped;
    {
        QMutexLocker l(&m_state->mutex);
        dropped.swap(m_state->waiting);
        if (m_state->hasRunning)
            m_state->running.cancel->store(true);
    }
    for (const State::Job &j : dropped)
        emit finished(j.id, true);
}

bool JobQueue::cancel(quint64 id)
{
    bool dropped = false;
    {
        QMutexLocker l(&m_state->mutex);
        if (m_state->hasRunning && m_state->running.id == id) {
            m_state->running.cancel->store(true);
            return true;
        }
        for (auto it = m_state->waiting.begin(); it != m_state->waiting.end(); ++it)
            if (it->id == id) {
                m_state->waiting.erase(it);
                dropped = true;
                break;
            }
    }
    if (dropped)
        emit finished(id, true);
    return dropped;
}

bool JobQueue::busy() const
{
    QMutexLocker l(&m_state->mutex);
    return m_state->hasRunning || !m_state->waiting.empty() || m_state->pendingSignals.load() > 0;
}

quint64 JobQueue::runningId() const
{
    QMutexLocker l(&m_state->mutex);
    return m_state->hasRunning ? m_state->running.id : 0;
}

QString JobQueue::runningKind() const
{
    QMutexLocker l(&m_state->mutex);
    return m_state->hasRunning ? m_state->running.kind : QString();
}

bool JobQueue::waitIdle(int ms)
{
    QElapsedTimer t;
    t.start();
    while (busy()) {
        if (t.elapsed() > ms)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return true;
}

bool JobQueue::shutdown(int ms)
{
    {
        QMutexLocker l(&m_state->mutex);
        m_state->quit = true;
        for (State::Job &j : m_state->waiting)
            j.cancel->store(true);
        m_state->waiting.clear();
        if (m_state->hasRunning)
            m_state->running.cancel->store(true);
        m_state->wake.wakeAll();
    }
    // (TRANSLATION-1) the worker may be in a call that the main thread has to answer (a blocking call into the program): the event
    // loop runs while this waits, so that the wait is never the reason why the step does not end
    QElapsedTimer t;
    t.start();
    for (;;) {
        {
            QMutexLocker l(&m_state->mutex);
            if (m_state->threadEnded)
                return true;
        }
        if (t.elapsed() >= ms)
            return false;
        if (QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread())
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 10);
        QThread::msleep(2);
    }
}

bool JobQueue::ended() const
{
    QMutexLocker l(&m_state->mutex);
    return m_state->threadEnded;
}

} // namespace tp
