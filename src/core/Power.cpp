#include "core/Power.h"

#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QThread>
#include <QTimer>

#include <atomic>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace qb {
namespace power {

// what the work threads read (ai::pickDevice runs in a model's load thread): kept by Monitor, read without it
static std::atomic<bool> s_saving{false};
static std::atomic<bool> s_battery{false};

static QString readLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromLatin1(f.readLine(256)).trimmed();
}

Source readSysfs(const QString &folder)
{
    const QDir dir(folder);
    if (!dir.exists())
        return Source::Unknown;
    bool battery = false, discharging = false, supplyKnown = false, supplyOnline = false;
    for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        const QString base = dir.filePath(name) + QLatin1Char('/');
        const QString type = readLine(base + QLatin1String("type"));
        if (type == QLatin1String("Battery")) {
            // a mouse's or a keyboard's battery says "Device"; the system's says "System" or nothing
            if (readLine(base + QLatin1String("scope")) == QLatin1String("Device"))
                continue;
            battery = true;
            discharging |= readLine(base + QLatin1String("status")) == QLatin1String("Discharging");
        } else if (type == QLatin1String("Mains") || type.startsWith(QLatin1String("USB"))) {
            const QString online = readLine(base + QLatin1String("online"));
            if (online.isEmpty())
                continue;
            supplyKnown = true;
            supplyOnline |= online != QLatin1String("0");
        }
    }
    if (!battery)
        return Source::Mains;   // (a computer without a battery is never on battery)
    if (supplyKnown)
        return supplyOnline ? Source::Mains : Source::Battery;
    return discharging ? Source::Battery : Source::Mains;
}

Source readSource()
{
#ifdef QB_TEST_SWITCHES
    const QString test = QB_TEST_ENV("QB_TEST_POWER");
    if (test == QLatin1String("battery"))
        return Source::Battery;
    if (test == QLatin1String("mains"))
        return Source::Mains;
    if (test.startsWith(QLatin1String("sysfs:")))
        return readSysfs(test.mid(6));
#endif
#if defined(Q_OS_WIN)
    SYSTEM_POWER_STATUS st;
    if (!GetSystemPowerStatus(&st))
        return Source::Unknown;
    if (st.BatteryFlag == 128 || st.BatteryFlag == 255)   // no system battery, or unknown
        return Source::Mains;
    return st.ACLineStatus == 0 ? Source::Battery : Source::Mains;
#elif defined(Q_OS_ANDROID)
    return Source::Unknown;   // (the Android phase: BatteryManager)
#elif defined(Q_OS_LINUX)
    return readSysfs(QStringLiteral("/sys/class/power_supply"));
#else
    return Source::Unknown;
#endif
}

bool savingActive()
{
#ifdef Q_OS_ANDROID
    if (s_battery.load())
        return true;
#endif
    return s_saving.load();
}

Monitor &Monitor::instance()
{
    // (made by the main window at its start; kept until the program ends; its timer lives in the program's main thread)
    static Monitor *m = [] {
        auto *made = new Monitor;
        if (QCoreApplication *app = QCoreApplication::instance(); app && made->thread() != app->thread())
            made->moveToThread(app->thread());
        QMetaObject::invokeMethod(made->m_timer, qOverload<>(&QTimer::start), Qt::QueuedConnection);
        return made;
    }();
    return *m;
}

Monitor::Monitor()
{
    m_source = readSource();
    s_battery = m_source == Source::Battery;
    m_timer = new QTimer(this);
    m_timer->setInterval(15000);
    connect(m_timer, &QTimer::timeout, this, &Monitor::refresh);
}

void Monitor::setSaving(bool on)
{
    if (on == m_saving)
        return;
    m_saving = on;
    s_saving = on;
    emit savingChanged(on);
}

void Monitor::refresh()
{
    const Source now = readSource();
    if (now == m_source)
        return;
    const Source before = m_source;
    m_source = now;
    s_battery = now == Source::Battery;
    if (now != Source::Battery) {
        m_warned = false;   // the next time on battery warns again
        if (now == Source::Mains)
            setSaving(false);   // plugged in again: the mode ends by itself
    }
    emit sourceChanged(now, before);
}

} // namespace power
} // namespace qb
