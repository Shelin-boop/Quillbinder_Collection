#include "ui/LiveSyncServiceControl.h"
#include "ui/JoinLinks.h"

#include "core/Launcher.h"   // (0.104.0, item 232: on every system)
#include "core/TestSwitches.h"
#include "core/WanEngine.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/collab/Authority.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/net/PeerStore.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncWallet.h"
#include "ui/MainWindowLiveSync.h"

#include "core/collab/LocalLink.h"
#include "core/collab/ServiceProtocol.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QNetworkInterface>
#include <QMessageBox>
#include <QProcess>

namespace qb {
namespace livesync {

// Windows 0.100.0 (audit WINwincode-4): the program ends because a setup program replaces it. A background service would keep
// quillbinder.exe open, so the setup could not replace it: none is started at the end, and one that runs is asked to end.
static bool g_endingForSetup = false;
static bool stopServiceOn(const QString &name, int timeoutMs);

void prepareForSetup(bool on)
{
    g_endingForSetup = on;
    if (on)
        stopServiceOn(collab::LocalLink::serverName(collab::net::DeviceIdentity::standardDir()), 10000);
}


using collab::Role;
using collab::Service;

// 0.99.0 (AU-20): the codes the pairing steps end with, as sentences for the writer
QString ServiceControl::pairingReasonText(const QString &code)
{
    if (code == QLatin1String("PAIRING_BUSY"))
        return tr("The other device is pairing with another device right now. Try again in a minute.");
    if (code == QLatin1String("PAIRING_LIMIT"))
        return tr("The other device has had too many pairing attempts. Wait a few minutes and try again.");
    if (code == QLatin1String("PAIRING_CLOSED"))
        return tr("The other device cannot be found now. Open Pair a Device... on it and try again.");
    if (code == QLatin1String("MISMATCH") || code == QLatin1String("COMMITMENT"))
        return tr("The pairing was stopped: the other device did not take part as it should. This can mean that someone on the "
                  "network is trying to listen in. Nothing was paired. Do not try again on this network; pair the devices on a "
                  "network you trust.");
    if (code == QLatin1String("LINK"))
        return tr("The connection to the other device broke before pairing finished. Check that both devices are on the same network and try again.");
    if (code == QLatin1String("STORE"))
        return tr("This device could not keep the pairing (its key store or data folder cannot be written). Check the free space and try again.");
    if (code == QLatin1String("RATE"))
        return tr("There were too many pairing attempts from this device. Wait a few minutes and try again.");
    if (code == QLatin1String("BAD_FRAME"))
        return tr("The other device sent something this device does not understand. Both devices need the same version of the program.");
    if (code == QLatin1String("PROTOCOL_VERSION"))
        return collab::Service::wireVersionText();
    if (code == QLatin1String("NOT_PAIRED"))
        return tr("The other device does not know this device. Start the pairing again.");
    // a sentence already (it has a space or lower-case letters): shown as it is; any other code: named, not hidden
    if (code.contains(QLatin1Char(' ')) || code != code.toUpper())
        return code;
    return tr("Pairing did not finish (%1).").arg(code);
}

ServiceControl::ServiceControl(Service *external, QObject *parent) : LiveSyncControl(parent)
{
    if (external) {
        m_svc = external;
    } else {
        Service::Config cfg; // the defaults: this device's identity and data folder, the listener, discovery and the windows' socket
        cfg.deviceName = prefDeviceName();
        cfg.backupDir = [] { return AppSettings::instance().backupDir; }; // the writer's backup folder and number kept, as they are then
        cfg.backupKeep = [] { return AppSettings::instance().backupKeep; };
        // the suites' switches (test builds only), as the service process reads them: several programs on one machine, each a
        // device with a port of its own, without discovery, knowing the others' addresses (the system test's family S-F)
        if (QB_TEST_ENV_SET("QB_LS_PORT"))
            cfg.port = quint16(QB_TEST_ENV("QB_LS_PORT").toUInt());
        if (QB_TEST_ENV_SET("QB_LS_NO_DISCOVERY"))
            cfg.discovery = false;
        m_svc = new Service(cfg, this);
        m_owned = true;
        if (QB_TEST_ENV_SET("QB_LS_PEERS")) // "<device id>=<address>:<port>;..."
            for (const QString &part : QB_TEST_ENV("QB_LS_PEERS").split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                const QString id = part.section(QLatin1Char('='), 0, 0), where = part.section(QLatin1Char('='), 1);
                m_svc->setPeerAddress(id, where.section(QLatin1Char(':'), 0, 0), quint16(where.section(QLatin1Char(':'), 1).toUInt()));
            }
    }
    wire();
    if (m_owned) // the last window is closed and the program ends: hosting may go on in a service process
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
            if (g_endingForSetup)   // Windows 0.100.0 (audit WINwincode-4): the setup program replaces the program now
                return;
            QString problem;
            if (!handOffHosting(QString(), &problem) && !problem.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::warning(nullptr, tr("Live Sync"), problem);
        });
}

bool ServiceControl::handOffHosting(const QString &program, QString *problem)
{
    if (!m_svc || !m_svc->isRunning() || !m_svc->keepHosting() || m_svc->hostedCount() == 0)
        return false;
    // Windows 0.100.0 (audit WINwincode-1): through the program folder's program, which starts an installed update itself with what it
    // needs (an update's own folder has no Qt DLLs). Linux 0.104.0 (item 232): the AppImage itself, so that the service has a mount of
    // its own and does not run from the mount of the window that ends now
    const QString app = program.isEmpty() ? launcher::startProgram() : program;
    if (ui::inProcessLiveSyncService() == m_svc)
        ui::setInProcessLiveSyncService(nullptr);
    const QString name = collab::LocalLink::serverName(m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir());
    m_svc->stop(); // its listener, its socket and the projects' claims are free for the service process
    // 0.99.0 (AU-16): a process that was started is not yet a service that runs: its answer on the device's socket is the success
    bool served = false;
    if (QProcess::startDetached(app, {QStringLiteral("--live-sync-service")})) {
        QElapsedTimer t;
        t.start();
        // (0.103.0: with a Quillbinder PIN the service asks for it first, in a window of its own)
        const int limit = crypto::KeyStore::place() == crypto::KeyStore::Place::Pin ? 180000 : 20000;
        while (!(served = collab::LocalServer::isServed(name, 200)) && t.elapsed() < limit) {
            QEventLoop l;
            QTimer::singleShot(100, &l, &QEventLoop::quit);
            l.exec();
        }
    }
    if (!served && problem)
        *problem = tr("Live Sync could not keep hosting after the last window was closed: its service did not start. The other devices "
                      "cannot reach the projects of this device until you start the program again.");
    return served;
}

// asks the service that answers on `name` to end (W_STOP); true when none answers any more. A service that is not a background
// service ("stopping" false: another program's window runs it) is not ended and the answer is false.
static bool stopServiceOn(const QString &name, int timeoutMs)
{
    if (!collab::LocalServer::isServed(name, 300))
        return true; // none runs
    collab::LocalLink *link = collab::LocalLink::connectTo(name);
    QElapsedTimer t;
    t.start();
    while (link->state() == collab::net::Link::State::Connecting && t.elapsed() < 2000) {
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    bool stopping = false, answered = false;
    QObject::connect(link, &collab::net::Link::frameReceived, link, [&](const collab::net::Frame &f) {
        bool ok = false;
        const QJsonObject m = f.kind == collab::net::Frame::Json ? f.object(&ok) : QJsonObject();
        if (ok && collab::local::typeOf(m) == QLatin1String(collab::local::PONG) && m.value(QStringLiteral("re")).toString() == QLatin1String("stop")) {
            answered = true;
            stopping = m.value(QStringLiteral("stopping")).toBool();
        }
    });
    if (link->state() == collab::net::Link::State::Ready)
        link->send(collab::net::Frame::json(collab::local::msg(collab::local::STOP, {{"id", "stop"}})));
    t.restart();
    while (!answered && t.elapsed() < 2000 && link->state() == collab::net::Link::State::Ready) {
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    delete link;
    if (!stopping)
        return false; // another program runs the service: it is not ours to end
    t.restart();
    while (collab::LocalServer::isServed(name, 200) && t.elapsed() < timeoutMs) {
        QEventLoop l;
        QTimer::singleShot(50, &l, &QEventLoop::quit);
        l.exec();
    }
    return !collab::LocalServer::isServed(name, 200);
}

bool ServiceControl::takeBackFromServiceProcess(int timeoutMs)
{
    const QString dir = m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir();
    // LIVESYNC-15: a background service of 0.99.0 that kept running over the update listens on the old name (the temporary
    // folder); it holds the hosting of the projects, so it is asked to end as well
    const QString legacy = collab::LocalLink::legacyServerName(dir);
    const bool oldGone = legacy.isEmpty() || stopServiceOn(legacy, timeoutMs);
    return stopServiceOn(collab::LocalLink::serverName(dir), timeoutMs) && oldGone;
}

ServiceControl::~ServiceControl()
{
    if (ui::inProcessLiveSyncService() == m_svc)
        ui::setInProcessLiveSyncService(nullptr);
    if (m_owned && m_svc)
        m_svc->stop();
}

void ServiceControl::wire()
{
    connect(m_svc, &Service::pairingCodeReady, this, [this](const QString &code, const QString &name, bool) { emit pairingCode(name, code); });
    connect(m_svc, &Service::pairingFinished, this, [this](bool ok, const QString &why) {
        emit pairingFinished(ok, ok ? tr("The devices are paired.") : (why.isEmpty() ? tr("Pairing did not finish.") : pairingReasonText(why)));
        emit discoveredChanged();
    });
    connect(m_svc, &Service::discoveredChanged, this, &LiveSyncControl::discoveredChanged);
    connect(m_svc, &Service::remoteProjectsChanged, this, &LiveSyncControl::discoveredChanged);
    connect(m_svc, &Service::editAsked, this, [this](const QString &uuid, const QString &resource, const QString &asker) { emit editAsked(uuid, resource, asker); });
    connect(m_svc, &Service::editAskEnded, this, &LiveSyncControl::editAskEnded);
    connect(m_svc, &Service::unknownHostRefused, this, &LiveSyncControl::foundUnknownHostRefused);
    connect(m_svc, &Service::folderTouched, this, &LiveSyncControl::folderTouched);
    connect(m_svc, &Service::projectChanged, this, [this](const QString &uuid) { emit accessChanged(uuid); });
    connect(m_svc, &Service::devicesChanged, this, &LiveSyncControl::discoveredChanged);
    connect(m_svc, &Service::wanChanged, this, &LiveSyncControl::wanChanged);
    connect(m_svc, &Service::wanNoDirectPath, this, &LiveSyncControl::wanNoDirectPath);
    // 1.0 (card N4): joining over the internet with a join code
    connect(m_svc, &Service::joinAsked, this, &LiveSyncControl::joinAsked);
    connect(m_svc, &Service::joinAskEnded, this, [this](const QString &uuid, const QString &name, bool joined) {
        emit joinAskEnded(uuid, name, joined);
        emit accessChanged(uuid);
        emit discoveredChanged();
    });
    // 0.103.0 (item 214): a paired device asks to join
    connect(m_svc, &Service::accessAsked, this, &LiveSyncControl::accessAsked);
    connect(m_svc, &Service::accessAskEnded, this, &LiveSyncControl::accessAskEnded);
    // 0.112.0: a server asks this device to open the locks of its encrypted projects
    connect(m_svc, &Service::vaultAsked, this, [this](const QString &server, const QString &name, const QString &kind, const QString &needsKey) {
        VaultQuestion ask{server, name, kind, needsKey, {}};
        for (const Service::VaultQuestion &q : m_svc->vaultQuestions()) // 0.115.0: what it is about
            if (q.server == server && q.kind == kind)
                ask.change = q.change;
        emit vaultAsked(ask);
    });
    connect(m_svc, &Service::vaultAskEnded, this, &LiveSyncControl::vaultAskEnded);
    connect(m_svc, &Service::joinAskFinished, this, [this](bool ok, const QString &, const QString &uuid, const QString &folderOrReason) {
        if (ok)
            followJoin(uuid, folderOrReason);
        else
            emit joinFinished(uuid, false, askReasonText(folderOrReason));
    });
    // 0.113.0: a device that waited for access to an encrypted project has it now: the copy is followed to its end (also after a new start)
    connect(m_svc->keyAccess(), &collab::KeyAccess::waitChanged, this, [this](const QString &uuid) {
        collab::RegistryEntry e;
        if (!m_svc->keyAccess()->waitsFor(uuid) && !m_joins.contains(uuid) && m_svc->clientSession(uuid) && m_svc->registry()->find(uuid, &e))
            followJoin(uuid, e.folder);
    });
    connect(m_svc, &Service::codeJoinStep, this, [this](const QString &step) {
        if (step == QLatin1String("CONNECTING"))
            emit joinProgress(m_codeUuid, 3, tr("Connecting to the host through the sync server..."));
        else if (step == QLatin1String("ASKING"))
            emit joinProgress(m_codeUuid, 6, tr("Waiting for the host to let this device in..."));
        else if (step == QLatin1String("COPYING"))
            emit joinProgress(m_codeUuid, 10, tr("Copying the project..."));
    });
    connect(m_svc, &Service::codeJoinFinished, this, [this](bool ok, const QString &uuid, const QString &folderOrReason) {
        m_codeUuid.clear();
        if (!ok) {
            if (folderOrReason == QLatin1String("NO_DIRECT_PATH"))
                emit wanNoDirectPath(tr("the host"));
            emit joinFinished(uuid, false, codeJoinReasonText(folderOrReason));
            return;
        }
        followJoin(uuid, folderOrReason);
    });
    // the status icons: every change that can change them
    for (auto sig : {&Service::projectsChanged, &Service::devicesChanged, &Service::wanChanged})
        connect(m_svc, sig, this, &LiveSyncControl::netChanged);
    connect(m_svc, &Service::projectChanged, this, &LiveSyncControl::netChanged);
}

void ServiceControl::answerJoin(bool allow, AccessEntry::Role role)
{
    m_svc->answerJoin(allow, role == AccessEntry::Reader ? collab::Role::Reader : collab::Role::Editor);
}

void ServiceControl::joinWithCode(const QString &codeOrLink)
{
    collab::JoinCode code;
    QString why;
    if (!collab::parseJoinCode(codeOrLink, &code, &why)) {
        emit joinFinished(QString(), false, why);
        return;
    }
    if (!m_svc->isRunning()) {
        emit joinFinished(code.uuid, false, tr("Live Sync is off. Turn it on in File > Options > Live Sync first."));
        return;
    }
    // the code's server: the program's (the same address and key), or the project's own on this device. What the server lets this device
    // in by goes into the key store; 0.115.0: a login of its own that this device has for that server stays (the code carries the
    // host's), and the program's server gets the code's when it has none (its address alone was typed in, and it asks for one)
    const collab::WanServer program = programWanServer();
    const bool programs = code.server.key() == program.key();
    if (!code.server.secret.isEmpty() && prefWanUser(code.server.host).isEmpty() && (!programs || wanSecret(code.server.host).isEmpty())) {
        if (!setWanSecret(code.server.host, code.server.secret, &why)) {
            emit joinFinished(code.uuid, false, why);
            return;
        }
        if (programs)
            wanSettingsChanged();
    }
    if (!m_svc->wanOn()) { // (joining over the internet needs it: the writer chose to join)
        setWanEnabled(true);
        if (!m_svc->wanOn()) {
            emit joinFinished(code.uuid, false, m_wanError.isEmpty() ? tr("Sync over the internet could not be switched on.") : m_wanError);
            return;
        }
    }
    m_codeUuid = code.uuid;
    if (!m_svc->joinWithCode(code, &why)) {
        m_codeUuid.clear();
        emit joinFinished(code.uuid, false, why);
    }
}

LiveSyncControl::NetState ServiceControl::netState(const QString &uuid) const
{
    return netStateFromJson(m_svc->netJson(uuid));
}

// ---------------------------------------------------------------- Live Sync over the internet (1.0, card N3)

collab::Service::WanConfig wanConfigFromSettings(bool on, QString *error)
{
    collab::Service::WanConfig c;
    c.server = on ? programWanServerToConnect() : programWanServer(); // (item 198)
    c.secretFor = [](const QString &host) { return wanSecret(host); };
    c.testFlags = QB_TEST_ENV("QB_WAN_TEST_FLAGS").toInt(); // (a suite's device without a direct path)
    if (!on)
        return c;
    QString why;
    if (!wan::deviceKey(crypto::KeyStore::system(), &c.key, &why)) {
        if (error)
            *error = why;
        return c;
    }
    c.on = true;
    return c;
}

void ServiceControl::applyWan()
{
    m_wanError.clear();
    const bool want = prefWanOn() && m_svc->isRunning();
    collab::Service::WanConfig c = wanConfigFromSettings(want, &m_wanError);
    QString err;
    if (!m_svc->setWan(c, &err) && !err.isEmpty())
        m_wanError = err;
    if (want && !m_svc->wanOn())
        setPrefWanOn(false); // (it could not start: off, with the reason shown)
    joinlink::follow(m_svc->wanOn()); // (1.0, card N4) the link handler while WAN is on, if the writer wanted it
    emit wanChanged();
}

void ServiceControl::setWanEnabled(bool on)
{
    setPrefWanOn(on);
    if (waiting()) { // 0.103.0 (item 212): Live Sync has not started yet: it starts now, over the internet too; switched off, it waits on
        if (on)
            wake();
        emit wanChanged();
        return;
    }
    applyWan();
}

void ServiceControl::wanSettingsChanged()
{
    if (m_svc->wanOn())
        applyWan();
    else
        emit wanChanged();
}

WanInfo ServiceControl::wanInfo() const
{
    const collab::Service::WanState st = m_svc->wanState();
    WanInfo w;
    w.on = st.on;
    w.id = st.id;
    w.server = st.server.isEmpty() ? programWanServer().host : st.server;
    w.relay = st.relay;
    w.relayText = st.relayText;
    w.addresses = st.addresses;
    w.publicV4 = st.publicV4;
    w.publicV6 = st.publicV6;
    w.noDirect = st.noDirect;
    w.error = m_wanError.isEmpty() ? st.error : m_wanError;
    return w;
}

collab::WanServer ServiceControl::projectServer(const QString &uuid) const
{
    collab::RegistryEntry e;
    collab::WanServer s;
    if (m_svc->registry() && m_svc->registry()->find(uuid, &e) && !e.wanHost.isEmpty()) {
        s.host = e.wanHost;
        s.pin = e.wanPin;
    }
    return s;
}

bool ServiceControl::setProjectServer(const QString &uuid, const collab::WanServer &server, QString *error)
{
    if (!m_svc->isRunning()) {
        if (error)
            *error = tr("Live Sync is not running.");
        return false;
    }
    if (server.isSet() && !server.secret.isEmpty() && !setWanSecret(server.host, server.secret, error))
        return false;
    const bool ok = m_svc->setProjectServer(uuid, server.host, server.pin, error);
    emit accessChanged(uuid);
    return ok;
}

void ServiceControl::startIfEnabled()
{
    resetWanAtStart(); // 1.0 (card N3): WAN is off after a restart unless the writer keeps it on
    if ((prefEnabled() || prefTryAgain()) && !m_svc->isRunning()) {
        setPrefEnabled(true);
        if (prefTryAgain()) // (a start of an older version that failed: Live Sync stayed switched on)
            setPrefTryAgain(false);
        m_waiting = true;
        emit enabledChanged();
        // 0.112.0: a server with locks for encrypted projects was set up by the writer to be opened by this device, and it can ask at any time: it
        // is not made to wait for a shared project here. (A little later: the program's window comes first.)
        const QList<collab::net::PeerRecord> peers = collab::net::PeerStore(m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir()).peers();
        if (std::any_of(peers.begin(), peers.end(), [](const collab::net::PeerRecord &r) { return !r.vaultOf.isEmpty(); }))
            QTimer::singleShot(kServerWakeMs, this, [this] {
                if (waiting())
                    wake();
            });
    }
}

bool ServiceControl::wake()
{
    if (m_svc->isRunning())
        return true;
    if (!m_waiting || m_waking) // (switched off; or it is starting just now and the event loop runs meanwhile)
        return false;
    m_waking = true;
    // the passphrases of the shared encrypted projects that are kept in no key store (0.99.0, AU-16): asked before the service
    // opens the projects
    if (m_owned)
        unlockSharedProjects(m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir());
    const bool ok = startService();
    m_waking = false;
    if (ok)
        m_waiting = false;
    emit enabledChanged();
    return ok;
}

bool ServiceControl::startService()
{
    m_unavailable.clear();
    QString err;
    if (m_owned) {
        const QString legacy = collab::LocalLink::legacyServerName(m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir());
        if (!legacy.isEmpty() && collab::LocalServer::isServed(legacy, 200))
            stopServiceOn(legacy, 5000); // LIVESYNC-15: a 0.99.0 service that survived the update (it holds the hosting)
    }
    if (!m_svc->start(&err) && m_owned && err.contains(QLatin1String("already")) && takeBackFromServiceProcess()) {
        err.clear();
        m_svc->start(&err); // the hosting a service process kept goes on here
    }
    if (!m_svc->isRunning()) {
        m_unavailable = err.contains(QLatin1String("already")) ? tr("Another program of this device runs Live Sync's service.") : err;
        return false;
    }
    m_svc->setKeepHosting(prefKeepHosting());
    ui::setInProcessLiveSyncService(m_svc);
    applyWan(); // 1.0 (card N3): over the internet too, when it is on
    return true;
}

void ServiceControl::setEnabled(bool on)
{
    if (m_waking) // (the key store or the PIN is asked for just now)
        return;
    setPrefEnabled(on);
    if (prefTryAgain())
        setPrefTryAgain(false);
    m_unavailable.clear();
    m_waiting = false;
    if (on && !m_svc->isRunning()) {
        emit aboutToStart();
        if (!startService())
            setPrefEnabled(false);
    } else if (!on && m_svc->isRunning()) {
        emit aboutToStop(); // (rc8, item 274: the windows hand over what was typed in their shared projects first)
        if (ui::inProcessLiveSyncService() == m_svc)
            ui::setInProcessLiveSyncService(nullptr);
        m_svc->stop();
    }
    emit enabledChanged();
}

void ServiceControl::setDeviceName(const QString &name)
{
    setPrefDeviceName(name);
    m_svc->setDeviceName(prefDeviceName());
}

void ServiceControl::setKeepHosting(bool on)
{
    setPrefKeepHosting(on);
    m_svc->setKeepHosting(on);
}

QStringList ServiceControl::addresses() const
{
    QStringList l;
    for (const QHostAddress &a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback())
            l << a.toString();
    return l;
}

QString ServiceControl::protocolText() const { return m_svc->isRunning() ? tr("Live Sync 1, TLS 1.3") : QString(); }

void ServiceControl::removeDevice(const QString &deviceId) { m_svc->removeDevice(deviceId); }

QList<DiscoveredDevice> ServiceControl::discovered() const
{
    QList<DiscoveredDevice> l;
    for (const Service::DiscoveredPeer &p : m_svc->discovered()) {
        DiscoveredDevice d;
        d.key = p.key;
        d.name = p.name;
        d.address = p.address;
        d.pairingOpen = p.pairingOpen;
        d.paired = p.paired;
        l << d;
    }
    return l;
}

void ServiceControl::openPairingWindow()
{
    QString why;
    if (!m_svc->openPairing(&why))
        emit pairingFinished(false, pairingReasonText(why));
    emit pairingWindowChanged();
}

void ServiceControl::closePairingWindow()
{
    m_svc->closePairing();
    emit pairingWindowChanged();
}

void ServiceControl::pairWith(const QString &key)
{
    for (const Service::DiscoveredPeer &p : m_svc->discovered())
        if (p.key == key) {
            m_svc->pairWith(p.address, p.port);
            return;
        }
    emit pairingFinished(false, tr("The device is not found in the network any more."));
}

void ServiceControl::pairWithAddress(const QString &address)
{
    const QString host = address.section(QLatin1Char(':'), 0, 0).trimmed();
    const quint16 port = address.contains(QLatin1Char(':')) ? quint16(address.section(QLatin1Char(':'), 1).toUInt()) : collab::net::TlsServer::kPreferredPort;
    m_svc->pairWith(host, port);
}

bool ServiceControl::shareProject(const QString &folder, QString *error)
{
    const QString uuid = m_svc->shareProject(folder, error);
    emit accessChanged(uuid);
    return !uuid.isEmpty();
}

LiveSyncControl::EarlierSharing ServiceControl::earlierSharing(const QString &folder) const
{
    const Service::EarlierSharing s = m_svc->earlierSharing(folder);
    EarlierSharing e;
    e.there = s.there && !s.paired;
    e.sameName = s.sameName;
    e.hostName = s.hostName;
    e.last = s.last;
    return e;
}

bool ServiceControl::putEarlierSharingAside(const QString &folder, QString *error) { return m_svc->putEarlierSharingAside(folder, error); }

QList<RemoteProject> ServiceControl::remoteProjects() const
{
    // asking the paired devices is done in the background when the list is read and is some seconds old
    // (0.103.0: every 10 seconds at most; a host takes ten connections a minute from one device, and 4 seconds used them up: while the
    // Join window was open the join itself had to wait)
    if (m_svc->isRunning() && (!m_fetched.isValid() || m_fetched.elapsed() > 10000)) {
        m_fetched.start();
        QMetaObject::invokeMethod(m_svc, [svc = m_svc] { svc->fetchRemoteProjects(); }, Qt::QueuedConnection);
    }
    QList<RemoteProject> l;
    for (const Service::RemoteProject &r : m_svc->remoteProjects()) {
        RemoteProject p;
        p.uuid = r.uuid;
        p.title = r.title;
        p.hostDeviceId = r.hostDeviceId;
        p.hostName = r.hostName;
        p.hostOnline = true;
        l << p;
    }
    return l;
}

QList<LiveSyncControl::CannotOpen> ServiceControl::cannotOpen() const
{
    QList<CannotOpen> l;
    if (!m_svc->isRunning())
        return l;
    for (const Service::JoinedTrouble &t : m_svc->joinedTrouble()) {
        CannotOpen c{t.uuid, t.title, t.folder, t.hostName, CannotOpen::Damaged};
        switch (t.why) {
        case Service::JoinedTrouble::Gone: c.why = CannotOpen::Gone; break;
        case Service::JoinedTrouble::NoKey: c.why = CannotOpen::NoKey; break;
        case Service::JoinedTrouble::Waiting: c.why = CannotOpen::Waiting; break;
        case Service::JoinedTrouble::Damaged: break;
        }
        l << c;
    }
    return l;
}

void ServiceControl::leaveCopy(const QString &uuid)
{
    m_svc->stopSharing(uuid);
    m_fetched.invalidate(); // (the project is offered again: the devices are asked now)
    emit discoveredChanged();
}

void ServiceControl::join(const QString &deviceId, const QString &uuid)
{
    Service::RemoteProject rp;
    bool found = false;
    for (const Service::RemoteProject &r : m_svc->remoteProjects())
        if (r.uuid == uuid && r.hostDeviceId == deviceId) {
            rp = r;
            found = true;
        }
    if (!found) {
        emit joinFinished(uuid, false, tr("The project is not offered by that device any more."));
        return;
    }
    QString err;
    emit joinProgress(uuid, 10, tr("Connecting..."));
    const QString folder = m_svc->joinProject(deviceId, uuid, rp.title, rp.address, rp.port, &err);
    if (folder.isEmpty()) {
        emit joinFinished(uuid, false, err);
        return;
    }
    followJoin(uuid, folder);
}

// ---- 0.103.0: a paired device asks to join (item 214), a device is invited while it is paired (item 213)

QList<QPair<QString, QString>> ServiceControl::reachableHosts() const
{
    QList<QPair<QString, QString>> l;
    for (const Service::RemoteHost &h : m_svc->remoteHosts())
        l.append({h.deviceId, h.name});
    return l;
}

void ServiceControl::askToJoin(const QString &deviceId)
{
    QString why;
    if (!m_svc->askToJoin(deviceId, &why))
        emit joinFinished(QString(), false, why);
}

void ServiceControl::answerAccessAsk(const QString &deviceId, const QString &uuid, AccessEntry::Role role)
{
    m_svc->answerAccessAsk(deviceId, uuid, role == AccessEntry::Editor ? Role::Editor : role == AccessEntry::Reader ? Role::Reader : Role::None);
    emit accessChanged(uuid);
}

void ServiceControl::setPairingAccess(const QString &uuid, AccessEntry::Role role)
{
    m_svc->setPairingAccess(uuid, role == AccessEntry::Editor ? Role::Editor : role == AccessEntry::Reader ? Role::Reader : Role::None);
}

void ServiceControl::followJoin(const QString &uuid, const QString &folder)
{
    // done when the copy is complete (or the service says it cannot)
    if (QTimer *old = m_joins.take(uuid))
        old->deleteLater();
    auto *timer = new QTimer(this);
    m_joins.insert(uuid, timer);
    // (held by the connection: a follow that is replaced by a newer one for the same project leaves nothing behind)
    auto since = std::make_shared<QElapsedTimer>();
    since->start();
    auto offlineSince = std::make_shared<qint64>(-1);
    connect(timer, &QTimer::timeout, this, [this, uuid, folder, timer, since, offlineSince] {
        collab::ClientSession *c = m_svc->clientSession(uuid);
        const collab::ProjectStatus st = m_svc->statusModel()->project(uuid);
        const qint64 waited = since->elapsed();
        const bool offline = c && c->state() == collab::ClientSession::State::Offline;
        if (!offline)
            *offlineSince = -1;
        else if (*offlineSince < 0)
            *offlineSince = waited;
        switch (joinStep(c != nullptr, c && c->state() == collab::ClientSession::State::Failed,
                         c && c->state() == collab::ClientSession::State::Ready && c->replicaReady(), waited,
                         offline ? waited - *offlineSince : 0)) {
        case JoinStep::Done:
            emit joinFinished(uuid, true, folder);
            break;
        case JoinStep::Failed:
            emit joinFinished(uuid, false, st.problemText.isEmpty() ? tr("The host did not let this device in.") : problemSentence(st.problemText));
            break;
        case JoinStep::NeverStarted:
            emit joinFinished(uuid, false, tr("The copy did not start. Try joining again."));
            break;
        case JoinStep::HostGone:
            emit joinFinished(uuid, false, tr("The host cannot be reached any more. Try joining again later."));
            break;
        case JoinStep::Wait:
            if (c && c->needsKey()) { // 0.113.0: an encrypted project with a key of its own: the other device's writer is asked
                since->restart();
                emit joinProgress(uuid, 10, tr("Waiting for one of the project's devices to let this one in..."));
                return;
            }
            // (the bar moves on slowly and stops short of the end: a large project over the internet may take many minutes)
            emit joinProgress(uuid, int(qMin<qint64>(90, 10 + waited / 1000)), tr("Copying the project..."));
            return;
        }
        m_joins.remove(uuid);
        timer->deleteLater();
    });
    timer->start(500);
}

ServiceControl::JoinStep ServiceControl::joinStep(bool haveSession, bool sessionFailed, bool copyWhole, qint64 waitedMs, qint64 offlineMs)
{
    if (haveSession && copyWhole)
        return JoinStep::Done;
    if (haveSession && sessionFailed)
        return JoinStep::Failed;
    if (!haveSession && waitedMs >= 60000)
        return JoinStep::NeverStarted;
    if (haveSession && offlineMs >= 5 * 60000)
        return JoinStep::HostGone;
    return JoinStep::Wait;
}

QList<AccessEntry> ServiceControl::access(const QString &uuid) const
{
    QList<AccessEntry> l;
    collab::RegistryEntry e;
    if (!m_svc->registry() || !m_svc->registry()->find(uuid, &e))
        return l;
    const collab::Authority *a = m_svc->authority(uuid);
    const bool encrypted = crypto::settingsOf(e.folder).isEncryptedFolder();
    for (const collab::net::PeerRecord &r : m_svc->peers()->peers()) {
        // (0.112.0: a server has two names, one for encrypted projects and one for the others)
        if (r.server && !r.legacy && r.vaultOf.isEmpty() == encrypted && !e.access.contains(r.deviceId()) && e.hostDeviceId != r.deviceId())
            continue;
        AccessEntry ae;
        ae.deviceId = r.deviceId();
        ae.name = r.name;
        const QString role = e.access.value(ae.deviceId).toString();
        ae.role = role == QLatin1String("editor") ? AccessEntry::Editor : role == QLatin1String("reader") ? AccessEntry::Reader : AccessEntry::None;
        for (const collab::DeviceStatus &d : m_svc->statusModel()->devices())
            if (d.deviceId == ae.deviceId)
                ae.online = d.online;
        ae.mayHost = !a || a->membership().mayHost(ae.deviceId) || !a->membership().isMember(ae.deviceId);
        l << ae;
    }
    return l;
}

void ServiceControl::setAccess(const QString &uuid, const QString &deviceId, AccessEntry::Role role)
{
    // (0.112.0: a server for encrypted projects takes one only when it is encrypted to its key: that comes first)
    if (const crypto::ServerKey key = m_svc->serverKeyOf(deviceId); role != AccessEntry::None && !key.fingerprint.isEmpty()) {
        QString why;
        if (!m_svc->setServerKey(uuid, key, &why)) {
            emit m_svc->notice(tr("The project cannot be given to \"%1\": %2").arg(key.name, why));
            emit accessChanged(uuid);
            return;
        }
    }
    m_svc->setAccess(uuid, deviceId, role == AccessEntry::Editor ? Role::Editor : role == AccessEntry::Reader ? Role::Reader : Role::None);
    emit accessChanged(uuid);
}

QString ServiceControl::mainServer(const QString &uuid) const
{
    const collab::Authority *a = m_svc->authority(uuid);
    const collab::Member *m = a ? a->membership().find(a->mainServer()) : nullptr;
    return m ? m->name : QString();
}

void ServiceControl::transferHosting(const QString &uuid, const QString &deviceId)
{
    QString why;
    // 0.116.0: the writer decides which device is the main one of a project with a server, as on the server's page. Else the server would have it back a moment later.
    if (const collab::Authority *a = m_svc->authority(uuid);
        a && a->isHost() && a->mainServer() != deviceId && (!a->mainServer().isEmpty() || m_svc->isServer(deviceId)) && !m_svc->setPriority(uuid, {deviceId}, &why)) {
        emit m_svc->notice(tr("Hosting cannot be handed over now: %1").arg(why));
        return;
    }
    if (!m_svc->transferHosting(uuid, deviceId, &why))
        emit m_svc->notice(tr("Hosting cannot be handed over now: %1").arg(why));
}

// ---------------------------------------------------------------- 0.111.0: "Put on the Server"

QList<LiveSyncControl::ServerDevice> ServiceControl::servers() const
{
    // (while Live Sync waits to be used its list of devices is not read yet: the file has it)
    std::unique_ptr<collab::net::PeerStore> own;
    const collab::net::PeerStore *peers = m_svc->peers();
    if (!peers) {
        if (!m_waiting)
            return {};
        own = std::make_unique<collab::net::PeerStore>(m_svc->dir().isEmpty() ? collab::net::DeviceIdentity::standardDir() : m_svc->dir());
        peers = own.get();
    }
    QList<ServerDevice> l;
    for (const collab::net::PeerRecord &r : collab::PutOnServer::servers(*peers))
        l.append({r.deviceId(), r.name});
    return l;
}

QString ServiceControl::putOnServerRefusal(const QString &folder, const QString &deviceId) const
{
    return collab::PutOnServer::refusalText(collab::PutOnServer::refusal(*m_svc, folder, deviceId));
}

bool ServiceControl::putOnServer(const QString &folder, const QString &deviceId, QString *error)
{
    using collab::PutOnServer;
    if (!m_put) {
        m_put = new PutOnServer(m_svc, this);
        connect(m_put, &PutOnServer::progress, this, [this](PutOnServer::Step s) {
            m_putStep = s == PutOnServer::Step::Calling ? 0 : s == PutOnServer::Step::Copying ? 1 : s == PutOnServer::Step::HandingOver ? 2 : 3;
            emit putOnServerStep(m_putStep);
        });
        connect(m_put, &PutOnServer::finished, this, [this](bool ok, const QString &code) {
            QString text;
            if (ok)
                text = tr("Done. The server hosts the project now. You can go on writing here and on your other devices.");
            else if (code == QLatin1String("NO_ANSWER"))
                text = tr("The server did not answer. Nothing is lost: the project is shared, and the server takes it by itself as soon as it can reach this "
                          "device while Quillbinder runs. Check that the server is on, and that both are in the same network.");
            else if (code == QLatin1String("ENDED"))
                text = tr("The project is not shared any more, so the server did not take it.");
            else if (code == QLatin1String("CLOSED"))
                text = tr("The server's locks for encrypted projects were closed meanwhile, so it did not take the project yet. It does so by itself when they "
                          "are open again and Quillbinder runs on this device.");
            else
                text = tr("Live Sync was switched off, so the server did not take the project yet. It does so by itself when Live Sync runs again on this "
                          "device.");
            emit accessChanged(m_put->uuid());
            emit putOnServerFinished(ok, text);
        });
    }
    const bool ok = m_put->start(folder, deviceId, error);
    emit accessChanged(ok ? m_put->uuid() : QString());
    return ok;
}

QString ServiceControl::puttingOnServer(int *step) const
{
    if (step)
        *step = m_putStep;
    return m_put && m_put->isRunning() ? m_put->uuid() : QString();
}

QPair<int, int> ServiceControl::puttingFiles() const { return m_put ? qMakePair(m_put->done(), m_put->total()) : qMakePair(0, 0); }

QList<LiveSyncControl::VaultQuestion> ServiceControl::vaultQuestions() const
{
    QList<VaultQuestion> l;
    for (const Service::VaultQuestion &q : m_svc->vaultQuestions())
        l.append({q.server, q.name, q.kind, q.needsKey, q.change});
    return l;
}

void ServiceControl::answerVault(const QString &server, const QString &kind, bool allow) { m_svc->answerVault(server, kind, allow); }

static DraftInfo::What whatOf(Service::DraftEntry::What w)
{
    return w == Service::DraftEntry::Text ? DraftInfo::Text : w == Service::DraftEntry::Snapshots ? DraftInfo::Snapshots : DraftInfo::Other;
}

QList<DraftInfo> ServiceControl::drafts(const QString &uuid) const
{
    QList<DraftInfo> l;
    for (const Service::DraftEntry &e : m_svc->drafts(uuid)) {
        DraftInfo d;
        d.id = e.id;
        d.uuid = e.uuid;
        d.docId = e.docId;
        d.docTitle = e.docTitle.isEmpty() ? e.docId : e.docTitle;
        d.when = QDateTime::fromMSecsSinceEpoch(e.whenMs);
        d.reason = e.reason == QLatin1String("split")   ? tr("made after the split")
                   : e.reason == QLatin1String("older") ? tr("newer than the host's state")
                   : e.reason == QLatin1String("BASE_MISMATCH") ? tr("changed on another device at the same time")
                                                                : tr("not sent before the takeover");
        d.what = whatOf(e.what);
        l << d;
    }
    return l;
}

void ServiceControl::deleteDraft(const QString &id)
{
    if (!m_svc->deleteDraft(id))
        emit draftNote(tr("The draft could not be deleted."));
    emit draftsChanged();
}

// Compare, Keep as Copy and Take Over need the project open in a window of this program (the text goes in as a change of the
// shared project): the window that has it open carries the action out
void ServiceControl::draftAction(DraftAction::Kind kind, const QString &id)
{
    const Service::DraftContent c = m_svc->draftContent(id);
    if (!c.ok) {
        emit draftNote(c.why.isEmpty() ? tr("This draft cannot be used.") : c.why);
        return;
    }
    DraftAction a;
    a.kind = kind;
    a.uuid = c.uuid;
    a.docId = c.docId;
    a.docTitle = c.docTitle;
    a.text = c.text;
    a.rtf = c.rtf;
    a.title = c.title;
    a.what = whatOf(c.what);
    a.ops = c.ops;
    a.files = c.files;
    emit draftActionRequested(&a);
    if (!a.handled)
        emit draftNote(tr("Open the project \"%1\" in a window first: the draft's text is taken into it from there.").arg(m_svc->statusModel()->project(c.uuid).title));
}

} // namespace livesync
} // namespace qb
