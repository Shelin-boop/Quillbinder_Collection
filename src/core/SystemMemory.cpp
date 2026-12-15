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

AppLimit limitFromCgroup(const QByteArray &cgroup, const QString &root, const std::function<QByteArray(const QString &)> &read)
{
    AppLimit a;
    // cgroup v2 has one line "0::/<path>" (v1's lines name their controllers: no limit is read from them)
    QString path;
    for (const QByteArray &line : cgroup.split('\n'))
        if (line.startsWith("0::")) {
            path = QString::fromUtf8(line.mid(3)).trimmed();
            break;
        }
    if (path.isEmpty() || !read)
        return a;
    const QString dir = root + (path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path);
    bool ok = false;
    const qint64 high = read(dir + QStringLiteral("/memory.high")).trimmed().toLongLong(&ok);
    if (ok && high > 0)
        a.limit = high;
    const qint64 current = read(dir + QStringLiteral("/memory.current")).trimmed().toLongLong(&ok);
    if (ok && current >= 0)
        a.used = current;
    return a;
}

qint64 limitFromConfig(const QByteArray &xml, qint64 memTotalMiB)
{
    // (a small reading of the file's own form: <limitSet> with <minimumRequiredMemTotal>, an optional <maximumAllowedMemTotal> and
    // <memVisible>, all in MiB; the highest set whose range holds the device's MemTotal)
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
        const qint64 min = field(one, "minimumRequiredMemTotal"), max = field(one, "maximumAllowedMemTotal"), visible = field(one, "memVisible");
        if (min < 0 || visible <= 0 || memTotalMiB < min || (max > 0 && memTotalMiB >= max))
            continue;
        if (min > bestMin) {
            bestMin = min;
            best = visible * 1024 * 1024;
        }
    }
    return best;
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
