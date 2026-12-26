#include "core/collab/Outbox.h"

#include "core/SafeSave.h"
#include "core/collab/PathClass.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>

namespace qb {
namespace collab {

namespace {
QJsonObject toObject(const OutboxEntry &e)
{
    QJsonArray blobs;
    for (const QString &b : e.blobs)
        blobs.append(b);
    QJsonObject o{{QStringLiteral("opId"), e.opId},         {QStringLiteral("order"), double(e.order)}, {QStringLiteral("units"), e.units},
                  {QStringLiteral("blobs"), blobs},         {QStringLiteral("created"), double(e.createdMs)},
                  {QStringLiteral("reason"), e.reason}};
    if (e.tick.isValid())
        o.insert(QStringLiteral("tick"), e.tick.toJson());
    if (e.aside)
        o.insert(QStringLiteral("aside"), true);
    if (!e.from.isEmpty())
        o.insert(QStringLiteral("from"), e.from);
    if (!e.kept.isEmpty())
        o.insert(QStringLiteral("kept"), e.kept);
    return o;
}

bool fromObject(const QJsonObject &o, OutboxEntry *e)
{
    if (!o.value(QStringLiteral("opId")).isString() || !o.value(QStringLiteral("units")).isArray() || !o.value(QStringLiteral("blobs")).isArray())
        return false;
    e->opId = o.value(QStringLiteral("opId")).toString();
    e->order = qint64(o.value(QStringLiteral("order")).toDouble());
    e->units = o.value(QStringLiteral("units")).toArray();
    e->blobs.clear();
    for (const QJsonValue &v : o.value(QStringLiteral("blobs")).toArray())
        e->blobs << v.toString();
    e->createdMs = qint64(o.value(QStringLiteral("created")).toDouble());
    e->reason = o.value(QStringLiteral("reason")).toString();
    e->tick = ChangeTick::fromJson(o.value(QStringLiteral("tick")));
    e->aside = o.value(QStringLiteral("aside")).toBool();
    e->from = o.value(QStringLiteral("from")).toObject();
    e->kept = o.value(QStringLiteral("kept")).toObject();
    return !e->opId.isEmpty();
}

// the change holds fonts of the project and nothing else
bool fontsOnly(const QJsonArray &units)
{
    for (const QJsonValue &v : units) {
        proto::Unit u;
        if (!v.isObject() || !proto::fromJson(v.toObject(), &u) || !u.ops.isEmpty() || u.files.isEmpty())
            return false;
        for (const proto::FileOp &f : u.files)
            if (classify(f.path).kind != PathKind::Font)
                return false;
    }
    return !units.isEmpty();
}
} // namespace

Outbox::Outbox(const QString &root) : m_root(root), m_blobs(root + QStringLiteral("/blobs")) {}

bool Outbox::write(const QString &path, const OutboxEntry &e, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    return safesave::writeFile(path, QJsonDocument(toObject(e)).toJson(QJsonDocument::Compact), error);
}

// a file that is not damaged, only not to be read just now: the drive reported an error, or the project's key is locked
static bool notNow(crypto::Error e)
{
    return e == crypto::Error::Io || e == crypto::Error::Locked || e == crypto::Error::NoSecretKey || e == crypto::Error::Unavailable;
}

bool Outbox::load(QString *error)
{
    m_pending.clear();
    m_drafts.clear();
    m_unread = false;
    QDir().mkpath(m_root + QStringLiteral("/outbox"));
    QDir().mkpath(m_root + QStringLiteral("/drafts"));
    for (const QString &name : QDir(m_root + QStringLiteral("/outbox")).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        const QString path = m_root + QStringLiteral("/outbox/") + name;
        QByteArray raw;
        OutboxEntry e;
        crypto::Error kind = crypto::Error::None;
        if (vault::readFile(path, &raw, nullptr, &kind) && fromObject(QJsonDocument::fromJson(raw).object(), &e)) {
            m_pending << e;
            m_nextOrder = qMax(m_nextOrder, e.order + 1);
            continue;
        }
        if (notNow(kind)) { // (0.110.1) it stays where it is, for the next time; what comes now is numbered after it
            m_unread = true;
            m_nextOrder = qMax(m_nextOrder, name.section(QLatin1Char('-'), 0, 0).toLongLong() + 1);
            continue;
        }
        // a damaged entry is kept, set aside among the drafts under its file name
        e = OutboxEntry();
        e.opId = QFileInfo(name).completeBaseName();
        e.reason = QStringLiteral("DAMAGED");
        if (safesave::copyFile(path, m_root + QStringLiteral("/drafts/") + name))
            safesave::removeFile(path);
    }
    for (const QString &name : QDir(m_root + QStringLiteral("/drafts")).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QByteArray raw;
        OutboxEntry e;
        crypto::Error kind = crypto::Error::None;
        if (vault::readFile(m_root + QStringLiteral("/drafts/") + name, &raw, nullptr, &kind) && fromObject(QJsonDocument::fromJson(raw).object(), &e))
            m_drafts << e;
        else if (notNow(kind))
            m_unread = true;
    }
    std::sort(m_pending.begin(), m_pending.end(), [](const OutboxEntry &a, const OutboxEntry &b) { return a.order < b.order; });
    Q_UNUSED(error);
    return true;
}

QString Outbox::add(const QJsonArray &units, const QHash<QString, QByteArray> &byHash, qint64 createdMs, QString *error, const QString &id,
                    const ChangeTick &tick, const QJsonObject &from)
{
    OutboxEntry e;
    e.opId = id.isEmpty() ? proto::newId() : id;
    e.order = m_nextOrder;
    e.units = units;
    e.createdMs = createdMs;
    e.tick = tick;
    e.from = from;
    for (auto it = byHash.constBegin(); it != byHash.constEnd(); ++it) {
        const QString h = m_blobs.put(it.value(), error);
        if (h.isEmpty())
            return QString();
        if (h != it.key()) {
            if (error)
                *error = QStringLiteral("a blob does not match its hash");
            return QString();
        }
        e.blobs << h;
    }
    const QString path = QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId);
    if (!write(path, e, error))
        return QString();
    ++m_nextOrder;
    m_pending << e;
    return e.opId;
}

const OutboxEntry *Outbox::find(const QString &opId) const
{
    for (const OutboxEntry &e : m_pending)
        if (e.opId == opId)
            return &e;
    return nullptr;
}

bool Outbox::rewrite(OutboxEntry &e, const OutboxEntry &as, QString *error)
{
    if (!write(QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId), as, error))
        return false;
    e = as;
    return true;
}

