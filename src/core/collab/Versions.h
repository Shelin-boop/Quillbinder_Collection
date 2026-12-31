#pragma once
// Live Sync, which state of a thing is newer (0.111.0). Every file of a project and every part of its project file has a version: a
// vector of counters, one for each device that has changed it ("version vector", Parker and others 1983). A change counts up the
// counter of the device that made it into the project. Of two versions
//   - one that holds everything of the other is newer, whatever the clocks say,
//   - two that each hold something the other does not were made apart from each other: a conflict, and the writer is asked.
// No date takes part in this. `by` and `at` only say who wrote a version and when, for the writer.
#include "core/collab/IndexDiff.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {

// One counter for each site. A site is a device since its copy was last whole: "<8 hex digits of the device's id>.<run>". When a copy was
// set back to an older state (a backup, a sync program), the device goes on as a new site, so that no counter is given a second time.
class VersionVector
{
public:
    enum class Order { Equal, Older, Newer, Apart };
    qint64 at(const QString &site) const { return m_n.value(site); }
    void set(const QString &site, qint64 n) { m_n[site] = qMax(m_n.value(site), n); }
    bool isEmpty() const { return m_n.isEmpty(); } // (not changed since the project knows versions)
    Order comparedTo(const VersionVector &o) const;
    bool holds(const VersionVector &o) const { const Order r = comparedTo(o); return r == Order::Equal || r == Order::Newer; }
    void merge(const VersionVector &o);
    bool operator==(const VersionVector &o) const { return m_n == o.m_n; }
    bool operator!=(const VersionVector &o) const { return m_n != o.m_n; }
    const QMap<QString, qint64> &counters() const { return m_n; }
    QJsonObject toJson() const;
    static bool fromJson(const QJsonValue &v, VersionVector *out);

private:
    QMap<QString, qint64> m_n;
};

struct Version {
    VersionVector v;
    QString by;     // the device that wrote it (its id)
    qint64 at = 0;  // when, by that device's clock (milliseconds since 1970)
    bool operator==(const Version &o) const { return v == o.v && by == o.by && at == o.at; }
    QJsonObject toJson() const;
    static bool fromJson(const QJsonValue &j, Version *out);
};

// The versions of a project, by key:
//   f:<path>     a file (texts, notes, mind maps, snapshots, objects, fonts, settings ...), but not the project file and what the host computes
//   i:<id>       an item of the binder: its title, synopsis, label ... (all but its place and what is in it)
//   p:<id>       the place of an item
//   s:<section>  a section of the project file (labels, statuses, targets ...), "@root" for the root's attributes
// A key without a version was not changed since the project knows versions. A key with a version whose thing is not there was deleted.
class VersionMap
{
public:
    bool isEmpty() const { return m_all.isEmpty(); }
    qsizetype size() const { return m_all.size(); }
    bool has(const QString &key) const { return m_all.contains(key); }
    Version of(const QString &key) const { return m_all.value(key); }
    VersionVector vector(const QString &key) const { return m_all.value(key).v; }
    void set(const QString &key, const Version &v) { m_all.insert(key, v); }
    QStringList keys() const { return m_all.keys(); }
    // the highest counter of a site that any version holds
    qint64 highest(const QString &site) const;
    // the highest run of a device ("<8 hex>") that any version holds, 0 for none
    int highestRun(const QString &device) const;
    // the highest counter of every site
    QMap<QString, qint64> counts() const;
    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &o, VersionMap *out);
    QJsonObject toJson(const QStringList &keys) const;
    // those of `o` are taken in place of the ones here
    void take(const QJsonObject &o);

private:
    QHash<QString, Version> m_all;
};

QString fileKey(const QString &path);
inline QString itemKey(const QString &id) { return QStringLiteral("i:") + id; }
inline QString placeKey(const QString &id) { return QStringLiteral("p:") + id; }
inline QString sectionKey(const QString &name) { return QStringLiteral("s:") + name; }

// The number that a device gave to one of its changes, before it handed it to the host: {"site", "n", "at"}. With it the change has the same
// version wherever it gets into the project: when the connection ends before the host's answer comes, the device goes on by itself from a
// version that the host's project has, too, and nobody is asked which of the two is newer.
struct ChangeTick {
    QString site;
    qint64 n = 0;
    qint64 at = 0; // when the change was made
    bool isValid() const { return n > 0; }
    QJsonObject toJson() const;
    static ChangeTick fromJson(const QJsonValue &v);
};

