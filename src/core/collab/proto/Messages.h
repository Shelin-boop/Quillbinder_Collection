#pragma once
// Live Sync's messages (0.99.0), section 3 of the design: the envelope, the types, the error codes, the validator and the
// units of a commit request. Every message is one JSON object {"t": type, "v": 1, "id": message id, "re": answered id?,
// "p": project uuid?, ...}. Unknown fields are ignored; an unknown type is BAD_OP. Nothing here touches a network or a
// disk: the sessions use these functions on the objects a Link hands over.
#include "core/collab/IndexDiff.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {
namespace proto {

// 0.111.0: 3 (every change carries its versions). A device of another version is refused with PROTOCOL_VERSION at the link's HELLO (TlsLink.h);
// there is no negotiation and no fallback.
constexpr int kProtocol = 3;
constexpr int kMaxLocksPerRequest = 64; // resources in one LOCK_REQUEST

// the message types as they are written on the wire
namespace T {
// session
constexpr const char *HELLO = "HELLO", *WELCOME = "WELCOME", *HB = "HB", *BYE = "BYE", *ERROR = "ERROR";
// pairing (carried by net/Pairing, never by a session)
constexpr const char *PAIR_HELLO = "PAIR_HELLO", *PAIR_COMMIT = "PAIR_COMMIT", *PAIR_NONCE = "PAIR_NONCE", *PAIR_OPEN = "PAIR_OPEN",
                     *PAIR_CONFIRM = "PAIR_CONFIRM", *PAIR_RESULT = "PAIR_RESULT";
// projects
constexpr const char *PROJECT_LIST = "PROJECT_LIST", *PROJECTS = "PROJECTS", *JOIN = "JOIN", *JOINED = "JOINED", *LEAVE = "LEAVE";
// 0.103.0 (item 214): a paired device asks the host to let it join one of its projects, before any HELLO: JOIN_ASK {id, want?} (want: one
// project's uuid, of a join code); JOIN_WAIT {re} while the host's writer is asked; JOIN_ANSWER {re, ok, uuid, title} after a yes, else
// {re, ok: false, code: REFUSED, TIMEOUT, NOTHING (it shares no project that this device has no access to) or BUSY}. No title leaves the
// host before its writer's yes. An older host answers UNKNOWN_PROJECT.
constexpr const char *JOIN_ASK = "JOIN_ASK", *JOIN_WAIT = "JOIN_WAIT", *JOIN_ANSWER = "JOIN_ANSWER";
// copies
constexpr const char *MANIFEST_GET = "MANIFEST_GET", *MANIFEST = "MANIFEST", *BLOB_GET = "BLOB_GET", *BLOB_PUT = "BLOB_PUT",
                     *BLOB_DONE = "BLOB_DONE";
// commits
constexpr const char *COMMIT_REQUEST = "COMMIT_REQUEST", *COMMIT_RESULT = "COMMIT_RESULT", *COMMIT_EVENT = "COMMIT_EVENT", *RESYNC = "RESYNC";
// locks
constexpr const char *LOCK_REQUEST = "LOCK_REQUEST", *LOCK_GRANTED = "LOCK_GRANTED", *LOCK_DENIED = "LOCK_DENIED",
                     *LOCK_RELEASE = "LOCK_RELEASE", *LOCK_REVOKED = "LOCK_REVOKED", *LOCK_TABLE = "LOCK_TABLE";
// edit requests (EDIT_CANCEL: the asker gives up; EDIT_ENDED: the host tells the holder that a request is over, so its bar goes;
// the design's list had no names for them)
constexpr const char *EDIT_REQUEST = "EDIT_REQUEST", *EDIT_ASKED = "EDIT_ASKED", *EDIT_ANSWER = "EDIT_ANSWER", *EDIT_STATUS = "EDIT_STATUS",
                     *EDIT_FORCE = "EDIT_FORCE", *EDIT_CANCEL = "EDIT_CANCEL", *EDIT_ENDED = "EDIT_ENDED";
// host jobs (package 8)
constexpr const char *SNAPSHOT_OP = "SNAPSHOT_OP", *SNAPSHOT_RESULT = "SNAPSHOT_RESULT", *BACKUP_REQUEST = "BACKUP_REQUEST",
                     *BACKUP_STATUS = "BACKUP_STATUS";
// hosting (package 6)
constexpr const char *PRESENCE = "PRESENCE", *MEMBERSHIP = "MEMBERSHIP", *HANDOVER_PREPARE = "HANDOVER_PREPARE",
                     *HANDOVER_READY = "HANDOVER_READY", *HANDOVER_COMMIT = "HANDOVER_COMMIT", *HANDOVER_DONE = "HANDOVER_DONE",
                     *HANDOVER_ABORT = "HANDOVER_ABORT", *ELECTION_REQUEST = "ELECTION_REQUEST", *VOTE = "VOTE", *AUTHORITY = "AUTHORITY";
// 0.105.0 (item 250, Co-Op): the writer's live stream of one document (collab/CoOp.h), writer -> host -> watchers; never saved. A
// device sends it only to a host whose WELCOME named the capability "live", and a host relays it only to peers whose HELLO named it
// and only from the device that holds the document's lock. Not a session type: the service's extension handlers take it.
constexpr const char *LIVE = "LIVE";
// 0.111.0: {seq} a device tells the host up to where its copy has the project ("Everything sent" on the host)
constexpr const char *HAVE = "HAVE";
// 0.113.0: letting a device into a project that has keys of its own, and what else changes those keys (collab/KeyAccess.h). `what` says which message
// it is. Not a session type; a host answers it also before the JOIN.
constexpr const char *KEYS = "KEYS";
} // namespace T

inline bool is(const QString &type, const char *name) { return type == QLatin1String(name); }

QStringList messageTypes();
bool knownType(const QString &type);
// the types a session of package 4 answers itself; the others are known but belong to pairing (WP1), hosting (WP6) or the host
// jobs (WP8) and go to the session's extension handler
bool isSessionType(const QString &type);
QStringList errorCodes();
bool knownError(const QString &code);

QString newId();         // a message or operation id (a UUID without braces)
QString newTransferId(); // 32 hex characters (16 bytes)
QByteArray transferBytes(const QString &hex32);

// {"t","v","id","p"} + the fields of body
QJsonObject make(const QString &type, const QString &project = QString(), const QJsonObject &body = QJsonObject());
// the same, answering `request` ("re" = its id, "p" = its project)
QJsonObject replyTo(const QJsonObject &request, const QString &type, const QJsonObject &body = QJsonObject());
QJsonObject errorMessage(const QString &code, const QString &re = QString(), const QString &text = QString(), const QString &project = QString());

// Checks the envelope and the fields the type needs (their JSON types and sizes). False with the error code to answer
// (BAD_OP for an unknown type or a wrong field, TOO_BIG for a list that is too long) and a reason for the log.
bool validate(const QJsonObject &message, QString *code = nullptr, QString *why = nullptr);

// ---------------------------------------------------------------- units (section 3.3)

struct FileOp {
    enum Kind { Put, Remove, RemoveTree };
    Kind kind = Put;
    QString path;   // relative to the project folder
    QString hash;   // Put: SHA-256 (hex) of the plain bytes, sent beforehand as a blob
    qint64 size = 0;
};

// What one follower save changes in one resource group: its operations on the project file, its files, and the revision of
// every resource it touches as the follower knew it (0 for a resource that is not there yet).
// (0.111.0) As a base: made from nothing that the host has, so the host refuses the change (BASE_MISMATCH) and the device that made it keeps
// it as a draft. It stands in the outbox only: a host of 0.110.0 would refuse the whole request because of it, so the message has a
// revision that no resource ever reaches (ClientSession::sendRequest).
constexpr qint64 kNotRead = -1;
constexpr qint64 kNoSuchRevision = 8'000'000'000'000'000;

struct Unit {
    QString name;
    QHash<QString, qint64> bases;
    OpList ops;
    QList<FileOp> files;
};

QJsonObject toJson(const Op &op);
bool fromJson(const QJsonObject &o, Op *op);
QJsonObject toJson(const FileOp &f);
bool fromJson(const QJsonObject &o, FileOp *f);
QJsonObject toJson(const Unit &u);
bool fromJson(const QJsonObject &o, Unit *u, QString *why = nullptr);

// The lock resources that an operation or a path needs, as far as they follow from the operation alone: "doc:<id>",
// "structure", "settings", "mindmap:<id>", "object:<oid>", "object:schema", "object:images". A path that is no replicated,
// capturable class gives an empty list and *refused set.
QStringList resourcesOfOp(const Op &op);
QStringList resourcesOfPath(const QString &relativePath, bool *refused = nullptr);
QStringList resourcesOfFile(const FileOp &f, bool *refused = nullptr); // (a removed folder counts as the files in it)

// a lock token as it travels in a request: {resource, epoch, generation, lease}
struct Token {
    QString resource;
    qint64 epoch = 0;
    qint64 generation = 0;
    QString lease;
    bool valid() const { return !resource.isEmpty() && generation > 0; }
    bool operator==(const Token &o) const
    {
        return resource == o.resource && epoch == o.epoch && generation == o.generation && lease == o.lease;
    }
};
QJsonObject toJson(const Token &t);
Token tokenFromJson(const QJsonObject &o);

} // namespace proto
} // namespace collab
} // namespace qb