bool Outbox::setTick(const QString &opId, const ChangeTick &tick, QString *error)
{
    for (OutboxEntry &e : m_pending)
        if (e.opId == opId) {
            OutboxEntry n = e;
            n.tick = tick;
            return rewrite(e, n, error);
        }
    return false;
}

bool Outbox::setAside(const QString &opId, QString *error)
{
    for (OutboxEntry &e : m_pending)
        if (e.opId == opId) {
            OutboxEntry n = e;
            n.aside = true;
            return rewrite(e, n, error);
        }
    return false;
}

bool Outbox::keepItem(const QString &opId, const QString &id, const QString &element, const QString &parent, const QHash<QString, QByteArray> &files)
{
    for (OutboxEntry &e : m_pending)
        if (e.opId == opId) {
            if (e.kept.contains(id))
                return true;
            OutboxEntry n = e;
            QJsonObject list;
            for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
                const QString h = m_blobs.put(it.value());
                if (h.isEmpty())
                    return false;
                list.insert(it.key(), QJsonArray{h, double(it.value().size())});
                if (!n.blobs.contains(h))
                    n.blobs << h;
            }
            n.kept.insert(id, QJsonObject{{QStringLiteral("element"), element}, {QStringLiteral("parent"), parent}, {QStringLiteral("files"), list}});
            return rewrite(e, n, nullptr);
        }
    return false;
}

qint64 Outbox::highestTick(const QString &site) const
{
    qint64 n = 0;
    for (const QList<OutboxEntry> *l : {&m_pending, &m_drafts})
        for (const OutboxEntry &e : *l)
            if (e.tick.site == site)
                n = qMax(n, e.tick.n);
    return n;
}

bool Outbox::updateUnits(const QString &opId, const QJsonArray &units, QString *error)
{
    for (OutboxEntry &e : m_pending)
        if (e.opId == opId) {
            OutboxEntry n = e;
            n.units = units;
            const QString path = QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId);
            if (!write(path, n, error))
                return false;
            e = n;
            return true;
        }
    return false;
}

