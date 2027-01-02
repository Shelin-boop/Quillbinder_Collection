#pragma once
// Live Sync's host side of a project (0.99.0), sections 3, 5 and 6.1 of the design. One HostSession serves one hosted project
// to any number of connections (links): it answers the session messages, keeps the lock table and the edit requests, and
// turns change requests into commits, one after the other, each written in one SaveBatch together with the host's state
// (`livesync/state.json`) and its commit log (`livesync/log/<seq>.json`). A result goes out only after the batch was
// committed; then the commit goes to every joined connection as an event.
//
// The host applies a request to the project folder itself (operations to the project file through collab::applyToIndex,
// files as they are). What the host's program computes for its own saves (counts, modified times, the title list) is not
// recomputed here: the events carry the files the host really wrote, so every replica holds exactly them. A Project-based
// host (the service of package 5) plugs in through the hooks below.
#include "core/SaveBatch.h"
#include "core/SyncSafety.h"
#include "core/collab/Blobs.h"
#include "core/collab/Clock.h"
#include "core/collab/KnownFiles.h"
#include "core/collab/Locks.h"
#include "core/collab/Manifest.h"
#include "core/collab/Versions.h"
#include "core/collab/net/Link.h"
#include "core/collab/proto/Messages.h"

#include <QColor>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QSet>
#include <functional>
#include <memory>

namespace qb {
namespace savebatch {
class Batch;
}
namespace collab {

// 0.112.0 (HELLO, "caps"): the device encrypts to the keys of the servers that a project's marker names. One that does not (0.111 and
// before) may not take part in such a project: as its host it would write files that the server cannot read.
constexpr const char *kCapServerKeys = "server-keys";
// 0.113.0: the device knows projects that have keys of their own (crypto/ProjectKeys.h, KeyAccess.h). One that does not could neither open such a
// project nor ask for access.
constexpr const char *kCapProjectKeys = "project-keys";

enum class Role { None, Reader, Editor };

// The host's program computes data of its own when it saves a project: modified times, word and character counts of the
// documents, the list of documents with their titles. A host that has a Project (the service of a device, package 5)
// plugs it in here, so that those values are recomputed by the Project's own code when the host applies a commit, and
// every replica receives the result as it receives any file. Without a backend the host writes what the commit says and
// leaves derived data as it was.
class HostBackend {
public:
    virtual ~HostBackend() = default;
    // the paths (relative to the project folder) this backend may rewrite at a commit, besides the project file itself;
    // they are listed in the commit's log record and event with their hash as it is afterwards
    virtual QStringList derivedPaths() const = 0;
    // Called when a commit's batch is on disk (the files, the project file made by the operations, the state and log) and
    // before anyone is told. `putPaths` and `removedPaths` are the commit's files; `ops` its operations. The backend takes
    // the new state into its Project, computes what depends on it and rewrites the project file and its derived paths. A
    // false return (with a reason) leaves the commit as it is, valid but with stale derived data, and is logged.
    virtual bool afterCommit(const OpList &ops, const QStringList &putPaths, const QStringList &removedPaths, QString *error) = 0;
    // 0.100.0 (item 132): a backend that writes the project file later than the commit that changed it (an encrypted project's file
    // is sealed whole, which is slow) writes what it holds back when asked, and (publish) tells the replicas by a commit of the
    // project file alone. Called when the session stops; the default has nothing held back.
    virtual bool flushPending(bool publish, QString *error) { Q_UNUSED(publish); Q_UNUSED(error); return true; }
    // 0.113.0: writes and tells everything that is still to be written, before the hosting is handed over: the state that the next host gets is
    // the last one, nothing of this host comes after it.
    virtual bool settle(QString *error) { return flushPending(true, error); }
    // 0.113.0: while the host takes no commits (from the hand-over on) the backend writes nothing by itself: nobody could be told any more, and
    // the files would not be the ones that the next host took over
    virtual void hold(bool on) { m_held = on; }
    // 0.112.0: these files have the same content as before and were written anew (encrypted to other keys)
    virtual void sameContentWritten(const QStringList &paths) { Q_UNUSED(paths); }
    // set by the session: makes a commit of the project file alone (the file is on disk already); false with a reason
    virtual void setPublisher(std::function<bool(const QString &, qint64, QString *)> publisher) { m_publisher = std::move(publisher); }

protected:
    bool m_held = false;
    std::function<bool(const QString &, qint64, QString *)> m_publisher; // (the file's SHA-256 hex and size when known, else empty and -1)
};
QString roleName(Role r);

constexpr int kKeepCommits = 10000;
// (0.111.0) a device that missed more changes than this is not told of each: it compares what it has with the host's list of files
constexpr int kReplayMost = 500;
constexpr qint64 kKeepDays = 30;

class HostBackup; // the host jobs (backups, snapshots) publish their own commits through the private parts

class HostSession : public QObject {
    Q_OBJECT
    friend class HostBackup;
public:
    struct Options {
        QString folder;   // the project folder
        QString uuid;     // the project's uuid
        QString hostName; // shown to the others
        Clock *clock = nullptr;
        qint64 epoch = 1; // used when the folder has no state yet
        // (0.111.0) how far this device had counted when it hosted the project last, kept outside the project folder (-1: not known)
        qint64 usedEpoch = 0, usedSeq = -1;
        // 0.111.0: this device, and how far it had counted its versions, kept outside the folder as well (Versions.h)
        QString deviceId;
        VersionSite usedSite;
        // 0.111.0: this device writes for itself while it is not connected to the host: nobody joins but its own windows, and what is made
        // here goes to the host when it is there again (Reconcile.h)
        bool solo = false;
        int replayMost = kReplayMost;
        // 0.114.0: what Live Sync itself put into the folder (KnownFiles.h; the caller's, it lives longer than the session). Without it nothing is compared.
        KnownFiles *known = nullptr;
    };
    HostSession(const Options &options, QObject *parent = nullptr);
    ~HostSession() override;

