#include "core/collab/ClientSession.h"

#include "core/PathSafety.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/collab/ChangeUnits.h"
#include "core/collab/HostSession.h"
#include "core/collab/Meeting.h"
#include "core/collab/PathClass.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"

#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStorageInfo>
#include <QTimer>
#include <algorithm>

namespace qb {
namespace collab {

using namespace proto;

namespace {
QJsonObject object(std::initializer_list<std::pair<QString, QJsonValue>> l)
{
    QJsonObject o;
    for (const auto &p : l)
        o.insert(p.first, p.second);
    return o;
}
QString localDir(const QString &folder) { return folder + QStringLiteral("/livesync-local"); }
} // namespace

ClientSession::ClientSession(const Config &config, QObject *parent) : QObject(parent), m_cfg(config)
{
    m_cfg.folder = QDir::cleanPath(QDir(config.folder).absolutePath());
    // (while the device works by itself, the outbox belongs to the session of its windows: here only contents come and go)
    m_outbox = std::make_unique<Outbox>(localDir(m_cfg.folder) + (m_cfg.own ? QStringLiteral("/meeting") : QString()));
    m_versions = VersionStore(m_cfg.folder, m_cfg.deviceId);
    m_free = [this] {
        QDir().mkpath(m_cfg.folder);
        return QStorageInfo(m_cfg.folder).bytesAvailable();
    };
    if (m_cfg.clock)
        connect(m_cfg.clock, &Clock::ticked, this, &ClientSession::tick);
}

ClientSession::~ClientSession() { detach(); }

void ClientSession::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
    if (s == State::Ready && !m_waitingLocks.isEmpty())
        QTimer::singleShot(0, this, &ClientSession::askWaitingLocks);
}

void ClientSession::fail(const QString &code, const QString &why)
{
    m_failure = code + QLatin1String(": ") + why;
    setState(State::Failed);
    emit failedWith(code, why);
    if (m_link)
        m_link->close(code);
}

QString ClientSession::statePath() const
{
    return m_cfg.folder + (m_cfg.loopback ? QStringLiteral("/livesync-local/loopback.json") : QStringLiteral("/livesync-replica.json"));
}

bool ClientSession::open(QString *error)
{
    QDir().mkpath(m_cfg.folder);
    if (m_cfg.own)
        return true;
    QByteArray raw;
    const QString path = statePath();
    if (QFileInfo::exists(path)) {
        if (!vault::readFile(path, &raw)) {
            if (error)
                *error = QStringLiteral("the replica's state cannot be read");
            return false;
        }
        const QJsonObject o = QJsonDocument::fromJson(raw).object();
        if (o.isEmpty()) { // (0.115.0: damaged; before, it was taken for another project's)
            if (error)
                *error = QStringLiteral("the replica's state cannot be read");
            return false;
        }
        if (o.value(QStringLiteral("p")).toString() != m_cfg.uuid) {
            if (error)
                *error = QStringLiteral("the folder holds a copy of another project");
            return false;
        }
        m_epoch = qint64(o.value(QStringLiteral("epoch")).toDouble());
        m_seq = qint64(o.value(QStringLiteral("seq")).toDouble());
        m_ready = o.value(QStringLiteral("ready")).toBool();
        m_wasHosts = o.value(QStringLiteral("wasHosts")).toBool();
        m_olderHead = qint64(o.value(QStringLiteral("older")).toDouble(-1));
        m_setBacks = o.value(QStringLiteral("setBacks")).toArray();
        const QJsonObject r = o.value(QStringLiteral("revs")).toObject();
        for (auto it = r.constBegin(); it != r.constEnd(); ++it)
            m_revs.insert(it.key(), qint64(it.value().toDouble()));
        m_revsEpoch = qint64(o.value(QStringLiteral("revsEpoch")).toDouble(double(m_epoch)));
        if (!m_cfg.loopback) {
            m_versions.load(o.value(QStringLiteral("versions")).toObject(), m_cfg.usedSite);
            m_versioned = o.value(QStringLiteral("versioned")).toBool() && !m_versions.isLost();
            m_compare = Compare(qBound(0, o.value(QStringLiteral("compare")).toInt(), int(Compare::Unlike)));
        }
    }
    if (m_cfg.known && !m_cfg.loopback && m_ready) {
        // (a folder that knows less of the host than this device has had here was put back as a whole, with its own list of the versions)
        if (m_cfg.known->isNew())
            m_compare = Compare::First;
        else if (m_compare == Compare::No && (m_cfg.known->epoch() > m_epoch || (m_cfg.known->epoch() == m_epoch && m_cfg.known->seq() > m_seq)))
            m_compare = Compare::Changed;
    }
    m_outbox->blobs().dropStalePartials(0); // LIVESYNC-1: plain leftovers of an earlier version in a sealed folder go
    if (!m_outbox->load(error))
        return false;
    if (!m_cfg.loopback) {
        VersionSite site = m_versions.site();
        site.tick = qMax(site.tick, m_outbox->highestTick(site.name()));
        m_versions.setSite(site);
    }
    return true;
}

int ClientSession::pendingToDrafts(const QString &reason)
{
    int n = 0;
    const QList<OutboxEntry> list = m_outbox->pending();
    for (const OutboxEntry &e : list)
        if (m_outbox->toDraft(e.opId, reason)) {
            ++n;
            emit draftKept(e.opId, reason);
        }
    m_inFlight.clear();
    m_requestSent = false;
    return n;
}

bool ClientSession::saveReplicaState(bool ready, QString *error)
{
    QJsonObject r;
    for (auto it = m_revs.constBegin(); it != m_revs.constEnd(); ++it)
        r.insert(it.key(), double(it.value()));
    QJsonObject o = object({{QStringLiteral("p"), m_cfg.uuid},
                            {QStringLiteral("epoch"), double(m_epoch)},
                            {QStringLiteral("seq"), double(m_seq)},
                            {QStringLiteral("ready"), ready},
                            {QStringLiteral("revs"), r}});
    if (m_revsEpoch != 0 && m_revsEpoch != m_epoch) // (0.111.0: the revisions are still those that the host before counted)
        o.insert(QStringLiteral("revsEpoch"), double(m_revsEpoch));
    if (m_wasHosts)
        o.insert(QStringLiteral("wasHosts"), true);
    if (m_olderHead >= 0)
        o.insert(QStringLiteral("older"), double(m_olderHead));
    if (!m_setBacks.isEmpty())
        o.insert(QStringLiteral("setBacks"), m_setBacks);
    if (!m_cfg.loopback) {
        o.insert(QStringLiteral("versions"), m_versions.state());
        o.insert(QStringLiteral("versioned"), m_versioned);
        if (m_compare != Compare::No)
            o.insert(QStringLiteral("compare"), int(m_compare));
    }
    const QByteArray b = QJsonDocument(o).toJson(QJsonDocument::Compact);
    QDir().mkpath(QFileInfo(statePath()).absolutePath());
    if (!safesave::writeFile(statePath(), b, error))
        return false;
    m_ready = ready;
    if (m_cfg.known && !m_cfg.loopback && !m_cfg.known->isNew())
        m_cfg.known->stateIs(m_epoch, m_seq);
    return true;
}

// ---------------------------------------------------------------- 0.114.0: another program wrote into the folder (KnownFiles.h)

bool ClientSession::lookForStrangers(const QStringList &docs)
{
    // (a full copy that is on its way compares everything by itself, and what is compared at the next connection needs no look before)
    if (!m_cfg.known || m_cfg.known->isNew() || m_cfg.loopback || m_cfg.own || !m_ready || m_full || m_compare != Compare::No)
        return false;
    Manifest here;
    KnownFiles::Strangers found;
    if (!m_cfg.known->look(m_cfg.folder, localDir(m_cfg.folder) + QStringLiteral("/hashes.json"), docs, &here, &found) || (found.isEmpty() && found.aside.isEmpty()))
        return false;
    if (found.isEmpty()) {
        emit strangersFound(found);
        // What was moved aside was never a part of the project, as far as the list says. The host's list of files has the last word: a file that this device
        // did not note any more before the power failed comes back.
        m_compare = Compare::Changed;
        QString err;
        saveReplicaState(m_ready, &err);
        if (m_link && (m_state == State::Ready || m_state == State::Syncing))
            startFullSync();
        return false;
    }
    if (!takeStrangers(found, here))
        return false; // (nothing is changed: the next look finds them again)
    if (m_link && (m_state == State::Ready || m_state == State::Syncing))
        startFullSync();
    return true;
}

void ClientSession::compareAll()
{
    if (lookForStrangers() || !m_cfg.known || m_cfg.loopback || m_cfg.own || !m_ready || m_full || m_compare != Compare::No)
        return;
    m_compare = Compare::Unlike;
    QString err;
    if (!saveReplicaState(m_ready, &err)) {
        m_compare = Compare::No; // (the next try of a handover, a minute later, comes here again)
        return;
    }
    if (m_link && (m_state == State::Ready || m_state == State::Syncing))
        startFullSync();
}

// The versions of these files say from now on that they are not what the host sent; the host's list of files does the rest (onManifest).
bool ClientSession::takeStrangers(const KnownFiles::Strangers &found, const Manifest &here, const VersionMap &there)
{
    QString err;
    for (const QString &path : found.other) // (a question will show it. The copy is for the case that none can be asked: a device that only reads)
        if (KnownFiles::keep(m_cfg.folder, path).isEmpty())
            return false;
    if (m_versioned) {
        if (!m_versions.tidy(&err))
            return false;
        VersionStore marked = m_versions;
        QStringList other = KnownFiles::keysOf(found.other, m_cfg.folder, m_versions.all());
        other.removeIf([&](const QString &k) { return m_versions.all().vector(k).comparedTo(there.vector(k)) == VersionVector::Order::Older; });
        marked.setApart(KnownFiles::keysOf(found.older + found.gone, m_cfg.folder, m_versions.all()), other, m_cfg.deviceId, m_cfg.clock ? m_cfg.clock->wallMs() : 0);
        std::swap(m_versions, marked);
        const Compare before = std::exchange(m_compare, Compare::Changed);
        if (!saveReplicaState(m_ready, &err)) {
            m_versions = marked;
            m_compare = before;
            return false;
        }
        emit counted(m_versions.site());
    }
    m_cfg.known->take(found, here);
    emit strangersFound(found);
    return true;
}

// ---------------------------------------------------------------- the link

void ClientSession::attach(net::Link *link)
{
    detach();
    m_link = link;
    m_hub = new BlobHub(link, &m_outbox->blobs(), link);
    m_hub->setFreeSpaceProbe([this] { return m_free(); });
    m_conns << connect(link, &net::Link::frameReceived, this, [this](const net::Frame &f) { onFrame(f); });
    m_conns << connect(link, &net::Link::closed, this, [this](const QString &) { detach(); });
    m_conns << connect(m_hub, &BlobHub::received, this, &ClientSession::onBlobReceived);
    m_conns << connect(m_hub, &BlobHub::failed, this, &ClientSession::onBlobFailed);
    m_conns << connect(m_hub, &BlobHub::idle, this, [this] {
        if (m_meeting)
            m_meeting->sent();
        if (!m_asideRequest.isEmpty() && m_state == State::Ready && !m_requestSent) {
            m_requestSent = true;
            send(m_asideRequest);
        } else if (!m_inFlight.isEmpty() && m_state == State::Ready) {
            if (const OutboxEntry *e = m_outbox->find(m_inFlight))
                if (!m_requestSent) {
                    m_requestSent = true;
                    sendRequest(*e);
                }
        }
    });
    setState(State::Connecting);
    m_lastHb = m_cfg.clock ? m_cfg.clock->now() : 0;
    m_silence.start(m_lastHb);
    m_silentSince = -1;
    send(make(QLatin1String(T::HELLO), m_cfg.uuid,
              object({{QStringLiteral("protoMin"), kProtocol},
                      {QStringLiteral("protoMax"), kProtocol},
                      {QStringLiteral("name"), m_cfg.deviceName},
                      {QStringLiteral("session"), m_cfg.session},
                      {QStringLiteral("caps"), QJsonArray{QStringLiteral("live"), QLatin1String(kCapServerKeys), QLatin1String(kCapProjectKeys)}}}))); // (0.105.0, item 250; 0.112.0; 0.113.0)
}

void ClientSession::leaveLine()
{
    m_epoch = m_revsEpoch = qMax<qint64>(0, m_epoch - 1);
    m_confirmed.clear();
    saveReplicaState(m_ready); // (should it fail, the versions still say what is newer)
}

void ClientSession::detach()
{
    const bool had = !m_conns.isEmpty() || m_link || m_hub;
    if (!had && (m_state == State::Idle || m_state == State::Offline || m_state == State::Failed))
        return;
    for (const QMetaObject::Connection &c : m_conns)
        disconnect(c);
    m_conns.clear();
    if (m_hub)
        m_hub->deleteLater();
    m_hub = nullptr;
    m_link = nullptr;
    m_inFlight.clear();
    m_requestSent = false;
    m_inFlightBlobs.clear();
    m_toFetch.clear();
    m_applying = false;
    m_resyncAsked = false;
    m_full = false;
    m_manifestHere = false;
    m_needsKey = false;
    const QList<Grant> notUsed = std::exchange(m_grants, QList<Grant>());
    m_pages.clear();
    m_confirmed.clear(); // (asked again when the link is back)
    m_asideRequest = QJsonObject(); // (worked out anew then)
    m_asideSeq = m_asideLookAt = 0;
    if (!m_cfg.own) { // (what a meeting asks for it works out anew)
        for (const QStringList &l : std::as_const(m_lockReqs))
            for (const QString &r : l)
                if (!m_waitingLocks.contains(r))
                    m_waitingLocks << r; // (its answer does not come any more: asked again when the link is back)
        for (const Grant &g : notUsed) // (granted, but the window was not told yet: the copy was still behind the host)
            if (!m_waitingLocks.contains(g.token.resource))
                m_waitingLocks << g.token.resource;
    }
    m_lockReqs.clear();
    endMeeting();
    if (m_state != State::Failed)
        setState(State::Offline);
}

void ClientSession::send(const QJsonObject &m)
{
    if (m_link && m_link->state() == net::Link::State::Ready)
        m_link->sendJson(m);
}

bool ClientSession::sendMessage(const QJsonObject &m)
{
    if (!m_link || m_state == State::Offline)
        return false;
    send(m);
    return true;
}

void ClientSession::onFrame(const net::Frame &f)
{
    if (m_cfg.clock)
        m_silence.heard(m_cfg.clock->now());
    if (f.kind == net::Frame::Data) {
        if (m_hub)
            m_hub->handleData(f);
        return;
    }
    bool ok = false;
    const QJsonObject m = f.object(&ok);
    QString code, why;
    if (!ok || !validate(m, &code, &why)) {
        fail(ok ? code : QStringLiteral("BAD_FRAME"), ok ? why : QStringLiteral("not a message"));
        return;
    }
    onMessage(m);
}

void ClientSession::onMessage(const QJsonObject &m)
{
    const QString t = m.value(QStringLiteral("t")).toString();
    if (is(t, T::WELCOME))
        onWelcome(m);
    else if (is(t, T::JOINED))
        onJoined(m);
    else if (is(t, T::MANIFEST))
        onManifest(m);
    else if (is(t, T::COMMIT_EVENT))
        onEvent(m);
    else if (is(t, T::COMMIT_RESULT))
        onResult(m);
    else if (is(t, T::LOCK_TABLE))
        onLockTable(m);
    else if (is(t, T::ERROR))
        onError(m);
    else if (is(t, T::BLOB_PUT) || is(t, T::BLOB_DONE)) {
        if (m_hub)
            m_hub->handleMessage(m);
    } else if (is(t, T::LOCK_GRANTED)) {
        const Token tk = tokenFromJson(m);
        // (0.111.0) what is answered is not waited for any more: an answered request stayed in the list, and after the next connection the
        // device asked again for every document it had written in since the last one
        if (const auto asked = m_lockReqs.find(m.value(QStringLiteral("re")).toString()); asked != m_lockReqs.end())
            if (asked->removeAll(tk.resource); asked->isEmpty())
                m_lockReqs.erase(asked);
        if (tk.valid() && m_cfg.own) { // (0.111.0: a document that is being written in here goes on being so when the copy is the host's)
            m_held.insert(tk.resource, tk);
            emit lockGranted(tk.resource);
        } else if (tk.valid()) {
            m_grants.removeIf([&](const Grant &g) { return g.token.resource == tk.resource; });
            m_grants << Grant{tk, m_head};
            takeGrants();
        }
    } else if (is(t, T::LOCK_DENIED)) {
        const QString r = m.value(QStringLiteral("resource")).toString();
        m_lockReqs.remove(m.value(QStringLiteral("re")).toString()); // (all of a request or none)
        if (m_held.contains(r) && m.value(QStringLiteral("reason")).toString() == QLatin1String("BASE_MISMATCH"))
            dropHeldFor(r, QStringLiteral("lost"));
        emit lockDenied(r, m.value(QStringLiteral("holder")).toString(), m.value(QStringLiteral("reason")).toString());
    } else if (is(t, T::LOCK_REVOKED)) {
        dropHeldFor(m.value(QStringLiteral("resource")).toString(), m.value(QStringLiteral("reason")).toString());
    } else if (is(t, T::EDIT_ASKED)) {
        emit editAsked(m.value(QStringLiteral("resource")).toString(), m.value(QStringLiteral("askerName")).toString(),
                       qint64(m.value(QStringLiteral("waitMs")).toDouble()));
    } else if (is(t, T::EDIT_ENDED)) {
        emit editEnded(m.value(QStringLiteral("resource")).toString(), m.value(QStringLiteral("asker")).toString());
    } else if (is(t, T::EDIT_STATUS)) {
        const QString r = m.value(QStringLiteral("resource")).toString();
        const qint64 wait = qint64(m.value(QStringLiteral("waitMs")).toDouble());
        const bool may = m.value(QStringLiteral("mayForce")).toBool();
        m_waitUntil.insert(r, (m_cfg.clock ? m_cfg.clock->now() : 0) + wait);
        emit editStatus(r, m.value(QStringLiteral("declined")).toBool(), wait, may, m.value(QStringLiteral("holder")).toString());
    } else if (is(t, T::BYE)) {
        detach();
    } else if (!is(t, T::HB)) {
        if (!(m_extension && m_extension(m)))
            ; // not for us: ignored
    }
}

void ClientSession::onWelcome(const QJsonObject &m)
{
    m_hostCaps.clear();
    for (const QJsonValue &v : m.value(QStringLiteral("caps")).toArray())
        m_hostCaps << v.toString();
    setState(State::Joining);
    joinAgain();
}

bool ClientSession::joinAgain()
{
    if (m_state != State::Joining)
        return false;
    m_needsKey = false;
    // (0.111.0: how far the host had counted its versions as far as is known here, so that it learns of it when its folder was put back)
    QJsonObject counts;
    const QMap<QString, qint64> known = (m_cfg.own ? m_cfg.own->versions() : m_versions).all().counts();
    for (auto it = known.constBegin(); it != known.constEnd(); ++it)
        counts.insert(it.key(), double(it.value()));
    const QJsonObject join = make(QLatin1String(T::JOIN), m_cfg.uuid, object({{QStringLiteral("epoch"), double(m_epoch)}, {QStringLiteral("seq"), double(m_seq)}, {QStringLiteral("counts"), counts},
                                                              {QStringLiteral("keys"), m_cfg.keysHere ? m_cfg.keysHere() : QJsonObject()}}));
    m_joinRe = join.value(QStringLiteral("id")).toString();
    send(join);
    return true;
}

void ClientSession::onJoined(const QJsonObject &m)
{
    m_needsKey = false;
    m_role = m.value(QStringLiteral("role")).toString();
    if (const QJsonObject keys = m.value(QStringLiteral("keys")).toObject(); !keys.isEmpty() && m_cfg.takeKeys)
        m_cfg.takeKeys(keys);
    m_haveTold = -1;
    m_events.clear(); // (0.111.0: what an earlier connection left; the host tells all of it again)
    m_head = qint64(m.value(QStringLiteral("head")).toDouble());
    const qint64 epoch = qint64(m.value(QStringLiteral("epoch")).toDouble());
    bool epochDiffers = false;
    if (m_epoch != 0 && epoch != m_epoch) {
        emit epochChanged(m_epoch, epoch);
        epochDiffers = true;
    }
    m_epoch = epoch;
    emit joinedInfo(m.value(QStringLiteral("membership")).toObject(), m.value(QStringLiteral("proofs")).toArray());
    // the locks: ours are taken as they are (the host kept them), those missing are asked for again where nothing changed
    const QJsonArray table = m.value(QStringLiteral("locks")).toArray();
    QSet<QString> mine;
    m_others.clear();
    for (const QJsonValue &v : table) {
        const QJsonObject o = v.toObject();
        const QString r = o.value(QStringLiteral("resource")).toString();
        if (o.value(QStringLiteral("device")).toString() == m_cfg.deviceId && o.value(QStringLiteral("session")).toString() == m_cfg.session) {
            Token tk = tokenFromJson(o);
            m_held.insert(r, tk);
            mine.insert(r);
        } else {
            m_others.insert(r, Other{o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("device")).toString(),
                                     o.value(QStringLiteral("session")).toString(), o.value(QStringLiteral("unreachable")).toBool()});
        }
    }
    QStringList again, needed;
    for (const OutboxEntry &e : m_outbox->pending())
        needed << resourcesOfUnits(e.units);
    for (auto it = m_held.begin(); it != m_held.end();) {
        if (mine.contains(it.key()))
            ++it;
        else {
            // (0.114.0: one that is given up is not asked for again, unless the outbox needs it. The grant came after the release otherwise, and this device
            // took a lock for its own that the host had freed)
            if (!m_releasing.contains(it.key()) || needed.contains(it.key()))
                again << it.key();
            else
                m_releasing.removeAll(it.key());
            it = m_held.erase(it);
        }
    }
    for (qsizetype from = 0; from < again.size(); from += proto::kMaxLocksPerRequest) { // (the host refuses a request for more)
        const QStringList part = again.mid(from, proto::kMaxLocksPerRequest);
        QJsonObject bases;
        for (const QString &r : part)
            bases.insert(r, double(m_revs.value(r)));
        send(make(QLatin1String(T::LOCK_REQUEST), m_cfg.uuid, object({{QStringLiteral("resources"), QJsonArray::fromStringList(part)}, {QStringLiteral("bases"), bases}})));
    }
    emit locksChanged();
    setState(State::Syncing);
    m_siteThere = m.value(QStringLiteral("site")).toObject(); // (0.111.0)
    if (m_cfg.own) {
        startFullSync();
        return;
    }
    if (!m_cfg.loopback) {
        // the host has seen a higher count of this device than this device knows: its folder was put back
        const QJsonObject yours = m.value(QStringLiteral("yours")).toObject();
        VersionSite site = m_versions.site();
        for (auto it = yours.constBegin(); it != yours.constEnd(); ++it) {
            const int run = it.key().section(QLatin1Char('.'), 1).toInt();
            if (it.key().startsWith(site.device + QLatin1Char('.')) && (run > site.run || (run == site.run && qint64(it.value().toDouble()) > site.tick)))
                site = VersionSite{site.device, run + 1, 0};
        }
        m_versions.setSite(site);
        if (hostWasPutBack()) {
            stopForMeeting(true);
            return;
        }
    }
    // (item 176, 0.102.0) a host whose state is older than this copy (its folder was set back, by a backup or a sync program): its next
    // changes would be taken for old ones here and passed over, so the copy is made again from what the host has
    qint64 older = !epochDiffers && m_head < m_seq ? m_head : -1;
    // (0.111.0) ... also when the host has counted on since then, or was set back in a later epoch than this copy is from
    const QJsonArray setBacks = m.value(QStringLiteral("setBacks")).toArray();
    const bool moreSetBacks = setBacks != m_setBacks;
    m_setBacks = setBacks;
    for (const QJsonValue &v : setBacks) {
        const QJsonArray a = v.toArray();
        const qint64 at = qint64(a.at(0).toDouble()), used = qint64(a.at(1).toDouble()), usedEpoch = qint64(a.at(2).toDouble());
        if (older < 0 && at < m_seq && (usedEpoch == m_revsEpoch ? m_seq <= used : usedEpoch > m_revsEpoch))
            older = at;
    }
    if (!m_ready || epochDiffers || older >= 0 || m_compare != Compare::No || (!m_versioned && !m_cfg.loopback)) { // (0.111.0: a copy of before the versions)
        if ((m_ready || m_wasHosts) && older >= 0 && !m_cfg.loopback && m_olderHead < 0 && !m_versioned) {
            m_olderHead = older;
            QString err;
            if (!saveReplicaState(m_ready, &err)) { // (so that it is known after a restart, too)
                m_olderHead = -1;
                fail(QStringLiteral("STORAGE_FAILED"), err);
                return;
            }
        }
        startFullSync();
        return;
    }
    if (moreSetBacks)
        saveReplicaState(m_ready); // (should it fail, the next change that is taken in writes it)
    if (m_head > m_seq) {
        if (!m_events.contains(m_seq + 1) && !m_resyncAsked) {
            m_resyncAsked = true;
            send(make(QLatin1String(T::RESYNC), m_cfg.uuid, object({{QStringLiteral("fromSeq"), double(m_seq + 1)}})));
        }
        processEvents();
        return;
    }
    processEvents();
    checkSyncDone();
}

