#include "core/collab/HostSession.h"
#include "core/collab/CoOp.h"

#include "core/FontFile.h"
#include "core/PathSafety.h"
#include "core/SafeSave.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>
#include <QThread>
#include <algorithm>

namespace qb {
namespace collab {

using namespace proto;

QString roleName(Role r) { return r == Role::Editor ? QStringLiteral("editor") : r == Role::Reader ? QStringLiteral("reader") : QStringLiteral("none"); }

struct HostSession::Peer {
    QPointer<net::Link> link; // (a link deleted under the session reads as gone)
    Owner owner;
    QString name;
    Role role = Role::None;
    bool hello = false;
    bool joined = false;
    qint64 have = -1;
    QStringList caps; // 0.105.0: what its HELLO said it can take ("live")
    QJsonObject asked; // 0.113.0: the JOIN of a device that has no access yet
    SilenceWatch silence; // 0.111.0
    QSet<QString> seen;
    QList<QString> seenOrder;
    QPointer<BlobHub> hub;
    QList<QMetaObject::Connection> connections;
};

namespace {
constexpr qint64 kRecoverEveryMs = 30000; // (AU-18) between two tries to recover after a failed save
QJsonObject toObject(const QHash<QString, qint64> &h)
{
    QJsonObject o;
    for (auto it = h.constBegin(); it != h.constEnd(); ++it)
        o.insert(it.key(), double(it.value()));
    return o;
}
QHash<QString, qint64> toHash(const QJsonObject &o)
{
    QHash<QString, qint64> h;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it)
        h.insert(it.key(), qint64(it.value().toDouble()));
    return h;
}
bool isFont(const QString &path) { return classify(path).kind == PathKind::Font; }
QJsonObject object(std::initializer_list<std::pair<QString, QJsonValue>> l)
{
    QJsonObject o;
    for (const auto &p : l)
        o.insert(p.first, p.second);
    return o;
}
} // namespace

HostSession::HostSession(const Options &o, QObject *parent)
    : QObject(parent), m_folder(QDir::cleanPath(QDir(o.folder).absolutePath())), m_uuid(o.uuid), m_hostName(o.hostName), m_clock(o.clock),
      m_epoch(o.epoch), m_locks(o.clock, o.epoch), m_requests(o.clock), m_incoming(QDir::cleanPath(QDir(o.folder).absolutePath()) + QStringLiteral("/livesync/incoming")),
      m_usedEpoch(o.usedEpoch), m_usedSeq(o.usedSeq), m_deviceId(o.deviceId), m_versions(m_folder, o.deviceId), m_usedSite(o.usedSite), m_solo(o.solo),
      m_replayMost(o.replayMost), m_known(o.known)
{
    if (m_known)
        connect(this, &HostSession::committed, this, &HostSession::noteKnown);
    if (m_clock)
        connect(m_clock, &Clock::ticked, this, &HostSession::tick);
    m_free = [this] { return QStorageInfo(m_folder).bytesAvailable(); };
}

HostSession::~HostSession()
{
    for (Peer *p : m_peers) {
        for (const QMetaObject::Connection &c : p->connections)
            disconnect(c);
        delete p;
    }
}

QString HostSession::logPath(qint64 seq) const { return m_folder + QStringLiteral("/livesync/log/%1.json").arg(seq, 12, 10, QLatin1Char('0')); }
qint64 HostSession::freeBytes() const { return m_free ? m_free() : 0; }

QByteArray HostSession::stateJson(qint64 seq, const QHash<QString, qint64> &revs, qint64 genReserve) const
{
    return stateJson(seq, revs, genReserve, m_versions);
}

QByteArray HostSession::stateJson(qint64 seq, const QHash<QString, qint64> &revs, qint64 genReserve, const VersionStore &versions) const
{
    QJsonObject o = object({{QStringLiteral("v"), 1},
                            {QStringLiteral("p"), m_uuid},
                            {QStringLiteral("epoch"), double(m_epoch)},
                            {QStringLiteral("seq"), double(seq)},
                            {QStringLiteral("genReserve"), double(genReserve)},
                            {QStringLiteral("setBacks"), m_setBacks},
                            {QStringLiteral("versions"), versions.state()},
                            {QStringLiteral("revs"), toObject(revs)}});
    if (m_solo)
        o.insert(QStringLiteral("solo"), true);
    if (m_inDoubt) {
        o.insert(QStringLiteral("doubt"), true);
        o.insert(QStringLiteral("doubtSince"), m_doubtSince.toJson());
    }
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QStringList HostSession::manifestPaths() const
{
    QStringList out;
    out.reserve(m_manifest.entries.size());
    for (const ManifestEntry &e : m_manifest.entries)
        out << e.path;
    return out;
}

// Every commit gives what it changes a newer version: with the number that the device gave its change, or, where that says nothing new
// (a request that was put together from two, a device that has lost its count), with one of this host.
HostSession::Counted HostSession::counted(const OpList &ops, const QStringList &paths, const QByteArray &before, const QByteArray &after, const QString &actor,
                                          qint64 at, const ChangeTick &given) const
{
    Counted c;
    c.store = m_versions;
    const IndexParts was(ops.isEmpty() ? QByteArray() : before), now(ops.isEmpty() ? QByteArray() : after);
    const bool deletes = std::any_of(ops.begin(), ops.end(), [](const Op &op) { return op.kind == Op::ItemDelete; });
    const QStringList keys = keysOf(ops, paths, was, now, deletes ? manifestPaths() : QStringList());
    if (keys.isEmpty())
        return c;
    VersionSite site = c.store.site();
    const bool ofActor = given.isValid() && given.site.startsWith(VersionSite::deviceOf(actor) + QLatin1Char('.'));
    const auto isNew = [&](const VersionVector &v) { return ofActor && given.n > v.at(given.site); };
    bool ownNumber = false;
    // (what is deleted is deleted with everything in it that was known here: each of these versions says so)
    VersionVector gone;
    QSet<QString> dead;
    if (deletes) {
        const QStringList items = deletedItems(ops, was, now);
        dead = QSet<QString>(items.begin(), items.end());
    }
    const auto isDead = [&](const QString &key) {
        const QString what = key.mid(2);
        return dead.contains(key.startsWith(QLatin1String("f:")) ? what.section(QLatin1Char('/'), 1, 1) : what) && !key.startsWith(QLatin1String("s:"));
    };
    if (!dead.isEmpty())
        for (const QString &k : keys)
            if (isDead(k))
                gone.merge(c.store.all().vector(k));
    for (const QString &k : keys) {
        Version v = c.store.all().of(k);
        if (k.startsWith(QLatin1String("i:")) || k.startsWith(QLatin1String("s:"))) {
            const QString element = k.startsWith(QLatin1Char('i')) ? was.item(k.mid(2)) : was.section(k.mid(2));
            if (!element.isEmpty())
                c.was.insert(k, QJsonArray{v.v.toJson(), element});
        }
        if (!dead.isEmpty() && isDead(k))
            v.v.merge(gone);
        if (isNew(v.v)) {
            v.v.set(given.site, given.n);
        } else {
            if (!ownNumber)
                ++site.tick;
            ownNumber = true;
            v.v.set(site.name(), site.tick);
        }
        v.by = actor;
        v.at = given.at > 0 ? qMin(given.at, at) : at;
        c.store.set(k, v);
    }
    if (ofActor && given.site == site.name()) // (this device's own change, from before it became the host or while it was apart from one)
        site.tick = qMax(site.tick, given.n);
    c.store.setSite(site);
    c.versions = c.store.all().toJson(keys);
    return c;
}

// ... and a change that a device made while it was apart from this one brings its versions along (they were compared before).
HostSession::Counted HostSession::countedAsGiven(const QJsonObject &given, const QByteArray &before) const
{
    Counted c;
    c.store = m_versions;
    const bool parts = std::any_of(given.constBegin(), given.constEnd(), [](const QJsonValue &) { return true; });
    const IndexParts was(parts ? before : QByteArray());
    for (auto it = given.constBegin(); it != given.constEnd(); ++it) {
        const QString k = it.key();
        Version v;
        if (!Version::fromJson(it.value().toObject().value(QStringLiteral("to")), &v))
            continue;
        if (k.startsWith(QLatin1String("i:")) || k.startsWith(QLatin1String("s:"))) {
            const QString element = k.startsWith(QLatin1Char('i')) ? was.item(k.mid(2)) : was.section(k.mid(2));
            if (!element.isEmpty())
                c.was.insert(k, QJsonArray{m_versions.all().vector(k).toJson(), element});
        }
        c.store.set(k, v);
    }
    c.versions = c.store.all().toJson(given.keys());
    return c;
}

bool HostSession::storeSite(const VersionSite &site, QString *error)
{
    const VersionSite before = m_versions.site();
    m_versions.setSite(site);
    if (safesave::writeFile(m_folder + QStringLiteral("/livesync/state.json"), stateJson(m_seq, m_revs, m_genReserve), error))
        return true;
    m_versions.setSite(before);
    return false;
}

void HostSession::goAlone(const QString &deviceId)
{
    m_solo = true;
    storeSite(m_versions.site());
    const QList<Peer *> peers = m_peers;
    for (Peer *p : peers) {
        if (!m_peers.contains(p) || p->owner.device == deviceId)
            continue;
        send(p, make(QLatin1String(T::BYE)));
        if (p->link)
            p->link->close();
    }
}

void HostSession::setInDoubt(bool on)
{
    m_inDoubt = on;
    m_doubtSince = m_versions.site();
    if (m_started) // (should it not be written now, the next commit writes it)
        safesave::writeFile(m_folder + QStringLiteral("/livesync/state.json"), stateJson(m_seq, m_revs, m_genReserve), nullptr);
}

VersionSite HostSession::doubtSince() const
{
    const VersionSite now = m_versions.site();
    return m_doubtSince.run == now.run ? m_doubtSince : VersionSite{now.device, now.run, 0}; // (a count that began anew is all from after it)
}

void HostSession::noteEarlier(const QJsonObject &was)
{
    for (auto it = was.constBegin(); it != was.constEnd(); ++it) {
        VersionVector v;
        if (VersionVector::fromJson(it.value().toArray().at(0), &v))
            m_earlier[it.key()].prepend({v, it.value().toArray().at(1).toString()});
    }
}

QList<std::pair<VersionVector, QString>> HostSession::earlier(const QString &key)
{
    if (!m_earlierRead) {
        m_earlierRead = true;
        for (const auto &[seq, ms] : std::as_const(m_logSeqs))
            noteEarlier(logEntry(seq).value(QStringLiteral("was")).toObject());
    }
    return m_earlier.value(key);
}

QSet<QString> HostSession::writingHere(const QString &deviceId) const
{
    QSet<QString> out;
    for (const Lock &l : m_locks.locksOfDevice(deviceId))
        if (l.resource.startsWith(QLatin1String("doc:")))
            out.insert(l.resource.mid(4));
    // (0.114.0: what a sync program put there is not what the writer is writing, also when the lock from a moment before is still there: the version of the
    // other devices stands in the project then, and not that one)
    if (m_known)
        out.removeIf([this](const QString &doc) { return m_known->isStrange(doc, m_manifest); });
    return out;
}

bool HostSession::persistReserve(qint64 reserve)
{
    QString err;
    if (!safesave::writeFile(m_folder + QStringLiteral("/livesync/state.json"), stateJson(m_seq, m_revs, reserve), &err))
        return false;
    m_genReserve = reserve;
    return true;
}

bool HostSession::start(QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    if (!m_clock)
        return fail(QStringLiteral("no clock"));
    if (!QDir(m_folder).exists())
        return fail(QStringLiteral("the project folder is not there"));
    const QString projectFile = syncsafe::projectFileIn(m_folder);
    m_indexPath = projectFile.isEmpty() ? QString() : m_folder + QLatin1Char('/') + projectFile;
    if (m_indexPath.isEmpty())
        return fail(QStringLiteral("the folder holds no project file"));
    // an interrupted save: the state before or after it, as at every opening
    const savebatch::Recovery rec = savebatch::recover(m_folder, m_folder + QStringLiteral("/settings/journal.json"), m_folder + QStringLiteral("/settings"));
    if (!rec.unreadable.isEmpty() || rec.waiting())
        return fail(QStringLiteral("an earlier save could not be finished: %1").arg(rec.text()));
    QDir().mkpath(m_folder + QStringLiteral("/livesync/log"));
    const QString statePath = m_folder + QStringLiteral("/livesync/state.json");
    if (QFileInfo::exists(statePath)) {
        QByteArray raw;
        if (!vault::readFile(statePath, &raw))
            return fail(QStringLiteral("the state of Live Sync cannot be read"));
        const QJsonObject o = QJsonDocument::fromJson(raw).object();
        if (o.value(QStringLiteral("v")).toInt() != 1 || o.value(QStringLiteral("p")).toString() != m_uuid)
            return fail(QCoreApplication::translate("qb::collab", "its folder holds files of an earlier sharing of this project (a sync program "
                                                                  "may have put them back). Choose Stop Sharing in the Live Sync menu, then "
                                                                  "share the project again."));
        m_epoch = qint64(o.value(QStringLiteral("epoch")).toDouble(1));
        m_seq = qint64(o.value(QStringLiteral("seq")).toDouble());
        m_genReserve = qint64(o.value(QStringLiteral("genReserve")).toDouble());
        m_revs = toHash(o.value(QStringLiteral("revs")).toObject());
        m_setBacks = o.value(QStringLiteral("setBacks")).toArray();
        m_versions.load(o.value(QStringLiteral("versions")).toObject(), m_usedSite);
        m_inDoubt = o.value(QStringLiteral("doubt")).toBool();
        m_doubtSince = o.contains(QStringLiteral("doubtSince")) ? VersionSite::fromJson(o.value(QStringLiteral("doubtSince")), m_deviceId) : m_versions.site();
        if (m_usedSeq > m_seq && m_usedEpoch >= m_epoch) {
            goOnAfterSetBack();
            if (!safesave::writeFile(statePath, stateJson(m_seq, m_revs, m_genReserve), error))
                return false;
        }
    } else {
        // (the folder was put back from a time when this device had a copy of another host's project: the copy's versions are those of what
        // is in it)
        QJsonObject versions;
        if (QByteArray raw; vault::readFile(m_folder + QStringLiteral("/livesync-replica.json"), &raw))
            if (const QJsonObject o = QJsonDocument::fromJson(raw).object(); o.value(QStringLiteral("p")).toString() == m_uuid && o.value(QStringLiteral("versioned")).toBool())
                versions = o.value(QStringLiteral("versions")).toObject();
        m_versions.load(versions, m_usedSite);
        if (m_usedSeq > 0 && m_usedEpoch >= m_epoch)
            goOnAfterSetBack();
        if (!safesave::writeFile(statePath, stateJson(m_seq, m_revs, m_genReserve), error))
            return false;
    }
    m_locks.setEpoch(m_epoch);
    // a new block of generations at once: nothing of the old one is used again
    const qint64 reserve = m_genReserve;
    m_locks.setGenerationReserve(reserve, [this](qint64 r) { return persistReserve(r); });
    rebuildFromLog();
    // the removals of the last commit are done again (they follow the batch and may have been cut off)
    if (m_seq > 0) {
        const QJsonObject last = logEntry(m_seq);
        for (const QJsonValue &v : last.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            const QString path = f.value(QStringLiteral("path")).toString();
            const QString kind = f.value(QStringLiteral("kind")).toString();
            if (!isAcceptablePath(path) || !(kind == QLatin1String("removeTree") ? classifyTree(path) : classify(path)).replicated())
                continue;
            if (kind == QLatin1String("remove"))
                safesave::removeFile(m_folder + QLatin1Char('/') + path);
            else if (kind == QLatin1String("removeTree") && QFileInfo(m_folder + QLatin1Char('/') + path).isDir())
                pathsafety::removeTreeInside(m_folder + QLatin1Char('/') + path, m_folder);
        }
    }
    QString err;
    Manifest mf;
    if (!Manifest::scan(m_folder, m_folder + QStringLiteral("/livesync/hashes.json"), m_revs, &mf, &err))
        return fail(err);
    m_manifest = mf;
    // (A project from before 0.111.0, or the list of the versions is gone: nobody can say what is newer than what. Everything counts as
    // changed here, and what another copy has beside it as a question.)
    if (m_versions.isLost() || m_versions.isNew()) {
        const bool lost = m_versions.isLost();
        m_versions.everythingNew(allKeys(IndexParts(vault::readOrEmpty(m_indexPath)), manifestPaths()), lost ? m_deviceId : QString(), lost ? m_clock->wallMs() : 0);
        if (!m_versions.tidy(error))
            return false;
        if (!safesave::writeFile(statePath, stateJson(m_seq, m_revs, m_genReserve), error))
            return false;
    }
    if (m_foundSetBack >= 0 && !m_started) { // (documents that the state put back does not name, too)
        QSet<QString> all{QStringLiteral("structure"), QStringLiteral("settings")};
        for (const ManifestEntry &e : std::as_const(m_manifest.entries))
            all.insert(classify(e.path).resource);
        all.remove(QString());
        bool more = false;
        for (const QString &r : std::as_const(all))
            if (!m_revs.contains(r)) {
                m_revs.insert(r, m_seq - m_foundSetBack);
                more = true;
            }
        if (more && !safesave::writeFile(statePath, stateJson(m_seq, m_revs, m_genReserve), error))
            return false;
        for (ManifestEntry &e : m_manifest.entries)
            if (const QString r = classify(e.path).resource; !r.isEmpty())
                e.rev = m_revs.value(r);
    }
    readMarker();
    if (m_known && !compareAtStart(error))
        return false;
    m_started = true;
    return true;
}

// ---------------------------------------------------------------- 0.114.0: another program wrote into the folder (KnownFiles.h)

// every commit of this session, however it is made: the folder has what the list of files says
void HostSession::noteKnown()
{
    m_known->follow(m_manifest);
    m_known->stateIs(m_epoch, m_seq);
    rememberProjectFile();
}

void HostSession::rememberProjectFile()
{
    const ManifestEntry *e = m_manifest.find(QFileInfo(m_indexPath).fileName());
    if (!e || e->sha256 == m_indexSha)
        return;
    m_indexSha = e->sha256;
    for (const Recent &r : std::as_const(m_recent))
        if (r.hash == e->sha256) {
            m_indexBytes = r.bytes; // (shared, not copied)
            return;
        }
    QFile f(m_indexPath);
    m_indexBytes = f.size() <= 32 * 1024 * 1024 && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool HostSession::compareAtStart(QString *error)
{
    m_foundAtStart = KnownFiles::Strangers();
    const bool back = m_foundSetBack >= 0 || m_known->epoch() > m_epoch || (m_known->epoch() == m_epoch && m_known->seq() > m_seq);
    const auto follow = [&] {
        m_known->follow(m_manifest);
        m_known->stateIs(m_epoch, m_seq);
        rememberProjectFile();
        return true;
    };
    // (nothing is known yet; or the whole folder was put back, which start() has dealt with; or the session goes on after a failed save)
    if (m_known->isNew() || back || m_started)
        return follow();
    // What this device itself wrote and did not note any more (the program ended just then): the commits since, and a job on a document's snapshots.
    QSet<QString> own;
    QStringList ownTrees;
    for (qint64 s = qMax<qint64>(m_known->epoch() == m_epoch ? m_known->seq() + 1 : 1, m_seq - kKeepCommits); s <= m_seq; ++s)
        for (const QJsonValue &v : logEntry(s).value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            own.insert(f.value(QStringLiteral("path")).toString());
            if (f.value(QStringLiteral("kind")).toString() == QLatin1String("removeTree"))
                ownTrees << f.value(QStringLiteral("path")).toString() + QLatin1Char('/');
        }
    const QJsonObject job = QJsonDocument::fromJson(vault::readOrEmpty(m_folder + QStringLiteral("/livesync/job-pending.json"))).object();
    const QString jobOn = job.value(QStringLiteral("doc")).toString();
    // While Live Sync was off, the project was a project as any other here (recordOfflineBase): what was changed since then is the writer's own work,
    // what was another one then already is not.
    const bool wasOff = QFileInfo::exists(offlineBasePath(m_folder));
    const QJsonObject base = wasOff ? QJsonDocument::fromJson(vault::readOrEmpty(offlineBasePath(m_folder))).object().value(QStringLiteral("files")).toObject() : QJsonObject();
    const auto mine = [&](const QString &path, const QString &sha) {
        const PathInfo info = classify(path);
        if (own.contains(path) || std::any_of(ownTrees.begin(), ownTrees.end(), [&](const QString &t) { return path.startsWith(t); }))
            return true;
        if (!job.isEmpty() && (info.kind == PathKind::Index || info.id == jobOn))
            return true;
        return wasOff && base.value(path).toObject().value(QStringLiteral("sha")).toString() != sha;
    };
    Manifest here;
    KnownFiles::Strangers found;
    if (!m_known->look(m_folder, m_folder + QStringLiteral("/livesync/hashes.json"), {}, &here, &found, mine)) {
        if (error)
            *error = QStringLiteral("the project's files cannot be read now");
        return false;
    }
    for (QStringList *l : {&found.older, &found.other, &found.gone})
        l->removeIf([&](const QString &path) {
            const ManifestEntry *e = here.find(path);
            return mine(path, e ? e->sha256 : QString());
        });
    if (!found.aside.isEmpty() || !found.held.isEmpty()) // (they are no files of the project any more)
        m_manifest.entries.removeIf([&](const ManifestEntry &e) { return !here.find(e.path); });
    if (!found.isEmpty() && !takeStrangers(found, here, error))
        return false;
    m_foundAtStart = found;
    return follow();
}

bool HostSession::takeStrangers(const KnownFiles::Strangers &found, const Manifest &here, QString *error)
{
    const auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    for (const QString &path : found.other) // (a question will show it, as soon as another device has the other version)
        if (KnownFiles::keep(m_folder, path).isEmpty())
            return fail(QStringLiteral("a file that another program wrote could not be kept"));
    if (!m_versions.tidy(error))
        return false;
    VersionStore marked = m_versions;
    marked.setApart(KnownFiles::keysOf(found.older + found.gone, m_folder, m_versions.all()), KnownFiles::keysOf(found.other, m_folder, m_versions.all()), m_deviceId, m_clock->wallMs());
    // A number without an entry in the log: a device that asks for it is told that there is a gap, and compares all it has with the list of files, also one
    // of an earlier version.
    const qint64 seq = m_seq + 1;
    QHash<QString, qint64> revs = m_revs;
    QSet<QString> bumped;
    for (const QString &path : found.all()) {
        const PathInfo info = classify(path);
        if (info.kind == PathKind::Index)
            for (auto it = m_revs.constBegin(); it != m_revs.constEnd(); ++it)
                bumped.insert(it.key());
        else if (!info.resource.isEmpty())
            bumped.insert(info.resource);
    }
    for (const QString &r : std::as_const(bumped))
        revs[r] = m_revs.value(r) + 1;
    if (!safesave::writeFile(m_folder + QStringLiteral("/livesync/state.json"), stateJson(seq, revs, m_genReserve, marked), error))
        return false;
    m_seq = seq;
    m_revs = revs;
    m_versions = marked;
    const QStringList all = found.all();
    const QSet<QString> changed(all.begin(), all.end());
    m_manifest.entries.removeIf([&](const ManifestEntry &e) { return changed.contains(e.path); });
    for (const QString &path : all)
        if (const ManifestEntry *e = here.find(path))
            m_manifest.entries << *e;
    std::sort(m_manifest.entries.begin(), m_manifest.entries.end(), [](const ManifestEntry &a, const ManifestEntry &b) { return a.path < b.path; });
    for (ManifestEntry &e : m_manifest.entries)
        if (const QString r = classify(e.path).resource; !r.isEmpty())
            e.rev = m_revs.value(r);
    m_known->take(found, here);
    m_known->stateIs(m_epoch, m_seq);
    return true;
}

bool HostSession::lookForStrangers(const QStringList &docs)
{
    if (!m_known || m_known->isNew() || !m_started || m_broken || !m_acceptCommits)
        return false;
    keepProjectFile();
    Manifest here;
    KnownFiles::Strangers found;
    if (!m_known->look(m_folder, m_folder + QStringLiteral("/livesync/hashes.json"), docs, &here, &found))
        return false;
    // (the project file while the host runs: an older one is dealt with above; another one is what the host's own program wrote and tells with the next commit)
    const auto isIndex = [](const QString &p) { return classify(p).kind == PathKind::Index; };
    for (QStringList *l : {&found.older, &found.other, &found.gone})
        l->removeIf(isIndex);
    if (found.isEmpty()) {
        if (!found.aside.isEmpty())
            emit strangersFound(found);
        return false;
    }
    QString err;
    if (!takeStrangers(found, here, &err)) {
        std::fprintf(stderr, "Live Sync: files that another program wrote in the project's folder could not be dealt with: %s\n", qPrintable(err));
        return false;
    }
    emit strangersFound(found);
    for (Peer *q : std::as_const(m_peers))
        if (q->joined)
            sendError(q, QStringLiteral("GAP"), QString());
    return true;
}

// The host works on the project file as it lies on the drive. When a sync program put an older one there, the next change would be made on that one, and
// every title, place, and new document since then would be gone on all devices. The host has its last one in memory and puts it back.
bool HostSession::keepProjectFile()
{
    if (!m_known || m_indexBytes.isEmpty())
        return true;
    const QString name = QFileInfo(m_indexPath).fileName();
    const QString is = Manifest::fileSha256(m_indexPath, nullptr);
    const ManifestEntry *e = m_manifest.find(name);
    if (!e || is == e->sha256 || (!is.isEmpty() && !m_known->isOwn(name, is)) || QString::fromLatin1(QCryptographicHash::hash(m_indexBytes, QCryptographicHash::Sha256).toHex()) != e->sha256)
        return true;
    for (int tries = 0;; ++tries) {
        QSaveFile f(m_indexPath); // (as it was on the drive: encrypted already in an encrypted project)
        if (f.open(QIODevice::WriteOnly) && safesave::writeRaw(f, m_indexBytes) == m_indexBytes.size() && safesave::commit(f))
            break;
        if (f.error() == QFileDevice::RenameError && tries < 20) { // (Windows: the other program still has it open; safesave::writeFile does the same)
            QThread::msleep(50);
            continue;
        }
        std::fprintf(stderr, "Live Sync: the project file, set back by another program, could not be put right: %s\n", qPrintable(f.errorString()));
        return false;
    }
    KnownFiles::Strangers found;
    found.older << name;
    emit strangersFound(found);
    return true;
}

// (0.111.0) The project folder is an older copy of itself (a backup or a sync program put it back). Its numbers would be given a second
// time, for other texts: a device that had counted further would take the new changes for ones it has, and keep a text that nobody else
// has, or write over a newer one. So the count goes on after the highest number ever used, for the commits and for every document.
void HostSession::goOnAfterSetBack()
{
    const qint64 at = m_seq, next = m_usedSeq + 1;
    for (const QString &n : QDir(m_folder + QStringLiteral("/livesync/log")).entryList({QStringLiteral("*.json")}, QDir::Files)) {
        bool ok = false;
        if (n.left(n.size() - 5).toLongLong(&ok) > at && ok) // (a copy that was laid over the newer folder)
            safesave::removeFile(m_folder + QStringLiteral("/livesync/log/") + n);
    }
    safesave::removeFile(m_folder + QStringLiteral("/livesync/hashes.json"));
    for (auto it = m_revs.begin(); it != m_revs.end(); ++it)
        it.value() += next - at;
    m_seq = next;
    m_genReserve += 1000000;
    m_setBacks.append(QJsonArray{double(at), double(m_usedSeq), double(m_usedEpoch)});
    while (m_setBacks.size() > 20)
        m_setBacks.removeFirst();
    m_foundSetBack = at;
}

// 0.99.0 (AU-18): after a failed save the host used to refuse every commit until the program was restarted. Now, at most every 30
// seconds (when a request comes in), the interrupted save is finished or undone as at an opening and the state is read again; the
// host takes commits again when that works.
bool HostSession::tryRecoverStorage()
{
    if (!m_broken)
        return true;
    if (m_clock->now() < m_nextRecover)
        return false;
    m_nextRecover = m_clock->now() + kRecoverEveryMs;
    QString why;
    if (!start(&why)) {
        emit storageFailed(why);
        return false;
    }
    m_broken = false;
    emit storageRecovered();
    return true;
}

QString HostSession::offlineBasePath(const QString &folder) { return folder + QStringLiteral("/livesync/offline-base.json"); }
static QString offlineIndexPath(const QString &folder) { return folder + QStringLiteral("/livesync/offline-base.qbx"); }

bool HostSession::recordOfflineBase(const QString &folder, QString *error)
{
    const QString path = offlineBasePath(folder);
    if (QFileInfo::exists(path))
        return true; // (an earlier opening without Live Sync: the others still have the state from before it)
    Manifest mf;
    if (!Manifest::scan(folder, folder + QStringLiteral("/livesync/hashes.json"), {}, &mf, error))
        return false;
    QJsonObject files;
    for (const ManifestEntry &e : mf.entries)
        files.insert(e.path, QJsonObject{{QStringLiteral("sha"), e.sha256}, {QStringLiteral("size"), double(e.size)}});
    QDir().mkpath(QFileInfo(path).absolutePath());
    for (const ManifestEntry &e : mf.entries)
        if (QByteArray index; classify(e.path).kind == PathKind::Index && vault::readFile(folder + QLatin1Char('/') + e.path, &index)
            && !safesave::writeFile(offlineIndexPath(folder), index, error))
            return false;
    return safesave::writeFile(path, QJsonDocument(QJsonObject{{QStringLiteral("v"), 1}, {QStringLiteral("files"), files}}).toJson(QJsonDocument::Compact),
                               error);
}

int HostSession::publishOfflineChanges(const QString &actor, QString *error, QStringList *changedFiles)
{
    const QString basePath = offlineBasePath(m_folder);
    if (!m_started || !QFileInfo::exists(basePath))
        return 0;
    const QJsonObject base = QJsonDocument::fromJson(vault::readOrEmpty(basePath)).object().value(QStringLiteral("files")).toObject();
    // what differs from the list: new or changed files (m_manifest was made from the folder by start) and files that are gone
    QStringList puts, removes;
    for (const ManifestEntry &e : m_manifest.entries) {
        const QJsonObject b = base.value(e.path).toObject();
        if (b.value(QStringLiteral("sha")).toString() != e.sha256 || qint64(b.value(QStringLiteral("size")).toDouble(-1)) != e.size)
            puts << e.path;
    }
    for (auto it = base.begin(); it != base.end(); ++it)
        if (!m_manifest.find(it.key()) && isAcceptablePath(it.key()) && classify(it.key()).replicated())
            removes << it.key();
    if (puts.isEmpty() && removes.isEmpty()) {
        safesave::removeFile(basePath);
        safesave::removeFile(offlineIndexPath(m_folder));
        return 0;
    }
    if (m_broken && !tryRecoverStorage()) {
        if (error)
            *error = QStringLiteral("the host's storage is not in order");
        return -1;
    }
    // one commit of this device: the files are in place already; the state and the log record are written together
    const qint64 newSeq = m_seq + 1;
    QHash<QString, qint64> newRevs = m_revs;
    QJsonObject changedRevs;
    QSet<QString> bumped;
    for (const QString &path : puts + removes) {
        const QString r = classify(path).resource;
        if (!r.isEmpty() && !bumped.contains(r)) {
            bumped.insert(r);
            newRevs[r] = m_revs.value(r) + 1;
            changedRevs.insert(r, double(newRevs.value(r)));
        }
    }
    const qint64 at = m_clock->wallMs();
    const QString opId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!m_versions.tidy(error))
        return -1;
    // what was changed in the binder: against the project file as it was when Live Sync went off (a list of 0.110.0 has none: everything)
    const QByteArray indexNow = vault::readOrEmpty(m_indexPath), indexThen = vault::readOrEmpty(offlineIndexPath(m_folder));
    QString diffError;
    const OpList ops = indexThen.isEmpty() || !puts.contains(QFileInfo(m_indexPath).fileName()) ? OpList() : diffIndex(indexThen, indexNow, &diffError);
    Counted count = counted(ops, puts + removes, indexThen, indexNow, actor, at);
    if (puts.contains(QFileInfo(m_indexPath).fileName()) && (indexThen.isEmpty() || !diffError.isEmpty())) {
        VersionSite site = m_versions.site();
        ++site.tick;
        count.store.setSite(site);
        const QStringList all = allKeys(IndexParts(indexNow), {});
        for (const QString &k : all) {
            Version v = m_versions.all().of(k);
            v.v.set(site.name(), site.tick);
            v.by = actor;
            v.at = at;
            count.store.set(k, v);
        }
        count.versions = count.store.all().toJson(count.versions.keys() + all);
    }
    QJsonArray logFiles;
    for (const QString &path : puts)
        logFiles.append(QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("put")}});
    for (const QString &path : removes)
        logFiles.append(QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}});
    const QJsonObject logEntryJson{{QStringLiteral("seq"), double(newSeq)},       {QStringLiteral("opId"), opId},
                                   {QStringLiteral("actor"), actor},              {QStringLiteral("at"), double(at)},
                                   {QStringLiteral("ops"), QJsonArray()},         {QStringLiteral("files"), logFiles},
                                   {QStringLiteral("revs"), changedRevs},         {QStringLiteral("offline"), true},
                                   {QStringLiteral("versions"), count.versions},  {QStringLiteral("was"), count.was}};
    QString err;
    savebatch::Batch batch(m_folder, m_folder + QStringLiteral("/settings/journal.json"));
    bool staged = batch.stage(m_folder + QStringLiteral("/livesync/state.json"), stateJson(newSeq, newRevs, m_genReserve, count.store), QStringLiteral("state"),
                              QStringLiteral("Live Sync"), &err);
    if (staged)
        staged = batch.stage(logPath(newSeq), QJsonDocument(logEntryJson).toJson(QJsonDocument::Compact), QStringLiteral("log"), QStringLiteral("Live Sync"), &err);
    if (!staged || !batch.commit(&err)) {
        if (!staged)
            batch.drop();
        else
            m_broken = true;
        if (error)
            *error = err;
        return -1;
    }
    m_seq = newSeq;
    m_revs = newRevs;
    m_versions = count.store;
    for (ManifestEntry &e : m_manifest.entries) {
        const QString r = classify(e.path).resource;
        if (!r.isEmpty() && bumped.contains(r))
            e.rev = m_revs.value(r);
    }
    StoredResult sr;
    sr.seq = newSeq;
    sr.wallMs = at;
    m_ops.insert(opId, sr);
    m_opOrder << std::make_pair(newSeq, opId);
    m_logSeqs << std::make_pair(newSeq, at);
    // (nobody is connected this early as a rule; a device that joins later gets the commit from the log)
    QJsonArray eventFiles;
    for (const QString &path : puts) {
        const ManifestEntry *e = m_manifest.find(path);
        const QString r = classify(path).resource;
        eventFiles.append(QJsonObject{{QStringLiteral("path"), path},
                                      {QStringLiteral("kind"), QStringLiteral("put")},
                                      {QStringLiteral("hash"), e ? e->sha256 : QString()},
                                      {QStringLiteral("size"), double(e ? e->size : 0)},
                                      {QStringLiteral("rev"), double(r.isEmpty() ? 0 : m_revs.value(r))}});
    }
    for (const QString &path : removes)
        eventFiles.append(QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}});
    QJsonObject ev = make(QLatin1String(T::COMMIT_EVENT), m_uuid);
    ev.insert(QStringLiteral("epoch"), double(m_epoch));
    ev.insert(QStringLiteral("seq"), double(newSeq));
    ev.insert(QStringLiteral("opId"), opId);
    ev.insert(QStringLiteral("actor"), actor);
    ev.insert(QStringLiteral("actorName"), m_hostName);
    ev.insert(QStringLiteral("ops"), QJsonArray());
    ev.insert(QStringLiteral("files"), eventFiles);
    ev.insert(QStringLiteral("revs"), changedRevs);
    ev.insert(QStringLiteral("versions"), count.versions);
    ev.insert(QStringLiteral("derived"), QJsonObject());
    for (Peer *q : m_peers)
        sendEvent(q, ev);
    safesave::removeFile(basePath);
    safesave::removeFile(offlineIndexPath(m_folder));
    if (changedFiles)
        *changedFiles = puts;
    emit committed(newSeq, opId, actor);
    return int(puts.size() + removes.size());
}