    // makes the folder ready: finishes an interrupted save, reads the state and the log, makes the list of files. False with
    // a reason when the folder cannot be hosted (no project file, the state is damaged ...).
    bool start(QString *error = nullptr);
    bool isStarted() const { return m_started; }
    // 0.103.1 (item 222): a project this device hosts can be opened as any project while Live Sync is switched off. Before that the
    // window keeps the list of its files as they are (recordOfflineBase: livesync/offline-base.json, path and SHA-256; an older list
    // stays, so that it is the state the others last got). When the service hosts it again (after start), publishOfflineChanges makes
    // every file that differs from the list one commit of `actor` (this device), which the others get as any change; the list is then
    // removed. Returns the number of changed files (0: none, or no list), -1 with *error when the commit could not be stored (the
    // list stays for the next start).
    // (0.111.0: beside it a copy of the project file, offline-base.qbx, so that the change names what was changed in the binder)
    static bool recordOfflineBase(const QString &folder, QString *error = nullptr);
    static QString offlineBasePath(const QString &folder);
    int publishOfflineChanges(const QString &actor, QString *error = nullptr, QStringList *changedFiles = nullptr);
    void stop(); // says BYE to every connection and closes it

    // 0.114.0: looks whether another program wrote into the folder (a sync program), everywhere or in the folders of these documents. Up to 0.113 the host
    // took such a file for the newest state of all and told it to every device. Now an older state counts as older than what any device has, and one that
    // nobody knows as a second version, which becomes a question. The devices compare what they have with the host's list then. True when there was something.
    bool lookForStrangers(const QStringList &docs = {});
    // what start() found (it is told by strangersFound as well, but nobody listens then yet)
    KnownFiles::Strangers foundAtStart() const { return m_foundAtStart; }

    // a connection whose handshake is done (the link is Ready); the session does not own it
    void addLink(net::Link *link);
    int linkCount() const { return m_peers.size(); }
    int joinedCount() const;
    // the connections that joined: device, session, name and role (for the status model)
    struct PeerSummary {
        QString deviceId, session, name;
        Role role = Role::None;
        qint64 have = -1; // (0.111.0) up to where its copy has the project, as it said last
    };
    QList<PeerSummary> joinedPeers() const;

