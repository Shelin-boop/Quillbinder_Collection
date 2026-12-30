#include "core/collab/PutOnServer.h"

#include "core/Project.h"
#include "core/collab/Service.h"
#include "core/crypto/ProjectCrypto.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace qb {
namespace collab {

namespace {
constexpr int kTickMs = 500;
constexpr int kCallEvery = 20;    // ticks: the server is called again every ten seconds until it comes
constexpr int kHandOverEvery = 6; // ticks: a hand-over that could not begin, or was given up, is tried again after three seconds

QString folderOf(const QString &folder)
{
    const QString file = Project::resolveProjectFile(folder);
    return file.isEmpty() ? QString() : QFileInfo(file).absolutePath();
}
} // namespace

PutOnServer::PutOnServer(Service *service, QObject *parent) : QObject(parent), m_svc(service)
{
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &PutOnServer::tick);
}

PutOnServer::~PutOnServer() = default;

QList<net::PeerRecord> PutOnServer::servers(const net::PeerStore &peers)
{
    QList<net::PeerRecord> l;
    for (const net::PeerRecord &r : peers.peers())
        if (r.server && !r.legacy && r.vaultOf.isEmpty())
            l << r;
    return l;
}

QString PutOnServer::targetOf(const Service &s, const QString &folder, const QString &serverId)
{
    return crypto::settingsOf(folderOf(folder)).isEncryptedFolder() ? s.vaultOf(serverId).peer : serverId;
}

PutOnServer::Refusal PutOnServer::refusal(const Service &s, const QString &folder, const QString &serverId)
{
    if (!s.isRunning() || !s.peers())
        return Refusal::NotRunning;
    bool known = false;
    for (const net::PeerRecord &r : servers(*s.peers()))
        known = known || r.deviceId() == serverId;
    if (!known)
        return Refusal::NoServer;
    const QString file = Project::resolveProjectFile(folder);
    if (file.isEmpty() || !file.endsWith(QLatin1String(".qbx")))
        return Refusal::NotOwnFormat;
    const QString target = targetOf(s, folder, serverId);
    RegistryEntry e;
    if (s.registry()->findByFolder(folderOf(folder), &e)) {
        const Authority *a = s.authority(e.uuid);
        if (const QString host = a ? a->host() : e.hostDeviceId; !target.isEmpty() && host == target)
            return Refusal::OnServer;
        if (!s.isHosting(e.uuid))
            return Refusal::NotHost;
    }
    if (target != serverId) {
        if (target.isEmpty() || s.serverKeyOf(target).fingerprint.isEmpty())
            return Refusal::NoLocks;
        if (const Service::VaultInfo v = s.vaultOf(serverId); v.heard && !v.open)
            return Refusal::LocksClosed;
        // (0.113.0: every device of the server knows its second name, and a project without keys of its own is only for those that were ticked)
        if (!s.vaultOf(serverId).ticked && crypto::settingsOf(folderOf(folder)).keySet.isEmpty())
            return Refusal::NotTicked;
    }
    return Refusal::None;
}

QString PutOnServer::refusalText(Refusal r)
{
    switch (r) {
    case Refusal::None:
        return QString();
    case Refusal::NotRunning:
        return tr("Live Sync is not running.");
    case Refusal::NoServer:
        return tr("No Quillbinder server is paired with this device. Open the server's page in a browser, press Let a Device In there, and pair "
                  "this device with it (File > Options > Live Sync > Pair a Device...).");
    case Refusal::NotOwnFormat:
        return tr("Only projects in Quillbinder's own format can be put on a server.");
    case Refusal::NoLocks:
        return tr("This project is encrypted, and the server has no locks for encrypted projects yet, or has not told this device. Open the server's page in a "
                  "browser, and choose Set Up Locks... under Encrypted Projects (Quillbinder Server 0.112 or later).");
    case Refusal::LocksClosed:
        return tr("This project is encrypted, and the server's locks for encrypted projects are closed. The server's page says which lock is missing. Try again "
                  "when they are open.");
    case Refusal::NotTicked:
        return tr("This project was encrypted before every project had a key of its own, so the server hosts it only for the devices that are ticked in its locks, and this "
                  "one is not. Open the server's page in a browser, choose Change the Locks..., and tick it. Or give the project a key of its own: File > Options > Encryption, "
                  "Change Over...");
    case Refusal::NotHost:
        return tr("Another device hosts this project. Choose the command on that device, or have it hand the hosting over to this one first.");
    case Refusal::OnServer:
        return tr("This project is on the server already.");
    }
    return QString();
}

