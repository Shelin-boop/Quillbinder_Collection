#pragma once
// 0.99.0: the list of the AI models that are loaded, and the one rule for all of them (Speech Transcription, Translation
// Helper, Read Aloud, Handwriting):
//
//  - A model unused for the set time (default 10 minutes) is unloaded.
//  - Before a model loads: when the memory it goes into (RAM, or one graphics card's memory) is more than 50 % used (the
//    whole computer's use), the model of Quillbinder unused longest is unloaded first. When, after Quillbinder's own idle
//    models are unloaded, the new model would still bring that memory over 80 %, it is not loaded: requestLoad() says
//    why, and the caller can offer the next smaller model or the CPU.
//  - The system's low-memory signal unloads the idle models at once (a model used in the last 30 seconds is not idle).
//
// The program keeps the list; one add-on cannot unload another add-on's model. Program functions use this class
// directly; tools through tool interface 1.3 (ToolHost::requestModelLoad and the like, ToolModels::unloadModel).
//
// `where` is "ram" or "gpu:<name>". RAM is read from the system (SystemMemory.h); a card's figures are reported by the
// engine (reportDeviceMemory, the budget as the driver reports it). Unknown figures never refuse a load.
//
// "Model change in progress": changeBegin() and changeEnd() count the changes under way (an unload, a load until the new
// model is ready, also the first load); changeActive(bool) is emitted when the count goes from 0 to 1 and back, and the
// main window shows its message line while it is on.
//
// 0.100.0 (STF4b): an unload frees the model's memory, which can take a while for a large model. The window's thread never
// does it: the idle rule and the low-memory signal unload in the registry's own work thread (unloadIdleInBackground,
// onLowMemoryInBackground), and a load asked for from a work thread (requestLoadFromWorker: ToolHost::requestModelLoad,
// ai::Model::load, the handwriting) has the models that must go unloaded there too, waits for them in its own thread and asks
// again. A model being unloaded counts as loaded until its memory is free. requestLoad(), unloadIdle() and onLowMemory()
// called directly keep unloading in the calling thread (the tests, a load asked for in the window's thread).

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWaitCondition>
#include <functional>

class QThread;
class QTimer;

namespace qb {
namespace sysmem {
class LowMemoryMonitor;
}
namespace modelmem {

struct Decision {
    bool allowed = true;
    QString reason;            // when refused: why (a sentence for the message line)
    QStringList unloaded;      // the ids unloaded to make room
    // 0.100.0 (STF4b), Unload::InBackground only: unloads under way in the registry's work thread that this load needs. Not a
    // decision yet: wait for them (waitForUnloads, in a work thread) and ask again. Empty: `allowed` is the decision.
    QStringList waitFor;
};

// 0.100.0 (STF4c): what an unloader reaches from the registry's work thread while the object may end in its own thread: the
// object clears `object` under `lock` first thing in its destructor (waiting for an unload under way); the unloader calls it
// only while it is set, under the same lock.
template <typename T>
struct UnloadGuard {
    QMutex lock;
    T *object = nullptr;
};

struct LoadedModel {
    QString id;                // unique, "<tool id>:<name>" for a tool's model
    QString name;              // what the writer sees
    qint64 bytes = 0;
    QString where;             // "ram" or "gpu:<name>"
    qint64 lastUsedMs = 0;     // the clock's time of the last use
};

struct DeviceFigures {
    qint64 total = 0;
    qint64 available = 0;
    bool valid() const { return total > 0 && available >= 0 && available <= total; }
};

class ModelMemory : public QObject
{
    Q_OBJECT
public:
    // Asks a model's owner to unload it; false when it cannot now (busy).
    using Unloader = std::function<bool(const QString &id)>;

    static ModelMemory &instance();
    explicit ModelMemory(QObject *parent = nullptr);   // a program uses instance(); the tests may make their own

