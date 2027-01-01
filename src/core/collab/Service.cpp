#include "core/collab/Service.h"
#include "core/PathSafety.h"
#include "core/collab/CoOp.h"
#include "core/collab/HostBackup.h"

#include "core/Project.h"
#include "core/TestSwitches.h"
#include "core/crypto/Vault.h"
#include "core/collab/proto/Messages.h"
#include "core/SafeSave.h"
#include "core/collab/PathClass.h"
#include "core/collab/Reseal.h"
#include "core/collab/ScopedLink.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/ServiceProtocol.h"
#include "core/collab/net/RunningTime.h"
#include "core/WanEngine.h"

#include <algorithm>
#include <QCoreApplication>
#include <cstdio>
#include <cstdlib>
#include <QCryptographicHash>
#include <QDomDocument>
#include <QEventLoop>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QPointer>
#include <QRandomGenerator>
#include <QStorageInfo>

namespace qb {
namespace collab {

using net::Frame;
using net::Link;
using net::MemLink;
using net::PeerInfo;
using net::TlsLink;
using net::TrustPolicy;

// ---------------------------------------------------------------- the parts of the service

// 1.0 (card N4): the other device's join with a code, while it runs
struct Service::CodeJoin {
    JoinCode code;
    QPointer<TlsLink> link;    // the pairing, then the question for the project list
    QString hostDevice;        // known once paired
    QString title;
    bool paired = false;
};

// 0.103.0 (item 214): this device's question to a paired one, while it waits for the answer
struct Service::AskJoin {
    QPointer<TlsLink> link;
    QString deviceId, address;
    quint16 port = 0;
    JoinCode code;             // valid: a join code of a host that is paired already
    QList<Address> more;       // where else the device may be reached, when this address does not lead to it
    QString id;                // of the question, on this device
    QString message;           // the id of the message that asks
};

struct Service::MeshPeer {
    QPointer<TlsLink> link;    // the one connection that is Ready
    QPointer<TlsLink> dialing; // our attempt
    bool outgoing = false;
    qint64 nextTry = 0;
    int tries = 0, turn = 0;
    qint64 lastFrame = 0;
};

namespace {
constexpr int kHostRetryMs = 15000;   // a project that could not be hosted is tried again this often
constexpr int kOwnHostRetryMs = 5000; // the windows of the host join their own host again after this time
}

struct Service::Proj {
    RegistryEntry entry;
    std::unique_ptr<KnownFiles> known; // 0.114.0: what Live Sync itself put into the folder; the sessions below use it
    qint64 strangersTold = -1;         // when the writer was told last that another program writes there
    QString folderNote;                // ... what was said then, until a window shows it
    std::unique_ptr<HostSession> host;
    std::unique_ptr<ProjectHostBackend> backend;
    std::unique_ptr<HostBackup> jobs;           // the host's backups and snapshot jobs (package 8); gone before the host
    std::unique_ptr<HostJobsClient> jobsClient; // a replica's side of them: the backup state and the snapshot calls
    std::unique_ptr<vault::Scope> scope; // the host's folder is in the vault while it is hosted (an encrypted project)
    std::unique_ptr<ClientSession> client; // a replica's session, or the loopback session of a hosted project
    QPointer<TlsLink> link;                // a client's connection to its host
    QPointer<MemLink> loop;                // the host's loopback end
    QTimer retry;
    int tries = 0;
    int addressTurn = 0;
    QString problem;                       // why it does not run (a host that could not start ...)
    QString storageProblem;                // 0.99.0 (AU-18): why the host takes no changes now (its drive is full ...); gone with the next commit
    int storageTries = 0;                  // how many times in a row the host's answer was the same kind of "not now"
    QSet<QString> online;                  // device ids of the joined peers (a host)
    QHash<QString, QString> peerNames;     // device id -> name
    QHash<QString, QString> lastNote;
    // who hosts (package 6)
    std::unique_ptr<HostingBackend> hb;
    std::unique_ptr<Authority> auth;
    std::unique_ptr<CommitLedger> ledger;
    QPointer<Link> rawLink;                // the old host's connection after this device took over (carries the hand-over's last message)
    QString rawPeer;
    bool retired = false;                  // a host that handed over: commits are refused until it follows the new host
    QStringList notices;
    QStringList toRenew;                   // 0.113.0: files of Live Sync in the folder that are encrypted to a key from before (renewLocalFiles)
    bool renewing = false;
    int takeAgain = 0; // 0.113.0: how often this device tried to take its access after the project was changed over
    bool locked = false;                   // 0.113.0: the project's keys were not there when it was looked at first
    QJsonObject met; // (0.111.0) what the writer has to know of the last meetings and no window was told yet
    // direct links to the other members and what their signed presence messages said (package 10)
    QHash<QString, MeshPeer> mesh;
    QHash<QString, QPair<QJsonObject, QString>> book; // device id -> its last presence record and the address it was seen at
    QHash<QString, double> bookAt;                    // device id -> the time of that record (older ones are ignored)
    QHash<QString, qint64> seen;                      // 0.111.0: device id -> when it was connected last (seconds since 1970)
    QSet<QString> near;                               // ... and those that are now, as far as this device sees them itself
    qint64 seenKept = 0;
    QList<int> shown;                                 // 0.111.0: the state that the screens were told of last (emitState)
    QHash<QString, QString> clientAddr;               // (a host) device id -> the address its last joined link came from
    QSet<QString> complete;                           // 0.111.0: the devices whose copy is complete, as they say
    // 0.111.0: without a connection to the host this device works by itself: `host` is then a session of its own on the copy (nobody else
    // joins it), and `meet` looks for the host and brings both states together (goAlone, meetingDone)
    std::unique_ptr<ClientSession> meet;
    qint64 awaySince = -1;                            // since when the host is not reached
    qint64 aloneRetryAt = 0;
    qint64 baseSeq = 0;                               // the state of the host's that the copy was made from
    bool based = false;                               // ... and that is a state of the present host's line
    QStringList locksBefore;                          // what other devices held then
    QStringList locksAsking;                          // what this device's windows asked the session before for, without an answer yet
    QSet<QString> locksAsked;
    bool left = false;                                // 0.114.0: the last window was closed: a lock that still comes for it goes back (windowLeft)
    bool backupAsked = false;
    // 0.112.0: the files of an encrypted project are brought in line with the keys that its marker names (Reseal.h; gone with `host`)
    QPointer<Reseal> reseal;
    QString resealProblem;
    QStringList unproven; // the names of servers in the marker whose key this device does not trust
    bool alone() const { return host && host->isSolo(); }
    // the session that serves the other devices, and the one with the host
    HostSession *serving() const { return host && !host->isSolo() ? host.get() : nullptr; }
    ClientSession *remote() const { return meet ? meet.get() : client && !client->isLoopback() ? client.get() : nullptr; }
    bool reachesHost() const
    {
        const ClientSession *r = remote();
        return r && (r->state() == ClientSession::State::Ready || (r->isMeeting() && r->state() == ClientSession::State::Syncing));
    }
};

struct Service::Window {
    QPointer<Link> link;
    QSet<QString> uuids;
    QHash<QString, PendingSubmit> submits; // by message id
    // (0.111.0) what the window was told and has not taken in yet, by project: a change it makes meanwhile is one of the state before.
    // (Before, it counted as one of the newest state, and its text replaced another device's without a word.)
    struct Told {
        qint64 n = 0;
        QHash<QString, qint64> before;
        ClientSession::Newer newer;
    };
    qint64 told = 0;
    QHash<QString, QList<Told>> unseen;
    // (0.111.0) this device's own changes that were on their way when the window opened the project (the program ended before they
    // were sent): they are not in the folder the window read, so what it writes meanwhile must not count as written on top of them
    QHash<QString, QHash<QString, ClientSession::Unsent>> unread; // by project: request -> what it writes
    // 0.114.0: the texts of a copy that this window read when a sync program had put another one there, by project (path -> its SHA-256). What it writes in
    // such a document until it is told of the newest text was not written on top of that one.
    QHash<QString, QHash<QString, QString>> strange;
    QSet<QString> refused; // (0.111.0) the projects whose last change of this window could not be written on this device
};

// ---------------------------------------------------------------- the status model of this service

class ServiceStatus : public StatusModel, public StatusActions {
    Q_OBJECT
public:
    explicit ServiceStatus(Service *s) : StatusModel(s), m_s(s)
    {
        connect(s, &Service::projectsChanged, this, &StatusModel::projectsChanged);
        connect(s, &Service::projectChanged, this, &StatusModel::projectChanged);
        connect(s, &Service::devicesChanged, this, &StatusModel::devicesChanged);
        connect(s, &Service::locksChanged, this, &StatusModel::locksChanged);
    }
    bool serviceRunning() const override { return m_s->isRunning(); }
    QList<ProjectStatus> projects() const override
    {
        QList<ProjectStatus> l;
        for (const QString &u : m_s->m_projects.keys())
            l << project(u);
        std::sort(l.begin(), l.end(), [](const ProjectStatus &a, const ProjectStatus &b) { return a.title.toLower() < b.title.toLower(); });
        return l;
    }
    ProjectStatus project(const QString &uuid) const override;
    ProjectStatus projectOfFolder(const QString &folder) const override
    {
        const QString c = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
        for (auto it = m_s->m_projects.constBegin(); it != m_s->m_projects.constEnd(); ++it)
            if (QDir::cleanPath(it.value()->entry.folder) == c)
                return project(it.key());
        return ProjectStatus();
    }
    QList<DeviceStatus> devices() const override
    {
        QList<DeviceStatus> l;
        if (!m_s->m_peers)
            return l;
        for (const net::PeerRecord &r : m_s->m_peers->peers()) {
            DeviceStatus d;
            d.deviceId = r.deviceId();
            d.name = r.name;
            d.fingerprint = QString::fromLatin1(r.pin.left(4).toHex());
            // online: a session of some project is connected to it
            for (const Service::Proj *p : m_s->m_projects) {
                if (p->online.contains(d.deviceId) || (!p->entry.host && p->entry.hostDeviceId == d.deviceId && p->reachesHost()))
                    d.online = true;
            }
            qint64 seen = r.pairedAt;
            for (const Service::Proj *p : m_s->m_projects)
                seen = qMax(seen, p->seen.value(d.deviceId));
            d.lastSeen = QDateTime::fromSecsSinceEpoch(seen);
            d.needsRepairing = r.legacy; // paired by 0.99.x: not used, pair again
            d.server = r.server;
            d.vaultOf = r.vaultOf;
            l << d;
        }
        // (0.112.0: a server is there when it is there under one of its two names)
        for (const DeviceStatus &v : QList<DeviceStatus>(l))
            for (DeviceStatus &d : l)
                if (!v.vaultOf.isEmpty() && d.deviceId == v.vaultOf) {
                    d.online = d.online || v.online;
                    d.lastSeen = qMax(d.lastSeen, v.lastSeen);
                }
        return l;
    }
    LockInfo lockInfo(const QString &uuid, const QString &resource) const override;

