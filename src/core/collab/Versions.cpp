#include "core/collab/Versions.h"

#include "core/SafeSave.h"
#include "core/collab/PathClass.h"
#include "core/crypto/Vault.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace qb {
namespace collab {

// ---------------------------------------------------------------- one version

VersionVector::Order VersionVector::comparedTo(const VersionVector &o) const
{
    bool more = false, less = false;
    for (auto it = m_n.constBegin(); it != m_n.constEnd(); ++it) {
        const qint64 other = o.at(it.key());
        more = more || it.value() > other;
        less = less || it.value() < other;
    }
    for (auto it = o.m_n.constBegin(); it != o.m_n.constEnd(); ++it)
        less = less || it.value() > at(it.key());
    return more && less ? Order::Apart : more ? Order::Newer : less ? Order::Older : Order::Equal;
}

void VersionVector::merge(const VersionVector &o)
{
    for (auto it = o.m_n.constBegin(); it != o.m_n.constEnd(); ++it)
        set(it.key(), it.value());
}

QJsonObject VersionVector::toJson() const
{
    QJsonObject o;
    for (auto it = m_n.constBegin(); it != m_n.constEnd(); ++it)
        o.insert(it.key(), double(it.value()));
    return o;
}

static bool isSite(const QString &s)
{
    const qsizetype dot = s.indexOf(QLatin1Char('.'));
    if (dot != 8 || s.size() > 20)
        return false;
    for (qsizetype i = 0; i < s.size(); ++i) {
        const char16_t c = s.at(i).unicode();
        const bool digit = c >= u'0' && c <= u'9';
        if (i != dot && !(digit || (i < dot && c >= u'a' && c <= u'f')))
            return false;
    }
    return s.size() > dot + 1;
}

bool VersionVector::fromJson(const QJsonValue &v, VersionVector *out)
{
    if (!v.isObject())
        return false;
    VersionVector r;
    const QJsonObject o = v.toObject();
    if (o.size() > 1000)
        return false;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        const double n = it.value().toDouble(-1);
        if (!isSite(it.key()) || n < 1 || n > 9e15)
            return false;
        r.m_n.insert(it.key(), qint64(n));
    }
    *out = r;
    return true;
}

QJsonObject Version::toJson() const
{
    QJsonObject o{{QStringLiteral("v"), v.toJson()}};
    if (!by.isEmpty())
        o.insert(QStringLiteral("by"), by);
    if (at > 0)
        o.insert(QStringLiteral("at"), double(at));
    return o;
}

bool Version::fromJson(const QJsonValue &j, Version *out)
{
    const QJsonObject o = j.toObject();
    Version r;
    if (!VersionVector::fromJson(o.value(QStringLiteral("v")), &r.v))
        return false;
    r.by = o.value(QStringLiteral("by")).toString().left(100);
    r.at = qint64(o.value(QStringLiteral("at")).toDouble());
    *out = r;
    return true;
}

// ---------------------------------------------------------------- those of a project

qint64 VersionMap::highest(const QString &site) const
{
    qint64 n = 0;
    for (const Version &v : m_all)
        n = qMax(n, v.v.at(site));
    return n;
}

int VersionMap::highestRun(const QString &device) const
{
    int run = 0;
    for (const Version &v : m_all)
        for (auto it = v.v.counters().constBegin(); it != v.v.counters().constEnd(); ++it)
            if (it.key().startsWith(device + QLatin1Char('.')))
                run = qMax(run, it.key().mid(device.size() + 1).toInt());
    return run;
}

QMap<QString, qint64> VersionMap::counts() const
{
    QMap<QString, qint64> out;
    for (const Version &v : m_all)
        for (auto it = v.v.counters().constBegin(); it != v.v.counters().constEnd(); ++it)
            if (qint64 &n = out[it.key()]; it.value() > n)
                n = it.value();
    return out;
}

QJsonObject VersionMap::toJson() const
{
    QJsonObject o;
    for (auto it = m_all.constBegin(); it != m_all.constEnd(); ++it)
        o.insert(it.key(), it.value().toJson());
    return o;
}

QJsonObject VersionMap::toJson(const QStringList &keys) const
{
    QJsonObject o;
    for (const QString &k : keys)
        if (const auto it = m_all.constFind(k); it != m_all.constEnd())
            o.insert(k, it.value().toJson());
    return o;
}

bool VersionMap::fromJson(const QJsonObject &o, VersionMap *out)
{
    VersionMap r;
    r.m_all.reserve(o.size());
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        Version v;
        if (it.key().size() > 300 || !Version::fromJson(it.value(), &v))
            return false;
        r.m_all.insert(it.key(), v);
    }
    *out = r;
    return true;
}