    // ---- who may do what
    void setRole(const QString &deviceId, Role role) { m_roles.insert(deviceId, role); }
    void setRoleProvider(std::function<Role(const QString &)> provider) { m_roleProvider = std::move(provider); }
    Role roleOf(const QString &deviceId) const;
    void setMembership(const QJsonObject &membership) { m_membership = membership; }
    void setProofs(const QJsonArray &proofs) { m_proofs = proofs; }
    // while false no new lock is granted (HOST_BUSY): a planned handover drains
    void setAcceptingLocks(bool on) { m_acceptLocks = on; }
    // After a failover the table starts empty and the devices that were editing ask for their locks again (a request that names
    // the revision it was based on, granted at once). For `ms` milliseconds another lock request (also an edit request for a free
    // resource) that clashes with one of `held` waits and is answered when the time is over, so that nobody takes a document from a
    // device that is still on its way back. `held` is what this device last knew to be locked (its copy's view of the old host's
    // table); requests that clash with none of it are answered at once. Without the list (a restart: the table was in memory
    // only) every such request waits.
    void setLockGrace(qint64 ms, const QStringList &held);
    void setLockGrace(qint64 ms);
    bool inLockGrace() const;
    // the grace holds a request for these resources back
    bool graceHolds(const QStringList &resources) const;
    int waitingForGrace() const { return int(m_graceQueue.size()); }
    // After a planned handover: the old host's lock table moves along; the owners keep their locks (the same lease, this
    // epoch's generation). Returns how many were taken over.
    int adoptLocks(const QJsonArray &table);
    // a device shows another name from now on: its connections, its locks and the people that read the lock table
    void renameDevice(const QString &deviceId, const QString &name);
    void setHostName(const QString &name) { m_hostName = name; }
    // closes every connection of a device (a test build's cut network)
    void closeDevice(const QString &deviceId, const QString &code);
    // The writer changed who may do what (Hosted Projects, Remove a device): the role of every connection is read again at once. A
    // device that may no longer edit loses its locks (LOCK_REVOKED "access", the next asker gets them); a connection whose role
    // changed is closed, so that it joins again and learns its role, and one without access is told NO_ACCESS first.
    void refreshRoles();
    // while false a change request is answered HOST_BUSY (a planned handover is preparing: no commits)
    void setAcceptingCommits(bool on);
    void settle(); // before the hosting is handed over: what the backend still has to write is written and told
    // sends a message to the first joined connection of this device; false when there is none
    bool sendToDevice(const QString &deviceId, const QJsonObject &message);
    // 0.105.0 (item 250, Co-Op): a message to every joined peer whose HELLO named `cap` (all when empty), except the link it came
    // from; how many got it. And the name a link's HELLO gave.
    int relay(const QJsonObject &message, const net::Link *except, const QString &cap);
    QString nameOf(const net::Link *link) const;
    // 0.106.2 (item 264): the Co-Op color this host gives a device of the session (each device a free one; see coop::freeColor); kept
    // while the device stays in the session, chosen anew when the device asks for another
    QColor coopColorOf(const QString &deviceId, const QColor &asked);
    // A device's live stream of a document (T::LIVE): relayed to the joined peers that can take it ("live" in their HELLO), the
    // device's own link left out, with the device's id and the name its HELLO gave; only from the device that holds the document's
    // lock. How many got it; -1 when it was not relayed (a bad message, a device without the lock).
    int relayLive(const QString &deviceId, net::Link *from, const QJsonObject &message);
    void setEpoch(qint64 epoch);

