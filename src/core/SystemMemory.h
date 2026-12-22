#pragma once
// 0.99.0: the system's own memory figures and its low-memory signal, for the rule of the AI models (ModelMemory).
//
// ram(): the whole computer's memory (not Quillbinder's own): total and available bytes.
//   Linux: /proc/meminfo (MemTotal, MemAvailable); Windows: GlobalMemoryStatusEx; Android: ActivityManager.MemoryInfo
//   (through QJniObject, read at each call: only TRIM_MEMORY_UI_HIDDEN and TRIM_MEMORY_BACKGROUND still arrive on
//   Android 14 and later, so the figures are asked for before each load).
// LowMemoryMonitor: the system's signal that memory is short. Linux: a PSI trigger on /proc/pressure/memory when it can
//   be opened (a trigger of an unprivileged process needs a window that is a multiple of 2 seconds), watched with a
//   QSocketNotifier; Windows: the low-memory resource notification; Android: none here (the Java side may call
//   injectLowMemory() on a trim signal).
// A graphics card's figures are not read here: the engine reports them (budget as the driver reports it) through the
// tool interface (ToolHost::reportDeviceMemory); the program has no Vulkan of its own.
//
// SystemMemoryAndroid.cpp defines platformRam(), platformAppLimit() and the LowMemoryMonitor::platform...() functions.

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtGlobal>

#include <functional>

class QSocketNotifier;
class QTimer;

namespace qb {
namespace sysmem {

struct Figures {
    qint64 total = 0;       // bytes; 0 = not known
    qint64 available = 0;   // bytes that can be used without swapping
    bool valid() const { return total > 0 && available >= 0 && available <= total; }
    // Share in use, 0 to 1 (0 when the figures are not valid).
    double usedShare() const { return valid() ? double(total - available) / double(total) : 0.0; }
};

// The figures of the whole computer now (the injected ones while a test has set them).
Figures ram();

// Test hook: ram() returns these figures until clearFakeRam().
void setFakeRam(const Figures &f);
void clearFakeRam();

// The platform's own reading (SystemMemory<System>.cpp); ram() uses it when no figures are injected.
Figures platformRam();

// Android 0.106.0 (item 347): Android 17's Memory Limiter gives each app a memory limit by the device's RAM (cgroup v2), whatever its
// target; an app over it is slowed down and then ended without a trace. On Android ram() counts that limit as the memory there is
// (total no more than the limit, available no more than the limit less what the app uses), so the rule of the models (50 % / 80 %)
// holds inside it. Android 0.109.1 (item 347 again, from AOSP's page "Memory Limiter", read 2026-12-21): the limit is set on the
// app's UID cgroup (apps/uid_<UID>: memory.max, the hard end, and memory.high, 90 % of it by default, where Android begins to slow
// the app down), one level above the process's own cgroup (pid_<PID>), whose memory.high is "max"; 0.106.0 read the process's level
// only. A limit is now the point where Android slows the app (memory.high, or 90 % of memory.max), the lowest one on the way from the
// process's cgroup up to the root, with that cgroup's use; and the app's limit while it is not visible (about half) is kept for the
// moment Android puts the app away. These readings are kept apart for the checks (they run on every system):
//  - limitFromCgroup: the limit of the process whose /proc/self/cgroup is `cgroup` ("0::/<path>"), read by `read` under `root`
//    (memory.high and memory.max: a number in bytes; "max" or nothing: no limit), on every level from the process's cgroup up; when
//    none is found there and `uid` is given, <root>/apps/uid_<uid>; its use from memory.current of the level that limits; 0 when none
//  - limitFromConfig: the visible (or the not visible) app's limit of Android's configuration (memory-limiter-config.xml: the limit
//    set whose MemTotal range in MiB holds `memTotalMiB`, its memVisible or memNotVisible in MiB), at 90 % (memory.high's default);
//    0 when none fits
//  - backgroundLimit: the not visible app's limit: the configuration's when known, else half the visible one (AOSP's sets: 50 to 60 %)
struct AppLimit {
    qint64 limit = 0;        // bytes: where Android begins to slow the visible app down; 0 = none known
    qint64 used = -1;        // bytes the limited cgroup uses now; -1 = not known
    qint64 background = 0;   // bytes: the same point while the app is not visible; 0 = not known
    // the app uses more than its limit while not visible allows (false when either is not known)
    bool overBackground() const { return background > 0 && used >= 0 && used > background; }
};
AppLimit limitFromCgroup(const QByteArray &cgroup, const QString &root, const std::function<QByteArray(const QString &)> &read,
                         qint64 uid = -1);
qint64 limitFromConfig(const QByteArray &xml, qint64 memTotalMiB, bool visible = true);
qint64 backgroundLimit(const AppLimit &app, qint64 fromConfig);
// the figures inside the app's limit (Figures unchanged when the limit is 0)
Figures withinLimit(const Figures &system, const AppLimit &app);
// The app's limit now (Android 0.109.1, item 347): Android's reading (platformAppLimit, SystemMemoryAndroid.cpp), or the injected one
// while a test has set it.
AppLimit appLimit();
void setFakeAppLimit(const AppLimit &a);
void clearFakeAppLimit();
AppLimit platformAppLimit();

class LowMemoryMonitor : public QObject
{
    Q_OBJECT
public:
    explicit LowMemoryMonitor(QObject *parent = nullptr);
    ~LowMemoryMonitor() override;
    // Starts watching; false when the system offers no signal (it can be called again later).
    bool start();
    void stop();
    bool active() const { return m_active; }
    // What watches: "psi" (Linux), "notification" (Windows), "" (none).
    QString method() const { return m_method; }
    // A signal as the system would send it (tests; Android's Java side on a trim signal).
    void injectLowMemory() { emit lowMemory(); }

signals:
    void lowMemory();

private:
    bool platformStart();
    void platformStop();
    bool m_active = false;
    QString m_method;
    int m_fd = -1;                       // Linux: the PSI file
    QSocketNotifier *m_notifier = nullptr;
    void *m_handle = nullptr;            // Windows: the notification handle
    QObject *m_winNotifier = nullptr;    // Windows: QWinEventNotifier
    QTimer *m_rearm = nullptr;
};

} // namespace sysmem
} // namespace qb
