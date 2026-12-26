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
        if (r.server && !r.legacy)
            l << r;
    return l;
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
    if (crypto::settingsOf(folderOf(folder)).isEncryptedFolder())
        return Refusal::Encrypted;
    RegistryEntry e;
    if (s.registry()->findByFolder(folderOf(folder), &e)) {
        const Authority *a = s.authority(e.uuid);
        if ((a ? a->host() : e.hostDeviceId) == serverId)
            return Refusal::OnServer;
        if (!s.isHosting(e.uuid))
            return Refusal::NotHost;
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
    case Refusal::Encrypted:
        return tr("This project is encrypted, so it cannot be put on a server: the device that hosts a project has to read it, and a server "
                  "has no key. The project stays as it is. You can share it between your devices, or remove its encryption and then put it on "
                  "the server.");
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
    RegistryEntry e;
    // (a server that may only read cannot host; one that has the role keeps it)
    if (!m_svc->registry()->find(uuid, &e) || e.access.value(serverId).toString() != QLatin1String("editor"))
        m_svc->setAccess(uuid, serverId, Role::Editor);
    const Authority *a = m_svc->authority(uuid);
    if (!a || !a->membership().isMember(serverId))
        return fail(tr("The server could not be entered in the list of this project's devices. Pair it with this device again."));
    if (a->membership().priorityIndex(serverId) != 0 && !m_svc->setPriority(uuid, {serverId}, &error))
        return fail(error);
    m_uuid = uuid;
    m_server = serverId;
    m_running = true;
    m_told = false;
    m_ticks = 0;
    m_away.start();
    m_timer.start();
    m_svc->fetchRemoteProjects(); // (the call: the server answers it and then looks what it was given)
    tell(Step::Calling);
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
    bool here = false;
    if (const HostSession *h = m_svc->hostSession(m_uuid))
        for (const HostSession::PeerSummary &p : h->joinedPeers())
            here = here || p.deviceId == m_server;
    if (!here) {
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