    // ---- hooks
    // Before a takeover: keeps the last committed state of the resource (a protective snapshot). The default keeps copies of
    // the document's text and notes files in `livesync/protective`. false with *error refuses the takeover.
    using SnapshotHook = std::function<bool(const QString &resource, const QString &label, QString *error)>;
    void setSnapshotHook(SnapshotHook hook) { m_snapshot = std::move(hook); }
    // Messages of the types of other packages (hosting, host jobs): called with the sending connection's device id; true =
    // handled. Without one, or when it returns false, the answer is BAD_OP.
    using Extension = std::function<bool(const QString &deviceId, net::Link *link, const QJsonObject &message)>;
    void setExtensionHandler(Extension handler) { m_extension = std::move(handler); }
    void setFreeSpaceProbe(std::function<qint64()> probe) { m_free = std::move(probe); }
    // see HostBackend; not owned
    void setBackend(HostBackend *backend)
    {
        m_backend = backend;
        if (backend)
            backend->setPublisher([this](const QString &sha, qint64 size, QString *error) { return publishProjectFile(sha, size, error); });
    }
    // a commit of the project file alone, written by the host's backend after the commits that changed it (see HostBackend::flushPending)
    bool publishProjectFile(const QString &knownSha = QString(), qint64 knownSize = -1, QString *error = nullptr);
    HostBackend *backend() const { return m_backend; }
    // 0.112.0: files of an encrypted project, encrypted once more because the keys it is encrypted to are others now (Reseal.h): the content
    // is the same, so nothing is counted, and the windows are told of no change. A file that was written meanwhile (its SHA-256 is not
    // `was` any more) is passed over. One commit; false with a reason when it was not made.
    struct Resealed {
        QString path, file, was; // in the project; the new file, encrypted; the SHA-256 of the file it was made from, as the host knows it
        // what the work has read, so that the window's thread need not read a large file again: the file it was made from (what it looked
        // like, its SHA-256) and the new one. A file that looks different by now, written by another program, is passed over.
        syncsafe::Stamp read;
        savebatch::Batch::Known known;
    };
    bool replaceSealed(const QList<Resealed> &files, int *replaced = nullptr, QString *error = nullptr);
    // 0.112.0: the marker (encryption.json) names other keys from now on; every device gets it by a commit
    bool changeMarker(const QByteArray &content, QString *error = nullptr);
    // 0.113.0: the same for the files with the project's keys, which change together with the marker or without it (a null QByteArray: the file goes)
    bool changePlain(const QMap<QString, QByteArray> &files, QString *error = nullptr);
    bool hasServerKeys() const { return m_hasServers; }
    // 0.113.0: called when a device wants to JOIN; what it answers goes to the device as NEEDS_KEY, and nothing of the project does. Empty: it comes in.
    using KeyCheck = std::function<QJsonObject(const QString &deviceId, const QJsonObject &join)>;
    void setKeyCheck(KeyCheck check) { m_keyCheck = std::move(check); }
    // the project's keys are others now: the devices that wait for access hear once more what they need (`waits`: not those that have got it with this change)
    void tellNeeds(const std::function<bool(const QString &deviceId)> &waits);
    // ... what a device that comes in gets beside JOINED (its access, which may have been made anew while it was away)
    void setKeyGift(std::function<QJsonObject(const QString &deviceId)> gift) { m_keyGift = std::move(gift); }
    // the connections of these devices end; they come again, and are asked anew
    void endConnectionsOf(const QStringList &deviceIds);
    // the names of the devices that are connected and do not know this (HELLO, "caps")
    QStringList tooOldFor(const QString &cap) const;
    static QString tooOldForServerKeys();
    static QString tooOldForProjectKeys();

    // ---- state
    QString folder() const { return m_folder; }
    QString uuid() const { return m_uuid; }
    qint64 epoch() const { return m_epoch; }
    // (0.111.0) the folder was found set back at this start: the number it stood at (-1: it was not)
    qint64 foundSetBack() const { return m_foundSetBack; }
    qint64 seq() const { return m_seq; }
    qint64 revOf(const QString &resource) const { return m_revs.value(resource); }
    // 0.116.0: what the commits after this one changed (keys of Versions.h), without those of this device's windows: what its service brought together
    // (`ofService`, operations) no window has seen. False: the log does not go back so far.
    bool changedSince(qint64 seq, const QString &butDevice, const QSet<QString> &ofService, QSet<QString> *keys) const;
    QJsonArray setBacks() const { return m_setBacks; } // (0.111.0) see onJoin()
    QHash<QString, qint64> revs() const { return m_revs; }
    // 0.111.0: the request became a commit: what it writes is in the folder
    bool hasCommitted(const QString &opId) const { return m_ops.contains(opId); }
    // 0.111.0: the versions of everything in the project (Versions.h). Whoever counts a version for the exchange with a host stores it
    // first (false when it could not be written).
    const VersionStore &versions() const { return m_versions; }
    bool storeSite(const VersionSite &site, QString *error = nullptr);
    // (this device's copy was put back without a trace of it: what differs from another copy counts as changed on both sides; kept until
    // the copy has become the host's state)
    bool inDoubt() const { return m_inDoubt; }
    void setInDoubt(bool on);
    VersionSite doubtSince() const; // this device's count when the doubt began (ReconcileInput)
    // earlier states of an item's fields or of a section, the newest first, as far as the log says
    QList<std::pair<VersionVector, QString>> earlier(const QString &key);
    // the documents that this device's windows hold
    QSet<QString> writingHere(const QString &deviceId) const;
    const ManifestEntry *fileHere(const QString &path) const { return m_manifest.find(path); }
    bool isSolo() const { return m_solo; }
    void setSolo(bool on) { m_solo = on; }
    // this device hosts no more: every other device's connection ends, its own windows go on
    void goAlone(const QString &deviceId);
    LockTable &locks() { return m_locks; }
    EditRequests &editRequests() { return m_requests; }
    BlobStore &incoming() { return m_incoming; }
    // the files as the host holds them now (kept up to date by every commit)
    Manifest manifest() const;
    // the opId the host remembers (tests)
    bool knowsOp(const QString &opId) const { return m_ops.contains(opId); }
    int knownOpCount() const { return m_ops.size(); }
    qint64 opHorizon() const { return m_horizon; }
    // the log entry of a commit (empty object when pruned or missing)
    QJsonObject logEntry(qint64 seq) const;
    // one pass over the deadlines (also run on every tick of the clock)
    void tick();

signals:
    void committed(qint64 seq, const QString &opId, const QString &actorDevice);
    void peerJoined(const QString &deviceId, const QString &name);
    void peerLeft(const QString &deviceId);
    void peerHas(const QString &deviceId, qint64 seq); // (0.111.0)
    void locksChanged();
    // a message that was refused with this code (for the log and the tests)
    void refused(const QString &deviceId, const QString &code);
    // (0.111.0) a file of the project is another one than the others were told of
    void changedOnDisk();
    // 0.114.0: another program has written these files (lookForStrangers); told when they are dealt with
    void strangersFound(const qb::collab::KnownFiles::Strangers &found);
    // 0.99.0 (AU-18): a save failed and the host takes no more commits until it has recovered (why: the drive's text), and the
    // moment it takes them again
    void storageFailed(const QString &why);
    void storageRecovered();

private:
    struct Peer;
    struct StoredResult {
        qint64 seq = 0;
        QJsonObject revs;
        qint64 wallMs = 0;
    };
    struct Reject {
        QString unit, code, holder;
        QString detail;
    };
    Peer *peerOf(net::Link *link) const;
    void onFrame(Peer *p, const net::Frame &f);
    void onMessage(Peer *p, const QJsonObject &m);
    void onClosed(Peer *p);
    void hearPeers(); // (0.111.0) heartbeats to the devices, and the connections of those that are not heard any more go
    void send(Peer *p, const QJsonObject &m);
    void sendError(Peer *p, const QString &code, const QString &re, const QString &text = QString());
    void broadcast(const QJsonObject &m, Peer *except = nullptr);