    void askToEdit(const QString &uuid, const QString &resource) override
    {
        if (ClientSession *c = m_s->clientSession(uuid)) {
            m_s->m_asks.insert(uuid + QLatin1Char('|') + resource);
            m_s->m_declined.remove(uuid + QLatin1Char('|') + resource);
            c->askToEdit(resource);
            emit m_s->locksChanged(uuid);
        }
    }
    void cancelAsk(const QString &uuid, const QString &resource) override
    {
        if (ClientSession *c = m_s->clientSession(uuid)) {
            m_s->m_asks.remove(uuid + QLatin1Char('|') + resource);
            c->cancelAsk(resource);
            emit m_s->locksChanged(uuid);
        }
    }
    void takeOver(const QString &uuid, const QString &resource) override
    {
        if (ClientSession *c = m_s->clientSession(uuid))
            c->takeOver(resource);
    }
    void stopEditing(const QString &uuid, const QString &resource) override
    {
        if (ClientSession *c = m_s->clientSession(uuid))
            c->unlock({resource});
    }
    void requestBackup(const QString &uuid) override
    {
        Service::Proj *p = m_s->m_projects.value(uuid);
        if (!p)
            return;
        ServiceScope scope;
        if (p->jobs) {
            QString why;
            if (!p->jobs->requestBackup(&why) && !why.isEmpty())
                emit m_s->notice(why); // (a backup that runs already, a project that cannot be backed up now)
        } else if (p->jobsClient) {
            if (!p->jobsClient->requestBackup())
                emit m_s->notice(tr("The backup could not be asked for: this device is not connected to the host."));
        }
    }
    void stopSharing(const QString &uuid) override { m_s->stopSharing(uuid); }

private:
    Service *m_s;
};

static QString clean(const QString &p) { return QDir::cleanPath(QFileInfo(p).absoluteFilePath()); }

// ---------------------------------------------------------------- start and stop

Service::Service(const Config &config, QObject *parent)
    : QObject(parent), m_cfg(config), m_pairWindow([this] { return m_clock ? m_clock->now() : qint64(0); })
{
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(config.idleMs);
    connect(&m_idleTimer, &QTimer::timeout, this, [this] {
        if (m_windows.isEmpty() && !m_keepHosting)
            emit idle();
    });
    m_keys = std::make_unique<KeyAccess>(this);
    m_status = std::make_unique<ServiceStatus>(this); // (stable from here on: the screens connect to it before the service runs)
    connect(this, &Service::projectsChanged, this, &Service::syncWanServers); // (a project's own server: online there too)
    // 1.0 (card N4): the windows' status icons follow WAN (on, off, online at the server) and the projects' connections
    connect(this, &Service::wanChanged, this, [this] {
        for (Window *w : m_windows)
            for (const QString &u : std::as_const(w->uuids))
                sendWindow(w, netMessage(u));
    });
    connect(this, &Service::projectChanged, this, [this](const QString &uuid) {
        if (m_netPending.contains(uuid))
            return;
        m_netPending.insert(uuid);
        QTimer::singleShot(0, this, [this, uuid] {
            m_netPending.remove(uuid);
            tellWindows(uuid, netMessage(uuid));
        });
    });
    connect(&m_pairWindow, &net::PairingWindow::closed, this, [this] {
        if (m_discovery)
            m_discovery->setEager(false);
        m_pairId.clear();
        refreshAnnouncedId();
    });
}

Service::~Service() { stop(); }

StatusModel *Service::statusModel() const { return m_status.get(); }
StatusActions *Service::statusActions() const { return m_status.get(); }

bool Service::start(QString *error)
{
    if (m_running)
        return true;
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (m_cfg.dir.isEmpty())
        m_cfg.dir = net::DeviceIdentity::standardDir();
    m_cfg.dir = clean(m_cfg.dir);
    QDir().mkpath(m_cfg.dir);
    // the pairings' secrets and the copies of projects: for this user alone (item 176)
    QFile::setPermissions(m_cfg.dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (m_cfg.replicasDir.isEmpty())
        m_cfg.replicasDir = m_cfg.dir + QStringLiteral("/replicas");
    if (m_cfg.identity) {
        m_id = m_cfg.identity;
    } else {
        QString why;
        m_ownId = net::DeviceIdentity::forThisDevice(&why);
        if (!m_ownId)
            return fail(why);
        m_id = m_ownId.get();
    }
    m_id->setServer(m_cfg.server);
    for (VaultState &v : m_vaults) { // (0.112.0: the servers are called again; the writer's no to one of them stays until the program ends)
        const bool refused = v.refusedOpen;
        v = VaultState();
        v.refusedOpen = refused;
    }
    if (m_cfg.clock)
        m_clock = m_cfg.clock;
    else {
        m_ownClock = std::make_unique<SystemClock>();
        m_clock = m_ownClock.get();
    }
    m_scopedClock = std::make_unique<ScopedClock>(m_clock); // what the sessions do on a tick is the service's work
    m_peers = std::make_unique<net::PeerStore>(m_cfg.dir);
    connect(m_peers.get(), &net::PeerStore::changed, this, &Service::devicesChanged);
    connect(m_peers.get(), &net::PeerStore::changed, this, &Service::refreshAnnouncedId); // (a device that is removed stops being announced to)
    m_registry = std::make_unique<Registry>(m_cfg.dir);
    m_registry->setClock([this] { return m_clock->now(); });
    for (const net::PeerRecord &r : m_peers->peers()) // (a server, 0.112.0)
        learnAddress(r.deviceId(), r.address, r.port);
    m_keys->start();
    if (m_cfg.listen) {
        net::TrustPolicy trust = memberTrust();
        m_server = std::make_unique<net::TlsServer>(m_id, trust);
        if (m_cfg.server) // (0.111.0: every project of every device has a connection of its own)
            m_server->setLimits(512, 16);
        if (!m_server->listen(m_cfg.address, m_cfg.port) && m_cfg.port != 0 && !m_server->listen(m_cfg.address, 0)) {
            m_server.reset();
            return fail(QStringLiteral("the service cannot listen for other devices"));
        }
        connect(m_server.get(), &net::TlsServer::newLink, this, &Service::onTlsLink);
    }
    if (m_cfg.discovery) {
        m_discovery.reset(Discovery::createUdp(m_cfg.discoveryUdp));
        if (m_discovery) {
            m_discovery->setAcceptLoopback(m_cfg.discoveryUdp.onlyLoopback);
            connect(m_discovery.get(), &Discovery::restarted, this, [this] {
                m_announcedKey.clear(); // (announced again, at the addresses there are now)
                refreshAnnouncedId();
            });
            m_discovery->startAndKeep(); // (item 179: also when the network comes later, or changes)
            if (m_discovery->running() && m_server)
                refreshAnnouncedId();
            connect(m_discovery.get(), &Discovery::peerFound, this, &Service::discoveredChanged);
            connect(m_discovery.get(), &Discovery::peerChanged, this, &Service::discoveredChanged);
            connect(m_discovery.get(), &Discovery::peerLost, this, &Service::discoveredChanged);
        }
    }
    m_localName = m_cfg.localName.isEmpty() ? LocalLink::serverName(m_cfg.dir) : m_cfg.localName;
    if (m_cfg.localSocket) {
        m_local = std::make_unique<LocalServer>();
        connect(m_local.get(), &LocalServer::newLink, this, [this](LocalLink *l) { attachWindow(l); }); // (before it listens: a window that connects at once)
        QString why;
        if (!m_local->listen(m_localName, &why)) {
            m_local.reset();
            // (nothing that was opened stays open: another service of this device is running)
            if (m_discovery) {
                m_discovery->unpublish();
                m_discovery->stop();
            }
            m_discovery.reset();
            m_server.reset();
            return fail(why);
        }
    }
    m_running = true;
    if (m_wanCfg.on)
        startWan();
    m_presence.setInterval(1000);
    connect(&m_presence, &QTimer::timeout, this, [this] {
        for (Proj *p : m_projects) {
            if (!p->auth)
                continue;
            ServiceScope scope;
            for (const QString &d : p->online)
                p->auth->heardFrom(d); // a connected device was heard of: the connection is the heartbeat
        }
        meshTick();
        lookWhoIsAlone();
        refreshAnnouncedId();
        tickAccessAsks();
        tickVaults();
    });
    m_presence.start();
    // the projects of the registry resume
    for (const RegistryEntry &e : m_registry->entries()) {
        if (e.stopped || !QFileInfo(e.folder).isDir())
            continue;
        if (e.host)
            startHost(e);
        else
            startClient(e);
    }
    if (m_cfg.quitWhenIdle)
        m_idleTimer.start();
    emit projectsChanged();
    return true;
}

void Service::stop()
{
    if (!m_running && m_projects.isEmpty())
        return;
    if (m_running) // (what waits for another device's document comes into the project now: with Live Sync off nobody would find it)
        for (const QString &uuid : m_projects.keys())
            finishOwn(uuid, false, 1500);
    m_running = false;
    m_presence.stop();
    m_invites.clear();
    if (m_codeJoin)
        cancelCodeJoin();
    cancelAskToJoin();
    for (const QString &d : m_accessAsks.keys())
        endAccessAsk(d, QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("code"), QStringLiteral("REFUSED")}}, false);
    m_remote.clear();
    m_remoteHosts.clear();
    m_remoteSeen.clear();
    m_pairFor.clear();
    m_wan.reset(); // (its links end with it)
    const QList<Window *> windows = m_windows; // (closing a link removes its window from the list)
    for (Window *w : windows) {
        if (m_windows.contains(w) && w->link)
            w->link->close();
    }
    const QStringList ids = m_projects.keys();
    for (const QString &u : ids)
        stopProject(u, false);
    m_keys->stop();
    for (Window *w : m_windows)
        delete w;
    m_windows.clear();
    if (m_discovery) {
        m_discovery->unpublish();
        m_discovery->stop();
    }
    m_discovery.reset();
    if (m_server)
        m_server->close();
    m_server.reset();
    if (m_local)
        m_local->close();
    m_local.reset();
    m_pairWindow.close();
}

void Service::setKeepHosting(bool on)
{
    m_keepHosting = on;
    if (!on)
        checkIdle();
}

void Service::checkIdle()
{
    if (!m_cfg.quitWhenIdle)
        return;
    if (m_windows.isEmpty() && !m_keepHosting)
        m_idleTimer.start();
    else
        m_idleTimer.stop();
}

int Service::hostedCount() const
{
    int n = 0;
    for (const Proj *p : m_projects)
        n += p->entry.host && p->host;
    return n;
}

bool Service::isHosting(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p && p->entry.host && p->host;
}

HostSession *Service::hostSession(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p ? p->host.get() : nullptr;
}

ClientSession *Service::clientSession(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p ? p->client.get() : nullptr;
}

// ---------------------------------------------------------------- hosted projects

// (0.100.0, S-F07) a plain file of Live Sync in the folder of an encrypted project (written before the folder was known as encrypted) is written
// again through the vault, so that it is encrypted like the rest
static void sealLiveSyncFiles(const QString &folder)
{
    QStringList paths{folder + QStringLiteral("/livesync-replica.json")};
    for (const char *sub : {"/livesync", "/livesync-local"}) {
        QDirIterator it(folder + QLatin1String(sub), QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext())
            paths << it.next();
    }
    {
        for (const QString &path : std::as_const(paths)) {
            if (!QFileInfo(path).isFile())
                continue;
            if (path.contains(QLatin1String("/partial/")) || path.endsWith(QLatin1String(".part")) || QFileInfo(path).size() == 0
                || QFileInfo(path).size() > 16 * 1024 * 1024)
                continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                continue;
            const QByteArray bytes = f.readAll(); // (what is in the file as it is: a plain file)
            f.close();
            if (vault::isSealedData(bytes.left(64)))
                continue;
            safesave::writeFile(path, bytes, nullptr);
        }
    }
}

// 0.113.0: what Live Sync keeps in the folder of a project beside the project's own files, as paths relative to it; the ones that it cannot go on without
// come first. (Not what is in the middle of being written or worked on.)
static QStringList liveSyncFiles(const QString &folder)
{
    QStringList first, rest;
    for (const QString &f : {QStringLiteral("livesync-replica.json"), QStringLiteral("livesync/authority.json"), QStringLiteral("livesync/membership.json"),
                             QStringLiteral("livesync/state.json"), QStringLiteral("livesync-local/ledger.json"), QStringLiteral("livesync-local/versions.json"),
                             QStringLiteral("livesync-local/loopback.json")})
        if (QFileInfo::exists(folder + QLatin1Char('/') + f))
            first << f;
    for (const char *sub : {"/livesync-local", "/livesync"}) {
        QDirIterator it(folder + QLatin1String(sub), QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next().mid(folder.size() + 1);
            if (!first.contains(f) && !f.startsWith(QLatin1String("livesync/reseal/")) && !f.startsWith(QLatin1String("livesync/incoming/"))
                && !f.contains(QLatin1String("/partial/")) && !f.endsWith(QLatin1String(".part")) && it.fileInfo().size() > 0)
                rest << f;
        }
    }
    return first + rest;
}

// the files Live Sync keeps in a hosted folder for one sharing of the project: its authority, its state and log, and this
// device's own copy state. Item 183: a new sharing has a new id, and any one of these files left by the sharing before (or put
// back by a sync program) made it impossible. Protective snapshots and recovery drafts stay.
static void removeSharingFiles(const QString &folder)
{
    for (const char *n : {"/livesync/authority.json", "/livesync/membership.json", "/livesync/state.json", "/livesync/hashes.json",
                          "/livesync/job-pending.json", "/livesync/backup-state.json", "/livesync-local/ledger.json",
                          "/livesync-local/loopback.json", "/livesync-local/hashes.json", "/livesync-local/versions.json", "/livesync-replica.json"})
        QFile::remove(folder + QLatin1String(n));
    for (const char *n : {"/livesync/log", "/livesync/incoming", "/livesync-local/meeting"})
        qb::pathsafety::removeTree(folder + QLatin1String(n));
}

// 0.111.0: the copy is the host's again
static void removeOwnState(const QString &folder)
{
    // (the state first: without it the copy's own one stands, livesync-replica.json)
    for (const char *n : {"/livesync/state.json", "/livesync/hashes.json", "/livesync/job-pending.json", "/livesync-local/loopback.json"})
        QFile::remove(folder + QLatin1String(n));
    for (const char *n : {"/livesync/log", "/livesync/incoming"})
        qb::pathsafety::removeTree(folder + QLatin1String(n));
}

// 0.111.0: whether the folder's state is the one of a session of this device itself (as the host, or by itself while it was away from the
// host). A copy that follows a host has livesync-replica.json only; what 0.110.0 left there has no versions.
static bool ownStateStands(const QString &folder, const QString &uuid, QJsonObject *state = nullptr)
{
    QByteArray raw;
    if (!QFileInfo::exists(folder + QStringLiteral("/livesync/state.json")) || !vault::readFile(folder + QStringLiteral("/livesync/state.json"), &raw))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(raw).object();
    if (state)
        *state = o;
    return o.value(QStringLiteral("p")).toString() == uuid && !o.value(QStringLiteral("versions")).toObject().isEmpty();
}

// before a folder is shared anew: what an earlier sharing left there goes; changes that were never confirmed are kept as recovery
// drafts
static void makeReadyToShare(const QString &folder)
{
    const vault::Scope scope(folder); // (an encrypted project's files are read through the keys)
    if (QDir(folder + QStringLiteral("/livesync-local")).exists()) {
        Outbox ob(folder + QStringLiteral("/livesync-local"));
        if (ob.load()) {
            const QList<OutboxEntry> pending = ob.pending();
            for (const OutboxEntry &e : pending)
                ob.toDraft(e.opId, Service::tr("Sharing ended before the host confirmed it"));
        }
    }
    removeSharingFiles(folder);
}

// A folder that two devices reach (in a cloud or on a network drive) can be one device's hosted project when the other one wants to share it
Service::EarlierSharing Service::earlierSharing(const QString &folder) const
{
    EarlierSharing s;
    const QString file = Project::resolveProjectFile(folder), dir = file.isEmpty() ? QString() : QFileInfo(file).absolutePath();
    const QString live = dir + QStringLiteral("/livesync"), authority = live + QStringLiteral("/authority.json");
    // (livesync-replica.json: this device's own copy of a project it had joined, never the host's folder)
    if (dir.isEmpty() || !m_registry || !m_id || m_registry->findByFolder(dir) || QFileInfo::exists(dir + QStringLiteral("/livesync-replica.json")) || !QFileInfo::exists(authority))
        return s;
    const vault::Scope scope(dir);
    QByteArray raw;
    crypto::Error kind = crypto::Error::None;
    if (!vault::readFile(authority, &raw, nullptr, &kind)) {
        s.locked = kind == crypto::Error::Locked || kind == crypto::Error::NoSecretKey;
        return s;
    }
    s.hostId = QJsonDocument::fromJson(raw).object().value(QStringLiteral("host")).toString();
    if (s.hostId.isEmpty() || s.hostId == m_id->deviceId())
        return s;
    s.there = true;
    Membership members;
    if (vault::readFile(live + QStringLiteral("/membership.json"), &raw) && Membership::fromJson(QJsonDocument::fromJson(raw).object(), &members))
        if (const Member *m = members.find(s.hostId))
            s.hostName = m->name.trimmed();
    const QList<net::PeerRecord> peers = m_peers ? m_peers->peers() : QList<net::PeerRecord>();
    s.paired = std::any_of(peers.begin(), peers.end(), [&](const net::PeerRecord &r) { return r.deviceId() == s.hostId; });
    s.sameName = !s.hostName.isEmpty() && s.hostName == (m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName);
    for (const char *n : {"/authority.json", "/membership.json", "/state.json", "/log"})
        if (const QFileInfo fi(live + QLatin1String(n)); fi.exists())
            s.last = s.last.isValid() ? qMax(s.last, fi.lastModified()) : fi.lastModified();
    return s;
}

bool Service::putEarlierSharingAside(const QString &folder, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const EarlierSharing s = earlierSharing(folder);
    if (s.locked || s.paired)
        return fail(sharedElsewhereText(s));
    if (!s.there)
        return true; // (nothing is in the way)
    const QString dir = QFileInfo(Project::resolveProjectFile(folder)).absolutePath(), aside = dir + QStringLiteral("/livesync-local/earlier");
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"));
    QString to = aside + QLatin1Char('/') + stamp;
    for (int n = 2; QFileInfo::exists(to); ++n)
        to = aside + QLatin1Char('/') + stamp + QStringLiteral("-%1").arg(n);
    if (!QDir().mkpath(aside))
        return fail(tr("The folder %1 cannot be made.").arg(QDir::toNativeSeparators(aside)));
    // (another program, a sync program for example, may have a file of it open for a moment)
    for (int n = 0; !QDir().rename(dir + QStringLiteral("/livesync"), to); ++n) {
        if (n >= 10)
            return fail(tr("The folder %1 cannot be moved. Another program may have it open. Nothing was changed; try again in a moment.").arg(QDir::toNativeSeparators(dir + QStringLiteral("/livesync"))));
        QThread::msleep(100);
    }
    return true;
}

QString Service::sharedElsewhereText(const EarlierSharing &s)
{
    if (s.locked)
        return tr("The project is encrypted, and its key is not unlocked on this device. Open the project first.");
    if (s.paired)
        return tr("\"%1\" shares this project from this same folder (a cloud or network folder, for example). Join it with Join a Project..., or choose Stop Sharing on that "
                  "device first. If that device does not exist any more, remove it under File > Options > Live Sync.").arg(s.hostName.isEmpty() ? tr("Another device") : s.hostName);
    return tr("Another device shares this project from this same folder (a cloud or network folder, for example). Join it with Join a Project..., or choose Stop Sharing on "
              "that device first.");
}

static bool writeHostState(const QString &folder, const QString &uuid, qint64 epoch, qint64 seq, const QHash<QString, qint64> &revs, const QJsonArray &setBacks,
                           const QJsonObject &versions, bool alone)
{
    qb::pathsafety::removeTree(folder + QStringLiteral("/livesync/log"));
    QFile::remove(folder + QStringLiteral("/livesync/hashes.json"));
    QDir().mkpath(folder + QStringLiteral("/livesync/log"));
    QJsonObject r;
    for (auto it = revs.constBegin(); it != revs.constEnd(); ++it)
        r.insert(it.key(), double(it.value()));
    QJsonObject o{{QStringLiteral("v"), 1}, {QStringLiteral("p"), uuid}, {QStringLiteral("epoch"), double(epoch)},
                  {QStringLiteral("seq"), double(seq)}, {QStringLiteral("genReserve"), 0}, {QStringLiteral("setBacks"), setBacks},
                  {QStringLiteral("versions"), versions}, {QStringLiteral("revs"), r}};
    // (0.111.0, found by the random test: it was written with the first change only. A device that was ended before that did not know after
    // its next start which state of the host's it goes on from: it refused a hand-over signed for it, and nobody hosted for good)
    if (alone)
        o.insert(QStringLiteral("solo"), true);
    return safesave::writeFile(folder + QStringLiteral("/livesync/state.json"), QJsonDocument(o).toJson(QJsonDocument::Compact), nullptr);
}

static bool writeReplicaState(const QString &folder, const QString &uuid, qint64 epoch, qint64 seq, const QHash<QString, qint64> &revs, bool ready,
                              qint64 revsEpoch, const QJsonArray &setBacks, const QJsonObject &versions)
{
    QJsonObject r;
    for (auto it = revs.constBegin(); it != revs.constEnd(); ++it)
        r.insert(it.key(), double(it.value()));
    const QByteArray b = QJsonDocument(QJsonObject{{QStringLiteral("p"), uuid}, {QStringLiteral("epoch"), double(epoch)}, {QStringLiteral("seq"), double(seq)},
                                                   {QStringLiteral("ready"), ready}, {QStringLiteral("revsEpoch"), double(revsEpoch)},
                                                   {QStringLiteral("wasHosts"), true}, {QStringLiteral("setBacks"), setBacks},
                                                   {QStringLiteral("versions"), versions}, {QStringLiteral("versioned"), true},
                                                   {QStringLiteral("revs"), r}})
                             .toJson(QJsonDocument::Compact);
    return safesave::writeFile(folder + QStringLiteral("/livesync-replica.json"), b, nullptr);
}

// the state a copy reached (its livesync-replica.json); false when there is none or the copy was not complete
static bool readReplicaState(const QString &folder, const QString &uuid, qint64 *seq, QHash<QString, qint64> *revs, QJsonArray *setBacks, QJsonObject *versions)
{
    QByteArray raw;
    if (!vault::readFile(folder + QStringLiteral("/livesync-replica.json"), &raw))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(raw).object();
    if (o.value(QStringLiteral("p")).toString() != uuid || !o.value(QStringLiteral("ready")).toBool())
        return false;
    *seq = qint64(o.value(QStringLiteral("seq")).toDouble());
    const QJsonObject r = o.value(QStringLiteral("revs")).toObject();
    for (auto it = r.constBegin(); it != r.constEnd(); ++it)
        revs->insert(it.key(), qint64(it.value().toDouble()));
    *setBacks = o.value(QStringLiteral("setBacks")).toArray();
    if (o.value(QStringLiteral("versioned")).toBool())
        *versions = o.value(QStringLiteral("versions")).toObject();
    return true;
}

// ---------------------------------------------------------------- what the authority asks of the service

class ServiceHosting : public HostingBackend {
public:
    ServiceHosting(Service *s, Service::Proj *p) : m_s(s), m_p(p) {}
    // (0.111.0: a device that works by itself counts on for itself: for the others it stands where it left the host)
    qint64 seq() const override { return m_p->alone() ? m_p->baseSeq : m_p->host ? m_p->host->seq() : m_p->client ? m_p->client->seq() : 0; }
    QString stateHash() const override
    {
        if (m_p->host)
            return m_p->host->manifest().stateHash();
        Manifest mf;
        const QString folder = m_p->entry.folder;
        if (!Manifest::scan(folder, folder + QStringLiteral("/livesync-local/hashes.json"), m_p->client ? m_p->client->revs() : QHash<QString, qint64>(), &mf))
            return QString();
        return mf.stateHash();
    }
    bool wentOnFrom(qint64 seq, qint64 epoch) const override { return m_p->alone() && m_p->based && m_p->baseSeq == seq && m_p->auth && m_p->auth->epoch() == epoch; }
    bool replicaReady() const override
    {
        if (m_p->alone())
            return m_p->based;
        return m_p->client && !m_p->client->isLoopback() && m_p->client->replicaReady(); // (the copy is complete; the connection may be gone)
    }
    void lockTableLost() override { m_failover = true; }
    bool startHosting(qint64 epoch, const QJsonArray &locks, QString *error) override
    {
        // a planned handover brings the lock table along (the editors keep their locks); after a failover the table starts empty and
        // the devices that were editing ask for their locks again during a short grace time
        const bool failover = m_failover;
        m_failover = false;
        return m_s->activateHost(m_p, epoch, error, locks, failover);
    }
    void stopHosting() override { m_s->retireHost(m_p); }
    void followHost(const QString &hostDeviceId, qint64 epoch) override { m_s->followNewHost(m_p, hostDeviceId, epoch); }
    void resyncFromHost() override
    {
        // (a device that hosted until now: followNewHost decides one turn later whether its files are the new host's start)
        if (m_p->client && !m_p->client->isLoopback())
            m_p->client->resync();
    }
    void lookAtFiles() override
    {
        if (m_p->client && !m_p->client->isLoopback())
            QTimer::singleShot(0, m_p->client.get(), [c = m_p->client.get()] { c->compareAll(); });
    }
    void setAcceptingLocks(bool on) override
    {
        if (m_p->serving())
            m_p->host->setAcceptingLocks(on);
    }
    void settle() override
    {
        if (m_p->serving())
            m_p->host->settle();
    }
    void setAcceptingCommits(bool on) override
    {
        if (m_p->serving())
            m_p->host->setAcceptingCommits(on);
    }
    bool drained() const override { return !m_p->client || !m_p->client->hasPending(); }
    QJsonArray lockTable() const override { return m_p->serving() ? m_p->host->locks().toJson() : QJsonArray(); }
    // (0.113.0: nor while two devices compare the six digits by way of this host: their conversation would end with the connection)
    bool busy() const override { return (m_p->auth && m_p->auth->handoverRunning()) || (m_s->keyAccess() && m_s->keyAccess()->talksThrough(m_p->entry.uuid)); }
    bool canHost(QString *) const override { return !m_s->m_takesNoMore; }
    bool holdsAll(const QString &device) const override
    {
        if (!m_p->serving() || !m_p->complete.contains(device))
            return false;
        const QList<HostSession::PeerSummary> joined = m_p->host->joinedPeers();
        return std::any_of(joined.begin(), joined.end(), [&](const HostSession::PeerSummary &s) { return s.deviceId == device && s.have >= m_p->host->seq(); });
    }
    bool reconciles() const override { return knowsVersions(); }
    // (0.111.0: with the versions nothing has to be kept aside: what this device changed goes to the new host, or becomes a question)
    bool knowsVersions() const { return m_p->host || (m_p->client && m_p->client->isVersioned()) || ownStateStands(m_p->entry.folder, m_p->entry.uuid); }
    QList<AuthoredCommit> authoredCommits(qint64 afterSeq, qint64 beforeEpoch) override
    {
        if (knowsVersions())
            return {};
        return m_p->ledger ? m_p->ledger->after(afterSeq, beforeEpoch) : QList<AuthoredCommit>();
    }
    int outboxToDrafts(const QString &reason) override { return m_p->client && !knowsVersions() ? m_p->client->pendingToDrafts(reason) : 0; }
    void reunionDone(qint64 afterSeq, qint64 newEpoch) override
    {
        if (m_p->ledger)
            m_p->ledger->forget(afterSeq, newEpoch);
    }

private:
    Service *m_s;
    Service::Proj *m_p;
    bool m_failover = false;
};

namespace {
QString plainAddress(const QString &a);
}

Service::Proj *Service::openProject(const RegistryEntry &entry)
{
    if (m_projects.contains(entry.uuid))
        return nullptr;
    auto *p = new Proj;
    p->entry = entry;
    p->known = std::make_unique<KnownFiles>(m_registry->knownFiles(entry.uuid));
    // 0.112.0: (shared before it: every encrypted project was called "project" on the other devices, and on the server)
    if (const QString title = Project::nameOf(entry.folder + QLatin1String("/project.qbx")); entry.title == QLatin1String("project") && title != entry.title) {
        p->entry.title = title;
        m_registry->upsert(p->entry);
    }
    m_projects.insert(entry.uuid, p);
    for (auto it = entry.seen.constBegin(); it != entry.seen.constEnd(); ++it)
        p->seen.insert(it.key(), qint64(it.value().toDouble()));
    for (auto it = entry.addresses.constBegin(); it != entry.addresses.constEnd(); ++it) { // (0.111.0: where the others were last)
        const QJsonArray l = it.value().toArray();
        for (int i = int(l.size()) / 2 - 1; i >= 0; --i)
            learnAddress(it.key(), plainAddress(l.at(2 * i).toString()), quint16(l.at(2 * i + 1).toInt()));
    }
    // 0.100.0 (S-F07): the folder of an encrypted project is in the vault from the start, so that the authority, membership and ledger files
    // are read through the keys after a restart (the service process of the program has no window that would have added it)
    // 0.113.0: ... and the keys are there: this can be the first time in this process that anybody looks into the project (nothing is asked)
    const crypto::Access access = crypto::accessFor(entry.folder);
    p->scope = std::make_unique<vault::Scope>(entry.folder);
    // (the program ended before renewLocalFiles was through: the key from before is needed once more)
    if (access == crypto::Access::Ready) {
        const crypto::ProjectSettings s = crypto::settingsOf(entry.folder);
        QSet<QStringList> seen;
        if (!s.keySet.isEmpty())
            for (const QString &f : Reseal::encryptedOtherwise(entry.folder, liveSyncFiles(entry.folder), s.recipients.list()))
                if (const QStringList ids = crypto::messageKeyIds(entry.folder + QLatin1Char('/') + f); !seen.contains(ids)) {
                    seen.insert(ids);
                    crypto::unlockForKeyIds(ids);
                }
    }
    QDir().mkpath(entry.folder + QStringLiteral("/livesync-local"));
    p->hb = std::make_unique<ServiceHosting>(this, p);
    p->ledger = std::make_unique<CommitLedger>(entry.folder + QStringLiteral("/livesync-local/ledger.json"));
    p->ledger->load();
    p->locked = access != crypto::Access::Ready && access != crypto::Access::Plain;
    makeAuthority(p);
    if (!p->problem.isEmpty() && p->locked) // (they are not damaged, they are locked)
        p->problem = crypto::accessText(access, entry.folder);
    completeLedger(p);
    refreshKeys(p);
    return p;
}

// (0.111.0) A host whose program ended in the middle of a commit has it in its folder and in its log, and nowhere else. When another
// device has taken over meanwhile, the folder follows that one: what is in the log and not in the list of this device's commits goes
// into the list first, so that it becomes a recovery draft like the rest.
void Service::completeLedger(Proj *p)
{
    if (!p->entry.host || !p->auth || p->auth->record().chain.isEmpty() || ownStateStands(p->entry.folder, p->entry.uuid))
        return;
    const QString livesync = p->entry.folder + QStringLiteral("/livesync/");
    const auto read = [](const QString &path) {
        QByteArray raw;
        return QFileInfo::exists(path) && vault::readFile(path, &raw) ? QJsonDocument::fromJson(raw).object() : QJsonObject();
    };
    const QJsonObject state = read(livesync + QStringLiteral("state.json"));
    const qint64 epoch = qint64(state.value(QStringLiteral("epoch")).toDouble()), last = qint64(state.value(QStringLiteral("seq")).toDouble());
    const Proof &step = p->auth->record().chain.last();
    if (state.isEmpty() || epoch != p->auth->epoch() || epoch != step.epoch)
        return;
    const QStringList waiting = QDir(p->entry.folder + QStringLiteral("/livesync-local/outbox")).entryList({QStringLiteral("*.json")}, QDir::Files);
    QList<AuthoredCommit> missing;
    for (qint64 seq = last; seq > step.baseSeq && seq > last - 200 && !p->ledger->has(seq, epoch); --seq) {
        const QJsonObject e = read(livesync + QStringLiteral("log/%1.json").arg(seq, 12, 10, QLatin1Char('0')));
        const QString actor = e.value(QStringLiteral("actor")).toString(), opId = e.value(QStringLiteral("opId")).toString();
        if (actor != QLatin1String("host") && actor != m_id->deviceId() && !e.value(QStringLiteral("job")).toBool())
            continue;
        if (!opId.isEmpty() && std::any_of(waiting.begin(), waiting.end(), [&](const QString &n) { return n.endsWith(opId + QStringLiteral(".json")); }))
            continue; // (it waits in the outbox still, and is sent again)
        AuthoredCommit ac;
        ac.seq = seq;
        ac.epoch = epoch;
        ac.ops = e.value(QStringLiteral("ops")).toArray();
        for (const QJsonValue &v : e.value(QStringLiteral("files")).toArray())
            if (v.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("put"))
                ac.paths << v.toObject().value(QStringLiteral("path")).toString();
        missing.prepend(ac);
    }
    // a snapshot whose files were written and whose commit was not made yet
    const QJsonObject job = read(livesync + QStringLiteral("job-pending.json"));
    if (const QString doc = job.value(QStringLiteral("doc")).toString(); pathsafety::isSafeId(doc)) {
        const QString dir = QStringLiteral("snapshots/") + doc;
        const QJsonArray had = job.value(QStringLiteral("had")).toArray();
        AuthoredCommit ac;
        ac.seq = last + 1;
        ac.epoch = epoch;
        for (const QString &n : QDir(p->entry.folder + QLatin1Char('/') + dir).entryList(QDir::Files))
            if (!had.contains(n) || n == QLatin1String("index.json"))
                ac.paths << dir + QLatin1Char('/') + n;
        if (!ac.paths.isEmpty())
            missing << ac;
    }
    for (const AuthoredCommit &ac : std::as_const(missing))
        p->ledger->add(ac);
}

void Service::failHost(Proj *p, const QString &why)
{
    p->problem = why;
    const QString uuid = p->entry.uuid;
    if (m_hostFailed.value(uuid) != why) // (said once for each reason, not at every further try)
        emit notice(tr("Hosting \"%1\" could not start: %2").arg(p->entry.title, why));
    m_hostFailed.insert(uuid, why);
    emit projectChanged(uuid);
    // (0.111.0) tried again until it works: a drive that was full, or a file that another program held for a moment, does not keep the
    // project from being shared until the next start of the program
    if (m_hostRetry.contains(uuid))
        return;
    m_hostRetry.insert(uuid);
    QTimer::singleShot(kHostRetryMs, this, [this, uuid] {
        m_hostRetry.remove(uuid);
        startAgain(uuid);
    });
}

void Service::startAgain(const QString &uuid)
{
    Proj *p = m_projects.value(uuid);
    if (!m_running || !p || !m_hostFailed.contains(uuid))
        return;
    // The hosting was given to this device, which could not begin with it (its lock file names nobody, its drive was full), and its copy went
    // on: it has the signature, no other device hosts before it does. (Found by the random test: both devices worked by themselves for good.)
    if (p->auth && p->auth->isHost() && (p->alone() || (!p->host && p->client && !p->client->isLoopback()))) {
        ServiceScope scope;
        activateHost(p, p->auth->epoch(), nullptr, QJsonArray(), true);
        scheduleState(uuid);
        return;
    }
    if (p->host || (p->client && !p->client->isLoopback()))
        return;
    const RegistryEntry e = p->entry;
    stopProject(uuid, false);
    ServiceScope scope;
    if (e.host)
        startHost(e);
    else
        startClient(e);
    emit projectsChanged();
    scheduleState(uuid);
}

Membership Service::membershipFor(const RegistryEntry &e) const
{
    Membership m;
    m.project = e.uuid;
    auto add = [&](const QString &id, const QByteArray &key, const QString &name, bool editor) {
        Member mb;
        mb.id = id;
        mb.key = key;
        mb.name = name;
        mb.editor = editor;
        mb.mayHost = Membership::defaultMayHost(editor, false);
        m.members << mb;
    };
    add(m_id->deviceId(), m_id->publicKeyDer(), m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName, true);
    for (const net::PeerRecord &r : m_peers->peers()) {
        const QString role = e.access.value(r.deviceId()).toString();
        if (role.isEmpty() || r.publicKey.isEmpty())
            continue; // (a device paired before the keys were kept cannot be a member: pair it again)
        add(r.deviceId(), r.publicKey, r.name, role == QLatin1String("editor"));
    }
    m.version = 1;
    m.signWith(*m_id);
    return m;
}

void Service::publishAccess(Proj *p)
{
    if (!p->auth || !p->auth->isHost())
        return;
    Membership m = membershipFor(p->entry);
    m.version = p->auth->membership().version; // (publishMembership counts up)
    // keep the order of priority already agreed: known members first, new ones after
    QList<Member> list;
    for (const Member &old : p->auth->membership().members) {
        bool found = false;
        for (const Member &mb : m.members)
            if (mb.id == old.id) {
                list << mb;
                found = true;
            }
        if (!found && old.id != m_id->deviceId() && !m_peers->contains(old.pin()) && p->entry.access.contains(old.id))
            list << old; // a member this device never paired with (it came with a failover and is in the access list); a device whose
                         // access was taken away (setAccess None, Remove) is left out
    }
    for (const Member &mb : m.members) {
        bool known = false;
        for (const Member &o : list)
            known = known || o.id == mb.id;
        if (!known)
            list << mb;
    }
    if (list.size() == p->auth->membership().members.size()) {
        bool same = true;
        for (int i = 0; i < list.size(); ++i)
            same = same && list.at(i).id == p->auth->membership().members.at(i).id && list.at(i).editor == p->auth->membership().members.at(i).editor &&
                   list.at(i).name == p->auth->membership().members.at(i).name;
        if (same)
            return;
    }
    QString why;
    if (!p->auth->publishMembership(list, &why))
        emit notice(tr("The list of devices of \"%1\" could not be saved: %2").arg(p->entry.title, why));
    refreshHostInfo(p);
}

void Service::refreshHostInfo(Proj *p)
{
    if (!p->host || !p->auth)
        return;
    p->host->setMembership(p->auth->membership().toJson());
    QJsonArray chain;
    for (const Proof &pr : p->auth->chain())
        chain.append(pr.toJson());
    p->host->setProofs(chain);
}

void Service::makeAuthority(Proj *p)
{
    const QString uuid = p->entry.uuid;
    Authority::Config ac;
    ac.project = uuid;
    ac.title = p->entry.title;
    ac.folder = p->entry.folder;
    ac.localRoot = p->entry.folder + QStringLiteral("/livesync-local");
    ac.keepFile = m_registry->sideFile(QStringLiteral("authority-"), uuid);
    ac.locked = p->locked;
    ac.identity = m_id;
    ac.clock = m_scopedClock.get();
    ac.backend = p->hb.get();
    ac.send = [this, uuid](const QString &device, const QJsonObject &m) { return authSend(uuid, device, m); };
    ac.isServer = [this](const QString &device) { return isServer(device); };
    p->auth = std::make_unique<Authority>(ac);
    QString why;
    if (!p->auth->load(&why))
        p->problem = why;
    Authority *a = p->auth.get();
    if (QB_TEST_ENV_SET("QB_LS_KILL_AT")) { // (a test build's crash at a named step of the authority: the process ends at once)
        const QString at = QB_TEST_ENV("QB_LS_KILL_AT");
        a->setKillHook([at](const QString &point) {
            if (point == at) {
                std::fprintf(stderr, "Live Sync test: killed at %s\n", qPrintable(point));
                std::fflush(stderr);
                std::_Exit(9);
            }
            return false;
        });
    }
    if (QB_TEST_ENV_SET("QB_LS_TRACE")) {
        connect(a, &Authority::electionStarted, this, [this](qint64 e) { std::fprintf(stderr, "[%s] election started %lld\n", qPrintable(m_id->deviceId().left(4)), (long long)e); });
        connect(a, &Authority::electionFinished, this, [this](bool w, qint64 e) { std::fprintf(stderr, "[%s] election finished won=%d %lld\n", qPrintable(m_id->deviceId().left(4)), w, (long long)e); });
        connect(a, &Authority::hostChanged, this, [this](const QString &h, qint64 e) { std::fprintf(stderr, "[%s] host now %s %lld\n", qPrintable(m_id->deviceId().left(4)), qPrintable(h.left(4)), (long long)e); });
    }
    connect(a, &Authority::unknownDeviceRefused, this, [this, uuid](const QString &, const QString &) {
        Proj *q = m_projects.value(uuid);
        if (!q)
            return;
        const QString w = q->auth->unknownDeviceWarning();
        if (!q->notices.contains(w))
            q->notices << w;
        while (q->notices.size() > 3)
            q->notices.removeFirst();
        emit notice(w);
        emit unknownHostRefused(q->entry.title);
        emit projectChanged(uuid);
    });
    connect(a, &Authority::hostChanged, this, [this, uuid] {
        if (Proj *q = m_projects.value(uuid)) {
            refreshHostInfo(q);
            emit projectChanged(uuid);
        }
    });
    connect(a, &Authority::membershipChanged, this, [this, uuid] {
        if (Proj *q = m_projects.value(uuid))
            refreshHostInfo(q);
    });
    connect(a, &Authority::stateChanged, this, [this, uuid] { emit projectChanged(uuid); });
    connect(a, &Authority::sharingEnded, this, [this, uuid] {
        // the host stopped sharing (or took this device out): the copy stays as a project of its own, as after Leave (one turn
        // later: the message came inside the session that this ends)
        QTimer::singleShot(0, this, [this, uuid] {
            Proj *q = m_projects.value(uuid);
            if (!q || !q->auth || q->auth->isHost())
                return;
            const QString title = q->entry.title;
            stopSharing(uuid);
            emit notice(tr("\"%1\" is no longer shared with this device: the host stopped sharing it or took this device out. The copy on "
                           "this device stays as a project of its own.")
                            .arg(title));
        });
    });
    connect(a, &Authority::rejoinNeeded, this, [this, uuid] {
        Proj *q = m_projects.value(uuid);
        if (!q)
            return;
        const QString w = tr("\"%1\" was changed by the other devices while this device was away for a long time, and this device can no longer "
                             "follow them. Leave the project and join it again.")
                              .arg(q->entry.title);
        if (!q->notices.contains(w))
            q->notices << w;
        while (q->notices.size() > 3)
            q->notices.removeFirst();
        emit notice(w);
        emit projectChanged(uuid);
    });
    connect(a, &Authority::handoverFinished, this, [this, uuid](bool ok, const QString &why) {
        if (!ok && !why.isEmpty())
            emit notice(tr("Hosting was not handed over: %1").arg(why));
        emit projectChanged(uuid);
    });
    connect(a, &Authority::failed, this, [this, uuid](const QString &what) {
        if (Proj *q = m_projects.value(uuid)) {
            q->problem = what;
            emit projectChanged(uuid);
        }
    });
    connect(a, &Authority::stored, this, [this, uuid] { // (0.111.0: what could not be written before is written now)
        if (Proj *q = m_projects.value(uuid)) {
            q->problem.clear();
            emit projectChanged(uuid);
        }
    });
}

bool Service::activateHost(Proj *p, qint64 epoch, QString *why, const QJsonArray &locks, bool tableLost)
{
    // what this device's copy last knew to be locked (the old host's table as it was sent round); a restarted host knows nothing
    bool tableKnown = false;
    QStringList heldBefore;
    if (tableLost && p->alone()) {
        tableKnown = true;
        heldBefore = p->locksBefore;
    } else if (tableLost && p->client && !p->client->isLoopback()) {
        tableKnown = true;
        heldBefore = p->client->heldLocks() + p->client->othersLocks().keys();
    }
    QString w;
    const bool ok = beginHost(p, epoch, &w);
    if (!ok) {
        if (why)
            *why = w;
        failHost(p, w);
        return false;
    }
    if (p->host) {
        ServiceScope scope;
        if (!locks.isEmpty())
            p->host->adoptLocks(locks);
        else if (tableLost && tableKnown)
            p->host->setLockGrace(kLockGraceMs, heldBefore); // (only requests that clash with those wait)
        else if (tableLost)
            p->host->setLockGrace(kLockGraceMs);
        p->locksBefore.clear();
    }
    // a replica that takes over knows who may join from the signed list of devices
    if (p->auth) {
        for (const Member &mb : p->auth->membership().members)
            if (mb.id != m_id->deviceId() && !p->entry.access.contains(mb.id))
                p->entry.access.insert(mb.id, mb.editor ? QStringLiteral("editor") : QStringLiteral("reader"));
    }
    p->entry.host = true;
    p->entry.hostDeviceId = m_id->deviceId();
    p->entry.hostName = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    p->entry.epoch = epoch;
    p->retired = false;
    m_registry->upsert(p->entry);
    emit projectsChanged();
    return true;
}

// a hand-over's old host: no more commits; it stays connected until it follows the new host (the last messages travel on it)
void Service::retireHost(Proj *p)
{
    p->retired = true;
    if (p->host) {
        p->host->setAcceptingCommits(false);
        p->host->setAcceptingLocks(false);
    }
    emit projectChanged(p->entry.uuid);
}

void Service::followNewHost(Proj *p, const QString &hostDeviceId, qint64 epoch)
{
    // (called from inside a message of the authority or a session: the sessions are changed one turn of the event loop later)
    QTimer::singleShot(0, this, [this, uuid = p->entry.uuid, hostDeviceId, epoch] {
        Proj *p = m_projects.value(uuid);
        if (!p || !m_running)
            return;
        const bool changed = hostDeviceId != p->entry.hostDeviceId;
        qint64 seq = 0;
        QHash<QString, qint64> revs;
        QJsonArray setBacks;
        QJsonObject versions;
        // After this device's own planned hand-over its files are the new host's starting point (the signed proof names this state).
        // Anything else is a reunion: the new epoch forked from an older state, and other devices may have written, too. (0.111.0) Then this
        // device goes on with its session, for itself, until it has met the new host. Decided from the stored chain, so that a restart in
        // between decides the same way.
        const bool hosted = p->serving() != nullptr;
        const bool wasHost = hosted && handedOnFromHere(p, epoch, p->host->seq());
        if (wasHost) {
            seq = p->host->seq();
            revs = p->host->revs();
            setBacks = p->host->setBacks();
            versions = p->host->versions().state();
            p->jobs.reset();
            p->host->stop();
            p->host.reset();
            p->backend.reset();
            m_registry->releaseHost(uuid);
            p->retired = false;
            if (p->client) {
                p->client->detach();
                p->locksAsking = p->client->waitingLocks();
                p->client.reset();
            }
            p->online.clear();
        }
        p->entry.host = false;
        if (p->entry.hostDeviceId != hostDeviceId) // 1.0 (card N3): the new host's endpoint, where its presence named it
            p->entry.hostWan = m_wanIds.value(hostDeviceId);
        p->entry.hostDeviceId = hostDeviceId;
        p->entry.epoch = epoch;
        for (const net::PeerRecord &r : m_peers->peers())
            if (r.deviceId() == hostDeviceId)
                p->entry.hostName = r.name;
        if (p->auth)
            if (const Member *mb = p->auth->membership().find(hostDeviceId); mb && p->entry.hostName.isEmpty())
                p->entry.hostName = mb->name; // (a host this device never paired with: its name comes from the signed list)
        if (hosted || changed) {
            if (m_peerAddr.contains(hostDeviceId)) {
                p->entry.lastAddress = m_peerAddr.value(hostDeviceId).first;
                p->entry.lastPort = m_peerAddr.value(hostDeviceId).second;
            } else {
                p->entry.lastAddress.clear();
            }
        }
        m_registry->upsert(p->entry);
        if (wasHost) {
            if (p->link)
                p->link->close();
            if (writeReplicaState(p->entry.folder, uuid, epoch, seq, revs, true, epoch, setBacks, versions))
                removeOwnState(p->entry.folder); // (else the state of the hosting stands, and the device meets the new host)
            p->tries = 0;
            startClientPart(p);
        } else if (hosted) {
            if (p->link)
                p->link->close();
            p->retired = false;
            p->based = false;
            p->baseSeq = 0;
            p->host->goAlone(m_id->deviceId());
            p->host->setAcceptingCommits(true);
            p->host->setAcceptingLocks(true);
            p->online.clear();
            p->tries = 0;
            startMeeting(p);
        } else if (changed && p->remote()) {
            QPointer<TlsLink> old = p->link;
            p->link = nullptr;
            p->remote()->detach();
            if (p->remote()->epoch() == epoch) {
                p->based = false;
                p->remote()->leaveLine();
            }
            if (old)
                old->close();
            p->online.clear();
            p->tries = 0;
            connectClient(p);
        }
        emit projectsChanged();
        emit projectChanged(uuid);
    });
}

bool Service::handedOnFromHere(const Proj *p, qint64 epoch, qint64 seq) const
{
    if (!p->auth)
        return false;
    QList<Proof> proofs = p->auth->chain();
    if (p->auth->record().hoHasProof) // (RETIRED: the proof is not in the chain until the target said DONE)
        proofs << p->auth->record().hoProof;
    for (const Proof &pr : proofs)
        if (pr.kind == Proof::Handover && pr.signer == m_id->deviceId() && pr.epoch == epoch && pr.baseSeq == seq)
            return true;
    return false;
}

bool Service::authSend(const QString &uuid, const QString &deviceId, const QJsonObject &m)
{
    Proj *p = m_projects.value(uuid);
    if (!p)
        return false;
    if (p->serving() && p->host->sendToDevice(deviceId, m))
        return true;
    if (p->rawLink && p->rawPeer == deviceId && p->rawLink->state() == Link::State::Ready) {
        p->rawLink->send(Frame::json(m));
        return true;
    }
    if (deviceId == p->entry.hostDeviceId && p->reachesHost())
        return p->remote()->sendMessage(m);
    // no main connection: the direct link between the two members (votes and proofs travel here when the host is lost)
    const auto it = p->mesh.constFind(deviceId);
    if (it != p->mesh.constEnd() && it->link && it->link->state() == Link::State::Ready)
        return it->link->send(Frame::json(m));
    if (p->remote() && deviceId == p->entry.hostDeviceId)
        return p->remote()->sendMessage(m);
    return false;
}

void Service::setPeerAddress(const QString &deviceId, const QString &host, quint16 port) { m_peerAddr.insert(deviceId, qMakePair(host, port)); }

Authority *Service::authority(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p ? p->auth.get() : nullptr;
}

bool Service::transferHosting(const QString &uuid, const QString &targetDeviceId, QString *why)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !p->auth)
        return false;
    return p->auth->transferHosting(targetDeviceId, why);
}

// ---------------------------------------------------------------- hosted projects

void Service::startHost(const RegistryEntry &entry)
{
    Proj *p = openProject(entry);
    if (!p)
        return;
    if (!p->problem.isEmpty()) {
        failHost(p, p->problem); // (a damaged authority file is never overwritten)
        return;
    }
    QString why;
    if (!m_registry->lockHost(entry.uuid, &why)) {
        failHost(p, why);
        return;
    }
    m_registry->releaseHost(entry.uuid); // (beginHost takes it again)
    if (p->auth->record().chain.isEmpty()) {
        // a project shared before the authority existed: this device founds it now
        if (!p->auth->found(membershipFor(entry), qMax<qint64>(1, entry.epoch), &why) && !p->host)
            failHost(p, why);
        return;
    }
    p->auth->start();
    if (p->auth->isHost()) {
        // (the authority's restart rule has started hosting already; a second start would make a new session without its state)
        if (!p->host && !activateHost(p, p->auth->epoch(), &why))
            return;
        refreshHostInfo(p);
    } else {
        p->entry.host = false;
        if (p->entry.hostDeviceId != p->auth->host())
            p->entry.hostWan = m_wanIds.value(p->auth->host());
        p->entry.hostDeviceId = p->auth->host();
        m_registry->upsert(p->entry);
        startClientPart(p);
    }
}