bool Outbox::split(const QString &opId, const QSet<QString> &names, QString *otherId, QString *error)
{
    for (int i = 0; i < m_pending.size(); ++i) {
        const OutboxEntry whole = m_pending.at(i);
        if (whole.opId != opId)
            continue;
        OutboxEntry kept = whole, other = whole;
        kept.units = other.units = QJsonArray();
        for (const QJsonValue &v : whole.units)
            (names.contains(v.toObject().value(QStringLiteral("name")).toString()) ? kept : other).units.append(v);
        if (other.units.isEmpty() || kept.units.isEmpty())
            return true;
        for (OutboxEntry *e : {&kept, &other}) {
            e->blobs.clear();
            for (const QJsonValue &v : e->units)
                for (const QJsonValue &f : v.toObject().value(QStringLiteral("files")).toArray()) {
                    const QString h = f.toObject().value(QStringLiteral("hash")).toString();
                    if (whole.blobs.contains(h) && !e->blobs.contains(h))
                        e->blobs << h;
                }
        }
        // (at the place of the whole request: one that waits behind it may change the same thing once more, and is the newer one)
        other.opId = proto::newId();
        auto pathOf = [this](const OutboxEntry &e) { return QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId); };
        // the new entry first: a stop between the two leaves a part twice, never none of it
        if (!write(pathOf(other), other, error))
            return false;
        m_pending.insert(i + 1, other);
        if (otherId)
            *otherId = other.opId;
        if (!write(pathOf(kept), kept, error))
            return false;
        m_pending[i] = kept;
        return true;
    }
    return false;
}

bool Outbox::referenced(const QString &hash) const
{
    if (m_unread)
        return true;
    for (const OutboxEntry &e : m_pending)
        if (e.blobs.contains(hash))
            return true;
    for (const OutboxEntry &e : m_drafts)
        if (e.blobs.contains(hash))
            return true;
    return false;
}

void Outbox::collectBlobs()
{
    QSet<QString> used;
    for (const OutboxEntry &e : m_pending)
        for (const QString &h : e.blobs)
            used.insert(h);
    for (const OutboxEntry &e : m_drafts)
        for (const QString &h : e.blobs)
            used.insert(h);
    // only the blobs that an entry once named are ours to remove: the folder also holds blobs downloaded for the replica,
    // which their session removes itself
    for (const QString &h : m_released)
        if (!used.contains(h) && !m_unread)
            m_blobs.remove(h);
    m_released.clear();
}

bool Outbox::done(const QString &opId)
{
    for (int i = 0; i < m_pending.size(); ++i)
        if (m_pending.at(i).opId == opId) {
            const OutboxEntry e = m_pending.takeAt(i);
            const QString path = QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId);
            safesave::removeFile(path);
            m_released += e.blobs;
            collectBlobs();
            return true;
        }
    return false;
}

bool Outbox::toDraft(const QString &opId, const QString &reason, QString *error)
{
    for (int i = 0; i < m_pending.size(); ++i)
        if (m_pending.at(i).opId == opId) {
            OutboxEntry e = m_pending.at(i);
            e.reason = reason;
            if (fontsOnly(e.units)) // (0.111.0) nothing the writer wrote: no recovery draft; the device that has the font adds it again
                return done(opId);
            if (!write(m_root + QStringLiteral("/drafts/") + e.opId + QStringLiteral(".json"), e, error))
                return false;
            m_pending.removeAt(i);
            safesave::removeFile(QStringLiteral("%1/outbox/%2-%3.json").arg(m_root).arg(e.order, 12, 10, QLatin1Char('0')).arg(e.opId));
            m_drafts << e;
            return true;
        }
    return false;
}

bool Outbox::removeDraft(const QString &opId)
{
    for (int i = 0; i < m_drafts.size(); ++i)
        if (m_drafts.at(i).opId == opId) {
            const OutboxEntry e = m_drafts.takeAt(i);
            safesave::removeFile(m_root + QStringLiteral("/drafts/") + opId + QStringLiteral(".json"));
            m_released += e.blobs;
            collectBlobs();
            return true;
        }
    return false;
}

bool Outbox::removeDraftUnit(const QString &opId, int unit)
{
    for (OutboxEntry &d : m_drafts) {
        if (d.opId != opId || unit < 0 || unit >= d.units.size())
            continue;
        if (d.units.size() == 1)
            return removeDraft(opId);
        OutboxEntry e = d;
        e.units.removeAt(unit);
        QStringList used;
        for (const QJsonValue &v : std::as_const(e.units))
            for (const QJsonValue &f : v.toObject().value(QStringLiteral("files")).toArray())
                used << f.toObject().value(QStringLiteral("hash")).toString();
        QStringList gone;
        for (const QString &h : std::as_const(d.blobs))
            if (!used.contains(h))
                gone << h;
        e.blobs.removeIf([&](const QString &h) { return gone.contains(h); });
        if (!write(m_root + QStringLiteral("/drafts/") + opId + QStringLiteral(".json"), e, nullptr))
            return false;
        d = e;
        m_released += gone;
        collectBlobs();
        return true;
    }
    return false;
}

} // namespace collab
} // namespace qb