void ClientSession::onError(const QJsonObject &m)
{
    const QString code = m.value(QStringLiteral("code")).toString();
    const QString re = m.value(QStringLiteral("re")).toString();
    if (m_hub)
        m_hub->requestFailed(re, code);
    // the host does not take this device into the project (yet): the session stops; the service tries again later
    if (code == QLatin1String("NO_ACCESS") || code == QLatin1String("UNKNOWN_PROJECT") || code == QLatin1String("UNSUPPORTED_VERSION")) {
        fail(code, m.value(QStringLiteral("msg")).toString()); // (under "text" until 0.112, where no host put it)
        return;
    }
    if (code == QLatin1String("NEEDS_KEY")) {
        // (what the host says of an earlier JOIN is out of date: this device was let in meanwhile and has asked again. Taken for the answer, it left the
        // copy read-only for as long as the connection lasted)
        if (m_state == State::Joining && re == m_joinRe) {
            m_needsKey = true;
            emit keyNeeded(m.value(QStringLiteral("keys")).toObject());
        }
        return;
    }
    if (m_lockReqs.contains(re)) {
        for (const QString &r : m_lockReqs.take(re))
            emit lockDenied(r, QString(), code);
        return;
    }
    if (code == QLatin1String("GAP")) {
        m_resyncAsked = false;
        startFullSync();
        return;
    }
    if (code == QLatin1String("DUPLICATE"))
        return;
    if (!m_inFlight.isEmpty() && (code == QLatin1String("NO_SPACE") || code == QLatin1String("HOST_BUSY") || code == QLatin1String("TOO_BIG")
                                  || code == QLatin1String("STORAGE_FAILED"))) {
        const QString op = m_inFlight;
        m_inFlight.clear();
        m_requestSent = false;
        // (0.111.0) the host has no space for the content, so it answers the request that is on its way with BLOB_MISSING: that is no fault
        // of the content. Before, it was counted as one, and after twenty seconds the change became a recovery draft and was not sent again.
        m_blobRetries.remove(op);
        m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 5000;
        hostCannotSave(code);
        emit problem(op, code);
    }
}