bool HostSession::publishProjectFile(const QString &knownSha, qint64 knownSize, QString *error)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    if (m_broken && !tryRecoverStorage()) // (a save that failed after its journal: the journal is not overwritten)
        return fail(QStringLiteral("the host's storage is not in order"));
    if (!m_acceptCommits)
        return fail(QStringLiteral("the host takes no commits just now"));
    const QString name = QFileInfo(m_indexPath).fileName();
    qint64 size = knownSize;
    QString sha = knownSha;
    if (sha.isEmpty() || size < 0) // (not known by the caller: read from the file)
        sha = Manifest::fileSha256(m_folder + QLatin1Char('/') + name, &size);
    if (sha.isEmpty())
        return fail(QStringLiteral("the project file cannot be read"));
    // (0.111.0: and what the backend writes together with it, the list of the documents: before, nobody was told of that one, and a device
    // that needed it was sent bytes that did not fit, again and again, until Live Sync stopped there)
    QList<ManifestEntry> written;
    const auto take = [&](const QString &path, const QString &hash, qint64 bytes) {
        const ManifestEntry *old = m_manifest.find(path);
        if (hash.isEmpty() || (old && old->sha256 == hash && old->size == bytes))
            return; // (the replicas have this file)
        ManifestEntry e;
        e.path = path;
        e.size = bytes;
        e.sha256 = hash;
        written << e;
    };
    take(name, sha, size);
    for (const QString &d : m_backend ? m_backend->derivedPaths() : QStringList())
        if (qint64 bytes = 0; QFileInfo::exists(m_folder + QLatin1Char('/') + d)) {
            const QString hash = Manifest::fileSha256(m_folder + QLatin1Char('/') + d, &bytes);
            take(d, hash, bytes);
        }
    return written.isEmpty() || commitOfJob(written, {}, false, error);
}