bool Service::beginHost(Proj *p, qint64 epoch, QString *whyOut, bool alone)
{
    const RegistryEntry &entry = p->entry;
    QString why;
    auto fail = [&](const QString &w) {
        if (whyOut)
            *whyOut = w;
        return false;
    };
    if (p->alone()) { // (0.111.0) this device works by itself already: its session serves the others from now on
        const bool was = p->host->inDoubt();
        endMeeting(p);
        p->host->setSolo(false);
        p->host->setEpoch(qMax<qint64>(1, epoch));
        if (was)
            p->host->setInDoubt(false);
        if (!p->host->storeSite(p->host->versions().site(), &why)) {
            p->host->setSolo(true);
            startMeeting(p);
            return fail(why);
        }
        p->client->followEpoch(p->host->epoch());
        noteCount(p);
        refreshHostInfo(p);
        p->problem.clear();
        if (m_hostFailed.remove(entry.uuid))
            emit notice(tr("\"%1\" is shared again.").arg(entry.title));
        refreshKeys(p);
        emit projectsChanged();
        return true;
    }
    if (!m_registry->lockHost(entry.uuid, &why))
        return fail(why);
    if (!p->scope)
        p->scope = std::make_unique<vault::Scope>(entry.folder);
    // a replica that becomes the host: its state is the host's state from now on
    if (p->client && !p->client->isLoopback()) {
        if (!writeHostState(entry.folder, entry.uuid, epoch, p->client->seq(), p->client->revs(), p->client->setBacks(),
                            p->client->isVersioned() ? p->client->versions().state() : QJsonObject(), alone)) {
            m_registry->releaseHost(entry.uuid);
            return fail(QStringLiteral("the state of Live Sync cannot be written"));
        }
        p->retry.stop();
        QFile::remove(entry.folder + QStringLiteral("/livesync-local/loopback.json")); // (the loopback copy starts again from the host's state)
        p->rawPeer = p->entry.hostDeviceId;
        p->rawLink = alone ? nullptr : p->link; // (kept: the old host's DONE message comes on it)
        // (0.111.0) a connection that is only being made is none: the old host would close it at the first message, and the proof that
        // this device hosts now went with it, so that both went on hosting beside each other
        const ClientSession::State joined = p->client->state();
        if (p->rawLink && joined != ClientSession::State::Ready && joined != ClientSession::State::Syncing)
            p->rawLink = nullptr;
        p->client->detach();
        p->locksAsking = p->client->waitingLocks();
        if (p->link && !p->rawLink)
            p->link->close();
        p->client.reset();
        if (p->rawLink) {
            Link *raw = p->rawLink;
            connect(raw, &Link::frameReceived, this, [this, uuid = entry.uuid](const Frame &f) {
                Proj *q = m_projects.value(uuid);
                bool ok = false;
                const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
                if (q && q->auth && ok)
                    q->auth->handleMessage(q->rawPeer, m);
            });
            connect(raw, &Link::closed, this, [this, uuid = entry.uuid](const QString &) {
                if (Proj *q = m_projects.value(uuid))
                    q->rawLink = nullptr;
            });
        }
        p->link = nullptr;
    } else if (!p->client && !entry.host && !ownStateStands(entry.folder, entry.uuid)) {
        // a copy that became the host and whose program ended before it started hosting (a crash right after it stored that it
        // hosts): the state it starts from is its copy's, not what an older hosting of this folder left in livesync/state.json
        qint64 seq = 0;
        QHash<QString, qint64> revs;
        QJsonArray setBacks;
        QJsonObject versions;
        if (readReplicaState(entry.folder, entry.uuid, &seq, &revs, &setBacks, &versions)) {
            if (!writeHostState(entry.folder, entry.uuid, epoch, seq, revs, setBacks, versions, alone)) {
                m_registry->releaseHost(entry.uuid);
                return fail(QStringLiteral("the state of Live Sync cannot be written"));
            }
            QFile::remove(entry.folder + QStringLiteral("/livesync-local/loopback.json"));
        }
    }
    HostSession::Options o;
    o.folder = entry.folder;
    o.uuid = entry.uuid;
    o.hostName = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    o.clock = m_scopedClock.get();
    o.epoch = qMax<qint64>(1, epoch);
    o.deviceId = m_id->deviceId();
    o.solo = alone;
    o.known = p->known.get();
    if (!alone) // (what this device counted by itself is no number of the host's line)
        m_registry->lastCount(entry.uuid, &o.usedEpoch, &o.usedSeq);
    o.usedSite = usedSite(entry.uuid);
    if (m_cfg.replayMost > 0)
        o.replayMost = m_cfg.replayMost;
    p->host = std::make_unique<HostSession>(o);
    {
        ServiceScope scope;
        if (!p->host->start(&why)) {
            p->host.reset();
            m_registry->releaseHost(entry.uuid);
            return fail(why);
        }
        p->backend = std::make_unique<ProjectHostBackend>(entry.folder);
        if (!p->backend->open(&why)) {
            p->backend.reset();
            p->host.reset();
            m_registry->releaseHost(entry.uuid);
            return fail(why);
        }
        p->host->setBackend(p->backend.get());
        // 0.103.1 (item 222): what was changed here while Live Sync was off becomes a commit of this device (kept for the next start
        // when it cannot be stored now)
        QString offlineWhy;
        QStringList offlineFiles;
        const int offline = p->host->publishOfflineChanges(m_id->deviceId(), &offlineWhy, &offlineFiles);
        if (offline < 0)
            std::fprintf(stderr, "Live Sync: the changes made while Live Sync was off could not be published yet: %s\n", qPrintable(offlineWhy));
        else if (offline > 0 && p->ledger) {
            // (audit) a commit of this device like any other: if another device took over the hosting meanwhile, the reunion keeps these
            // texts as recovery drafts before the copy follows the new host (Authority::adopt)
            AuthoredCommit ac;
            ac.seq = p->host->seq();
            ac.epoch = qMax<qint64>(1, epoch);
            ac.paths = offlineFiles;
            p->ledger->add(ac);
        }
    }
    if (p->host->foundSetBack() >= 0)
        emit notice(tr("The folder of \"%1\" on this device was set back to an older state (by a backup or a sync program?). What the other devices "
                       "have beyond it comes back from them.")
                        .arg(entry.title));
    p->host->setEpoch(qMax<qint64>(1, epoch));
    const QString uuid = entry.uuid;
    noteCount(p);
    if (const KnownFiles::Strangers found = p->host->foundAtStart(); !found.isEmpty() || !found.aside.isEmpty())
        tellStrangers(uuid, found);
    connect(p->host.get(), &HostSession::strangersFound, this, [this, uuid](const KnownFiles::Strangers &found) {
        if (Proj *q = m_projects.value(uuid))
            noteCount(q);
        tellStrangers(uuid, found);
    });
    connect(p->host.get(), &HostSession::committed, this, [this, uuid] {
        if (Proj *q = m_projects.value(uuid))
            noteCount(q);
    });
    p->host->setRoleProvider([this, uuid](const QString &device) {
        if (device == m_id->deviceId())
            return Role::Editor;
        RegistryEntry e;
        if (!m_registry->find(uuid, &e))
            return Role::None;
        QString r = e.access.value(device).toString();
        if (r.isEmpty()) { // a device that joins a host it never paired with: the signed list of devices says what it may do
            if (Proj *q = m_projects.value(uuid); q && q->auth)
                if (const Member *mb = q->auth->membership().find(device))
                    r = mb->editor ? QStringLiteral("editor") : QStringLiteral("reader");
        }
        return r == QLatin1String("editor") ? Role::Editor : r == QLatin1String("reader") ? Role::Reader : Role::None;
    });
    m_keys->wireHost(p->host.get(), uuid);
    p->host->setExtensionHandler([this, uuid](const QString &device, Link *link, const QJsonObject &m) {
        Proj *q = m_projects.value(uuid);
        if (!q)
            return false;
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::LIVE)) { // 0.105.0 (item 250)
            hostLive(q, device, link, m);
            return true;
        }
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::PRESENCE)) {
            onPresence(q, device, m, link ? link->peer().address : QString());
            return true;
        }
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::KEYS)) // 0.113.0
            return m_keys->onHostMessage(uuid, device, link, m);
        if (q->auth && q->auth->handleMessage(device, m))
            return true;
        return q->jobs && q->jobs->handle(device, link, m); // BACKUP_REQUEST, SNAPSHOT_OP
    });
    {
        HostBackup::Config jc;
        jc.host = p->host.get();
        ProjectHostBackend *backend = p->backend.get();
        jc.projectOf = [backend] { return backend->project(); };
        jc.backupDirOf = m_cfg.backupDir;
        jc.keepOf = m_cfg.backupKeep;
        jc.intervalMsOf = m_cfg.backupIntervalMs ? m_cfg.backupIntervalMs : [] { return qint64(3600000); };
        if (p->jobsClient) { // (the hosting moved here: what the host before said of its last backup)
            jc.knownOk = p->jobsClient->status().lastSuccess;
            jc.knownOkSeq = p->jobsClient->okSeq();
        }
        p->jobs = std::make_unique<HostBackup>(jc);
        connect(p->jobs.get(), &HostBackup::statusChanged, this, [this, uuid] {
            scheduleState(uuid);
            emit projectChanged(uuid);
        });
        p->host->setSnapshotHook(p->jobs->protectiveSnapshotHook());
        p->jobs->removeOldFreezes();
        QString jobErr;
        if (!p->jobs->recoverJobs(&jobErr)) // a job that was cut off between its files and its commit is published now
            p->notices << tr("A snapshot job that was cut off could not be finished: %1").arg(jobErr);
    }
    connect(p->host.get(), &HostSession::peerJoined, this, [this, uuid](const QString &device, const QString &name) {
        if (Proj *q = m_projects.value(uuid)) {
            q->online.insert(device);
            q->peerNames.insert(device, name);
            noteSeen(q, device, m_clock->wallMs() / 1000);
            if (q->auth && device != m_id->deviceId()) {
                q->auth->peerConnected(device);
                q->auth->setPeerInSync(device, true); // (helper's choice: a joined device is taken as in step; it catches up at once)
            }
        }
        m_keys->peerJoined(uuid, device);
        emit projectChanged(uuid);
    });
    connect(p->host.get(), &HostSession::peerLeft, this, [this, uuid](const QString &device) {
        if (Proj *q = m_projects.value(uuid)) {
            bool still = false;
            if (q->host)
                for (const HostSession::PeerSummary &s : q->host->joinedPeers())
                    still = still || s.deviceId == device;
            if (!still) {
                q->online.remove(device);
                noteSeen(q, device, m_clock->wallMs() / 1000);
                q->complete.remove(device);
                if (q->auth && device != m_id->deviceId()) {
                    q->auth->setPeerInSync(device, false);
                    if (!meshReady(q, device))
                        q->auth->peerDisconnected(device);
                }
            }
        }
        emit projectChanged(uuid);
    });
    connect(p->host.get(), &HostSession::locksChanged, this, [this, uuid] {
        emit locksChanged(uuid);
        scheduleState(uuid);
    });
    connect(p->host.get(), &HostSession::committed, this, [this, uuid] { emit projectChanged(uuid); });
    connect(p->host.get(), &HostSession::peerHas, this, [this, uuid](const QString &, qint64 seq) {
        if (const Proj *q = m_projects.value(uuid); q && q->host && seq >= q->host->seq())
            emit projectChanged(uuid);
    });
    // 0.99.0 (AU-18): the host says so when a save fails and when it takes changes again
    connect(p->host.get(), &HostSession::storageFailed, this, [this, uuid](const QString &why) {
        const Proj *q = m_projects.value(uuid);
        if (q && !q->lastNote.value(QStringLiteral("storage")).isEmpty() && q->lastNote.value(QStringLiteral("storage")) == why)
            return; // (the same reason again at the next try: said once)
        if (Proj *w = m_projects.value(uuid))
            w->lastNote.insert(QStringLiteral("storage"), why);
        emit notice(tr("This device, the host of \"%1\", could not save a change (%2). Changes from all devices wait; Live Sync tries again every 30 seconds and goes on by itself when saving works.")
                        .arg(q ? q->entry.title : QString(), why));
    });
    connect(p->host.get(), &HostSession::storageRecovered, this, [this, uuid] {
        Proj *q = m_projects.value(uuid);
        if (q)
            q->lastNote.remove(QStringLiteral("storage"));
        emit notice(tr("Saving works again for \"%1\": the changes that waited are taken now.").arg(q ? q->entry.title : QString()));
    });
    refreshHostInfo(p);
    // the loopback session: this device's windows are clients of its own host
    ClientSession::Config cc;
    cc.folder = entry.folder;
    cc.uuid = entry.uuid;
    cc.deviceId = m_id->deviceId();
    cc.deviceName = o.hostName;
    cc.clock = m_scopedClock.get();
    cc.loopback = true;
    cc.host = p->host.get();
    cc.nameOf = [this, uuid = entry.uuid](const QString &device) { return nameOfMember(uuid, device); };
    cc.notRead = [this, uuid = entry.uuid](const QString &opId) { return notReadHere(uuid, opId); };
    p->client = std::make_unique<ClientSession>(cc);
    if (!p->client->open(&why)) {
        p->client.reset();
        p->jobs.reset();
        p->host->stop();
        p->host.reset();
        m_registry->releaseHost(entry.uuid);
        return fail(why);
    }
    wireClient(p);
    joinOwnHost(p);
    refreshKeys(p);
    p->problem.clear();
    if (m_hostFailed.remove(entry.uuid))
        emit notice(tr("\"%1\" is shared again.").arg(entry.title));
    emit projectsChanged();
    return true;
}

void Service::joinOwnHost(Proj *p)
{
    const QByteArray hostPin = QCryptographicHash::hash(QByteArray("loopback-host") + p->entry.uuid.toUtf8(), QCryptographicHash::Sha256);
    MemLink::Pair pair = MemLink::createPair(hostPin, m_id->pin(), p->host.get());
    pair.a->setOwnProgram();
    pair.b->setOwnProgram();
    p->loop = pair.a;
    p->host->addLink(ScopedLink::wrap(pair.a));
    // (0.111.0) this device's windows go on by themselves when the link to their own host ended, by a full drive most of all. A guest
    // connects anew after every error; here nothing did, and Live Sync of the device stood still until the program was started again.
    connect(pair.b, &Link::closed, this, [this, uuid = p->entry.uuid, session = p->client.get()] {
        QTimer::singleShot(kOwnHostRetryMs, this, [this, uuid, session] {
            Proj *q = m_projects.value(uuid);
            if (!m_running || !q || !q->host || q->retired || q->client.get() != session || session->isAttached())
                return;
            ServiceScope scope;
            joinOwnHost(q);
        });
    });
    p->client->attach(ScopedLink::wrap(pair.b));
}

// The session of this device itself (as the host, or by itself) takes in the changes of its own windows that still wait: those that were set
// aside because another device writes there, or all of them. False when some are left (a full drive).
bool Service::finishOwn(const QString &uuid, bool all, int ms)
{
    const auto waits = [this, uuid, all] {
        const Proj *p = m_projects.value(uuid);
        if (!p || !p->host || !p->client)
            return false;
        const QList<OutboxEntry> l = p->client->outbox().pending();
        return std::any_of(l.begin(), l.end(), [all](const OutboxEntry &e) { return all || e.aside; });
    };
    if (!waits())
        return true;
    {
        ServiceScope scope;
        m_projects.value(uuid)->client->settleNow();
    }
    QEventLoop loop;
    QTimer look;
    int left = ms / 20;
    connect(&look, &QTimer::timeout, &loop, [&] {
        if (!waits() || --left <= 0)
            loop.quit();
    });
    look.start(20);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    return !waits();
}

void Service::stopProject(const QString &uuid, bool removeEntry)
{
    Proj *p = m_projects.take(uuid);
    if (!p)
        return;
    m_keys->forget(uuid);
    p->retry.stop();
    if (!removeEntry)
        keepSeen(p);
    p->auth.reset();
    if (p->meet) {
        p->meet->detach();
        p->meet.reset();
    }
    if (p->client) {
        p->client->detach();
        p->client.reset();
    }
    if (p->rawLink)
        p->rawLink->close();
    p->jobsClient.reset();
    p->jobs.reset();
    if (p->host) {
        p->host->stop();
        p->host.reset();
        m_registry->releaseHost(uuid);
    }
    p->backend.reset();
    p->scope.reset();
    if (p->link)
        p->link->close();
    delete p;
    if (removeEntry && m_registry)
        m_registry->remove(uuid);
    emit projectsChanged();
}

// ---------------------------------------------------------------- 0.111.0: without a connection to the host

VersionSite Service::usedSite(const QString &uuid) const { return VersionSite::fromJson(m_registry->lastSite(uuid), m_id->deviceId()); }

// how far this device has counted, beside the folder: the commits of the host's line, and the versions
void Service::noteCount(const Proj *p)
{
    if (p->serving())
        m_registry->noteCount(p->entry.uuid, p->host->epoch(), p->host->seq(), p->host->versions().site().toJson());
    else if (p->host || p->client)
        m_registry->noteSite(p->entry.uuid, (p->host ? p->host->versions() : p->client->versions()).site().toJson());
}

// 0.114.0
bool Service::lookForStrangers(Proj *p, const QStringList &docs)
{
    return p->host ? p->host->lookForStrangers(docs) : p->client && p->client->lookForStrangers(docs);
}

void Service::tellStrangers(const QString &uuid, const KnownFiles::Strangers &found)
{
    Proj *p = m_projects.value(uuid);
    if (!p)
        return;
    std::fprintf(stderr, "Live Sync: another program wrote into the folder of \"%s\": %lld older, %lld unknown, %lld gone, %lld beside the project's files\n", qPrintable(uuid),
                 static_cast<long long>(found.older.size()), static_cast<long long>(found.other.size()), static_cast<long long>(found.gone.size()),
                 static_cast<long long>(found.aside.size()));
    // (a sync program can do it every few minutes: once an hour is enough to know)
    if (p->strangersTold >= 0 && m_clock->now() - p->strangersTold < 3600000)
        return;
    p->strangersTold = m_clock->now();
    const QString who = tr("Another program (a sync program such as OneDrive?) changed files in the folder of \"%1\" on this device.").arg(p->entry.title);
    QString what;
    if (!found.other.isEmpty())
        what = tr("Live Sync does not know these texts. Nothing is replaced by them or lost: where they differ from the other devices' you are asked which one stays, and "
                  "copies are in the project's folder settings/conflicts.");
    else if (!found.older.isEmpty() || !found.gone.isEmpty())
        what = tr("They were older than what Live Sync has, or are missing. The newest texts stay, or come back from the other devices.");
    else
        what = tr("They are no files of the project and lie in its folder settings/conflicts now.");
    p->folderNote = who + QLatin1Char(' ') + what;
    emit folderTouched(uuid);
    emit notice(p->folderNote);
}

QString Service::takeFolderNote(const QString &uuid)
{
    Proj *p = m_projects.value(uuid);
    return p ? std::exchange(p->folderNote, QString()) : QString();
}

// The host is not reached for a while: this device works by itself. Its session is one like a host's (every change is a commit, the
// windows notice no difference), but nobody else joins it, and it is no host for the authority.
bool Service::mayGoAlone(const Proj &p) const
{
    const ClientSession *c = p.client.get();
    if (!c || c->isLoopback() || !c->replicaReady() || !c->isVersioned() || !p.auth)
        return false;
    const Member *me = p.auth->membership().find(m_id->deviceId());
    return me && me->editor;
}

bool Service::goAlone(Proj *p, bool inDoubt)
{
    ClientSession *c = p->client.get();
    if (!m_running || p->host || !mayGoAlone(*p) || p->auth->handoverRunning())
        return false;
    const QString uuid = p->entry.uuid;
    if (p->auth->isHost()) { // (it is the host by the signed list, and could not begin yet: startAgain)
        p->aloneRetryAt = m_clock->now() + kHostRetryMs;
        return activateHost(p, p->auth->epoch(), nullptr, QJsonArray(), true);
    }
    p->baseSeq = c->seq();
    p->based = c->epoch() == p->auth->epoch();
    p->locksBefore = c->heldLocks() + c->othersLocks().keys();
    QJsonArray held;
    for (const QString &r : c->heldLocks()) {
        const proto::Token t = c->token(r);
        held.append(QJsonObject{{QStringLiteral("resource"), r}, {QStringLiteral("device"), m_id->deviceId()}, {QStringLiteral("session"), QStringLiteral("main")},
                                {QStringLiteral("name"), m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName}, {QStringLiteral("lease"), t.lease}});
    }
    QString why;
    if (!beginHost(p, qMax<qint64>(1, c->epoch()), &why, true)) {
        p->aloneRetryAt = m_clock->now() + kHostRetryMs;
        if (!p->client) { // (the copy goes on as it was)
            removeOwnState(p->entry.folder);
            startClientPart(p);
        }
        emit notice(tr("\"%1\" cannot be changed on this device while it is not connected: %2").arg(p->entry.title, why));
        return false;
    }
    ServiceScope scope;
    p->host->adoptLocks(held);
    if (inDoubt)
        p->host->setInDoubt(true);
    startMeeting(p);
    scheduleState(uuid);
    emit projectChanged(uuid);
    return true;
}

// Looks for the host while this device works by itself.
void Service::startMeeting(Proj *p)
{
    endMeeting(p);
    const QString uuid = p->entry.uuid;
    ClientSession::Config cc;
    cc.folder = p->entry.folder;
    cc.uuid = uuid;
    cc.deviceId = m_id->deviceId();
    cc.deviceName = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    cc.clock = m_scopedClock.get();
    cc.own = p->host.get();
    cc.known = p->known.get();
    cc.keysHere = [this, uuid] { return m_keys->keysHere(uuid); };
    cc.takeKeys = [this, uuid](const QJsonObject &keys) { m_keys->takeKeys(uuid, keys); };
    cc.nameOf = [this, uuid](const QString &device) { return nameOfMember(uuid, device); };
    cc.backupMade = [this, uuid] {
        Proj *q = m_projects.value(uuid);
        if (!q || !q->jobs)
            return true;
        if (!q->backupAsked) {
            q->backupAsked = true;
            ServiceScope scope;
            return !q->jobs->requestBackup() && !q->jobs->running(); // (none can be made: the versions keep what is needed)
        }
        return !q->jobs->running();
    };
    p->meet = std::make_unique<ClientSession>(cc);
    p->locksAsked.clear();
    p->backupAsked = false;
    p->meet->open();
    wireMeeting(p);
    armRetry(p);
    connectClient(p);
}

void Service::endMeeting(Proj *p)
{
    if (!p->meet)
        return;
    p->retry.stop();
    p->meet->disconnect(this);
    QPointer<TlsLink> old = p->link;
    p->link = nullptr;
    p->meet->detach();
    p->meet.release()->deleteLater(); // (it may be the one that called)
    if (old)
        old->close();
}

void Service::wireMeeting(Proj *p)
{
    const QString uuid = p->entry.uuid;
    ClientSession *c = p->meet.get();
    wireToHost(p, c);
    connect(c, &ClientSession::metUp, this, [this, uuid] { meetingDone(uuid); }, Qt::QueuedConnection);
    connect(c, &ClientSession::lockGranted, this, [this, uuid] { meetingDone(uuid); }, Qt::QueuedConnection);
    connect(c, &ClientSession::lockDenied, this, [this, uuid] { meetingDone(uuid); }, Qt::QueuedConnection);
    connect(c, &ClientSession::meetingTold, this, [this, uuid](const QList<Conflict> &conflicts, const QList<ReconcilePlan::Note> &notes) { tellMeeting(uuid, conflicts, notes); });
    connect(c, &ClientSession::meetingFailed, this, [this, uuid](const QString &code, const QString &why) {
        Proj *q = m_projects.value(uuid);
        if (!q)
            return;
        const QString before = q->storageProblem;
        q->storageProblem = code == QLatin1String("NO_SPACE_HERE")
            ? tr("This device has no free space left, so Live Sync cannot fetch what was written on other devices. Your changes are kept here, and Live Sync goes on when there is space again.")
            : code == QLatin1String("NO_SPACE") ? tr("The host has no free space left, so it cannot take your changes now. They are kept on this device and sent when the host has space again.")
            : tr("The changes made on this device could not be brought together with the host's state yet. They are kept here, and Live Sync tries again by itself.");
        if (q->storageProblem == before)
            return; // (told already)
        std::fprintf(stderr, "Live Sync: \"%s\" could not be brought together with the host's state yet: %s %s\n", qPrintable(uuid), qPrintable(code), qPrintable(why));
        scheduleState(uuid);
    });
}

QList<Conflict> Service::questions(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p ? questionsIn(p->entry.folder) : QList<Conflict>();
}

bool Service::answerQuestion(const QString &uuid, const QString &id, Keep keep, const AnswerTexts &texts, QString *why, bool *later)
{
    if (later)
        *later = false;
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    Proj *p = m_projects.value(uuid);
    if (!p || !p->client)
        return fail(tr("The project is not shared on this device."));
    if (const QString no = readOnlyReason(*p); !no.isEmpty())
        return fail(tr("The project cannot be changed here now: %1.").arg(no));
    Conflict q;
    if (!findQuestion(p->entry.folder, id, &q))
        return fail(tr("This question is answered already."));
    // (the answer goes by what is in the copy: a change of the same document that is still on its way comes first)
    const QString doc = q.doc.isEmpty() ? QString() : QStringLiteral("doc:") + q.doc;
    for (const OutboxEntry &e : p->client->outbox().pending()) {
        const QStringList changes = p->client->resourcesOfUnits(e.units);
        if ((doc.isEmpty() || !changes.contains(doc)) && !changes.contains(QStringLiteral("conflict:") + id))
            continue;
        if (later)
            *later = true;
        return fail(tr("The last changes are still being saved. Try it again in a moment."));
    }
    const Answer a = answerFor(p->entry.folder, q, keep, texts, QDateTime::fromMSecsSinceEpoch(m_clock->wallMs()));
    if (!a.error.isEmpty())
        return fail(tr("The answer could not be saved: %1.").arg(a.error));
    proto::Unit u;
    u.name = QStringLiteral("answer:") + id;
    u.ops = a.ops;
    QHash<QString, QByteArray> contents;
    for (const auto &f : a.put) {
        proto::FileOp op;
        op.path = f.first;
        op.hash = sha256Hex(f.second);
        op.size = f.second.size();
        contents.insert(op.hash, f.second);
        u.files << op;
    }
    for (const QString &path : a.remove) {
        proto::FileOp op;
        op.kind = proto::FileOp::Remove;
        op.path = path;
        u.files << op;
    }
    QString err;
    ServiceScope scope;
    const QString opId = p->client->submit({u}, contents, &err);
    if (opId.isEmpty())
        return fail(tr("The answer could not be saved: %1.").arg(err));
    p->client->noteOfService(opId);
    // The windows read the answer when it is in the copy, and that can take a while (the host sleeps). What is typed into the same document
    // until then stands on the text from before the answer: it is a second version of it, and never written over the answer. (Found by the
    // random test: the version the writer had just chosen was gone.)
    const auto unsent = p->client->unsentContents();
    if (const auto it = unsent.constFind(opId); it != unsent.constEnd())
        for (Window *w : std::as_const(m_windows))
            if (w->uuids.contains(uuid))
                w->unread[uuid].insert(opId, *it);
    scheduleState(uuid);
    return true;
}

void Service::meetingDone(const QString &uuid)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !p->meet || !p->alone() || !p->client || !p->meet->meeting() || !p->meet->meeting()->isDone())
        return;
    ServiceScope scope;
    // the documents that are being written in here go on being so: their locks come first
    QStringList need;
    for (const QString &r : p->client->heldLocks())
        if (!p->meet->holds(r) && !p->locksAsked.contains(r))
            need << r;
    if (!need.isEmpty()) {
        p->locksAsked.unite(QSet<QString>(need.begin(), need.end()));
        p->meet->lock(need);
        return; // (goes on with the answer)
    }
    const qint64 seq = p->host->seq();
    if (p->backend)
        p->backend->flushPending(true, nullptr); // what the backend holds back
    if (p->host->seq() != seq || (p->jobs && p->jobs->running())) { // (looks again)
        QTimer::singleShot(250, this, [this, uuid] {
            if (Proj *q = m_projects.value(uuid); q && q->meet && q->meet->meeting())
                q->meet->meetAgain();
        });
        return;
    }
    ClientSession::Became became;
    QString why;
    if (!p->meet->becomeCopy(&became, &why)) {
        p->storageProblem = tr("The changes made on this device could not be brought together with the host's state yet. They are kept here, and Live Sync tries again by itself.");
        scheduleState(uuid);
        QTimer::singleShot(kHostRetryMs, this, [this, uuid] {
            if (Proj *q = m_projects.value(uuid); q && q->meet && q->meet->meeting())
                q->meet->meetAgain();
        });
        return;
    }
    const QStringList held = p->client->heldLocks();
    QList<OutboxEntry> waiting;
    for (const OutboxEntry &e : p->client->waitingChanges())
        if (!p->host->knowsOp(e.opId))
            waiting << e;
    const QStringList done = [&] {
        QStringList l;
        for (const OutboxEntry &e : p->client->waitingChanges())
            if (p->host->knowsOp(e.opId))
                l << e.opId;
        return l;
    }();
    p->client->disconnect(this);
    p->client->detach();
    p->locksAsking = p->client->waitingLocks();
    for (const QString &id : done)
        p->client->outbox().done(id);
    p->client.reset();
    p->jobs.reset();
    p->host->disconnect(this);
    p->host->stop();
    p->host.reset();
    p->backend.reset();
    m_registry->releaseHost(uuid);
    removeOwnState(p->entry.folder);
    p->meet->disconnect(this);
    p->client = std::move(p->meet);
    p->online.clear();
    p->online.insert(p->entry.hostDeviceId);
    p->awaySince = -1;
    p->storageProblem.clear();
    wireClient(p);
    // the windows: what the host's state changes comes to them as one commit of another device; what they made and did not hand over yet
    // was made from the state before
    for (Window *w : std::as_const(m_windows))
        if (auto told = w->unseen.find(uuid); told != w->unseen.end())
            for (Window::Told &t : *told)
                for (qint64 &rev : t.before)
                    rev = proto::kNotRead;
    tellBecame(uuid, became);
    p->client->goOnAsCopy(waiting, became);
    for (const QString &r : held)
        if (!p->client->holds(r))
            tellWindows(uuid, local::msg(local::LOCK_EVT, {{"uuid", uuid}, {"kind", "revoked"}, {"resource", r}, {"reason", QString()}}));
    QStringList unused;
    for (const QString &r : p->client->heldLocks())
        if (!held.contains(r))
            unused << r;
    p->client->unlock(unused);
    scheduleState(uuid);
    emit locksChanged(uuid);
    emit projectChanged(uuid);
}

// to the windows: what became another thing than they have, as one commit of another device
void Service::tellBecame(const QString &uuid, const ClientSession::Became &became)
{
    const Proj *p = m_projects.value(uuid);
    if (!p || !p->client || (became.ops.isEmpty() && became.paths.isEmpty()))
        return;
    QJsonArray ops;
    for (const Op &op : became.ops)
        ops.append(proto::toJson(op));
    QJsonObject revs;
    for (auto it = became.before.constBegin(); it != became.before.constEnd(); ++it)
        revs.insert(it.key(), double(p->client->revOf(it.key())));
    tellChange(uuid, local::msg(local::EVENT, {{"uuid", uuid}, {"seq", double(p->client->seq())}, {"opId", QString()}, {"actor", QString()}, {"own", false},
                                                 {"ops", ops}, {"paths", QJsonArray::fromStringList(became.paths)}, {"revs", revs}}),
               became.before, ClientSession::Newer::changedBy(ops, became.paths, became.before.keys(), p->entry.folder));
}

bool Service::notReadHere(const QString &uuid, const QString &opId) const
{
    return std::any_of(m_windows.cbegin(), m_windows.cend(), [&](const Window *w) {
        const auto waiting = w->unread.constFind(uuid);
        return waiting != w->unread.constEnd() && waiting->contains(opId);
    });
}

QString Service::nameOfMember(const QString &uuid, const QString &device) const
{
    if (device == m_id->deviceId())
        return m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    const Proj *p = m_projects.value(uuid);
    if (p && p->auth)
        if (const Member *mb = p->auth->membership().find(device); mb && !mb->name.isEmpty())
            return p->peerNames.value(device, mb->name);
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == device)
            return r.name;
    return QString();
}

// what the writer has to know of a meeting
void Service::tellMeeting(const QString &uuid, const QList<Conflict> &conflicts, const QList<ReconcilePlan::Note> &notes)
{
    Proj *p = m_projects.value(uuid);
    if (!p)
        return;
    if (!conflicts.isEmpty())
        emit projectChanged(uuid);
    const auto more = [&](const char *name, ReconcilePlan::Note::What what) {
        QJsonArray l = p->met.value(QLatin1String(name)).toArray();
        for (const ReconcilePlan::Note &n : notes)
            if (n.what == what && !l.contains(n.title))
                l.append(n.title);
        if (!l.isEmpty())
            p->met.insert(QLatin1String(name), l);
    };
    more("kept", ReconcilePlan::Note::Kept);
    more("place", ReconcilePlan::Note::PlaceOfHost);
    more("trash", ReconcilePlan::Note::InTrash);
    tellMet(uuid);
}

// (a device without a window keeps it until one opens the project)
void Service::tellMet(const QString &uuid)
{
    Proj *p = m_projects.value(uuid);
    if (!p || p->met.isEmpty() || std::none_of(m_windows.cbegin(), m_windows.cend(), [&](const Window *w) { return w->uuids.contains(uuid); }))
        return;
    QJsonObject m = local::msg(local::MET, std::exchange(p->met, QJsonObject()));
    m.insert(QStringLiteral("uuid"), uuid);
    tellWindows(uuid, m);
}

// every second: a device that has not reached the host for some seconds goes on by itself
void Service::lookWhoIsAlone()
{
    if (m_cfg.aloneMs < 0)
        return;
    const qint64 now = m_clock->now();
    for (const QString &uuid : m_projects.keys()) {
        Proj *p = m_projects.value(uuid);
        if (!p || p->host || !p->client || p->client->isLoopback())
            continue;
        const ClientSession::State st = p->client->state();
        // (a device that is reached and does not host the project is as good as none: both can take the other for the host, when one of them
        // was killed while the hosting went over to it. Found by the random test: nobody hosted, and nobody could write any more.)
        const bool hostsNot = st == ClientSession::State::Failed && p->client->failure().startsWith(QLatin1String("UNKNOWN_PROJECT"));
        if (st != ClientSession::State::Offline && st != ClientSession::State::Idle && st != ClientSession::State::Connecting && !hostsNot) {
            p->awaySince = -1;
        } else if (p->awaySince < 0) {
            p->awaySince = p->client->silentSince() >= 0 ? p->client->silentSince() : now; // (0.111.0: a host that fell silent is away since it was heard last)
        } else if (now - p->awaySince >= m_cfg.aloneMs && now >= p->aloneRetryAt) {
            goAlone(p, false);
        }
    }
}

QString Service::shareProject(const QString &folder, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QString();
    };
    if (!m_running)
        return fail(tr("Live Sync is not running."));
    const QString file = Project::resolveProjectFile(folder);
    if (file.isEmpty() || !file.endsWith(QLatin1String(".qbx")))
        return fail(tr("Only projects in Quillbinder's own format can be shared."));
    const QString dir = QFileInfo(file).absolutePath();
    RegistryEntry known;
    if (m_registry->findByFolder(dir, &known))
        return known.uuid;
    if (const EarlierSharing s = earlierSharing(dir); s.there || s.locked) // (0.114.0: the windows ask the writer first, and have it put aside)
        return fail(sharedElsewhereText(s));
    RegistryEntry e;
    e.uuid = Registry::newUuid();
    e.host = true;
    e.folder = dir;
    e.title = Project::nameOf(file);
    e.hostDeviceId = m_id->deviceId();
    e.hostName = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    e.epoch = 1;
    QString why;
    if (!m_registry->upsert(e, &why))
        return fail(why);
    makeReadyToShare(dir);
    startHost(e);
    Proj *p = m_projects.value(e.uuid);
    if (!p || !p->serving()) {
        const QString reason = p ? p->problem : QStringLiteral("unknown");
        stopProject(e.uuid, true);
        removeSharingFiles(dir);
        return fail(reason);
    }
    return e.uuid;
}

static std::unique_ptr<Outbox> stoppedOutboxOf(const Registry *reg, const QString &uuid, RegistryEntry *entry);

bool Service::stopSharing(const QString &uuid, QString *error)
{
    Q_UNUSED(error);
    RegistryEntry e;
    if (!m_registry || !m_registry->find(uuid, &e))
        return false;
    const bool host = e.host, taken = finishOwn(uuid, true, 3000);
    if (!m_registry || !m_registry->find(uuid, &e)) // (it ended while that was waited for)
        return false;
    // the others are told first, by a last signed list of devices that names only this device: they keep their copies as projects
    // of their own and none of them takes over hosting (before, they got only BYE and one of them became the host 30 s later)
    if (Proj *p = m_projects.value(uuid); host && p && p->auth && p->auth->isHost()) {
        ServiceScope scope;
        p->auth->endSharing();
    }
    tellWindows(uuid, local::msg(local::ENDED, {{"uuid", uuid}})); // (0.100.0, S-F05: the windows open the project as one of their own)
    // LIVESYNC-2: what this device sent to its outbox and the host did not confirm yet becomes recovery drafts, kept with the folder
    // (a stopped project is listed too, see drafts()); before it stayed in a folder that nothing opened again
    const Proj *running = m_projects.value(uuid);
    const bool alone = running && running->alone(), session = running && running->client;
    // (0.111.0: a session of this device itself has taken everything into the folder, unless the drive is full)
    if (Proj *p = m_projects.value(uuid); p && p->client && ((!host && !alone) || !taken))
        p->client->pendingToDrafts(tr("Sharing ended before the host confirmed it"));
    stopProject(uuid, false);
    if (host || alone)
        removeSharingFiles(e.folder);
    dropServerKeys(e.folder);
    // the entry stays, marked, so that the folder is never taken for a copy of a project that is shared elsewhere
    e.stopped = true;
    m_registry->forgetState(uuid);
    if (host && taken)
        m_registry->remove(uuid);
    else {
        e.host = false; // (a host's project with drafts is listed like any other that is not shared any more)
        m_registry->upsert(e);
        // 0.115.0: a copy that no session has open, since it could not be used: what it did not send yet becomes drafts, too (with a key that opens them)
        if (!session && QFileInfo(e.folder).isDir()) {
            const ServiceScope scope;
            const vault::Scope encrypted(e.folder);
            if (const std::unique_ptr<Outbox> ob = stoppedOutboxOf(m_registry.get(), uuid, nullptr))
                for (const OutboxEntry &d : ob->pending())
                    ob->toDraft(d.opId, tr("Sharing ended before the host confirmed it"));
        }
    }
    m_cannotOpen.remove(uuid);
    emit projectsChanged();
    return true;
}

QList<Service::JoinedTrouble> Service::joinedTrouble() const
{
    QList<JoinedTrouble> l;
    if (!m_registry)
        return l;
    for (const RegistryEntry &e : m_registry->entries()) {
        const Proj *p = m_projects.value(e.uuid);
        if (e.host || e.stopped || (p && p->host))
            continue;
        JoinedTrouble t{e.uuid, e.title, e.folder, e.hostName, JoinedTrouble::Damaged};
        if (!QFileInfo(e.folder).isDir()) {
            t.why = JoinedTrouble::Gone;
        } else if (m_keys->waitsFor(e.uuid)) {
            t.why = JoinedTrouble::Waiting;
        } else {
            switch (crypto::accessFor(e.folder)) {
            case crypto::Access::NoSecretKey:
            case crypto::Access::PublicKeyMissing: t.why = JoinedTrouble::NoKey; break;
            case crypto::Access::MarkerDamaged: break;
            case crypto::Access::Plain:
            case crypto::Access::Ready:
                if (!m_cannotOpen.contains(e.uuid) && (!p || p->client || p->problem.isEmpty()))
                    continue;
                break;
            case crypto::Access::NeedsPassphrase: // (the passphrase, the key store or a program with encryption opens it)
            case crypto::Access::NeedsDeviceKey:
            case crypto::Access::Unavailable: continue;
            }
        }
        l << t;
    }
    return l;
}