    // ---- the settings (File > Options > General > AI Models; AppSettings hands them over)
    // The cores as Qt counts them: 75 % rounded down; 6 or fewer: the cores minus 1; at least 1.
    static int defaultThreads(int cores);
    static int defaultThreads();                       // for QThread::idealThreadCount()
    void setThreadSetting(int threads) { m_threads = threads; }    // 0 = the default
    int aiThreads() const;
    void setIdleMinutes(int minutes) { m_idleMinutes = qBound(1, minutes, 24 * 60); }
    int idleMinutes() const { return m_idleMinutes; }
    static constexpr int kDefaultIdleMinutes = 10;
    // The limits (percent): above kReduceAt the longest-unused model goes first; a load must not bring the memory over kRefuseAt.
    static constexpr double kReduceAt = 0.50;
    static constexpr double kRefuseAt = 0.80;
    // A model used within this time is not idle for the low-memory signal.
    static constexpr qint64 kBusyMs = 30000;

    // ---- the registry
    // Before a load. When allowed, the change is counted as under way until modelLoaded(id) (or modelUnloaded(id) or
    // cancelLoad(id) when the load fails). `unloader` unloads the model later (the tool's ToolModels::unloadModel).
    // 0.100.0 (STF4b): `how` says where the models that must go are unloaded: Here (in this call, as before) or InBackground
    // (in the registry's work thread; the answer then names them in Decision::waitFor).
    enum class Unload { Here, InBackground };
    Decision requestLoad(const QString &id, const QString &name, qint64 bytes, const QString &where, Unloader unloader,
                         Unload how = Unload::Here);
    // From a work thread: requestLoad with the unloads in the registry's work thread; waits for them in the calling thread and
    // asks again until there is a decision. Called in the registry's own thread it is requestLoad(..., Here).
    static Decision requestLoadFromWorker(ModelMemory *mm, const QString &id, const QString &name, qint64 bytes, const QString &where,
                                          Unloader unloader);
    // Waits in the calling thread (never the window's) until none of `ids` is being unloaded; false after `timeoutMs`.
    bool waitForUnloads(const QStringList &ids, int timeoutMs = 60000);
    bool isUnloading(const QString &id) const;
    // Unloads `id` in the registry's work thread (it counts as loaded until its memory is free); false when it is not loaded
    // or already going.
    bool unloadInBackground(const QString &id);
    void cancelLoad(const QString &id);
    // The model is ready. A model that was not asked for is registered with what is given (bytes 0 when unknown).
    void modelLoaded(const QString &id, Unloader unloader = nullptr);
    void modelUsed(const QString &id);
    void modelUnloaded(const QString &id);     // the owner unloaded it itself
    void reportDeviceMemory(const QString &where, qint64 total, qint64 available);
    QList<LoadedModel> models() const;          // by last use, longest unused first
    bool isLoaded(const QString &id) const { return m_models.contains(id); }
    qint64 loadedBytes(const QString &where) const;

    // The figures of a memory now: RAM from the system, a card from its last report; invalid when not known.
    DeviceFigures device(const QString &where) const;
    // All memories with figures: "ram" first, then the cards reported (for the options page).
    QStringList devices() const;

    // ---- unloading
    // Unloads every model unused for the set time; returns the ids. Called by a timer; public for the tests.
    QStringList unloadIdle();
    // The low-memory signal: unloads the idle models at once (not those used in the last kBusyMs).
    QStringList onLowMemory();
    // 0.100.0 (STF4b): the same in the registry's work thread (the timer and the signal use these); returns the ids that go.
    QStringList unloadIdleInBackground();
    QStringList onLowMemoryInBackground();
    // Android 0.109.1 (item 347): Android puts the app away (it is no longer visible). When the app's memory is above what Android 17
    // allows an app that is not visible (sysmem::appLimit().overBackground()), the idle models go as with the low-memory signal (in
    // the registry's work thread, not those used in the last kBusyMs), so that Android does not end the app for a model it does not
    // use; returns the ids that go (none without a limit).
    QStringList onPutAway();
    void startWatching(int checkIntervalMs = 30000);   // the idle timer and the system's signal
    sysmem::LowMemoryMonitor *monitor() const { return m_monitor; }