// A commit of the host's own that changes nothing which is counted: files that are what they were, written anew.
bool HostSession::commitOfJob(const QList<ManifestEntry> &written, const std::function<bool(savebatch::Batch &, QString *)> &stage, bool same, QString *error,
                              const QStringList &removed)
{
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    QJsonArray logFiles, eventFiles;
    for (const ManifestEntry &e : written) {
        logFiles.append(QJsonObject{{QStringLiteral("path"), e.path}, {QStringLiteral("kind"), QStringLiteral("put")}});
        eventFiles.append(QJsonObject{{QStringLiteral("path"), e.path}, {QStringLiteral("kind"), QStringLiteral("put")}, {QStringLiteral("hash"), e.sha256},
                                      {QStringLiteral("size"), double(e.size)}, {QStringLiteral("rev"), 0}});
    }
    for (const QString &path : removed) {
        logFiles.append(QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}});
        eventFiles.append(QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("remove")}});
    }
    const qint64 newSeq = m_seq + 1;
    const qint64 at = m_clock->wallMs();
    const QString opId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject logEntry{{QStringLiteral("seq"), double(newSeq)},
                         {QStringLiteral("opId"), opId},
                         {QStringLiteral("actor"), QStringLiteral("host")},
                         {QStringLiteral("at"), double(at)},
                         {QStringLiteral("ops"), QJsonArray()},
                         {QStringLiteral("files"), logFiles},
                         {QStringLiteral("revs"), QJsonObject()},
                         {QStringLiteral("job"), true}};
    if (same)
        logEntry.insert(QStringLiteral("same"), true);
    QString err;
    savebatch::Batch batch(m_folder, m_folder + QStringLiteral("/settings/journal.json"));
    bool staged = !stage || stage(batch, &err);
    if (staged)
        staged = batch.stage(m_folder + QStringLiteral("/livesync/state.json"), stateJson(newSeq, m_revs, m_genReserve), QStringLiteral("state"), QStringLiteral("Live Sync"), &err);
    if (staged)
        staged = batch.stage(logPath(newSeq), QJsonDocument(logEntry).toJson(QJsonDocument::Compact), QStringLiteral("log"), QStringLiteral("Live Sync"), &err);
    if (!staged || !batch.commit(&err)) {
        if (!staged)
            batch.drop();
        else
            m_broken = true;
        return fail(err);
    }
    m_seq = newSeq;
    for (const ManifestEntry &e : written) {
        auto it = std::lower_bound(m_manifest.entries.begin(), m_manifest.entries.end(), e.path, [](const ManifestEntry &x, const QString &s) { return x.path < s; });
        if (it != m_manifest.entries.end() && it->path == e.path)
            *it = e;
        else
            m_manifest.entries.insert(it, e);
    }
    for (const QString &path : removed) // (after the batch: cut off here, such a file names a device that the project's own file calls taken off)
        safesave::removeFile(m_folder + QLatin1Char('/') + path);
    if (!removed.isEmpty())
        m_manifest.entries.removeIf([&](const ManifestEntry &e) { return removed.contains(e.path); });
    StoredResult sr;
    sr.seq = newSeq;
    sr.wallMs = at;
    m_ops.insert(opId, sr);
    m_opOrder << std::make_pair(newSeq, opId);
    m_logSeqs << std::make_pair(newSeq, at);
    QJsonObject ev = make(QLatin1String(T::COMMIT_EVENT), m_uuid);
    ev.insert(QStringLiteral("epoch"), double(m_epoch));
    ev.insert(QStringLiteral("seq"), double(newSeq));
    ev.insert(QStringLiteral("opId"), opId);
    ev.insert(QStringLiteral("actor"), QStringLiteral("host"));
    ev.insert(QStringLiteral("actorName"), m_hostName);
    ev.insert(QStringLiteral("ops"), QJsonArray());
    ev.insert(QStringLiteral("files"), eventFiles);
    ev.insert(QStringLiteral("revs"), QJsonObject());
    ev.insert(QStringLiteral("derived"), QJsonObject());
    if (same)
        ev.insert(QStringLiteral("same"), true);
    for (Peer *q : m_peers)
        sendEvent(q, ev);
    emit committed(newSeq, opId, QStringLiteral("host"));
    return true;
}

bool HostSession::replaceSealed(const QList<Resealed> &files, int *replaced, QString *error)
{
    if (replaced)
        *replaced = 0;
    auto fail = [&](const QString &w) {
        if (error)
            *error = w;
        return false;
    };
    if (m_broken && !tryRecoverStorage())
        return fail(QStringLiteral("the host's storage is not in order"));
    if (!m_acceptCommits)
        return fail(QStringLiteral("the host takes no commits just now"));
    // (what the backend holds back of the project file is written first; its file is another one then, and not replaced here)
    if (m_backend && std::any_of(files.begin(), files.end(), [](const Resealed &r) { return classify(r.path).kind == PathKind::Index; })
        && !m_backend->flushPending(true, error))
        return false;
    QList<ManifestEntry> written;
    QList<const Resealed *> taken;
    QStringList paths;
    for (const Resealed &r : files) {
        const ManifestEntry *now = m_manifest.find(r.path);
        // (written by somebody meanwhile: what is written now is encrypted to the right keys anyway)
        if (!now || now->sha256 != r.was || paths.contains(r.path) || syncsafe::changedSince(r.read, m_folder + QLatin1Char('/') + r.path))
            continue;
        ManifestEntry e = *now;
        e.sha256 = QString::fromLatin1(r.known.sha);
        e.size = r.known.size;
        written << e;
        taken << &r;
        paths << r.path;
    }
    if (written.isEmpty())
        return true;
    const auto stage = [&](savebatch::Batch &batch, QString *err) {
        for (qsizetype i = 0; i < paths.size(); ++i)
            if (!batch.stageSealed(m_folder + QLatin1Char('/') + paths.at(i), taken.at(i)->file, paths.at(i), QStringLiteral("Live Sync"), err, &taken.at(i)->known))
                return false;
        return true;
    };
    if (!commitOfJob(written, stage, true, error))
        return false;
    if (m_backend)
        m_backend->sameContentWritten(paths);
    if (replaced)
        *replaced = int(written.size());
    return true;
}

bool HostSession::changeMarker(const QByteArray &content, QString *error) { return changePlain({{crypto::markerName(), content}}, error); }

bool HostSession::changePlain(const QMap<QString, QByteArray> &files, QString *error)
{
    if (m_broken && !tryRecoverStorage()) {
        if (error)
            *error = QStringLiteral("the host's storage is not in order");
        return false;
    }
    if (!m_acceptCommits) {
        if (error)
            *error = QStringLiteral("the host takes no commits just now");
        return false;
    }
    QList<ManifestEntry> written;
    QStringList removed;
    for (auto it = files.begin(); it != files.end(); ++it) {
        const ManifestEntry *now = m_manifest.find(it.key());
        if (it.value().isNull()) {
            if (now)
                removed << it.key();
            continue;
        }
        ManifestEntry e;
        e.path = it.key();
        e.size = it.value().size();
        e.sha256 = QString::fromLatin1(QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex());
        if (!now || now->sha256 != e.sha256)
            written << e;
    }
    if (written.isEmpty() && removed.isEmpty())
        return true;
    const auto stage = [&](savebatch::Batch &batch, QString *err) {
        for (const ManifestEntry &e : written)
            if (!batch.stage(m_folder + QLatin1Char('/') + e.path, files.value(e.path), e.path, QStringLiteral("Live Sync"), err))
                return false;
        return true;
    };
    if (!commitOfJob(written, stage, false, error, removed))
        return false;
    readMarker();
    return true;
}