void Service::noteCannotOpen(const QString &uuid, bool cannot)
{
    if (cannot)
        m_cannotOpen.insert(uuid);
    else
        m_cannotOpen.remove(uuid);
}

void Service::setAccess(const QString &uuid, const QString &deviceId, Role role)
{
    if (role == Role::None) { // 0.112.0: a server that is taken out: nothing is encrypted to its key any more
        removeServerKey(uuid, deviceId);
        m_keys->takeAwayFrom(uuid, deviceId); // 0.113.0
    }
    RegistryEntry e;
    if (!m_registry->find(uuid, &e))
        return;
    if (role == Role::None)
        e.access.remove(deviceId);
    else
        e.access.insert(deviceId, role == Role::Editor ? QStringLiteral("editor") : QStringLiteral("reader"));
    m_registry->upsert(e);
    if (Proj *p = m_projects.value(uuid)) {
        p->entry = e;
        publishAccess(p);
        if (p->host) {
            ServiceScope scope;
            p->host->refreshRoles(); // (before: a joined device kept its role until it connected again)
        }
        if (role == Role::None) {
            const auto it = p->mesh.find(deviceId);
            if (it != p->mesh.end()) {
                QPointer<TlsLink> link = it->link, dialing = it->dialing;
                if (link)
                    link->close(QStringLiteral("NO_ACCESS"));
                if (dialing)
                    dialing->close(QStringLiteral("NO_ACCESS"));
            }
        }
    }
    emit projectChanged(uuid);
}

// ---------------------------------------------------------------- the keys of the servers (0.112.0, ServerKeys.h and Reseal.h)

HostSession *Service::servingHost(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p && !p->retired ? p->serving() : nullptr;
}
ClientSession *Service::remoteSession(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p && !p->serving() ? p->remote() : nullptr;
}
bool Service::worksAlone(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p && p->alone();
}
QByteArray Service::identityOf(const QString &uuid, const QString &device) const
{
    const Proj *p = m_projects.value(uuid);
    return p ? publicKeyOf(p, device) : QByteArray();
}
void Service::keysChanged(const QString &uuid)
{
    if (Proj *p = m_projects.value(uuid)) {
        refreshKeys(p);
        emit sealingChanged(uuid);
        emit projectChanged(uuid);
    }
}

namespace {
QString resealMark(const QString &folder) { return folder + QStringLiteral("/livesync-local/reseal.json"); }
constexpr int kResealAgainMs = 60000;
constexpr int kTakeAgainMs = 1000, kTakeAgain = 30; // the access to a project that was changed over could not be taken
constexpr int kRenewSliceMs = 40, kRenewPauseMs = 20; // renewLocalFiles: at most a third of the time of the thread that everything else of Live Sync runs in ...
constexpr qint64 kRenewAtMost = 16 * 1024 * 1024;     // ... which holds each file in memory
}

QByteArray Service::publicKeyOf(const Proj *p, const QString &device) const
{
    if (device == m_id->deviceId())
        return m_id->publicKeyDer();
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == device && !r.publicKey.isEmpty())
            return r.publicKey;
    const Member *m = p->auth ? p->auth->membership().find(device) : nullptr;
    return m ? m->key : QByteArray();
}

void Service::noteReseal(const QString &folder) { safesave::writeFile(resealMark(folder), "{}", nullptr); }

QString Service::keyBefore(const QString &folder) const { return crypto::projectkeys::keyBefore(folder); }

// 0.115.0: what a device writes into an encrypted project is encrypted to the owner's keys as well. A device that joined such a project before it was allowed
// to read it does not have their public parts: it could write nothing into its copy, also when it was allowed later. So the server took it out, and it joined
// once more. The marker of a project on a server has them. They are taken from there as soon as the marker names a key of this device, and never before: a
// device that cannot read its copy must not count as one that has the project, or it could become the host.
bool Service::takeOwnersKeys(const QString &folder)
{
    const crypto::Recipients r = crypto::settingsOf(folder).recipients;
    const QStringList owners = r.owners(), all = r.list();
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        const crypto::KeyRing &ring = crypto::KeyRing::device();
        if (!r.isComplete() || std::all_of(owners.begin(), owners.end(), [&](const QString &f) { return ring.contains(f); })
            || std::none_of(all.begin(), all.end(), [&](const QString &f) { return ring.hasSecret(f); }))
            return false;
    }
    return serverkeys::takeOwners(folder);
}

// The marker says which keys the project is encrypted to. Called when the project is opened, when this device begins to host it, and
// whenever a marker came: what is written from here on is encrypted to them, and the host brings the files that are there in line.
void Service::refreshKeys(Proj *p)
{
    if (!p->scope || !p->scope->encrypted())
        return;
    const QString folder = p->entry.folder, uuid = p->entry.uuid;
    if (m_cfg.server)
        serverkeys::takeOwners(folder);
    else
        takeOwnersKeys(folder);
    QStringList missing;
    const bool servers = serverkeys::take(folder, [this, p](const QString &device) { return publicKeyOf(p, device); }, &missing);
    if (missing != p->unproven) {
        p->unproven = missing;
        if (!missing.isEmpty())
            emit notice(tr("\"%1\" names a server whose key this device does not know (%2). What is written here is not encrypted to that key.")
                            .arg(p->entry.title, missing.join(QStringLiteral(", "))));
    }
    const crypto::ProjectSettings settings = crypto::settingsOf(folder);
    if (!settings.encryptedProject)
        return;
    const bool ownKeys = !settings.keySet.isEmpty(); // 0.113.0
    if (!ownKeys) { // (it may get keys of its own while this device is away, or in the middle of taking them in)
        p->takeAgain = 0;
        const QString file = crypto::projectkeys::keyBeforeFile(folder);
        if (QByteArray b; !QFileInfo::exists(file) || !vault::readFile(file, &b) || QJsonDocument::fromJson(b).object().value(QStringLiteral("writer")).toString() != settings.recipients.writer)
            safesave::writeFile(file, QJsonDocument(QJsonObject{{QStringLiteral("writer"), settings.recipients.writer}}).toJson(QJsonDocument::Compact), nullptr);
    } else {
        namespace pk = crypto::projectkeys;
        const bool late = QB_TEST_ENV_SET("QB_TEST_KEYS_LATE"); // (a test: as if this came later)
        if (!late && !pk::hasAccess(settings.keySet)) // the project was changed over on another device just now
            if (const QString old = keyBefore(folder); !old.isEmpty() && pk::acceptChangeOver(old, pk::accessFile(folder, pk::deviceKey().fingerprint), pk::projectFileOf(folder), p->entry.title))
                pk::setPlace(settings.keySet, p->entry.title, folder);
        if (!late && pk::hasAccess(settings.keySet)) {
            QFile::remove(pk::keyBeforeFile(folder));
            p->takeAgain = 0;
        } else if (++p->takeAgain <= kTakeAgain && QFileInfo::exists(pk::keyBeforeFile(folder))) { // (this device's key may be busy, or its file not there yet)
            QTimer::singleShot(kTakeAgainMs, this, [this, uuid] {
                if (Proj *q = m_projects.value(uuid))
                    refreshKeys(q);
            });
        }
        if (late)
            return;
        pk::open(folder); // (the key may be a new one, and this device's access with it)
        QMetaObject::invokeMethod(m_keys.get(), [k = m_keys.get(), uuid] { k->ready(uuid); }, Qt::QueuedConnection);
    }
    vault::setRecipients(folder, settings.recipients.list());
    if (ownKeys && crypto::projectkeys::hasAccess(settings.keySet)) {
        p->toRenew = Reseal::encryptedOtherwise(folder, liveSyncFiles(folder), settings.recipients.list());
        if (!p->toRenew.isEmpty() && !p->renewing) {
            p->renewing = true;
            QMetaObject::invokeMethod(this, [this, uuid] { renewLocalFiles(uuid); }, Qt::QueuedConnection);
        }
    }
    // (a device that does not trust a key in the marker would take the files away from that server; one that works by itself leaves the files
    // alone until it has met the host. A server does this work only for the readers that it entered itself: 0.112.1)
    // 0.113.0: in a project with keys of its own every host looks, also one that took the project over from a host that was in the middle of it.
    if (!missing.isEmpty() || !p->serving() || (!ownKeys && !(servers && !m_cfg.server) && !QFileInfo::exists(resealMark(folder)))) {
        delete p->reseal;
        return;
    }
    if (!p->reseal) {
        p->reseal = new Reseal(p->host.get(), p->host.get());
        connect(p->reseal, &Reseal::progressed, this, [this, uuid] { emit sealingChanged(uuid); });
        connect(p->reseal, &Reseal::finished, this, [this, uuid, folder, servers](bool complete, const QString &why) {
            Proj *q = m_projects.value(uuid);
            if (!q || !q->reseal)
                return;
            q->resealProblem = why;
            if (complete && (!servers || m_cfg.server))
                QFile::remove(resealMark(folder));
            if (!complete) { // (the key is locked, the drive is full: looked at again later)
                std::fprintf(stderr, "Live Sync: files of \"%s\" could not be encrypted again yet: %s\n", qPrintable(q->entry.title), qPrintable(why));
                QTimer::singleShot(kResealAgainMs, q->reseal, [r = q->reseal, folder] {
                    if (r && !r->isRunning() && !r->isComplete()) {
                        if (!crypto::settingsOf(folder).keySet.isEmpty())
                            crypto::projectkeys::open(folder);
                        r->start();
                    }
                });
            }
            emit sealingChanged(uuid);
        });
    }
    p->reseal->start();
}

// When a project from before 0.113 gets a key of its own, nobody unlocks the old one after the next start of the program: what Live Sync keeps in the folder
// (who hosts, the members, what waits to be sent, the drafts, the host's log) has to be encrypted to the new key as long as the old one is at hand. (Before,
// the project did not open any more: "authority.json is damaged".) After every other change of a project's key it is done as well.
void Service::renewLocalFiles(const QString &uuid)
{
    Proj *p = m_projects.value(uuid);
    if (!p)
        return;
    p->renewing = false;
    if (!p->scope || !p->scope->encrypted())
        return;
    const QString folder = p->entry.folder;
    const QStringList keys = crypto::settingsOf(folder).recipients.list();
    QElapsedTimer t;
    t.start();
    while (!p->toRenew.isEmpty() && t.elapsed() < kRenewSliceMs) {
        const QString path = folder + QLatin1Char('/') + p->toRenew.takeFirst();
        const syncsafe::Stamp was = syncsafe::stampOf(path);
        // (written with the new key or removed meanwhile; a large one is a picture or a film that waits for its commit: the host gives it once more)
        if (!was.exists || was.size > kRenewAtMost || Reseal::encryptedOtherwise(folder, {path.mid(folder.size() + 1)}, keys).isEmpty())
            continue;
        QByteArray data;
        if (!vault::readFile(path, &data) || syncsafe::changedSince(was, path))
            continue; // (the old key is locked: tried again at the next start)
        ServiceScope scope;
        safesave::writeFile(path, data, nullptr);
    }
    if (!p->toRenew.isEmpty()) {
        p->renewing = true;
        QTimer::singleShot(kRenewPauseMs, this, [this, uuid] { renewLocalFiles(uuid); });
    }
}

Service::Sealing Service::sealing(const QString &uuid) const
{
    Sealing s;
    const Proj *p = m_projects.value(uuid);
    if (!p || !p->scope || !p->scope->encrypted())
        return s;
    s.encrypted = true;
    if (const crypto::ProjectSettings set = crypto::settingsOf(p->entry.folder); !set.keySet.isEmpty()) // 0.113.0: a server has access like any device
        for (const crypto::projectkeys::Device &d : crypto::projectkeys::read(p->entry.folder).devices)
            if (d.right == crypto::projectkeys::Right::Server)
                s.servers << d.card.device;
    for (const crypto::ServerKey &k : crypto::settingsOf(p->entry.folder).recipients.servers)
        if (!p->unproven.contains(k.name) && !k.reader && !s.servers.contains(k.device))
            s.servers << k.device;
    if (!p->reseal)
        return s;
    s.running = p->reseal->isRunning();
    s.complete = p->reseal->isComplete();
    s.done = p->reseal->done();
    s.total = p->reseal->total();
    s.problem = p->resealProblem;
    return s;
}

bool Service::setServerKey(const QString &uuid, const crypto::ServerKey &key, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    Proj *p = m_projects.value(uuid);
    if (!p || !p->serving() || !p->auth || !p->auth->isHost())
        return fail(tr("This device does not host the project just now."));
    if (!p->scope || !p->scope->encrypted())
        return fail(tr("The project is not encrypted."));
    if (!serverkeys::isProven(key, publicKeyOf(p, key.device)))
        return fail(tr("The server's key is not signed by the server."));
    crypto::ProjectSettings s = crypto::settingsOf(p->entry.folder);
    if (!s.encryptedProject || !s.converting.isEmpty())
        return fail(tr("The project is not encrypted."));
    if (!s.keySet.isEmpty()) { // 0.113.0: the server gets access like any other device, and no file is encrypted for it
        if (!m_keys->letServerIn(uuid, key, why))
            return false;
        if (p->reseal && !p->reseal->isRunning() && !p->reseal->isComplete())
            p->reseal->start();
        return true;
    }
    if (s.recipients.servers.contains(key) && p->unproven.isEmpty()) {
        if (p->reseal && !p->reseal->isRunning() && !p->reseal->isComplete())
            p->reseal->start();
        return true;
    }
    if (const QStringList old = p->host->tooOldFor(QLatin1String(kCapServerKeys)); !old.isEmpty())
        return fail(tr("%1 does not know servers for encrypted projects yet. Update Quillbinder there first.").arg(old.join(QStringLiteral(", "))));
    QString problem;
    if (!crypto::takePublicKey(key.fingerprint, key.publicKey, &problem))
        return fail(problem);
    s.recipients.servers.removeIf([&](const crypto::ServerKey &k) { return k.device == key.device; });
    s.recipients.servers << key;
    ServiceScope scope;
    if (!p->host->changeMarker(crypto::markerContent(s), &problem))
        return fail(problem);
    refreshKeys(p);
    emit sealingChanged(uuid);
    return true;
}

bool Service::removeServerKey(const QString &uuid, const QString &device, QString *why)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !p->serving() || !p->scope || !p->scope->encrypted())
        return true;
    crypto::ProjectSettings s = crypto::settingsOf(p->entry.folder);
    const QList<crypto::ServerKey> before = s.recipients.servers;
    if (s.recipients.servers.removeIf([&](const crypto::ServerKey &k) { return k.device == device; }) == 0)
        return true;
    keepOwnKey(&s, before);
    ServiceScope scope;
    // (noted first: when the program ends before all files are encrypted again, it goes on at the next start)
    safesave::writeFile(resealMark(p->entry.folder), "{}", nullptr);
    if (!p->host->changeMarker(crypto::markerContent(s), why))
        return false;
    refreshKeys(p);
    emit sealingChanged(uuid);
    return true;
}

// A copy that is no longer shared belongs to no server. (Its files stay readable for the server's key until they are written again; the
// server has a copy of them anyway.)
void Service::dropServerKeys(const QString &folder)
{
    crypto::ProjectSettings s = crypto::settingsOf(folder);
    if (m_cfg.server || !s.encryptedProject || s.recipients.servers.isEmpty())
        return;
    const QList<crypto::ServerKey> before = s.recipients.servers;
    s.recipients.servers.clear();
    keepOwnKey(&s, before);
    ServiceScope scope;
    if (safesave::writeFile(folder + QLatin1Char('/') + crypto::markerName(), crypto::markerContent(s), nullptr))
        vault::setRecipients(folder, s.recipients.list());
}

// 0.112.1: a device that reads the project with a key of its own only because a server vouched for that key. Without the server it would write files
// that it cannot read itself. So its key stays, and the device signs for it.
void Service::keepOwnKey(crypto::ProjectSettings *s, const QList<crypto::ServerKey> &before) const
{
    if (m_cfg.server || !crypto::available())
        return;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    const crypto::KeyRing &ring = crypto::KeyRing::device();
    if (ring.hasSecret(s->recipients.writer) || ring.hasSecret(s->recipients.recovery))
        return;
    for (const crypto::ServerKey &k : before)
        if (ring.hasSecret(k.fingerprint) && !s->recipients.servers.contains(k)) {
            crypto::ServerKey own = serverkeys::make(*m_id, m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName, k.fingerprint, k.publicKey);
            own.reader = true;
            s->recipients.servers << own;
            return;
        }
}

void Service::letGo(const QString &uuid, const QString &device)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !p->auth || !p->auth->isHost())
        return;
    {
        ServiceScope scope;
        p->auth->takeOut(device);
    }
    setAccess(uuid, device, Role::None);
}

// the readers' keys that a project has now, as this server entered them. Whose key counts is chosen on the server's page: so also a key that a device
// kept for itself is one of them, and one whose mark a device of an earlier version has taken away.
static QSet<QString> readersIn(const crypto::ProjectSettings &s, const QString &server)
{
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    QSet<QString> l;
    for (const crypto::ServerKey &k : s.recipients.servers)
        if (k.reader || (k.device == server && !crypto::KeyRing::device().hasSecret(k.fingerprint)))
            l.insert(k.fingerprint);
    return l;
}

// ... and those that it should have: a device that has none of the project's own two keys needs their public parts as well, or nothing that it writes
// could be encrypted, so the server vouches for them in the same way
static QList<Service::Reader> readersFor(const crypto::ProjectSettings &s, const QList<Service::Reader> &readers)
{
    QList<Service::Reader> l;
    const QStringList owners = s.recipients.owners();
    for (const Service::Reader &r : readers)
        if (!owners.contains(r.fingerprint) && std::none_of(l.begin(), l.end(), [&](const Service::Reader &x) { return x.fingerprint == r.fingerprint; }))
            l << r;
    if (l.isEmpty())
        return l;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    const crypto::KeyRing &ring = crypto::KeyRing::device();
    for (const QString &f : owners)
        if (const QByteArray key = ring.exportPublicKey(f); !key.isEmpty())
            l.append({ring.key(f).userId, f, key, QString()});
    return l;
}

bool Service::hasReaders(const QString &uuid, const QList<Reader> &readers) const
{
    const Proj *p = m_projects.value(uuid);
    if (!p || !m_id)
        return false;
    const crypto::ProjectSettings s = crypto::settingsOf(p->entry.folder);
    QSet<QString> then;
    const QList<Reader> want = readersFor(s, readers);
    for (const Reader &r : want)
        then.insert(r.fingerprint);
    return !s.encryptedProject || readersIn(s, m_id->deviceId()) == then;
}

bool Service::setReaders(const QString &uuid, const QList<Reader> &readers, QStringList *added, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    Proj *p = m_projects.value(uuid);
    if (!m_cfg.server || !p || !p->serving() || !p->auth || !p->auth->isHost() || !p->scope || !p->scope->encrypted())
        return fail(QStringLiteral("the project is not hosted here just now"));
    crypto::ProjectSettings s = crypto::settingsOf(p->entry.folder);
    if (!s.encryptedProject || !s.converting.isEmpty())
        return fail(QStringLiteral("the project is not encrypted"));
    const QSet<QString> now = readersIn(s, m_id->deviceId());
    const QList<Reader> want = readersFor(s, readers);
    QSet<QString> then;
    for (const Reader &r : want)
        then.insert(r.fingerprint);
    if (now == then)
        return true;
    QList<crypto::ServerKey> keys;
    for (const Reader &r : want) {
        crypto::ServerKey k = serverkeys::make(*m_id, r.name, r.fingerprint, r.publicKey);
        k.reader = true;
        keys << k;
    }
    QString problem;
    for (const crypto::ServerKey &k : std::as_const(keys))
        if (!crypto::takePublicKey(k.fingerprint, k.publicKey, &problem))
            return fail(problem);
    s.recipients.servers.removeIf([&](const crypto::ServerKey &k) { return now.contains(k.fingerprint); });
    s.recipients.servers << keys;
    ServiceScope scope;
    // (noted first: when the server ends before all files are encrypted again, it goes on at its next start)
    safesave::writeFile(resealMark(p->entry.folder), "{}", nullptr);
    if (!p->host->changeMarker(crypto::markerContent(s), &problem))
        return fail(problem);
    if (added)
        for (const Reader &r : readers)
            if (then.contains(r.fingerprint) && !now.contains(r.fingerprint))
                *added << r.fingerprint;
    refreshKeys(p);
    emit sealingChanged(uuid);
    return true;
}

void Service::removeDevice(const QString &deviceId)
{
    if (!m_peers || !m_registry || deviceId.isEmpty())
        return;
    // the pairing first: from now on a connection of the device is not taken as a paired one
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == deviceId) {
            m_peers->remove(r.pin);
            break;
        }
    // then its access to every project of this device (before: only the pairing went, and the device stayed in the access list and in
    // the signed list of devices, so it could go on editing and join again)
    for (const RegistryEntry &e : m_registry->entries())
        if (e.access.contains(deviceId))
            setAccess(e.uuid, deviceId, Role::None);
    // 0.112.0: a server goes with its other name
    m_vaults.remove(deviceId);
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.vaultOf == deviceId) {
            removeDevice(r.deviceId());
            break;
        }
}

// ---------------------------------------------------------------- joined projects

QString Service::replicaFolderFor(const QString &uuid, const QString &title) const
{
    // (item 176: letters of every language stay; a title of any length; no name that Windows keeps for itself, or that ends in a dot)
    static const QRegularExpression odd(QStringLiteral("[^\\w .-]"), QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression device(QStringLiteral("^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\\.|$)"), QRegularExpression::CaseInsensitiveOption);
    QString name = title.left(80);
    name.replace(odd, QStringLiteral("_"));
    name = name.trimmed();
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    if (name.isEmpty())
        name = QStringLiteral("project");
    if (device.match(name).hasMatch())
        name.prepend(QLatin1Char('_'));
    return m_cfg.replicasDir + QLatin1Char('/') + uuid + QLatin1Char('/') + name + QStringLiteral(".quillbinder");
}

QString Service::joinProject(const QString &hostDeviceId, const QString &uuid, const QString &title, const QString &address, quint16 port,
                             QString *error, const WanServer &server)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QString();
    };
    if (!m_running)
        return fail(tr("Live Sync is not running."));
    // the id comes from another device and becomes a folder name: only the form of a project id is taken
    if (!Registry::isUuid(uuid))
        return fail(tr("The other device sent a project that cannot be joined."));
    RegistryEntry known;
    if (m_registry->find(uuid, &known) && !known.stopped)
        return known.folder;
    bool paired = false;
    net::PeerRecord rec;
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == hostDeviceId) {
            paired = true;
            rec = r;
        }
    if (!paired)
        return fail(tr("This device is not paired with the host."));
    RegistryEntry e;
    e.uuid = uuid;
    e.host = false;
    // the copy's folder lies in the copies' folder and is new or empty: the first full sync removes every file the host does not
    // list, so it must never be a folder that holds something (an earlier copy kept as a project of its own gets a new name beside it)
    const QString inside = clean(m_cfg.replicasDir) + QLatin1Char('/');
    const QString first = replicaFolderFor(uuid, title);
    for (int n = 1; n <= 100 && e.folder.isEmpty(); ++n) {
        QString f = first;
        if (n > 1)
            f.insert(f.size() - int(qstrlen(".quillbinder")), QStringLiteral(" %1").arg(n));
        if (!clean(f).startsWith(inside))
            break;
        const QFileInfo fi(f);
        if (!fi.exists() || (fi.isDir() && !fi.isSymLink() && QDir(f).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)))
            e.folder = clean(f);
    }
    if (e.folder.isEmpty())
        return fail(tr("The folder for the copy could not be made."));
    e.title = title;
    e.hostDeviceId = hostDeviceId;
    e.hostName = rec.name;
    if (server.isSet()) { // 1.0 (card N4): a join code's server that is not the program's: the project's own
        e.wanHost = server.host;
        e.wanPin = server.pin;
    }
    if (isWanAddress(address)) { // 1.0 (card N3): the host's endpoint over the internet (never a lastAddress)
        e.hostWan = endpointOfAddress(address);
    } else {
        e.lastAddress = address;
        e.lastPort = port;
    }
    QString why;
    if (!QDir().mkpath(e.folder))
        return fail(tr("The folder for the copy could not be made."));
    m_registry->forgetState(uuid); // (what a copy of this project counted that this device had before)
    if (!m_registry->upsert(e, &why))
        return fail(why);
    startClient(e);
    return e.folder;
}

void Service::startClient(const RegistryEntry &entry)
{
    Proj *p = openProject(entry);
    if (!p)
        return;
    if (!p->problem.isEmpty()) {
        emit notice(tr("The copy of \"%1\" cannot be used: %2").arg(entry.title, p->problem));
        return;
    }
    if (!p->auth->record().chain.isEmpty()) {
        p->auth->start();
        QString why;
        if (p->auth->isHost()) {
            // this replica became the host (a failover or a hand-over) and the service ended before the registry said so
            if (!p->host) { // (the authority's restart rule has started hosting already)
                p->client.reset();
                if (!activateHost(p, p->auth->epoch(), &why))
                    return;
            }
            refreshHostInfo(p);
            return;
        }
        if (!p->auth->host().isEmpty() && p->auth->host() != p->entry.hostDeviceId) {
            p->entry.hostWan = m_wanIds.value(p->auth->host());
            p->entry.hostDeviceId = p->auth->host();
            m_registry->upsert(p->entry);
        }
    }
    startClientPart(p);
}

void Service::startClientPart(Proj *p)
{
    const RegistryEntry &entry = p->entry;
    // 0.111.0: this device worked by itself when the program ended, or was the host and another one is it now: it goes on from there
    if (QJsonObject state; !p->host && !p->client && ownStateStands(entry.folder, entry.uuid, &state)) {
        QHash<QString, qint64> revs;
        QJsonArray setBacks;
        QJsonObject versions;
        p->baseSeq = 0;
        p->based = state.value(QStringLiteral("solo")).toBool() && p->auth && qint64(state.value(QStringLiteral("epoch")).toDouble()) == p->auth->epoch()
            && readReplicaState(entry.folder, entry.uuid, &p->baseSeq, &revs, &setBacks, &versions);
        QString why;
        if (!beginHost(p, qMax<qint64>(1, qint64(state.value(QStringLiteral("epoch")).toDouble())), &why, true)) {
            failHost(p, why);
            return;
        }
        startMeeting(p);
        return;
    }
    ClientSession::Config cc;
    cc.folder = entry.folder;
    cc.uuid = entry.uuid;
    cc.deviceId = m_id->deviceId();
    cc.deviceName = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    cc.clock = m_scopedClock.get();
    cc.usedSite = usedSite(entry.uuid);
    cc.known = p->known.get();
    cc.keysHere = [this, uuid = entry.uuid] { return m_keys->keysHere(uuid); };
    cc.takeKeys = [this, uuid = entry.uuid](const QJsonObject &keys) { m_keys->takeKeys(uuid, keys); };
    cc.notRead = [this, uuid = entry.uuid](const QString &opId) { return notReadHere(uuid, opId); };
    p->client = std::make_unique<ClientSession>(cc);
    QString why;
    if (!p->client->open(&why)) {
        p->problem = why;
        p->client.reset();
        emit notice(tr("The copy of \"%1\" cannot be used: %2").arg(entry.title, why));
        return;
    }
    wireClient(p);
    armRetry(p);
    connectClient(p);
    emit projectsChanged();
}

void Service::armRetry(Proj *p)
{
    p->retry.setSingleShot(true);
    disconnect(&p->retry, nullptr, this, nullptr);
    connect(&p->retry, &QTimer::timeout, this, [this, uuid = p->entry.uuid] {
        if (Proj *q = m_projects.value(uuid))
            connectClient(q);
    });
}

// what the session with the host says about the connection, and what comes over it for others than this session
void Service::wireToHost(Proj *p, ClientSession *c)
{
    const QString uuid = p->entry.uuid;
    connect(c, &ClientSession::stateChanged, this, [this, uuid, c](ClientSession::State st) {
        if (Proj *q = m_projects.value(uuid); q && q->auth && q->remote() == c && !q->entry.hostDeviceId.isEmpty()) {
            const QString h = q->entry.hostDeviceId;
            if (c->isMeeting() && st == ClientSession::State::Syncing) // (0.111.0: it is connected, and brings the two states together)
                st = ClientSession::State::Ready;
            // (0.111.0) a link alone is not enough: with a full drive here or a project not hosted there, every link ended at once, and
            // the next one came after a second for hours
            if (st == ClientSession::State::Ready)
                q->tries = 0;
            if (st == ClientSession::State::Ready && !q->online.contains(h)) {
                q->online.insert(h);
                noteSeen(q, h, m_clock->wallMs() / 1000);
                q->auth->peerConnected(h);
            } else if (st != ClientSession::State::Ready && q->online.contains(h)) {
                q->online.remove(h);
                noteSeen(q, h, m_clock->wallMs() / 1000);
                if (!meshReady(q, h))
                    q->auth->peerDisconnected(h);
            }
        }
        if (!c->isLoopback()) { // 0.113.0
            m_keys->clientState(uuid);
            if (st == ClientSession::State::Ready)
                m_keys->ready(uuid);
        }
        scheduleState(uuid);
        emit projectChanged(uuid);
    });
    if (c->isLoopback())
        return;
    m_keys->wireClient(c, uuid);
    c->setExtensionHandler([this, uuid](const QJsonObject &m) {
        Proj *q = m_projects.value(uuid);
        if (!q)
            return false;
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::LIVE)) { // 0.105.0 (item 250): to the windows
            coop::Message live;
            if (coop::read(m, &live))
                tellWindows(uuid, local::msg(local::LIVE, {{"uuid", uuid}, {"live", coop::write(live)}}));
            return true;
        }
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::PRESENCE)) {
            onPresence(q, q->entry.hostDeviceId, m, QString());
            return true;
        }
        if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::KEYS)) // 0.113.0
            return m_keys->onClientMessage(uuid, m);
        if (q->auth && q->auth->handleMessage(q->entry.hostDeviceId, m))
            return true;
        return q->jobsClient && q->jobsClient->handle(m); // BACKUP_STATUS, SNAPSHOT_RESULT
    });
}

