#include "core/collab/HandToServer.h"

#include "core/collab/Service.h"

#include <algorithm>

namespace qb {
namespace collab {

namespace {
constexpr int kTickMs = 100;
constexpr int kAgainEvery = 20; // ticks: one that was given up is tried again after two seconds (a server that has to look at its files first: ClientSession::compareAll)
} // namespace

HandToServer::HandToServer(Service *service, QObject *parent) : QObject(parent), m_svc(service)
{
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &HandToServer::tick);
}

HandToServer::~HandToServer() { stop(); }

QString HandToServer::serverFor(const Service &s, const QString &uuid, QString *name) { return find(s, uuid, true, name); }

QString HandToServer::find(const Service &s, const QString &uuid, bool complete, QString *name)
{
    const Authority *a = s.authority(uuid);
    const HostSession *h = s.hostSession(uuid);
    if (!s.isRunning() || !s.peers() || !s.isHosting(uuid) || !a || !a->isHost() || !h)
        return QString();
    const QList<net::PeerRecord> peers = s.peers()->peers();
    const QList<HostSession::PeerSummary> joined = h->joinedPeers();
    for (const QString &d : a->membership().hostCandidates(s.identity()->deviceId()))
        for (const net::PeerRecord &r : peers) {
            if (r.deviceId() != d || !r.server || r.legacy || (complete && !s.copyComplete(uuid, d))
                || std::none_of(joined.begin(), joined.end(), [&](const HostSession::PeerSummary &p) { return p.deviceId == d; }))
                continue;
            if (name) {
                *name = r.name;
                for (const net::PeerRecord &p : peers) // (the server's other name, for encrypted projects)
                    if (p.deviceId() == r.vaultOf)
                        *name = p.name;
            }
            return d;
        }
    return QString();
}

QStringList HandToServer::projects(const Service &s)
{
    QStringList l;
    for (const QString &uuid : s.projectUuids())
        if (!serverFor(s, uuid).isEmpty())
            l << uuid;
    return l;
}

void HandToServer::start(const QStringList &uuids)
{
    if (m_running)
        return;
    m_running = true;
    m_left = uuids;
    m_handed.clear();
    m_to.clear();
    m_name.clear();
    m_ticks = 0;
    m_since.start();
    m_timer.start();
    QTimer::singleShot(0, this, &HandToServer::tick);
}

void HandToServer::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_timer.stop();
    if (m_svc)
        for (const QString &uuid : std::as_const(m_left))
            if (Authority *a = m_svc->authority(uuid); a && a->handoverRunning())
                a->abortHandover(QStringLiteral("the program goes on")); // (from the moment this device has signed there is no way back: Handover::abort does nothing then)
}

void HandToServer::end()
{
    stop();
    emit finished();
}

void HandToServer::tick()
{
    if (!m_running)
        return;
    if (!m_svc || !m_svc->isRunning())
        return end();
    const bool again = m_ticks++ % kAgainEvery == 0;
    const QStringList uuids = m_left;
    bool open = false;
    for (const QString &uuid : uuids) {
        const Authority *a = m_svc->authority(uuid);
        if (a && a->handoverRunning()) {
            open = true;
        } else if (a && a->isHost()) {
            open = open || !find(*m_svc, uuid, false, nullptr).isEmpty(); // (a server that looks at its files has no complete copy for a moment)
            QString name;
            if (const QString server = again ? serverFor(*m_svc, uuid, &name) : QString(); !server.isEmpty() && m_svc->transferHosting(uuid, server)) {
                m_to.insert(uuid, server);
                m_name = name;
            }
        } else if (a && m_to.contains(uuid) && a->host() == m_to.value(uuid)) { // (the hand-over is complete: the server said that it hosts)
            m_left.removeAll(uuid);
            m_handed << uuid;
        } // (else: not shared any more, or another device hosts it)
    }
    if (!open || m_since.elapsed() >= m_patienceMs)
        end();
}

} // namespace collab
} // namespace qb