void HostSession::readMarker()
{
    const crypto::ProjectSettings s = crypto::settingsOf(m_folder);
    m_hasServers = !s.recipients.servers.isEmpty();
    m_hasKeySet = s.encryptedProject && !s.keySet.isEmpty();
    const auto refuse = [&](const char *cap, const QString &text) { // (a device that does not know of this would write files that others cannot read)
        for (Peer *p : QList<Peer *>(m_peers))
            if (m_peers.contains(p) && p->joined && !p->caps.contains(QLatin1String(cap))) {
                sendError(p, QStringLiteral("UNSUPPORTED_VERSION"), QString(), text);
                p->link->close(QStringLiteral("UNSUPPORTED_VERSION"));
            }
    };
    if (m_hasServers)
        refuse(kCapServerKeys, tooOldForServerKeys());
    if (m_hasKeySet)
        refuse(kCapProjectKeys, tooOldForProjectKeys());
}

void HostSession::endConnectionsOf(const QStringList &deviceIds)
{
    for (Peer *p : QList<Peer *>(m_peers))
        if (m_peers.contains(p) && p->joined && p->link && deviceIds.contains(p->owner.device))
            p->link->close(QStringLiteral("ROLE_CHANGED"));
}

QString HostSession::tooOldForServerKeys()
{
    return QCoreApplication::translate("qb::collab", "This encrypted project is on a server. That needs Quillbinder 0.112 or newer on every device.");
}

QString HostSession::tooOldForProjectKeys()
{
    return QCoreApplication::translate("qb::collab", "This encrypted project has keys of its own. That needs Quillbinder 0.113 or newer on every device.");
}

QStringList HostSession::tooOldFor(const QString &cap) const
{
    QStringList names;
    for (const Peer *p : m_peers)
        if (p->joined && !p->caps.contains(cap) && !names.contains(p->name))
            names << p->name;
    return names;
}

void HostSession::stop()
{
    if (m_backend && m_started) {
        QString why;
        m_backend->flushPending(true, &why); // what the backend holds back is written and told before the connections end
    }
    const QList<Peer *> peers = m_peers;
    for (Peer *p : peers) {
        send(p, make(QLatin1String(T::BYE)));
        if (p->link)
            p->link->close();
    }
    m_started = false;
}

void HostSession::setAcceptingCommits(bool on)
{
    m_acceptCommits = on;
    if (m_backend)
        m_backend->hold(!on);
}

void HostSession::settle()
{
    QString why;
    if (m_backend && m_started && m_acceptCommits && !m_backend->settle(&why))
        std::fprintf(stderr, "Live Sync: what the host still had to write was not written before the hosting goes on: %s\n", qPrintable(why));
}

void HostSession::setEpoch(qint64 e)
{
    m_epoch = e;
    m_locks.setEpoch(e);
}

Manifest HostSession::manifest() const
{
    Manifest m = m_manifest;
    m.epoch = m_epoch;
    m.seq = m_seq;
    m.revs = m_revs;
    for (ManifestEntry &e : m.entries) {
        const PathInfo i = classify(e.path);
        e.rev = i.resource.isEmpty() ? 0 : m_revs.value(i.resource);
    }
    return m;
}

QJsonObject HostSession::logEntry(qint64 seq) const
{
    QByteArray raw;
    if (!vault::readFile(logPath(seq), &raw))
        return QJsonObject();
    return QJsonDocument::fromJson(raw).object();
}

bool HostSession::changedSince(qint64 seq, const QString &butDevice, const QSet<QString> &ofService, QSet<QString> *keys) const
{
    if (m_seq - seq > 50) // (its own session is a moment behind, not more)
        return false;
    for (qint64 s = seq + 1; s <= m_seq; ++s) {
        const QJsonObject e = logEntry(s);
        if (e.isEmpty())
            return false;
        if (e.value(QStringLiteral("actor")).toString() == butDevice && !ofService.contains(e.value(QStringLiteral("opId")).toString()))
            continue;
        const QStringList l = e.value(QStringLiteral("versions")).toObject().keys();
        keys->unite(QSet<QString>(l.begin(), l.end()));
    }
    return true;
}

void HostSession::rebuildFromLog()
{
    m_ops.clear();
    m_opOrder.clear();
    m_logSeqs.clear();
    QList<qint64> seqs;
    for (const QString &n : QDir(m_folder + QStringLiteral("/livesync/log")).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        bool ok = false;
        const qint64 s = n.left(n.size() - 5).toLongLong(&ok);
        if (ok)
            seqs << s;
    }
    std::sort(seqs.begin(), seqs.end());
    m_horizon = seqs.isEmpty() ? m_seq : seqs.first() - 1; // what was pruned (or never kept) is older than this
    if (seqs.isEmpty() || seqs.first() <= 1)
        m_horizon = 0;
    for (qint64 s : seqs) {
        const QJsonObject e = logEntry(s);
        const QString opId = e.value(QStringLiteral("opId")).toString();
        const qint64 at = qint64(e.value(QStringLiteral("at")).toDouble());
        m_logSeqs << std::make_pair(s, at);
        if (opId.isEmpty())
            continue;
        StoredResult r;
        r.seq = s;
        r.revs = e.value(QStringLiteral("revs")).toObject();
        r.wallMs = at;
        m_ops.insert(opId, r);
        m_opOrder << std::make_pair(s, opId);
    }
}

void HostSession::pruneLog()
{
    const qint64 now = m_clock->wallMs();
    const qint64 maxAge = kKeepDays * 24 * 3600 * 1000;
    while (m_logSeqs.size() > kKeepCommits && now - m_logSeqs.first().second > maxAge) {
        const qint64 s = m_logSeqs.takeFirst().first;
        safesave::removeFile(logPath(s));
        while (!m_opOrder.isEmpty() && m_opOrder.first().first <= s)
            m_ops.remove(m_opOrder.takeFirst().second);
        m_horizon = qMax(m_horizon, s);
    }
    // blobs that came in and were not used any more
    const qint64 cutoff = QDateTime::currentMSecsSinceEpoch() - 3600 * 1000;
    for (const QString &h : m_incoming.hashes())
        if (QFileInfo(m_incoming.path(h)).lastModified().toMSecsSinceEpoch() < cutoff)
            m_incoming.remove(h);
    m_incoming.dropStalePartials(cutoff);
}

// ---------------------------------------------------------------- connections

namespace {
constexpr int kGraceQueueMax = 256; // requests kept while the grace runs; more are answered HOST_BUSY
}

void HostSession::setLockGrace(qint64 ms, const QStringList &held)
{
    m_graceAll = false;
    m_graceHeld = held;
    if (held.isEmpty())
        ms = 0; // (nothing was locked: nobody is on the way back)
    m_lockGraceUntil = ms > 0 && m_clock ? m_clock->now() + ms : 0;
    if (!m_lockGraceUntil)
        endLockGrace();
}

bool HostSession::graceHolds(const QStringList &resources) const
{
    if (!inLockGrace())
        return false;
    if (m_graceAll)
        return true;
    for (const QString &r : resources)
        for (const QString &h : m_graceHeld)
            if (conflicts(r, h))
                return true;
    return false;
}

void HostSession::setLockGrace(qint64 ms)
{
    m_graceAll = true;
    m_graceHeld.clear();
    m_lockGraceUntil = ms > 0 && m_clock ? m_clock->now() + ms : 0;
    if (!m_lockGraceUntil)
        endLockGrace();
}

bool HostSession::inLockGrace() const { return m_lockGraceUntil && m_clock && m_clock->now() < m_lockGraceUntil; }

void HostSession::endLockGrace()
{
    m_lockGraceUntil = 0;
    const QList<GraceWait> waiting = m_graceQueue;
    m_graceQueue.clear();
    for (const GraceWait &w : waiting) // in the order they came; a device that is gone meanwhile is not answered
        if (Peer *p = peerByOwner(w.owner)) {
            if (w.edit)
                onEditRequest(p, w.message);
            else
                onLockRequest(p, w.message);
        }
}

int HostSession::adoptLocks(const QJsonArray &table)
{
    const int n = m_locks.adopt(table);
    if (n > 0)
        broadcastLocks();
    return n;
}

void HostSession::renameDevice(const QString &deviceId, const QString &name)
{
    const QString clean = name.left(100);
    if (clean.isEmpty())
        return;
    bool changed = false;
    for (Peer *p : m_peers)
        if (p->owner.device == deviceId && p->name != clean) {
            p->name = clean;
            changed = true;
        }
    changed = m_locks.renameDevice(deviceId, clean) > 0 || changed;
    if (changed) {
        broadcastLocks();
        emit locksChanged();
    }
}

void HostSession::closeDevice(const QString &deviceId, const QString &code)
{
    const QList<Peer *> peers = m_peers;
    for (Peer *p : peers)
        if (p->owner.device == deviceId && p->link)
            p->link->close(code);
}

void HostSession::refreshRoles()
{
    bool changed = false;
    for (const Lock &l : m_locks.all()) {
        if (roleOf(l.owner.device) == Role::Editor || !m_locks.release(l.owner, l.resource))
            continue;
        changed = true;
        for (Peer *p : peersOfOwner(l.owner))
            send(p, make(QLatin1String(T::LOCK_REVOKED), m_uuid, object({{QStringLiteral("resource"), l.resource}, {QStringLiteral("reason"), QStringLiteral("access")}})));
        grantWaiting(l.resource);
    }
    const QList<Peer *> peers = m_peers; // (closing a connection takes it out of the list)
    for (Peer *p : peers) {
        if (!m_peers.contains(p) || !p->hello)
            continue;
        const Role r = roleOf(p->owner.device);
        if (r == p->role)
            continue;
        p->role = r;
        m_requests.dropOf(p->owner);
        if (r == Role::None)
            sendError(p, QStringLiteral("NO_ACCESS"), QString());
        if (p->link)
            p->link->close(r == Role::None ? QStringLiteral("NO_ACCESS") : QStringLiteral("ROLE_CHANGED"));
    }
    if (changed)
        broadcastLocks();
}

int HostSession::joinedCount() const
{
    int n = 0;
    for (const Peer *p : m_peers)
        n += p->joined;
    return n;
}

QList<HostSession::PeerSummary> HostSession::joinedPeers() const
{
    QList<PeerSummary> out;
    for (const Peer *p : m_peers)
        if (p->joined)
            out.append(PeerSummary{p->owner.device, p->owner.session, p->name, p->role, p->have});
    return out;
}

bool HostSession::sendToDevice(const QString &deviceId, const QJsonObject &message)
{
    for (Peer *p : m_peers)
        if (p->joined && p->owner.device == deviceId) {
            send(p, message);
            return true;
        }
    return false;
}

Role HostSession::roleOf(const QString &device) const
{
    if (m_roleProvider)
        return m_roleProvider(device);
    return m_roles.value(device, Role::None);
}

HostSession::Peer *HostSession::peerOf(net::Link *link) const
{
    for (Peer *p : m_peers)
        if (p->link == link)
            return p;
    return nullptr;
}

QList<HostSession::Peer *> HostSession::peersOfOwner(const Owner &o) const
{
    QList<Peer *> out;
    for (Peer *p : m_peers)
        if (p->owner == o)
            out << p;
    return out;
}

HostSession::Peer *HostSession::peerByOwner(const Owner &o) const
{
    const QList<Peer *> l = peersOfOwner(o);
    return l.isEmpty() ? nullptr : l.first();
}

void HostSession::addLink(net::Link *link)
{
    Peer *p = new Peer;
    p->link = link;
    p->owner.device = link->peer().deviceId;
    p->owner.session = QStringLiteral("main");
    p->hub = new BlobHub(link, &m_incoming, link);
    p->hub->setFreeSpaceProbe([this] { return freeBytes(); });
    connect(p->hub, &BlobHub::failed, this, [this, p](const QString &, const QString &code) { emit refused(p->owner.device, code); });
    m_peers << p;
    p->connections << connect(link, &net::Link::frameReceived, this, [this, p](const net::Frame &f) { onFrame(p, f); });
    p->connections << connect(link, &net::Link::closed, this, [this, p](const QString &) { onClosed(p); });
}

void HostSession::onClosed(Peer *p)
{
    if (!m_peers.contains(p))
        return;
    m_peers.removeOne(p);
    for (const QMetaObject::Connection &c : p->connections)
        disconnect(c);
    // the leases stay for their time (a window that crashed or lost the network keeps them for a while); the open requests of
    // this connection do not
    m_requests.dropOf(p->owner);
    const QString device = p->owner.device;
    const bool joined = p->joined;
    if (p->hub)
        p->hub->deleteLater();
    delete p;
    if (joined)
        emit peerLeft(device);
}

void HostSession::send(Peer *p, const QJsonObject &m)
{
    if (p && p->link && p->link->state() == net::Link::State::Ready)
        p->link->sendJson(m);
}

void HostSession::sendError(Peer *p, const QString &code, const QString &re, const QString &text)
{
    emit refused(p->owner.device, code);
    send(p, errorMessage(code, re, text, m_uuid));
}

int HostSession::relay(const QJsonObject &m, const net::Link *except, const QString &cap)
{
    int n = 0;
    for (Peer *p : m_peers)
        if (p->joined && p->link && p->link != except && (cap.isEmpty() || p->caps.contains(cap))) {
            send(p, m);
            ++n;
        }
    return n;
}

int HostSession::relayLive(const QString &deviceId, net::Link *from, const QJsonObject &m)
{
    coop::Message live;
    if (!coop::read(m, &live))
        return -1;
    const Lock *l = m_locks.find(QStringLiteral("doc:") + live.doc);
    if (!l || l->owner.device != deviceId)
        return -1;
    live.from = deviceId;
    const QString name = nameOf(from);
    if (!name.isEmpty())
        live.name = name;
    // 0.106.2 (item 264): the color is the host's: each device of the session a free one, the same on every screen
    live.color = coopColorOf(deviceId, QColor(live.color)).name();
    return relay(make(QLatin1String(T::LIVE), m_uuid, coop::write(live)), from, QStringLiteral("live"));
}

QColor HostSession::coopColorOf(const QString &deviceId, const QColor &asked)
{
    QSet<QString> here;
    for (const Peer *p : m_peers)
        if (p->joined)
            here.insert(p->owner.device);
    here.insert(deviceId);
    // (a device that left the session gives its color back)
    for (auto it = m_coopColors.begin(); it != m_coopColors.end();)
        it = here.contains(it.key()) ? std::next(it) : m_coopColors.erase(it);
    auto it = m_coopColors.find(deviceId);
    if (it != m_coopColors.end() && it->asked == asked)
        return it->given;
    QList<QColor> taken;
    for (auto o = m_coopColors.cbegin(); o != m_coopColors.cend(); ++o)
        if (o.key() != deviceId)
            taken << o->given;
    const QColor given = coop::freeColor(deviceId, asked, taken);
    m_coopColors.insert(deviceId, CoOpColor{asked, given});
    return given;
}

QString HostSession::nameOf(const net::Link *link) const
{
    for (const Peer *p : m_peers)
        if (p->link == link)
            return p->name;
    return QString();
}

