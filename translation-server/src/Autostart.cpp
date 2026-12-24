#include "Autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

namespace qbts {
namespace autostart {

namespace {

QString &place()
{
    static QString key = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion");
    return key;
}

const QLatin1String kName("Quillbinder Translation Server");

QSettings run() { return QSettings(place() + QStringLiteral("\\Run"), QSettings::NativeFormat); }
// where Windows' settings and its Task Manager keep "off" for an entry: a value of 12 bytes whose first one is odd
QSettings approved() { return QSettings(place() + QStringLiteral("\\Explorer\\StartupApproved\\Run"), QSettings::NativeFormat); }

bool switchedOff()
{
    const QString v = approved().value(kName).toString();   // (QSettings gives binary data as text of 16-bit units)
    return !v.isEmpty() && (v.at(0).unicode() & 1);
}

} // namespace

QString command() { return QStringLiteral("\"%1\" --background").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())); }

bool isOn() { return run().contains(kName) && !switchedOff(); }

bool set(bool on, QString *error)
{
    QSettings list = run();
    if (on)
        list.setValue(kName, command());
    else
        list.remove(kName);
    if (switchedOff() || !on)
        approved().remove(kName);
    list.sync();
    if (list.status() == QSettings::NoError && list.contains(kName) == on)
        return true;
    if (error)
        *error = QCoreApplication::translate("qbts::Autostart", "Windows did not take the entry in its list of programs that start by themselves.");
    return false;
}

void refresh()
{
    QSettings list = run();
    if (list.contains(kName) && list.value(kName).toString() != command())
        list.setValue(kName, command());
}

void setPlaceForTest(const QString &key) { place() = key; }

} // namespace autostart
} // namespace qbts
