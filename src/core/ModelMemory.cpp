#include "core/ModelMemory.h"

#include "core/SystemMemory.h"

#include "core/Timing.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QPointer>
#include <QThread>
#include <QTimer>

#include <algorithm>

#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace qb {
namespace modelmem {

namespace {
QString megabytes(qint64 bytes)
{
    return QString::number(double(bytes) / (1024.0 * 1024.0), 'f', 0);
}

QString whereLabel(const QString &where)
{
    if (where.startsWith(QLatin1String("gpu:")))
        return QCoreApplication::translate("ModelMemory", "the memory of the graphics card %1").arg(where.mid(4));
    return QCoreApplication::translate("ModelMemory", "the computer's memory");
}
} // namespace

ModelMemory &ModelMemory::instance()
{
    static ModelMemory *m = new ModelMemory;   // lives until the process ends
    return *m;
}

ModelMemory::ModelMemory(QObject *parent) : QObject(parent) {}

ModelMemory::~ModelMemory()
{
    if (m_unloadThread) {
        m_unloadThread->quit();
        m_unloadThread->wait();
        delete m_unloadWorker;
        delete m_unloadThread;
    }
}

int ModelMemory::defaultThreads(int cores)
{
    // 0.104.0 (item 220): 75 % of the cores, rounded down, at least one left free for the system (4 cores: 3, 6: 4, 8: 6);
    // a computer with one core uses that one
    if (cores <= 1)
        return 1;
    return qMax(1, qMin(cores - 1, (cores * 3) / 4));
}

int ModelMemory::defaultThreads()
{
    return defaultThreads(QThread::idealThreadCount());
}

int ModelMemory::aiThreads() const
{
    return m_threads > 0 ? m_threads : defaultThreads();
}

qint64 ModelMemory::now() const
{
    return m_clock ? m_clock() : QDateTime::currentMSecsSinceEpoch();
}

qint64 ModelMemory::idleMs() const
{
    return m_idleMsOverride >= 0 ? m_idleMsOverride : qint64(m_idleMinutes) * 60 * 1000;
}

DeviceFigures ModelMemory::device(const QString &where) const
{
    DeviceFigures d;
    if (where == QLatin1String("ram")) {
        const sysmem::Figures f = sysmem::ram();
        d.total = f.total;
        d.available = f.available;
        return d;
    }
    return m_cards.value(where);
}

QStringList ModelMemory::devices() const
{
    QStringList out{QStringLiteral("ram")};
    QStringList cards = m_cards.keys();
    cards.sort();
    return out + cards;
}

void ModelMemory::reportDeviceMemory(const QString &where, qint64 total, qint64 available)
{
    if (where.isEmpty() || where == QLatin1String("ram"))
        return;   // the program reads the RAM itself
    DeviceFigures d;
    d.total = total;
    d.available = available;
    m_cards.insert(where, d);
}

QList<LoadedModel> ModelMemory::models() const
{
    QList<LoadedModel> out;
    for (const Entry &e : m_models)
        out << e.info;
    std::sort(out.begin(), out.end(), [](const LoadedModel &a, const LoadedModel &b) {
        return a.lastUsedMs != b.lastUsedMs ? a.lastUsedMs < b.lastUsedMs : a.id < b.id;
    });
    return out;
}

qint64 ModelMemory::loadedBytes(const QString &where) const
{
    qint64 sum = 0;
    for (const Entry &e : m_models)
        if (e.info.where == where)
            sum += e.info.bytes;
    return sum;
}

qint64 ModelMemory::pendingBytes(const QString &where, const QString &except) const
{
    qint64 sum = 0;
    for (auto it = m_pending.cbegin(); it != m_pending.cend(); ++it)
        if (it.key() != except && it->where == where)
            sum += it->bytes;
    return sum;
}

QList<QString> ModelMemory::byAge(const QString &where) const
{
    QList<QString> out;
    for (const LoadedModel &m : models())
        if (m.where == where)
            out << m.id;
    return out;
}

bool ModelMemory::unloadOne(const QString &id)
{
    const auto it = m_models.constFind(id);
    if (it == m_models.constEnd() || it->unloading)   // (STF4b) already going in the registry's work thread
        return false;
    const Unloader fn = it->unloader;
    changeBegin();
    const bool ok = fn ? fn(id) : false;
    if (ok)
        m_models.remove(id);
    changeEnd();
    if (ok)
        emit modelsChanged();
    return ok;
}

Decision ModelMemory::requestLoad(const QString &id, const QString &name, qint64 bytes, const QString &where,
                                               Unloader unloader, Unload how)
{
    Decision d;
    const bool background = how == Unload::InBackground;
    if (m_models.contains(id) && !m_models.value(id).unloading) {   // loaded already: nothing to make room for
        modelUsed(id);
        return d;
    }
    if (m_models.contains(id) && background) {   // (STF4b) it is being unloaded: its memory is free first
        d.waitFor << id;
        return d;
    }
    if (m_pending.contains(id)) {  // asked twice: counted once
        m_pending[id].unloader = unloader;
        return d;
    }
    if (background) {
        // STF4b: models of this memory that are being unloaded (by the idle rule, or for this load) free their memory first:
        // the load waits for them in its own thread and asks again
        for (auto it = m_models.cbegin(); it != m_models.cend(); ++it)
            if (it->unloading && it->info.where == where)
                d.waitFor << it.key();
        if (!d.waitFor.isEmpty())
            return d;
    }
    Request *rq = background ? &m_requests[id] : nullptr;
    changeBegin();   // the unloads and the load, until the new model is ready (or the load is refused)
    const DeviceFigures fig = device(where);
    if (fig.valid()) {
        const qint64 total = fig.total;
        // (STF4c) loads allowed but not loaded yet take their memory soon: it counts as used
        const qint64 pending = pendingBytes(where, id);
        qint64 avail = qMax<qint64>(0, fig.available - pending);
        // (STF4b) a load that waited for its unloads counts their memory as free, as one step would (the system may keep
        // freed memory a while before it reports it available)
        if (rq && rq->started)
            avail = qMax(avail, qMax<qint64>(0, qMin(total, rq->baseAvailable + rq->freed) - pending));
        auto used = [&] { return double(total - avail) / double(total); };
        // the longest unused first; a model being unloaded is not asked again, nor (in the background) one that stayed in use
        QList<QString> order;
        for (const QString &m : byAge(where))
            if (!m_models.value(m).unloading && !(rq && rq->refused.contains(m)))
                order << m;
        int next = 0;
        auto unloadVictim = [&](const QString &victim) {
            const qint64 freed = m_models.value(victim).info.bytes;
            if (background) {
                if (!rq->started) {
                    rq->started = true;
                    rq->baseAvailable = fig.available;
                }
                if (unloadInBackground(victim)) {
                    m_unloadFor.insert(victim, id);
                    d.waitFor << victim;
                    avail = qMin(total, avail + freed);   // as if it went: the next step decides with what really went
                }
            } else if (unloadOne(victim)) {
                avail = qMin(total, avail + freed);
                d.unloaded << victim;
            }
        };
        // 1. above half: the longest unused model of this memory goes first (more while it stays above half)
        while (used() > kReduceAt && next < order.size())
            unloadVictim(order.at(next++));
        // 2. the new model must not bring the memory over 80 %
        auto fits = [&] { return double(total - avail + bytes) / double(total) <= kRefuseAt; };
        if (!fits()) {
            qint64 reachable = avail;
            for (int i = next; i < order.size(); ++i)
                reachable += m_models.value(order.at(i)).info.bytes;
            if (double(total - qMin(total, reachable) + bytes) / double(total) <= kRefuseAt) {
                while (!fits() && next < order.size())
                    unloadVictim(order.at(next++));
            }
        }
        if (!d.waitFor.isEmpty()) {
            changeEnd();   // (the unloads count themselves until they are done)
            return d;
        }
        if (rq)
            d.unloaded = rq->unloaded;
        if (!fits()) {
            d.allowed = false;
            d.reason = QCoreApplication::translate("ModelMemory", "Not enough memory for the model \"%1\" (%2 MB): %3 is %4 % used, and the model would bring it over %5 %.")
                           .arg(name, megabytes(bytes), whereLabel(where))
                           .arg(int(used() * 100 + 0.5))
                           .arg(int(kRefuseAt * 100 + 0.5));
            changeEnd();
            m_requests.remove(id);
            emit refused(d.reason);
            return d;
        }
    }
    if (rq)
        d.unloaded = rq->unloaded;
    m_requests.remove(id);
    Pending p;
    p.name = name;
    p.bytes = bytes;
    p.where = where;
    p.unloader = std::move(unloader);
    m_pending.insert(id, p);
    return d;
}

void ModelMemory::cancelLoad(const QString &id)
{
    if (m_pending.remove(id))
        changeEnd();
}

void ModelMemory::modelLoaded(const QString &id, Unloader unloader)
{
    Entry e;
    e.info.id = id;
    e.info.lastUsedMs = now();
    const auto p = m_pending.constFind(id);
    if (p != m_pending.constEnd()) {
        e.info.name = p->name;
        e.info.bytes = p->bytes;
        e.info.where = p->where;
        e.unloader = p->unloader ? p->unloader : unloader;
        m_pending.erase(p);
        changeEnd();
    } else {
        const auto old = m_models.constFind(id);
        if (old != m_models.constEnd()) {
            e = *old;
            e.info.lastUsedMs = now();
        } else {
            e.info.name = id;
            e.info.where = QStringLiteral("ram");
        }
        if (unloader)
            e.unloader = unloader;
    }
    e.generation = ++m_generation;   // (STF4b) an unload of an earlier entry under this id does not touch this one
    e.unloading = false;
    m_models.insert(id, e);
    emit modelsChanged();
}

void ModelMemory::modelUsed(const QString &id)
{
    const auto it = m_models.find(id);
    if (it != m_models.end()) {
        it->info.lastUsedMs = now();
        if (it->unloading) {   // (STF4c) its unload has not begun yet: it answers "stays" (the owner uses the model now)
            QMutexLocker l(&m_unloadLock);
            m_keepIds.insert(id);
        }
        emit used(id);
    }
}

void ModelMemory::modelUnloaded(const QString &id)
{
    if (m_pending.remove(id))
        changeEnd();
    if (m_models.remove(id))
        emit modelsChanged();
}

// ---- 0.100.0 (STF4b): unloading in the registry's work thread

QObject *ModelMemory::unloadWorker()
{
    if (!m_unloadWorker) {
        m_unloadThread = new QThread;
        m_unloadThread->setObjectName(QStringLiteral("model-unload"));
        m_unloadWorker = new QObject;
        m_unloadWorker->moveToThread(m_unloadThread);
        m_unloadThread->start();
    }
    return m_unloadWorker;
}

bool ModelMemory::isUnloading(const QString &id) const
{
    QMutexLocker l(&m_unloadLock);
    return m_unloadingIds.contains(id);
}

bool ModelMemory::unloadInBackground(const QString &id)
{
    const auto it = m_models.find(id);
    if (it == m_models.end() || it->unloading)
        return false;
    it->unloading = true;
    const Unloader fn = it->unloader;
    const quint64 generation = it->generation;
    changeBegin();
    {
        QMutexLocker l(&m_unloadLock);
        m_unloadingIds.insert(id);
        m_keepIds.remove(id);
    }
    const int delay = m_unloadDelayMs;
    QMetaObject::invokeMethod(unloadWorker(), [this, fn, id, delay, generation] {
        QElapsedTimer t;
        t.start();
        if (delay > 0)
            QThread::msleep(delay);
        // (STF4c) used again while this waited: it stays
        bool used;
        {
            QMutexLocker l(&m_unloadLock);
            used = m_keepIds.remove(id);
        }
        const bool ok = !used && fn ? fn(id) : false;   // the owner frees the model's memory here, not in the window's thread
        timing::print(QStringLiteral("registry unload %1 ms: %2, %3").arg(t.elapsed()).arg(id, ok ? QStringLiteral("freed") : QStringLiteral("in use, stays")));
        // the result goes to the registry's thread before a waiting load can ask again (both are posted to that thread in this order)
        QMetaObject::invokeMethod(this, [this, id, ok, generation] { unloadDone(id, ok, generation); }, Qt::QueuedConnection);
        {
            QMutexLocker l(&m_unloadLock);
            m_unloadingIds.remove(id);
        }
        m_unloadDone.wakeAll();
    }, Qt::QueuedConnection);
    return true;
}

void ModelMemory::unloadDone(const QString &id, bool ok, quint64 generation)
{
    {
        QMutexLocker l(&m_unloadLock);
        m_keepIds.remove(id);   // (a use that came while the owner already freed it is not kept for a later unload)
    }
    const QString forLoad = m_unloadFor.take(id);
    Request *rq = forLoad.isEmpty() || !m_requests.contains(forLoad) ? nullptr : &m_requests[forLoad];
    const auto it = m_models.find(id);
    bool gone = false;
    // (an entry registered anew while it was being unloaded is another load: it stays)
    if (it != m_models.end() && it->generation == generation && it->unloading) {
        it->unloading = false;
        if (ok) {
            const LoadedModel info = it->info;
            m_models.erase(it);
            gone = true;
            // a card's figure is the engine's last report: what was freed is available now
            if (m_cards.contains(info.where)) {
                DeviceFigures &c = m_cards[info.where];
                c.available = qMin(c.total, c.available + info.bytes);
            }
            if (rq) {
                rq->freed += info.bytes;
                rq->unloaded << id;
            }
        } else if (rq) {
            rq->refused.insert(id);
        }
    }
    changeEnd();
    if (gone)
        emit modelsChanged();
    emit unloadFinished(id, gone);
}

bool ModelMemory::waitForUnloads(const QStringList &ids, int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    QMutexLocker l(&m_unloadLock);
    const int generation = m_closeGeneration;   // (STF4c) shutdown() ends the wait
    auto busy = [&] {
        for (const QString &id : ids)
            if (m_unloadingIds.contains(id))
                return true;
        return false;
    };
    while (busy()) {
        const qint64 left = timeoutMs - t.elapsed();
        if (left <= 0 || m_closeGeneration != generation)
            return false;
        m_unloadDone.wait(&m_unloadLock, QDeadlineTimer(left));
    }
    return m_closeGeneration == generation;
}

// 0.100.0 (STF4c): at quit
void ModelMemory::shutdown(int timeoutMs)
{
    if (m_timer)
        m_timer->stop();
    if (m_monitor)
        m_monitor->stop();
    {
        QMutexLocker l(&m_unloadLock);
        ++m_closeGeneration;   // the loads that wait in work threads give up (requestLoadFromWorker: not loaded)
    }
    m_unloadDone.wakeAll();
    if (!m_unloadThread)
        return;
    m_unloadThread->quit();   // the unload under way ends; those still queued do not begin
    QElapsedTimer t;
    t.start();
    while (!m_unloadThread->wait(10)) {
        // an unloader may wait for this thread (Translation Helper's message line): its events go on
        if (QCoreApplication::instance())
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        if (t.elapsed() > timeoutMs)
            return;   // given up: it ends with the process
    }
    QCoreApplication::sendPostedEvents(this);   // the last unload's result
    // the unloads that never began: their models stay loaded
    for (auto it = m_models.begin(); it != m_models.end(); ++it)
        if (it->unloading) {
            it->unloading = false;
            changeEnd();
        }
    m_unloadFor.clear();
    {
        QMutexLocker l(&m_unloadLock);
        m_unloadingIds.clear();
        m_keepIds.clear();
    }
    m_unloadDone.wakeAll();
    delete m_unloadWorker;
    delete m_unloadThread;
    m_unloadWorker = nullptr;
    m_unloadThread = nullptr;
}

Decision ModelMemory::requestLoadFromWorker(ModelMemory *mm, const QString &id, const QString &name, qint64 bytes, const QString &where,
                                            Unloader unloader)
{
    if (!mm)
        return Decision();
    if (QThread::currentThread() == mm->thread())
        return mm->requestLoad(id, name, bytes, where, unloader);
    int generation;
    {
        QMutexLocker l(&mm->m_unloadLock);
        generation = mm->m_closeGeneration;
    }
    auto closing = [&] {
        QMutexLocker l(&mm->m_unloadLock);
        return mm->m_closeGeneration != generation;
    };
    // a few rounds at most: each starts at least one more unload, or decides
    for (int round = 0;; ++round) {
        const Unload how = round < 8 ? Unload::InBackground : Unload::Here;
        Decision d;
        QElapsedTimer t;
        t.start();
        qint64 ran = 0;
        QMetaObject::invokeMethod(mm, [&] {
            QElapsedTimer r;
            r.start();
            d = mm->requestLoad(id, name, bytes, where, unloader, how);
            ran = r.elapsed();
        }, Qt::BlockingQueuedConnection);
        timing::print(QStringLiteral("registry requestLoad %1 ms: window thread %2, %3").arg(t.elapsed()).arg(ran).arg(
            d.waitFor.isEmpty() ? (d.allowed ? QStringLiteral("allowed") : QStringLiteral("refused")) : QStringLiteral("waits for %1").arg(d.waitFor.join(QLatin1String(", ")))));
        if (d.waitFor.isEmpty())
            return d;
        t.restart();
        mm->waitForUnloads(d.waitFor);
        timing::print(QStringLiteral("registry wait for unloads %1 ms: %2").arg(t.elapsed()).arg(QLatin1String(timing::threadName())));
        if (closing()) {   // (STF4c) the program quits: no load, and no more waiting
            Decision no;
            no.allowed = false;
            no.reason = QCoreApplication::translate("ModelMemory", "The program is closing.");
            return no;
        }
    }
}

QStringList ModelMemory::unloadIdleInBackground()
{
    QStringList out;
    const qint64 t = now();
    for (const LoadedModel &m : models())
        if (t - m.lastUsedMs >= idleMs() && unloadInBackground(m.id))
            out << m.id;
    return out;
}

QStringList ModelMemory::onLowMemoryInBackground()
{
    QStringList out;
    const qint64 t = now();
    for (const LoadedModel &m : models())
        if (t - m.lastUsedMs >= kBusyMs && unloadInBackground(m.id))
            out << m.id;
    return out;
}

QStringList ModelMemory::onPutAway()
{
    // (Android 0.109.1, item 347) Android 17 ends an app that is not visible far below the visible app's limit (about half of it)
    if (!sysmem::appLimit().overBackground())
        return {};
    return onLowMemoryInBackground();
}

QStringList ModelMemory::unloadIdle()
{
    QStringList out;
    const qint64 t = now();
    for (const LoadedModel &m : models())
        if (t - m.lastUsedMs >= idleMs() && unloadOne(m.id))
            out << m.id;
    return out;
}

QStringList ModelMemory::onLowMemory()
{
    QStringList out;
    const qint64 t = now();
    for (const LoadedModel &m : models())
        if (t - m.lastUsedMs >= kBusyMs && unloadOne(m.id))
            out << m.id;
    return out;
}

void ModelMemory::startWatching(int checkIntervalMs)
{
    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, [this] { unloadIdleInBackground(); });   // STF4b: not in the window's thread
    }
    m_timer->start(checkIntervalMs);
    if (!m_monitor) {
        m_monitor = new sysmem::LowMemoryMonitor(this);
        connect(m_monitor, &sysmem::LowMemoryMonitor::lowMemory, this, [this] { onLowMemoryInBackground(); });
    }
    m_monitor->start();
}

void ModelMemory::changeBegin()
{
    if (++m_changing == 1)
        emit changeActiveChanged(true);
}

void ModelMemory::changeEnd()
{
    if (m_changing <= 0)
        return;
    if (--m_changing == 0)
        emit changeActiveChanged(false);
}

void ModelMemory::reset()
{
    m_models.clear();
    m_pending.clear();
    m_requests.clear();
    m_unloadFor.clear();
    m_cards.clear();
    m_idleMsOverride = -1;
    m_clock = nullptr;
    const bool was = m_changing > 0;
    m_changing = 0;
    if (was)
        emit changeActiveChanged(false);
    emit modelsChanged();
}

void ModelMemory::lowerThreadPriority()
{
    // Linux and Android: nice is a property of the thread
    setpriority(PRIO_PROCESS, id_t(::syscall(SYS_gettid)), 10);
}

} // namespace modelmem
} // namespace qb