void HostSession::broadcast(const QJsonObject &m, Peer *except)
{
    for (Peer *p : m_peers)
        if (p->joined && p != except)
            send(p, m);
}

void HostSession::onFrame(Peer *p, const net::Frame &f)
{
    if (m_clock)
        p->silence.heard(m_clock->now());
    if (f.kind == net::Frame::Data) {
        p->hub->handleData(f);
        return;
    }
    bool ok = false;
    const QJsonObject m = f.object(&ok);
    if (!ok) {
        p->link->close(QStringLiteral("BAD_FRAME"));
        return;
    }
    QString code, why;
    if (!validate(m, &code, &why)) {
        sendError(p, code, m.value(QStringLiteral("id")).toString(), why);
        if (code == QLatin1String("UNSUPPORTED_VERSION"))
            p->link->close(code);
        return;
    }
    // a message that was sent twice (the same id) is not done twice
    const QString id = m.value(QStringLiteral("id")).toString();
    if (p->seen.contains(id)) {
        sendError(p, QStringLiteral("DUPLICATE"), id);
        return;
    }
    p->seen.insert(id);
    p->seenOrder << id;
    if (p->seenOrder.size() > 512)
        p->seen.remove(p->seenOrder.takeFirst());
    onMessage(p, m);
}

void HostSession::onMessage(Peer *p, const QJsonObject &m)
{
    const QString t = m.value(QStringLiteral("t")).toString();
    const QString re = m.value(QStringLiteral("id")).toString();
    if (is(t, T::HELLO)) {
        onHello(p, m);
        return;
    }
    if (is(t, T::BYE)) {
        p->link->close();
        return;
    }
    if (!p->hello) {
        sendError(p, QStringLiteral("BAD_OP"), re, QStringLiteral("HELLO first"));
        return;
    }
    if (is(t, T::BLOB_PUT) || is(t, T::BLOB_DONE)) {
        if (!p->joined || p->role != Role::Editor) {
            sendError(p, p->joined ? QStringLiteral("READ_ONLY") : QStringLiteral("BAD_OP"), re);
            return;
        }
        p->hub->handleMessage(m);
        return;
    }
    if (is(t, T::HB)) {
        m_locks.renewDevice(p->owner.device);
        return;
    }
    if (is(t, T::PROJECT_LIST)) {
        QJsonArray list;
        if (p->role != Role::None)
            list.append(object({{QStringLiteral("p"), m_uuid}, {QStringLiteral("name"), m_hostName}, {QStringLiteral("role"), roleName(p->role)}}));
        send(p, replyTo(m, QLatin1String(T::PROJECTS), object({{QStringLiteral("projects"), list}})));
        return;
    }
    if (is(t, T::JOIN)) {
        onJoin(p, m);
        return;
    }
    if (is(t, T::LEAVE)) {
        p->joined = false;
        m_requests.dropOf(p->owner);
        return;
    }
    if (!isSessionType(t)) {
        if (m_extension && m_extension(p->owner.device, p->link, m))
            return;
        sendError(p, QStringLiteral("BAD_OP"), re, QStringLiteral("not handled by this host"));
        return;
    }
    if (is(t, T::WELCOME) || is(t, T::JOINED) || is(t, T::PROJECTS) || is(t, T::MANIFEST) || is(t, T::COMMIT_RESULT) || is(t, T::COMMIT_EVENT)
        || is(t, T::LOCK_GRANTED) || is(t, T::LOCK_DENIED) || is(t, T::LOCK_REVOKED) || is(t, T::LOCK_TABLE) || is(t, T::EDIT_ASKED)
        || is(t, T::EDIT_STATUS) || is(t, T::ERROR)) {
        // what only a host sends
        if (is(t, T::ERROR)) {
            p->hub->requestFailed(m.value(QStringLiteral("re")).toString(), m.value(QStringLiteral("code")).toString());
            return;
        }
        sendError(p, QStringLiteral("NOT_HOST"), re);
        return;
    }
    if (!p->joined) {
        sendError(p, QStringLiteral("BAD_OP"), re, QStringLiteral("JOIN first"));
        return;
    }
    if (m.contains(QStringLiteral("p")) && m.value(QStringLiteral("p")).toString() != m_uuid) {
        sendError(p, QStringLiteral("UNKNOWN_PROJECT"), re);
        return;
    }
    if (is(t, T::MANIFEST_GET))
        onManifestGet(p, m);
    else if (is(t, T::BLOB_GET))
        onBlobGet(p, m);
    else if (is(t, T::RESYNC))
        onResync(p, m);
    else if (is(t, T::COMMIT_REQUEST))
        onCommit(p, m);
    else if (is(t, T::LOCK_REQUEST))
        onLockRequest(p, m);
    else if (is(t, T::LOCK_RELEASE))
        onLockRelease(p, m);
    else if (is(t, T::EDIT_REQUEST))
        onEditRequest(p, m);
    else if (is(t, T::EDIT_ANSWER))
        onEditAnswer(p, m);
    else if (is(t, T::EDIT_FORCE))
        onEditForce(p, m);
    else if (is(t, T::EDIT_CANCEL))
        onEditCancel(p, m);
    else if (is(t, T::HAVE)) {
        p->have = qint64(m.value(QStringLiteral("seq")).toDouble(-1));
        emit peerHas(p->owner.device, p->have);
    }
    else
        sendError(p, QStringLiteral("BAD_OP"), re);
}

void HostSession::onHello(Peer *p, const QJsonObject &m)
{
    const qint64 lo = qint64(m.value(QStringLiteral("protoMin")).toDouble()), hi = qint64(m.value(QStringLiteral("protoMax")).toDouble());
    if (lo > kProtocol || hi < kProtocol) {
        sendError(p, QStringLiteral("UNSUPPORTED_VERSION"), m.value(QStringLiteral("id")).toString());
        p->link->close(QStringLiteral("UNSUPPORTED_VERSION"));
        return;
    }
    p->hello = true;
    p->name = m.value(QStringLiteral("name")).toString().left(100);
    p->caps.clear();
    for (const QJsonValue &v : m.value(QStringLiteral("caps")).toArray())
        if (v.isString() && p->caps.size() < 16)
            p->caps << v.toString().left(32);
    const QString session = m.value(QStringLiteral("session")).toString();
    if (!session.isEmpty() && session.size() <= 64)
        p->owner.session = session;
    p->role = roleOf(p->owner.device);
    p->silence.start(m_clock ? m_clock->now() : 0);
    send(p, replyTo(m, QLatin1String(T::WELCOME),
                    object({{QStringLiteral("proto"), kProtocol},
                            {QStringLiteral("name"), m_hostName},
                            {QStringLiteral("caps"), QJsonArray{QStringLiteral("blob-resume"), QStringLiteral("live")}}})));
}

bool HostSession::sayNeeds(Peer *p, bool again)
{
    const QJsonObject needs = m_keyCheck ? m_keyCheck(p->owner.device, p->asked) : QJsonObject();
    if (needs.isEmpty() || (again && needs.contains(QStringLiteral("access")))) // (it is given the access in another message)
        return false;
    QJsonObject e = errorMessage(QStringLiteral("NEEDS_KEY"), p->asked.value(QStringLiteral("id")).toString(), QString(), m_uuid);
    e.insert(QStringLiteral("keys"), needs);
    send(p, e);
    return true;
}

void HostSession::tellNeeds(const std::function<bool(const QString &deviceId)> &waits)
{
    for (Peer *p : QList<Peer *>(m_peers))
        if (m_peers.contains(p) && !p->joined && !p->asked.isEmpty() && p->link && waits(p->owner.device))
            sayNeeds(p, true);
}

void HostSession::onJoin(Peer *p, const QJsonObject &m)
{
    const QString re = m.value(QStringLiteral("id")).toString();
    if (m.value(QStringLiteral("p")).toString() != m_uuid) {
        sendError(p, QStringLiteral("UNKNOWN_PROJECT"), re);
        return;
    }
    p->role = roleOf(p->owner.device); // read again: the writer may have changed it
    if (p->role == Role::None) {
        sendError(p, QStringLiteral("NO_ACCESS"), re);
        return;
    }
    if (m_hasServers && !p->caps.contains(QLatin1String(kCapServerKeys))) { // 0.112.0
        sendError(p, QStringLiteral("UNSUPPORTED_VERSION"), re, tooOldForServerKeys());
        return;
    }
    if (m_hasKeySet && !p->caps.contains(QLatin1String(kCapProjectKeys))) { // 0.113.0
        sendError(p, QStringLiteral("UNSUPPORTED_VERSION"), re, tooOldForProjectKeys());
        return;
    }
    p->asked = m;
    if (sayNeeds(p))
        return;
    p->asked = {};
    p->joined = true;
    // 0.111.0: this host's own counter as it stands, and how far this host has seen the device count: each of them learns by it that its
    // drive was put back as a whole. This host then goes on under a new name.
    const VersionSite site = m_versions.site();
    const QMap<QString, qint64> counts = m_versions.all().counts();
    QJsonObject yours;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        if (it.key().startsWith(VersionSite::deviceOf(p->owner.device) + QLatin1Char('.')))
            yours.insert(it.key(), double(it.value()));
    const QJsonObject theirs = m.value(QStringLiteral("counts")).toObject();
    VersionSite next = site;
    for (auto it = theirs.constBegin(); it != theirs.constEnd(); ++it) {
        const int run = it.key().section(QLatin1Char('.'), 1).toInt();
        if (it.key().startsWith(site.device + QLatin1Char('.')) && run >= site.run && run < 1000000 && (run > site.run || qint64(it.value().toDouble()) > site.tick)
            && run >= next.run)
            next = VersionSite{site.device, run + 1, 0};
    }
    if (next.run != site.run && p->owner.device != m_deviceId)
        storeSite(next);
    // a new window of this device takes over the leases of one that is gone
    m_locks.moveSessions(p->owner.device, [this, p](const Owner &o) { return o != p->owner && peersOfOwner(o).isEmpty(); }, p->owner);
    send(p, replyTo(m, QLatin1String(T::JOINED),
                    object({{QStringLiteral("epoch"), double(m_epoch)},
                            {QStringLiteral("head"), double(m_seq)},
                            {QStringLiteral("setBacks"), m_setBacks},
                            {QStringLiteral("role"), roleName(p->role)},
                            {QStringLiteral("site"), site.toJson()},
                            {QStringLiteral("yours"), yours},
                            {QStringLiteral("membership"), m_membership},
                            {QStringLiteral("proofs"), m_proofs},
                            {QStringLiteral("keys"), m_keyGift ? m_keyGift(p->owner.device) : QJsonObject()},
                            {QStringLiteral("locks"), m_locks.toJson()}})));
    emit peerJoined(p->owner.device, p->name);
}

void HostSession::onManifestGet(Peer *p, const QJsonObject &m)
{
    Manifest mf = manifest();
    const int perPage = 2000;
    // (0.111.0) the versions go along, a part with each page
    const QStringList keys = m_versions.all().keys();
    const int pages = qMax(1, int(qMax(mf.entries.size(), keys.size()) + perPage - 1) / perPage);
    for (int i = 0; i < pages; ++i) {
        Manifest part;
        part.epoch = mf.epoch;
        part.seq = mf.seq;
        if (i == 0)
            part.revs = mf.revs;
        part.entries = mf.entries.mid(i * perPage, perPage);
        send(p, replyTo(m, QLatin1String(T::MANIFEST),
                        object({{QStringLiteral("manifest"), part.toJson()}, {QStringLiteral("page"), i}, {QStringLiteral("pages"), pages},
                                {QStringLiteral("versions"), m_versions.all().toJson(keys.mid(i * perPage, perPage))},
                                {QStringLiteral("site"), m_versions.site().toJson()}})));
    }
}

void HostSession::onBlobGet(Peer *p, const QJsonObject &m)
{
    constexpr qint64 kCheckedBytes = 4 * 1024 * 1024;
    const QString hash = m.value(QStringLiteral("hash")).toString();
    const qint64 offset = qint64(m.value(QStringLiteral("offset")).toDouble());
    const QString re = m.value(QStringLiteral("id")).toString();
    // a stored project file with this hash
    for (const ManifestEntry &e : m_manifest.entries)
        if (e.sha256 == hash) {
            const QString path = m_folder + QLatin1Char('/') + e.path;
            // (0.111.0: a file that somebody else wrote in the folder is no file with this hash any more: it is told anew, see HostBackup)
            const qint64 size = QFileInfo(path).size();
            if (size != e.size || (size <= kCheckedBytes && Manifest::fileSha256(path, nullptr) != hash)) {
                emit changedOnDisk();
                break;
            }
            if (p->hub->send(hash, re, path, offset))
                return;
        }
    // (0.111.0) the project file of a moment ago: a large save comes in several commits, one right after the other
    for (const Recent &r : std::as_const(m_recent))
        if (r.hash == hash && p->hub->sendBytes(hash, re, r.bytes, offset))
            return;
    sendError(p, QStringLiteral("BLOB_MISSING"), re);
}

// A file that every commit writes anew (the project file, the list of titles) is kept in memory for a short time as this commit made it: the
// other devices ask for it when the next commit may have replaced it already.
void HostSession::keepRecent(const QString &path, const QString &hash)
{
    constexpr qint64 kMost = 32 * 1024 * 1024;
    constexpr qint64 kKeepMs = 60000;
    if (m_peers.size() < 2) // (this device's own session reads the folder)
        return;
    QFile f(m_folder + QLatin1Char('/') + path);
    if (f.size() > kMost / 4 || !f.open(QIODevice::ReadOnly))
        return;
    m_recent << Recent{hash, f.readAll()};
    qint64 all = 0;
    for (const Recent &r : std::as_const(m_recent))
        all += r.bytes.size();
    while (all > kMost)
        all -= m_recent.takeFirst().bytes.size();
    m_recentUntil = m_clock ? m_clock->now() + kKeepMs : 0;
}

void HostSession::sendEvent(Peer *p, const QJsonObject &event)
{
    if (!p->joined)
        return;
    if (p->link->bytesWaiting() > qint64(32) * 1024 * 1024) { // a connection that cannot keep up is closed, it resyncs when it returns
        p->link->close(QStringLiteral("HOST_BUSY"));
        return;
    }
    send(p, event);
}

