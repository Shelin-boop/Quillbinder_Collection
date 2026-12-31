#include "core/collab/HandToServer.h"

#include "core/collab/Service.h"

#include <algorithm>

namespace qb {
namespace collab {

namespace {
constexpr int kTickMs = 100;
constexpr qint64 kAgainMs = 2000; // one that was given up is tried again after two seconds (a server that has to look at its files first: ClientSession::compareAll)
constexpr qint64 kReadyMs = 5000; // a server that is connected, but has not said that its copy is complete: waited for no longer than this (a first copy may take long)
constexpr qint64 kSendMs = 5000;  // what was written while the hosting moved goes to the new host: waited for no longer than this

QString nameOf(const Service &s, const QString &device)
{
    const QList<net::PeerRecord> peers = s.peers()->peers();
    for (const net::PeerRecord &r : peers)
        if (r.deviceId() == device) {
            for (const net::PeerRecord &p : peers) // (the server's other name, for encrypted projects)
                if (p.deviceId() == r.vaultOf)
                    return p.name;
            return r.name;
        }
    return QString();
}

bool isJoined(const Service &s, const QString &uuid, const QString &device)
{
    const HostSession *h = s.hostSession(uuid);
    const QList<HostSession::PeerSummary> joined = h ? h->joinedPeers() : QList<HostSession::PeerSummary>();
    return std::any_of(joined.begin(), joined.end(), [&](const HostSession::PeerSummary &p) { return p.deviceId == device; });
}

// This device still counts as the host, but the hosting is on its way to another one: a hand-over runs, or it is complete and the sessions follow one turn of the
// event loop later (Service::followNewHost). A signed one whose target is gone does not count: it goes on when the target comes back.
bool isLeaving(const Service &s, const QString &uuid)
{
    const Authority *a = s.authority(uuid);
    if (!a || !s.isHosting(uuid))
        return false;
    return a->handoverRunning() ? isJoined(s, uuid, a->record().hoTarget) : !a->isHost();
}
} // namespace

HandToServer::HandToServer(Service *service, QObject *parent) : QObject(parent), m_svc(service)
{
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &HandToServer::tick);
}

HandToServer::~HandToServer() { stop(); }

QString HandToServer::serverFor(const Service &s, const QString &uuid, QString *name, bool complete)
{
    const Authority *a = s.authority(uuid);
    if (!s.isRunning() || !s.peers() || !s.isHosting(uuid) || !a || !a->isHost())
        return QString();
    const QList<net::PeerRecord> peers = s.peers()->peers();
    for (const QString &d : a->membership().hostCandidates(s.identity()->deviceId()))
        if (std::any_of(peers.begin(), peers.end(), [&](const net::PeerRecord &r) { return r.deviceId() == d && r.server && !r.legacy; }) && (!complete || s.copyComplete(uuid, d))
            && isJoined(s, uuid, d)) {
            if (name)
                *name = nameOf(s, d);
            return d;
        }
    return QString();
}

QStringList HandToServer::projects(const Service &s)
{
    QStringList l;
    for (const QString &uuid : s.projectUuids())
        if (isLeaving(s, uuid) || !serverFor(s, uuid, nullptr, false).isEmpty())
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
    m_tried.clear();
    m_name.clear();
    for (const QString &uuid : uuids)
        if (m_name.isEmpty() && serverFor(*m_svc, uuid, &m_name, false).isEmpty())
            if (const Authority *a = m_svc->authority(uuid))
                m_name = nameOf(*m_svc, a->isHost() || a->handoverRunning() ? a->record().hoTarget : a->host());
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
    const qint64 now = m_since.elapsed();
    const QStringList uuids = m_left;
    bool open = false;
    for (const QString &uuid : uuids) {
        const Authority *a = m_svc->authority(uuid);
        if (!a) // (not shared any more)
            continue;
        if (isLeaving(*m_svc, uuid)) {
            open = true;
        } else if (m_svc->isHosting(uuid)) {
            open = open || (!serverFor(*m_svc, uuid, nullptr, false).isEmpty() && (m_tried.contains(uuid) || now < kReadyMs || !serverFor(*m_svc, uuid).isEmpty()));
            if (const QString server = serverFor(*m_svc, uuid); !server.isEmpty() && now - m_tried.value(uuid, -kAgainMs) >= kAgainMs) {
                m_tried.insert(uuid, now);
                m_svc->transferHosting(uuid, server);
            }
        } else if (const ClientSession *c = m_svc->clientSession(uuid); c && c->hasPending() && now < m_patienceMs && now - m_tried.value(uuid) < kSendMs) {
            open = true; // (written while the hosting moved)
        } else {
            m_left.removeAll(uuid);
            m_handed << uuid;
        }
    }
    if (!open || now >= m_patienceMs)
        end();
}

} // namespace collab
} // namespace qb