    void onHello(Peer *p, const QJsonObject &m);
    void onJoin(Peer *p, const QJsonObject &m);
    bool sayNeeds(Peer *p, bool again = false); // 0.113.0: false when the device has access
    void onManifestGet(Peer *p, const QJsonObject &m);
    void onBlobGet(Peer *p, const QJsonObject &m);
    void onResync(Peer *p, const QJsonObject &m);
    void onCommit(Peer *p, const QJsonObject &m);
    void onLockRequest(Peer *p, const QJsonObject &m);
    void onLockRelease(Peer *p, const QJsonObject &m);
    void onEditRequest(Peer *p, const QJsonObject &m);
    void onEditAnswer(Peer *p, const QJsonObject &m);
    void onEditForce(Peer *p, const QJsonObject &m);
    void onEditCancel(Peer *p, const QJsonObject &m);

    void commitResult(Peer *p, const QJsonObject &request, const QString &status, const QString &code, const QJsonArray &rejected = QJsonArray(),
                      qint64 seq = 0, const QJsonObject &revs = QJsonObject(), bool duplicate = false);
    bool grantTo(Peer *p, const QStringList &resources, const QString &re, QString *deniedHolder = nullptr);
    void sendLockGranted(Peer *to, const Lock &l, const QString &re);
    void grantWaiting(const QString &resource);
    void askHolder(const QString &resource);
    void broadcastLocks();
    QList<Peer *> peersOfOwner(const Owner &o) const;
    Peer *peerByOwner(const Owner &o) const;