    // ---- the message "Model change in progress"
    void changeBegin();
    void changeEnd();
    bool changeActive() const { return m_changing > 0; }

    // ---- threads
    // Lowers the priority of the calling thread (the AI's worker threads call it first thing): nice 10 on Linux and
    // Android, below normal on Windows.
    static void lowerThreadPriority();

    // ---- tests
    void setClock(std::function<qint64()> clock) { m_clock = std::move(clock); }   // milliseconds
    void setIdleMs(qint64 ms) { m_idleMsOverride = ms; }                           // < 0: from the minutes
    void reset();                                                                   // forgets models, cards, counts
    // every unload in the registry's work thread waits this long first (a model that takes long to free)
    void setUnloadDelayMs(int ms) { m_unloadDelayMs = ms; }
    // 0.100.0 (STF4c): at quit (before the tools shut down, and on aboutToQuit): stops the idle timer and the low-memory signal,
    // ends the waits of loads in work threads (their answer: not loaded), and ends the registry's work thread, waiting at most
    // `timeoutMs` while the window's events go on (an unloader may wait for the window's thread). Undone by the next use.
    void shutdown(int timeoutMs = 5000);
    // the registry's work thread (the tests look at where an unloader ran)
    QThread *unloadThread() const { return m_unloadThread; }
    ~ModelMemory() override;

signals:
    void changeActiveChanged(bool on);
    void modelsChanged();
    // 0.104.0 (item 233): a loaded model was used (an AI function works: the battery warning listens)
    void used(const QString &id);
    // 0.100.0 (STF4b): an unload in the registry's work thread is done (freed: the model went; false: it was in use and stays)
    void unloadFinished(const QString &id, bool freed);
    void refused(const QString &reason);

private:
    struct Entry {
        LoadedModel info;
        Unloader unloader;
        bool unloading = false;   // in the registry's work thread now (STF4b)
        quint64 generation = 0;   // which registration (STF4b)
    };
    // a load asked for with Unload::InBackground that waits for unloads (STF4b)
    struct Request {
        bool started = false;
        qint64 baseAvailable = 0;  // the memory's available bytes when its first unloads began
        qint64 freed = 0;          // the bytes its unloads freed since
        QSet<QString> refused;     // the models that stayed (in use): not asked again for this load
        QStringList unloaded;
    };
    struct Pending {
        QString name;
        qint64 bytes = 0;
        QString where;
        Unloader unloader;
    };
    qint64 now() const;
    qint64 idleMs() const;
    bool unloadOne(const QString &id);
    QList<QString> byAge(const QString &where) const;   // longest unused first
    qint64 pendingBytes(const QString &where, const QString &except) const;   // allowed loads not yet loaded (STF4c)
    void unloadDone(const QString &id, bool ok, quint64 generation);
    QObject *unloadWorker();

    QHash<QString, Entry> m_models;
    QHash<QString, Pending> m_pending;
    QHash<QString, DeviceFigures> m_cards;
    int m_threads = 0;
    int m_idleMinutes = kDefaultIdleMinutes;
    qint64 m_idleMsOverride = -1;
    int m_changing = 0;
    std::function<qint64()> m_clock;
    sysmem::LowMemoryMonitor *m_monitor = nullptr;
    QTimer *m_timer = nullptr;
    // STF4b: the registry's work thread, the loads waiting for it, and the ids being unloaded (also read by waiting threads)
    QThread *m_unloadThread = nullptr;
    QObject *m_unloadWorker = nullptr;
    QHash<QString, Request> m_requests;
    QHash<QString, QString> m_unloadFor;   // id being unloaded -> the load it makes room for
    mutable QMutex m_unloadLock;
    QWaitCondition m_unloadDone;
    QSet<QString> m_unloadingIds;
    QSet<QString> m_keepIds;          // (STF4c) used again while its unload waited: the unload answers "stays"
    int m_closeGeneration = 0;        // (STF4c) shutdown() ends the waits begun before it (guarded by m_unloadLock)
    int m_unloadDelayMs = 0;
    quint64 m_generation = 0;
};

} // namespace modelmem
} // namespace qb