// ---------------------------------------------------------------- the full copy

void ClientSession::startFullSync()
{
    if (!m_link)
        return;
    m_full = true;
    m_manifestHere = false;
    m_versionsThere = VersionMap();
    ++m_fullSyncs;
    m_pages.clear();
    m_toFetch.clear();
    m_inFlightBlobs.clear();
    m_applying = false;
    m_events.clear(); // (events that come now are buffered again)
    setState(State::Syncing);
    const QJsonObject req = make(QLatin1String(T::MANIFEST_GET), m_cfg.uuid);
    m_manifestRe = req.value(QStringLiteral("id")).toString();
    send(req);
}

void ClientSession::onManifest(const QJsonObject &m)
{
    if (!m_full || m.value(QStringLiteral("re")).toString() != m_manifestRe)
        return;
    Manifest part;
    QString why;
    if (!Manifest::fromJson(m.value(QStringLiteral("manifest")).toObject(), &part, &why)) {
        fail(QStringLiteral("BAD_OP"), why);
        return;
    }
    const int page = m.value(QStringLiteral("page")).toInt();
    m_pagesExpected = m.value(QStringLiteral("pages")).toInt(1);
    m_pages.insert(page, part);
    m_versionsThere.take(m.value(QStringLiteral("versions")).toObject());
    if (m_pages.size() < m_pagesExpected)
        return;
    Manifest all = m_pages.value(0);
    for (auto it = m_pages.constBegin(); it != m_pages.constEnd(); ++it) {
        if (it.key() == 0)
            continue;
        if (it->seq != all.seq) { // the host moved on between two pages: ask again
            startFullSync();
            return;
        }
        all.entries << it->entries;
    }
    std::sort(all.entries.begin(), all.entries.end(), [](const ManifestEntry &a, const ManifestEntry &b) { return a.path < b.path; });
    QStringList paths;
    for (const ManifestEntry &e : all.entries)
        paths << e.path;
    if (!caseCollisions(paths).isEmpty() || all.entries.size() > kManifestMaxEntries) {
        fail(QStringLiteral("BAD_PATH"), QStringLiteral("the manifest is not acceptable"));
        return;
    }
    if (m_cfg.own) {
        m_full = false;
        meet(all);
        return;
    }
    if (m_versioned) {
        const VersionMap &here = m_versions.all();
        const QStringList keys = here.keys();
        if (std::any_of(keys.begin(), keys.end(), [&](const QString &k) { return !m_versionsThere.vector(k).holds(here.vector(k)); })) {
            stopForMeeting(false);
            return;
        }
    }
    m_target = all;
    m_manifestHere = true;
    if (m_target.epoch != m_epoch && m_epoch != 0)
        emit epochChanged(m_epoch, m_target.epoch);
    m_epoch = m_target.epoch;
    if (m_cfg.loopback) { // the files are the host's own: nothing to compare or fetch
        m_plan = ManifestDiff();
        pumpDownloads();
        return;
    }
    Manifest local;
    QString err;
    const QString hashes = localDir(m_cfg.folder) + QStringLiteral("/hashes.json");
    KnownFiles::Strangers found;
    KnownFiles *known = m_ready ? m_cfg.known : nullptr;
    const bool first = known && known->isNew(), unlike = known && !first && m_compare == Compare::Unlike;
    if (!(known && !first ? known->look(m_cfg.folder, hashes, {}, &local, &found) : Manifest::scan(m_cfg.folder, hashes, {}, &local, &err))) {
        fail(QStringLiteral("STORAGE_FAILED"), err.isEmpty() ? QStringLiteral("the copy's files cannot be read now") : err);
        return;
    }
    m_plan = compare(m_target, local);
    if (known && m_versioned) {
        // 0.114.0: what another program put into this folder, and the host does not have, is a question and never just replaced
        const VersionMap &here = m_versions.all();
        const auto isKeys = [](const QString &p) { return p == crypto::markerName() || crypto::projectkeys::isKeyFile(p); };
        if (first && std::none_of(m_plan.fetch.begin(), m_plan.fetch.end(), isKeys)) { // (with other keys every file is another one, and has the same content)
            for (const QString &path : std::as_const(m_plan.fetch)) {
                const PathInfo info = classify(path);
                const VersionVector v = here.vector(fileKey(path));
                if (local.find(path) && info.kind != PathKind::Index && info.capturable() && KnownFiles::counts(path) && !v.isEmpty()
                    && v.comparedTo(m_versionsThere.vector(fileKey(path))) == VersionVector::Order::Equal)
                    found.other << path;
            }
            for (const QString &path : std::as_const(m_plan.remove)) // (a file that no version was ever counted for)
                if (classify(path).capturable() && KnownFiles::counts(path) && !here.has(fileKey(path)) && KnownFiles::keep(m_cfg.folder, path).isEmpty()) {
                    fail(QStringLiteral("STORAGE_FAILED"), QStringLiteral("a file that another program wrote could not be kept"));
                    return;
                }
        } else if (unlike) {
            // 0.115.0: the versions say that the two have the same, and they do not: another program wrote into the host's folder before the host had a list of
            // its files. Nobody can say which one is newer, so both are kept: a question for a text, and what only this copy has stays
            const bool otherKeys = std::any_of(m_plan.fetch.begin(), m_plan.fetch.end(), isKeys);
            for (const QStringList *l : {&m_plan.fetch, &m_plan.remove})
                for (const QString &path : *l) {
                    const PathInfo info = classify(path);
                    const VersionVector v = here.vector(fileKey(path));
                    if (!local.find(path) || !info.capturable() || !KnownFiles::counts(path) || found.other.contains(path)
                        || (info.kind != PathKind::Index && !v.isEmpty() && v.comparedTo(m_versionsThere.vector(fileKey(path))) != VersionVector::Order::Equal))
                        continue;
                    if (!otherKeys)
                        found.other << path;
                    else if (KnownFiles::keep(m_cfg.folder, path).isEmpty()) { // (with other keys every file is another one: a copy is enough)
                        fail(QStringLiteral("STORAGE_FAILED"), QStringLiteral("a file that another program wrote could not be kept"));
                        return;
                    }
                }
        } else if (!first) {
            const QSet<QString> differ(m_plan.fetch.begin(), m_plan.fetch.end()), more(m_plan.remove.begin(), m_plan.remove.end());
            found.other.removeIf([&](const QString &p) { return (!differ.contains(p) && !more.contains(p)) || !classify(p).capturable(); });
        }
        found.older.clear(); // (these are replaced now; nothing of them is lost)
        found.gone.clear();
        if (!found.other.isEmpty()) {
            if (first)
                known->follow(local);
            if (!takeStrangers(found, local, unlike ? m_versionsThere : VersionMap())) {
                fail(QStringLiteral("STORAGE_FAILED"), QStringLiteral("a file that another program wrote could not be kept"));
                return;
            }
            stopForMeeting(false);
            return;
        }
        if (!found.aside.isEmpty())
            emit strangersFound(found);
    }
    QSet<QString> seen;
    for (const QString &path : m_plan.fetch) {
        const QString h = m_target.find(path)->sha256;
        if (!m_outbox->blobs().has(h) && !seen.contains(h)) {
            seen.insert(h);
            m_toFetch << h;
        }
    }
    pumpDownloads();
}