    QByteArray stateJson(qint64 seq, const QHash<QString, qint64> &revs, qint64 genReserve) const;
    QByteArray stateJson(qint64 seq, const QHash<QString, qint64> &revs, qint64 genReserve, const VersionStore &versions) const;
    // 0.111.0: what a commit does to the versions: the store as it is afterwards, what the event and the log say of it, and (the log) what
    // the items and sections were before
    struct Counted {
        VersionStore store;
        QJsonObject versions, was;
    };
    // `given`: the number that the device which made the change gave it (else this host counts for it)
    Counted counted(const OpList &ops, const QStringList &paths, const QByteArray &before, const QByteArray &after, const QString &actor, qint64 at,
                    const ChangeTick &given = {}) const;
    Counted countedAsGiven(const QJsonObject &given, const QByteArray &before) const;
    QStringList manifestPaths() const;
    bool persistReserve(qint64 reserve);
    void rebuildFromLog();
    void pruneLog();
    qint64 freeBytes() const;
    bool defaultSnapshot(const QString &resource, const QString &label, QString *error);
    QString logPath(qint64 seq) const;
    QString indexPath() const { return m_indexPath; }
    void sendEvent(Peer *p, const QJsonObject &event);
    bool commitOfJob(const QList<ManifestEntry> &written, const std::function<bool(savebatch::Batch &, QString *)> &stage, bool same, QString *error,
                     const QStringList &removed = {});
    void readMarker();
    bool m_hasServers = false; // 0.112.0: the project is encrypted to a server's key as well
    bool m_hasKeySet = false;  // 0.113.0: it has keys of its own
    KeyCheck m_keyCheck;
    std::function<QJsonObject(const QString &)> m_keyGift;

    QString m_folder, m_uuid, m_hostName;
    Clock *m_clock;
    qint64 m_epoch;
    qint64 m_seq = 0;
    qint64 m_genReserve = 0;
    qint64 m_horizon = 0;
    bool m_started = false;
    bool m_acceptLocks = true;
    qint64 m_lockGraceUntil = 0;
    qint64 m_lastHb = 0; // 0.111.0: when the devices were sent a heartbeat
    bool m_graceAll = true;    // the table before is not known: every request waits
    QStringList m_graceHeld;   // else: what was locked then
    struct GraceWait {
        Owner owner;
        QJsonObject message;
        bool edit = false;
    };
    QList<GraceWait> m_graceQueue; // requests that wait for the end of the grace (at most kGraceQueueMax)
    void endLockGrace();
    bool m_acceptCommits = true;
    bool m_broken = false;
    qint64 m_nextRecover = 0; // 0.99.0 (AU-18): the earliest time (the clock's now()) of the next try to recover after a failed save
    bool tryRecoverStorage();
    QString m_indexPath;
    QHash<QString, qint64> m_revs;
    QHash<QString, StoredResult> m_ops;
    QList<std::pair<qint64, QString>> m_opOrder; // (seq, opId), oldest first
    QList<std::pair<qint64, qint64>> m_logSeqs;   // (seq, wall ms), oldest first
    Manifest m_manifest;
    struct Recent {
        QString hash;
        QByteArray bytes; // as they are on the drive
    };
    QList<Recent> m_recent; // see keepRecent
    qint64 m_recentUntil = 0;
    void keepRecent(const QString &path, const QString &hash);
    LockTable m_locks;
    EditRequests m_requests;
    BlobStore m_incoming;
    qint64 m_usedEpoch = 0, m_usedSeq = -1, m_foundSetBack = -1;
    QString m_deviceId;
    VersionStore m_versions;
    KnownFiles *m_known = nullptr; // 0.114.0
    KnownFiles::Strangers m_foundAtStart;
    QByteArray m_indexBytes; // the project file as it was written last, for keepProjectFile()
    QString m_indexSha;
    bool takeStrangers(const KnownFiles::Strangers &found, const Manifest &here, QString *error);
    bool compareAtStart(QString *error);
    bool keepProjectFile(); // false: an older one lies there and cannot be replaced now
    void rememberProjectFile();
    void noteKnown();
    VersionSite m_usedSite;
    bool m_solo = false, m_inDoubt = false;
    VersionSite m_doubtSince;
    int m_replayMost = kReplayMost;
    QHash<QString, QList<std::pair<VersionVector, QString>>> m_earlier;
    bool m_earlierRead = false;
    void noteEarlier(const QJsonObject &was);
    QJsonArray m_setBacks; // [[the number the folder was set back to, the highest number used before, its epoch], ...]
    void goOnAfterSetBack();
    QList<Peer *> m_peers;
    struct CoOpColor {
        QColor asked, given;
    };
    QHash<QString, CoOpColor> m_coopColors; // 0.106.2 (item 264): by device
    QHash<QString, Role> m_roles;
    std::function<Role(const QString &)> m_roleProvider;
    QJsonObject m_membership;
    QJsonArray m_proofs;
    SnapshotHook m_snapshot;
    HostBackend *m_backend = nullptr;
    Extension m_extension;
    std::function<qint64()> m_free;
    int m_sincePrune = 0;
};

} // namespace collab
} // namespace qb