void VersionMap::take(const QJsonObject &o)
{
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        Version v;
        if (Version::fromJson(it.value(), &v))
            m_all.insert(it.key(), v);
    }
}

QJsonObject ChangeTick::toJson() const { return {{QStringLiteral("site"), site}, {QStringLiteral("n"), double(n)}, {QStringLiteral("at"), double(at)}}; }

ChangeTick ChangeTick::fromJson(const QJsonValue &v)
{
    const QJsonObject o = v.toObject();
    ChangeTick t;
    const double n = o.value(QStringLiteral("n")).toDouble();
    if (!isSite(o.value(QStringLiteral("site")).toString()) || n < 1 || n > 9e15)
        return t;
    t.site = o.value(QStringLiteral("site")).toString();
    t.n = qint64(n);
    t.at = qint64(o.value(QStringLiteral("at")).toDouble());
    return t;
}

// ---------------------------------------------------------------- the keys of a change

QString fileKey(const QString &path) { return QStringLiteral("f:") + path; }

QStringList deletedItems(const OpList &ops, const IndexParts &before, const IndexParts &after)
{
    QStringList out;
    QSet<QString> seen;
    for (const Op &op : ops)
        if (op.kind == Op::ItemDelete)
            for (const QString &id : QStringList{op.id} + before.below(op.id))
                if (!seen.contains(id) && !after.has(id)) {
                    seen.insert(id);
                    out << id;
                }
    return out;
}

QStringList keysOf(const OpList &ops, const QStringList &paths, const IndexParts &before, const IndexParts &after, const QStringList &files)
{
    QStringList out;
    QSet<QString> seen;
    const auto add = [&](const QString &k) {
        if (!seen.contains(k)) {
            seen.insert(k);
            out << k;
        }
    };
    for (const Op &op : ops)
        switch (op.kind) {
        case Op::ItemCreate:
            add(itemKey(op.id));
            add(placeKey(op.id));
            break;
        case Op::ItemMove:
        case Op::ItemTrash:
            add(placeKey(op.id));
            break;
        case Op::ItemFields:
            add(itemKey(op.id));
            break;
        case Op::ItemDelete: break; // (below)
        case Op::Section:
            add(sectionKey(op.name));
            break;
        }
    for (const QString &p : paths) {
        const PathInfo info = classify(p);
        if (info.capturable() && info.kind != PathKind::Index)
            add(fileKey(p));
    }
    const QStringList deleted = deletedItems(ops, before, after);
    for (const QString &id : deleted) {
        add(itemKey(id));
        add(placeKey(id));
    }
    if (!deleted.isEmpty()) {
        const QSet<QString> gone(deleted.begin(), deleted.end());
        for (const QString &f : files)
            if (f.startsWith(QLatin1String("content/")) || f.startsWith(QLatin1String("snapshots/")))
                if (gone.contains(f.section(QLatin1Char('/'), 1, 1)))
                    add(fileKey(f));
    }
    return out;
}

QStringList allKeys(const IndexParts &index, const QStringList &files)
{
    QStringList out;
    for (const QString &id : index.order())
        out << itemKey(id) << placeKey(id);
    if (index.isValid())
        for (const QString &name : index.sections())
            out << sectionKey(name);
    for (const QString &f : files)
        if (const PathInfo info = classify(f); info.capturable() && info.kind != PathKind::Index)
            out << fileKey(f);
    return out;
}

// ---------------------------------------------------------------- this device's counter

QString VersionSite::deviceOf(const QString &deviceId)
{
    const QString d = deviceId.left(8).toLower();
    if (isSite(d + QStringLiteral(".1")))
        return d;
    return QString::fromLatin1(QCryptographicHash::hash(deviceId.toUtf8(), QCryptographicHash::Sha256).toHex().left(8)); // (no key's fingerprint)
}

QJsonObject VersionSite::toJson() const
{
    return {{QStringLiteral("device"), device}, {QStringLiteral("run"), run}, {QStringLiteral("tick"), double(tick)}};
}

VersionSite VersionSite::fromJson(const QJsonValue &v, const QString &deviceId)
{
    VersionSite s;
    s.device = deviceOf(deviceId);
    const QJsonObject o = v.toObject();
    // (a copy of another device's folder: this device begins its own count)
    if (o.value(QStringLiteral("device")).toString() == s.device) {
        s.run = qMax(1, o.value(QStringLiteral("run")).toInt(1));
        s.tick = qMax<qint64>(0, qint64(o.value(QStringLiteral("tick")).toDouble()));
    }
    return s;
}