void ClientSession::pumpDownloads()
{
    // (0.111.0: a content that was on its way already and arrives before the list of the copy is no reason to go on: the copy counted as
    // complete then, with the list of the copy before, and the device stayed "being brought up to date")
    if (!m_full || !m_manifestHere || !m_hub)
        return;
    while (m_inFlightBlobs.size() < 4 && !m_toFetch.isEmpty()) {
        const QString h = m_toFetch.takeFirst();
        if (m_outbox->blobs().has(h))
            continue;
        m_inFlightBlobs.insert(h);
        m_hub->request(h);
    }
    if (m_toFetch.isEmpty() && m_inFlightBlobs.isEmpty())
        placeFullSync();
}

// ---------------------------------------------------------------- 0.111.0: this device has something that the host does not have

bool ClientSession::hostWasPutBack() const
{
    if (!m_versioned || m_siteThere.isEmpty())
        return false;
    const QString name = m_siteThere.value(QStringLiteral("device")).toString();
    const VersionSite site = VersionSite::fromJson(m_siteThere, name);
    return m_versions.all().highest(site.name()) > site.tick || m_versions.all().highestRun(site.device) > site.run;
}

void ClientSession::stopForMeeting(bool inDoubt)
{
    net::Link *link = m_link;
    detach();
    if (link)
        link->close();
    emit apart(inDoubt);
}

void ClientSession::meet(const Manifest &there)
{
    Meeting::Config c;
    c.own = m_cfg.own;
    c.uuid = m_cfg.uuid;
    c.deviceId = m_cfg.deviceId;
    c.clock = m_cfg.clock;
    c.store = &m_outbox->blobs();
    c.send = [this](const QJsonObject &m) { send(m); };
    c.upload = [this](const QStringList &hashes) {
        if (m_hub)
            m_hub->sendAll(hashes);
        return m_hub && (m_hub->sendingCount() > 0 || (m_meeting && m_meeting->requestIsOut()));
    };
    c.fetch = [this](const QString &hash) { return m_hub ? m_hub->request(hash) : QString(); };
    c.nameOf = m_cfg.nameOf;
    c.backupMade = m_cfg.backupMade;
    endMeeting();
    m_meeting = std::make_unique<Meeting>(c);
    Meeting *m = m_meeting.get();
    m_epoch = there.epoch;
    connect(m, &Meeting::finished, this, &ClientSession::metUp);
    connect(m, &Meeting::needsList, this, [this] { startFullSync(); }, Qt::QueuedConnection);
    connect(m, &Meeting::told, this, &ClientSession::meetingTold);
    connect(m, &Meeting::failed, this, &ClientSession::meetingFailed);
    connect(m_cfg.own, &HostSession::committed, m, [m] { m->step(); }, Qt::QueuedConnection);
    tellOthersWriting();
    m->begin(there, m_versionsThere, VersionSite::fromJson(m_siteThere, m_siteThere.value(QStringLiteral("device")).toString()));
}

void ClientSession::endMeeting()
{
    if (!m_meeting)
        return;
    m_meeting->stop(); // (a step of it may be on its way, and the own session may be gone before it comes)
    m_meeting.release()->deleteLater(); // (it may be the one that called)
}

void ClientSession::tellOthersWriting()
{
    if (!m_meeting)
        return;
    QSet<QString> docs;
    for (auto it = m_others.constBegin(); it != m_others.constEnd(); ++it)
        if (it.key().contains(QLatin1Char(':')))
            docs.insert(it.key().section(QLatin1Char(':'), 1));
    m_meeting->setOthersWriting(docs);
}

bool ClientSession::becomeCopy(Became *out, QString *error)
{
    if (!m_meeting || !m_meeting->isDone() || !m_meeting->isCurrent())
        return false;
    HostSession *own = m_cfg.own;
    const Manifest there = m_meeting->there();
    const ManifestDiff diff = m_meeting->difference();
    // what is another one now, for the windows
    QByteArray indexHere, indexThere;
    for (const QStringList *paths : {&diff.fetch, &diff.remove})
        for (const QString &path : *paths) {
            const PathInfo info = classify(path);
            QByteArray a, b;
            const bool here = own->fileHere(path) && vault::readFile(m_cfg.folder + QLatin1Char('/') + path, &a);
            const bool now = there.find(path) && m_meeting->reads(path, &b);
            if (info.kind == PathKind::Index) {
                indexHere = a;
                indexThere = b;
                continue;
            }
            if (here && now && a == b) // (an encrypted project: the same content in another file)
                continue;
            out->paths << path;
            for (const QString &r : resourcesOfPath(path))
                out->before.insert(r, kNotRead);
        }
    if (!indexThere.isEmpty() && indexThere != indexHere) {
        QString why;
        out->ops = diffIndex(indexHere, indexThere, &why);
        for (const Op &op : std::as_const(out->ops))
            for (const QString &r : resourcesOfOp(op))
                out->before.insert(r, kNotRead);
    }
    QJsonArray files;
    for (const QString &path : diff.fetch)
        files.append(object({{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("put")}, {QStringLiteral("hash"), there.find(path)->sha256}}));
    for (const QString &path : diff.remove)
        files.append(object({{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}}));
    if (!placeFiles(files, error))
        return false;
    if (m_cfg.known)
        m_cfg.known->follow(there);
    m_compare = Compare::No;
    m_versions = own->versions();
    if (!m_versions.replaceAll(m_meeting->versions(), error))
        return false; // (the files are the host's already: the next meeting finds nothing new here)
    m_versioned = true;
    m_target = there;
    m_seq = there.seq;
    m_revs = there.revs;
    m_epoch = m_revsEpoch = there.epoch;
    m_head = qMax(m_head, m_seq);
    return saveReplicaState(true, error);
}

void ClientSession::meetAgain()
{
    if (m_meeting)
        m_meeting->step();
}

QList<OutboxEntry> ClientSession::waitingChanges()
{
    QList<OutboxEntry> list = m_outbox->pending();
    for (OutboxEntry &e : list)
        e.units = rebased(e.units);
    return list;
}

void ClientSession::followEpoch(qint64 epoch)
{
    m_epoch = m_revsEpoch = epoch;
    saveReplicaState(m_ready);
}

void ClientSession::takeHostsState()
{
    m_versioned = false;
    saveReplicaState(m_ready);
}

void ClientSession::goOnAsCopy(const QList<OutboxEntry> &waiting, const Became &became)
{
    endMeeting();
    m_cfg.own = nullptr;
    QDir(localDir(m_cfg.folder) + QStringLiteral("/meeting")).removeRecursively();
    m_outbox = std::make_unique<Outbox>(localDir(m_cfg.folder));
    m_outbox->load();
    if (m_hub)
        m_hub->setStore(&m_outbox->blobs());
    for (const OutboxEntry &e : waiting) {
        QJsonArray units;
        for (const QJsonValue &v : e.units) {
            Unit u;
            if (!v.isObject() || !fromJson(v.toObject(), &u)) {
                units.append(v);
                continue;
            }
            for (auto it = u.bases.begin(); it != u.bases.end(); ++it) // (the numbers of the own session say nothing to the host)
                it.value() = it.value() == kNotRead || became.before.contains(it.key()) ? kNotRead : m_revs.value(it.key());
            units.append(toJson(u));
        }
        if (units != e.units)
            m_outbox->updateUnits(e.opId, units);
    }
    m_events.clear();
    setState(State::Syncing);
    checkSyncDone();
}

void ClientSession::onBlobReceived(const QString &hash)
{
    m_inFlightBlobs.remove(hash);
    if (m_meeting) {
        m_meeting->received(hash);
        return;
    }
    if (m_full)
        pumpDownloads();
    else if (m_applying && !m_events.isEmpty())
        applyEvents();
}

void ClientSession::onBlobFailed(const QString &hash, const QString &code)
{
    m_inFlightBlobs.remove(hash);
    if (m_meeting) {
        m_meeting->failedToFetch(hash, code);
        return;
    }
    if (m_full) {
        if (++m_fullTries <= 3)
            startFullSync();
        else
            fail(code, QStringLiteral("a file of the host could not be fetched"));
    } else if (m_applying) {
        // The host no longer has that content: a newer commit has changed the file again. So the commits are told once more, with the files
        // as they are now. (Before, the whole copy was made again, after every second save when much was saved at once.)
        if (code != QLatin1String("STORAGE_FAILED") && code != QLatin1String("NO_SPACE")) {
            if (!isNeededNow(hash))
                return; // (it was for a commit that was told again since)
            m_toldAgain = m_toldAgainAt == m_seq ? m_toldAgain + 1 : 1;
            m_toldAgainAt = m_seq;
            if (m_toldAgain <= 5) {
                m_applying = false;
                m_events.clear();
                processEvents();
                return;
            }
        }
        m_applying = false;
        startFullSync(); // the copy is made again from the manifest
    } else if (!m_inFlight.isEmpty() && (code == QLatin1String("NO_SPACE") || code == QLatin1String("HOST_BUSY") || code == QLatin1String("TOO_BIG"))) {
        // (an upload that the host refused)
    }
}