void Service::wireClient(Proj *p)
{
    const QString uuid = p->entry.uuid;
    ClientSession *c = p->client.get();
    wireToHost(p, c);
    if (c->isLoopback()) {
        // 0.105.0 (item 250, Co-Op): the host's own windows get a guest's live stream through the loopback session, as a guest's
        // windows get it through theirs (found by the system test S-F09: Desk, the host, saw Laptop's words only with the save)
        c->setExtensionHandler([this, uuid](const QJsonObject &m) {
            if (m.value(QStringLiteral("t")).toString() != QLatin1String(proto::T::LIVE))
                return false;
            coop::Message live;
            if (coop::read(m, &live))
                tellWindows(uuid, local::msg(local::LIVE, {{"uuid", uuid}, {"live", coop::write(live)}}));
            return true;
        });
    }
    if (!c->isLoopback()) {
        c->setHostOlderHandler([this, uuid](qint64 head, const QStringList &paths, const QJsonArray &ops) {
            Proj *q = m_projects.value(uuid);
            if (!q || !q->auth)
                return true;
            const int kept = q->auth->keepBeforeOlder(head, paths, ops);
            if (kept <= 0)
                return kept == 0;
            emit notice(tr("The host of \"%1\" has an older state of the project than this device had (a backup or a sync program may have set "
                           "its folder back). This device now gets the host's state; what this device had beyond it is kept under Recovery "
                           "Drafts.")
                            .arg(q->entry.title));
            return true;
        });
        connect(c, &ClientSession::apart, this, [this, uuid](bool inDoubt) {
            Proj *q = m_projects.value(uuid);
            if (!q || goAlone(q, inDoubt) || !q->client)
                return;
            q->client->takeHostsState(); // (a reader: it has nothing of its own)
        }, Qt::QueuedConnection);
        connect(c, &ClientSession::strangersFound, this, [this, uuid](const KnownFiles::Strangers &found) { tellStrangers(uuid, found); });
        connect(c, &ClientSession::counted, this, [this, uuid] {
            if (const Proj *q = m_projects.value(uuid))
                noteCount(q);
        });
        p->jobsClient = std::make_unique<HostJobsClient>(c, uuid);
        connect(p->jobsClient.get(), &HostJobsClient::statusChanged, this, [this, uuid] {
            scheduleState(uuid);
            emit projectChanged(uuid);
        });
        connect(c, &ClientSession::joinedInfo, this, [this, uuid](const QJsonObject &membership, const QJsonArray &proofs) {
            Proj *q = m_projects.value(uuid);
            if (!q || !q->auth || !q->auth->record().chain.isEmpty() || membership.isEmpty() || proofs.isEmpty())
                return;
            Membership m;
            QString why;
            QList<Proof> chain;
            bool ok = Membership::fromJson(membership, &m, &why);
            for (const QJsonValue &v : proofs) {
                Proof pr;
                ok = ok && Proof::fromJson(v.toObject(), &pr, &why);
                chain << pr;
            }
            if (ok && q->auth->joinWith(chain, m, &why)) {
                q->auth->start();
            } else {
                q->problem = tr("The host's list of devices cannot be used: %1").arg(why);
                emit projectChanged(uuid);
            }
        });
    } else {
        p->jobsClient.reset();
    }
    connect(c, &ClientSession::readyToUse, this, [this, uuid] {
        if (const Proj *q = m_projects.value(uuid); q && q->left)
            windowLeft(uuid);
        if (Proj *q = m_projects.value(uuid); q && q->jobsClient)
            q->jobsClient->queryStatus(); // the host's backup state, for the inspector tab and the tooltip
        // (0.112.0: the host hears at once that this copy is complete, not up to three seconds later: a server that is stopped right
        // after it got the project can hand it back)
        if (Proj *q = m_projects.value(uuid); q && q->remote())
            sendPresence(q);
        scheduleState(uuid);
    });
    connect(c, &ClientSession::ownPlaced, this, [this, uuid](qint64 seq, const QString &actor, const QJsonArray &ops, const QStringList &paths) {
        Proj *q = m_projects.value(uuid);
        // ("host" are the jobs of this device as the host, the snapshots before a takeover most of all)
        if (!q || !q->ledger || !q->client || q->host || q->client->isVersioned() || actor != m_id->deviceId()) // (0.111.0: the versions say it)
            return;
        AuthoredCommit ac;
        ac.seq = seq;
        ac.epoch = q->client->epoch();
        ac.paths = paths;
        ac.ops = ops;
        q->ledger->add(ac);
    });
    connect(c, &ClientSession::eventApplied, this,
            [this, uuid](qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &revs) {
                // 0.112.0: the project is encrypted to other keys now; 0.113.0: or who has access has changed
                if (paths.contains(crypto::markerName()) || std::any_of(paths.begin(), paths.end(), [](const QString &f) { return crypto::projectkeys::isKeyFile(f); }))
                    if (Proj *q = m_projects.value(uuid))
                        refreshKeys(q);
                QHash<QString, qint64> before;
                if (!own)
                    for (auto it = revs.constBegin(); it != revs.constEnd(); ++it)
                        before.insert(it.key(), qint64(it.value().toDouble()) - 1);
                tellChange(uuid, local::msg(local::EVENT, {{"uuid", uuid}, {"seq", double(seq)}, {"opId", opId}, {"actor", actor}, {"own", own},
                                                             {"ops", ops}, {"paths", QJsonArray::fromStringList(paths)}, {"revs", revs}}), before,
                           ClientSession::Newer::changedBy(ops, paths, revs.keys(), m_projects.contains(uuid) ? m_projects.value(uuid)->entry.folder : QString()));
                scheduleState(uuid);
            });
    connect(c, &ClientSession::replicaReplaced, this, [this, uuid] {
        // (0.100.0, S-F07) the copy of an encrypted project got its marker with the files: from now on its folder is in the vault, and the
        // Live Sync files written before the marker came (the record of who hosts, the list of members) are written again, encrypted
        bool sealed = false;
        if (Proj *q = m_projects.value(uuid); q && (!q->scope || !q->scope->encrypted())) {
            q->scope = std::make_unique<vault::Scope>(q->entry.folder);
            if (q->scope->encrypted()) {
                sealed = true;
                refreshKeys(q);
                ServiceScope scope; // (the service's own writes into the folder pass the gate of a window that has it open)
                sealLiveSyncFiles(q->entry.folder);
            }
        } else if (q) {
            refreshKeys(q);
        }
        const Proj *now = m_projects.value(uuid);
        const ClientSession *session = now ? now->client.get() : nullptr;
        // (0.111.0) the open windows take in what became another, like a change of another device. Before, each of them closed the project
        // and opened it again, now also whenever the connection to the host goes or comes back: in the middle of a sentence.
        const ClientSession::Replaced what = session && !sealed ? session->replacedWhat() : ClientSession::Replaced();
        tellChange(uuid, what.known ? local::msg(local::EVENT, {{"uuid", uuid}, {"seq", double(session->seq())}, {"opId", QString()}, {"actor", QString()}, {"own", false},
                                                                {"ops", what.ops}, {"paths", QJsonArray::fromStringList(what.paths)}, {"revs", QJsonObject()},
                                                                {"with", QJsonArray::fromStringList(what.with)}})
                                    : local::msg(local::REPLACED, {{"uuid", uuid}, {"with", QJsonArray::fromStringList(what.with)}}),
                   session ? session->replacedFrom() : QHash<QString, qint64>(), session ? session->replacedKeys() : ClientSession::Newer());
        scheduleState(uuid);
    });
    connect(c, &ClientSession::committed, this, [this, uuid](const QString &opId, qint64 seq) {
        if (Proj *q = m_projects.value(uuid)) { // (AU-18) the host takes changes again
            q->storageProblem.clear();
            q->storageTries = 0;
        }
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "committed"}, {"seq", double(seq)}}));
        scheduleState(uuid);
        emit projectChanged(uuid); // S-F03: the in-process model too (the toolbar button kept "Sending changes..." after the last commit)
    });
    connect(c, &ClientSession::divided, this, [this, uuid](const QString &opId, const QString &other) {
        const ClientSession *s = clientSession(uuid);
        const OutboxEntry *e = s ? s->outbox().find(other) : nullptr;
        if (!e)
            return;
        QJsonArray ops;
        for (const QJsonValue &v : e->units)
            for (const QJsonValue &op : v.toObject().value(QStringLiteral("ops")).toArray())
                ops.append(op);
        for (Window *w : std::as_const(m_windows))
            if (auto waiting = w->unread.find(uuid); waiting != w->unread.end() && waiting->contains(opId))
                waiting->insert(other, waiting->value(opId));
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "divided"}, {"other", other}, {"ops", ops}}));
    });
    connect(c, &ClientSession::rejected, this, [this, uuid](const QString &opId, const QJsonArray &rejects) {
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "rejected"}, {"rejects", rejects}}));
        scheduleState(uuid);
        emit projectChanged(uuid); // (the number of changes waiting to be sent went down)
    });
    connect(c, &ClientSession::notRemoved, this, [this, uuid](const QString &opId, const QStringList &items) {
        const ClientSession *s = clientSession(uuid);
        const bool over = !s || !s->outbox().find(opId); // (nothing else was in the request)
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "notRemoved"}, {"items", QJsonArray::fromStringList(items)}, {"over", over}}));
        scheduleState(uuid);
        emit projectChanged(uuid);
    });
    connect(c, &ClientSession::wasSetAside, this, [this, uuid](const QString &opId) {
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "aside"}}));
        scheduleState(uuid);
    });
    connect(c, &ClientSession::asideDone, this, [this, uuid](const QString &opId) {
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "settled"}}));
        scheduleState(uuid);
        emit projectChanged(uuid);
    });
    connect(c, &ClientSession::cameBack, this, [this, uuid](const ClientSession::Became &became) { tellBecame(uuid, became); });
    connect(c, &ClientSession::meetingTold, this, [this, uuid](const QList<Conflict> &conflicts, const QList<ReconcilePlan::Note> &notes) { tellMeeting(uuid, conflicts, notes); });
    connect(c, &ClientSession::answerRefused, this, [this, uuid](const QString &question, const QString &code, const QString &holder) {
        const QString text = !code.startsWith(QLatin1String("LOCK_")) ? tr("The project was changed on another device in the meantime. Look at both versions and answer again.")
            : holder.isEmpty() ? tr("Another device is writing there now. Answer again when it is done.")
                               : tr("%1 is writing there now. Answer again when it is done.").arg(holder);
        tellWindows(uuid, local::msg(local::ANSWER_LOST, {{"uuid", uuid}, {"question", question}, {"text", text}}));
        scheduleState(uuid);
    });
    connect(c, &ClientSession::draftKept, this, [this, uuid](const QString &opId, const QString &reason) {
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "draft"}, {"reason", reason}}));
        scheduleState(uuid);
        emit projectChanged(uuid); // (the number of changes waiting to be sent went down)
    });
    connect(c, &ClientSession::problem, this, [this, uuid](const QString &opId, const QString &code) {
        // 0.99.0 (AU-18): a host that cannot take changes is a problem the writer sees, with its reason, on every device. "Busy" is
        // usual for a few seconds (a backup, a handover): it counts as a problem only when it goes on.
        if (Proj *q = m_projects.value(uuid)) {
            ++q->storageTries;
            if (code == QLatin1String("NO_SPACE"))
                q->storageProblem = tr("The host has no free space left, so it cannot take your changes now. They are kept on this device and sent when the host has space again.");
            else if (code == QLatin1String("STORAGE_FAILED"))
                q->storageProblem = tr("The host could not save changes (its drive reported an error). Yours are kept on this device and sent when the host can save again.");
            else if (code == QLatin1String("HOST_BUSY") && q->storageTries >= 3)
                q->storageProblem = tr("The host has been busy for a while and has not taken your changes. They are kept on this device and sent when it can.");
            // (0.111.0, found by the random test) a host whose drive is full is no use for longer: this device goes on by itself, as when the
            // host is not there. What was written is in its own copy then, also after its program was started again, and the two are
            // brought together when the host has space.
            if (q->client && q->client->hostFull() >= 3 && m_cfg.aloneMs >= 0)
                QMetaObject::invokeMethod(this, [this, uuid] {
                    Proj *w = m_projects.value(uuid);
                    if (w && !w->host && w->client && !w->client->isLoopback() && w->client->hostFull() >= 3 && m_clock->now() >= w->aloneRetryAt)
                        goAlone(w, false);
                }, Qt::QueuedConnection);
        }
        tellWindows(uuid, local::msg(local::RESULT, {{"uuid", uuid}, {"opId", opId}, {"kind", "problem"}, {"code", code}}));
        scheduleState(uuid);
    });
    connect(c, &ClientSession::lockGranted, this, [this, uuid](const QString &resource) {
        m_asks.remove(uuid + QLatin1Char('|') + resource);
        tellWindows(uuid, local::msg(local::LOCK_EVT, {{"uuid", uuid}, {"kind", "granted"}, {"resource", resource}}));
        scheduleState(uuid);
        emit locksChanged(uuid);
        if (const Proj *q = m_projects.value(uuid); q && q->left)
            windowLeft(uuid);
    });
    connect(c, &ClientSession::lockDenied, this, [this, uuid](const QString &resource, const QString &holder, const QString &reason) {
        tellWindows(uuid, local::msg(local::LOCK_EVT, {{"uuid", uuid}, {"kind", "denied"}, {"resource", resource}, {"holder", holder}, {"reason", reason}}));
        scheduleState(uuid);
    });
    connect(c, &ClientSession::lockRevoked, this, [this, uuid](const QString &resource, const QString &reason) {
        emit editAskEnded(uuid, resource); // (a request for a lock this device lost is over)
        tellWindows(uuid, local::msg(local::LOCK_EVT, {{"uuid", uuid}, {"kind", "revoked"}, {"resource", resource}, {"reason", reason}}));
        scheduleState(uuid);
        emit locksChanged(uuid);
    });
    connect(c, &ClientSession::locksChanged, this, [this, uuid] {
        scheduleState(uuid);
        emit locksChanged(uuid);
    });
    connect(c, &ClientSession::editAsked, this, [this, uuid](const QString &resource, const QString &asker, qint64 waitMs) {
        emit editAsked(uuid, resource, asker);
        tellWindows(uuid, local::msg(local::EDIT_EVT, {{"uuid", uuid}, {"kind", "asked"}, {"resource", resource}, {"asker", asker}, {"waitMs", double(waitMs)}}));
    });
    connect(c, &ClientSession::editEnded, this, [this, uuid](const QString &resource, const QString &) { emit editAskEnded(uuid, resource); });
    connect(c, &ClientSession::editStatus, this, [this, uuid](const QString &resource, bool declined, qint64 waitMs, bool mayForce, const QString &holder) {
        const QString key = uuid + QLatin1Char('|') + resource;
        if (declined)
            m_declined.insert(key);
        tellWindows(uuid, local::msg(local::EDIT_EVT, {{"uuid", uuid}, {"kind", "status"}, {"resource", resource}, {"declined", declined},
                                                         {"waitMs", double(waitMs)}, {"mayForce", mayForce}, {"holder", holder}}));
        emit locksChanged(uuid);
    });
    for (const QString &r : std::exchange(p->locksAsking, QStringList())) // (the window still waits for the answer)
        c->lock({r});
}

void Service::scheduleReconnect(Proj *p)
{
    if (!m_running || !p->remote())
        return;
    const int delay = qMin(10000, 1000 << qMin(p->tries, 4));
    ++p->tries;
    p->retry.start(delay);
}

void Service::connectClient(Proj *p)
{
    if (!m_running || p->entry.host || !p->remote() || (p->link && p->link->state() != Link::State::Closed))
        return;
    net::PeerRecord rec;
    bool found = false;
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == p->entry.hostDeviceId) {
            rec = r;
            found = true;
        }
    if (!found && p->auth) {
        // a host this device never paired with (it took over after a failover): its key is in the signed list of devices
        if (const Member *mb = p->auth->membership().find(p->entry.hostDeviceId)) {
            rec.pin = mb->pin();
            rec.publicKey = mb->key;
            rec.name = mb->name;
            found = true;
        }
    }
    if (!found) {
        p->problem = tr("The host is not paired with this device any more.");
        emit projectChanged(p->entry.uuid);
        return;
    }
    if (blocked(p->entry.hostDeviceId)) {
        scheduleReconnect(p);
        return;
    }
    p->problem.clear();
    // where to knock: the last address, then what discovery knows of the host
    QList<std::pair<QString, quint16>> where;
    if (!p->entry.lastAddress.isEmpty())
        where << std::make_pair(p->entry.lastAddress, quint16(p->entry.lastPort ? p->entry.lastPort : net::TlsServer::kPreferredPort));
    if (m_discovery)
        for (const mdns::PeerInfo &pi : m_discovery->peers())
            if (peerAnnounces(rec, pi.id))
                for (const QHostAddress &a : pi.addresses)
                    where << std::make_pair(a.toString(), pi.port);
    for (const auto &a : m_addrs.value(rec.deviceId())) // (what the signed presence messages of the host named)
        where << std::make_pair(a.first, a.second);
    // (0.112.0) what this device was told last (setPeerAddress, learnAddress), also beside an address of before: the server's part for
    // encrypted projects hears from the server where a device is now, and knocked for ever where it had been when it was closed
    if (m_peerAddr.contains(rec.deviceId()))
        where << std::make_pair(m_peerAddr.value(rec.deviceId()).first, m_peerAddr.value(rec.deviceId()).second);
    for (qsizetype i = where.size() - 1; i > 0; --i) // (each once: a turn at an address that is there twice is a lost one)
        if (where.indexOf(where.at(i)) < i)
            where.removeAt(i);
    addWanTarget(p, rec.deviceId(), where); // 1.0 (card N3): over the internet, last
    if (where.isEmpty()) {
        scheduleReconnect(p);
        return;
    }
    const auto target = where.at(p->addressTurn++ % where.size());
    TlsLink *link = dialTo(p, target.first, target.second, TrustPolicy::pinned(rec.pin, m_peers.get()));
    if (!link) {
        scheduleReconnect(p);
        return;
    }
    p->link = link;
    const QString uuid = p->entry.uuid;
    connect(link, &Link::stateChanged, this, [this, uuid, link, target](Link::State st) {
        Proj *q = m_projects.value(uuid);
        if (!q || q->link != link)
            return;
        if (st == Link::State::Ready) { // (q->tries starts again only when the project is up to date: startClientPart)
            q->addressTurn = 0; // (0.112.0) after a break the address that worked last is called first, not the next one: from here it may
                                // lead nowhere, and such a call ends only after seconds
            if (!isWanAddress(target.first)) { // (the host's endpoint over the internet is kept as hostWan)
                q->entry.lastAddress = target.first;
                q->entry.lastPort = target.second;
                m_peerAddr.insert(q->entry.hostDeviceId, qMakePair(target.first, target.second));
            }
            m_registry->upsert(q->entry);
            if (q->remote())
                q->remote()->attach(ScopedLink::wrap(link));
        }
    });
    connect(link, &Link::closed, this, [this, uuid, link](const QString &code) {
        noteWireRefusal(code);
        Proj *q = m_projects.value(uuid);
        if (!q || q->link != link)
            return;
        noteNoDirect(q->entry.hostDeviceId, code);
        if (q->remote())
            q->remote()->detach();
        scheduleState(uuid);
        emit projectChanged(uuid);
        scheduleReconnect(q);
        link->deleteLater();
    });
}

// ---------------------------------------------------------------- direct links between the members of a project (package 10)

namespace {
constexpr qint64 kPresenceMs = 3000;      // every device tells its addresses and name this often
constexpr qint64 kMeshDeadMs = 10000;     // a direct link that was silent this long is closed
constexpr qint64 kMeshBackoffMaxMs = 15000;

QString cleanName(const QString &n)
{
    QString out;
    for (const QChar c : n.left(100))
        if (!c.isNonCharacter() && c.category() != QChar::Other_Control)
            out.append(c);
    return out.trimmed();
}

// "::ffff:127.0.0.1" and "127.0.0.1" both read 127.0.0.1
QString plainAddress(const QString &a)
{
    QHostAddress h(a);
    bool ok = false;
    const quint32 v4 = h.toIPv4Address(&ok);
    return ok ? QHostAddress(v4).toString() : QString();
}

QByteArray presenceBytes(const QString &project, const QJsonObject &rec)
{
    QStringList addrs;
    for (const QJsonValue &v : rec.value(QStringLiteral("addrs")).toArray())
        addrs << v.toString();
    return QByteArray("QB-LS-PRESENCE-1\n") + project.toUtf8() + '\n' + rec.value(QStringLiteral("device")).toString().toUtf8() + '\n' +
           rec.value(QStringLiteral("name")).toString().toUtf8() + '\n' + QByteArray::number(qint64(rec.value(QStringLiteral("port")).toDouble())) + '\n' +
           addrs.join(QLatin1Char(',')).toUtf8() + '\n' + QByteArray::number(qint64(rec.value(QStringLiteral("at")).toDouble()));
}
} // namespace

bool Service::blocked(const QString &device) const
{
    // a test build can cut the network between devices: the names of the devices this one may not talk to are in a file of its folder
    if (!QB_TEST_ENV_SET("QB_LS_BLOCK") || device.isEmpty())
        return false;
    QFile f(m_cfg.dir + QStringLiteral("/ls-block.txt"));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts).contains(device);
}

net::TrustPolicy Service::memberTrust()
{
    TrustPolicy t;
    t.decide = [this](const QByteArray &pin, bool isServer) {
        using Trust = PeerInfo::Trust;
        if (m_peers && m_peers->contains(pin))
            return Trust::Paired;
        // a device of the signed list of a shared project: taken for the direct links of that project (and a join of a host it
        // never paired with); the first message says which, and anything else is refused there
        // (in a project this device hosts, only while the device has access there: a removed device is no member any more and may
        // pair again)
        for (const Proj *p : m_projects)
            if (p->auth)
                for (const Member &mb : p->auth->membership().members)
                    if (mb.pin() == pin && (!p->entry.host || p->entry.access.contains(mb.id)))
                        return Trust::Member;
        if (m_pairWindow.isOpen())
            return Trust::Pairing;
        return isServer ? Trust::Unknown : TrustPolicy::Reject;
    };
    t.joinSecrets = [this] { return openInviteSecrets(); }; // 1.0 (card N4): a pairing asked for with an invitation's code
    // 0.100.0: a connection shows the device key only to a device that knows a secret of this one: the secret of a pairing, or the
    // one made from this device's own pin (the devices of a shared project that never paired with each other)
    t.knockKeys = [this] {
        QList<TrustPolicy::KnockKey> l;
        for (const net::PeerRecord &r : m_peers->peers()) {
            const QByteArray sec = r.pairSecret();
            if (!sec.isEmpty())
                l.append({sec, r.pin});
        }
        return l;
    };
    // (only while a project has a member that is no paired device: the others know a pairing's secret, and a removed device
    // that knew this device's pin must not be able to make it show itself)
    t.acceptOwnPin = [this] {
        for (const Proj *p : m_projects)
            if (p->auth)
                for (const Member &mb : p->auth->membership().members)
                    if (mb.id != m_id->deviceId() && !m_peers->contains(mb.pin()))
                        return true;
        return false;
    };
    t.pairingOpen = [this] { return m_pairWindow.isOpen(); };
    // 0.111.0: a device that removed this one asks for a pairing: it gets it, although it is still in the list here or in the signed list of
    // a shared project (before, it was taken for the device it had been, no digits came, and after ten seconds the pairing had failed)
    t.pairsAgain = true;
    return t;
}

QStringList Service::ownAddresses() const
{
    QStringList out;
    const QString forced = QB_TEST_ENV("QB_LS_ADDRESS"); // (a suite on one machine)
    if (!forced.isEmpty())
        out << forced;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        if (!(i.flags() & QNetworkInterface::IsUp) || !(i.flags() & QNetworkInterface::IsRunning) || (i.flags() & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &e : i.addressEntries()) {
            const QString a = plainAddress(e.ip().toString());
            if (!a.isEmpty() && !out.contains(a) && out.size() < 4)
                out << a;
        }
    }
    return out;
}

QStringList Service::directLinks(const QString &uuid) const
{
    QStringList out;
    if (const Proj *p = m_projects.value(uuid))
        for (auto it = p->mesh.constBegin(); it != p->mesh.constEnd(); ++it)
            if (it->link && it->link->state() == Link::State::Ready)
                out << it.key();
    out.sort();
    return out;
}

bool Service::isServer(const QString &deviceId) const
{
    if (m_id && deviceId == m_id->deviceId())
        return m_cfg.server;
    const QList<net::PeerRecord> peers = m_peers ? m_peers->peers() : QList<net::PeerRecord>();
    return std::any_of(peers.begin(), peers.end(), [&](const net::PeerRecord &r) { return r.deviceId() == deviceId && r.server && !r.legacy; });
}

bool Service::copyComplete(const QString &uuid, const QString &deviceId) const
{
    const Proj *p = m_projects.value(uuid);
    return p && p->complete.contains(deviceId);
}

bool Service::meshReady(const Proj *p, const QString &device) const
{
    const auto it = p->mesh.constFind(device);
    return it != p->mesh.constEnd() && it->link && it->link->state() == Link::State::Ready;
}

bool Service::mainReach(const Proj *p, const QString &device) const
{
    if (p->serving() && p->online.contains(device))
        return true;
    return !p->entry.host && p->entry.hostDeviceId == device && p->reachesHost();
}

void Service::meshLost(Proj *p, const QString &device)
{
    if (p->auth && !mainReach(p, device))
        p->auth->peerDisconnected(device);
    scheduleState(p->entry.uuid);
}

void Service::learnAddress(const QString &device, const QString &address, quint16 port)
{
    if (device == m_id->deviceId() || address.isEmpty() || port == 0 || isWanAddress(address)) // (endpoints: m_wanIds)
        return;
    QList<QPair<QString, quint16>> &l = m_addrs[device];
    const QPair<QString, quint16> a = qMakePair(address, port);
    l.removeAll(a);
    l.prepend(a);
    while (l.size() > 4)
        l.removeLast();
    m_peerAddr.insert(device, a);
}

void Service::keepAddresses(Proj *p, const QString &device)
{
    if (!p->auth || !p->auth->membership().isMember(device))
        return;
    QJsonArray l;
    for (const QPair<QString, quint16> &a : m_addrs.value(device)) {
        l.append(a.first);
        l.append(int(a.second));
    }
    if (l.isEmpty() || p->entry.addresses.value(device).toArray() == l)
        return;
    p->entry.addresses.insert(device, l);
    for (const QString &d : p->entry.addresses.keys()) // (a device that was taken out)
        if (!p->auth->membership().isMember(d))
            p->entry.addresses.remove(d);
    m_registry->upsert(p->entry);
}

void Service::noteSeen(Proj *p, const QString &device, qint64 at)
{
    at = qMin(at, m_clock->wallMs() / 1000); // (its clock may be wrong)
    if (device != m_id->deviceId() && at > p->seen.value(device))
        p->seen.insert(device, at);
}

void Service::keepSeen(Proj *p)
{
    if (!p->auth || p->auth->membership().isEmpty() || !m_registry)
        return;
    QJsonObject o;
    for (auto it = p->seen.begin(); it != p->seen.end();) {
        if (p->auth->membership().isMember(it.key())) {
            o.insert(it.key(), double(it.value()));
            ++it;
        } else {
            it = p->seen.erase(it);
        }
    }
    if (o == p->entry.seen)
        return;
    p->entry.seen = o;
    m_registry->upsert(p->entry);
}

QJsonObject Service::presenceRecord(Proj *p)
{
    Q_UNUSED(p);
    QJsonArray addrs;
    for (const QString &a : ownAddresses())
        addrs.append(a);
    // 1.0 (card N3): this device's endpoint over the internet stands among its addresses as "iroh:<id>" (signed with them; a
    // device of 0.100.x passes it over, as it takes only IP addresses)
    if (m_wan && !m_wan->id().isEmpty())
        addrs.append(wanAddress(m_wan->id()));
    QJsonObject rec{{QStringLiteral("device"), m_id->deviceId()},
                    {QStringLiteral("name"), m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName},
                    {QStringLiteral("port"), m_server ? int(m_server->port()) : 0},
                    {QStringLiteral("addrs"), addrs},
                    {QStringLiteral("at"), double(m_clock->wallMs() / 1000)}};
    rec.insert(QStringLiteral("sig"), QString::fromLatin1(m_id->sign(presenceBytes(p->entry.uuid, rec)).toBase64()));
    return rec;
}

void Service::sendPresence(Proj *p)
{
    if (!p->auth || p->auth->membership().isEmpty() || !m_server)
        return;
    const QJsonObject rec = presenceRecord(p);
    QJsonObject body{{QStringLiteral("rec"), rec}};
    if (p->serving()) { // the host passes on what the others told it (signed by them), so that clients learn each other's addresses
        QJsonArray relay;
        for (auto it = p->book.constBegin(); it != p->book.constEnd(); ++it) {
            QJsonObject r = it.value().first;
            if (!it.value().second.isEmpty())
                r.insert(QStringLiteral("seen"), it.value().second);
            relay.append(r);
        }
        if (!relay.isEmpty())
            body.insert(QStringLiteral("relay"), relay);
    }
    QJsonObject seen;
    for (auto it = p->seen.constBegin(); it != p->seen.constEnd(); ++it)
        seen.insert(it.key(), double(it.value()));
    body.insert(QStringLiteral("seen"), seen); // (0.111.0: when it met the others last: "Last active device")
    if (p->remote()) // (0.111.0: whether hosting could be handed to this device now)
        body.insert(QStringLiteral("complete"), !p->meet && p->client->replicaReady());
    const QJsonObject msg = proto::make(proto::T::PRESENCE, p->entry.uuid, body);
    if (QB_TEST_ENV_SET("QB_LS_TRACE"))
        std::fprintf(stderr, "[%s] send presence host=%d online=%d client=%d\n", qPrintable(m_id->deviceId().left(4)), int(p->host != nullptr), int(p->online.size()),
                     int(p->client && !p->client->isLoopback() && p->client->state() == ClientSession::State::Ready));
    if (p->serving())
        for (const QString &d : p->online)
            if (d != m_id->deviceId())
                p->host->sendToDevice(d, msg);
    if (p->reachesHost())
        p->remote()->sendMessage(msg);
    for (auto it = p->mesh.constBegin(); it != p->mesh.constEnd(); ++it)
        if (it->link && it->link->state() == Link::State::Ready)
            it->link->send(Frame::json(msg));
}

void Service::onPresence(Proj *p, const QString &from, const QJsonObject &m, const QString &seenRaw)
{
    if (QB_TEST_ENV_SET("QB_LS_TRACE"))
        std::fprintf(stderr, "[%s] presence from %s seen=%s relay=%d\n", qPrintable(m_id->deviceId().left(4)), qPrintable(from.left(4)), qPrintable(seenRaw), int(m.value(QStringLiteral("relay")).toArray().size()));
    if (!p->auth || p->auth->membership().isEmpty())
        return;
    const Membership &ms = p->auth->membership();
    auto take = [&](const QJsonObject &r, const QString &seen, bool itself) {
        const QString device = r.value(QStringLiteral("device")).toString();
        const Member *mb = ms.find(device);
        if (!mb || device == m_id->deviceId())
            return;
        const QByteArray sig = QByteArray::fromBase64(r.value(QStringLiteral("sig")).toString().toLatin1());
        if (!net::DeviceIdentity::verify(mb->key, presenceBytes(p->entry.uuid, r), sig))
            return; // only the device itself speaks for its address and name
        const double at = r.value(QStringLiteral("at")).toDouble();
        // (older ones are passed over, but not what the device says itself just now: its clock may have been set back, item 176)
        if (!itself && at < p->bookAt.value(device, -1))
            return;
        noteSeen(p, device, itself ? m_clock->wallMs() / 1000 : qint64(at));
        p->bookAt.insert(device, at);
        const QString shown = plainAddress(seen);
        p->book.insert(device, qMakePair(r, shown));
        for (const QJsonValue &v : r.value(QStringLiteral("addrs")).toArray()) { // 1.0 (card N3): its endpoint over the internet
            const QString id = endpointOfAddress(v.toString());
            if (id.isEmpty())
                continue;
            m_wanIds.insert(device, id);
            if (device == p->entry.hostDeviceId && !p->entry.host && p->entry.hostWan != id) {
                p->entry.hostWan = id; // (kept: the host is found over the internet after a restart too)
                m_registry->upsert(p->entry);
            }
        }
        const int port = r.value(QStringLiteral("port")).toInt();
        if (port > 0 && port < 65536) {
            QStringList list;
            for (const QJsonValue &v : r.value(QStringLiteral("addrs")).toArray())
                if (!plainAddress(v.toString()).isEmpty())
                    list << plainAddress(v.toString());
            if (!shown.isEmpty())
                list.prepend(shown); // what the other end saw is the best address; what the device says of itself follows
            for (int i = list.size() - 1; i >= 0; --i) // (the first one ends up first)
                learnAddress(device, list.at(i), quint16(port));
            keepAddresses(p, device);
        }
        const QString name = cleanName(r.value(QStringLiteral("name")).toString());
        const bool hostShownOld = device == p->entry.hostDeviceId && !p->entry.host && p->entry.hostName != name;
        if (!name.isEmpty() && (name != p->peerNames.value(device, mb->name) || hostShownOld))
            applyDeviceName(p, device, name);
        // the host that this device waits for is on its way: knock at once instead of at the next turn
        if (device == p->entry.hostDeviceId && !p->entry.host && p->remote() && !p->reachesHost() &&
            (!p->link || p->link->state() == Link::State::Closed)) {
            p->tries = 0;
            connectClient(p);
        }
    };
    if (m.value(QStringLiteral("rec")).toObject().value(QStringLiteral("device")).toString() == from) {
        take(m.value(QStringLiteral("rec")).toObject(), seenRaw, true);
        if (m.contains(QStringLiteral("complete"))) {
            if (m.value(QStringLiteral("complete")).toBool())
                p->complete.insert(from);
            else
                p->complete.remove(from);
        }
        const QJsonObject seen = m.value(QStringLiteral("seen")).toObject();
        for (auto it = seen.constBegin(); it != seen.constEnd(); ++it)
            if (ms.isMember(it.key()))
                noteSeen(p, it.key(), qint64(it.value().toDouble()));
    }
    if (from == p->auth->host() || from == p->entry.hostDeviceId)
        for (const QJsonValue &v : m.value(QStringLiteral("relay")).toArray()) {
            const QJsonObject r = v.toObject();
            take(r, r.value(QStringLiteral("seen")).toString(), false);
        }
}

void Service::applyDeviceName(Proj *p, const QString &device, const QString &name)
{
    p->peerNames.insert(device, name);
    if (p->host)
        p->host->renameDevice(device, name);
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == device && r.name != name) {
            net::PeerRecord n = r;
            n.name = name;
            m_peers->add(n);
        }
    if (device == p->entry.hostDeviceId && !p->entry.host && p->entry.hostName != name) {
        p->entry.hostName = name;
        m_registry->upsert(p->entry);
    }
    if (p->auth && p->auth->isHost())
        publishAccess(p);
    emit devicesChanged();
    emit projectChanged(p->entry.uuid);
    scheduleState(p->entry.uuid);
}

void Service::setDeviceName(const QString &name)
{
    const QString n = cleanName(name);
    m_cfg.deviceName = n;
    if (!m_running || n.isEmpty())
        return;
    ServiceScope scope;
    m_keys->start();
    for (Proj *p : m_projects) {
        QMetaObject::invokeMethod(m_keys.get(), [k = m_keys.get(), uuid = p->entry.uuid] { k->ready(uuid); }, Qt::QueuedConnection);
        if (p->host) {
            p->host->setHostName(n);
            p->host->renameDevice(m_id->deviceId(), n);
        }
        if (p->auth && p->auth->isHost())
            publishAccess(p);
        sendPresence(p);
        emit projectChanged(p->entry.uuid);
    }
    emit devicesChanged();
}

void Service::meshTick()
{
    if (!m_running || !m_server)
        return;
    const qint64 now = m_clock->now();
    const bool presenceDue = now - m_lastPresence >= kPresenceMs;
    if (presenceDue)
        m_lastPresence = now;
    for (Proj *p : m_projects) {
        if (!p->auth || p->auth->membership().isEmpty() || p->auth->record().chain.isEmpty())
            continue;
        ServiceScope scope;
        const QList<Member> members = p->auth->membership().members;
        QSet<QString> near;
        for (const Member &mb : members)
            if (mb.id != m_id->deviceId() && !blocked(mb.id) && (mainReach(p, mb.id) || meshReady(p, mb.id))) {
                near.insert(mb.id);
                noteSeen(p, mb.id, m_clock->wallMs() / 1000);
            }
        const bool changed = near != p->near;
        if (!p->near.subtract(near).isEmpty() || (!near.isEmpty() && now - p->seenKept > 15 * 60 * 1000)) { // (one has gone, or now and then)
            p->seenKept = now;
            keepSeen(p);
        }
        p->near = near;
        if (changed)
            emit projectChanged(p->entry.uuid);
        for (const Member &mb : members) {
            if (mb.id == m_id->deviceId())
                continue;
            MeshPeer &mp = p->mesh[mb.id];
            if (blocked(mb.id)) { // (a cut network of a test build: every connection to the device goes)
                if (mp.link)
                    mp.link->close(QStringLiteral("BLOCKED"));
                if (p->host)
                    p->host->closeDevice(mb.id, QStringLiteral("BLOCKED"));
                if (p->link && p->entry.hostDeviceId == mb.id)
                    p->link->close(QStringLiteral("BLOCKED"));
                continue;
            }
            if (mp.link && mp.link->state() == Link::State::Ready) {
                if (now - mp.lastFrame > kMeshDeadMs)
                    mp.link->close(QStringLiteral("TIMEOUT"));
                continue;
            }
            if (mp.dialing || now < mp.nextTry || mainReach(p, mb.id))
                continue;
            meshDial(p, mb);
        }
        if (presenceDue)
            sendPresence(p);
    }
}