void HostSession::onResync(Peer *p, const QJsonObject &m)
{
    const qint64 from = qint64(m.value(QStringLiteral("fromSeq")).toDouble());
    const QString re = m.value(QStringLiteral("id")).toString();
    if (from < 1 || from > m_seq + 1 || m_seq - from >= qMin(m_replayMost, kKeepCommits)) {
        sendError(p, QStringLiteral("GAP"), re);
        return;
    }
    QList<QJsonObject> events;
    for (qint64 s = from; s <= m_seq; ++s) {
        const QJsonObject e = logEntry(s);
        if (e.isEmpty()) {
            sendError(p, QStringLiteral("GAP"), re);
            return;
        }
        // the files are described as they are now: the replica gets the newest bytes of each path, which is where the later
        // events lead it as well
        QJsonArray files;
        for (const QJsonValue &v : e.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            const QString path = f.value(QStringLiteral("path")).toString();
            if (f.value(QStringLiteral("kind")).toString() == QLatin1String("put")) {
                const ManifestEntry *me = m_manifest.find(path);
                if (!me)
                    continue;
                files.append(object({{QStringLiteral("path"), path}, {QStringLiteral("kind"), QStringLiteral("put")}, {QStringLiteral("hash"), me->sha256},
                                     {QStringLiteral("size"), double(me->size)}}));
            } else
                files.append(f);
        }
        QJsonObject ev = make(QLatin1String(T::COMMIT_EVENT), m_uuid);
        ev.insert(QStringLiteral("epoch"), double(m_epoch));
        ev.insert(QStringLiteral("seq"), double(s));
        ev.insert(QStringLiteral("opId"), e.value(QStringLiteral("opId")));
        ev.insert(QStringLiteral("actor"), e.value(QStringLiteral("actor")));
        ev.insert(QStringLiteral("ops"), e.value(QStringLiteral("ops")));
        ev.insert(QStringLiteral("files"), files);
        ev.insert(QStringLiteral("revs"), e.value(QStringLiteral("revs")));
        ev.insert(QStringLiteral("versions"), m_versions.all().toJson(e.value(QStringLiteral("versions")).toObject().keys())); // (as they are now, too)
        if (e.value(QStringLiteral("job")).toBool())
            ev.insert(QStringLiteral("job"), true);
        if (e.value(QStringLiteral("same")).toBool())
            ev.insert(QStringLiteral("same"), true);
        ev.insert(QStringLiteral("replayed"), true);
        ev.insert(QStringLiteral("to"), double(m_seq)); // (the last one of them: a copy takes them in together)
        events << ev;
    }
    for (const QJsonObject &ev : events)
        send(p, ev);
}

void HostSession::hearPeers()
{
    if (!m_clock)
        return;
    const qint64 now = m_clock->now();
    const bool beat = now - m_lastHb >= kHeartbeatMs;
    if (beat)
        m_lastHb = now;
    QList<QPointer<net::Link>> gone;
    for (Peer *p : std::as_const(m_peers)) {
        if (!p->hello)
            continue;
        if (beat)
            send(p, make(QLatin1String(T::HB), m_uuid));
        if (p->silence.isSilent(now))
            gone << p->link;
    }
    for (const QPointer<net::Link> &l : std::as_const(gone))
        if (l)
            l->close(QStringLiteral("TIMEOUT"));
}

void HostSession::tick()
{
    if (!m_started)
        return;
    hearPeers();
    if (m_lockGraceUntil && m_clock && m_clock->now() >= m_lockGraceUntil)
        endLockGrace();
    if (!m_recent.isEmpty() && m_clock && m_clock->now() >= m_recentUntil)
        m_recent.clear();
    bool changed = false;
    for (const Lock &l : m_locks.expire()) {
        changed = true;
        for (Peer *p : peersOfOwner(l.owner))
            send(p, make(QLatin1String(T::LOCK_REVOKED), m_uuid, object({{QStringLiteral("resource"), l.resource}, {QStringLiteral("reason"), QStringLiteral("expired")}})));
        grantWaiting(l.resource);
    }
    if (!m_locks.newlyUnreachable().isEmpty())
        changed = true;
    for (const EditRequest &r : m_requests.dueNow()) {
        if (Peer *a = peerByOwner(r.asker))
            send(a, make(QLatin1String(T::EDIT_STATUS), m_uuid,
                         object({{QStringLiteral("resource"), r.resource}, {QStringLiteral("declined"), r.declines > 0}, {QStringLiteral("waitMs"), 0},
                                 {QStringLiteral("mayForce"), true}})));
    }
    if (changed)
        broadcastLocks();
}

void HostSession::broadcastLocks()
{
    broadcast(make(QLatin1String(T::LOCK_TABLE), m_uuid, object({{QStringLiteral("locks"), m_locks.toJson()}})));
    emit locksChanged();
}

// ---------------------------------------------------------------- commits

void HostSession::commitResult(Peer *p, const QJsonObject &request, const QString &status, const QString &code, const QJsonArray &rejected, qint64 seq,
                               const QJsonObject &revs, bool duplicate)
{
    QJsonObject body = object({{QStringLiteral("opId"), request.value(QStringLiteral("opId")).toString()}, {QStringLiteral("status"), status}});
    if (!code.isEmpty())
        body.insert(QStringLiteral("code"), code);
    if (!rejected.isEmpty())
        body.insert(QStringLiteral("rejected"), rejected);
    if (seq > 0)
        body.insert(QStringLiteral("seq"), double(seq));
    if (!revs.isEmpty())
        body.insert(QStringLiteral("revs"), revs);
    if (duplicate)
        body.insert(QStringLiteral("duplicate"), true);
    if (status != QLatin1String("ok"))
        emit refused(p->owner.device, code);
    send(p, replyTo(request, QLatin1String(T::COMMIT_RESULT), body));
}

namespace {
QJsonObject rejectJson(const QString &unit, const QString &code, const QString &holder, const QString &detail)
{
    QJsonObject o{{QStringLiteral("unit"), unit}, {QStringLiteral("code"), code}};
    if (!holder.isEmpty())
        o.insert(QStringLiteral("holder"), holder);
    if (!detail.isEmpty())
        o.insert(QStringLiteral("detail"), detail.left(300));
    return o;
}
} // namespace

