#include "core/collab/Meeting.h"

#include "core/collab/HostSession.h"
#include "core/collab/PathClass.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QScopedValueRollback>
#include <algorithm>

namespace qb {
namespace collab {

using namespace proto;

namespace {
constexpr int kFetchAtOnce = 4;
constexpr int kMaxTries = 20;        // refusals in a row before the host's whole list is asked for again
constexpr int kMostRounds = 10;      // plans in a row that send something; after that one a minute
constexpr qint64 kYieldMs = 60000;   // a document that is being written in elsewhere is waited for this long

} // namespace

Meeting::Meeting(const Config &config, QObject *parent) : QObject(parent), m_cfg(config) {}

void Meeting::begin(const Manifest &there, const VersionMap &versions, const VersionSite &hostSite)
{
    m_there = there;
    m_versions = versions;
    m_hostSite = hostSite;
    m_indexPath.clear();
    for (const ManifestEntry &e : m_there.entries)
        if (classify(e.path).kind == PathKind::Index)
            m_indexPath = e.path;
    m_fetching.clear();
    m_request = QJsonObject();
    m_queue.clear();
    m_ownSeq = 0;
    m_refusals = 0;
    m_rounds = 0;
    m_retryAt = 0;
    m_done = false;
    m_begun = true;
    // One side counts less than the other one knows of it: its folder was put back, with all that this program keeps about it (the image of
    // a whole drive). What it has may have been made after that, under numbers that were given before.
    HostSession *own = m_cfg.own;
    const VersionSite site = own->versions().site();
    const VersionMap &here = own->versions().all();
    const bool meBack = m_versions.highest(site.name()) > site.tick || m_versions.highestRun(site.device) > site.run;
    const bool hostBack = here.highest(hostSite.name()) > hostSite.tick || here.highestRun(hostSite.device) > hostSite.run;
    if ((meBack || hostBack) && !own->inDoubt())
        own->setInDoubt(true);
    if (meBack) {
        QString why;
        if (!own->storeSite(VersionSite::goOn(site, {}, m_versions), &why)) {
            m_begun = false;
            emit failed(QStringLiteral("STORAGE_FAILED"), why);
            return;
        }
    }
    step();
}

bool Meeting::event(const QJsonObject &m)
{
    const qint64 seq = qint64(m.value(QStringLiteral("seq")).toDouble());
    if (!m_begun || seq <= m_there.seq)
        return true;
    if (seq != m_there.seq + 1 || qint64(m.value(QStringLiteral("epoch")).toDouble()) != m_there.epoch)
        return false;
    QList<ManifestEntry> &all = m_there.entries;
    const auto at = [&](const QString &path) {
        return std::lower_bound(all.begin(), all.end(), path, [](const ManifestEntry &e, const QString &p) { return e.path < p; });
    };
    for (const QJsonValue &v : m.value(QStringLiteral("files")).toArray()) {
        const QJsonObject f = v.toObject();
        const QString path = f.value(QStringLiteral("path")).toString(), kind = f.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("removeTree")) {
            all.removeIf([&](const ManifestEntry &e) { return e.path.startsWith(path + QLatin1Char('/')); });
            continue;
        }
        auto it = at(path);
        const bool known = it != all.end() && it->path == path;
        if (kind == QLatin1String("remove")) {
            if (known)
                all.erase(it);
            continue;
        }
        ManifestEntry e;
        e.path = path;
        e.sha256 = f.value(QStringLiteral("hash")).toString();
        e.size = qint64(f.value(QStringLiteral("size")).toDouble());
        e.rev = qint64(f.value(QStringLiteral("rev")).toDouble());
        if (!isHashHex(e.sha256) || !isAcceptablePath(path) || !classify(path).replicated())
            return false;
        if (known)
            *it = e;
        else
            all.insert(it, e);
    }
    const QJsonObject revs = m.value(QStringLiteral("revs")).toObject();
    for (auto it = revs.constBegin(); it != revs.constEnd(); ++it)
        m_there.revs.insert(it.key(), qint64(it.value().toDouble()));
    m_versions.take(m.value(QStringLiteral("versions")).toObject());
    m_there.seq = seq;
    m_done = false;
    return true;
}

bool Meeting::reads(const QString &path, QByteArray *out) const
{
    const ManifestEntry *e = m_there.find(path);
    if (!e)
        return false;
    if (const ManifestEntry *own = m_cfg.own->fileHere(path); own && own->sha256 == e->sha256)
        return vault::readFile(m_cfg.own->folder() + QLatin1Char('/') + path, out);
    return m_cfg.store->has(e->sha256) && m_cfg.store->readHostsFile(e->sha256, out);
}

bool Meeting::want(const QStringList &paths)
{
    bool all = true;
    for (const QString &path : paths) {
        const ManifestEntry *e = m_there.find(path);
        if (!e)
            continue;
        if (const ManifestEntry *own = m_cfg.own->fileHere(path); own && own->sha256 == e->sha256)
            continue;
        if (m_cfg.store->has(e->sha256))
            continue;
        all = false;
        if (m_fetching.contains(e->sha256) || m_fetching.size() >= kFetchAtOnce)
            continue;
        m_fetching.insert(e->sha256);
        m_cfg.fetch(e->sha256);
    }
    return all;
}

void Meeting::received(const QString &hash)
{
    m_failures.remove(hash);
    if (m_fetching.remove(hash) && m_fetching.isEmpty())
        step();
}

void Meeting::failedToFetch(const QString &hash, const QString &code)
{
    if (!m_fetching.remove(hash))
        return;
    // (a commit replaced the content meanwhile, mostly: its event is on its way)
    if (++m_failures[hash] <= kMaxTries) {
        later(250);
        return;
    }
    m_failures.remove(hash);
    later(5000); // (this device's drive is full, mostly: until it has space again)
    emit failed(code == QLatin1String("NO_SPACE") ? QStringLiteral("NO_SPACE_HERE") : code, QStringLiteral("a file of the host could not be fetched"));
}

void Meeting::setOthersWriting(const QSet<QString> &docs)
{
    const qint64 now = m_cfg.clock->now();
    m_writing.removeIf([&](const QHash<QString, qint64>::iterator it) { return !docs.contains(it.key()); });
    for (const QString &d : docs)
        if (!m_writing.contains(d))
            m_writing.insert(d, now);
    const bool waited = m_waits;
    m_yield.intersect(docs);
    if (waited)
        step();
}

void Meeting::stop()
{
    m_begun = m_done = false;
    disconnect();
}

void Meeting::tick()
{
    if (!m_begun)
        return;
    const qint64 now = m_cfg.clock->now();
    bool look = m_retryAt && now >= m_retryAt;
    for (auto it = m_writing.constBegin(); it != m_writing.constEnd(); ++it)
        if (now - it.value() >= kYieldMs && !m_yield.contains(it.key())) {
            m_yield.insert(it.key());
            look = look || m_waits;
        }
    if (look) {
        m_retryAt = 0;
        step();
    }
}

ReconcileInput Meeting::input()
{
    HostSession *own = m_cfg.own;
    ReconcileInput in;
    const QString folder = own->folder();
    in.here.files = own->manifest();
    in.here.versions = own->versions().all();
    in.here.read = [folder](const QString &path, QByteArray *out) {
        return vault::readFile(folder + QLatin1Char('/') + path, out) ? ReconcileInput::Read::Ok : ReconcileInput::Read::Failed;
    };
    for (const ManifestEntry &e : in.here.files.entries)
        if (classify(e.path).kind == PathKind::Index)
            in.here.read(e.path, &in.here.index);
    in.host.files = m_there;
    in.host.versions = m_versions;
    in.host.read = [this](const QString &path, QByteArray *out) {
        const ManifestEntry *e = m_there.find(path);
        const ManifestEntry *here = m_cfg.own->fileHere(path);
        if (!e || (!(here && here->sha256 == e->sha256) && !m_cfg.store->has(e->sha256)))
            return ReconcileInput::Read::Missing;
        return reads(path, out) ? ReconcileInput::Read::Ok : ReconcileInput::Read::Failed;
    };
    in.host.read(m_indexPath, &in.host.index);
    in.device = m_cfg.deviceId;
    in.now = m_cfg.clock->wallMs();
    in.encrypted = vault::seals(folder + QLatin1Char('/') + m_indexPath);
    in.nameOf = m_cfg.nameOf;
    in.writing = own->writingHere(m_cfg.deviceId);
    for (auto it = m_writing.constBegin(); it != m_writing.constEnd(); ++it)
        (m_yield.contains(it.key()) ? in.yield : in.held).insert(it.key());
    in.earlier = [own](const QString &key) { return own->earlier(key); };
    in.changedHere = m_unlike;
    in.inDoubt = own->inDoubt();
    in.doubtSince = own->doubtSince();
    return in;
}

// what is to be sent now; false: something has to happen first
bool Meeting::plan()
{
    if (!want({m_indexPath}))
        return false;
    VersionSite site = m_cfg.own->versions().site();
    const qint64 number = site.tick;
    ReconcileInput in = input();
    in.site = &site;
    const ReconcilePlan p = reconcile(in);
    if (!p.error.isEmpty()) {
        later(5000);
        emit failed(QStringLiteral("STORAGE_FAILED"), p.error);
        return false;
    }
    if (!p.need.isEmpty()) {
        want(p.need);
        return false;
    }
    m_waits = !p.waiting.isEmpty();
    if (!p.requests.isEmpty()) {
        if (p.bothChanged && m_cfg.backupMade && !m_cfg.backupMade()) {
            later(250);
            return false;
        }
        QString why;
        if (site.tick != number && !m_cfg.own->storeSite(site, &why)) {
            later(5000);
            emit failed(QStringLiteral("STORAGE_FAILED"), why);
            return false;
        }
    }
    m_queue = p.requests;
    m_contents = p.contents;
    m_conflicts = p.conflicts;
    m_notes = p.notes;
    m_plannedFor = m_cfg.own->seq();
    return true;
}

bool Meeting::isCurrent() const { return m_plannedFor == m_cfg.own->seq(); }

void Meeting::step()
{
    if (!m_begun || m_inStep)
        return;
    bool finishedNow = false;
    {
        const QScopedValueRollback<bool> guard(m_inStep, true);
        m_done = false;
        while (m_cfg.clock->now() >= m_retryAt && m_request.isEmpty() && m_fetching.isEmpty() && m_there.seq >= m_ownSeq) {
            if (!m_queue.isEmpty() && m_plannedFor == m_cfg.own->seq()) {
                sendNext();
                break;
            }
            m_queue.clear();
            if (!plan())
                break;
            if (!m_queue.isEmpty()) {
                // (0.111.0) One plan is enough where nothing changes, a few where the others go on writing. A fault that lets a device send the same again and
                // again must not fill the project: it goes on once a minute then
                m_rounds = m_roundsAt == m_cfg.own->seq() ? m_rounds + 1 : 1;
                m_roundsAt = m_cfg.own->seq();
                if (m_rounds <= kMostRounds)
                    continue;
                m_rounds = kMostRounds - 1;
                m_queue.clear();
                later(kYieldMs);
                break;
            }
            if (m_waits)
                break;
            m_difference = compare(m_there, m_cfg.own->manifest());
            if (!want(m_difference.fetch))
                break;
            const qsizetype known = m_unlike.size();
            for (const QString &path : std::as_const(m_difference.fetch)) {
                const PathInfo info = classify(path);
                const QString key = fileKey(path);
                const VersionVector v = m_versions.vector(key);
                if (!info.capturable() || info.kind == PathKind::Index || info.kind == PathKind::Marker || m_unlike.contains(key) || v.isEmpty()
                    || v != m_cfg.own->versions().all().vector(key) || !m_cfg.own->fileHere(path))
                    continue;
                QByteArray here, there;
                if (!vault::readFile(m_cfg.own->folder() + QLatin1Char('/') + path, &here) || !reads(path, &there) || here != there)
                    m_unlike.insert(key, m_cfg.own->versions().site());
            }
            if (m_unlike.size() != known)
                continue;
            finishedNow = m_done = true;
            m_rounds = 0;
            break;
        }
    }
    if (finishedNow)
        emit finished();
}

void Meeting::sendNext()
{
    const ReconcilePlan::Request &r = m_queue.first();
    Unit u;
    u.name = QStringLiteral("meeting");
    u.ops = r.ops;
    QStringList hashes;
    for (const ReconcilePlan::File &f : r.files) {
        FileOp o;
        o.kind = f.what == ReconcilePlan::File::Put ? FileOp::Put : FileOp::Remove;
        o.path = f.path;
        if (o.kind == FileOp::Put) {
            QByteArray bytes = m_contents.value(f.made);
            QString why;
            if (!f.copyOf.isEmpty() && !vault::readFile(m_cfg.own->folder() + QLatin1Char('/') + f.copyOf, &bytes, &why)) {
                later(5000);
                emit failed(QStringLiteral("STORAGE_FAILED"), why);
                return;
            }
            o.hash = m_cfg.store->put(bytes, &why);
            if (o.hash.isEmpty()) {
                later(5000);
                emit failed(QStringLiteral("STORAGE_FAILED"), why);
                return;
            }
            o.size = bytes.size();
            if (!hashes.contains(o.hash))
                hashes << o.hash;
        }
        u.files << o;
    }
    QJsonObject body{{QStringLiteral("opId"), newId()},
                     {QStringLiteral("epoch"), double(m_there.epoch)},
                     {QStringLiteral("baseSeq"), double(m_there.seq)},
                     {QStringLiteral("units"), u.ops.isEmpty() && u.files.isEmpty() ? QJsonArray() : QJsonArray{toJson(u)}},
                     {QStringLiteral("locks"), QJsonArray()},
                     {QStringLiteral("versions"), r.versions}};
    m_request = make(QLatin1String(T::COMMIT_REQUEST), m_cfg.uuid, body);
    m_requestSent = false;
    if (hashes.isEmpty() || !m_cfg.upload(hashes))
        sendRequest();
}

void Meeting::sent()
{
    if (!m_request.isEmpty() && !m_requestSent)
        sendRequest();
}

void Meeting::sendRequest()
{
    m_requestSent = true;
    m_cfg.send(m_request);
}

void Meeting::again()
{
    m_queue.clear();
    m_rounds = qMax(0, m_rounds - 1); // (nothing came of it)
    if (++m_refusals > kMaxTries) {
        m_refusals = 0;
        m_begun = false; // (begin() is called again with the host's list)
        emit needsList();
        return;
    }
    later(m_refusals > 1 ? 250 : 0);
    step();
}

void Meeting::result(const QJsonObject &m)
{
    if (m_request.isEmpty() || m.value(QStringLiteral("opId")).toString() != m_request.value(QStringLiteral("opId")).toString())
        return;
    const QString status = m.value(QStringLiteral("status")).toString(), code = m.value(QStringLiteral("code")).toString();
    if (status == QLatin1String("ok"))
        for (const QJsonValue &u : m_request.value(QStringLiteral("units")).toArray())
            for (const QJsonValue &f : u.toObject().value(QStringLiteral("files")).toArray())
                if (const QString h = f.toObject().value(QStringLiteral("hash")).toString(); !h.isEmpty())
                    m_cfg.store->remove(h);
    m_request = QJsonObject();
    if (status == QLatin1String("ok")) {
        m_refusals = 0;
        m_ownSeq = qMax(m_ownSeq, qint64(m.value(QStringLiteral("seq")).toDouble()));
        if (!m_queue.isEmpty())
            m_queue.removeFirst();
        if (m_queue.isEmpty() && (!m_conflicts.isEmpty() || !m_notes.isEmpty()))
            emit told(std::exchange(m_conflicts, {}), std::exchange(m_notes, {}));
        step();
        return;
    }
    if (status == QLatin1String("rejected")) {
        for (const QJsonValue &v : m.value(QStringLiteral("rejected")).toArray()) {
            const QJsonObject o = v.toObject();
            if (o.value(QStringLiteral("code")).toString() == QLatin1String("LOCK_HELD"))
                if (const QString doc = o.value(QStringLiteral("detail")).toString().section(QLatin1Char(':'), 1); !doc.isEmpty() && !m_writing.contains(doc))
                    m_writing.insert(doc, m_cfg.clock->now());
        }
        if (code == QLatin1String("VERSION_CHANGED") || code == QLatin1String("LOCK_HELD") || code == QLatin1String("BLOB_MISSING")
            || code == QLatin1String("LOCK_STALE")) {
            again();
            return;
        }
    }
    m_queue.clear();
    if (code == QLatin1String("NO_SPACE") || code == QLatin1String("HOST_BUSY") || code == QLatin1String("STORAGE_FAILED")) {
        later(5000);
        if (code != QLatin1String("HOST_BUSY"))
            emit failed(code, QStringLiteral("the host cannot save now"));
        return;
    }
    later(30000);
    emit failed(code, QString::fromUtf8(QJsonDocument(m.value(QStringLiteral("rejected")).toArray()).toJson(QJsonDocument::Compact)).left(500));
}

} // namespace collab
} // namespace qb