void Service::meshDial(Proj *p, const Member &mb)
{
    MeshPeer &mp = p->mesh[mb.id];
    if (QB_TEST_ENV_SET("QB_LS_TRACE"))
        std::fprintf(stderr, "[%s] dial %s known=%d\n", qPrintable(m_id->deviceId().left(4)), qPrintable(mb.id.left(4)), int(m_addrs.value(mb.id).size()));
    QList<std::pair<QString, quint16>> where;
    for (const auto &a : m_addrs.value(mb.id))
        where << std::make_pair(a.first, a.second);
    if (m_peerAddr.contains(mb.id))
        where << std::make_pair(m_peerAddr.value(mb.id).first, m_peerAddr.value(mb.id).second);
    if (mb.id == p->entry.hostDeviceId && !p->entry.lastAddress.isEmpty())
        where << std::make_pair(p->entry.lastAddress, quint16(p->entry.lastPort ? p->entry.lastPort : net::TlsServer::kPreferredPort));
    if (m_discovery)
        for (const net::PeerRecord &r : m_peers->peers())
            if (r.deviceId() == mb.id)
                for (const mdns::PeerInfo &pi : m_discovery->peers())
                    if (peerAnnounces(r, pi.id))
                        for (const QHostAddress &a : pi.addresses)
                            where << std::make_pair(a.toString(), pi.port);
    addWanTarget(p, mb.id, where); // 1.0 (card N3): over the internet, last
    const qint64 now = m_clock->now();
    if (where.isEmpty()) {
        mp.nextTry = now + 2000;
        return;
    }
    const auto target = where.at(mp.turn++ % where.size());
    const QString uuid = p->entry.uuid;
    const QString device = mb.id;
    TlsLink *link = dialTo(p, target.first, target.second, TrustPolicy::pinned(mb.pin(), m_peers.get()));
    if (!link) {
        mp.nextTry = now + 2000;
        return;
    }
    mp.dialing = link;
    connect(link, &Link::stateChanged, this, [this, uuid, device, link, target](Link::State st) {
        Proj *q = m_projects.value(uuid);
        if (!q || st != Link::State::Ready)
            return;
        MeshPeer &m = q->mesh[device];
        if (m.dialing != link)
            return;
        m.dialing = nullptr;
        if (!q->auth || !q->auth->membership().isMember(device)) {
            link->close(QStringLiteral("UNKNOWN_DEVICE"));
            return;
        }
        ServiceScope scope;
        // the first message names the project (and tells this device's address and name)
        link->send(Frame::json(proto::make(proto::T::PRESENCE, uuid, {{QStringLiteral("rec"), presenceRecord(q)}})));
        if (meshAdopt(q, device, link, true)) {
            learnAddress(device, target.first, target.second);
            keepAddresses(q, device);
        }
    });
    connect(link, &Link::closed, this, [this, uuid, device, link](const QString &code) {
        noteWireRefusal(code);
        noteNoDirect(device, code);
        if (Proj *q = m_projects.value(uuid)) {
            MeshPeer &m = q->mesh[device];
            if (m.dialing == link)
                m.dialing = nullptr;
            const qint64 t = m_clock ? m_clock->now() : 0;
            if (code == QLatin1String("DUPLICATE")) {
                m.nextTry = t + 3000;
            } else {
                ++m.tries;
                m.nextTry = t + qMin<qint64>(kMeshBackoffMaxMs, 1000LL << qMin(m.tries, 4));
            }
        }
        link->deleteLater();
    });
}

bool Service::meshAccept(TlsLink *link, const QJsonObject &first)
{
    Proj *p = m_projects.value(first.value(QStringLiteral("p")).toString());
    const QString device = link->peer().deviceId;
    if (!p || !p->auth || !p->auth->membership().isMember(device) || blocked(device))
        return false;
    ServiceScope scope;
    if (!meshAdopt(p, device, link, false))
        return true; // (the other link of the two is kept: this one was closed as a duplicate)
    onPresence(p, device, first, link->peer().address);
    link->send(Frame::json(proto::make(proto::T::PRESENCE, p->entry.uuid, {{QStringLiteral("rec"), presenceRecord(p)}})));
    return true;
}

bool Service::meshAdopt(Proj *p, const QString &device, TlsLink *link, bool outgoing)
{
    MeshPeer &mp = p->mesh[device];
    if (mp.link && mp.link != link && mp.link->state() == Link::State::Ready) {
        // two links between the same two devices: the one the lower device id opened stays (both ends decide the same way)
        const bool keepOutgoing = m_id->deviceId() < device;
        if (outgoing != keepOutgoing) {
            link->close(QStringLiteral("DUPLICATE"));
            return false;
        }
        TlsLink *old = mp.link;
        mp.link = nullptr;
        old->close(QStringLiteral("DUPLICATE"));
    }
    if (QB_TEST_ENV_SET("QB_LS_TRACE"))
        std::fprintf(stderr, "[%s] direct link to %s (%s)\n", qPrintable(m_id->deviceId().left(4)), qPrintable(device.left(4)), outgoing ? "out" : "in");
    mp.link = link;
    mp.outgoing = outgoing;
    mp.lastFrame = m_clock->now();
    mp.tries = 0;
    const QString uuid = p->entry.uuid;
    connect(link, &Link::frameReceived, this, [this, uuid, device, link](const Frame &f) {
        Proj *q = m_projects.value(uuid);
        if (q && q->mesh.value(device).link == link)
            meshFrame(q, device, f);
    });
    connect(link, &Link::closed, this, [this, uuid, device, link](const QString &) {
        Proj *q = m_projects.value(uuid);
        if (q && q->mesh.value(device).link == link) {
            q->mesh[device].link = nullptr;
            meshLost(q, device);
        }
    });
    if (p->auth)
        p->auth->peerConnected(device); // (sends this device's chain: an old host that was cut off learns of the new epoch here)
    scheduleState(uuid);
    return true;
}

void Service::meshFrame(Proj *p, const QString &device, const Frame &f)
{
    p->mesh[device].lastFrame = m_clock->now();
    bool ok = false;
    const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
    if (!ok || !p->auth)
        return;
    ServiceScope scope;
    if (m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::PRESENCE)) {
        const auto it = p->mesh.constFind(device);
        onPresence(p, device, m, it != p->mesh.constEnd() && it->link ? it->link->peer().address : QString());
        p->auth->heardFrom(device); // (a sign of life: the host that answers here is not lost)
        return;
    }
    p->auth->handleMessage(device, m);
}

// ---------------------------------------------------------------- Live Sync over the internet (1.0, card N3)

WanServer Service::serverOf(const Proj *p, bool toConnect) const
{
    if (p && !p->entry.wanHost.isEmpty()) {
        WanServer s;
        s.host = p->entry.wanHost;
        s.pin = p->entry.wanPin;
        if (toConnect) // (item 198: what only shows or checks never asks the key store)
            s.secret = m_wanCfg.secretFor ? m_wanCfg.secretFor(s.host) : QString();
        return s;
    }
    return m_wanCfg.server;
}

WanServer Service::serverFor(const QString &uuid) const { return serverOf(m_projects.value(uuid), false); }

QString Service::hostLinkAddress(const QString &uuid) const
{
    const Proj *p = m_projects.value(uuid);
    return p && p->link && p->link->state() == Link::State::Ready ? p->link->peer().address : QString();
}

void Service::addWanTarget(const Proj *p, const QString &device, QList<std::pair<QString, quint16>> &where) const
{
    if (m_cfg.wanOnly) // (a suite: as if the devices were in two networks)
        where.removeIf([](const std::pair<QString, quint16> &a) { return !isWanAddress(a.first); });
    where.removeIf([this](const std::pair<QString, quint16> &a) { return isWanAddress(a.first) && !m_wan; });
    if (!m_wan || !serverOf(p, false).isSet())
        return;
    QString id = m_wanIds.value(device);
    if (id.isEmpty() && p && !p->entry.host && p->entry.hostDeviceId == device)
        id = p->entry.hostWan;
    if (!id.isEmpty())
        where << std::make_pair(wanAddress(id), quint16(1));
}

TlsLink *Service::dialTo(const Proj *p, const QString &host, quint16 port, TrustPolicy trust)
{
    if (!isWanAddress(host))
        return TlsLink::connectTo(host, port, m_id, std::move(trust), this);
    const QString peer = endpointOfAddress(host);
    if (!m_wan || peer.isEmpty())
        return nullptr;
    QString why;
    net::IrohStream *stream = m_wan->dial(serverOf(p), peer, nullptr, &why);
    if (!stream)
        return nullptr;
    return new TlsLink(stream, TlsLink::Role::Client, m_id, std::move(trust), this);
}

void Service::noteNoDirect(const QString &device, const QString &code)
{
    if (code != QLatin1String("NO_DIRECT_PATH") || device.isEmpty())
        return;
    const qint64 now = m_clock ? m_clock->now() : 0;
    QString name = device.left(8);
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == device)
            name = r.name;
    for (const Proj *q : m_projects)
        if (q->peerNames.contains(device))
            name = q->peerNames.value(device);
    m_noDirect = name;
    m_noDirectLast = now;
    emit wanChanged();
    if (m_noDirectAt.contains(device) && now - m_noDirectAt.value(device) < 60000)
        return;
    m_noDirectAt.insert(device, now);
    emit wanNoDirectPath(name);
}

void Service::syncWanServers()
{
    if (!m_wan)
        return;
    // online at every server in use: the program's, and each shared project's own (a host must be found there)
    QList<WanServer> servers;
    if (m_wanCfg.server.isSet())
        servers << m_wanCfg.server;
    if (m_codeJoin && m_codeJoinServer.isSet()) // 1.0 (card N4): a join code's server while the join runs
        servers << m_codeJoinServer;
    for (const Proj *p : m_projects)
        if (!p->entry.wanHost.isEmpty())
            servers << serverOf(p);
    m_wan->keepOnly(servers);
    for (const WanServer &s : servers)
        m_wan->endpoint(s);
}

void Service::startWan()
{
    m_wanError.clear();
    if (m_wan || !m_running)
        return;
    if (m_wanCfg.key.size() != 32) {
        m_wanError = tr("The internet key of this device is missing.");
        return;
    }
    if (!wan::Engine::instance().ensureLoaded(&m_wanError))
        return;
    m_wan = std::make_unique<WanNode>(m_wanCfg.key, m_wanCfg.testFlags);
    connect(m_wan.get(), &WanNode::relayChanged, this, &Service::wanChanged);
    connect(m_wan.get(), &WanNode::incoming, this, [this](net::IrohStream *stream) {
        if (m_server)
            m_server->adopt(stream, stream->peerAddress());
        else
            stream->deleteLater();
    });
    syncWanServers();
}

bool Service::setWan(const WanConfig &config, QString *error)
{
    if (!config.on || m_wanCfg.key != config.key || m_wanCfg.testFlags != config.testFlags)
        m_wan.reset(); // (off: the links over the internet end; the local network goes on)
    m_wanCfg = config;
    m_wanError.clear();
    if (config.on && m_running) {
        startWan();
        syncWanServers(); // (a changed server: its endpoint is made anew)
        if (!m_wan) {
            m_wanCfg.on = false;
            if (error)
                *error = m_wanError;
            emit wanChanged();
            return false;
        }
    }
    emit wanChanged();
    if (m_running) { // (the others learn this device's endpoint at once)
        ServiceScope scope;
        for (Proj *p : m_projects)
            sendPresence(p);
    }
    return true;
}

Service::WanState Service::wanState() const
{
    WanState w;
    w.on = m_wan != nullptr;
    w.server = m_wanCfg.server.host;
    w.error = m_wanError;
    w.noDirect = m_noDirect;
    w.noDirectAt = m_noDirectLast;
    if (!m_wan)
        return w;
    w.id = m_wan->id();
    wan::Endpoint *e = m_wanCfg.server.isSet() ? m_wan->made(m_wanCfg.server) : nullptr; // (the program's server first)
    if (!e && !m_wan->endpoints().isEmpty())
        e = m_wan->endpoints().first();
    if (!e) {
        w.relay = QBWAN_RELAY_CONNECTING;
        return w;
    }
    const qbwan_endpoint_info i = e->info();
    w.relay = e->relayStatus();
    w.relayText = e->relayText();
    w.addresses = QString::fromUtf8(i.addresses);
    w.publicV4 = i.has_public_ipv4 != 0;
    w.publicV6 = i.has_public_ipv6 != 0;
    return w;
}

bool Service::setProjectServer(const QString &uuid, const QString &host, const QString &pin, QString *error)
{
    Proj *p = m_projects.value(uuid);
    RegistryEntry e;
    if (!m_registry || !m_registry->find(uuid, &e)) {
        if (error)
            *error = tr("This project is not shared or joined on this device.");
        return false;
    }
    e.wanHost = host;
    e.wanPin = host.isEmpty() ? QString() : pin;
    if (!m_registry->upsert(e, error))
        return false;
    if (p) {
        p->entry.wanHost = e.wanHost;
        p->entry.wanPin = e.wanPin;
    }
    syncWanServers();
    emit wanChanged();
    return true;
}

// ---------------------------------------------------------------- the listener

// 0.100.0: a peer of another version of Live Sync (0.99.x) is refused by the link at once (PROTOCOL_VERSION); the writer is told, once
void Service::noteWireRefusal(const QString &code)
{
    if (code != QLatin1String("PROTOCOL_VERSION"))
        return;
    const qint64 now = net::runningMs();
    if (m_wireNoticeAt && now - m_wireNoticeAt < 5 * 60 * 1000) // (one note, not one per retry)
        return;
    m_wireNoticeAt = now;
    emit notice(wireVersionText());
}

QString Service::wireVersionText()
{
    return tr("This device runs another version of Quillbinder's Live Sync. Update both devices to the same version.");
}

void Service::onTlsLink(TlsLink *link)
{
    connect(link, &Link::closed, this, [this](const QString &code) { noteWireRefusal(code); });
    connect(link, &Link::stateChanged, this, [this, link](Link::State st) {
        if (st != Link::State::Ready)
            return;
        const PeerInfo info = link->peer();
        if (blocked(info.deviceId))
            return link->close(QStringLiteral("BLOCKED"));
        if (info.trust == PeerInfo::Trust::Pairing && !link->joinSecret().isEmpty()) {
            if (m_pairing)
                return link->close(QStringLiteral("PAIRING_BUSY"));
            return startJoinPairing(link); // 1.0 (card N4): a device with a join code
        }
        if (info.trust == PeerInfo::Trust::Pairing) {
            if (m_pairing)
                return link->close(QStringLiteral("PAIRING_BUSY"));
            m_pairLink = link;
            m_pairing = new net::PairingSession(net::PairingSession::Role::Host, link, m_id, m_peers.get(), &m_pairWindow, link, m_cfg.deviceName);
            endPairingWith(link);
            connect(m_pairing.data(), &net::PairingSession::codeReady, this, [this](const QString &code) {
                m_pairCode = code;
                emit pairingCodeReady(code, m_pairing ? m_pairing->peerName() : QString(), true);
            });
            connect(m_pairing.data(), &net::PairingSession::finished, this, [this, l = QPointer<TlsLink>(link)](bool ok, const QString &why) {
                m_pairCode.clear();
                if (ok && l)
                    pairedNow(l->peer().deviceId);
                emit pairingFinished(ok, why);
                emit devicesChanged();
            });
            return;
        }
        // a paired device: its first message names the project
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(link, &Link::frameReceived, this, [this, link, conn](const Frame &f) {
            disconnect(*conn);
            route(link, f);
        });
    });
}

// a paired device asks which projects of this device it may join (before any HELLO)
void Service::answerProjectList(TlsLink *link, const QJsonObject &m)
{
    const QString device = link->peer().deviceId;
    QJsonArray list;
    for (const Proj *p : m_projects) {
        if (!p->entry.host || !p->host || p->retired)
            continue;
        const QString role = p->entry.access.value(device).toString();
        if (role.isEmpty())
            continue;
        QJsonObject o{{QStringLiteral("p"), p->entry.uuid}, {QStringLiteral("title"), p->entry.title},
                      {QStringLiteral("name"), m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName},
                      {QStringLiteral("role"), role}};
        if (p->scope && p->scope->encrypted()) { // (0.111.0: a server without the key does not take it)
            o.insert(QStringLiteral("enc"), true);
            if (!crypto::settingsOf(p->entry.folder).keySet.isEmpty()) // 0.113.0
                o.insert(QStringLiteral("own"), true);
            // 0.112.0: the servers that can read every file of it
            if (const Sealing now = sealing(p->entry.uuid); now.complete && !now.servers.isEmpty())
                o.insert(QStringLiteral("sealed"), QJsonArray::fromStringList(now.servers));
        }
        list.append(o);
    }
    QJsonObject answer{{QStringLiteral("projects"), list}};
    if (m_cfg.server) // (0.111.0; also for a device that was paired by a version that did not keep it)
        answer.insert(QStringLiteral("server"), true);
    else if (const QJsonObject vault = m.value(QStringLiteral("vault")).toObject(); !vault.isEmpty()) // 0.112.0
        if (const QJsonObject a = vaultAnswer(link, vault); !a.isEmpty())
            answer.insert(QStringLiteral("vault"), a);
    link->send(Frame::json(proto::replyTo(m, QLatin1String(proto::T::PROJECTS), answer)));
    QTimer::singleShot(200, link, [link] { link->close(); });
    // 0.111.0: the device says where it listens, so that a server finds it without discovery too
    const int port = m.value(QStringLiteral("port")).toInt();
    const QString from = plainAddress(link->peer().address);
    if (port > 0 && port < 65536 && !from.isEmpty())
        learnAddress(device, from, quint16(port));
    emit projectListAsked(device);
}

void Service::route(TlsLink *link, const Frame &first)
{
    bool ok = false;
    const QJsonObject m = first.kind == Frame::Json ? first.object(&ok) : QJsonObject();
    if (ok && m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::PROJECT_LIST)) {
        if (link->peer().trust != PeerInfo::Trust::Paired) { // (the list of projects is for paired devices)
            link->send(Frame::json(proto::errorMessage(QStringLiteral("NOT_PAIRED"), m.value(QStringLiteral("id")).toString())));
            link->close(QStringLiteral("NOT_PAIRED"));
            return;
        }
        answerProjectList(link, m);
        return;
    }
    if (ok && m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::JOIN_ASK)) { // 0.103.0 (item 214)
        onJoinAsk(link, m);
        return;
    }
    if (ok && m.value(QStringLiteral("t")).toString() == QLatin1String(proto::T::PRESENCE)) {
        // a member opens a direct link (the first message names the project)
        if (!meshAccept(link, m)) {
            link->send(Frame::json(proto::errorMessage(QStringLiteral("UNKNOWN_PROJECT"), m.value(QStringLiteral("id")).toString())));
            link->close(QStringLiteral("UNKNOWN_PROJECT"));
        }
        return;
    }
    const QString project = m.value(QStringLiteral("p")).toString();
    Proj *p = ok && m.value(QStringLiteral("t")).toString() == QLatin1String("HELLO") ? m_projects.value(project) : nullptr;
    // a device that is only a member of the signed list (it never paired with this one) may join a project this device hosts, nothing else
    if (p && link->peer().trust == PeerInfo::Trust::Member && !(p->auth && p->auth->membership().isMember(link->peer().deviceId)))
        p = nullptr;
    if (!p || !p->serving()) {
        link->send(Frame::json(proto::errorMessage(QStringLiteral("UNKNOWN_PROJECT"), m.value(QStringLiteral("id")).toString())));
        link->close(QStringLiteral("UNKNOWN_PROJECT"));
        return;
    }
    ScopedLink *scoped = ScopedLink::wrap(link);
    p->host->addLink(scoped);
    p->clientAddr.insert(link->peer().deviceId, link->peer().address); // (1.0, card N4: the status icons' Local or WAN)
    emit scoped->frameReceived(first); // the session sees the message that named it
}

bool Service::peerOverWan(const QString &uuid, const QString &deviceId) const
{
    const Proj *p = m_projects.value(uuid);
    return p && p->online.contains(deviceId) && isWanAddress(p->clientAddr.value(deviceId));
}

QString Service::fingerprint() const
{
    const QByteArray h = m_id->pin().left(8).toHex().toUpper();
    QStringList parts;
    for (int i = 0; i + 4 <= h.size(); i += 4)
        parts << QString::fromLatin1(h.mid(i, 4));
    return parts.join(QLatin1Char(' '));
}

qint64 Service::announceHour() const { return (m_clock ? m_clock->wallMs() : QDateTime::currentMSecsSinceEpoch()) / 3600000; }

QList<Discovery::Pub> Service::announcedNow()
{
    // 0.100.0 (LIVESYNC-11): one id of this hour for each paired device, made with the key made for that device; devices paired by
    // 0.99.x are not used. While the pairing window is open one more id (random, for the window alone) invites pairing.
    QList<Discovery::Pub> l;
    const qint64 hour = announceHour();
    for (const net::PeerRecord &r : m_peers->peers()) {
        const QString id = r.announcedFor(hour);
        if (!id.isEmpty())
            l.append({id, false});
    }
    if (m_pairWindow.isOpen() && !m_pairId.isEmpty())
        l.append({m_pairId, true});
    return l;
}

// an id for one pairing window: random, in the form that the announcements take (mdns::validInstanceId). Until 0.102.0 it had 32
// digits: the announcement was refused, and a device with its pairing window open was never found (item 179)
static QString newPairId()
{
    return QString::fromLatin1(net::DeviceIdentity::newDiscoveryKey().left(8).toHex());
}

void Service::refreshAnnouncedId()
{
    if (!m_discovery || !m_server || !m_discovery->running())
        return;
    if (m_pairWindow.isOpen() && m_pairId.isEmpty())
        m_pairId = newPairId();
    const QList<Discovery::Pub> now = announcedNow();
    QStringList ids;
    QString key;
    for (const Discovery::Pub &p : now) {
        ids << p.id;
        key += p.id + (p.pairing ? QLatin1String("!") : QLatin1String(" "));
    }
    if (key == m_announcedKey && m_discovery->published() == !now.isEmpty())
        return;
    m_announcedKey = key;
    m_announced = ids;
    if (!m_discovery->publishSet(now, m_server->port())) // (an id that is not announced any more says goodbye)
        qWarning("Live Sync: this device could not be announced in the network");
}

QList<Service::DiscoveredPeer> Service::discovered() const
{
    QList<DiscoveredPeer> l;
    if (!m_discovery)
        return l;
    for (const mdns::PeerInfo &pi : m_discovery->peers()) {
        if (m_announced.contains(pi.id))
            continue;
        DiscoveredPeer d;
        d.key = pi.id;
        d.port = pi.port;
        d.pairingOpen = pi.pairingOpen;
        if (!pi.addresses.isEmpty())
            d.address = pi.addresses.first().toString();
        for (const net::PeerRecord &r : m_peers->peers())
            if (peerAnnounces(r, pi.id)) {
                d.paired = true;
                d.name = r.name;
            }
        l << d;
    }
    // 0.103.0 (item 214): while its pairing window is open a paired device announces a second, random id, which was taken for a device
    // that is to be paired first; it is at the same address and port as the one that is known
    for (DiscoveredPeer &d : l)
        for (const DiscoveredPeer &known : std::as_const(l))
            if (!d.paired && known.paired && known.port == d.port && !d.address.isEmpty() && known.address == d.address) {
                d.paired = true;
                d.name = known.name;
            }
    return l;
}

// where a paired device may be reached now, the likeliest first. 0.110.0: every address known (before, the first alone was tried: with a
// virtual network adapter on the host, its list of projects stayed empty and asking to join failed, though another address led there)
QList<Service::Address> Service::addressesOfPeer(const net::PeerRecord &r) const
{
    QList<Address> l, further;
    const auto add = [](QList<Address> &to, const Address &a) {
        if (!a.first.isEmpty() && !to.contains(a))
            to << a;
    };
    if (m_discovery)
        for (const mdns::PeerInfo &pi : m_discovery->peers())
            if (peerAnnounces(r, pi.id))
                for (qsizetype i = 0; i < pi.addresses.size(); ++i)
                    add(i == 0 ? l : further, Address(pi.addresses.at(i).toString(), pi.port));
    if (m_peerAddr.contains(r.deviceId()))
        add(l, m_peerAddr.value(r.deviceId()));
    for (const Address &a : std::as_const(further))
        add(l, a);
    for (const Address &a : m_addrs.value(r.deviceId()))
        add(l, a);
    if (const Address answered = m_answeredAt.value(r.deviceId()); l.removeOne(answered))
        l.prepend(answered);
    if (l.isEmpty() && m_wan && m_wanIds.contains(r.deviceId())) // 1.0 (card N3): a paired device over the internet
        l << Address(wanAddress(m_wanIds.value(r.deviceId())), quint16(1));
    return l;
}

// the connection never reached the device: its next address may
static bool notReached(const QString &code)
{
    return code == QLatin1String("CONNECT_FAILED") || code == QLatin1String("HANDSHAKE_TIMEOUT");
}

void Service::fetchRemoteProjects()
{
    // (what is listed stays until the device answers again, or did not for a while: the list does not come and go)
    const qint64 nowMs = m_clock ? m_clock->now() : 0;
    for (const QString &d : m_remoteSeen.keys())
        if (nowMs - m_remoteSeen.value(d) > 35000) {
            m_remoteSeen.remove(d);
            m_remote.removeIf([&d](const RemoteProject &p) { return p.hostDeviceId == d; });
            m_remoteHosts.removeIf([&d](const RemoteHost &h) { return h.deviceId == d; });
            emit remoteProjectsChanged();
        }
    for (const net::PeerRecord &r : m_peers->peers()) {
        // (a device whose addresses are still being tried is not asked a second time)
        const TlsLink *trying = m_fetching.value(r.deviceId());
        if (!trying || trying->state() == Link::State::Ready || trying->state() == Link::State::Closed)
            fetchFrom(r, addressesOfPeer(r));
    }
}

void Service::fetchFrom(const net::PeerRecord &r, QList<Address> at)
{
    while (!at.isEmpty()) {
        const auto [address, port] = at.takeFirst();
        TlsLink *link = dialTo(nullptr, address, port, TrustPolicy::pinned(r.pin, m_peers.get()));
        if (!link)
            continue;
        const QString devId = r.deviceId(), devName = r.name;
        m_fetching.insert(devId, link);
        connect(link, &Link::stateChanged, this, [this, link, devId](Link::State st) {
            if (st != Link::State::Ready)
                return;
            QJsonObject ask{{QStringLiteral("id"), Registry::newUuid()}, {QStringLiteral("port"), int(this->port())}};
            if (m_vaultAsk) // 0.112.0: a server, about the locks of its encrypted projects
                if (const QJsonObject vault = m_vaultAsk(devId); !vault.isEmpty())
                    ask.insert(QStringLiteral("vault"), vault);
            link->send(Frame::json(proto::make(QLatin1String(proto::T::PROJECT_LIST), QString(), ask)));
        });
        connect(link, &Link::frameReceived, this, [this, link, devId, devName, address = address, port = port](const Frame &f) {
            bool ok = false;
            const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
            if (!ok || m.value(QStringLiteral("t")).toString() != QLatin1String(proto::T::PROJECTS))
                return;
            m_remote.removeIf([&devId](const RemoteProject &p) { return p.hostDeviceId == devId; });
            m_remoteHosts.removeIf([&devId](const RemoteHost &h) { return h.deviceId == devId; });
            m_remoteHosts.append({devId, devName, address, port});
            std::sort(m_remoteHosts.begin(), m_remoteHosts.end(), [](const RemoteHost &a, const RemoteHost &b) { return a.name < b.name || (a.name == b.name && a.deviceId < b.deviceId); });
            m_remoteSeen.insert(devId, m_clock ? m_clock->now() : 0);
            m_answeredAt.insert(devId, Address(address, port));
            // (0.111.0; the link is that of the paired device: its word counts. 0.112.0: and where the server is, for the next start)
            for (const net::PeerRecord &known : m_peers->peers())
                if (known.deviceId() == devId && (known.server || m.value(QStringLiteral("server")).toBool())) {
                    net::PeerRecord n = known;
                    n.server = true;
                    if (!isWanAddress(address))
                        n.address = address, n.port = port;
                    if (!known.server || n.address != known.address || n.port != known.port)
                        m_peers->add(n);
                    break;
                }
            for (const QJsonValue &v : m.value(QStringLiteral("projects")).toArray()) {
                const QJsonObject o = v.toObject();
                RemoteProject rp;
                rp.uuid = o.value(QStringLiteral("p")).toString();
                rp.title = o.value(QStringLiteral("title")).toString();
                rp.hostDeviceId = devId;
                rp.hostName = devName;
                rp.address = address;
                rp.port = port;
                rp.encrypted = o.value(QStringLiteral("enc")).toBool();
                rp.ownKeys = o.value(QStringLiteral("own")).toBool();
                for (const QJsonValue &d : o.value(QStringLiteral("sealed")).toArray())
                    rp.sealedFor << d.toString();
                RegistryEntry known;
                if (Registry::isUuid(rp.uuid) && !(m_registry->find(rp.uuid, &known) && !known.stopped)) // (an id becomes a folder name)
                    m_remote << rp;
            }
            emit remoteProjectsChanged();
            link->close();
            if (const QJsonObject vault = m.value(QStringLiteral("vault")).toObject(); m_vaultAsk && !vault.isEmpty())
                emit vaultAnswered(devId, vault);
        });
        connect(link, &Link::closed, this, [this, link, r, at](const QString &code) {
            link->deleteLater();
            if (m_running && notReached(code))
                fetchFrom(r, at);
        });
        return;
    }
}

bool Service::setPriority(const QString &uuid, const QStringList &order, QString *why)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !p->auth || !p->auth->isHost()) {
        if (why)
            *why = tr("Only the host can change the order.");
        return false;
    }
    QList<Member> list;
    for (const QString &id : order)
        for (const Member &mb : p->auth->membership().members)
            if (mb.id == id)
                list << mb;
    for (const Member &mb : p->auth->membership().members) {
        bool in = false;
        for (const Member &o : list)
            in = in || o.id == mb.id;
        if (!in)
            list << mb;
    }
    const bool ok = p->auth->publishMembership(list, why);
    refreshHostInfo(p);
    return ok;
}

void Service::answerEditRequest(const QString &uuid, const QString &resource, bool handOver)
{
    if (ClientSession *c = clientSession(uuid))
        c->answerEdit(resource, handOver);
    // a Decline leaves the request open (the asker's waiting time starts again): the holder's bar stays until it is handed over, the
    // asker gives up or takes over
    if (handOver)
        emit editAskEnded(uuid, resource);
}

// the titles of the binder items as the project file of `folder` has them (a replica's headless view: no Project is opened for it)
static QHash<QString, QString> titlesIn(const QString &folder)
{
    QHash<QString, QString> out;
    const QString file = Project::resolveProjectFile(folder);
    QByteArray raw;
    QDomDocument dom;
    if (file.isEmpty() || !vault::readFile(file, &raw) || !dom.setContent(raw))
        return out;
    const QDomNodeList items = dom.elementsByTagName(QStringLiteral("Item"));
    for (int i = 0; i < items.size(); ++i) {
        const QDomElement e = items.at(i).toElement();
        out.insert(e.attribute(QStringLiteral("id")), e.firstChildElement(QStringLiteral("Title")).text());
    }
    return out;
}

// LIVESYNC-2: the registry entry of a project whose sharing ended on this device; its outbox (livesync-local in the folder) still
// holds the changes that were not confirmed. Null when there is no such entry.
static std::unique_ptr<Outbox> stoppedOutboxOf(const Registry *reg, const QString &uuid, RegistryEntry *entry)
{
    RegistryEntry e;
    if (!reg || !reg->find(uuid, &e) || !e.stopped || e.host || e.folder.isEmpty() || !QFileInfo(e.folder).isDir()) // (0.115.0: reading it would make the folder)
        return nullptr;
    auto ob = std::make_unique<Outbox>(e.folder + QStringLiteral("/livesync-local"));
    if (!ob->load())
        return nullptr;
    if (entry)
        *entry = e;
    return ob;
}

// (0.111.0) One part of what was kept: a document with its text, a mind map, an object ... Before, a draft of several documents showed
// the first one alone, and one without a text could not be used at all.
struct Service::Kept {
    DraftEntry entry;
    QString resource, title;
    QJsonArray ops;
    QList<std::pair<QString, std::function<QByteArray()>>> files; // by their place in the project
};

