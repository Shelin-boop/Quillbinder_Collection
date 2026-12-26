#pragma once
// Live Sync's outbox (0.99.0), section 3.4: a follower's change requests, kept on disk before they are sent. An entry is the
// list of units of one save and the plain bytes it refers to (blobs by hash); it stays until the host's result says it is in
// the project (or was rejected), so a crash of the window, the service or the connection loses nothing. An entry that cannot be
// sent any more (the lock was taken over, the host forgot the operation) moves to the drafts, where it stays until someone
// decides. Files are written through safesave, so an encrypted project's outbox is sealed like the project's files.
//   <root>/outbox/<order>-<opId>.json   <root>/drafts/<opId>.json   <root>/blobs/<hash>
#include "core/collab/Blobs.h"
#include "core/collab/Versions.h"

#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QSet>
#include <QString>

namespace qb {
namespace collab {

struct OutboxEntry {
    qint64 order = 0;
    QString opId;
    QJsonArray units;
    QStringList blobs;   // the hashes the units refer to
    qint64 createdMs = 0;
    ChangeTick tick;     // 0.111.0: the number this device gave the change (Versions.h); none yet: it gets one before it is sent
    QString reason;      // drafts: why it was not sent
    // 0.111.0 (ClientSettle.cpp)
    bool aside = false;  // the host did not take it as it is
    QJsonObject from;    // what it was made from, by key (Versions.h)
    QJsonObject kept;    // of items that were deleted elsewhere meanwhile: {id: {element, parent, files: {path: [hash, size]}}}
};

class Outbox {
public:
    explicit Outbox(const QString &root);
    // reads the folders; entries that are damaged are moved to the drafts with a reason (never dropped)
    bool load(QString *error = nullptr);
    BlobStore &blobs() { return m_blobs; }
    const BlobStore &blobs() const { return m_blobs; }

    // keeps a new entry (the bytes first, then the entry) and returns its operation id; empty with *error when it could not be kept
    QString add(const QJsonArray &units, const QHash<QString, QByteArray> &blobsByHash, qint64 createdMs, QString *error = nullptr,
                const QString &opId = QString(), const ChangeTick &tick = {}, const QJsonObject &from = {});
    QList<OutboxEntry> pending() const { return m_pending; }
    const OutboxEntry *find(const QString &opId) const;
    // the entry's units replaced (a new base revision after an earlier commit of its own)
    bool updateUnits(const QString &opId, const QJsonArray &units, QString *error = nullptr);
    bool setTick(const QString &opId, const ChangeTick &tick, QString *error = nullptr);
    bool setAside(const QString &opId, QString *error = nullptr);
    // an item that this entry is about is deleted elsewhere: what the copy had of it stays with the entry
    bool keepItem(const QString &opId, const QString &id, const QString &element, const QString &parent, const QHash<QString, QByteArray> &files);
    // the highest number of this site that a change here has, sent or kept as a draft
    qint64 highestTick(const QString &site) const;
    // (0.111.0) the units of these names stay in the entry; the others become a new entry in its place (nothing to do when there are no
    // others: true). False when it could not be written: the entry stays whole. `other`: the new entry's id ("" = none was made)
    bool split(const QString &opId, const QSet<QString> &names, QString *other = nullptr, QString *error = nullptr);
    // the entry is in the project (or answered for good): removed, and the blobs nothing refers to any more
    bool done(const QString &opId);
    // the entry moves to the drafts with its blobs
    bool toDraft(const QString &opId, const QString &reason, QString *error = nullptr);
    // some entry or draft names the blob
    bool referenced(const QString &hash) const;
    QList<OutboxEntry> drafts() const { return m_drafts; }
    bool removeDraft(const QString &opId);
    bool removeDraftUnit(const QString &opId, int unit); // (the last one removes the draft)

private:
    bool write(const QString &path, const OutboxEntry &e, QString *error);
    bool rewrite(OutboxEntry &e, const OutboxEntry &as, QString *error);
    void collectBlobs();
    QString m_root;
    BlobStore m_blobs;
    QList<OutboxEntry> m_pending, m_drafts;
    bool m_unread = false;  // an entry could not be read just now: no blob is taken for one that nobody needs
    QStringList m_released; // blobs of entries that left, to be removed when nothing refers to them
    qint64 m_nextOrder = 1;
};

} // namespace collab
} // namespace qb