VersionSite VersionSite::goOn(const VersionSite &inside, const VersionSite &outside, const VersionMap &versions)
{
    VersionSite s = inside;
    const bool back = outside.run > inside.run || (outside.run == inside.run && outside.tick > inside.tick);
    const int run = qMax(qMax(inside.run, outside.run), versions.highestRun(inside.device));
    if (back || run > inside.run || versions.highest(inside.name()) > inside.tick) {
        s.run = run + 1;
        s.tick = 0;
    }
    return s;
}

// ---------------------------------------------------------------- on the drive

namespace {
constexpr qsizetype kGather = 400; // changed versions in the state before the whole list is written again
}

VersionStore::VersionStore(const QString &folder, const QString &deviceId) : m_folder(folder) { m_site.device = VersionSite::deviceOf(deviceId); }

ChangeTick VersionStore::nextTick(qint64 at) { return ChangeTick{m_site.name(), ++m_site.tick, at}; }

void VersionStore::load(const QJsonObject &state, const VersionSite &outside)
{
    m_all = VersionMap();
    m_recent = VersionMap();
    m_lost = false;
    const VersionSite inside = VersionSite::fromJson(state.value(QStringLiteral("site")), m_site.device);
    m_generation = qint64(state.value(QStringLiteral("list")).toDouble());
    if (m_generation > 0) {
        QByteArray raw;
        QJsonObject o;
        if (vault::readFile(path(m_folder), &raw))
            o = QJsonDocument::fromJson(raw).object();
        const qint64 there = qint64(o.value(QStringLiteral("list")).toDouble());
        // (a newer list is one that was written just before the device stopped: it says what the state says)
        m_lost = there < m_generation || !VersionMap::fromJson(o.value(QStringLiteral("versions")).toObject(), &m_all);
        m_generation = qMax(m_generation, there);
    }
    if (!VersionMap::fromJson(state.value(QStringLiteral("recent")).toObject(), &m_recent))
        m_lost = true;
    for (const QString &k : m_recent.keys())
        m_all.set(k, m_recent.of(k));
    m_site = VersionSite::goOn(inside, outside, m_all);
    if (m_lost) {
        ++m_site.run;
        m_site.tick = 0;
    }
}

void VersionStore::everythingNew(const QStringList &keys, const QString &by, qint64 at)
{
    ++m_site.tick;
    m_all = VersionMap();
    for (const QString &k : keys) {
        Version v;
        v.v.set(m_site.name(), m_site.tick);
        v.by = by;
        v.at = at;
        m_all.set(k, v);
    }
    m_recent = m_all;
    m_lost = false;
}

void VersionStore::setApart(const QStringList &older, const QStringList &other, const QString &by, qint64 at)
{
    m_site.run = qMax(m_site.run, m_all.highestRun(m_site.device)) + 1;
    m_site.tick = 1;
    for (const QString &k : older)
        set(k, Version());
    for (const QString &k : other) {
        Version v;
        v.v.set(m_site.name(), m_site.tick);
        v.by = by;
        v.at = at;
        set(k, v);
    }
}

bool VersionStore::writeAll(QString *error)
{
    QDir().mkpath(m_folder + QStringLiteral("/livesync-local"));
    const QJsonObject o{{QStringLiteral("v"), 1}, {QStringLiteral("list"), double(m_generation + 1)}, {QStringLiteral("versions"), m_all.toJson()}};
    if (!safesave::writeFile(path(m_folder), QJsonDocument(o).toJson(QJsonDocument::Compact), error))
        return false;
    ++m_generation;
    m_recent = VersionMap();
    return true;
}

bool VersionStore::tidy(QString *error) { return m_recent.size() <= kGather || writeAll(error); }

QJsonObject VersionStore::state() const
{
    return {{QStringLiteral("site"), m_site.toJson()}, {QStringLiteral("list"), double(m_generation)}, {QStringLiteral("recent"), m_recent.toJson()}};
}

void VersionStore::set(const QString &key, const Version &v)
{
    m_all.set(key, v);
    m_recent.set(key, v);
}

void VersionStore::take(const QJsonObject &changed)
{
    for (auto it = changed.constBegin(); it != changed.constEnd(); ++it) {
        Version v;
        if (Version::fromJson(it.value(), &v))
            set(it.key(), v);
    }
}

bool VersionStore::replaceAll(const VersionMap &all, QString *error)
{
    const VersionMap before = m_all, recent = m_recent;
    m_all = all;
    if (!writeAll(error)) {
        m_all = before;
        m_recent = recent;
        return false;
    }
    m_lost = false;
    return true;
}

} // namespace collab
} // namespace qb