// The keys that a commit changes: its operations, the paths it writes or removes, and what goes with the items that it deletes. `before`
// and `after` are the project file, `files` the project's files before it.
QStringList keysOf(const OpList &ops, const QStringList &paths, const IndexParts &before, const IndexParts &after, const QStringList &files);
// the items that a commit deletes (one that it moves out of the folder first is not among them)
QStringList deletedItems(const OpList &ops, const IndexParts &before, const IndexParts &after);

// every key that a project has now
QStringList allKeys(const IndexParts &index, const QStringList &files);

// ---------------------------------------------------------------- this device's own counter

// Who counts here, and how far: in the state of the project's copy, and a second time outside the project's folder. When the second one is
// further, the folder was set back.
struct VersionSite {
    QString device;  // 8 hex digits of the device's id
    int run = 1;
    qint64 tick = 0; // the last number given
    QString name() const { return device + QLatin1Char('.') + QString::number(run); }
    static QString deviceOf(const QString &deviceId); // (the 8 digits)
    QJsonObject toJson() const;
    static VersionSite fromJson(const QJsonValue &v, const QString &deviceId);
    // the site to go on with: `inside` from the folder, `outside` from beside it, and what the versions of the copy hold
    static VersionSite goOn(const VersionSite &inside, const VersionSite &outside, const VersionMap &versions);
};

// ---------------------------------------------------------------- on the drive

// The versions of this device's copy of a project. A commit changes a few of them, a project has some thousands: so the whole list stands in
// livesync-local/versions.json, which is written now and then, and what changed since then in the object that state() gives. That object
// is written with the rest of the state of the copy (the host's livesync/state.json, livesync-replica.json of a copy), in the same step
// as the change itself, so that a version never says something else than the content beside it.
class VersionStore
{
public:
    VersionStore() = default;
    VersionStore(const QString &folder, const QString &deviceId);
    // `state`: what state() gave (empty: a copy from before 0.111.0, or a new one); `outside`: the counter kept beside the folder
    void load(const QJsonObject &state, const VersionSite &outside);
    // The list on the drive does not fit the state any more (deleted, damaged, or put back by another program): what is known is not
    // enough to say which content is newer. A host calls everythingNew(), a copy gets its host's list again.
    bool isLost() const { return m_lost; }
    // nothing was ever written: the project comes from 0.110.0 (a host then calls everythingNew() without a name and a time)
    bool isNew() const { return m_generation == 0 && m_all.isEmpty() && m_site.tick == 0; }
    void everythingNew(const QStringList &keys, const QString &by, qint64 at);
    // (0.114.0) A sync program has put other files into the folder (KnownFiles.h). `older`: contents of before, so that any other device's is newer: no
    // version. `other`: contents that nobody knows: a version that says nothing of any other one, so that a meeting makes a question of it. What this device
    // writes from now on is counted anew: written on top of such a file, it is apart from what the others have, and not newer.
    void setApart(const QStringList &older, const QStringList &other, const QString &by, qint64 at);
    // to be called before the first set() of a change, and before replaceAll() is followed by a save of the state: writes the whole list
    // when enough has gathered
    bool tidy(QString *error = nullptr);
    QJsonObject state() const;

    const VersionMap &all() const { return m_all; }
    const VersionSite &site() const { return m_site; }
    void setSite(const VersionSite &s) { m_site = s; }
    // the next number of this device
    ChangeTick nextTick(qint64 at);
    void set(const QString &key, const Version &v);
    void take(const QJsonObject &changed); // (as VersionMap::toJson(keys) gives them)
    bool replaceAll(const VersionMap &all, QString *error = nullptr); // (written at once)
    // the files are not where the project goes: a sharing that ends removes them
    static QString path(const QString &folder) { return folder + QStringLiteral("/livesync-local/versions.json"); }

private:
    bool writeAll(QString *error);
    QString m_folder;
    VersionSite m_site;
    VersionMap m_all, m_recent;
    qint64 m_generation = 0;
    bool m_lost = false;
};

} // namespace collab
} // namespace qb
