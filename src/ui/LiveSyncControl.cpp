#include "ui/LiveSyncControl.h"

#include <QRegularExpression>

#include "core/SettingsLayer.h"
#include "core/SyncSafety.h"
#include "core/TestSwitches.h"
#include "core/crypto/KeyStore.h"

#include <QCoreApplication>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QSysInfo>
#include <QThreadPool>

#include <memory>

namespace qb {
namespace livesync {

namespace {

QSettings &prefs()
{
    // 0.114.0: the program's file by its name. Without a name it is, while a project with options of its own is open, a copy that is made anew for
    // the next project (core/SettingsLayer.h): right only as long as this was asked for the first time before a project was opened.
    thread_local const std::unique_ptr<QSettings> s = [] {
        const QString file = settingslayer::programFile();
        return file.isEmpty() ? std::make_unique<QSettings>() : std::make_unique<QSettings>(file, QSettings::IniFormat);
    }();
    s->sync();
    return *s;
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
bool prefTryAgain() { return prefs().value(kGroup + QStringLiteral("tryAgain"), false).toBool(); }
void setPrefTryAgain(bool on)
{
    QSettings &s = prefs();
    if (on)
        s.setValue(kGroup + QStringLiteral("tryAgain"), true);
    else
        s.remove(kGroup + QStringLiteral("tryAgain"));
    s.sync();
}
QString prefDeviceName()
{
    const QString n = syncsafe::givenName(prefs().value(kGroup + QStringLiteral("deviceName")).toString());
    return n.isEmpty() ? syncsafe::systemName() : n;
}
void setPrefDeviceName(const QString &name)
{
    QSettings &s = prefs();
    s.setValue(kGroup + QStringLiteral("deviceName"), name.trimmed());
    s.sync();
}
bool prefKeepHosting()
{
    return false;   // (Android 0.106.0: no program of the app outlives its window there; the option is not offered)
}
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
QString prefWanServer()
{
    if (flag("wanOfficial")) // (the choice "QB official connecting server" of 0.100 to 0.114)
        return collab::officialServerHost();
    return prefs().value(kGroup + QStringLiteral("wanServer")).toString();
}
void setPrefWanServer(const QString &host)
{
    prefs().remove(kGroup + QStringLiteral("wanOfficial"));
    setFlag("wanServer", host.trimmed());
}

static QString kept(const char *map, const QString &host) { return prefs().value(kGroup + QLatin1String(map)).toMap().value(host.toLower()).toString(); }
static void keep(const char *map, const QString &host, const QString &value) // ("" = not kept any more)
{
    QVariantMap m = prefs().value(kGroup + QLatin1String(map)).toMap();
    if (value.isEmpty())
        m.remove(host.toLower());
    else
        m.insert(host.toLower(), value);
    setFlag(map, m);
}

QString prefWanPin(const QString &host) { return kept("wanPins", host); }
void setPrefWanPin(const QString &host, const QString &pin) { keep("wanPins", host, pin.toLower()); }
QString prefWanUser(const QString &host) { return kept("wanUsers", host); }
void setPrefWanUser(const QString &host, const QString &user) { keep("wanUsers", host, user); }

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
    s.host = collab::cleanServerHost(prefWanServer());
    if (!s.host.isEmpty())
        s.pin = prefWanPin(s.host);
    return s;
}

collab::WanServer programWanServerToConnect()
{
    collab::WanServer s = programWanServer();
    if (s.isSet())
        s.secret = wanSecret(s.host);
    return s;
}

bool applyServerCode(const QString &code, QString *why)
{
    collab::WanServer s;
    if (!collab::parseServerCode(code, &s, why))
        return false;
    QString err;
    if (!s.secret.isEmpty()) { // (the code of a public server, and the address line of one with logins, have none: a login kept here stays)
        if (!setWanSecret(s.host, s.secret, &err)) {
            if (why)
                *why = QCoreApplication::translate("qb::wan", "The server's secret could not be kept in the key store: %1").arg(err);
            return false;
        }
        setPrefWanUser(s.host, QString()); // (the code's login is used from now on, and it does not say whose it is)
    }
    setPrefWanServer(s.host);
    setPrefWanPin(s.host, s.pin);
    return true;
}

void workOutLogin(const QString &user, const QString &password, QObject *context, const std::function<void(const QString &key)> &done)
{
    QPointer<QObject> there(context);
    QThreadPool::globalInstance()->start([user, password, there, done] {
        const QString key = collab::wanLoginKey(user, password);
        QMetaObject::invokeMethod(qApp, [there, done, key] {
            if (there)
                done(key);
        });
    });
}

bool keepWanLogin(const QString &host, const QString &user, const QString &key, QString *why)
{
    const QString name = collab::cleanLoginName(user);
    QString err;
    if (host.isEmpty() || name.isEmpty() || key.isEmpty() || !setWanSecret(host, key, &err)) {
        if (why)
            *why = QCoreApplication::translate("qb::wan", "The login could not be kept in the key store: %1").arg(err);
        return false;
    }
    setPrefWanUser(host, name);
    return true;
}

void forgetWanLogin(const QString &host)
{
    setWanSecret(host, QString());
    setPrefWanUser(host, QString());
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

// ---- 1.0 (card N4)

LiveSyncControl::NetState netStateFromJson(const QJsonObject &o)
{
    LiveSyncControl::NetState n;
    n.on = o.value(QStringLiteral("on")).toBool();
    n.wan = o.value(QStringLiteral("wan")).toBool();
    n.online = o.value(QStringLiteral("online")).toBool();
    n.server = o.value(QStringLiteral("server")).toString();
    n.host = o.value(QStringLiteral("host")).toBool();
    n.client = o.value(QStringLiteral("client")).toBool();
    n.connected = o.value(QStringLiteral("connected")).toBool();
    n.overWan = o.value(QStringLiteral("overWan")).toBool();
    n.transfer = o.value(QStringLiteral("transfer")).toBool();
    n.peers = o.value(QStringLiteral("peers")).toInt();
    return n;
}

static QString &pendingJoin()
{
    static QString code;
    return code;
}

void setPendingJoinCode(const QString &codeOrLink) { pendingJoin() = codeOrLink; }

QString takePendingJoinCode()
{
    const QString c = pendingJoin();
    pendingJoin().clear();
    return c;
}

static QrScanner &scannerSlot()
{
    static QrScanner s;
    return s;
}

void setQrScanner(QrScanner scanner) { scannerSlot() = std::move(scanner); }
const QrScanner &qrScanner() { return scannerSlot(); }

QString askReasonText(const QString &code)
{
    if (code == QLatin1String("CANCELED"))
        return QString();
    if (code == QLatin1String("REFUSED"))
        return LiveSyncControl::tr("The host did not let this device in.");
    if (code == QLatin1String("TIMEOUT"))
        return LiveSyncControl::tr("Nobody answered on the other device. Ask again when someone is there.");
    if (code == QLatin1String("NOTHING"))
        return LiveSyncControl::tr("The other device shares no project with which this one does not work already. Share the project there first.");
    if (code == QLatin1String("BUSY"))
        return LiveSyncControl::tr("The other device is asked already. Answer the question there.");
    if (code == QLatin1String("OLD_VERSION"))
        return LiveSyncControl::tr("The other device has an older version of Quillbinder that cannot be asked. Update Quillbinder on that device.");
    if (code == QLatin1String("NOT_PAIRED"))
        return LiveSyncControl::tr("The other device does not know this device any more. Pair the two again.");
    if (code.contains(QLatin1Char(' ')) || code != code.toUpper()) // a sentence already
        return code;
    return LiveSyncControl::tr("The connection to the other device broke. Check that both devices are on and in the same network.");
}

bool readyForUse(QWidget *parent)
{
    LiveSyncControl &c = liveSyncControl();
    if (!c.waiting() || c.wake())
        return true;
    if (!QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        const QString why = c.unavailableReason();
        QMessageBox box(QMessageBox::Warning, LiveSyncControl::tr("Live Sync"),
                        why.isEmpty() ? LiveSyncControl::tr("Live Sync could not start.") : LiveSyncControl::tr("Live Sync could not start: %1").arg(why),
                        QMessageBox::Ok, parent);
        box.setObjectName(QStringLiteral("liveSyncNotStarted"));
        box.exec();
    }
    return false;
}

QString problemSentence(const QString &problemText)
{
    static const QRegularExpression coded(QStringLiteral("^([A-Z_]{3,}):\\s*(.*)$"), QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch m = coded.match(problemText);
    if (!m.hasMatch())
        return problemText;
    const QString code = m.captured(1), what = m.captured(2).trimmed();
    if (code == QLatin1String("NO_ACCESS"))
        return LiveSyncControl::tr("This device has no access to the shared project any more. Its copy here stays as it is, and you can read it. To write in the project again, "
                                   "choose Join a Project... in the menu of the Live Sync button and ask for access.");
    if (code == QLatin1String("UNKNOWN_PROJECT"))
        return LiveSyncControl::tr("The host does not share this project any more. The copy on this device stays as it is.");
    if (code == QLatin1String("UNSUPPORTED_VERSION"))
        return what.isEmpty() ? LiveSyncControl::tr("The host runs another version of Quillbinder's Live Sync. Update both devices to the same version.") : what;
    if (code == QLatin1String("NO_SPACE") || code == QLatin1String("NO_SPACE_HERE"))
        return LiveSyncControl::tr("This device has too little free space for what came from the host. Make some room, and try again.");
    if (code == QLatin1String("STORAGE_FAILED"))
        return LiveSyncControl::tr("This device could not save what came from the host. %1").arg(what).trimmed();
    return LiveSyncControl::tr("Live Sync stopped because something the host sent was not right (%1).").arg(what.isEmpty() ? code : code + QStringLiteral(", ") + what);
}

QString codeJoinReasonText(const QString &code)
{
    if (code == QLatin1String("JOIN_EXPIRED"))
        return LiveSyncControl::tr("The join code is no longer valid: it is good for 10 minutes and for one device. Ask the host for a new "
                                   "invitation.");
    if (code == QLatin1String("JOIN_REFUSED"))
        return LiveSyncControl::tr("The host did not let this device in.");
    if (code == QLatin1String("JOIN_PROOF"))
        return LiveSyncControl::tr("The device that answered is not the one that made the invitation. Nothing was paired. Ask the host for a "
                                   "new invitation, and check that the code came from them.");
    if (code == QLatin1String("NO_DIRECT_PATH"))
        return LiveSyncControl::tr("No direct connection to the host could be made. Connection Help (File > Options > Live Sync) says what "
                                   "you can try.");
    if (code == QLatin1String("CONNECT_FAILED") || code == QLatin1String("LINK") || code == QLatin1String("HANDSHAKE_TIMEOUT"))
        return LiveSyncControl::tr("The host could not be reached through the sync server. Check that the invitation is still open on the "
                                   "host and that both devices are online at the server.");
    if (code == QLatin1String("NO_ACCESS"))
        return LiveSyncControl::tr("The devices are paired, but the host did not give this device access to the project.");
    if (code == QLatin1String("PAIRING_BUSY"))
        return LiveSyncControl::tr("The host is pairing with another device right now. Try again in a minute.");
    if (code == QLatin1String("CANCELED"))
        return LiveSyncControl::tr("The join was canceled.");
    if (code == QLatin1String("PROTOCOL_VERSION"))
        return LiveSyncControl::tr("The host runs another version of Quillbinder's Live Sync. Update both devices to the same version.");
    if (code == QLatin1String("STORE"))
        return LiveSyncControl::tr("This device could not keep the pairing (its key store or data folder cannot be written).");
    static const QRegularExpression word(QStringLiteral("^[A-Z_]+$"));
    return word.match(code).hasMatch() ? LiveSyncControl::tr("The join did not finish (%1).").arg(code) : code;
}

} // namespace livesync
} // namespace qb