bool ClientSession::placeFiles(const QJsonArray &files, QString *error)
{
    if (m_cfg.loopback) {
        Q_UNUSED(error);
        return true; // the host wrote them
    }
    savebatch::Batch batch(m_cfg.folder, m_cfg.folder + QStringLiteral("/settings/journal.json"));
    QStringList removes, trees;
    // 0.113.0: the files with the keys first, then the marker that names them, then what may be encrypted to them: the copy opens at every moment
    QList<QJsonValue> inOrder(files.begin(), files.end());
    std::stable_sort(inOrder.begin(), inOrder.end(), [](const QJsonValue &a, const QJsonValue &b) {
        const auto rank = [](const QJsonValue &v) {
            const QString path = v.toObject().value(QStringLiteral("path")).toString();
            return crypto::projectkeys::isKeyFile(path) ? 0 : path == crypto::markerName() ? 1 : 2;
        };
        return rank(a) < rank(b);
    });
    for (const QJsonValue &v : std::as_const(inOrder)) {
        const QJsonObject f = v.toObject();
        const QString path = f.value(QStringLiteral("path")).toString();
        const QString kind = f.value(QStringLiteral("kind")).toString();
        QString why;
        if (!isAcceptablePath(path, &why) || !(kind == QLatin1String("removeTree") ? classifyTree(path) : classify(path)).replicated()
            || symlinkOnTheWay(m_cfg.folder, path)) {
            if (error)
                *error = QStringLiteral("BAD_PATH: %1").arg(path);
            batch.drop();
            return false;
        }
        if (kind == QLatin1String("put")) {
            QString err;
            const QString hash = f.value(QStringLiteral("hash")).toString(); // (0.100.0, AU-25: copied into place in pieces)
            if (!isHashHex(hash) || !m_outbox->blobs().has(hash)
                || !batch.stageFile(m_cfg.folder + QLatin1Char('/') + path, m_outbox->blobs().path(hash), path, QStringLiteral("Live Sync"), &err,
                                 true)) { // (S-F07: the host's file as it lies on its disk, encrypted already in an encrypted project: never sealed again)
                if (error)
                    *error = err;
                batch.drop();
                return false;
            }
        } else if (kind == QLatin1String("remove"))
            removes << path;
        else if (kind == QLatin1String("removeTree"))
            trees << path;
    }
    QString err;
    KnownFiles *known = m_cfg.known && !m_cfg.known->isNew() ? m_cfg.known : nullptr; // (a new list is made when the copy is complete: placeFullSync)
    if (known) {
        // 0.114.0: a content that did not come from Live Sync is kept before it is replaced or removed
        const auto keeps = [&](const QString &path, const QString &sha) {
            return sha.isEmpty() || !KnownFiles::counts(path) || known->isOwn(path, sha) || !KnownFiles::keep(m_cfg.folder, path).isEmpty();
        };
        bool kept = true;
        for (const QJsonValue &v : std::as_const(inOrder)) {
            const QJsonObject f = v.toObject();
            const QString path = f.value(QStringLiteral("path")).toString(), hash = f.value(QStringLiteral("hash")).toString();
            if (f.value(QStringLiteral("kind")).toString() != QLatin1String("put"))
                continue;
            const QString before = QString::fromLatin1(batch.before(m_cfg.folder + QLatin1Char('/') + path));
            kept = kept && (before == hash || keeps(path, before));
            known->comes(path, hash);
        }
        QStringList going = removes;
        for (const QString &t : std::as_const(trees)) {
            QDirIterator it(m_cfg.folder + QLatin1Char('/') + t, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
            while (it.hasNext())
                going << QDir(m_cfg.folder).relativeFilePath(it.next());
        }
        for (const QString &path : std::as_const(going))
            kept = kept && keeps(path, Manifest::fileSha256(m_cfg.folder + QLatin1Char('/') + path, nullptr));
        if (!kept) {
            batch.drop();
            if (error)
                *error = QStringLiteral("a file that another program wrote could not be kept");
            return false;
        }
        known->write();
    }
    if (!batch.commit(&err)) {
        if (error)
            *error = err;
        return false;
    }
    if (known) {
        for (const QJsonValue &v : std::as_const(inOrder)) {
            const QJsonObject f = v.toObject();
            if (f.value(QStringLiteral("kind")).toString() == QLatin1String("put"))
                known->is(f.value(QStringLiteral("path")).toString(), f.value(QStringLiteral("hash")).toString());
        }
        for (const QString &r : std::as_const(removes))
            known->is(r, QString());
        for (const QString &t : std::as_const(trees))
            for (const QString &path : known->below(t + QLatin1Char('/')))
                known->is(path, QString());
    }
    for (const QString &r : removes) {
        safesave::removeFile(m_cfg.folder + QLatin1Char('/') + r);
        // (a document's folder that is empty now goes, too)
        for (QString dir = r.section(QLatin1Char('/'), 0, -2); dir.startsWith(QLatin1String("content/")) || dir.startsWith(QLatin1String("snapshots/"));
             dir = dir.section(QLatin1Char('/'), 0, -2))
            if (!QDir().rmdir(m_cfg.folder + QLatin1Char('/') + dir))
                break;
    }
    for (const QString &t : trees)
        if (QFileInfo(m_cfg.folder + QLatin1Char('/') + t).isDir())
            pathsafety::removeTreeInside(m_cfg.folder + QLatin1Char('/') + t, m_cfg.folder);
    return true;
}

void ClientSession::placeFullSync()
{
    QJsonArray files;
    for (const QString &path : m_plan.fetch) {
        const ManifestEntry *e = m_target.find(path);
        files.append(object({{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("put")}, {QStringLiteral("hash"), e->sha256}}));
    }
    for (const QString &path : m_plan.remove)
        files.append(object({{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}}));
    QString err;
    if (m_olderHead >= 0 && !keepBeforeOlder()) {
        fail(QStringLiteral("STORAGE_FAILED"), QStringLiteral("what this device has could not be kept"));
        return;
    }
    QByteArray before, after;
    bool known = true; // (what becomes another in the binder)
    for (const QStringList &paths : {m_plan.fetch, m_plan.remove})
        for (const QString &path : paths)
            if (classify(path).kind == PathKind::Index) {
                const ManifestEntry *e = m_target.find(path);
                known = known && e && vault::readFile(m_cfg.folder + QLatin1Char('/') + path, &before) && m_outbox->blobs().readHostsFile(e->sha256, &after);
            }
    if (!placeFiles(files, &err)) {
        fail(QStringLiteral("STORAGE_FAILED"), err);
        return;
    }
    noteReplaced();
    // 0.114.0: the versions come before anything that says that this copy has the host's state. On a full drive the files were in place and the list of
    // the versions did not fit any more. The copy then counted as the newest one, with the versions of before, for good: the host refused what was
    // changed here meanwhile, and a document made then was only a draft in the end.
    const QStringList placed = m_plan.fetch + m_plan.remove;
    if (!m_cfg.loopback) {
        if (!m_versions.replaceAll(m_versionsThere, &err)) {
            m_untold += placed;
            m_compare = qMax(m_compare, Compare::Changed); // (the next connection compares everything once more)
            fail(QStringLiteral("STORAGE_FAILED"), err);
            return;
        }
        m_versioned = true;
        m_versionsThere = VersionMap();
    }
    if (m_cfg.known && !m_cfg.loopback)
        m_cfg.known->follow(m_target);
    m_compare = Compare::No;
    m_olderHead = -1;
    m_wasHosts = false;
    for (const QString &path : m_plan.fetch) {
        const QString h = m_target.find(path)->sha256;
        if (!m_outbox->referenced(h))
            m_outbox->blobs().remove(h);
    }
    QJsonArray ops;
    if (!before.isEmpty() || !after.isEmpty())
        for (const Op &op : diffIndex(before, after, &err))
            ops.append(toJson(op));
    known = known && err.isEmpty() && m_untold.isEmpty();
    m_replacedKeys = Newer::changedBy(known ? ops : QJsonArray{QJsonValue()}, m_untold + placed, m_replacedFrom.keys(), m_cfg.folder);
    // (a copy that is made for the first time has nothing that a window could go on from)
    m_replaced = Replaced{known && (m_ready || m_cfg.loopback), ops, m_untold + placed};
    m_untold.clear();
    m_seq = m_target.seq;
    m_revs = m_target.revs;
    m_revsEpoch = m_target.epoch;
    m_head = qMax(m_head, m_seq);
    m_full = false;
    m_manifestHere = false;
    m_fullTries = 0;
    m_resyncAsked = false;
    if (!saveReplicaState(m_ready, &err)) {
        // (0.114.0: the open windows hear of it all the same. This session goes on from the host's state, so what a window with the text of before wrote
        // would count as written on top of the new one)
        if (m_ready)
            emit replicaReplaced();
        m_replaced = Replaced();
        fail(QStringLiteral("STORAGE_FAILED"), err);
        return;
    }
    for (auto it = m_confirmed.constBegin(); it != m_confirmed.constEnd(); ++it)
        if (it.value().second == m_epoch && it.value().first <= m_seq)
            m_replaced.with << it.key();
    settleConfirmed();
    emit replicaReplaced();
    m_replaced = Replaced();
    takeGrants();
    processEvents();
    checkSyncDone();
}

// The host's folder was set back (an old copy of it, a sync program): what this copy has beyond it is kept before it goes.
bool ClientSession::keepBeforeOlder()
{
    if (!m_hostOlder)
        return true;
    QStringList paths;
    OpList ops;
    for (const QStringList &l : {m_plan.fetch, m_plan.remove})
        for (const QString &path : l) {
            const QString here = m_cfg.folder + QLatin1Char('/') + path;
            if (!QFileInfo::exists(here))
                continue;
            if (classify(path).kind != PathKind::Index) {
                paths << path;
                continue;
            }
            const ManifestEntry *e = m_target.find(path);
            QByteArray ours, theirs;
            crypto::Error kind = crypto::Error::None;
            if (!vault::readFile(here, &ours, nullptr, &kind)) {
                if (kind == crypto::Error::Io || kind == crypto::Error::Locked)
                    return false; // (not to be read just now: the copy waits, and nothing is replaced)
                continue;         // (damaged: there is nothing in it to compare)
            }
            if (!e || !QDomDocument().setContent(ours))
                continue;
            if (!m_outbox->blobs().readHostsFile(e->sha256, &theirs))
                return false;
            QString err;
            ops = diffIndex(theirs, ours, &err);
            if (!err.isEmpty())
                return false;
        }
    QJsonArray a;
    for (const Op &op : std::as_const(ops))
        a.append(toJson(op));
    return m_hostOlder(m_olderHead, paths, a);
}

// What the copy just made changes, for those who still work from the state before: the windows (Service) and the requests that wait here.
void ClientSession::noteReplaced()
{
    m_replacedFrom.clear();
    const QHash<QString, qint64> &now = m_target.revs;
    for (auto it = m_revs.constBegin(); it != m_revs.constEnd(); ++it)
        if (now.value(it.key()) != it.value())
            m_replacedFrom.insert(it.key(), it.value());
    for (auto it = now.constBegin(); it != now.constEnd(); ++it)
        if (!m_revs.contains(it.key()))
            m_replacedFrom.insert(it.key(), 0);
    const bool otherHost = m_revsEpoch != 0 && m_revsEpoch != m_target.epoch;
    // the same number and other files: two hosts counted on from the same state
    QSet<QString> same;
    for (const QStringList &paths : {m_plan.fetch, m_plan.remove, m_untold})
        for (const QString &path : paths)
            for (const QString &r : resourcesOfPath(path)) {
                if (m_replacedFrom.contains(r) || (!otherHost && m_ownRevs.contains(r + QLatin1Char('@') + QString::number(m_revs.value(r)))))
                    continue;
                m_replacedFrom.insert(r, -1);
                same.insert(r);
            }
    if (!otherHost)
        same.clear();
    // an item that is not there any more: its mind map and its snapshots go with it, also where only this device had changed them
    for (auto it = m_revs.constBegin(); it != m_revs.constEnd(); ++it)
        if (it.key().startsWith(QLatin1String("doc:")) && !now.contains(it.key()))
            for (const char *kind : {"doc:", "mindmap:", "snapshots:"}) {
                const QString r = QLatin1String(kind) + it.key().mid(4);
                if (now.contains(r))
                    continue;
                m_replacedFrom.insert(r, -1);
                same.insert(r);
            }
    if (same.isEmpty() && !otherHost)
        return;
    const QList<OutboxEntry> pending = m_outbox->pending();
    for (const OutboxEntry &e : pending) {
        QJsonArray units;
        for (const QJsonValue &v : rebased(e.units)) {
            Unit u;
            if (!v.isObject() || !fromJson(v.toObject(), &u)) {
                units.append(v);
                continue;
            }
            for (auto it = u.bases.begin(); it != u.bases.end(); ++it)
                if (same.contains(it.key()))
                    it.value() = kNotRead;
            units.append(toJson(u));
        }
        if (units != e.units)
            m_outbox->updateUnits(e.opId, units);
    }
    if (otherHost)
        m_ownRevs.clear(); // (numbers of the host before)
}

void ClientSession::takeGrants()
{
    if (m_full || m_grants.isEmpty())
        return;
    QStringList granted;
    m_grants.removeIf([&](const Grant &g) {
        if (g.after > m_seq)
            return false;
        m_held.insert(g.token.resource, g.token);
        granted << g.token.resource;
        return true;
    });
    for (const QString &r : std::as_const(granted))
        emit lockGranted(r);
}

// ---------------------------------------------------------------- events

void ClientSession::onEvent(const QJsonObject &m)
{
    const qint64 seq = qint64(m.value(QStringLiteral("seq")).toDouble());
    if (m_cfg.own) {
        m_head = qMax(m_head, seq);
        if (m_meeting && !m_meeting->event(m)) {
            endMeeting();
            startFullSync();
        } else if (m_meeting) {
            m_meeting->step();
        }
        return;
    }
    if (seq <= m_seq)
        return;
    if (qint64(m.value(QStringLiteral("epoch")).toDouble()) != m_epoch) {
        emit epochChanged(m_epoch, qint64(m.value(QStringLiteral("epoch")).toDouble()));
        startFullSync();
        return;
    }
    m_events.insert(seq, m);
    m_head = qMax(m_head, seq);
    if (!m_full)
        processEvents();
}

void ClientSession::processEvents()
{
    if (m_full || m_applying || !m_link || (m_state != State::Syncing && m_state != State::Ready))
        return;
    while (!m_events.isEmpty() && m_events.firstKey() <= m_seq)
        m_events.erase(m_events.begin());
    if (m_events.isEmpty() && m_seq >= m_head) {
        checkSyncDone();
        return;
    }
    // (0.111.0: also when none is left of those that an earlier connection brought, but the host is further)
    if (m_events.isEmpty() || m_events.firstKey() > m_seq + 1) {
        if (!m_resyncAsked) {
            m_resyncAsked = true;
            send(make(QLatin1String(T::RESYNC), m_cfg.uuid, object({{QStringLiteral("fromSeq"), double(m_seq + 1)}})));
        }
        return;
    }
    m_resyncAsked = false;
    m_applying = true;
    applyEvents();
}

// The events that are placed together, the next one first. (0.111.0) Events that are told again describe the files as they are now, not
// as they were then: a copy that stood in the middle of them had the newest project file without the texts it names, and when the device
// ended just there, it could become the host with that. So all of them go into the folder in one step. Empty: more are on their way.
QList<QJsonObject> ClientSession::nextEvents() const
{
    QList<QJsonObject> group{m_events.first()};
    if (!group.first().value(QStringLiteral("replayed")).toBool())
        return group;
    const qint64 first = m_events.firstKey(), last = qint64(group.first().value(QStringLiteral("to")).toDouble(double(m_head)));
    QStringList trees;
    for (qint64 s = first; s <= last; ++s) {
        const auto it = m_events.constFind(s);
        if (it == m_events.constEnd() || !it->value(QStringLiteral("replayed")).toBool()) // (told at first, before they were told again)
            return {};
        const QJsonArray files = it->value(QStringLiteral("files")).toArray();
        const bool again = std::any_of(files.begin(), files.end(), [&](const QJsonValue &f) { // (something new in a folder that went before)
            const QString path = f.toObject().value(QStringLiteral("path")).toString();
            return std::any_of(trees.begin(), trees.end(), [&](const QString &t) { return path == t || path.startsWith(t + QLatin1Char('/')); });
        });
        if (again)
            break;
        for (const QJsonValue &f : files)
            if (f.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("removeTree"))
                trees << f.toObject().value(QStringLiteral("path")).toString();
        if (s > first)
            group << *it;
    }
    return group;
}

bool ClientSession::isNeededNow(const QString &hash) const
{
    if (m_events.isEmpty())
        return false;
    for (const QJsonObject &ev : nextEvents())
        for (const QJsonValue &f : ev.value(QStringLiteral("files")).toArray())
            if (f.toObject().value(QStringLiteral("hash")).toString() == hash)
                return true;
    return false;
}

void ClientSession::applyEvents()
{
    const QList<QJsonObject> group = nextEvents();
    if (group.isEmpty()) {
        m_applying = false; // (the next one that comes goes on here)
        return;
    }
    QJsonArray files = group.first().value(QStringLiteral("files")).toArray();
    if (group.size() > 1) { // (the last word on every path)
        QMap<QString, QJsonValue> byPath;
        for (const QJsonObject &ev : group)
            for (const QJsonValue &f : ev.value(QStringLiteral("files")).toArray())
                byPath.insert(f.toObject().value(QStringLiteral("path")).toString(), f);
        files = QJsonArray();
        for (const QJsonValue &f : std::as_const(byPath))
            files.append(f);
    }
    // the files first: every blob must be here
    bool waiting = false;
    for (const QJsonValue &v : std::as_const(files)) {
        const QJsonObject f = v.toObject();
        if (m_cfg.loopback || f.value(QStringLiteral("kind")).toString() != QLatin1String("put"))
            continue;
        const QString h = f.value(QStringLiteral("hash")).toString();
        if (!isHashHex(h)) {
            m_applying = false;
            fail(QStringLiteral("BAD_OP"), QStringLiteral("an event names no valid hash"));
            return;
        }
        if (m_inFlightBlobs.contains(h)) {
            waiting = true;
            continue;
        }
        if (m_outbox->blobs().has(h))
            continue;
        waiting = true;
        if (m_hub && m_hub->isReceiving(h))
            continue;
        if (!m_hub) // 0.108.0 (code analysis): no link (the session was detached): the event waits; attaching again
            continue; // starts the events anew (detach() clears m_applying)
        m_inFlightBlobs.insert(h);
        m_hub->request(h);
    }
    if (waiting)
        return;
    QString err;
    if (!m_cfg.loopback)
        for (const QJsonObject &ev : group)
            keepForWaiting(ev.value(QStringLiteral("ops")).toArray());
    if (!placeFiles(files, &err)) {
        m_applying = false;
        if (err.startsWith(QLatin1String("BAD_PATH")))
            fail(QStringLiteral("BAD_PATH"), err);
        else
            fail(QStringLiteral("STORAGE_FAILED"), err);
        return;
    }
    struct Told {
        qint64 seq;
        QString opId, actor;
        QStringList paths;
        QJsonObject event;
    };
    QList<Told> told;
    QStringList opIds;
    if (!m_cfg.loopback && !m_versions.tidy(&err)) {
        m_applying = false;
        fail(QStringLiteral("STORAGE_FAILED"), err);
        return;
    }
    for (const QJsonObject &ev : group) {
        if (!m_cfg.loopback)
            m_versions.take(ev.value(QStringLiteral("versions")).toObject());
        Told t{qint64(ev.value(QStringLiteral("seq")).toDouble()), ev.value(QStringLiteral("opId")).toString(), ev.value(QStringLiteral("actor")).toString(), {}, ev};
        const QJsonObject revs = ev.value(QStringLiteral("revs")).toObject();
        for (auto it = revs.constBegin(); it != revs.constEnd(); ++it)
            m_revs[it.key()] = qMax(m_revs.value(it.key()), qint64(it.value().toDouble()));
        m_seq = t.seq;
        for (const QJsonValue &v : ev.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            t.paths << f.value(QStringLiteral("path")).toString();
            const QString h = f.value(QStringLiteral("hash")).toString();
            if (!h.isEmpty() && !m_outbox->referenced(h))
                m_outbox->blobs().remove(h);
        }
        // (a snapshot that the host made for another device, too: that device has it only when it arrives there)
        if (t.actor == m_cfg.deviceId || t.actor == QLatin1String("host") || (m_cfg.loopback && ev.value(QStringLiteral("job")).toBool()))
            emit ownPlaced(t.seq, t.actor, ev.value(QStringLiteral("ops")).toArray(), t.paths);
        if (ev.value(QStringLiteral("same")).toBool()) // 0.112.0: only encrypted once more: nothing for the windows to read again
            t.paths.clear();
        opIds << t.opId;
        told << t;
    }
    if (saveReplicaState(m_ready, &err))
        settleConfirmed(opIds);
    for (const Told &t : std::as_const(told))
        m_events.remove(t.seq);
    m_applying = false;
    for (const Told &t : std::as_const(told))
        emit eventApplied(t.seq, t.opId, t.actor, t.actor == m_cfg.deviceId && !m_ofService.remove(t.opId) && !t.event.value(QStringLiteral("replayed")).toBool(),
                          t.event.value(QStringLiteral("ops")).toArray(), t.paths, t.event.value(QStringLiteral("revs")).toObject());
    takeGrants();
    flushReleases();
    processEvents();
}

void ClientSession::settleConfirmed(const QStringList &told)
{
    const QHash<QString, QPair<qint64, qint64>> list = m_confirmed;
    for (auto it = list.constBegin(); it != list.constEnd(); ++it) {
        if (it.value().second == m_epoch && it.value().first > m_seq)
            continue;
        m_confirmed.remove(it.key());
        if (it.value().second != m_epoch)
            continue; // (another host goes on from a state before it: it is sent there)
        const OutboxEntry *e = m_outbox->find(it.key());
        if (e && !told.contains(it.key())) { // (it came with a whole copy, not with its event)
            QJsonArray ops;
            QStringList paths;
            for (const QJsonValue &v : e->units) {
                for (const QJsonValue &op : v.toObject().value(QStringLiteral("ops")).toArray())
                    ops.append(op);
                for (const QJsonValue &f : v.toObject().value(QStringLiteral("files")).toArray())
                    paths << f.toObject().value(QStringLiteral("path")).toString();
            }
            emit ownPlaced(it.value().first, m_cfg.deviceId, ops, paths);
        }
        m_outbox->done(it.key());
    }
    askWaitingLocks();
}

void ClientSession::checkSyncDone()
{
    if (m_full || m_applying || !m_link)
        return;
    if (m_state == State::Ready && m_seq >= m_head && m_events.isEmpty())
        tellHave();
    if (m_state != State::Syncing && m_state != State::Joining)
        return;
    if (m_seq < m_head || !m_events.isEmpty())
        return;
    becomeReady();
}

// (0.111.0) the host learns that this copy has everything
void ClientSession::tellHave()
{
    if (m_cfg.loopback || m_state != State::Ready || m_haveTold == m_seq)
        return;
    m_haveTold = m_seq;
    send(make(QLatin1String(T::HAVE), m_cfg.uuid, object({{QStringLiteral("seq"), double(m_seq)}})));
}

void ClientSession::becomeReady()
{
    QString err;
    if (!m_ready && !saveReplicaState(true, &err)) {
        fail(QStringLiteral("STORAGE_FAILED"), err);
        return;
    }
    setState(State::Ready);
    tellHave();
    emit readyToUse();
    pumpOutbox();
    flushReleases();
}

// ---------------------------------------------------------------- change requests

QString ClientSession::submit(QList<Unit> units, const QHash<QString, QByteArray> &blobs, QString *error, const QHash<QString, qint64> &older,
                              const Newer *newer)
{
    for (Unit &u : units) {
        QStringList res;
        QSet<QString> gone; // (0.111.0) with an item its mind map and its snapshots go, too: another device may have changed those only
        for (const Op &op : u.ops) {
            res << resourcesOfOp(op);
            if (op.kind == Op::ItemDelete)
                gone.insert(op.id);
        }
        for (const FileOp &f : u.files) {
            res << resourcesOfFile(f);
            if (const PathInfo info = classify(f.path); info.kind == PathKind::Snapshot) // (the answer to a question)
                res << info.resource;
            if (f.kind == FileOp::RemoveTree)
                gone.insert(classifyTree(f.path).id);
            if (f.kind == FileOp::Put && !blobs.contains(f.hash)) {
                if (error)
                    *error = QStringLiteral("the bytes of %1 are missing").arg(f.path);
                return QString();
            }
        }
        gone.remove(QString());
        for (const QString &id : std::as_const(gone))
            res << QStringLiteral("mindmap:") + id << QStringLiteral("snapshots:") + id;
        for (const QString &r : res)
            if (!u.bases.contains(r))
                u.bases.insert(r, older.value(r, m_revs.value(r)));
    }
    QJsonArray arr;
    for (const Unit &u : units)
        arr.append(toJson(u));
    const qint64 at = m_cfg.clock ? m_cfg.clock->wallMs() : 0;
    Newer all;
    if (newer)
        all = *newer;
    else
        for (auto it = older.constBegin(); it != older.constEnd(); ++it)
            all.resources.insert(it.key());
    // 0.116.0: The host has a commit of another device already, and this session, the host's own, hears of it in a moment. Its window does not know that
    // commit, but the versions are the host's: the change would count as made from it, and when the host refused it, it replaced the other device's
    // without a question (v0116w, two corrections at the same moment). (Only while this session is in step with the host: one that begins has no state
    // of its own yet, and its window has read what the folder has.)
    if (m_cfg.loopback && m_cfg.host && m_state == State::Ready && m_cfg.host->seq() > m_seq && !m_cfg.host->changedSince(m_seq, m_cfg.deviceId, m_ofService, &all.keys))
        for (const Unit &u : std::as_const(units))
            for (auto it = u.bases.constBegin(); it != u.bases.constEnd(); ++it)
                if (m_cfg.host->revOf(it.key()) > m_revs.value(it.key()))
                    all.resources.insert(it.key());
    const QString id = m_outbox->add(arr, blobs, at, error, QString(), m_cfg.loopback ? ChangeTick() : m_versions.nextTick(at), madeFrom(units, all));
    if (!id.isEmpty() && !m_cfg.loopback)
        emit counted(m_versions.site());
    if (!id.isEmpty())
        pumpOutbox();
    return id;
}

QStringList ClientSession::resourcesOfUnits(const QJsonArray &units) const
{
    QStringList out;
    for (const QJsonValue &v : units) {
        Unit u;
        if (!v.isObject() || !fromJson(v.toObject(), &u))
            continue;
        for (const Op &op : u.ops)
            out << resourcesOfOp(op);
        for (const FileOp &f : u.files)
            out << resourcesOfFile(f);
    }
    out.removeDuplicates();
    return out;
}

QHash<QString, ClientSession::Unsent> ClientSession::unsentContents() const
{
    QHash<QString, Unsent> out;
    for (const OutboxEntry &e : m_outbox->pending()) {
        QStringList list = resourcesOfUnits(e.units), paths;
        list.removeAll(QStringLiteral("structure"));
        if (list.isEmpty())
            continue;
        QJsonArray ops;
        for (const QJsonValue &v : e.units) {
            const QJsonObject u = v.toObject();
            for (const QJsonValue &op : u.value(QStringLiteral("ops")).toArray())
                ops.append(op);
            for (const QJsonValue &f : u.value(QStringLiteral("files")).toArray())
                paths << f.toObject().value(QStringLiteral("path")).toString();
        }
        out.insert(e.opId, Unsent{list, Newer::changedBy(ops, paths, list)});
    }
    return out;
}

QJsonArray ClientSession::rebased(const QJsonArray &units)
{
    QJsonArray out;
    for (const QJsonValue &v : units) {
        Unit u;
        if (!v.isObject() || !fromJson(v.toObject(), &u)) {
            out.append(v);
            continue;
        }
        for (auto it = u.bases.begin(); it != u.bases.end(); ++it) {
            // (0.111.0) operations on the binder say what they do, not what the result is: they hold on any state (an item that is
            // gone, or a folder, still makes the host refuse them)
            if (it.key() == QLatin1String("structure")) {
                it.value() = m_revs.value(it.key());
                continue;
            }
            // revisions that only this session's own earlier commits produced are no reason for a mismatch
            while (it.value() < m_revs.value(it.key()) && m_ownRevs.contains(it.key() + QLatin1Char('@') + QString::number(it.value() + 1)))
                ++it.value();
        }
        out.append(toJson(u));
    }
    return out;
}

void ClientSession::pumpOutbox()
{
    if (m_state != State::Ready || m_full || !m_inFlight.isEmpty() || !m_link)
        return;
    const qint64 now = m_cfg.clock ? m_cfg.clock->now() : 0;
    if (now < m_retryAt)
        return;
    const QList<OutboxEntry> pending = m_outbox->pending();
    if (pending.isEmpty()) {
        flushReleases();
        return;
    }
    if (now >= m_asideLookAt && std::any_of(pending.begin(), pending.end(), [this](const OutboxEntry &x) { return x.aside && !m_confirmed.contains(x.opId); })) {
        if (!settleAside())
            pumpOutbox();
        return;
    }
    const auto next = std::find_if(pending.begin(), pending.end(), [this](const OutboxEntry &x) { return !x.aside && !m_confirmed.contains(x.opId); });
    if (next == pending.end()) {
        flushReleases();
        return;
    }
    OutboxEntry e = *next;
    if (m_structureTries.value(e.opId) > 0 && m_seq < m_head) { // (it waits for the commit it was refused for)
        m_retryAt = now + 200;
        return;
    }
    for (const QString &h : e.blobs)
        if (!m_outbox->blobs().has(h)) { // a blob that is not there cannot be sent: a draft keeps what is left
            toDraft(e.opId, QStringLiteral("BLOB_MISSING"));
            return;
        }
    if (!m_cfg.loopback && !e.tick.isValid()) { // (0.111.0: made while this device worked by itself, or by 0.110.0)
        const ChangeTick tick = m_versions.nextTick(e.createdMs);
        if (!m_outbox->setTick(e.opId, tick)) {
            m_retryAt = now + 5000;
            emit problem(e.opId, QStringLiteral("STORAGE_FAILED"));
            return;
        }
        e.tick = tick;
        emit counted(m_versions.site());
    }
    const QJsonArray units = rebased(e.units);
    if (units != e.units) {
        m_outbox->updateUnits(e.opId, units);
        e.units = units;
    }
    m_inFlight = e.opId;
    m_requestSent = false;
    // the contents first, then the request (the host answers a request whose contents are not there with BLOB_MISSING)
    m_hub->sendAll(e.blobs);
    if (m_hub->sendingCount() == 0 && !m_requestSent) {
        m_requestSent = true;
        sendRequest(e);
    }
}

void ClientSession::sendRequest(const OutboxEntry &e)
{
    QJsonArray tokens;
    for (const QString &r : resourcesOfUnits(e.units))
        if (m_held.contains(r))
            tokens.append(toJson(m_held.value(r)));
    QJsonArray units;
    for (const QJsonValue &v : e.units) {
        QJsonObject u = v.toObject(), bases = u.value(QStringLiteral("bases")).toObject();
        for (auto it = bases.begin(); it != bases.end(); ++it)
            if (it.value().toDouble() < 0)
                it.value() = double(kNoSuchRevision);
        if (!bases.isEmpty())
            u.insert(QStringLiteral("bases"), bases);
        units.append(u);
    }
    QJsonObject body = object({{QStringLiteral("opId"), e.opId},
                               {QStringLiteral("epoch"), double(m_epoch)},
                               {QStringLiteral("baseSeq"), double(m_seq)},
                               {QStringLiteral("units"), units},
                               {QStringLiteral("locks"), tokens}});
    if (e.tick.isValid())
        body.insert(QStringLiteral("tick"), e.tick.toJson());
    send(make(QLatin1String(T::COMMIT_REQUEST), m_cfg.uuid, body));
}

void ClientSession::toDraft(const QString &opId, const QString &reason, const QJsonArray &rejects)
{
    QString err;
    const bool kept = m_outbox->toDraft(opId, reason, &err);
    if (m_inFlight == opId) {
        m_inFlight.clear();
        m_requestSent = false;
    }
    if (!kept) { // (0.111.0: the drive is full, mostly. It stays in the outbox; the next try is not at once.)
        m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 5000;
        emit problem(opId, QStringLiteral("STORAGE_FAILED"));
        return;
    }
    if (!rejects.isEmpty()) // (only now: a request that stays in the outbox can still become a commit)
        emit rejected(opId, rejects);
    emit draftKept(opId, reason);
    flushReleases();
    pumpOutbox();
}

void ClientSession::onResult(const QJsonObject &m)
{
    if (m_meeting) {
        m_meeting->result(m);
        return;
    }
    const QString opId = m.value(QStringLiteral("opId")).toString();
    if (!m_asideRequest.isEmpty() && opId == m_inFlight) {
        asideResult(m);
        return;
    }
    if (!m_outbox->find(opId))
        return; // an answer to something that is settled already
    const QString status = m.value(QStringLiteral("status")).toString();
    const QString code = m.value(QStringLiteral("code")).toString();
    if (status == QLatin1String("ok")) {
        const QJsonObject revs = m.value(QStringLiteral("revs")).toObject();
        for (auto it = revs.constBegin(); it != revs.constEnd(); ++it) {
            const qint64 r = qint64(it.value().toDouble());
            m_revs[it.key()] = qMax(m_revs.value(it.key()), r);
            m_ownRevs.insert(it.key() + QLatin1Char('@') + QString::number(r));
        }
        m_confirmed.insert(opId, qMakePair(qint64(m.value(QStringLiteral("seq")).toDouble()), m_epoch));
        settleConfirmed();
        if (m_inFlight == opId) {
            m_inFlight.clear();
            m_requestSent = false;
        }
        m_blobRetries.remove(opId);
        m_structureTries.remove(opId);
        m_epochTries = 0;
        m_hostFull = 0;
        emit committed(opId, qint64(m.value(QStringLiteral("seq")).toDouble()));
        flushReleases();
        pumpOutbox();
        return;
    }
    if (status == QLatin1String("rejected")) {
        const QJsonArray rejects = m.value(QStringLiteral("rejected")).toArray();
        if (code == QLatin1String("BLOB_MISSING") && m_blobRetries[opId]++ < 3) {
            m_inFlight.clear();
            m_requestSent = false;
            pumpOutbox();
            return;
        }
        // (0.111.0) only the binder moved on meanwhile (a commit of another device was on its way here): once more on the new state
        if (code == QLatin1String("BASE_MISMATCH") && std::all_of(rejects.begin(), rejects.end(), [](const QJsonValue &v) {
                return v.toObject().value(QStringLiteral("detail")).toString() == QLatin1String("structure");
            }) && m_structureTries[opId]++ < 5) {
            m_inFlight.clear();
            m_requestSent = false;
            m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 200;
            return;
        }
        m_structureTries.remove(opId);
        QJsonArray rest;
        QStringList items;
        if (withoutRemovals(m_outbox->find(opId)->units, rejects, &rest, &items) && (rest.isEmpty() || m_outbox->updateUnits(opId, rest))) {
            if (rest.isEmpty())
                m_outbox->done(opId);
            if (m_inFlight == opId) {
                m_inFlight.clear();
                m_requestSent = false;
            }
            emit notRemoved(opId, items);
            flushReleases();
            pumpOutbox();
            return;
        }
        // (0.111.0) the answer to a question that something came before: the question stays, and the writer can answer it again
        const QJsonArray units = m_outbox->find(opId)->units;
        if (units.size() == 1 && units.first().toObject().value(QStringLiteral("name")).toString().startsWith(QLatin1String("answer:"))) {
            m_outbox->done(opId);
            if (m_inFlight == opId) {
                m_inFlight.clear();
                m_requestSent = false;
            }
            const QJsonObject first = rejects.isEmpty() ? QJsonObject() : rejects.first().toObject();
            emit answerRefused(units.first().toObject().value(QStringLiteral("name")).toString().mid(7), code, first.value(QStringLiteral("holder")).toString());
            flushReleases();
            pumpOutbox();
            return;
        }
        // (0.111.0) something came before it, or another device writes there now: both are brought together
        if (std::any_of(rejects.begin(), rejects.end(), [](const QJsonValue &v) {
                const QString c = v.toObject().value(QStringLiteral("code")).toString();
                return c == QLatin1String("BASE_MISMATCH") || c.startsWith(QLatin1String("LOCK_"));
            })) {
            setAside(opId);
            return;
        }
        // (0.111.0) one text that was changed on two devices is no reason to hold back what else was saved with it: the parts the host
        // named become the draft, the others are sent again on their own
        QSet<QString> named;
        QString other;
        for (const QJsonValue &v : rejects)
            named.insert(v.toObject().value(QStringLiteral("unit")).toString());
        if (!named.contains(QString()) && !named.contains(QStringLiteral("structure")))
            m_outbox->split(opId, named, &other);
        if (!other.isEmpty())
            emit divided(opId, other);
        toDraft(opId, code.isEmpty() ? QStringLiteral("REJECTED") : code, rejects);
        return;
    }
    // an error for the whole request
    if (code == QLatin1String("WRONG_EPOCH")) {
        m_inFlight.clear();
        m_requestSent = false;
        if (m_cfg.loopback && m_epochTries++ < 3) { // (0.111.0: followEpoch() was called while the request was on its way)
            m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 1;
            return;
        }
        startFullSync();
        return;
    }
    if (code == QLatin1String("NO_SPACE") || code == QLatin1String("HOST_BUSY") || code == QLatin1String("STORAGE_FAILED")) {
        m_inFlight.clear();
        m_requestSent = false;
        m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 5000;
        hostCannotSave(code);
        emit problem(opId, code);
        return;
    }
    if (code == QLatin1String("UNKNOWN_OLD")) { // (0.111.0: the versions say whether it is in the project already)
        setAside(opId);
        return;
    }
    // READ_ONLY, TOO_BIG, BAD_OP ...: the host will not take it as it is; the content is kept as a draft (an
    // operation the host forgot may be in the project already: the draft is then compared with the replica by the writer)
    toDraft(opId, code);
}

// ---------------------------------------------------------------- locks

QString ClientSession::sendLockRequest(const QStringList &resources)
{
    const QJsonObject m = make(QLatin1String(T::LOCK_REQUEST), m_cfg.uuid, object({{QStringLiteral("resources"), QJsonArray::fromStringList(resources)}}));
    m_lockReqs.insert(m.value(QStringLiteral("id")).toString(), resources);
    send(m);
    return m.value(QStringLiteral("id")).toString();
}

void ClientSession::lock(const QStringList &resources)
{
    QStringList need, have;
    for (const QString &r : resources)
        (m_held.contains(r) ? have : need) << r;
    if (!need.isEmpty() && m_state == State::Ready && !m_outbox->pending().isEmpty()) {
        // (0.111.0) a change of this device to the same document is still on its way (the program ended before it was sent): the
        // window has not read it, so nothing is written there before it is in the copy. What the open window wrote itself holds nothing up
        // (found by the random test, rule T: with a host whose disk is full a new document never took a letter)
        QStringList busy, aside;
        for (const OutboxEntry &e : m_outbox->pending())
            if (e.aside || !m_cfg.notRead || m_cfg.notRead(e.opId))
                (e.aside ? aside : busy) << resourcesOfUnits(e.units);
        for (const QString &r : QStringList(need))
            if (r != QLatin1String("structure") && (busy.contains(r) || aside.contains(r))) {
                need.removeAll(r);
                // Another device writes there: the answer is no, and it does not wait (found by S-F02: it came when that device gave the document up, and
                // the document jumped back by itself). The same where the change to it waits with others for a document that another device writes in:
                // that takes as long as it takes, and the editor would let go of what was typed (found by the random test, rule T)
                const QString there = m_others.contains(r) ? r : aside.contains(r) && !m_asideFor.isEmpty() ? QStringLiteral("doc:") + m_asideFor : QString();
                if (m_others.contains(there)) {
                    m_waitingLocks.removeAll(r);
                    QTimer::singleShot(0, this, [this, r, holder = heldElsewhere(there)] { emit lockDenied(r, holder, QStringLiteral("LOCK_HELD")); });
                } else if (!m_waitingLocks.contains(r)) {
                    m_waitingLocks << r;
                }
            }
    }
    // 0.111.0 (found by S-F16): a device may write without a connection, so its windows ask for locks then, too. Such a request was
    // neither sent nor answered: what the writer typed in the first seconds away waited for the answer in the editor and never came into
    // the text. It is asked again as soon as this session is ready, or by the one that follows it (Service: Proj::locksAsking).
    // 0.113.0: the same while the connection is there and the device is not in the project yet (it has just greeted the host, or waits for its key):
    // the host refused such a request, and what was typed in that moment did not come into the text
    const bool answered = m_state != State::Connecting && !(m_state == State::Joining && m_needsKey);
    if (!need.isEmpty() && !m_cfg.own && !(answered && m_link && m_link->state() == net::Link::State::Ready)) {
        for (const QString &r : std::as_const(need))
            if (!m_waitingLocks.contains(r))
                m_waitingLocks << r;
        need.clear();
    }
    if (!need.isEmpty())
        sendLockRequest(need);
    // Windows 0.106.0 (found by S-F12 with a Windows host): a lock this device holds already is granted at once. The window learns
    // that it holds a lock from the service's next state, which comes a moment after the answer; a key typed in between asked
    // again, that request got no answer, and the key was let go after 12 s: the second letter a guest typed over the internet
    // was lost.
    for (const QString &r : std::as_const(have))
        QTimer::singleShot(0, this, [this, r] {
            if (m_held.contains(r))
                emit lockGranted(r);
        });
}

void ClientSession::askWaitingLocks()
{
    if (m_waitingLocks.isEmpty() || m_state != State::Ready)
        return;
    for (const QString &r : std::exchange(m_waitingLocks, QStringList())) // (each by itself: the host grants all of a request or none, and names one)
        lock({r}); // (what still has to wait goes back into the list)
}

// (0.111.0) the host cannot store anything now, so a change that a lock waits for does not get through: the writer is told, before the
// editor lets go of what was typed without a word
void ClientSession::hostCannotSave(const QString &code)
{
    if (code != QLatin1String("NO_SPACE") && code != QLatin1String("STORAGE_FAILED"))
        return;
    ++m_hostFull;
    for (const QString &r : std::exchange(m_waitingLocks, QStringList()))
        emit lockDenied(r, QString(), code);
}

void ClientSession::unlock(const QStringList &resources)
{
    QStringList early;
    for (const QString &r : resources) {
        m_waitingLocks.removeAll(r);
        if (m_grants.removeIf([&](const Grant &g) { return g.token.resource == r; }) > 0 && !m_held.contains(r))
            early << r; // (granted, and not used yet)
        if (m_held.contains(r) && !m_releasing.contains(r))
            m_releasing << r;
    }
    if (!early.isEmpty())
        send(make(QLatin1String(T::LOCK_RELEASE), m_cfg.uuid, object({{QStringLiteral("resources"), QJsonArray::fromStringList(early)}})));
    flushReleases();
}

void ClientSession::flushReleases()
{
    if (m_state != State::Ready)
        return;
    // a lock goes back only when no pending request needs it (the flush is confirmed)
    QStringList busy;
    for (const OutboxEntry &e : m_outbox->pending())
        busy << resourcesOfUnits(e.units);
    QStringList now;
    for (const QString &r : m_releasing)
        if (!busy.contains(r))
            now << r;
    if (!now.isEmpty() && m_inFlight.isEmpty()) {
        for (const QString &r : now) {
            m_releasing.removeAll(r);
            m_held.remove(r);
        }
        send(make(QLatin1String(T::LOCK_RELEASE), m_cfg.uuid, object({{QStringLiteral("resources"), QJsonArray::fromStringList(now)}})));
    }
    // hand-overs that waited for the flush
    if (m_outbox->pending().isEmpty() && m_inFlight.isEmpty()) {
        const QList<std::pair<QString, QString>> answers = m_answers;
        m_answers.clear();
        for (const auto &a : answers)
            answerEdit(a.first, true, a.second);
    }
}

void ClientSession::dropHeldFor(const QString &resource, const QString &reason)
{
    m_grants.removeIf([&](const Grant &g) { return g.token.resource == resource; });
    const bool had = m_held.remove(resource) > 0;
    m_releasing.removeAll(resource);
    // what was meant for it can no longer be sent as it is
    for (const OutboxEntry &e : m_outbox->pending())
        if (!m_confirmed.contains(e.opId) && !e.aside && resourcesOfUnits(e.units).contains(resource)) {
            setAside(e.opId); // (0.111.0: with everything after it)
            break;
        }
    if (had || !reason.isEmpty())
        emit lockRevoked(resource, reason);
}

void ClientSession::onLockTable(const QJsonObject &m)
{
    m_others.clear();
    for (const QJsonValue &v : m.value(QStringLiteral("locks")).toArray()) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("device")).toString() == m_cfg.deviceId && o.value(QStringLiteral("session")).toString() == m_cfg.session)
            continue;
        m_others.insert(o.value(QStringLiteral("resource")).toString(),
                        Other{o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("device")).toString(),
                              o.value(QStringLiteral("session")).toString(), o.value(QStringLiteral("unreachable")).toBool()});
    }
    tellOthersWriting();
    emit locksChanged();
}

