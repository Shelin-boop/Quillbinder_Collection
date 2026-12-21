#include "core/SystemMemory.h"

#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

namespace qb {
namespace sysmem {

namespace {
QMutex &fakeMutex() { static QMutex m; return m; }
bool &fakeOn() { static bool b = false; return b; }
Figures &fakeFigures() { static Figures f; return f; }
} // namespace

Figures ram()
{
    {
        QMutexLocker l(&fakeMutex());
        if (fakeOn())
            return fakeFigures();
    }
    return platformRam();
}

void setFakeRam(const Figures &f)
{
    QMutexLocker l(&fakeMutex());
    fakeFigures() = f;
    fakeOn() = true;
}

void clearFakeRam()
{
    QMutexLocker l(&fakeMutex());
    fakeOn() = false;
}

namespace {
// a cgroup file's number of bytes; 0 for "max", nothing or anything else
qint64 bytesOf(const QByteArray &text)
{
    bool ok = false;
    const qint64 v = text.trimmed().toLongLong(&ok);
    return ok && v > 0 ? v : 0;
}
// where Android begins to slow a cgroup down: memory.high, or 90 % of memory.max when only that is set (the default of memory.high)
qint64 slowsAt(const QString &dir, const std::function<QByteArray(const QString &)> &read)
{
    const qint64 high = bytesOf(read(dir + QStringLiteral("/memory.high")));
    const qint64 max = bytesOf(read(dir + QStringLiteral("/memory.max")));
    const qint64 fromMax = max > 0 ? max / 10 * 9 : 0;
    if (high > 0 && fromMax > 0)
        return qMin(high, fromMax);
    return high > 0 ? high : fromMax;
}
} // namespace

AppLimit limitFromCgroup(const QByteArray &cgroup, const QString &root, const std::function<QByteArray(const QString &)> &read, qint64 uid)
{
    AppLimit a;
    if (!read)
        return a;
    // cgroup v2 has one line "0::/<path>" (v1's lines name their controllers: no limit is read from them)
    QString path;
    for (const QByteArray &line : cgroup.split('\n'))
        if (line.startsWith("0::")) {
            path = QString::fromUtf8(line.mid(3)).trimmed();
            break;
        }
    QString limiting;   // the cgroup whose limit is the lowest
    auto consider = [&](const QString &dir) {
        const qint64 at = slowsAt(dir, read);
        if (at > 0 && (a.limit == 0 || at < a.limit)) {
            a.limit = at;
            limiting = dir;
        }
    };
    // (Android 0.109.1) every level from the process's own cgroup up to the root's child: the UID's cgroup holds Android 17's limit
    QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    while (!parts.isEmpty()) {
        consider(root + QLatin1Char('/') + parts.join(QLatin1Char('/')));
        parts.removeLast();
    }
    // (Android 0.109.1) the app's UID cgroup where AOSP puts it, when the process's path did not lead to a limit
    if (a.limit == 0 && uid >= 0)
        consider(root + QStringLiteral("/apps/uid_%1").arg(uid));
    if (a.limit > 0) {
        bool ok = false;
        const qint64 current = read(limiting + QStringLiteral("/memory.current")).trimmed().toLongLong(&ok);
        if (ok && current >= 0)
            a.used = current;
    }
    return a;
}

qint64 limitFromConfig(const QByteArray &xml, qint64 memTotalMiB, bool visible)
{
    // (a small reading of the file's own form: <limitSet> with <minimumRequiredMemTotal>, an optional <maximumAllowedMemTotal>,
    // <memVisible> and <memNotVisible>, all in MiB; the highest set whose range holds the device's MemTotal)
    const QString text = QString::fromUtf8(xml);
    static const QRegularExpression set(QStringLiteral("<limitSet>(.*?)</limitSet>"), QRegularExpression::DotMatchesEverythingOption);
    auto field = [](const QString &in, const char *name) -> qint64 {
        const QRegularExpression r(QStringLiteral("<%1>\\s*(\\d+)\\s*</%1>").arg(QLatin1String(name)));
        const QRegularExpressionMatch m = r.match(in);
        return m.hasMatch() ? m.captured(1).toLongLong() : -1;
    };
    qint64 best = 0, bestMin = -1;
    for (auto it = set.globalMatch(text); it.hasNext();) {
        const QString one = it.next().captured(1);
        const qint64 min = field(one, "minimumRequiredMemTotal"), max = field(one, "maximumAllowedMemTotal"),
                     limit = field(one, visible ? "memVisible" : "memNotVisible");
        if (min < 0 || limit <= 0 || memTotalMiB < min || (max > 0 && memTotalMiB >= max))
            continue;
        if (min > bestMin) {
            bestMin = min;
            best = limit * 1024 * 1024;
        }
    }
    // (Android 0.109.1) the file names memory.max; Android begins to slow the app at memory.high, 90 % of it by default
    return best / 10 * 9;
}

qint64 backgroundLimit(const AppLimit &app, qint64 fromConfig)
{
    if (fromConfig > 0)
        return app.limit > 0 ? qMin(fromConfig, app.limit) : fromConfig;
    return app.limit / 2;
}

Figures withinLimit(const Figures &system, const AppLimit &app)
{
    if (app.limit <= 0 || !system.valid())
        return system;
    Figures f;
    f.total = qMin(system.total, app.limit);
    f.available = qMin(system.available, f.total);
    if (app.used >= 0)
        f.available = qMin(f.available, qMax<qint64>(0, app.limit - app.used));
    return f;
}

namespace {
bool &fakeLimitOn() { static bool b = false; return b; }
AppLimit &fakeLimit() { static AppLimit a; return a; }
} // namespace

AppLimit appLimit()
{
    {
        QMutexLocker l(&fakeMutex());
        if (fakeLimitOn())
            return fakeLimit();
    }
    return platformAppLimit();
}

void setFakeAppLimit(const AppLimit &a)
{
    QMutexLocker l(&fakeMutex());
    fakeLimit() = a;
    fakeLimitOn() = true;
}

void clearFakeAppLimit()
{
    QMutexLocker l(&fakeMutex());
    fakeLimitOn() = false;
}

LowMemoryMonitor::LowMemoryMonitor(QObject *parent) : QObject(parent) {}

LowMemoryMonitor::~LowMemoryMonitor()
{
    stop();
}

bool LowMemoryMonitor::start()
{
    if (m_active)
        return true;
    m_active = platformStart();
    return m_active;
}

void LowMemoryMonitor::stop()
{
    if (!m_active)
        return;
    platformStop();
    m_active = false;
    m_method.clear();
}

} // namespace sysmem
} // namespace qb