void HostSession::onCommit(Peer *p, const QJsonObject &m)
{
    static const QRegularExpression idOk(QStringLiteral("^[0-9A-Za-z-]{8,64}$"));
    const QString opId = m.value(QStringLiteral("opId")).toString();
    if (!idOk.match(opId).hasMatch()) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("BAD_OP"));
        return;
    }
    if (qint64(m.value(QStringLiteral("epoch")).toDouble()) != m_epoch) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("WRONG_EPOCH"));
        return;
    }
    // the same operation again: the stored result, never a second application
    const auto known = m_ops.constFind(opId);
    if (known != m_ops.constEnd()) {
        commitResult(p, m, QStringLiteral("ok"), QStringLiteral("DUPLICATE"), QJsonArray(), known->seq, known->revs, true);
        return;
    }
    if (qint64(m.value(QStringLiteral("baseSeq")).toDouble()) < m_horizon) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("UNKNOWN_OLD"));
        return;
    }
    if (p->role != Role::Editor) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("READ_ONLY"));
        return;
    }
    if (!m_acceptCommits) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("HOST_BUSY"));
        return;
    }
    if (m_broken && !tryRecoverStorage()) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("STORAGE_FAILED"));
        return;
    }
    if (QJsonDocument(m).toJson(QJsonDocument::Compact).size() > 512 * 1024) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("TOO_BIG"));
        return;
    }
    // 0.111.0: what a device changed while it was apart from this one. It has compared both states (Reconcile.h) and says of each part which
    // version it found here and which one it gives. When all of them are still what it found, nothing else has to be asked: the
    // revisions, which count this host's commits, say nothing about changes that were made elsewhere.
    const bool apart = m.contains(QStringLiteral("versions"));
    const QJsonObject given = m.value(QStringLiteral("versions")).toObject();
    if (apart) {
        for (auto it = given.constBegin(); it != given.constEnd(); ++it) {
            VersionVector from;
            Version to;
            const QJsonObject o = it.value().toObject();
            if (it.key().size() > 300 || !VersionVector::fromJson(o.value(QStringLiteral("from")), &from) || !Version::fromJson(o.value(QStringLiteral("to")), &to)
                || !to.v.holds(from) || to.v == from) {
                commitResult(p, m, QStringLiteral("error"), QStringLiteral("BAD_OP"));
                return;
            }
            if (from != m_versions.all().vector(it.key())) {
                commitResult(p, m, QStringLiteral("rejected"), QStringLiteral("VERSION_CHANGED"));
                return;
            }
        }
    }
    // ---- the units
    QList<Unit> units;
    QString why;
    for (const QJsonValue &v : m.value(QStringLiteral("units")).toArray()) {
        Unit u;
        if (!v.isObject() || !fromJson(v.toObject(), &u, &why)) {
            commitResult(p, m, QStringLiteral("error"), QStringLiteral("BAD_OP"), QJsonArray{rejectJson(QString(), QStringLiteral("BAD_OP"), QString(), why)});
            return;
        }
        units << u;
    }
    if (units.isEmpty() && given.isEmpty()) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("BAD_OP"));
        return;
    }
    QHash<QString, Token> tokens;
    for (const QJsonValue &v : m.value(QStringLiteral("locks")).toArray()) {
        const Token t = tokenFromJson(v.toObject());
        if (t.valid())
            tokens.insert(t.resource, t);
    }
    const bool right = keepProjectFile(); // 0.114.0
    QByteArray index, newIndex;
    QString indexErr;
    // (Windows: another program has the older one open, and it could not be put right yet: the change is made on the last one all the same)
    if (!right)
        index = m_indexBytes;
    if (right ? !vault::readFile(m_indexPath, &index, &indexErr) : !vault::unseal(m_indexPath, index, &indexErr)) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("STORAGE_FAILED"));
        return;
    }
    newIndex = index;
    QList<Reject> rejects;
    QSet<QString> direct;  // the resources the request changes (their revision goes up)
    QSet<QString> implied; // locks only (the documents below a trashed item)
    QList<FileOp> files;   // the final list of the request, a later entry of a path replaces an earlier one
    QSet<QString> existingLower;
    for (const ManifestEntry &e : m_manifest.entries)
        existingLower.insert(e.path.toLower());
    QHash<QString, QString> requestLower; // lower-case path -> path, of this request
    QStringList reacquire;
    qint64 putBytes = 0;
    // (0.111.0) An item that is deleted for good goes with its files, and with those of the items in it, whether the request names
    // them or not; the files of an item that stays are not taken away as a whole (a window of 0.110.0 asked for that first, and for
    // the deletion with its next save: when one of the two was refused, a text was gone without its item, or the other way round).
    QSet<QString> deleted, named; // (named: what the request gives a revision for)
    OpList requested;
    // (each read once: the Trash with some thousand items is emptied with as many operations)
    std::unique_ptr<IndexParts> before, now;
    QByteArray nowIndex;
    auto partsBefore = [&]() -> const IndexParts & {
        if (!before)
            before = std::make_unique<IndexParts>(index);
        return *before;
    };
    auto partsNow = [&]() -> const IndexParts & {
        if (!now || nowIndex != newIndex) {
            now = std::make_unique<IndexParts>(newIndex);
            nowIndex = newIndex;
        }
        return *now;
    };
    for (const Unit &u : std::as_const(units)) {
        for (auto b = u.bases.constBegin(); b != u.bases.constEnd(); ++b)
            named.insert(b.key());
        for (const Op &op : u.ops) {
            requested << op;
            if (op.kind == Op::ItemDelete) {
                deleted.insert(op.id);
                for (const QString &d : partsBefore().below(op.id))
                    deleted.insert(d);
            }
        }
    }
    if (!deleted.isEmpty()) { // (an item that the same request moves out of the folder first stays)
        QByteArray after = index;
        if (applyToIndex(&after, requested)) {
            const IndexParts left(after);
            deleted.removeIf([&](const QString &id) { return left.has(id); });
        }
    }
    {
        for (Unit &u : units)
            u.files.removeIf([&](const FileOp &f) {
                const QString id = f.kind == FileOp::RemoveTree ? classifyTree(f.path).id : QString();
                if (id.isEmpty() || deleted.contains(id))
                    return false;
                return partsBefore().has(id);
            });
        units.removeIf([](const Unit &u) { return u.ops.isEmpty() && u.files.isEmpty(); });
        if (units.isEmpty() && !apart) {
            commitResult(p, m, QStringLiteral("ok"), QString(), QJsonArray(), m_seq);
            return;
        }
    }
    for (const Unit &u : units) {
        QSet<QString> mine, mineImplied, onlyFields;
        auto bad = [&](const QString &code, const QString &holder = QString(), const QString &detail = QString()) {
            rejects << Reject{u.name, code, holder, detail};
        };
        const int before = rejects.size();
        const bool answers = std::any_of(u.files.begin(), u.files.end(), [&](const FileOp &f) {
            return f.kind == FileOp::Remove && classify(f.path).kind == PathKind::Conflict && m_manifest.find(f.path);
        });
        if (!answers && u.name.startsWith(QLatin1String("answer:")))
            bad(QStringLiteral("BASE_MISMATCH"), QString(), u.name.mid(7)); // (another device was quicker)
        for (const Op &op : u.ops) {
            for (const QString &r : resourcesOfOp(op))
                (apart && op.kind == Op::ItemFields ? onlyFields : mine).insert(r);
            if (op.kind == Op::ItemTrash || op.kind == Op::ItemDelete)
                for (const QString &d : partsNow().below(op.id))
                    if (d != op.id)
                        mineImplied.insert(QStringLiteral("doc:") + d);
        }
        // (0.111.0) the mind map and the snapshots of a deleted item: changed on another device since
        for (auto b = u.bases.constBegin(); b != u.bases.constEnd(); ++b)
            if (!apart && (b.key().startsWith(QLatin1String("mindmap:")) || b.key().startsWith(QLatin1String("snapshots:")))
                && deleted.contains(b.key().section(QLatin1Char(':'), 1)) && b.value() != m_revs.value(b.key()))
                bad(QStringLiteral("BASE_MISMATCH"), QString(), b.key());
        // (0.111.0) what the deletion of a folder does not name came into it after the window that asks for it knew it
        if (!apart && std::any_of(u.files.begin(), u.files.end(), [](const FileOp &f) { return f.kind == FileOp::RemoveTree; }))
            for (const Op &op : u.ops)
                for (const QString &d : op.kind == Op::ItemDelete ? partsBefore().below(op.id) : QStringList())
                    if (const QString r = QStringLiteral("doc:") + d; d != op.id && deleted.contains(d) && !named.contains(r))
                        bad(QStringLiteral("BASE_MISMATCH"), QString(), r);
        for (const FileOp &f : u.files) {
            QString pathWhy;
            if (!isAcceptablePath(f.path, &pathWhy)) {
                bad(QStringLiteral("BAD_PATH"), QString(), pathWhy);
                continue;
            }
            bool refusedPath = false;
            QStringList res = resourcesOfFile(f, &refusedPath);
            if (const PathInfo info = classify(f.path); refusedPath && (apart || answers) && info.kind == PathKind::Snapshot && f.kind != FileOp::RemoveTree) {
                // (snapshots are the host's work: those that this device made as its own host come with the rest, and the answer to a
                // question keeps the version that was not chosen as one)
                refusedPath = false;
                res = QStringList{info.resource};
            }
            if (refusedPath) {
                bad(QStringLiteral("BAD_PATH"), QString(), QStringLiteral("%1 may not be changed from here").arg(f.path));
                continue;
            }
            if (symlinkOnTheWay(m_folder, f.path)) {
                bad(QStringLiteral("BAD_PATH"), QString(), QStringLiteral("a symbolic link lies on the way to %1").arg(f.path));
                continue;
            }
            const QString lower = f.path.toLower();
            const bool exact = m_manifest.find(f.path) != nullptr;
            if ((!exact && existingLower.contains(lower)) || (requestLower.contains(lower) && requestLower.value(lower) != f.path)) {
                bad(QStringLiteral("BAD_PATH"), QString(), QStringLiteral("%1 differs from another path only by case").arg(f.path));
                continue;
            }
            requestLower.insert(lower, f.path);
            if (f.kind == FileOp::Put) {
                if (!m_incoming.has(f.hash)) {
                    bad(QStringLiteral("BLOB_MISSING"), QString(), f.path);
                    continue;
                }
                if (m_incoming.size(f.hash) != f.size && !vault::seals(m_incoming.path(f.hash))) {
                    bad(QStringLiteral("HASH_MISMATCH"), QString(), f.path);
                    continue;
                }
                if (isFont(f.path)) { // 0.111.0: the name is the content, so a font that is there already needs nothing (two devices added it)
                    if (exact)
                        continue;
                    QByteArray font;
                    if (f.size > fontfile::kMaxBytes || !m_incoming.read(f.hash, &font) || !fontfile::check(f.path.section(QLatin1Char('/'), -1), font, &pathWhy)) {
                        bad(QStringLiteral("BAD_OP"), QString(), QStringLiteral("%1 is no font for a project: %2").arg(f.path, pathWhy));
                        continue;
                    }
                }
                putBytes += f.size;
            }
            for (const QString &r : res)
                mine.insert(r);
            // a later entry for the same path replaces an earlier one
            for (int i = files.size() - 1; i >= 0; --i)
                if (files.at(i).path == f.path)
                    files.removeAt(i);
            files << f;
        }
        // (0.111.0) The title and the fields of a document in which somebody writes: a device that was apart has compared their version, so they need not
        // wait for the text. Two devices that met again, each with a document open that the other one had renamed, waited for each other without end
        // (found by the random test)
        onlyFields.subtract(mine);
        // revisions and locks, resource by resource
        QStringList sorted = mine.values();
        sorted.sort();
        for (const QString &r : sorted) {
            if (!apart && !u.bases.contains(r)) {
                bad(QStringLiteral("BASE_MISMATCH"), QString(), QStringLiteral("no revision given for %1").arg(r));
                continue;
            }
            const bool baseOk = apart || u.bases.value(r) == m_revs.value(r);
            const QList<Lock> blockers = m_locks.blockers(r, p->owner);
            if (!blockers.isEmpty()) {
                bad(QStringLiteral("LOCK_HELD"), blockers.first().ownerName, r);
                continue;
            }
            const Lock *mineLock = m_locks.find(r);
            if (tokens.contains(r)) {
                const bool good = mineLock && mineLock->owner == p->owner && m_locks.valid(tokens.value(r));
                if (!good) {
                    // an old token is never accepted; its holder gets a new lock only when nothing changed under it
                    if (baseOk && !mineLock) {
                        reacquire << r;
                    } else if (baseOk && mineLock && mineLock->owner == p->owner) {
                        // the token is old but the lock is the owner's own, newer one: fine, the lock is the owner's
                    } else {
                        bad(QStringLiteral("LOCK_STALE"), QString(), r);
                        continue;
                    }
                }
            }
            if (!baseOk) {
                bad(QStringLiteral("BASE_MISMATCH"), QString(), r);
                continue;
            }
        }
        for (const QString &r : mineImplied) {
            const QList<Lock> blockers = m_locks.blockers(r, p->owner);
            if (!blockers.isEmpty())
                bad(QStringLiteral("LOCK_HELD"), blockers.first().ownerName, r);
        }
        if (rejects.size() == before && !u.ops.isEmpty()) {
            QString err;
            if (!applyToIndex(&newIndex, u.ops, &err)) {
                // what is well made does not fit only because it was made for another state of the binder (an item that is there already or
                // not any more, two folders that two devices moved into each other)
                const bool wellMade = std::all_of(u.ops.begin(), u.ops.end(), [](const Op &op) {
                    return op.kind == Op::Section || ((op.element.isEmpty() || QDomDocument().setContent(op.element)) && (op.parent.isEmpty() || pathsafety::isSafeId(op.parent)) && pathsafety::isSafeId(op.id));
                });
                bad(wellMade ? QStringLiteral("BASE_MISMATCH") : QStringLiteral("BAD_OP"), QString(), err);
            }
        }
        if (rejects.size() == before) {
            direct.unite(mine);
            direct.unite(onlyFields);
            implied.unite(mineImplied);
        }
    }
    if (!rejects.isEmpty()) {
        QJsonArray list;
        QHash<QString, QString> goneWith; // (an item -> the one of the request it would be deleted with, or put into the Trash with)
        for (const Op &op : std::as_const(requested))
            if (op.kind == Op::ItemDelete || op.kind == Op::ItemTrash)
                for (const QString &d : partsBefore().below(op.id))
                    goneWith.insert(d, op.id);
        for (const Reject &r : rejects) {
            QJsonObject o = rejectJson(r.unit, r.code, r.holder, r.detail);
            if (const QString with = goneWith.value(r.detail.section(QLatin1Char(':'), 1)); !with.isEmpty())
                o.insert(QStringLiteral("item"), with);
            list.append(o);
        }
        commitResult(p, m, QStringLiteral("rejected"), rejects.first().code, list);
        return;
    }
    // (0.111.0) what is changed has to be among the versions: something may have come into a folder that is deleted since this device looked
    if (apart) {
        QStringList paths;
        for (const FileOp &f : std::as_const(files))
            paths << f.path;
        for (const QString &k : keysOf(requested, paths, partsBefore(), partsNow(), manifestPaths()))
            if (!given.contains(k)) {
                commitResult(p, m, QStringLiteral("rejected"), QStringLiteral("VERSION_CHANGED"), QJsonArray{rejectJson(QString(), QStringLiteral("VERSION_CHANGED"), QString(), k)});
                return;
            }
    }
    // every file by itself, as the others are told (a device of 0.110.0 does not take the removal of a folder)
    QStringList trees;
    for (const FileOp &f : std::as_const(files))
        if (f.kind == FileOp::RemoveTree)
            trees << f.path;
    for (const QString &id : std::as_const(deleted)) {
        trees << QStringLiteral("content/") + id << QStringLiteral("snapshots/") + id;
        // (what another device still sends for them was made before the deletion: it becomes a recovery draft there)
        for (const char *kind : {"doc:", "mindmap:", "snapshots:"})
            direct.insert(QLatin1String(kind) + id);
    }
    trees.removeDuplicates();
    files.removeIf([&](const FileOp &f) {
        return f.kind == FileOp::RemoveTree || (f.kind == FileOp::Put && deleted.contains(classify(f.path).id));
    });
    if (!trees.isEmpty())
        for (const ManifestEntry &e : std::as_const(m_manifest.entries))
            for (const QString &t : std::as_const(trees))
                if (e.path.startsWith(t + QLatin1Char('/'))) {
                    FileOp f;
                    f.kind = FileOp::Remove;
                    f.path = e.path;
                    files.removeIf([&](const FileOp &o) { return o.path == e.path; });
                    files << f;
                    break;
                }
    if (const qint64 free = freeBytes(); free >= 0 && free < putBytes + newIndex.size() + kSpareBytes) { // (-1: the system does not say)
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("NO_SPACE"));
        return;
    }
    // locks that were given up for a request whose base still holds are taken again now (nobody else holds them)
    for (const QString &r : reacquire) {
        const LockTable::Attempt a = m_locks.acquire(p->owner, p->name, {r});
        if (a.ok && !a.locks.isEmpty())
            sendLockGranted(p, a.locks.first(), QString());
    }
    if (!reacquire.isEmpty())
        broadcastLocks();

    // ---- one batch: the files, the project file, the state and the log record
    const qint64 newSeq = m_seq + 1;
    QHash<QString, qint64> newRevs = m_revs;
    QJsonObject changedRevs;
    for (const QString &r : direct) {
        newRevs[r] = m_revs.value(r) + 1;
        changedRevs.insert(r, double(newRevs.value(r)));
    }
    OpList allOps;
    for (const Unit &u : units)
        allOps << u.ops;
    const QString actor = p->owner.device;
    const qint64 at = m_clock->wallMs();
    if (QString tidyError; !m_versions.tidy(&tidyError)) {
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("STORAGE_FAILED"), QJsonArray{rejectJson(QString(), QStringLiteral("STORAGE_FAILED"), QString(), tidyError)});
        return;
    }
    QStringList changedPaths;
    for (const FileOp &f : std::as_const(files))
        changedPaths << f.path;
    const Counted count = apart ? countedAsGiven(given, index)
                                : counted(allOps, changedPaths, index, newIndex, actor, at, ChangeTick::fromJson(m.value(QStringLiteral("tick"))));
    QJsonArray opsJson, logFiles;
    for (const Op &op : allOps)
        opsJson.append(toJson(op));
    const bool indexChanged = newIndex != index;
    QStringList putPaths;
    for (const FileOp &f : files) {
        logFiles.append(object({{QStringLiteral("path"), f.path},
                                {QStringLiteral("kind"), f.kind == FileOp::Put ? QStringLiteral("put") : f.kind == FileOp::Remove ? QStringLiteral("remove") : QStringLiteral("removeTree")}}));
        if (f.kind == FileOp::Put)
            putPaths << f.path;
    }
    // with a backend the project file and the derived files may change although the operations do not (a text's counts)
    const bool indexListed = indexChanged || m_backend;
    if (indexListed)
        logFiles.append(object({{QStringLiteral("path"), QFileInfo(m_indexPath).fileName()}, {QStringLiteral("kind"), QStringLiteral("put")}}));
    const QStringList derived = m_backend ? m_backend->derivedPaths() : QStringList();
    for (const QString &d : derived)
        logFiles.append(object({{QStringLiteral("path"), d}, {QStringLiteral("kind"), QStringLiteral("put")}}));
    const QJsonObject logEntryJson = object({{QStringLiteral("seq"), double(newSeq)},
                                             {QStringLiteral("opId"), opId},
                                             {QStringLiteral("actor"), actor},
                                             {QStringLiteral("at"), double(at)},
                                             {QStringLiteral("ops"), opsJson},
                                             {QStringLiteral("files"), logFiles},
                                             {QStringLiteral("revs"), changedRevs},
                                             {QStringLiteral("versions"), count.versions},
                                             {QStringLiteral("was"), count.was}});
    savebatch::Batch batch(m_folder, m_folder + QStringLiteral("/settings/journal.json"));
    QString err;
    bool staged = true;
    for (const FileOp &f : files) {
        if (f.kind != FileOp::Put)
            continue;
        // (0.100.0, AU-25: a received file is copied into place in pieces, not read whole)
        if (!isHashHex(f.hash) || !m_incoming.has(f.hash)
            || !batch.stageFile(m_folder + QLatin1Char('/') + f.path, m_incoming.path(f.hash), f.path, QStringLiteral("Live Sync"), &err)) {
            staged = false;
            break;
        }
    }
    if (staged && indexChanged)
        staged = batch.stage(m_indexPath, newIndex, QFileInfo(m_indexPath).fileName(), QStringLiteral("Live Sync"), &err);
    if (staged)
        staged = batch.stage(m_folder + QStringLiteral("/livesync/state.json"), stateJson(newSeq, newRevs, m_genReserve, count.store), QStringLiteral("state"),
                             QStringLiteral("Live Sync"), &err);
    if (staged)
        staged = batch.stage(logPath(newSeq), QJsonDocument(logEntryJson).toJson(QJsonDocument::Compact), QStringLiteral("log"), QStringLiteral("Live Sync"), &err);
    // 0.114.0: a file that another program wrote there is kept before it is replaced or removed (what lay in the folder before that is in `known`)
    if (staged && m_known && !m_known->isNew())
        for (const FileOp &f : std::as_const(files)) {
            const QString abs = m_folder + QLatin1Char('/') + f.path;
            const QString there = f.kind == FileOp::Put ? QString::fromLatin1(batch.before(abs)) : Manifest::fileSha256(abs, nullptr);
            if (there.isEmpty() || !KnownFiles::counts(f.path) || m_known->isOwn(f.path, there) || !KnownFiles::keep(m_folder, f.path).isEmpty())
                continue;
            staged = false;
            err = QStringLiteral("a file that another program wrote could not be kept");
            break;
        }
    if (!staged || !batch.commit(&err)) {
        if (!staged)
            batch.drop();
        else { // a commit that failed may have left a journal (kept for the next opening): no more commits until it is dealt with
            m_broken = true;
            m_nextRecover = m_clock->now() + kRecoverEveryMs; // (AU-18) the journal is finished and the state read again, every 30 s
            emit storageFailed(err);
        }
        commitResult(p, m, QStringLiteral("error"), QStringLiteral("STORAGE_FAILED"), QJsonArray{rejectJson(QString(), QStringLiteral("STORAGE_FAILED"), QString(), err)});
        return;
    }
    // ---- after the batch: removals, then what the others are told
    for (const FileOp &f : files) {
        const QString abs = m_folder + QLatin1Char('/') + f.path;
        if (f.kind == FileOp::Remove)
            safesave::removeFile(abs);
    }
    for (const QString &t : std::as_const(trees))
        if (QFileInfo(m_folder + QLatin1Char('/') + t).isDir())
            pathsafety::removeTreeInside(m_folder + QLatin1Char('/') + t, m_folder);
    if (m_backend) {
        QStringList removed;
        for (const FileOp &f : files)
            if (f.kind != FileOp::Put)
                removed << f.path;
        QString backendErr;
        if (!m_backend->afterCommit(allOps, putPaths, removed, &backendErr))
            std::fprintf(stderr, "Live Sync: derived data of commit %lld could not be recomputed: %s\n", static_cast<long long>(newSeq), qPrintable(backendErr));
    }
    m_seq = newSeq;
    m_revs = newRevs;
    m_versions = count.store;
    if (m_earlierRead)
        noteEarlier(count.was);
    QJsonArray eventFiles;
    auto upsert = [&](const QString &path) {
        qint64 size = 0;
        const QString sha = Manifest::fileSha256(m_folder + QLatin1Char('/') + path, &size);
        if (sha.isEmpty())
            return;
        auto it = std::lower_bound(m_manifest.entries.begin(), m_manifest.entries.end(), path, [](const ManifestEntry &e, const QString &s) { return e.path < s; });
        if (it != m_manifest.entries.end() && it->path == path) {
            it->size = size;
            it->sha256 = sha;
        } else {
            ManifestEntry e;
            e.path = path;
            e.size = size;
            e.sha256 = sha;
            m_manifest.entries.insert(it, e);
        }
        const PathInfo info = classify(path);
        eventFiles.append(object({{QStringLiteral("path"), path},
                                  {QStringLiteral("kind"), QStringLiteral("put")},
                                  {QStringLiteral("hash"), sha},
                                  {QStringLiteral("size"), double(size)},
                                  {QStringLiteral("rev"), double(info.resource.isEmpty() ? 0 : m_revs.value(info.resource))}}));
    };
    for (const FileOp &f : files) {
        if (f.kind == FileOp::Put)
            upsert(f.path);
        else if (f.kind == FileOp::Remove) {
            const int i = [&] {
                for (int k = 0; k < m_manifest.entries.size(); ++k)
                    if (m_manifest.entries.at(k).path == f.path)
                        return k;
                return -1;
            }();
            if (i >= 0)
                m_manifest.entries.removeAt(i);
            eventFiles.append(object({{QStringLiteral("path"), f.path}, {QStringLiteral("kind"), QStringLiteral("remove")}}));
        } else {
            const QString prefix = f.path + QLatin1Char('/');
            for (int k = m_manifest.entries.size() - 1; k >= 0; --k)
                if (m_manifest.entries.at(k).path.startsWith(prefix))
                    m_manifest.entries.removeAt(k);
            eventFiles.append(object({{QStringLiteral("path"), f.path}, {QStringLiteral("kind"), QStringLiteral("removeTree")}}));
        }
    }
    const auto everyTime = [&](const QString &path) {
        upsert(path);
        if (const ManifestEntry *e = m_manifest.find(path))
            keepRecent(path, e->sha256);
    };
    if (indexListed)
        everyTime(QFileInfo(m_indexPath).fileName());
    for (const QString &d : derived) {
        if (QFileInfo::exists(m_folder + QLatin1Char('/') + d))
            everyTime(d);
    }
    StoredResult sr;
    sr.seq = newSeq;
    sr.revs = changedRevs;
    sr.wallMs = at;
    m_ops.insert(opId, sr);
    m_opOrder << std::make_pair(newSeq, opId);
    m_logSeqs << std::make_pair(newSeq, at);
    if (++m_sincePrune >= 100) {
        m_sincePrune = 0;
        pruneLog();
    }
    commitResult(p, m, QStringLiteral("ok"), QString(), QJsonArray(), newSeq, changedRevs);
    QJsonObject ev = make(QLatin1String(T::COMMIT_EVENT), m_uuid);
    ev.insert(QStringLiteral("epoch"), double(m_epoch));
    ev.insert(QStringLiteral("seq"), double(newSeq));
    ev.insert(QStringLiteral("opId"), opId);
    ev.insert(QStringLiteral("actor"), actor);
    ev.insert(QStringLiteral("actorName"), p->name);
    ev.insert(QStringLiteral("ops"), opsJson);
    ev.insert(QStringLiteral("files"), eventFiles);
    ev.insert(QStringLiteral("revs"), changedRevs);
    ev.insert(QStringLiteral("versions"), count.versions);
    ev.insert(QStringLiteral("derived"), QJsonObject());
    for (Peer *q : m_peers)
        sendEvent(q, ev);
    emit committed(newSeq, opId, actor);
}