void ClientSession::askToEdit(const QString &resource)
{
    // (Android 0.109.1) until the host's answer comes, the whole waiting time is left: before, no time known counted as no time
    // left, and the asking window's bar offered Take Over at once ("has not answered"), which the host then refused (S-F08 on
    // the emulated tablets clicked it there)
    if (m_cfg.clock)
        m_waitUntil.insert(resource, m_cfg.clock->now() + kEditWaitMs);
    send(make(QLatin1String(T::EDIT_REQUEST), m_cfg.uuid, object({{QStringLiteral("resource"), resource}})));
}
void ClientSession::cancelAsk(const QString &resource)
{
    m_waitUntil.remove(resource);
    send(make(QLatin1String(T::EDIT_CANCEL), m_cfg.uuid, object({{QStringLiteral("resource"), resource}})));
}
void ClientSession::takeOver(const QString &resource) { send(make(QLatin1String(T::EDIT_FORCE), m_cfg.uuid, object({{QStringLiteral("resource"), resource}}))); }

void ClientSession::answerEdit(const QString &resource, bool handOver, const QString &askerDevice)
{
    if (handOver && (!m_outbox->pending().isEmpty() || !m_inFlight.isEmpty())) {
        m_answers << std::make_pair(resource, askerDevice);
        return;
    }
    QJsonObject body = object({{QStringLiteral("resource"), resource}, {QStringLiteral("handOver"), handOver}});
    if (!askerDevice.isEmpty())
        body.insert(QStringLiteral("asker"), askerDevice);
    send(make(QLatin1String(T::EDIT_ANSWER), m_cfg.uuid, body));
    if (handOver) {
        m_held.remove(resource);
        m_releasing.removeAll(resource);
        emit lockRevoked(resource, QStringLiteral("handover"));
    }
}