QList<Service::Kept> Service::keptParts(const QString &uuid, const QString &onlyId) const
{
    QList<Kept> l;
    auto ofOutbox = [&](const QString &project, const Outbox &ob) {
        for (const OutboxEntry &d : ob.drafts()) {
            const QString id = QStringLiteral("outbox:") + project + QLatin1Char(':') + d.opId;
            if (!onlyId.isEmpty() && !onlyId.startsWith(id))
                continue;
            for (int i = 0; i < d.units.size(); ++i) {
                proto::Unit u; // (one that cannot be read, of a newer version say, is listed all the same)
                if (!proto::fromJson(d.units.at(i).toObject(), &u))
                    u = proto::Unit();
                Kept k;
                k.entry.id = id + QLatin1Char(':') + QString::number(i);
                k.entry.uuid = project;
                k.entry.reason = d.reason;
                k.entry.whenMs = d.createdMs;
                k.resource = u.name;
                for (const Op &op : std::as_const(u.ops))
                    k.ops.append(proto::toJson(op));
                for (const proto::FileOp &f : std::as_const(u.files))
                    if (f.kind == proto::FileOp::Put)
                        k.files << std::make_pair(f.path, [&ob, hash = f.hash] {
                            QByteArray b;
                            ob.blobs().read(hash, &b);
                            return b;
                        });
                l << k;
            }
        }
    };
    if (m_registry)
        for (const RegistryEntry &re : m_registry->entries()) {
            if (!re.stopped || re.host || m_projects.contains(re.uuid) || (!uuid.isEmpty() && re.uuid != uuid))
                continue;
            if (std::unique_ptr<Outbox> ob = stoppedOutboxOf(m_registry.get(), re.uuid, nullptr)) {
                const std::shared_ptr<Outbox> keep(std::move(ob));
                const qsizetype first = l.size();
                ofOutbox(re.uuid, *keep);
                for (qsizetype i = first; i < l.size(); ++i)
                    for (auto &f : l[i].files)
                        f.second = [keep, read = f.second] { return read(); };
            }
        }
    for (auto it = m_projects.constBegin(); it != m_projects.constEnd(); ++it) {
        if (!uuid.isEmpty() && it.key() != uuid)
            continue;
        const Proj *p = it.value();
        if (p->auth && !onlyId.startsWith(QLatin1String("outbox:")))
            for (const Draft &d : p->auth->drafts().list()) {
                if (!onlyId.isEmpty() && d.id != onlyId)
                    continue;
                Kept k;
                k.entry.id = d.id;
                k.entry.uuid = it.key();
                k.entry.reason = d.reason;
                k.entry.whenMs = d.createdMs;
                k.resource = d.resource;
                k.title = d.title;
                k.ops = d.fields;
                const RecoveryDrafts store = p->auth->drafts();
                if (d.hasText)
                    k.files << std::make_pair(d.textPath, [store, id = d.id] { return store.text(id); });
                if (d.hasNotes)
                    k.files << std::make_pair(d.notesPath, [store, id = d.id] { return store.notes(id); });
                for (int i = 0; i < d.files.size(); ++i)
                    k.files << std::make_pair(d.files.at(i), [store, id = d.id, i] { return store.file(id, i); });
                l << k;
            }
        if (p->client)
            ofOutbox(it.key(), p->client->outbox());
    }
    // what each part is, and the name it is shown with
    QHash<QString, QHash<QString, QString>> titles;
    for (Kept &k : l) {
        DraftEntry &e = k.entry;
        if (!titles.contains(e.uuid)) {
            RegistryEntry re;
            titles.insert(e.uuid, m_projects.contains(e.uuid) ? titlesIn(m_projects.value(e.uuid)->entry.folder)
                                  : m_registry && m_registry->find(e.uuid, &re) ? titlesIn(re.folder) : QHash<QString, QString>());
        }
        QString document;
        bool notes = false;
        for (const auto &f : std::as_const(k.files)) {
            const PathInfo i = classify(f.first);
            if (i.kind == PathKind::Text || i.kind == PathKind::Notes || i.kind == PathKind::MindMap || i.kind == PathKind::Snapshot || document.isEmpty())
                document = i.id;
            if (i.kind == PathKind::Text)
                e.what = DraftEntry::Text;
            else if (i.kind == PathKind::MindMap)
                e.what = DraftEntry::MindMap;
            else if (i.kind == PathKind::Snapshot)
                e.what = DraftEntry::Snapshots;
            else if (i.kind == PathKind::Object)
                e.what = DraftEntry::Object;
            else if (i.kind == PathKind::Notes)
                notes = true;
        }
        if (k.resource.startsWith(QLatin1String("doc:")))
            document = k.resource.mid(4);
        QString title = k.title; // (the title it has in the draft)
        for (const QJsonValue &v : std::as_const(k.ops)) {
            const QJsonObject op = v.toObject();
            const QString id = op.value(QStringLiteral("id")).toString();
            if (document.isEmpty())
                document = id;
            QDomDocument dom;
            if (id == document && title.isEmpty() && dom.setContent(op.value(QStringLiteral("element")).toString()))
                title = dom.documentElement().firstChildElement(QStringLiteral("Title")).text();
        }
        const QString now = titles.value(e.uuid).value(document);
        k.title = !title.isEmpty() ? title : !now.isEmpty() ? now : document;
        title = !now.isEmpty() ? now : k.title;
        if (k.resource.startsWith(QLatin1String("object:")) || k.resource == QLatin1String("settings"))
            document.clear();
        e.docId = document;
        switch (e.what) {
        case DraftEntry::Text: e.docTitle = title; break;
        case DraftEntry::MindMap: e.docTitle = tr("%1 (mind map)").arg(title); break;
        case DraftEntry::Snapshots: e.docTitle = tr("%1 (snapshots)").arg(title); break;
        case DraftEntry::Object: {
            QString name;
            for (const auto &f : std::as_const(k.files))
                if (classify(f.first).kind == PathKind::Object)
                    name = QJsonDocument::fromJson(f.second()).object().value(QStringLiteral("name")).toString();
            e.docTitle = tr("%1 (object)").arg(name);
            break;
        }
        case DraftEntry::Other:
            e.docTitle = notes ? tr("%1 (notes)").arg(title)
                         : !document.isEmpty() ? tr("%1 (its entry in the binder)").arg(title)
                         : k.resource == QLatin1String("settings") ? tr("Settings of the project")
                         : k.ops.isEmpty() ? tr("Data of the project")
                                           : tr("Labels, statuses, and other lists of the project");
            break;
        }
    }
    return l;
}

QList<Service::DraftEntry> Service::drafts(const QString &uuid) const
{
    QList<DraftEntry> l;
    for (const Kept &k : keptParts(uuid))
        l << k.entry;
    return l;
}

Service::DraftContent Service::draftContent(const QString &id) const
{
    DraftContent c;
    if (!id.isEmpty())
        for (const Kept &k : keptParts(QString(), id)) {
            if (k.entry.id != id)
                continue;
            c.ok = true;
            c.uuid = k.entry.uuid;
            c.docId = k.entry.docId;
            c.docTitle = k.entry.docTitle;
            c.title = k.title;
            c.what = k.entry.what;
            c.reason = k.entry.reason;
            c.whenMs = k.entry.whenMs;
            c.ops = k.ops;
            for (const auto &f : k.files) {
                const QByteArray b = f.second();
                if (classify(f.first).kind == PathKind::Text) {
                    c.text = b;
                    c.rtf = f.first.endsWith(QLatin1String(".rtf"));
                }
                c.files << qMakePair(f.first, b);
            }
            return c;
        }
    c.why = tr("The draft is not there any more.");
    return c;
}

bool Service::deleteDraft(const QString &id)
{
    if (id.startsWith(QLatin1String("outbox:"))) {
        const QString rest = id.mid(7);
        const QString uuid = rest.section(QLatin1Char(':'), 0, 0), opId = rest.section(QLatin1Char(':'), 1, 1);
        const int part = rest.section(QLatin1Char(':'), 2).toInt();
        Proj *p = m_projects.value(uuid);
        if (!p || !p->client) {
            if (const std::unique_ptr<Outbox> ob = stoppedOutboxOf(m_registry.get(), uuid, nullptr)) // LIVESYNC-2
                return ob->removeDraftUnit(opId, part);
            return false;
        }
        return p->client->outbox().removeDraftUnit(opId, part);
    }
    for (Proj *p : m_projects)
        if (p->auth && p->auth->drafts().exists(id)) {
            const bool ok = p->auth->drafts().remove(id);
            return ok;
        }
    return false;
}

// ---------------------------------------------------------------- pairing

bool Service::openPairing(QString *why)
{
    if (!m_pairWindow.open(why))
        return false;
    m_pairId = newPairId();
    if (m_discovery)
        m_discovery->setEager(true); // (item 179; until the window closes)
    refreshAnnouncedId();
    return true;
}

// when the pairing connection closes its session goes with it: the next device may pair (before, the first session stayed until the
// service ended and every later attempt was refused as busy)
void Service::endPairingWith(TlsLink *link)
{
    connect(link, &Link::closed, this, [this, link](const QString &) {
        QPointer<net::PairingSession> session = m_pairing;
        QPointer<TlsLink> gone = link; // (a link that came in is deleted by the listener too, maybe first)
        QTimer::singleShot(0, this, [gone, session] {
            if (session && gone && session->parent() == gone)
                delete session.data();
            if (gone)
                gone->deleteWhenDone();
        });
    });
}

void Service::closePairing() { m_pairWindow.close(); }

void Service::pairWith(const QString &host, quint16 port)
{
    if (m_pairing)
        return;
    TlsLink *link = TlsLink::connectTo(host, port, m_id, TrustPolicy::pairing(), this);
    m_pairLink = link;
    connect(link, &Link::stateChanged, this, [this, link, host, port](Link::State st) {
        if (QB_TEST_ENV_SET("QB_LS_TRACE")) // (a test build's trace of the multi-process checks)
            std::fprintf(stderr, "[%s] pairing link to %s:%u: state %d %s\n", qPrintable(m_id->deviceId().left(4)), qPrintable(host), unsigned(port), int(st),
                         qPrintable(link->closeCode()));
        if (st == Link::State::Ready && !m_pairing) {
            m_pairing = new net::PairingSession(net::PairingSession::Role::Guest, link, m_id, m_peers.get(), nullptr, link, m_cfg.deviceName);
            endPairingWith(link);
            connect(m_pairing.data(), &net::PairingSession::codeReady, this, [this](const QString &code) {
                m_pairCode = code;
                emit pairingCodeReady(code, m_pairing ? m_pairing->peerName() : QString(), false);
            });
            connect(m_pairing.data(), &net::PairingSession::finished, this, [this, l = QPointer<TlsLink>(link), host, port](bool ok, const QString &why) {
                m_pairCode.clear();
                if (ok && l) {
                    if (!isWanAddress(host)) // (0.111.0: it answered there; a server that discovery does not find is called there)
                        learnAddress(l->peer().deviceId, host, port);
                    pairedNow(l->peer().deviceId);
                }
                emit pairingFinished(ok, why);
                emit devicesChanged();
            });
        } else if (st == Link::State::Closed && !m_pairing) {
            emit pairingFinished(false, link->closeCode() == QLatin1String("PROTOCOL_VERSION") ? link->closeCode() : QStringLiteral("LINK"));
        }
    });
}

void Service::confirmPairing(bool match)
{
    if (m_pairing)
        m_pairing->confirm(match);
}

// ---------------------------------------------------------------- joining with a code (1.0, card N4)

QList<QByteArray> Service::openInviteSecrets() const
{
    QList<QByteArray> l;
    const qint64 now = m_clock ? m_clock->now() : 0;
    for (const Invite &i : m_invites)
        if (!i.used && now < i.until)
            l << i.secret;
    return l;
}

bool Service::inviteOpen(const QByteArray &secret) const { return openInviteSecrets().contains(secret); }

JoinCode Service::invite(const QString &uuid, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return JoinCode();
    };
    const Proj *p = m_projects.value(uuid);
    if (!m_running || !p || !p->entry.host || !p->host || p->retired)
        return fail(tr("Only the device that hosts the project can invite another device."));
    if (!m_wan)
        return fail(tr("Turn on sync over the internet first (File > Options > Live Sync)."));
    const WanServer server = serverOf(p);
    if (!server.isSet())
        return fail(tr("Choose a sync server first: File > Options > Live Sync, or the project's own in the inspector's Live Sync tab."));
    const qint64 now = m_clock ? m_clock->now() : 0;
    m_invites.removeIf([now](const Invite &i) { return i.used || now >= i.until; });
    if (m_invites.size() >= kMaxInvites)
        return fail(tr("%1 invitations are open already. Close one, or wait until one runs out.").arg(kMaxInvites));
    JoinCode c;
    c.server = server;
    c.endpoint = m_wan->id();
    c.secret = QByteArray(32, '\0');
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(c.secret.data()), 8);
    c.uuid = uuid;
    m_invites << Invite{c.secret, uuid, now + kInviteMs, false};
    return c;
}

void Service::endInvite(const QByteArray &secret)
{
    m_invites.removeIf([&secret](const Invite &i) { return i.secret == secret; });
}

// the host: a device came with an invitation's code (its knock proved the secret on this very connection)
void Service::startJoinPairing(TlsLink *link)
{
    const QByteArray secret = link->joinSecret();
    const qint64 now = m_clock ? m_clock->now() : 0;
    Invite *inv = nullptr;
    for (Invite &i : m_invites)
        if (i.secret == secret && !i.used && now < i.until)
            inv = &i;
    const Proj *p = inv ? m_projects.value(inv->uuid) : nullptr;
    if (!inv || !p || !p->entry.host) {
        link->close(QStringLiteral("JOIN_EXPIRED"));
        return;
    }
    inv->used = true; // (once: also when the writer says no)
    const QString uuid = inv->uuid, title = p->entry.title;
    m_pairLink = link;
    m_pairing = new net::PairingSession(net::PairingSession::Role::Host, link, m_id, m_peers.get(), nullptr, link, m_cfg.deviceName, secret);
    endPairingWith(link);
    QPointer<TlsLink> l = link;
    connect(m_pairing.data(), &net::PairingSession::codeReady, this, [this, uuid, title] {
        m_askUuid = uuid;
        m_askName = m_pairing ? m_pairing->peerName() : QString();
        emit joinAsked(uuid, m_askName, title);
    });
    connect(m_pairing.data(), &net::PairingSession::finished, this, [this, uuid, l](bool ok, const QString &) {
        const QString name = m_askName;
        const QString device = l ? l->peer().deviceId : QString();
        if (ok && !device.isEmpty())
            setAccess(uuid, device, m_askRole); // (the device is paired now: it may join the project it was invited to)
        m_askUuid.clear();
        m_askName.clear();
        emit devicesChanged();
        emit joinAskEnded(uuid, name, ok && !device.isEmpty());
    });
}

void Service::answerJoin(bool allow, Role role)
{
    if (!m_pairing || !m_pairing->isJoin() || m_askUuid.isEmpty())
        return;
    m_askRole = role == Role::Reader ? Role::Reader : Role::Editor;
    m_pairing->confirm(allow);
}

bool Service::joinWithCode(const JoinCode &code, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (!m_running)
        return fail(tr("Live Sync is not running."));
    if (!code.isValid())
        return fail(tr("The join code is not whole. Copy it again, or ask the host for a new one."));
    if (!m_wan)
        return fail(tr("Sync over the internet is off."));
    if (m_pairing || m_codeJoin || m_ask)
        return fail(tr("Another pairing is under way on this device. Try again in a minute."));
    RegistryEntry known;
    if (m_registry->find(code.uuid, &known) && !known.stopped) { // (joined before: nothing to do)
        const QString folder = known.folder;
        QTimer::singleShot(0, this, [this, uuid = code.uuid, folder] { emit codeJoinFinished(true, uuid, folder); });
        return true;
    }
    // 0.103.0 (item 214): the host is paired with this device already: it is only asked to let it in
    for (const net::PeerRecord &r : m_peers->peers())
        if (!code.endpoint.isEmpty() && m_wanIds.value(r.deviceId()) == code.endpoint) {
            m_codeJoinServer = code.server;
            syncWanServers();
            QString err;
            if (net::IrohStream *stream = m_wan->dial(code.server, code.endpoint, nullptr, &err)) {
                auto *link = new TlsLink(stream, TlsLink::Role::Client, m_id, TrustPolicy::pinned(r.pin, m_peers.get()), this);
                emit codeJoinStep(QStringLiteral("CONNECTING"));
                return startAsk(r, link, wanAddress(code.endpoint), 1, code);
            }
            m_codeJoinServer = WanServer();
            syncWanServers();
            break;
        }
    return joinByPairing(code, why);
}

// the rest of joinWithCode: the host is not paired with this device yet
bool Service::joinByPairing(const JoinCode &code, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (!m_wan)
        return fail(tr("Sync over the internet is off."));
    m_codeJoin = std::make_unique<CodeJoin>();
    m_codeJoin->code = code;
    m_codeJoinServer = code.server;
    syncWanServers();
    QString err;
    net::IrohStream *stream = m_wan->dial(code.server, code.endpoint, nullptr, &err);
    if (!stream) {
        m_codeJoin.reset();
        m_codeJoinServer = WanServer();
        syncWanServers();
        return fail(err.isEmpty() ? tr("The sync server of the join code cannot be used.") : err);
    }
    TlsLink *link = new TlsLink(stream, TlsLink::Role::Client, m_id, TrustPolicy::joining(code.secret), this);
    m_codeJoin->link = link;
    m_pairLink = link;
    emit codeJoinStep(QStringLiteral("CONNECTING"));
    connect(link, &Link::stateChanged, this, [this, link](Link::State st) {
        if (!m_codeJoin || m_codeJoin->link != link)
            return;
        if (st == Link::State::Ready && !m_pairing) {
            m_pairing = new net::PairingSession(net::PairingSession::Role::Guest, link, m_id, m_peers.get(), nullptr, link, m_cfg.deviceName,
                                                m_codeJoin->code.secret);
            endPairingWith(link);
            connect(m_pairing.data(), &net::PairingSession::codeReady, this, [this, link] {
                emit codeJoinStep(QStringLiteral("ASKING"));
                // (the host's writer may be away: the question ends after five minutes)
                QTimer::singleShot(5 * 60 * 1000, link, [this, link] {
                    if (m_codeJoin && m_codeJoin->link == link && !m_codeJoin->paired)
                        cancelCodeJoin();
                });
                if (m_pairing)
                    m_pairing->confirm(true); // (the writer chose to join; the host's writer decides)
            });
            connect(m_pairing.data(), &net::PairingSession::finished, this, [this, link](bool ok, const QString &why) {
                if (!m_codeJoin)
                    return;
                if (!ok) {
                    codeJoinEnd(false, why);
                    return;
                }
                m_codeJoin->paired = true;
                m_codeJoin->hostDevice = link->peer().deviceId;
                m_wanIds.insert(m_codeJoin->hostDevice, m_codeJoin->code.endpoint); // (the host is reached over the internet)
                emit devicesChanged();
                const QString host = m_codeJoin->hostDevice;
                QTimer::singleShot(0, this, [this, host] { codeJoinFetch(host, 1); });
            });
        } else if (st == Link::State::Closed && !m_pairing && !m_codeJoin->paired) {
            const QString c = link->closeCode();
            // (a code that is used, expired or unknown is refused at the knock, as a stranger is)
            codeJoinEnd(false, c == QLatin1String("NOT_PAIRED") || c == QLatin1String("JOIN_EXPIRED") ? QStringLiteral("JOIN_EXPIRED")
                                : c.isEmpty() ? QStringLiteral("LINK") : c);
        }
    });
    return true;
}

// the other device, paired: asks the host which projects it may join (the host gave this device its access when its writer said
// yes) and joins the one the code names
void Service::codeJoinFetch(const QString &hostDevice, int attempt)
{
    if (!m_codeJoin || !m_wan)
        return;
    net::PeerRecord rec;
    bool known = false;
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == hostDevice) {
            rec = r;
            known = true;
        }
    if (!known) {
        codeJoinEnd(false, QStringLiteral("STORE"));
        return;
    }
    QString err;
    net::IrohStream *stream = m_wan->dial(m_codeJoin->code.server, m_codeJoin->code.endpoint, nullptr, &err);
    if (!stream) {
        codeJoinEnd(false, err.isEmpty() ? QStringLiteral("CONNECT_FAILED") : err);
        return;
    }
    TlsLink *link = new TlsLink(stream, TlsLink::Role::Client, m_id, TrustPolicy::pinned(rec.pin, m_peers.get()), this);
    m_codeJoin->link = link;
    auto answered = std::make_shared<bool>(false);
    connect(link, &Link::stateChanged, this, [link](Link::State st) {
        if (st == Link::State::Ready)
            link->send(Frame::json(proto::make(QLatin1String(proto::T::PROJECT_LIST), QString(), QJsonObject{{QStringLiteral("id"), Registry::newUuid()}})));
    });
    connect(link, &Link::frameReceived, this, [this, link, hostDevice, attempt, answered](const Frame &f) {
        bool ok = false;
        const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
        if (!ok || m.value(QStringLiteral("t")).toString() != QLatin1String(proto::T::PROJECTS) || !m_codeJoin)
            return;
        *answered = true;
        link->close();
        QString title;
        bool listed = false;
        for (const QJsonValue &v : m.value(QStringLiteral("projects")).toArray())
            if (v.toObject().value(QStringLiteral("p")).toString() == m_codeJoin->code.uuid) {
                listed = true;
                title = v.toObject().value(QStringLiteral("title")).toString();
            }
        if (!listed) {
            if (attempt < 3)
                QTimer::singleShot(1000, this, [this, hostDevice, attempt] { codeJoinFetch(hostDevice, attempt + 1); });
            else
                codeJoinEnd(false, QStringLiteral("NO_ACCESS"));
            return;
        }
        // the code's server is the program's, or it becomes the project's own (kept on this device)
        const WanServer own = m_codeJoin->code.server.key() == m_wanCfg.server.key() ? WanServer() : m_codeJoin->code.server;
        QString err;
        emit codeJoinStep(QStringLiteral("COPYING"));
        const QString folder = joinProject(hostDevice, m_codeJoin->code.uuid, title.isEmpty() ? QStringLiteral("Project") : title,
                                           wanAddress(m_codeJoin->code.endpoint), 1, &err, own);
        codeJoinEnd(!folder.isEmpty(), folder.isEmpty() ? err : folder);
    });
    connect(link, &Link::closed, this, [this, link, hostDevice, attempt, answered](const QString &code) {
        link->deleteLater();
        if (*answered || !m_codeJoin || m_codeJoin->link != link)
            return;
        if (attempt < 3)
            QTimer::singleShot(1000, this, [this, hostDevice, attempt] { codeJoinFetch(hostDevice, attempt + 1); });
        else
            codeJoinEnd(false, code.isEmpty() ? QStringLiteral("LINK") : code);
    });
}

void Service::codeJoinEnd(bool ok, const QString &folderOrReason)
{
    if (!m_codeJoin)
        return;
    const QString uuid = m_codeJoin->code.uuid;
    QPointer<TlsLink> link = m_codeJoin->link;
    m_codeJoin.reset();
    m_codeJoinServer = WanServer();
    syncWanServers();
    if (link && link->state() != Link::State::Closed)
        link->close();
    emit codeJoinFinished(ok, uuid, folderOrReason);
}

void Service::cancelCodeJoin()
{
    if (m_ask && m_ask->code.isValid())
        cancelAskToJoin();
    if (!m_codeJoin)
        return;
    if (m_pairing && m_pairing->isJoin())
        m_pairing->confirm(false);
    codeJoinEnd(false, QStringLiteral("CANCELED"));
}

// ---------------------------------------------------------------- a paired device asks to join (0.103.0, item 214)

void Service::setPairingAccess(const QString &uuid, Role role)
{
    const Proj *p = m_projects.value(uuid);
    const bool mine = p && p->entry.host && !p->retired && role != Role::None;
    m_pairFor = mine ? uuid : QString();
    m_pairForRole = mine ? role : Role::None;
}

// a device was paired by the writer's comparison of the code (either side): it gets the access the writer invited it with
void Service::pairedNow(const QString &deviceId)
{
    if (m_pairFor.isEmpty() || deviceId.isEmpty())
        return;
    const QString uuid = m_pairFor;
    m_pairFor.clear(); // (one device)
    const Proj *p = m_projects.value(uuid);
    if (p && p->entry.host && !p->retired)
        setAccess(uuid, deviceId, m_pairForRole);
}

QList<QPair<QString, QString>> Service::projectsToOffer(const QString &deviceId) const
{
    QList<QPair<QString, QString>> l;
    for (const Proj *p : m_projects)
        if (p->entry.host && p->host && !p->retired && p->entry.access.value(deviceId).toString().isEmpty()
            && (!m_cfg.mayOffer || m_cfg.mayOffer(deviceId, p->entry.uuid)))
            l.append({p->entry.uuid, p->entry.title});
    std::sort(l.begin(), l.end(), [](const auto &a, const auto &b) { return a.second < b.second || (a.second == b.second && a.first < b.first); });
    return l;
}

// the host: a device asks (its link's first message)
void Service::onJoinAsk(TlsLink *link, const QJsonObject &m)
{
    const QString device = link->peer().deviceId;
    auto refuse = [&](const char *code) {
        link->send(Frame::json(proto::replyTo(m, QLatin1String(proto::T::JOIN_ANSWER), QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("code"), QLatin1String(code)}})));
        QTimer::singleShot(200, link, [link] { link->close(); });
    };
    if (link->peer().trust != PeerInfo::Trust::Paired || device.isEmpty()) { // (only a device that the writers paired)
        link->send(Frame::json(proto::errorMessage(QStringLiteral("NOT_PAIRED"), m.value(QStringLiteral("id")).toString())));
        link->close(QStringLiteral("NOT_PAIRED"));
        return;
    }
    const qint64 now = m_clock ? m_clock->now() : 0;
    const QString want = m.value(QStringLiteral("want")).toString();
    QString name = device.left(8);
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == device)
            name = r.name; // (the name this device knows it by, not one the message brings)
    const QList<QPair<QString, QString>> offer = projectsToOffer(device);
    bool there = want.isEmpty() ? !offer.isEmpty() : false;
    for (const auto &o : offer)
        there = there || o.first == want;
    if (!want.isEmpty() && !there) {
        // (a join code's project that it may join already)
        if (const Proj *p = m_projects.value(want); p && p->entry.host && p->host && !p->retired && !p->entry.access.value(device).toString().isEmpty()) {
            link->send(Frame::json(proto::replyTo(m, QLatin1String(proto::T::JOIN_ANSWER),
                                                  QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("uuid"), want}, {QStringLiteral("title"), p->entry.title}})));
            QTimer::singleShot(200, link, [link] { link->close(); });
            return;
        }
    }
    if (!there)
        return refuse("NOTHING");
    if (m_accessAsks.contains(device))
        return refuse("BUSY");
    if (m_askRefused.contains(device) && now - m_askRefused.value(device) < 30000) // (a refused device does not ask again at once)
        return refuse("REFUSED");
    AccessAsk a;
    a.link = link;
    a.request = m;
    a.uuid = want;
    a.until = now + kAskMs;
    a.lastWait = now;
    m_accessAsks.insert(device, a);
    connect(link, &Link::closed, this, [this, device, link](const QString &) {
        const auto it = m_accessAsks.constFind(device);
        if (it != m_accessAsks.constEnd() && it->link == link) { // (the other device gave up)
            m_accessAsks.erase(it);
            emit accessAskEnded(device, false);
        }
    });
    link->send(Frame::json(proto::replyTo(m, QLatin1String(proto::T::JOIN_WAIT))));
    emit accessAsked(device, name, want);
}

void Service::endAccessAsk(const QString &deviceId, const QJsonObject &answer, bool joined)
{
    if (!m_accessAsks.contains(deviceId))
        return;
    const AccessAsk a = m_accessAsks.take(deviceId); // (first: the link's end is no news any more)
    if (a.link && a.link->state() == Link::State::Ready) {
        a.link->send(Frame::json(proto::replyTo(a.request, QLatin1String(proto::T::JOIN_ANSWER), answer)));
        QPointer<TlsLink> link = a.link;
        QTimer::singleShot(200, link, [link] {
            if (link)
                link->close();
        });
    }
    emit accessAskEnded(deviceId, joined);
}

void Service::tickAccessAsks()
{
    const qint64 now = m_clock ? m_clock->now() : 0;
    for (const QString &d : m_accessAsks.keys()) {
        AccessAsk &a = m_accessAsks[d];
        if (now >= a.until) {
            endAccessAsk(d, QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("code"), QStringLiteral("TIMEOUT")}}, false);
        } else if (a.link && now - a.lastWait >= 10000) { // (the connection stays alive while the writer thinks)
            a.lastWait = now;
            a.link->send(Frame::json(proto::replyTo(a.request, QLatin1String(proto::T::JOIN_WAIT))));
        }
    }
}

void Service::answerAccessAsk(const QString &deviceId, const QString &uuid, Role role, crypto::projectkeys::Right right)
{
    if (!m_accessAsks.contains(deviceId))
        return;
    const Proj *p = m_projects.value(uuid);
    bool paired = false; // (it may have been removed while the question stood)
    for (const net::PeerRecord &r : m_peers->peers())
        paired = paired || r.deviceId() == deviceId;
    const QString want = m_accessAsks.value(deviceId).uuid;
    if (role == Role::None || !paired || !p || !p->entry.host || !p->host || p->retired || (!want.isEmpty() && want != uuid)) {
        m_askRefused.insert(deviceId, m_clock ? m_clock->now() : 0);
        endAccessAsk(deviceId, QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("code"), QStringLiteral("REFUSED")}}, false);
        return;
    }
    const QString title = p->entry.title;
    m_askRefused.remove(deviceId);
    m_keys->expect(uuid, deviceId, right);
    setAccess(uuid, deviceId, role);
    endAccessAsk(deviceId, QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("uuid"), uuid}, {QStringLiteral("title"), title}}, true);
}

bool Service::askToJoin(const QString &deviceId, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (!m_running)
        return fail(tr("Live Sync is not running."));
    if (m_ask || m_codeJoin)
        return fail(tr("Another question to join is under way on this device."));
    for (const net::PeerRecord &r : m_peers->peers()) {
        if (r.deviceId() != deviceId)
            continue;
        return askAt(r, addressesOfPeer(r)) || fail(tr("The device cannot be reached now."));
    }
    return fail(tr("This device is not paired with the host."));
}

// asks at the first of these addresses that can be dialed (in the place of a question whose address did not lead to the device)
bool Service::askAt(const net::PeerRecord &r, QList<Address> at)
{
    while (!at.isEmpty()) {
        const Address a = at.takeFirst();
        TlsLink *link = dialTo(nullptr, a.first, a.second, TrustPolicy::pinned(r.pin, m_peers.get()));
        if (!link)
            continue;
        startAsk(r, link, a.first, a.second, JoinCode());
        m_ask->more = at;
        return true;
    }
    return false;
}

bool Service::startAsk(const net::PeerRecord &r, TlsLink *link, const QString &address, quint16 port, const JoinCode &code)
{
    m_ask = std::make_unique<AskJoin>();
    m_ask->link = link;
    m_ask->deviceId = r.deviceId();
    m_ask->address = address;
    m_ask->port = port;
    m_ask->code = code;
    m_ask->id = Registry::newUuid();
    const QString id = m_ask->id;
    auto mine = [this, id] { return m_ask && m_ask->id == id; };
    connect(link, &Link::stateChanged, this, [this, link, mine](Link::State st) {
        if (st != Link::State::Ready || !mine())
            return;
        QJsonObject body;
        if (m_ask->code.isValid())
            body.insert(QStringLiteral("want"), m_ask->code.uuid);
        const QJsonObject ask = proto::make(QLatin1String(proto::T::JOIN_ASK), QString(), body);
        m_ask->message = ask.value(QStringLiteral("id")).toString(); // (the answer names it)
        link->send(Frame::json(ask));
    });
    connect(link, &Link::frameReceived, this, [this, mine](const Frame &f) {
        if (!mine())
            return;
        bool ok = false;
        const QJsonObject m = f.kind == Frame::Json ? f.object(&ok) : QJsonObject();
        if (!ok)
            return;
        const QString t = m.value(QStringLiteral("t")).toString();
        if (t == QLatin1String(proto::T::JOIN_WAIT)) {
            if (m_ask->code.isValid())
                emit codeJoinStep(QStringLiteral("ASKING"));
            return;
        }
        if (t == QLatin1String(proto::T::ERROR)) { // (a version before 0.103.0 does not know the question)
            if (m_ask->code.isValid()) {
                const JoinCode code = m_ask->code;
                const std::unique_ptr<AskJoin> old = std::move(m_ask);
                if (old->link)
                    old->link->close();
                QString why;
                if (!joinByPairing(code, &why))
                    emit codeJoinFinished(false, code.uuid, why);
                return;
            }
            askEnd(false, QString(), QStringLiteral("OLD_VERSION"));
            return;
        }
        if (t != QLatin1String(proto::T::JOIN_ANSWER) || m_ask->message.isEmpty() || m.value(QStringLiteral("re")).toString() != m_ask->message)
            return;
        const QString uuid = m.value(QStringLiteral("uuid")).toString();
        if (!m.value(QStringLiteral("ok")).toBool()) {
            const QString code = m.value(QStringLiteral("code")).toString();
            askEnd(false, QString(), code.isEmpty() ? QStringLiteral("REFUSED") : code.left(40));
            return;
        }
        if (m_ask->code.isValid() && uuid != m_ask->code.uuid) { // (another project than the code's)
            askEnd(false, QString(), QStringLiteral("JOIN_PROOF"));
            return;
        }
        const QString title = m.value(QStringLiteral("title")).toString().left(200);
        const WanServer own = m_ask->code.isValid() && !(m_ask->code.server.key() == m_wanCfg.server.key()) ? m_ask->code.server : WanServer();
        if (m_ask->code.isValid())
            emit codeJoinStep(QStringLiteral("COPYING"));
        QString err;
        const QString folder = joinProject(m_ask->deviceId, uuid, title.isEmpty() ? QStringLiteral("Project") : title, m_ask->address, m_ask->port, &err, own);
        askEnd(!folder.isEmpty(), uuid, folder.isEmpty() ? err : folder);
    });
    connect(link, &Link::closed, this, [this, link, mine, r](const QString &code) {
        link->deleteLater();
        if (mine() && !m_ask->code.isValid() && notReached(code) && askAt(r, m_ask->more))
            return;
        if (mine() && m_ask->code.isValid() && code == QLatin1String("NOT_PAIRED")) { // (the host does not know this device any more)
            const JoinCode join = m_ask->code;
            m_ask.reset();
            QString why;
            if (!joinByPairing(join, &why))
                emit codeJoinFinished(false, join.uuid, why);
            return;
        }
        if (mine())
            askEnd(false, QString(), code.isEmpty() ? QStringLiteral("LINK") : code);
    });
    // (a host that never answers; its own time is kAskMs)
    QTimer::singleShot(int(kAskMs) + 15000, link, [this, mine] {
        if (mine())
            askEnd(false, QString(), QStringLiteral("TIMEOUT"));
    });
    return true;
}

void Service::askEnd(bool ok, const QString &uuid, const QString &folderOrReason)
{
    if (!m_ask)
        return;
    const std::unique_ptr<AskJoin> a = std::move(m_ask);
    if (a->link && a->link->state() != Link::State::Closed)
        a->link->close();
    if (a->code.isValid()) {
        m_codeJoinServer = WanServer();
        syncWanServers();
        emit codeJoinFinished(ok, a->code.uuid, !ok && folderOrReason == QLatin1String("REFUSED") ? QStringLiteral("JOIN_REFUSED") : folderOrReason);
    } else {
        emit joinAskFinished(ok, a->deviceId, uuid, folderOrReason);
    }
}

void Service::cancelAskToJoin() { askEnd(false, QString(), QStringLiteral("CANCELED")); }

// ---------------------------------------------------------------- the windows

void Service::attachWindow(Link *link)
{
    auto *w = new Window;
    w->link = link;
    link->setOwnProgram();
    m_windows << w;
    m_idleTimer.stop();
    connect(link, &Link::frameReceived, this, [this, w](const Frame &f) { onWindowFrame(w, f); });
    connect(link, &Link::closed, this, [this, w](const QString &) { onWindowClosed(w); });
}

// (0.111.0) The last window of a project is closed: this device writes in none of its documents any more. A lock that was still being
// asked for came later otherwise, and the document read "is being edited on ..." until the program ended.
// (0.114.0, found on Windows by v0113n: looked at again with every lock that is granted later and with every connection. The answer to a request that was on
// its way when the window closed was not seen here, nor was a lock that is asked for again from a host that was started anew)
void Service::windowLeft(const QString &uuid)
{
    const bool left = std::none_of(m_windows.cbegin(), m_windows.cend(), [&](const Window *w) { return w->uuids.contains(uuid); });
    if (Proj *p = m_projects.value(uuid)) {
        p->left = left;
        if (left)
            p->locksAsking.clear();
    }
    if (!left)
        return;
    ClientSession *c = clientSession(uuid);
    if (!c)
        return;
    QStringList docs = c->heldLocks() + c->waitingLocks();
    docs.removeIf([](const QString &r) { return !r.startsWith(QLatin1String("doc:")); });
    if (!docs.isEmpty())
        c->unlock(docs);
}

