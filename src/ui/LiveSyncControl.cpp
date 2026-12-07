#include "ui/LiveSyncControl.h"

#include "core/TestSwitches.h"
#include "core/crypto/KeyStore.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSysInfo>

namespace qb {
namespace livesync {

namespace {

QSettings &prefs()
{
    thread_local QSettings s;
    s.sync();
    return s;
}

const QString kGroup = QStringLiteral("livesync/");

// the stand-in: the three settings, nothing else (no service in the program)
class StandIn : public LiveSyncControl
{
public:
    StandIn() = default;
    collab::StatusModel *model() override { return &m_status; }
    collab::StatusActions *actions() override { return &m_status; }
    bool enabled() const override { return prefEnabled(); }
    void setEnabled(bool on) override
    {
        setPrefEnabled(on);
        m_status.setRunning(on);
        emit enabledChanged();
    }
    QString unavailableReason() const override { return QString(); }
    QString deviceName() const override { return prefDeviceName(); }
    void setDeviceName(const QString &name) override { setPrefDeviceName(name); }
    bool keepHosting() const override { return prefKeepHosting(); }
    void setKeepHosting(bool on) override { setPrefKeepHosting(on); }

private:
    collab::FakeStatusModel m_status; // empty: nothing is shared without a service
};

LiveSyncControl *g_control = nullptr;

} // namespace

bool switchOn() { return prefEnabled() || QB_TEST_ENV_SET("QB_LS_SWITCH_ON"); }
bool prefEnabled() { return prefs().value(kGroup + QStringLiteral("enabled"), false).toBool(); }
void setPrefEnabled(bool on)
{
    QSettings &s = prefs();
    s.setValue(kGroup + QStringLiteral("enabled"), on);
    s.sync();
}
QString prefDeviceName()
{
    const QString n = prefs().value(kGroup + QStringLiteral("deviceName")).toString().trimmed();
    return n.isEmpty() ? QSysInfo::machineHostName() : n;
}
void setPrefDeviceName(const QString &name)
{
    QSettings &s = prefs();
    s.setValue(kGroup + QStringLiteral("deviceName"), name.trimmed());
    s.sync();
}
bool prefKeepHosting() { return prefs().value(kGroup + QStringLiteral("keepHosting"), false).toBool(); }
void setPrefKeepHosting(bool on)
{
    QSettings &s = prefs();
    s.setValue(kGroup + QStringLiteral("keepHosting"), on);
    s.sync();
}

// ---- 1.0 (card N3): Live Sync over the internet

static bool flag(const char *key, bool def = false) { return prefs().value(kGroup + QLatin1String(key), def).toBool(); }
static void setFlag(const char *key, const QVariant &v)
{
    QSettings &s = prefs();
    s.setValue(kGroup + QLatin1String(key), v);
    s.sync();
}

bool prefWanOn() { return flag("wanOn"); }
void setPrefWanOn(bool on) { setFlag("wanOn", on); }
bool prefWanKeep() { return flag("wanKeep"); }
void setPrefWanKeep(bool on) { setFlag("wanKeep", on); }
bool prefWanOfficial() { return flag("wanOfficial"); }
void setPrefWanOfficial(bool on) { setFlag("wanOfficial", on); }
QString prefWanServer() { return prefs().value(kGroup + QStringLiteral("wanServer")).toString(); }
void setPrefWanServer(const QString &host) { setFlag("wanServer", host.trimmed()); }

QString prefWanPin(const QString &host)
{
    return prefs().value(kGroup + QStringLiteral("wanPins")).toMap().value(host.toLower()).toString();
}

void setPrefWanPin(const QString &host, const QString &pin)
{
    QVariantMap m = prefs().value(kGroup + QStringLiteral("wanPins")).toMap();
    if (pin.isEmpty())
        m.remove(host.toLower());
    else
        m.insert(host.toLower(), pin.toLower());
    setFlag("wanPins", m);
}

QString wanSecretEntry(const QString &host) { return QStringLiteral("Live Sync server secret ") + host.toLower(); }

QString wanSecret(const QString &host)
{
    if (host.isEmpty())
        return QString();
    QByteArray raw;
    if (crypto::KeyStore::system().read(wanSecretEntry(host), &raw) != crypto::KeyStore::Status::Ok)
        return QString();
    return QString::fromUtf8(raw);
}

bool setWanSecret(const QString &host, const QString &secret, QString *error)
{
    crypto::KeyStore &k = crypto::KeyStore::system();
    const crypto::KeyStore::Status st = secret.isEmpty() ? k.remove(wanSecretEntry(host), error) : k.write(wanSecretEntry(host), secret.toUtf8(), error);
    return st == crypto::KeyStore::Status::Ok || (secret.isEmpty() && st == crypto::KeyStore::Status::NotFound);
}

collab::WanServer programWanServer()
{
    collab::WanServer s;
    if (prefWanOfficial()) { // (no official server exists yet)
        s.host = collab::officialServerHost();
        return s;
    }
    s.host = collab::cleanServerHost(prefWanServer());
    if (s.host.isEmpty())
        return s;
    s.pin = prefWanPin(s.host);
    s.secret = wanSecret(s.host);
    return s;
}

bool applyServerCode(const QString &code, QString *why)
{
    collab::WanServer s;
    if (!collab::parseServerCode(code, &s, why))
        return false;
    QString err;
    if (!setWanSecret(s.host, s.secret, &err)) {
        if (why)
            *why = QCoreApplication::translate("qb::wan", "The server's secret could not be kept in the key store: %1").arg(err);
        return false;
    }
    setPrefWanServer(s.host);
    setPrefWanPin(s.host, s.pin);
    setPrefWanOfficial(false);
    return true;
}

void resetWanAtStart()
{
    if (!prefWanKeep())
        setPrefWanOn(false);
}

LiveSyncControl &liveSyncControl()
{
    if (g_control)
        return *g_control;
    static StandIn standIn;
    return standIn;
}

bool hasLiveSyncControl() { return g_control != nullptr; }

void setLiveSyncControl(LiveSyncControl *control) { g_control = control; }

} // namespace livesync
} // namespace qb
