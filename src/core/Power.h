#pragma once
// 0.104.0 (item 233): whether the computer runs on battery, and the energy-saving mode of the AI functions.
//
// The source of power is read from the system: on Linux from /sys/class/power_supply (the kernel's power supply class: a
// battery of the system, scope not "Device", and no mains or USB supply that is online; a battery alone counts as on battery
// while its status is "Discharging"); on Windows from GetSystemPowerStatus (AC line offline, and a battery present); on Android from
// the battery broadcast (ACTION_BATTERY_CHANGED: not plugged in, and a battery present; 0.106.0). A computer without a battery is
// never on battery.
// Monitor reads it every 15 seconds in the window's thread (a few small files) and says when it changes.
//
// The energy-saving mode: the AI functions use the smallest model they have (Read Aloud: the small voice, Pocket TTS or Phonon,
// instead of Qwen3-TTS) and no graphics card (ai::pickDevice gives the processor). It is switched on by the warning that comes
// when an AI function starts on battery (or the computer is unplugged while a model is loaded), or by File > Options > General >
// AI Models, and it ends by itself when the computer is plugged in again (or there, by hand). It is not kept between starts. On
// Android it is on by itself whenever the tablet runs on battery, without a warning (0.106.0).
//
// The test switch QB_TEST_POWER ("battery", "mains") sets the source for the checks (builds with QB_TEST_SWITCHES only).
#include <QObject>
#include <QString>

class QTimer;

namespace qb {
namespace power {

enum class Source { Unknown, Mains, Battery };

// The source of power now, read from the system (or QB_TEST_POWER).
Source readSource();
// Linux's rule on a folder in the form of /sys/class/power_supply (the checks give one of their own)
Source readSysfs(const QString &folder);

// The energy-saving mode now (Android: also whenever the tablet runs on battery).
bool savingActive();

class Monitor : public QObject
{
    Q_OBJECT
public:
    static Monitor &instance();
    Source source() const { return m_source; }
    bool onBattery() const { return m_source == Source::Battery; }
    // the mode, as switched by the warning or the options; it ends by itself when the computer is plugged in again
    bool saving() const { return m_saving; }
    void setSaving(bool on);
    // whether the battery warning was shown since the computer went on battery (it comes once each time)
    bool warnedThisTime() const { return m_warned; }
    void setWarned() { m_warned = true; }
    // reads the source now (also done every 15 seconds); the checks call it after changing QB_TEST_POWER
    void refresh();

signals:
    void sourceChanged(qb::power::Source now, qb::power::Source before);
    void savingChanged(bool on);

private:
    Monitor();
    QTimer *m_timer = nullptr;
    Source m_source = Source::Unknown;
    bool m_saving = false;
    bool m_warned = false;
};

} // namespace power
} // namespace qb
