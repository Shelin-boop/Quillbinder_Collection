#pragma once
// Live Sync, two copies of a project that were changed apart from each other become one again (0.111.0). A pure function: it takes the
// state of both sides (their lists of files, their project files, their versions) and says what this device sends to the host. Nothing
// is read from a drive or a connection here except through the functions that the caller gives.
//
// For every key (Versions.h):
//   the host has everything that is here    nothing to do: this device takes the host's state afterwards
//   what is here is newer                    it goes to the host
//   both have something the other lacks      the same content: only the versions are put together;
//                                            fields of an item, a section: both changes in one, when they are about different things;
//                                            deleted on one side, changed on the other: the changed one stays;
//                                            else a conflict: one stands, the other one is kept in the project, and the writer is asked
// The function can be called again at any time: what the host has taken over already is not sent a second time.
#include "core/collab/IndexDiff.h"
#include "core/collab/Manifest.h"
#include "core/collab/Versions.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>
#include <utility>

namespace qb {
namespace collab {

// A question to the writer: the record conflicts/<id>.json and, where it is about a file, the version that does not stand as
// conflicts/<id>.dat. Both are files of the project, so every device shows the question, and any of them can answer it.
struct Conflict {
    enum Kind { Text, Notes, MindMap, File, Fields, Section };
    struct Side {
        QString device; // the id of the device that wrote it ("" = not known)
        QString name;   // its name, as the device that found the conflict knew it
        qint64 at = 0;  // when (milliseconds since 1970)
        bool operator==(const Side &o) const { return device == o.device && name == o.name && at == o.at; }
    };
    QString id;
    Kind kind = Text;
    QString key;        // of Versions.h
    QString doc;        // the item it is about ("" for a section or another file of the project)
    QString title;      // that item's title when the conflict was found
    qint64 found = 0;
    Side standing;      // who wrote what is in the project now
    Side other;         // who wrote what is kept here
    QString element;    // Fields, Section: the other version (what is not in dispute is in both)
    QStringList names;  // Fields, Section: what is in dispute ("label", "Title" ...)
    QString path;       // Text ... File: the file in dispute

    static QString recordPath(const QString &id) { return QStringLiteral("conflicts/") + id + QStringLiteral(".json"); }
    static QString contentPath(const QString &id) { return QStringLiteral("conflicts/") + id + QStringLiteral(".dat"); }
    QByteArray toFile() const;
    static bool fromFile(const QByteArray &bytes, Conflict *out);
};

struct ReconcileInput {
    // a file's content: Missing when it is a file of the host that is not on this device yet
    enum class Read { Ok, Missing, Failed };
    struct Side {
        Manifest files;
        QByteArray index;
        VersionMap versions;
        std::function<Read(const QString &path, QByteArray *out)> read;
    };
    Side here, host;
    VersionSite *site = nullptr; // this device's counter: what is decided here counts it up (the caller stores it before it sends)
    QString device;              // this device's id
    qint64 now = 0;
    bool encrypted = false;      // equal contents have different files then
    std::function<QString(const QString &deviceId)> nameOf;
    std::function<QString()> newId;
    // the documents that are being written in here: of two versions of such a text this device's stands
    QSet<QString> writing;
    // the documents that another device is writing in: what this device has of them waits (ReconcilePlan::waiting). When it has waited long
    // enough, the caller names them in `yield` instead: the host's version stands, and this device's becomes a question (also when it is
    // being written in here, too).
    QSet<QString> held, yield;
    // earlier states of an item's fields or of a section, the newest first (what this device has written down of them)
    std::function<QList<std::pair<VersionVector, QString>>(const QString &key)> earlier;
    // Keys whose versions say nothing about their contents here: this device changed them by the rule of 0.110 (they have no version yet), or two
    // devices gave the same version to two contents. With each, this device's count when it was found: as soon as the host's version has a
    // higher one, the key was put together already, and its versions count again.
    QHash<QString, VersionSite> changedHere;
    // this device's copy was set back without its noticing (the host knows a higher count of it): another content is never "older" then,
    // until the key was put together once since this device's count `doubtSince`
    bool inDoubt = false;
    VersionSite doubtSince;
};

struct ReconcilePlan {
    struct File {
        enum What { Put, Remove };
        What what = Put;
        QString path;
        QString copyOf; // Put: this file of the copy here (its path) ...
        QString made;   // ... or a content of `contents` (its SHA-256)
    };
    struct Request {
        OpList ops;
        QList<File> files;
        QJsonObject versions; // key -> {"from": the host's vector now, "to": the version it gets}
    };
    struct Note { // for the writer
        enum What {
            Kept,        // deleted on one side, changed on the other: it stays
            PlaceOfHost, // moved to two places: it stands where the other devices have it
            InTrash      // changed here, and in the Trash of the others
        };
        What what = Kept;
        QString id, title;
    };
    QList<Request> requests;              // in this order
    QHash<QString, QByteArray> contents;  // by SHA-256
    QStringList waiting;                  // documents of `held` that this device has something new for
    QStringList need;                     // files of the host whose content is needed: fetch them and call again (nothing else is filled in)
    QList<Conflict> conflicts;            // those that the requests add
    QList<Note> notes;
    bool bothChanged = false;             // each side has something new for the other one (a backup is made first)
    QString error;
    bool isEmpty() const { return requests.isEmpty() && need.isEmpty() && error.isEmpty(); }
};

ReconcilePlan reconcile(const ReconcileInput &in);

} // namespace collab
} // namespace qb