bool PutOnServer::start(const QString &folder, const QString &serverId, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (m_running)
        return fail(tr("A project is being put on the server already."));
    if (!m_svc)
        return fail(refusalText(Refusal::NotRunning));
    const Refusal r = refusal(*m_svc, folder, serverId);
    if (r != Refusal::None)
        return fail(refusalText(r));
    QString error;
    const QString uuid = m_svc->shareProject(folder, &error);
    if (uuid.isEmpty())
        return fail(error);
    const QString target = targetOf(*m_svc, folder, serverId);
    // (first the key, or the project would be the server's without one: what it comes for has to be encrypted to its key as a whole)
    if (target != serverId && !m_svc->setServerKey(uuid, m_svc->serverKeyOf(target), &error))
        return fail(error);
    RegistryEntry e;
    // (a server that may only read cannot host; one that has the role keeps it)
    if (!m_svc->registry()->find(uuid, &e) || e.access.value(target).toString() != QLatin1String("editor"))
        m_svc->setAccess(uuid, target, Role::Editor);
    const Authority *a = m_svc->authority(uuid);
    if (!a || !a->membership().isMember(target))
        return fail(tr("The server could not be entered in the list of this project's devices. Pair it with this device again."));
    if (a->membership().priorityIndex(target) != 0 && !m_svc->setPriority(uuid, {target}, &error))
        return fail(error);
    m_uuid = uuid;
    m_server = target;
    m_vaultOf = target != serverId ? serverId : QString();
    m_done = m_total = 0;
    m_running = true;
    m_told = false;
    m_ticks = 0;
    m_away.start();
    m_timer.start();
    m_svc->fetchRemoteProjects(); // (the call: the server answers it and then looks what it was given)
    tell(m_vaultOf.isEmpty() ? Step::Calling : Step::Encrypting);
    return true;
}

void PutOnServer::stopWatching()
{
    m_running = false;
    m_timer.stop();
}

void PutOnServer::tell(Step s)
{
    if (m_told && s == m_step)
        return;
    m_told = true;
    m_step = s;
    emit progress(s);
}

void PutOnServer::end(bool ok, const QString &code)
{
    stopWatching();
    emit finished(ok, code);
}

void PutOnServer::tick()
{
    ++m_ticks;
    if (!m_svc || !m_svc->isRunning())
        return end(false, QStringLiteral("STOPPED"));
    const Authority *a = m_svc->authority(m_uuid);
    if (!a)
        return end(false, QStringLiteral("ENDED"));
    if (a->host() == m_server && !a->isHost()) // (the hand-over is complete: the server said that it hosts)
        return end(true, QString());
    if (a->handoverRunning()) {
        tell(Step::HandingOver);
        return;
    }
    if (!m_vaultOf.isEmpty()) {
        const Service::Sealing s = m_svc->sealing(m_uuid);
        if (!s.servers.contains(m_server)) // (its access was taken away meanwhile)
            return end(false, QStringLiteral("ENDED"));
        if (!s.complete) {
            m_away.restart();
            if (s.done != m_done || s.total != m_total) {
                m_done = s.done;
                m_total = s.total;
                m_told = false;
            }
            tell(Step::Encrypting);
            return;
        }
        if (const Service::VaultInfo v = m_svc->vaultOf(m_vaultOf); v.heard && !v.open)
            return end(false, QStringLiteral("CLOSED"));
    }
    bool here = false;
    if (const HostSession *h = m_svc->hostSession(m_uuid))
        for (const HostSession::PeerSummary &p : h->joinedPeers())
            here = here || p.deviceId == m_server;
    if (!here) {
        tell(Step::Calling);
        if (m_ticks % kCallEvery == 0)
            m_svc->fetchRemoteProjects();
        if (m_away.elapsed() >= m_callMs)
            end(false, QStringLiteral("NO_ANSWER"));
        return;
    }
    m_away.restart();
    if (!m_svc->copyComplete(m_uuid, m_server)) {
        tell(Step::Copying);
        return;
    }
    if (m_ticks % kHandOverEvery == 0 && m_svc->transferHosting(m_uuid, m_server))
        tell(Step::HandingOver);
}

} // namespace collab
} // namespace qb
