#pragma once
// Live Sync, from a follower's change set to the units of a change request (0.99.0, section 4.3 of the design). A window of a
// shared project never writes the shared files: what its save would have written was captured (collab/Capture.h). This turns
// one captured set into units: the captured project file is compared with the one the window started from and gives item and section
// operations (the file itself is never sent), the other files become file operations (their bytes travel as blobs by hash).
// Things that belong together share a unit: every operation and file names the resources it needs (a document, the structure,
// the settings ...); resources that one operation or file joins are one unit, so a request never splits a created document from
// its text. A change the host alone makes (derived files, snapshots, the encryption marker) is left out and listed.
#include "core/collab/Capture.h"
#include "core/collab/proto/Messages.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {

struct UnitsResult {
    bool ok = true;
    QString error;                    // when !ok: the project file could not be compared
    QList<proto::Unit> units;
    QHash<QString, QByteArray> blobs; // plain bytes by SHA-256 (hex)
    QStringList skipped;              // paths a client does not send
    bool isEmpty() const { return units.isEmpty(); }
};

// What a window hands over, before it is divided into units: the operations and the files in the order they came, with the bytes.
struct WindowChange {
    OpList ops;
    QList<proto::FileOp> files;
    QHash<QString, QByteArray> blobs; // plain bytes by SHA-256 (hex)
    QByteArray index;                 // the captured project file ("" when it was not among the changes)
    QHash<QString, QStringList> inside; // (0.110.1) for an item that is deleted for good: itself and what goes with it
    bool isEmpty() const { return ops.isEmpty() && files.isEmpty(); }
    // `later` joined to it: what it replaces (a file, the fields of an item, a section) goes
    void append(const WindowChange &later);
};

// `base` is the project file that the window's own was made from (ServiceClient keeps it): what differs is what this window
// changed. False with *error when one of the two is not a project file.
bool changeFromSet(const ChangeSet &set, const QByteArray &base, WindowChange *out, QStringList *skipped, QString *error);
// (0.110.1) The deletion of an item with more than `most` items in it becomes several, the innermost first (`before` is the project file
// with them, `after` the one without): a host takes a request of limited size only.
void divideDeletions(WindowChange *c, const QByteArray &before, const QByteArray &after, int most = 200);
// (0.110.1) A change that is too large for one request (net::limits, HostSession::onCommit) in several, to be handed over one after the
// other: the operations keep their order, the files of an item go with it, the project file with the last.
QList<WindowChange> dividedChange(const WindowChange &c, int mostResources = 800, qint64 mostBytes = 300 * 1024);
// The units of it: operations and files that share a resource are one unit
QList<proto::Unit> unitsOf(const WindowChange &h);

// The host refused a request (`rejects`) because an item that it deletes or puts into the Trash is being written in on another device,
// or was changed there meanwhile: the request without those deletions and moves into the Trash (*rest, divided anew; without all of
// them when the host does not say which), and the items they were for. False when that is not why it was refused.
bool withoutRemovals(const QJsonArray &units, const QJsonArray &rejects, QJsonArray *rest, QStringList *items);

// Both in one, compared with the project file in `folder` (for a set that was made from the state the folder is in)
UnitsResult unitsFromChanges(const ChangeSet &set, const QString &folder);

} // namespace collab
} // namespace qb