// ---------------------------------------------------------------- locks and edit requests

void HostSession::sendLockGranted(Peer *to, const Lock &l, const QString &re)
{
    QJsonObject body = object({{QStringLiteral("resource"), l.resource},
                               {QStringLiteral("epoch"), double(l.epoch)},
                               {QStringLiteral("generation"), double(l.generation)},
                               {QStringLiteral("lease"), l.lease}});
    QJsonObject o = make(QLatin1String(T::LOCK_GRANTED), m_uuid, body);
    if (!re.isEmpty())
        o.insert(QStringLiteral("re"), re);
    send(to, o);
}

void HostSession::onLockRequest(Peer *p, const QJsonObject &m)
{
    const QString re = m.value(QStringLiteral("id")).toString();
    if (p->role != Role::Editor) {
        sendError(p, QStringLiteral("READ_ONLY"), re);
        return;
    }
    if (!m_acceptLocks) {
        sendError(p, QStringLiteral("HOST_BUSY"), re);
        return;
    }
    QStringList resources;
    for (const QJsonValue &v : m.value(QStringLiteral("resources")).toArray()) {
        if (!v.isString() || !validResource(v.toString())) {
            sendError(p, QStringLiteral("BAD_OP"), re, QStringLiteral("not a resource"));
            return;
        }
        resources << v.toString();
    }
    if (resources.isEmpty()) {
        sendError(p, QStringLiteral("BAD_OP"), re);
        return;
    }
    if (!m.contains(QStringLiteral("bases")) && graceHolds(resources)) {
        // the grace after a failover: the devices that held these locks come back first; this request is answered when it is over
        if (m_graceQueue.size() >= kGraceQueueMax)
            sendError(p, QStringLiteral("HOST_BUSY"), re);
        else
            m_graceQueue.append(GraceWait{p->owner, m, false});
        return;
    }
    // a lock that is asked for again after a reconnect: only when the resource is as the asker last saw it
    const QJsonObject bases = m.value(QStringLiteral("bases")).toObject();
    for (const QString &r : resources)
        if (bases.contains(r) && qint64(bases.value(r).toDouble()) != m_revs.value(r)) {
            send(p, replyTo(m, QLatin1String(T::LOCK_DENIED),
                            object({{QStringLiteral("resource"), r}, {QStringLiteral("holder"), QString()}, {QStringLiteral("reason"), QStringLiteral("BASE_MISMATCH")}})));
            return;
        }
    const LockTable::Attempt a = m_locks.acquire(p->owner, p->name, resources);
    if (a.storageFailed) {
        sendError(p, QStringLiteral("STORAGE_FAILED"), re);
        return;
    }
    if (!a.ok) {
        send(p, replyTo(m, QLatin1String(T::LOCK_DENIED),
                        object({{QStringLiteral("resource"), a.wanted},
                                {QStringLiteral("held"), a.heldResource},
                                {QStringLiteral("holder"), a.holderName},
                                {QStringLiteral("holderDevice"), a.holder.device},
                                {QStringLiteral("reason"), a.heldResource.isEmpty() ? QStringLiteral("BAD_OP") : QStringLiteral("LOCK_HELD")}})));
        return;
    }
    for (const Lock &l : a.locks)
        sendLockGranted(p, l, re);
    broadcastLocks();
}

void HostSession::onLockRelease(Peer *p, const QJsonObject &m)
{
    bool any = false;
    for (const QJsonValue &v : m.value(QStringLiteral("resources")).toArray())
        if (v.isString() && m_locks.release(p->owner, v.toString())) {
            any = true;
            grantWaiting(v.toString());
        }
    if (any)
        broadcastLocks();
}

void HostSession::askHolder(const QString &resource)
{
    const Lock *l = m_locks.find(resource);
    if (!l)
        return;
    for (EditRequest *r : m_requests.forResource(resource))
        for (Peer *h : peersOfOwner(l->owner))
            send(h, make(QLatin1String(T::EDIT_ASKED), m_uuid,
                         object({{QStringLiteral("resource"), resource},
                                 {QStringLiteral("asker"), r->asker.device},
                                 {QStringLiteral("askerName"), r->askerName},
                                 {QStringLiteral("waitMs"), double(m_requests.remainingMs(*r))}})));
}

// a lock became free: the oldest asker that is still here gets it
void HostSession::grantWaiting(const QString &resource)
{
    if (m_locks.find(resource))
        return;
    for (EditRequest *r : m_requests.forResource(resource)) {
        Peer *a = peerByOwner(r->asker);
        if (!a) {
            continue;
        }
        const LockTable::Attempt at = m_locks.acquire(r->asker, r->askerName, {resource});
        if (at.ok && !at.locks.isEmpty()) {
            sendLockGranted(a, at.locks.first(), QString());
            m_requests.cancel(resource, r->asker);
            askHolder(resource); // the others go on asking, now the new holder
            return;
        }
    }
}

void HostSession::onEditRequest(Peer *p, const QJsonObject &m)
{
    const QString re = m.value(QStringLiteral("id")).toString();
    const QString resource = m.value(QStringLiteral("resource")).toString();
    if (!validResource(resource)) {
        sendError(p, QStringLiteral("BAD_OP"), re);
        return;
    }
    if (p->role != Role::Editor) {
        sendError(p, QStringLiteral("READ_ONLY"), re);
        return;
    }
    const QList<Lock> blockers = m_locks.blockers(resource, p->owner);
    if (blockers.isEmpty()) { // nobody holds it: it is simply given
        if (!m_acceptLocks) {
            sendError(p, QStringLiteral("HOST_BUSY"), re);
            return;
        }
        if (graceHolds({resource})) { // (as a lock request in the grace after a failover: answered when it is over)
            if (m_graceQueue.size() >= kGraceQueueMax)
                sendError(p, QStringLiteral("HOST_BUSY"), re);
            else
                m_graceQueue.append(GraceWait{p->owner, m, true});
            return;
        }
        const LockTable::Attempt a = m_locks.acquire(p->owner, p->name, {resource});
        if (a.ok) {
            for (const Lock &l : a.locks)
                sendLockGranted(p, l, re);
            broadcastLocks();
        } else
            sendError(p, QStringLiteral("STORAGE_FAILED"), re);
        return;
    }
    const Lock &held = blockers.first();
    if (held.resource != resource) { // a whole-project lock is not something to ask for
        send(p, replyTo(m, QLatin1String(T::LOCK_DENIED),
                        object({{QStringLiteral("resource"), resource}, {QStringLiteral("held"), held.resource}, {QStringLiteral("holder"), held.ownerName},
                                {QStringLiteral("reason"), QStringLiteral("LOCK_HELD")}})));
        return;
    }
    const bool isNew = !m_requests.find(resource, p->owner);
    EditRequest &r = m_requests.open(resource, p->owner, p->name);
    send(p, make(QLatin1String(T::EDIT_STATUS), m_uuid,
                 object({{QStringLiteral("resource"), resource},
                         {QStringLiteral("declined"), r.declines > 0},
                         {QStringLiteral("waitMs"), double(m_requests.remainingMs(r))},
                         {QStringLiteral("mayForce"), m_requests.mayForce(r)},
                         {QStringLiteral("holder"), held.ownerName}})));
    if (isNew) {
        for (Peer *h : peersOfOwner(held.owner))
            send(h, make(QLatin1String(T::EDIT_ASKED), m_uuid,
                         object({{QStringLiteral("resource"), resource},
                                 {QStringLiteral("asker"), p->owner.device},
                                 {QStringLiteral("askerName"), p->name},
                                 {QStringLiteral("waitMs"), double(m_requests.remainingMs(r))}})));
    }
}

void HostSession::onEditAnswer(Peer *p, const QJsonObject &m)
{
    const QString re = m.value(QStringLiteral("id")).toString();
    const QString resource = m.value(QStringLiteral("resource")).toString();
    const Lock *held = m_locks.find(resource);
    if (!held || held->owner != p->owner) {
        sendError(p, QStringLiteral("LOCK_STALE"), re);
        return;
    }
    // the request named, else the oldest
    EditRequest *req = nullptr;
    const QString askerDevice = m.value(QStringLiteral("asker")).toString();
    for (EditRequest *r : m_requests.forResource(resource))
        if (askerDevice.isEmpty() || r->asker.device == askerDevice) {
            req = r;
            break;
        }
    if (!req)
        return; // the asker gave up meanwhile
    const EditRequest r = *req;
    if (m.value(QStringLiteral("handOver")).toBool()) {
        // the holder's changes came before this answer on the same connection, so they are committed by now
        const Owner old = held->owner;
        m_locks.release(old, resource);
        m_requests.cancel(resource, r.asker);
        Peer *a = peerByOwner(r.asker);
        if (a) {
            const LockTable::Attempt at = m_locks.acquire(r.asker, r.askerName, {resource});
            if (at.ok && !at.locks.isEmpty())
                sendLockGranted(a, at.locks.first(), QString());
            askHolder(resource);
        } else {
            grantWaiting(resource);
        }
        broadcastLocks();
        return;
    }
    // Decline: the asker's waiting time starts again and the asker is told
    m_requests.decline(resource, r.asker);
    if (Peer *a = peerByOwner(r.asker)) {
        const EditRequest *now = m_requests.find(resource, r.asker);
        send(a, make(QLatin1String(T::EDIT_STATUS), m_uuid,
                     object({{QStringLiteral("resource"), resource},
                             {QStringLiteral("declined"), true},
                             {QStringLiteral("waitMs"), double(now ? m_requests.remainingMs(*now) : kEditWaitMs)},
                             {QStringLiteral("mayForce"), false},
                             {QStringLiteral("holder"), p->name}})));
    }
}

void HostSession::onEditForce(Peer *p, const QJsonObject &m)
{
    const QString re = m.value(QStringLiteral("id")).toString();
    const QString resource = m.value(QStringLiteral("resource")).toString();
    EditRequest *r = m_requests.find(resource, p->owner);
    if (!r) {
        sendError(p, QStringLiteral("BAD_OP"), re, QStringLiteral("no open request"));
        return;
    }
    if (!m_requests.mayForce(*r)) { // only after the waiting time with no answer
        sendError(p, QStringLiteral("LOCK_HELD"), re, QStringLiteral("the waiting time has not run out"));
        return;
    }
    const Lock *held = m_locks.find(resource);
    if (!held) { // it was given up meanwhile
        m_requests.cancel(resource, p->owner);
        const LockTable::Attempt a = m_locks.acquire(p->owner, p->name, {resource});
        if (a.ok && !a.locks.isEmpty())
            sendLockGranted(p, a.locks.first(), re);
        broadcastLocks();
        return;
    }
    // the last committed state is kept first; when that fails nothing changes
    QString err;
    const QString label = QStringLiteral("Before takeover by %1").arg(p->name);
    const bool kept = m_snapshot ? m_snapshot(resource, label, &err) : defaultSnapshot(resource, label, &err);
    if (!kept) {
        sendError(p, QStringLiteral("STORAGE_FAILED"), re, err);
        return;
    }
    Lock previous;
    bool failed = false;
    const Lock fresh = m_locks.takeOver(resource, p->owner, p->name, &previous, &failed);
    if (failed) {
        sendError(p, QStringLiteral("STORAGE_FAILED"), re);
        return;
    }
    m_requests.cancel(resource, p->owner);
    for (Peer *h : peersOfOwner(previous.owner))
        send(h, make(QLatin1String(T::LOCK_REVOKED), m_uuid, object({{QStringLiteral("resource"), resource}, {QStringLiteral("reason"), QStringLiteral("takeover")},
                                                                         {QStringLiteral("by"), p->name}})));
    sendLockGranted(p, fresh, re);
    askHolder(resource);
    broadcastLocks();
}

void HostSession::onEditCancel(Peer *p, const QJsonObject &m)
{
    const QString resource = m.value(QStringLiteral("resource")).toString();
    const bool had = m_requests.find(resource, p->owner) != nullptr;
    m_requests.cancel(resource, p->owner);
    // the holder's bar for the request goes
    if (had)
        if (const Lock *held = m_locks.find(resource))
            for (Peer *h : peersOfOwner(held->owner))
                send(h, make(QLatin1String(T::EDIT_ENDED), m_uuid, object({{QStringLiteral("resource"), resource}, {QStringLiteral("asker"), p->owner.device}})));
}

bool HostSession::defaultSnapshot(const QString &resource, const QString &label, QString *error)
{
    if (!resource.startsWith(QLatin1String("doc:")))
        return true; // only documents have a text to keep
    const QString id = resource.mid(4);
    if (!pathsafety::isSafeId(id))
        return true;
    const QString dir = QStringLiteral("%1/livesync/protective/%2/%3-%4").arg(m_folder, id).arg(m_clock->wallMs()).arg(m_seq);
    const QString src = m_folder + QStringLiteral("/content/") + id;
    QDir().mkpath(dir);
    for (const QString &n : QDir(src).entryList(QDir::Files)) {
        if (!(n.startsWith(QLatin1String("text.")) || n.startsWith(QLatin1String("notes."))))
            continue;
        if (!safesave::copyFile(src + QLatin1Char('/') + n, dir + QLatin1Char('/') + n, error))
            return false;
    }
    return safesave::writeFile(dir + QStringLiteral("/label.txt"), label.toUtf8(), error);
}

} // namespace collab
} // namespace qb
