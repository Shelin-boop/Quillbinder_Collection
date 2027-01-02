// Live Sync, a change of this device that the host does not take as it is (0.111.0): another device changed the same thing meanwhile, or
// writes in it now. Before 0.111.0 such a change became a recovery draft. Now both are brought together as at a meeting (Meeting.h), by the
// same rules (Reconcile.h): "here" is the copy of the project with the changes in it that wait, "there" the copy as it is. What only this
// device changed goes to the host, what both changed becomes a question to the writer in the project. The changes stay in the outbox, set
// aside, until the host has everything, so nothing is lost by any interruption: it is worked out again from them.
#include "core/collab/ClientSession.h"

#include "core/StoryBoard.h"
#include "core/SyncSafety.h"
#include "core/collab/HostSession.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/collab/Reconcile.h"
#include "core/collab/Versions.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QDir>
#include <QDomDocument>
#include <QFileInfo>
#include <QJsonArray>
#include <algorithm>
#include <memory>

namespace qb {
namespace collab {

using namespace proto;

namespace {

constexpr qint64 kYieldMs = 60000; // a document that is being written in elsewhere is waited for this long (as Meeting.cpp)

QString indexFileIn(const QString &folder) { return syncsafe::projectFileIn(folder); }

QString plainItem(const QString &id)
{
    QDomDocument d;
    QDomElement e = d.createElement(QStringLiteral("Item")), t = d.createElement(QStringLiteral("Title"));
    e.setAttribute(QStringLiteral("id"), id);
    e.setAttribute(QStringLiteral("type"), QStringLiteral("Text"));
    t.appendChild(d.createTextNode(QCoreApplication::translate("qb::collab", "Text of a deleted document")));
    e.appendChild(t);
    d.appendChild(e);
    return d.toString(-1);
}

} // namespace

const VersionMap &ClientSession::versionsNow() const { return m_cfg.loopback && m_cfg.host ? m_cfg.host->versions().all() : m_versions.all(); }

ClientSession::Newer ClientSession::Newer::changedBy(const QJsonArray &list, const QStringList &paths, const QStringList &of, const QString &folder)
{
    Newer n;
    OpList ops;
    bool deletes = false, all = false;
    for (const QJsonValue &v : list) {
        Op op;
        all = all || !v.isObject() || !fromJson(v.toObject(), &op);
        deletes = deletes || op.kind == Op::ItemDelete;
        ops << op;
    }
    if (all || (deletes && folder.isEmpty())) {
        n.resources = QSet<QString>(of.begin(), of.end());
        return n;
    }
    if (deletes) { // (everything below a deleted item went with it)
        const IndexParts now(vault::readOrEmpty(folder + QLatin1Char('/') + indexFileIn(folder)));
        for (const QString &r : of)
            if (r.contains(QLatin1Char(':')) && !now.has(r.section(QLatin1Char(':'), 1)))
                n.resources.insert(r);
    }
    const QStringList keys = keysOf(ops, paths, IndexParts(QByteArray()), IndexParts(QByteArray()), {});
    n.keys = QSet<QString>(keys.begin(), keys.end());
    return n;
}

// what a change was made from, by key: the version, and of an item's fields, of a section, and of a story file what they were ({} for one whose window had not
// taken in the newest state)
QJsonObject ClientSession::madeFrom(const QList<Unit> &units, const Newer &newer) const
{
    const VersionMap &now = versionsNow();
    std::unique_ptr<IndexParts> index;
    QJsonObject out;
    const auto known = [&](const QStringList &resources) {
        return std::none_of(resources.begin(), resources.end(), [&](const QString &r) { return newer.resources.contains(r); });
    };
    const auto parts = [&]() -> const IndexParts & {
        if (!index)
            index = std::make_unique<IndexParts>(vault::readOrEmpty(m_cfg.folder + QLatin1Char('/') + indexFileIn(m_cfg.folder)));
        return *index;
    };
    const auto add = [&](const QString &key, bool sure, const QString &item, const QString &section) {
        if (out.contains(key))
            return;
        if (!sure || newer.keys.contains(key)) {
            out.insert(key, QJsonObject());
            return;
        }
        QJsonObject o{{QStringLiteral("v"), now.vector(key).toJson()}};
        if (!item.isEmpty() || !section.isEmpty())
            o.insert(QStringLiteral("was"), item.isEmpty() ? parts().section(section) : parts().item(item));
        out.insert(key, o);
    };
    QSet<QString> deleted; // (with everything below them: what the writer knew of them, so that nothing newer goes with them)
    for (const Unit &u : units) {
        for (const Op &op : u.ops) {
            const bool sure = known(resourcesOfOp(op));
            if (op.kind == Op::Section) {
                add(sectionKey(op.name), sure, QString(), op.name);
            } else if (op.kind == Op::ItemDelete) {
                for (const QString &id : parts().below(op.id)) {
                    deleted.insert(id);
                    const bool knows = sure && known({QStringLiteral("doc:") + id});
                    add(itemKey(id), knows, QString(), QString());
                    add(placeKey(id), knows, QString(), QString());
                }
            } else {
                if (op.kind == Op::ItemFields)
                    add(itemKey(op.id), sure, op.id, QString());
                else
                    add(placeKey(op.id), sure, QString(), QString());
            }
        }
        for (const FileOp &f : u.files)
            if (const PathInfo info = classify(f.path); f.kind != FileOp::RemoveTree && info.capturable() && info.kind != PathKind::Index) {
                const QString key = fileKey(f.path);
                add(key, known(resourcesOfPath(f.path)), QString(), QString());
                // (0.116.0: of a story file also what it was, so that two changes of it become one: see Reconcile.cpp)
                if (QJsonObject o = out.value(key).toObject(); story::isPart(f.path) && o.contains(QStringLiteral("v")) && !o.contains(QStringLiteral("was")))
                    if (const QByteArray was = vault::readOrEmpty(m_cfg.folder + QLatin1Char('/') + f.path); !was.isEmpty()) {
                        o.insert(QStringLiteral("was"), QString::fromUtf8(was));
                        out.insert(key, o);
                    }
            }
    }
    if (!deleted.isEmpty())
        for (const QString &key : now.keys())
            if (key.startsWith(QLatin1String("f:content/")) || key.startsWith(QLatin1String("f:snapshots/")))
                if (const QString path = key.mid(2); deleted.contains(path.section(QLatin1Char('/'), 1, 1)))
                    add(key, known(resourcesOfPath(path)), QString(), QString());
    return out;
}

// The host did not take this change: it is set aside, with everything that this device changed after it (which goes on from it)
// (the session ends soon: a document that another device writes in is not waited for any more)
void ClientSession::settleNow()
{
    m_noWaiting = true;
    m_asideLookAt = 0;
    pumpOutbox();
}

void ClientSession::setAside(const QString &opId)
{
    QStringList ids;
    bool after = false;
    for (const OutboxEntry &e : m_outbox->pending()) {
        after = after || e.opId == opId;
        if (after && !e.aside && !m_confirmed.contains(e.opId))
            ids << e.opId;
    }
    m_inFlight.clear();
    m_requestSent = false;
    for (const QString &id : std::as_const(ids)) {
        QString err;
        if (!m_outbox->setAside(id, &err)) { // (the drive is full, mostly: it is sent again later, and refused again)
            m_retryAt = (m_cfg.clock ? m_cfg.clock->now() : 0) + 5000;
            emit problem(id, QStringLiteral("STORAGE_FAILED"));
            return;
        }
        emit wasSetAside(id);
    }
    m_retryAt = 0;
    pumpOutbox();
}

// (another device deleted an item that a waiting change of this device is about: what the copy has of it is kept with the change)
void ClientSession::keepForWaiting(const QJsonArray &ops)
{
    QStringList gone;
    for (const QJsonValue &v : ops)
        if (Op op; v.isObject() && fromJson(v.toObject(), &op) && op.kind == Op::ItemDelete)
            gone << op.id;
    if (gone.isEmpty() || m_outbox->pending().isEmpty())
        return;
    const IndexParts index(vault::readOrEmpty(m_cfg.folder + QLatin1Char('/') + indexFileIn(m_cfg.folder)));
    QSet<QString> items;
    for (const QString &id : std::as_const(gone))
        for (const QString &below : index.below(id))
            items.insert(below);
    for (const OutboxEntry &e : m_outbox->pending()) {
        QSet<QString> wanted;
        for (const QJsonValue &v : e.units) {
            Unit u;
            if (!v.isObject() || !fromJson(v.toObject(), &u))
                continue;
            for (const Op &op : std::as_const(u.ops))
                if (op.kind == Op::ItemFields && items.contains(op.id))
                    wanted.insert(op.id);
            for (const FileOp &f : std::as_const(u.files))
                if (const QString id = f.path.startsWith(QLatin1String("content/")) ? f.path.section(QLatin1Char('/'), 1, 1) : QString();
                    f.kind == FileOp::Put && items.contains(id))
                    wanted.insert(id);
        }
        for (const QString &id : std::as_const(wanted)) {
            QHash<QString, QByteArray> files;
            const QString folder = m_cfg.folder + QStringLiteral("/content/") + id;
            for (const QString &name : QDir(folder).entryList(QDir::Files))
                if (QByteArray bytes; classify(QStringLiteral("content/") + id + QLatin1Char('/') + name).capturable() && vault::readFile(folder + QLatin1Char('/') + name, &bytes))
                    files.insert(QStringLiteral("content/") + id + QLatin1Char('/') + name, bytes);
            m_outbox->keepItem(e.opId, id, index.item(id), index.parentOf(id), files);
        }
    }
}

// the copy of the project with the changes in it that are set aside
bool ClientSession::sideHere(const QList<OutboxEntry> &aside, ReconcileInput *in, QHash<QString, QString> *contents)
{
    ReconcileInput::Side &here = in->here;
    here = in->host;
    QHash<QString, ManifestEntry> files;
    for (const ManifestEntry &e : std::as_const(here.files.entries))
        files.insert(e.path, e);
    QHash<QString, QJsonObject> from; // key -> what the first of the changes was made from
    for (const OutboxEntry &e : aside)
        for (auto it = e.from.constBegin(); it != e.from.constEnd(); ++it)
            if (!from.contains(it.key()))
                from.insert(it.key(), it.value().toObject());
    const auto putFile = [&](const QString &path, const QString &hash, qint64 size) {
        ManifestEntry m;
        m.path = path;
        m.sha256 = hash;
        m.size = size;
        files.insert(path, m);
        contents->insert(path, hash);
    };
    for (const OutboxEntry &e : aside) {
        const IndexParts before(here.index);
        OpList ops, given;
        QList<FileOp> changes;
        for (const QJsonValue &v : e.units) {
            Unit u;
            if (!v.isObject() || !fromJson(v.toObject(), &u))
                return false;
            given << u.ops;
            changes << u.files;
        }
        const QString top = before.order().value(0);
        QSet<QString> there;
        for (const QString &id : before.order())
            there.insert(id);
        // an item that is gone meanwhile comes back with what is known of it
        const auto bringBack = [&](const QString &id, const QString &element) {
            const QJsonObject kept = e.kept.value(id).toObject();
            Op op;
            op.kind = Op::ItemCreate;
            op.id = id;
            op.element = !element.isEmpty() ? element : kept.contains(QStringLiteral("element")) ? kept.value(QStringLiteral("element")).toString() : plainItem(id);
            op.parent = there.contains(kept.value(QStringLiteral("parent")).toString()) ? kept.value(QStringLiteral("parent")).toString() : top;
            const QStringList in = before.childrenOf(op.parent);
            op.after = in.isEmpty() ? QString() : in.last();
            ops << op;
            there.insert(id);
            const QJsonObject keptFiles = kept.value(QStringLiteral("files")).toObject();
            for (auto it = keptFiles.constBegin(); it != keptFiles.constEnd(); ++it)
                if (!files.contains(it.key()))
                    putFile(it.key(), it.value().toArray().at(0).toString(), qint64(it.value().toArray().at(1).toDouble()));
        };
        for (Op op : std::as_const(given)) {
            if (op.kind == Op::Section) {
                ops << op;
            } else if (op.kind == Op::ItemCreate) {
                if (there.contains(op.id)) {
                    op.kind = Op::ItemFields;
                } else if (!op.parent.isEmpty() && !there.contains(op.parent)) {
                    op.parent = top;
                    op.after.clear();
                }
                ops << op;
                there.insert(op.id);
            } else if (op.kind == Op::ItemFields && !there.contains(op.id)) {
                bringBack(op.id, op.element);
            } else if (there.contains(op.id) && (op.parent.isEmpty() || there.contains(op.parent))) {
                ops << op;
            }
        }
        for (const FileOp &f : std::as_const(changes))
            if (const QString id = f.path.startsWith(QLatin1String("content/")) ? f.path.section(QLatin1Char('/'), 1, 1) : QString();
                f.kind == FileOp::Put && !id.isEmpty() && !there.contains(id))
                bringBack(id, QString());
        QByteArray index = here.index;
        OpList failed;
        applyToIndex(&index, ops, nullptr, &failed);
        for (const Op &op : std::as_const(failed)) // (a place that does not fit any more: the item stays where the others have it)
            if (op.kind == Op::ItemCreate) {
                Op again = op;
                again.parent = top;
                again.after.clear();
                applyToIndex(&index, {again});
            }
        here.index = index;
        const IndexParts after(index);
        QStringList paths;
        for (const FileOp &f : std::as_const(changes)) {
            if (f.kind == FileOp::Put) {
                putFile(f.path, f.hash, f.size);
                paths << f.path;
                continue;
            }
            for (const QString &path : files.keys())
                if (path == f.path || (f.kind == FileOp::RemoveTree && path.startsWith(f.path + QLatin1Char('/')) && !after.has(classify(path).id))) {
                    files.remove(path);
                    paths << path;
                }
        }
        const QStringList keys = keysOf(ops, paths, before, after, files.keys());
        const QStringList gone = deletedItems(ops, before, after);
        const auto wentWith = [&](const QString &path) {
            return (path.startsWith(QLatin1String("content/")) || path.startsWith(QLatin1String("snapshots/"))) && gone.contains(path.section(QLatin1Char('/'), 1, 1));
        };
        for (const QString &path : gone.isEmpty() ? QStringList() : files.keys())
            if (wentWith(path))
                files.remove(path);
        for (const QString &key : keys) {
            Version v;
            v.by = m_cfg.deviceId;
            v.at = e.tick.at;
            bool sure = true;
            if (from.contains(key)) {
                sure = !from.value(key).isEmpty() && VersionVector::fromJson(from.value(key).value(QStringLiteral("v")), &v.v);
            } else {
                // (what went with an item that this device deleted, though it did not know of it, is no part of its change)
                sure = !(key.startsWith(QLatin1String("f:")) ? wentWith(key.mid(2)) : gone.contains(key.mid(2)));
                if (sure)
                    v.v = here.versions.vector(key);
            }
            v.v.set(e.tick.site, e.tick.n);
            if (!sure && !in->host.versions.vector(key).holds(v.v))
                in->changedHere.insert(key, VersionSite()); // (one plan only: it stays so)
            here.versions.set(key, v);
            from.insert(key, QJsonObject{{QStringLiteral("v"), v.v.toJson()}, {QStringLiteral("was"), from.value(key).value(QStringLiteral("was"))}});
        }
    }
    here.files.entries = files.values();
    std::sort(here.files.entries.begin(), here.files.entries.end(), [](const ManifestEntry &a, const ManifestEntry &b) { return a.path < b.path; });
    // what an item or a section was when it was changed here: both changes go into one where they are about different things
    in->earlier = [aside](const QString &key) {
        QList<std::pair<VersionVector, QString>> l;
        for (const OutboxEntry &e : aside)
            if (const QJsonObject o = e.from.value(key).toObject(); o.contains(QStringLiteral("was"))) {
                VersionVector v;
                if (VersionVector::fromJson(o.value(QStringLiteral("v")), &v))
                    l << std::make_pair(v, o.value(QStringLiteral("was")).toString());
                break;
            }
        return l;
    };
    return true;
}

// The next step for the changes that are set aside. True: something is on its way or has to wait, so nothing else is sent now; false: only
// what another device is writing in is left, and the rest of the outbox goes on.
bool ClientSession::settleAside()
{
    const qint64 now = m_cfg.clock ? m_cfg.clock->now() : 0;
    m_asideLookAt = 0;
    if (m_seq < m_head || m_seq < m_asideSeq || m_applying) { // (the host's newest state first)
        m_retryAt = now + 100;
        return true;
    }
    QList<OutboxEntry> aside;
    for (const OutboxEntry &e : m_outbox->pending())
        if (e.aside && !m_confirmed.contains(e.opId))
            aside << e;
    const auto giveUp = [&](const QString &why) { // (cannot happen by what other devices do; whatever it is, nothing is lost)
        for (const OutboxEntry &e : std::as_const(aside))
            toDraft(e.opId, why);
        return true;
    };
    const auto later = [&](const QString &code) {
        m_retryAt = now + 5000;
        emit problem(aside.first().opId, code);
        return true;
    };
    VersionSite site = m_cfg.loopback && m_cfg.host ? m_cfg.host->versions().site() : m_versions.site();
    const qint64 number = site.tick;
    for (OutboxEntry &e : aside) {
        if (std::any_of(e.blobs.constBegin(), e.blobs.constEnd(), [this](const QString &h) { return !m_outbox->blobs().has(h); }))
            return giveUp(QStringLiteral("BLOB_MISSING"));
        if (e.tick.isValid())
            continue;
        e.tick = ChangeTick{site.name(), ++site.tick, e.createdMs};
        if (!m_outbox->setTick(e.opId, e.tick))
            return later(QStringLiteral("STORAGE_FAILED"));
    }
    ReconcileInput in;
    const QString folder = m_cfg.folder;
    if (m_cfg.loopback && m_cfg.host)
        in.host.files = m_cfg.host->manifest();
    else if (QString err; !Manifest::scan(folder, folder + QStringLiteral("/livesync-local/hashes.json"), {}, &in.host.files, &err))
        return later(QStringLiteral("STORAGE_FAILED"));
    in.host.versions = versionsNow();
    in.host.read = [folder](const QString &path, QByteArray *out) {
        return vault::readFile(folder + QLatin1Char('/') + path, out) ? ReconcileInput::Read::Ok : ReconcileInput::Read::Failed;
    };
    const QString indexPath = indexFileIn(folder);
    if (indexPath.isEmpty() || in.host.read(indexPath, &in.host.index) != ReconcileInput::Read::Ok)
        return later(QStringLiteral("STORAGE_FAILED"));
    QHash<QString, QString> contents;
    if (!sideHere(aside, &in, &contents))
        return giveUp(QStringLiteral("DAMAGED"));
    in.here.read = [this, folder, contents](const QString &path, QByteArray *out) {
        const bool ok = contents.contains(path) ? m_outbox->blobs().read(contents.value(path), out) : vault::readFile(folder + QLatin1Char('/') + path, out);
        return ok ? ReconcileInput::Read::Ok : ReconcileInput::Read::Failed;
    };
    in.site = &site;
    in.device = m_cfg.deviceId;
    in.now = m_cfg.clock ? m_cfg.clock->wallMs() : 0;
    in.encrypted = vault::seals(folder + QLatin1Char('/') + indexPath);
    in.nameOf = m_cfg.nameOf;
    for (const QString &r : m_held.keys())
        if (r.startsWith(QLatin1String("doc:")))
            in.writing.insert(r.mid(4));
    QHash<QString, qint64> waiting;
    for (auto it = m_others.constBegin(); it != m_others.constEnd(); ++it)
        if (const QString doc = it.key().section(QLatin1Char(':'), 1); !doc.isEmpty()) {
            waiting.insert(doc, m_asideWaits.value(doc, now));
            (m_noWaiting || now - waiting.value(doc) >= kYieldMs ? in.yield : in.held).insert(doc);
        }
    const ReconcilePlan plan = reconcile(in);
    if (!plan.error.isEmpty() || !plan.need.isEmpty())
        return giveUp(QStringLiteral("REJECTED"));
    if (site.tick != number) {
        if (m_cfg.loopback && m_cfg.host) {
            if (!m_cfg.host->storeSite(site))
                return later(QStringLiteral("STORAGE_FAILED"));
        } else {
            m_versions.setSite(site);
            emit counted(site);
        }
    }
    m_asideWaits = plan.waiting.isEmpty() ? QHash<QString, qint64>() : waiting;
    m_asideFor = plan.requests.isEmpty() ? plan.waiting.value(0) : QString();
    if (plan.requests.isEmpty()) {
        if (!plan.waiting.isEmpty()) {
            m_asideLookAt = now + 1000;
            return false;
        }
        // everything is there: what became another thing than it was made here comes to the windows like a change of another device
        Became b;
        QSet<QString> changed;
        for (const ManifestEntry &e : std::as_const(in.here.files.entries))
            if (contents.contains(e.path) || !in.host.files.find(e.path))
                changed.insert(e.path);
        for (const ManifestEntry &e : std::as_const(in.host.files.entries))
            if (!in.here.files.find(e.path))
                changed.insert(e.path);
        for (const QString &path : std::as_const(changed)) {
            QByteArray x, y;
            const bool there = in.host.files.find(path), here = in.here.files.find(path);
            if (classify(path).kind == PathKind::Index
                || (there && here && in.here.read(path, &x) == ReconcileInput::Read::Ok && in.host.read(path, &y) == ReconcileInput::Read::Ok && x == y))
                continue;
            b.paths << path;
            for (const QString &r : resourcesOfPath(path))
                b.before.insert(r, kNotRead);
        }
        b.paths.sort();
        b.ops = diffIndex(in.here.index, in.host.index);
        for (const Op &op : std::as_const(b.ops))
            for (const QString &r : resourcesOfOp(op))
                b.before.insert(r, kNotRead);
        for (const OutboxEntry &e : std::as_const(aside))
            m_outbox->done(e.opId);
        if (!b.ops.isEmpty() || !b.paths.isEmpty())
            emit cameBack(b);
        for (const OutboxEntry &e : std::as_const(aside))
            emit asideDone(e.opId);
        return false;
    }
    // (one request after the other: each is right by itself, and the rest is worked out anew after it)
    const ReconcilePlan::Request &r = plan.requests.first();
    Unit u;
    u.name = QStringLiteral("aside");
    u.ops = r.ops;
    QStringList hashes;
    for (const ReconcilePlan::File &f : r.files) {
        FileOp o;
        o.kind = f.what == ReconcilePlan::File::Put ? FileOp::Put : FileOp::Remove;
        o.path = f.path;
        if (o.kind == FileOp::Put) {
            QByteArray bytes = plan.contents.value(f.made);
            if (!f.copyOf.isEmpty() && in.here.read(f.copyOf, &bytes) != ReconcileInput::Read::Ok)
                return later(QStringLiteral("STORAGE_FAILED"));
            o.hash = m_outbox->blobs().put(bytes);
            if (o.hash.isEmpty())
                return later(QStringLiteral("STORAGE_FAILED"));
            o.size = bytes.size();
            if (!hashes.contains(o.hash))
                hashes << o.hash;
        }
        u.files << o;
    }
    m_asideConflicts = plan.requests.size() == 1 ? plan.conflicts : QList<Conflict>();
    m_asideNotes = plan.requests.size() == 1 ? plan.notes : QList<ReconcilePlan::Note>();
    m_asideBlobs = hashes;
    m_inFlight = newId();
    m_requestSent = false;
    m_asideRequest = make(QLatin1String(T::COMMIT_REQUEST), m_cfg.uuid,
                          QJsonObject{{QStringLiteral("opId"), m_inFlight},
                                      {QStringLiteral("epoch"), double(m_epoch)},
                                      {QStringLiteral("baseSeq"), double(m_seq)},
                                      {QStringLiteral("units"), u.ops.isEmpty() && u.files.isEmpty() ? QJsonArray() : QJsonArray{toJson(u)}},
                                      {QStringLiteral("locks"), QJsonArray()},
                                      {QStringLiteral("versions"), r.versions}});
    const QString id = m_inFlight;
    m_ofService.insert(id);
    m_hub->sendAll(hashes);
    if (m_hub && m_hub->sendingCount() == 0 && !m_requestSent && m_inFlight == id) {
        m_requestSent = true;
        send(m_asideRequest);
    }
    return true;
}

void ClientSession::asideResult(const QJsonObject &m)
{
    const QString status = m.value(QStringLiteral("status")).toString(), code = m.value(QStringLiteral("code")).toString();
    m_asideRequest = QJsonObject();
    m_inFlight.clear();
    m_requestSent = false;
    for (const QString &h : std::as_const(m_asideBlobs))
        if (!m_outbox->referenced(h))
            m_outbox->blobs().remove(h);
    m_asideBlobs.clear();
    const qint64 now = m_cfg.clock ? m_cfg.clock->now() : 0;
    if (status == QLatin1String("ok")) {
        m_asideTries = 0;
        m_hostFull = 0;
        m_asideSeq = qint64(m.value(QStringLiteral("seq")).toDouble());
        if (!m_asideConflicts.isEmpty() || !m_asideNotes.isEmpty())
            emit meetingTold(std::exchange(m_asideConflicts, {}), std::exchange(m_asideNotes, {}));
        pumpOutbox();
        return;
    }
    if (code == QLatin1String("NO_SPACE") || code == QLatin1String("HOST_BUSY") || code == QLatin1String("STORAGE_FAILED")) {
        m_retryAt = now + 5000;
        hostCannotSave(code);
        emit problem(QString(), code);
        return;
    }
    if (code == QLatin1String("LOCK_HELD") || code == QLatin1String("LOCK_STALE")) { // (another device writes there: it takes as long as it takes)
        m_retryAt = now + qMin<qint64>(5000, 250 * ++m_asideTries);
        return;
    }
    if (code == QLatin1String("WRONG_EPOCH")) {
        m_retryAt = now + 1;
        if (!m_cfg.loopback || m_epochTries++ >= 3)
            startFullSync();
        return;
    }
    // (this copy is not up to date yet, and cannot be as long as its own drive is full: that is no fault of the changes)
    if (code == QLatin1String("VERSION_CHANGED") && m_seq < m_head) {
        m_retryAt = now + 2000;
        return;
    }
    // (something came before it, or is on its way: worked out anew)
    if (++m_asideTries < 40
        && (code == QLatin1String("VERSION_CHANGED") || code == QLatin1String("BLOB_MISSING"))) {
        m_retryAt = now + qMin<qint64>(5000, 100 * m_asideTries);
        return;
    }
    m_asideTries = 0;
    for (const OutboxEntry &e : m_outbox->pending())
        if (e.aside)
            toDraft(e.opId, code.isEmpty() ? QStringLiteral("REJECTED") : code);
}

} // namespace collab
} // namespace qb