void Service::onWindowClosed(Window *w)
{
    if (!m_windows.contains(w))
        return;
    m_windows.removeOne(w);
    const QSet<QString> refused = w->refused, uuids = w->uuids;
    delete w;
    for (const QString &uuid : uuids)
        windowLeft(uuid);
    for (const QString &uuid : refused)
        scheduleState(uuid);
    checkIdle();
}

void Service::sendWindow(Window *w, const QJsonObject &m)
{
    if (w->link)
        w->link->send(Frame::json(m));
}

void Service::tellWindows(const QString &uuid, const QJsonObject &m)
{
    for (Window *w : m_windows)
        if (w->uuids.contains(uuid))
            sendWindow(w, m);
}

void Service::tellChange(const QString &uuid, const QJsonObject &m, const QHash<QString, qint64> &before, const ClientSession::Newer &newer)
{
    for (Window *w : m_windows)
        if (w->uuids.contains(uuid)) {
            QJsonObject o = m;
            o.insert(QStringLiteral("n"), double(++w->told));
            QHash<QString, qint64> old = before;
            ClientSession::Newer keys = before.isEmpty() ? ClientSession::Newer() : newer;
            if (auto waiting = w->unread.find(uuid); waiting != w->unread.end()) {
                const Proj *p = m_projects.value(uuid);
                const QString opId = m.value(QStringLiteral("opId")).toString();
                for (auto it = waiting->begin(); it != waiting->end();) {
                    const bool now = it.key() == opId; // (with its event, or before it with a whole copy)
                    if (now)
                        o.insert(QStringLiteral("own"), false);
                    else if (p && p->client && p->client->outbox().find(it.key())) {
                        ++it;
                        continue;
                    }
                    for (const QString &r : it->resources)
                        old.insert(r, proto::kNotRead);
                    keys.add(now ? newer : it->newer);
                    it = waiting->erase(it);
                }
                if (waiting->isEmpty())
                    w->unread.erase(waiting);
            }
            if (auto strange = w->strange.find(uuid); strange != w->strange.end()) { // 0.114.0: the newest text is there again, and the window reads it now
                const QJsonArray paths = m.value(QStringLiteral("paths")).toArray();
                for (auto it = strange->begin(); it != strange->end();) {
                    if (m.value(QStringLiteral("t")).toString() == QLatin1String(local::EVENT) && !paths.contains(it.key())) {
                        ++it;
                        continue;
                    }
                    old.insert(classify(it.key()).resource, proto::kNotRead);
                    keys.keys.insert(fileKey(it.key()));
                    it = strange->erase(it);
                }
            }
            if (!old.isEmpty())
                w->unseen[uuid] << Window::Told{w->told, old, keys};
            // (0.111.0) more than one message can hold: the window opens the project again. Before, it was never told of that change.
            if (o.value(QStringLiteral("ops")).toArray().size() + o.value(QStringLiteral("paths")).toArray().size() > 1000
                && QJsonDocument(o).toJson(QJsonDocument::Compact).size() > net::limits::kMaxJson) {
                QJsonArray with = o.value(QStringLiteral("with")).toArray();
                if (const QString opId = o.value(QStringLiteral("opId")).toString(); !opId.isEmpty())
                    with.append(opId);
                o = local::msg(local::REPLACED, {{"uuid", uuid}, {"n", o.value(QStringLiteral("n"))}, {"with", with}});
            }
            sendWindow(w, o);
        }
}

bool Service::windowsBehind(const QString &uuid) const
{
    return std::any_of(m_windows.begin(), m_windows.end(), [&](const Window *w) { return !w->unseen.value(uuid).isEmpty(); });
}

void Service::scheduleState(const QString &uuid)
{
    if (m_statePending.contains(uuid))
        return;
    m_statePending.insert(uuid);
    QTimer::singleShot(0, this, [this, uuid] { emitState(uuid); });
}

void Service::emitState(const QString &uuid)
{
    m_statePending.remove(uuid);
    if (!m_projects.contains(uuid))
        return;
    tellWindows(uuid, stateJson(uuid));
    tellWindows(uuid, netMessage(uuid)); // (1.0, card N4: the status icons of windows in another process)
    // (0.111.0) and the screens of this program: a change counts as sent once it is in the copy, a moment after the host's answer, and
    // nothing told the button of that: it went on saying "Sending changes..."
    const ProjectStatus now = m_status->project(uuid);
    const QList<int> shown{int(now.state), now.pendingChanges, now.draftCount, now.everythingSent, now.othersBehind};
    if (Proj *p = m_projects.value(uuid); p->shown != shown) {
        p->shown = shown;
        emit projectChanged(uuid);
    }
}

// 1.0 (card N4): the network state of the status icons (see Service.h)
QJsonObject Service::netJson(const QString &uuid) const
{
    QJsonObject o{{QStringLiteral("on"), m_running}};
    if (!m_running)
        return o;
    const Proj *p = m_projects.value(uuid);
    const WanState w = wanState();
    o.insert(QStringLiteral("wan"), w.on);
    const WanServer server = serverOf(p, false);
    bool online = false;
    if (m_wan && server.isSet())
        if (wan::Endpoint *e = m_wan->made(server))
            online = e->relayStatus() == QBWAN_OK;
    o.insert(QStringLiteral("online"), online);
    o.insert(QStringLiteral("server"), server.host);
    if (!p || p->retired)
        return o;
    const bool host = p->entry.host;
    o.insert(QStringLiteral("uuid"), uuid);
    o.insert(QStringLiteral("host"), host);
    o.insert(QStringLiteral("client"), !host);
    bool connected = false, overWan = false;
    int peers = 0;
    if (host) {
        for (const QString &d : p->online)
            if (d != m_id->deviceId()) {
                ++peers;
                overWan = overWan || isWanAddress(p->clientAddr.value(d));
            }
        connected = peers > 0;
    } else {
        const QString a = hostLinkAddress(uuid);
        connected = !a.isEmpty();
        overWan = isWanAddress(a);
    }
    o.insert(QStringLiteral("connected"), connected);
    o.insert(QStringLiteral("overWan"), overWan);
    o.insert(QStringLiteral("peers"), peers);
    o.insert(QStringLiteral("transfer"), shareStateOf(*p) == ShareState::Sending);
    return o;
}

QJsonObject Service::netMessage(const QString &uuid) const
{
    QJsonObject m = local::msg(local::NET);
    const QJsonObject n = netJson(uuid);
    for (auto it = n.begin(); it != n.end(); ++it)
        m.insert(it.key(), it.value());
    m.insert(QStringLiteral("uuid"), uuid);
    return m;
}

QString Service::problemOf(const Proj &p) const
{
    if (!p.problem.isEmpty())
        return p.problem;
    if (!p.storageProblem.isEmpty())
        return p.storageProblem;
    if (std::any_of(m_windows.begin(), m_windows.end(), [&](const Window *w) { return w->refused.contains(p.entry.uuid); }))
        return tr("The last changes made on this device are not saved yet: its drive takes nothing (is it full?). They are kept in the window and tried again every few seconds.");
    return p.client && p.client->state() == ClientSession::State::Failed ? p.client->failure() : QString();
}

ShareState Service::shareStateOf(const Proj &p) const
{
    if (!problemOf(p).isEmpty() || !p.client)
        return ShareState::Problem;
    if (p.alone())
        return p.reachesHost() ? ShareState::Sending : ShareState::NotConnected;
    switch (p.client->state()) {
    case ClientSession::State::Ready:
        return p.client->hasPending() ? ShareState::Sending : ShareState::UpToDate;
    case ClientSession::State::Joining:
    case ClientSession::State::Syncing:
        return ShareState::Sending;
    case ClientSession::State::Failed:
        return ShareState::Problem;
    default:
        return ShareState::NotConnected;
    }
}

QString Service::readOnlyReason(const Proj &p) const
{
    if (!p.client)
        return tr("the project is not available");
    if (p.client->needsKey())
        return tr("this device has no access to the encrypted project yet");
    if (p.client->role() == QLatin1String("reader"))
        return tr("this device has read-only access to the project");
    switch (p.client->state()) {
    case ClientSession::State::Ready:
        return QString();
    case ClientSession::State::Failed:
        return tr("Live Sync stopped for this project");
    case ClientSession::State::Idle:
    case ClientSession::State::Connecting:
    case ClientSession::State::Offline:
        return tr("this device is not connected to the host");
    default:
        return tr("the project is being brought up to date");
    }
}

// 0.100.0 (S-F04): the drafts of this device in one project: the outbox's, and those of the reunion (the edits a returning host made after the
// split, kept by its authority)
static int draftsOf(const Authority *auth, const ClientSession *client)
{
    int n = client ? int(client->outbox().drafts().size()) : 0;
    if (auth)
        n += const_cast<Authority *>(auth)->drafts().count(); // (LIVESYNC-14: no reading, no decrypting)
    return n;
}

QJsonObject Service::stateJson(const QString &uuid) const
{
    QJsonObject o = local::msg(local::STATE);
    o.insert(QStringLiteral("uuid"), uuid);
    const Proj *p = m_projects.value(uuid);
    if (!p) {
        o.insert(QStringLiteral("gone"), true);
        return o;
    }
    const ClientSession *c = p->client.get();
    o.insert(QStringLiteral("host"), p->entry.host);
    o.insert(QStringLiteral("alone"), p->alone()); // (0.111.0)
    o.insert(QStringLiteral("title"), p->entry.title);
    o.insert(QStringLiteral("hostName"), p->entry.hostName);
    o.insert(QStringLiteral("hostDeviceId"), p->entry.hostDeviceId);
    o.insert(QStringLiteral("epoch"), double(p->auth ? p->auth->epoch() : p->entry.epoch));
    o.insert(QStringLiteral("state"), int(shareStateOf(*p)));
    o.insert(QStringLiteral("problem"), problemOf(*p));
    o.insert(QStringLiteral("ready"), c && c->state() == ClientSession::State::Ready && c->replicaReady());
    o.insert(QStringLiteral("seq"), c ? double(c->seq()) : 0.0);
    const QString why = readOnlyReason(*p);
    o.insert(QStringLiteral("readOnly"), !why.isEmpty());
    o.insert(QStringLiteral("readOnlyReason"), why);
    o.insert(QStringLiteral("readOnlyFixed"), !why.isEmpty() && p->client && p->client->role() == QLatin1String("reader")); // (0.100.0, S-F01) the other reasons pass
    QJsonObject held;
    QJsonArray unreachable, mine;
    if (c) {
        const QHash<QString, QString> others = c->othersLocks();
        for (auto it = others.constBegin(); it != others.constEnd(); ++it)
            held.insert(it.key(), it.value());
        for (const QString &r : c->unreachableLocks())
            unreachable.append(r);
        for (const QString &r : c->heldLocks())
            mine.append(r);
    }
    QJsonObject tokens; // the tokens of this device's own locks (a test looks at the lease: a lock that went along with a handover keeps it)
    if (c)
        for (const QString &r : c->heldLocks()) {
            const proto::Token t = c->token(r);
            tokens.insert(r, QJsonObject{{QStringLiteral("epoch"), double(t.epoch)}, {QStringLiteral("generation"), double(t.generation)}, {QStringLiteral("lease"), t.lease}});
        }
    o.insert(QStringLiteral("mineTokens"), tokens);
    o.insert(QStringLiteral("held"), held);
    o.insert(QStringLiteral("unreachable"), unreachable);
    o.insert(QStringLiteral("mine"), mine);
    o.insert(QStringLiteral("pending"), c ? int(c->outbox().pending().size()) : 0);
    o.insert(QStringLiteral("drafts"), draftsOf(p->auth.get(), c));
    o.insert(QStringLiteral("role"), c ? c->role() : QString());
    return o;
}

void Service::onWindowFrame(Window *w, const Frame &f)
{
    if (f.kind == Frame::Data) {
        QByteArray transfer, bytes;
        quint64 offset = 0;
        if (!f.dataParts(&transfer, &offset, &bytes))
            return;
        for (auto sit = w->submits.begin(); sit != w->submits.end(); ++sit)
            for (auto it = sit->sizes.constBegin(); it != sit->sizes.constEnd(); ++it)
                if (local::transferOfHash(it.key()) == transfer) {
                    QByteArray &buf = sit->data[it.key()];
                    if (quint64(buf.size()) == offset)
                        buf.append(bytes);
                    finishSubmit(w, sit.key());
                    return;
                }
        return;
    }
    bool ok = false;
    const QJsonObject m = f.object(&ok);
    if (ok)
        onWindowMessage(w, m);
}

// A snapshot job of a window: the host does it (this device's own host code, or the host over the network). The answer comes when the
// host has answered and its files are in this device's copy.
void Service::windowJob(Window *w, const QJsonObject &m)
{
    const QString uuid = m.value(QStringLiteral("uuid")).toString();
    const QString id = m.value(QStringLiteral("id")).toString();
    bool ok = false;
    QString code, text, file;
    Proj *p = m_projects.value(uuid);
    const QString op = m.value(QStringLiteral("op")).toString();
    const QString doc = m.value(QStringLiteral("doc")).toString();
    const QString fileName = m.value(QStringLiteral("file")).toString();
    const QString title = m.value(QStringLiteral("title")).toString();
    if (!p) {
        code = QStringLiteral("NOT_SHARED");
    } else if (op == QLatin1String("answer")) { // (0.111.0) not the host's job: a change of this device, connected or not
        ServiceScope scope;
        const QString keep = m.value(QStringLiteral("keep")).toString();
        const AnswerTexts texts{m.value(QStringLiteral("kept")).toString().left(300), m.value(QStringLiteral("copy")).toString().left(300)};
        bool later = false;
        ok = answerQuestion(uuid, m.value(QStringLiteral("question")).toString(),
                            keep == QLatin1String("other") ? Keep::Other : keep == QLatin1String("both") ? Keep::Both : Keep::Standing, texts, &text, &later);
        if (!ok)
            code = later ? QStringLiteral("LATER") : QStringLiteral("FAILED");
    } else if (p->jobs) {
        ServiceScope scope;
        QJsonObject body = m;
        body.remove(QStringLiteral("t"));
        body.remove(QStringLiteral("id"));
        body.remove(QStringLiteral("uuid"));
        const HostBackup::JobAnswer a = p->jobs->runJobFor(m_id->deviceId(), body);
        ok = a.ok;
        code = a.code;
        text = a.text;
        file = a.file;
    } else if (p->jobsClient) {
        QPointer<HostJobsClient> jc(p->jobsClient.get());
        snapshots::RemoteJobs *r = jc->remoteJobs();
        QString err;
        if (op == QLatin1String("take"))
            ok = r->take(doc, title, &err);
        else if (op == QLatin1String("rename"))
            ok = r->setTitle(doc, fileName, title, &err);
        else if (op == QLatin1String("delete"))
            ok = r->remove(doc, fileName, &err);
        else if (op == QLatin1String("rollBack"))
            ok = r->rollBack(doc, fileName, m.value(QStringLiteral("allowEmpty")).toBool(false), &err);
        else
            code = QStringLiteral("BAD_OP");
        text = err;
        if (jc && !ok)
            code = jc->lastJobCode().isEmpty() ? QStringLiteral("FAILED") : jc->lastJobCode();
    } else {
        code = QStringLiteral("NOT_CONNECTED");
        text = tr("The device that hosts the project cannot be reached now.");
    }
    if (!m_windows.contains(w)) // (the window went away while the host was asked)
        return;
    sendWindow(w, local::msg(local::JOB_RESULT, {{"re", id}, {"ok", ok}, {"code", code}, {"text", text}, {"file", file}}));
}

void Service::onWindowMessage(Window *w, const QJsonObject &m)
{
    const QString t = local::typeOf(m);
    const QString uuid = m.value(QStringLiteral("uuid")).toString();
    if (t == QLatin1String(local::ATTACH)) {
        windowAttach(w, m);
    } else if (t == QLatin1String(local::PING)) {
        sendWindow(w, local::msg(local::PONG, {{"re", m.value(QStringLiteral("id"))}}));
    } else if (t == QLatin1String(local::DETACH)) {
        const bool had = w->uuids.remove(uuid);
        w->unseen.remove(uuid);
        w->unread.remove(uuid);
        w->strange.remove(uuid);
        if (w->refused.remove(uuid))
            scheduleState(uuid);
        if (had)
            windowLeft(uuid);
    } else if (t == QLatin1String(local::SEEN)) {
        const qint64 seen = qint64(m.value(QStringLiteral("seen")).toDouble());
        w->unseen[uuid].removeIf([&](const Window::Told &x) { return x.n <= seen; });
    } else if (t == QLatin1String(local::READ)) {
        windowRead(w, uuid, m.value(QStringLiteral("files")).toObject());
    } else if (t == QLatin1String(local::SUBMIT)) {
        windowSubmit(w, m);
    } else if (t == QLatin1String(local::JOB)) {
        windowJob(w, m);
    } else if (t == QLatin1String(local::LIVE)) {
        windowLive(w, m);
    } else if (t == QLatin1String(local::STOP)) {
        // only a service process (no window of its own) ends on request; the caller wants to host in its own program
        sendWindow(w, local::msg(local::PONG, {{"re", m.value(QStringLiteral("id"))}, {"stopping", m_cfg.quitWhenIdle}}));
        if (m_cfg.quitWhenIdle)
            QTimer::singleShot(0, this, [this] { emit quitRequested(); });
    } else if (ClientSession *c = clientSession(uuid)) {
        QStringList res;
        for (const QJsonValue &v : m.value(QStringLiteral("resources")).toArray())
            res << v.toString();
        const QString resource = m.value(QStringLiteral("resource")).toString();
        if (t == QLatin1String(local::LOCK))
            c->lock(res);
        else if (t == QLatin1String(local::UNLOCK)) {
            c->unlock(res);
            for (const QString &r : res)
                emit editAskEnded(uuid, r); // (a lock this device gives up has no request to answer any more)
            scheduleState(uuid); // the window waits for the list of its locks to shrink
        }
        else if (t == QLatin1String(local::ASK))
            m_status->askToEdit(uuid, resource);
        else if (t == QLatin1String(local::CANCEL_ASK))
            m_status->cancelAsk(uuid, resource);
        else if (t == QLatin1String(local::TAKEOVER))
            c->takeOver(resource);
        else if (t == QLatin1String(local::ANSWER))
            c->answerEdit(resource, m.value(QStringLiteral("handOver")).toBool(), m.value(QStringLiteral("asker")).toString());
        else if (t == QLatin1String(local::ACTION)) {
            const QString action = m.value(QStringLiteral("action")).toString();
            if (action == QLatin1String("stopSharing"))
                QTimer::singleShot(0, this, [this, uuid] { stopSharing(uuid); });
            else if (action == QLatin1String("requestBackup"))
                m_status->requestBackup(uuid);
            else if (action == QLatin1String("transferHosting")) {
                QString why;
                if (!transferHosting(uuid, m.value(QStringLiteral("target")).toString(), &why))
                    emit notice(tr("Hosting cannot be handed over now: %1").arg(why));
            }
        }
    }
}

// 0.105.0 (item 250, Co-Op): a window's live stream of a document whose lock this device holds: to the other windows of the project here,
// and through the host to the other devices (a host that names the capability "live"; it relays it to the devices that name it too)
void Service::windowLive(Window *w, const QJsonObject &m)
{
    const QString uuid = m.value(QStringLiteral("uuid")).toString();
    Proj *p = m_projects.value(uuid);
    if (!p || !p->client || !w->uuids.contains(uuid))
        return;
    coop::Message live;
    if (!coop::read(m.value(QStringLiteral("live")).toObject(), &live) || !p->client->holds(QStringLiteral("doc:") + live.doc))
        return;
    live.from = m_id->deviceId();
    live.name = m_cfg.deviceName.isEmpty() ? m_id->name() : m_cfg.deviceName;
    const QJsonObject body = coop::write(live);
    for (Window *o : m_windows)
        if (o != w && o->uuids.contains(uuid))
            sendWindow(o, local::msg(local::LIVE, {{"uuid", uuid}, {"live", body}}));
    if (p->client->state() == ClientSession::State::Ready && p->client->hostHas(QStringLiteral("live")))
        p->client->sendMessage(proto::make(QLatin1String(proto::T::LIVE), uuid, body));
}

// 0.105.0 (item 250): the host relays a device's live stream of a document only when that device holds the document's lock; the name is
// the one its link's HELLO gave
void Service::hostLive(Proj *p, const QString &device, Link *link, const QJsonObject &m)
{
    if (p->host)
        p->host->relayLive(device, link, m);
}

void Service::windowAttach(Window *w, const QJsonObject &m)
{
    const QString id = m.value(QStringLiteral("id")).toString();
    const QString folder = clean(m.value(QStringLiteral("folder")).toString());
    if (m.contains(QStringLiteral("keepHosting")))
        setKeepHosting(m.value(QStringLiteral("keepHosting")).toBool());
    RegistryEntry e;
    m_registry->reload();
    if (m_registry->findByFolder(folder, &e)) // 0.114.0: the writer moved the folder and goes on sharing it from here (ui/SharedFolder.h)
        if (const Proj *was = m_projects.value(e.uuid); was && clean(was->entry.folder) != folder)
            stopProject(e.uuid, false);
    if (!m_registry->findByFolder(folder, &e) || !m_projects.contains(e.uuid)) {
        // maybe another program of this device shared it since the service started
        if (m_registry->findByFolder(folder, &e) && !m_projects.contains(e.uuid)) {
            if (e.host)
                startHost(e);
            else
                startClient(e);
        }
    }
    if (!m_registry->findByFolder(folder, &e) || !m_projects.contains(e.uuid)) {
        sendWindow(w, local::msg(local::ATTACHED, {{"re", id}, {"ok", false}, {"code", "NOT_SHARED"}}));
        return;
    }
    Proj *p = m_projects.value(e.uuid);
    if (!p->client && m_hostFailed.contains(e.uuid)) { // (0.111.0) opening the project tries it again at once, not at the next turn
        startAgain(e.uuid);
        p = m_projects.value(e.uuid);
    }
    if (!p || !p->client) {
        sendWindow(w, local::msg(local::ATTACHED, {{"re", id}, {"ok", false}, {"code", "PROBLEM"}, {"text", p ? p->problem : QString()}}));
        return;
    }
    {
        ServiceScope scope;
        lookForStrangers(p, {}); // 0.114.0: before the window reads anything
    }
    w->uuids.insert(e.uuid);
    w->unseen.remove(e.uuid); // (the window opens the project after this)
    w->unread.remove(e.uuid);
    w->strange.remove(e.uuid);
    // (0.111.0) what is in the outbox still but became a commit before the program ended is in the folder that the window reads. Without this
    // the writer was asked to choose between two texts of their own.
    auto waiting = p->client->unsentContents();
    waiting.removeIf([p](const auto &i) { return p->host && p->host->hasCommitted(i.key()); });
    if (!waiting.isEmpty())
        w->unread.insert(e.uuid, waiting);
    QJsonObject body = stateJson(e.uuid);
    body.insert(QStringLiteral("t"), QLatin1String(local::ATTACHED));
    body.insert(QStringLiteral("re"), id);
    body.insert(QStringLiteral("ok"), true);
    sendWindow(w, body);
    sendWindow(w, netMessage(e.uuid)); // (1.0, card N4) the status icons from the start, not only at the next change
    tellMet(e.uuid);
}

// 0.114.0: what the window has read is compared with what Live Sync put there. (The window reads a document once and has it in memory then: what a sync
// program does to the file afterward changes nothing for it, and its next save puts the newest text back.)
void Service::windowRead(Window *w, const QString &uuid, const QJsonObject &files)
{
    Proj *p = m_projects.value(uuid);
    if (!p || !w->uuids.contains(uuid) || p->known->isNew())
        return;
    QStringList docs;
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        if (p->known->now(it.key()) == it.value().toString() || !p->known->knows(it.key()))
            continue;
        const QString doc = classify(it.key()).id;
        if (!docs.contains(doc))
            docs << doc;
    }
    if (docs.isEmpty())
        return;
    ServiceScope scope;
    // (not found: the file is another one by a commit that this window is told of in a moment. On the host, and on a device that works by itself, the versions
    // say it all: what is written on such a text is a second version beside the other devices' newer one)
    if (!lookForStrangers(p, docs) || p->host)
        return;
    for (auto it = files.constBegin(); it != files.constEnd(); ++it)
        if (docs.contains(classify(it.key()).id))
            w->strange[uuid].insert(it.key(), it.value().toString());
}

void Service::windowSubmit(Window *w, const QJsonObject &m)
{
    PendingSubmit ps;
    ps.id = m.value(QStringLiteral("id")).toString();
    ps.uuid = m.value(QStringLiteral("uuid")).toString();
    ps.units = m.value(QStringLiteral("units")).toArray();
    ps.seen = qint64(m.value(QStringLiteral("seen")).toDouble(-1));
    for (const QJsonValue &v : m.value(QStringLiteral("blobs")).toArray()) {
        const QJsonObject b = v.toObject();
        ps.sizes.insert(b.value(QStringLiteral("hash")).toString(), qint64(b.value(QStringLiteral("size")).toDouble()));
        ps.data.insert(b.value(QStringLiteral("hash")).toString(), QByteArray());
    }
    w->submits.insert(ps.id, ps);
    finishSubmit(w, ps.id);
}

// (id by value: a caller may pass the entry's own key, which is gone when the answer is written)
void Service::finishSubmit(Window *w, QString id)
{
    auto it = w->submits.find(id);
    if (it == w->submits.end())
        return;
    PendingSubmit &ps = *it;
    for (auto s = ps.sizes.constBegin(); s != ps.sizes.constEnd(); ++s)
        if (ps.data.value(s.key()).size() < s.value())
            return; // more bytes to come
    ClientSession *c = clientSession(ps.uuid);
    QString error;
    bool ok = c != nullptr;
    if (!ok)
        error = QStringLiteral("NOT_SHARED");
    QList<proto::Unit> units;
    if (ok)
        for (const QJsonValue &v : ps.units) {
            proto::Unit u;
            QString why;
            if (!proto::fromJson(v.toObject(), &u, &why)) {
                ok = false;
                error = why;
                break;
            }
            units << u;
        }
    for (auto s = ps.sizes.constBegin(); ok && s != ps.sizes.constEnd(); ++s)
        if (QString::fromLatin1(QCryptographicHash::hash(ps.data.value(s.key()), QCryptographicHash::Sha256).toHex()) != s.key()) {
            ok = false;
            error = QStringLiteral("HASH_MISMATCH");
        }
    QString opId;
    if (ok) {
        QHash<QString, qint64> older; // the oldest revision that a message the window had not taken in replaced
        ClientSession::Newer newer;
        const auto unread = w->unread.value(ps.uuid);
        for (auto o = unread.constBegin(); o != unread.constEnd(); ++o)
            if (c->outbox().find(o.key())) {
                for (const QString &r : o->resources)
                    older.insert(r, proto::kNotRead);
                newer.add(o->newer);
            }
        if (ps.seen >= 0)
            for (const Window::Told &x : w->unseen.value(ps.uuid))
                if (x.n > ps.seen) {
                    newer.add(x.newer);
                    for (auto b = x.before.constBegin(); b != x.before.constEnd(); ++b)
                        if (!older.contains(b.key()))
                            older.insert(b.key(), b.value());
                }
        const auto strange = w->strange.value(ps.uuid);
        for (auto s = strange.constBegin(); s != strange.constEnd(); ++s) {
            older.insert(classify(s.key()).resource, proto::kNotRead);
            newer.keys.insert(fileKey(s.key()));
        }
        ServiceScope scope;
        opId = c->submit(units, ps.data, &error, older, &newer);
        ok = !opId.isEmpty();
        if (ok)
            w->refused.remove(ps.uuid);
        else
            w->refused.insert(ps.uuid);
    }
    const QString uuid = ps.uuid;
    w->submits.erase(it);
    sendWindow(w, local::msg(local::SUBMITTED, {{"re", id}, {"ok", ok}, {"opId", opId}, {"error", error}}));
    scheduleState(uuid);
}

// ---------------------------------------------------------------- status model

ProjectStatus ServiceStatus::project(const QString &uuid) const
{
    ProjectStatus s;
    const Service::Proj *p = m_s->m_projects.value(uuid);
    if (!p)
        return s;
    s.valid = true;
    s.uuid = uuid;
    s.title = p->entry.title;
    s.folder = p->entry.folder;
    s.role = p->entry.host ? ShareRole::Host : (p->client && p->client->role() == QLatin1String("reader") ? ShareRole::Reader : ShareRole::Editor);
    s.hostDeviceId = p->entry.hostDeviceId;
    s.hostName = p->entry.hostName;
    s.epoch = p->client ? p->client->epoch() : p->entry.epoch;
    s.state = m_s->shareStateOf(*p);
    s.problemText = m_s->problemOf(*p);
    s.pendingChanges = p->client ? int(p->client->outbox().pending().size()) : 0;
    s.draftCount = draftsOf(p->auth.get(), p->client.get());
    const QString why = m_s->readOnlyReason(*p);
    s.notices = p->notices;
    s.readOnly = !why.isEmpty();
    s.readOnlyReason = why;
    s.onlyReadsAway = s.state == ShareState::NotConnected && !p->host && !m_s->mayGoAlone(*p);
    const QString self = m_s->m_id->deviceId();
    ParticipantStatus host;
    host.deviceId = p->entry.hostDeviceId;
    host.name = p->entry.hostName;
    host.isHost = true;
    host.thisDevice = p->entry.host;
    host.online = p->entry.host || p->reachesHost();
    ParticipantStatus me;
    me.deviceId = self;
    me.name = m_s->m_cfg.deviceName.isEmpty() ? m_s->m_id->name() : m_s->m_cfg.deviceName;
    me.thisDevice = true;
    me.online = true;
    me.reader = s.role == ShareRole::Reader;
    QHash<QString, ParticipantStatus> others;
    if (p->client)
        me.editing = p->client->heldLocks();
    if (p->entry.host && p->host) {
        for (const Lock &l : p->host->locks().all()) {
            if (l.owner.device == self)
                continue;
            others[l.owner.device].editing << l.resource;
        }
        for (const HostSession::PeerSummary &ps : p->host->joinedPeers()) {
            if (ps.deviceId == self)
                continue;
            ParticipantStatus &o = others[ps.deviceId];
            o.deviceId = ps.deviceId;
            o.name = ps.name;
            o.online = true;
            o.reader = ps.role == Role::Reader;
        }
        host.editing = me.editing;
    } else if (p->client) {
        const QHash<QString, QString> names = p->client->othersLocks();
        const QHash<QString, QString> devs = p->client->othersDevices();
        for (auto it = devs.constBegin(); it != devs.constEnd(); ++it) {
            if (it.value() == p->entry.hostDeviceId)
                host.editing << it.key();
            else {
                ParticipantStatus &o = others[it.value()];
                o.deviceId = it.value();
                o.name = names.value(it.key());
                o.online = true;
                o.editing << it.key();
            }
        }
    }
    if (p->entry.host)
        s.participants << me; // this device is the host
    else {
        s.participants << host << me;
    }
    if (p->entry.host)
        s.participants.first().isHost = true;
    // (0.111.0) the project's other devices, also those that are not there now; and whether they have everything
    if (p->auth) {
        const qint64 now = m_s->m_clock->wallMs() / 1000;
        for (const Member &mb : p->auth->membership().members) {
            if (mb.id == self)
                continue;
            const qint64 seen = p->seen.value(mb.id);
            ParticipantStatus &o = mb.id == p->entry.hostDeviceId ? s.participants[0] : others[mb.id];
            o.deviceId = mb.id;
            if (o.name.isEmpty())
                o.name = p->peerNames.value(mb.id, mb.name);
            // (the host passes on every three seconds what it hears of the others)
            o.online = o.online || (!p->entry.host && p->reachesHost() && now - seen <= 15);
            if (!o.online && seen > 0)
                o.lastSeen = QDateTime::fromSecsSinceEpoch(seen);
            if (seen > 0 && (!s.lastActiveAt.isValid() || seen > s.lastActiveAt.toSecsSinceEpoch())) {
                s.lastActiveAt = QDateTime::fromSecsSinceEpoch(seen);
                s.lastActiveName = o.name;
            }
        }
    }
    if (p->serving()) {
        int there = 0, behind = 0;
        for (const HostSession::PeerSummary &ps : p->host->joinedPeers())
            if (ps.deviceId != self) {
                ++there;
                behind += ps.have < p->host->seq();
            }
        s.everythingSent = there > 0 && behind == 0;
        s.othersBehind = behind > 0;
    } else {
        s.everythingSent = p->reachesHost() && s.state == ShareState::UpToDate;
    }
    QList<ParticipantStatus> rest = others.values();
    std::sort(rest.begin(), rest.end(), [](const ParticipantStatus &a, const ParticipantStatus &b) { return a.name.toLower() < b.name.toLower(); });
    s.participants << rest;
    if (p->jobs)
        s.backup = p->jobs->status();
    else if (p->jobsClient)
        s.backup = p->jobsClient->status();
    return s;
}

LockInfo ServiceStatus::lockInfo(const QString &uuid, const QString &resource) const
{
    LockInfo l;
    l.resource = resource;
    const ClientSession *c = m_s->clientSession(uuid);
    if (!c)
        return l;
    if (c->holds(resource)) {
        l.held = true;
        l.mine = true;
        l.holderDeviceId = m_s->m_id->deviceId();
        l.holderName = m_s->m_cfg.deviceName.isEmpty() ? m_s->m_id->name() : m_s->m_cfg.deviceName;
        return l;
    }
    const QString name = c->heldElsewhere(resource);
    if (!name.isEmpty()) {
        l.held = true;
        l.holderName = name;
        l.holderDeviceId = c->othersDevices().value(resource);
        l.unreachable = c->isUnreachable(resource);
    }
    const QString key = uuid + QLatin1Char('|') + resource;
    if (m_s->m_asks.contains(key)) {
        l.askOpen = true;
        l.askWaitMs = c->editWaitMs(resource);
        l.declined = m_s->m_declined.contains(key);
    }
    return l;
}

} // namespace collab
} // namespace qb

#include "Service.moc"