qint64 ClientSession::editWaitMs(const QString &resource) const
{
    if (!m_waitUntil.contains(resource) || !m_cfg.clock)
        return 0;
    return qMax<qint64>(0, m_waitUntil.value(resource) - m_cfg.clock->now());
}

void ClientSession::tick()
{
    if (!m_cfg.clock || !m_link || m_state == State::Offline || m_state == State::Failed)
        return;
    const qint64 now = m_cfg.clock->now();
    if (now - m_lastHb >= kHeartbeatMs) {
        m_lastHb = now;
        send(make(QLatin1String(T::HB), m_cfg.uuid));
    }
    // (what is under way is kept as at every end of a connection: the changes in the outbox, the locks that were asked for)
    if (!m_cfg.loopback && m_silence.isSilent(now, m_lockReqs.isEmpty() && m_waitingLocks.isEmpty() ? kSilentMs : kSilentAskedMs)) {
        const QPointer<net::Link> link = m_link;
        m_silentSince = m_silence.since();
        detach();
        if (link)
            link->close(QStringLiteral("TIMEOUT"));
        return;
    }
    if (m_meeting)
        m_meeting->tick();
    if ((m_retryAt && now >= m_retryAt) || (m_asideLookAt && now >= m_asideLookAt)) {
        m_retryAt = m_asideLookAt = 0;
        pumpOutbox();
    }
    askWaitingLocks();
}

} // namespace collab
} // namespace qb
