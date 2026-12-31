#pragma once
// Live Sync's client side of a project (0.99.0): the replica of a project hosted on another device. One ClientSession serves
// one joined project of this device. It keeps the replica folder equal to the host's (by events, by replay of the host's log
// or by comparing manifests), keeps the outbox of change requests and sends them one after the other, holds the locks of
// this device's windows and tells the windows what happened (signals). It is the only writer of the replica folder; the
// windows that show it only ever capture their changes (collab/Gate.h) and hand them in through submit().
//
// A session never writes the shared files of a project it does not host except as the host's files arrive: the bytes of the
// host's events are placed unchanged (an encrypted project's replica holds the host's sealed files).
//   <replica>/livesync-replica.json   {p, epoch, seq, ready, revs}: ready is true only when the full copy is whole
//   <replica>/livesync-local/outbox, drafts, blobs, hashes.json
#include "core/collab/Blobs.h"
#include "core/collab/Clock.h"
#include "core/collab/KnownFiles.h"
#include "core/collab/Locks.h"
#include "core/collab/Manifest.h"
#include "core/collab/Outbox.h"
#include "core/collab/Reconcile.h"
#include "core/collab/Versions.h"
#include "core/collab/net/Link.h"
#include "core/collab/proto/Messages.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <memory>

namespace qb {
namespace collab {

class HostSession;
class Meeting;

class ClientSession : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Joining, Syncing, Ready, Offline, Failed };
    Q_ENUM(State)
    struct Config {
        QString folder;     // the replica folder
        QString uuid;       // the project's uuid
        QString deviceId;   // this device's id (what the host sees)
        QString deviceName; // shown to the others
        QString session = QStringLiteral("main");
        Clock *clock = nullptr;
        // The folder is the host's own project folder (a window of the hosting device): the files are already there and
        // are never written or fetched; only the bookkeeping (sequence, revisions, locks, the outbox) is kept, in
        // livesync-local/loopback.json instead of livesync-replica.json.
        bool loopback = false;
        // 0.111.0: this device's counter as it is kept outside the folder (Versions.h)
        VersionSite usedSite;
        // 0.111.0: this device works by itself (HostSession::Options::solo) while this session looks for the host. It brings the two states
        // together (Meeting.h) and touches nothing in the folder until becomeCopy() is called.
        HostSession *own = nullptr;
        std::function<QString(const QString &deviceId)> nameOf; // (for the questions)
        std::function<bool()> backupMade;                       // (Meeting::Config)
        // 0.111.0: a change in the outbox that an open window of this device has not read (the program that made it ended before it was
        // sent). Without this function every change counts as not read.
        std::function<bool(const QString &opId)> notRead;
        QPointer<HostSession> host;                             // loopback: the host's session
        // 0.113.0: which project keys this device can open here (KeyAccess::keysHere), for the JOIN; and what the host says of them with JOINED. It is taken in
        // before the first file comes.
        std::function<QJsonObject()> keysHere;
        std::function<void(const QJsonObject &keys)> takeKeys;
        // 0.114.0: what Live Sync itself put into the folder (KnownFiles.h; the caller's, it lives longer than the session). Without it nothing is compared.
        KnownFiles *known = nullptr;
    };
    explicit ClientSession(const Config &config, QObject *parent = nullptr);
    ~ClientSession() override;

    // reads the replica's state and the outbox (false with a reason when the folder cannot be used)
    bool open(QString *error = nullptr);
    // a link that is Ready: says HELLO, joins, brings the replica up to date; the outbox follows
    void attach(net::Link *link);
    // the link is gone (also called when it closes): the session is Offline, the locks are kept as far as known
    void detach();
    bool isAttached() const { return !m_link.isNull(); }
    // 0.114.0: looks whether another program wrote into the folder (a sync program), everywhere or in the folders of these documents. What it put there
    // is never the next version of the text: an older state gives way to the host's, one that nobody knows becomes a question. True when there was something.
    bool lookForStrangers(const QStringList &docs = {});
    // 0.115.0: the host cannot hand the project over, because this copy has other files than the host has at the same number. A look as above comes first; when
    // that finds nothing, it is the host's folder that another program wrote into, and the host does not know it. Everything is compared once more then.
    void compareAll();

    State state() const { return m_state; }
    QString failure() const { return m_failure; }
    bool replicaReady() const { return m_ready; }
    // 0.113.0: the project has keys of its own, and this device has no access yet: the host answered the JOIN with NEEDS_KEY. The connection stays; the
    // JOIN goes out once more with joinAgain(), when the access is here.
    bool needsKey() const { return m_needsKey; }
    bool joinAgain();
    qint64 seq() const { return m_seq; }
    qint64 epoch() const { return m_epoch; }
    QString role() const { return m_role; }
    qint64 revOf(const QString &resource) const { return m_revs.value(resource); }
    Outbox &outbox() { return *m_outbox; }
    const Outbox &outbox() const { return *m_outbox; }
    QString folder() const { return m_cfg.folder; }

    // ---- changes
    // Keeps the request in the outbox (units and the plain bytes the units name by hash) and sends it as soon as the session is
    // ready. Revisions the units leave out are filled in with the ones this session knows. Returns the operation id; empty with
    // *error when it could not be kept (nothing is sent then). `older` (0.111.0): the revisions a change was made from where they are
    // not the ones known now, because its window had not taken in the newest commits yet.
    // `newer` (0.111.0): the same by the keys of the versions (Versions.h), so that a text that another device changed says nothing about
    // the document's title; without it, everything of the resources in `older` counts.
    struct Newer {
        QSet<QString> keys;
        QSet<QString> resources; // (where the keys are not known: all of these)
        void add(const Newer &other) { keys.unite(other.keys), resources.unite(other.resources); }
        // what a commit with these operations and files changed; `of`: its resources; `folder`: the project as it is after it ("": not known)
        static Newer changedBy(const QJsonArray &ops, const QStringList &paths, const QStringList &of, const QString &folder = QString());
    };
    QString submit(QList<proto::Unit> units, const QHash<QString, QByteArray> &blobsByHash, QString *error = nullptr,
                   const QHash<QString, qint64> &older = {}, const Newer *newer = nullptr);
    // (0.111.0) while replicaReplaced is told: the revisions of the state before, of every resource that is another now (-1: the number
    // is the same, the content is not: the state of another host)
    QHash<QString, qint64> replacedFrom() const { return m_replacedFrom; }
    Newer replacedKeys() const { return m_replacedKeys; }
    // (0.111.0) and what makes the state of before into the one of now, where that is known: an open window takes it in like a change of
    // another device, instead of opening the project again
    struct Replaced {
        bool known = false;
        QJsonArray ops;
        QStringList paths;
        QStringList with; // the requests of this device whose commits are in it: they are not told on their own any more
    };
    Replaced replacedWhat() const { return m_replaced; }
    // (0.111.0) the requests that wait here, with the documents and other files they write whole (the binder's operations are none)
    struct Unsent {
        QStringList resources;
        Newer newer;
    };
    QHash<QString, Unsent> unsentContents() const;
    bool hasPending() const { return !m_outbox->pending().isEmpty() || !m_inFlight.isEmpty(); }

    // ---- locks (this device's session holds them)
    void lock(const QStringList &resources);
    // given up as soon as nothing of the outbox refers to them any more (a confirmed flush)
    void unlock(const QStringList &resources);
    // what was asked for and has no answer yet, once the session is detached: the session that follows this one asks for it
    QStringList waitingLocks() const { return m_waitingLocks; }
    // 0.111.0: how many times in a row the host said that it cannot save (its drive is full, or reported an error)
    int hostFull() const { return m_hostFull; }
    bool holds(const QString &resource) const { return m_held.contains(resource); }
    proto::Token token(const QString &resource) const { return m_held.value(resource); }
    // who holds the resource now (""): a device of another session
    QString heldElsewhere(const QString &resource) const { return m_others.value(resource).name; }
    bool isUnreachable(const QString &resource) const { return m_others.value(resource).unreachable; }
    // the locks of other devices as this session knows them: resource -> the holder's name; and the resources of this session's own
    QHash<QString, QString> othersLocks() const
    {
        QHash<QString, QString> h;
        for (auto it = m_others.constBegin(); it != m_others.constEnd(); ++it)
            h.insert(it.key(), it->name);
        return h;
    }
    QHash<QString, QString> othersDevices() const
    {
        QHash<QString, QString> h;
        for (auto it = m_others.constBegin(); it != m_others.constEnd(); ++it)
            h.insert(it.key(), it->device);
        return h;
    }
    QStringList unreachableLocks() const
    {
        QStringList l;
        for (auto it = m_others.constBegin(); it != m_others.constEnd(); ++it)
            if (it->unreachable)
                l << it.key();
        return l;
    }
    QStringList heldLocks() const { return m_held.keys(); }
    // the sequence of the host's newest commit as far as known
    qint64 headSeq() const { return m_head; }
    QHash<QString, qint64> revs() const { return m_revs; }
    // (0.111.0) when the host's folder was set back to an older state, as the host told it: whoever hosts next tells it on
    QJsonArray setBacks() const { return m_setBacks; }
    // every change request not yet confirmed becomes a recovery draft (the old host took commits after the split); the number
    int pendingToDrafts(const QString &reason);
    void settleNow();
    bool isLoopback() const { return m_cfg.loopback; }
    // edit requests
    void askToEdit(const QString &resource);
    void cancelAsk(const QString &resource);
    void takeOver(const QString &resource);
    // the holder's answer to a request: Save and Hand Over (true; the outbox is flushed first) or Decline
    void answerEdit(const QString &resource, bool handOver, const QString &askerDevice = QString());
    // milliseconds of waiting left for a request of this session (0 = may take over)
    qint64 editWaitMs(const QString &resource) const;

    // ---- 0.111.0: the versions, and working without the host
    const VersionStore &versions() const { return m_versions; }
    // the versions of this copy came from its host (not so for one of 0.110.0 before it was connected again)
    // (0.111.0) the copy follows another host now that counts in the same epoch: nothing of the numbers so far holds
    void leaveLine();
    bool isVersioned() const { return m_versioned; }
    bool isMeeting() const { return m_cfg.own != nullptr; }
    const Meeting *meeting() const { return m_meeting.get(); }
    // The meeting is finished (metUp): the copy becomes the host's state, and this session goes on as the one that keeps it. False with a
    // reason when the files could not be written: nothing has changed then, and the device goes on by itself. What the windows have to
    // know: the operations and files that are other ones now, and the resources that are (they count as not read, see kNotRead).
    struct Became {
        OpList ops;
        QStringList paths;
        QHash<QString, qint64> before;
    };
    bool becomeCopy(Became *out, QString *error);
    void meetAgain(); // looks once more whether everything is as it was found (metUp follows)
    // to be called when the session that this device worked with is gone: the changes that wait in the outbox are sent to the host
    void goOnAsCopy(const QList<OutboxEntry> &waiting, const Became &became);

    // the changes that wait here, on the revisions as this session knows them now
    QList<OutboxEntry> waitingChanges();
    // 0.111.0 (loopback): the own host counts in another epoch from now on
    void followEpoch(qint64 epoch);
    // 0.111.0: whatever this copy has beside the host's state is not kept (a device that may only read)
    void takeHostsState();

    // Messages of types this class does not handle (hosting, host jobs): handed to this function; true = handled
    using Extension = std::function<bool(const QJsonObject &)>;
    void setExtensionHandler(Extension e) { m_extension = std::move(e); }
    // sends a message of an extension (false when not attached)
    bool sendMessage(const QJsonObject &m);
    // 0.105.0 (item 250): what the host's WELCOME said it can take ("live": the Co-Op stream)
    bool hostHas(const QString &cap) const { return m_hostCaps.contains(cap); }
    // 0.111.0: when the host was heard last, if the connection was closed because it had fallen silent; else -1
    qint64 silentSince() const { return m_silentSince; }
    void setFreeSpaceProbe(std::function<qint64()> probe) { m_free = std::move(probe); }
    // makes the replica again from the host's manifest (repairs files that differ; also what a gap in the log leads to)
    void resync() { startFullSync(); }
    // (item 176) asked before this copy is replaced by the state of a host that is older than it (`head`: how far the host is): keeps
    // what this device changed since then; false = it could not, and the session stops
    // (0.111.0: `paths` and `ops` are what goes: the files of this copy that are replaced or removed, and what its project file has)
    void setHostOlderHandler(std::function<bool(qint64 head, const QStringList &paths, const QJsonArray &ops)> h) { m_hostOlder = std::move(h); }
    // the number of full copies made (tests: a resync by manifest happened)
    int fullSyncCount() const { return m_fullSyncs; }
    // a change that no window made (the answer to a question): every window takes it in
    void noteOfService(const QString &opId) { m_ofService.insert(opId); }
    // what these units change (of an outbox entry), as the locks name it
    QStringList resourcesOfUnits(const QJsonArray &units) const;

signals:
    void stateChanged(qb::collab::ClientSession::State state);
    void keyNeeded(const QJsonObject &keys); // 0.113.0
    // the replica follows the host as far as the host's events go (fires when a session becomes Ready)
    void readyToUse();
    // an event of the host is in the replica: `own` for this device's own commit (the window needs only the derived data then)
    void eventApplied(qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &revs);
    // the replica was made again from the host's manifest (the windows reload everything)
    void replicaReplaced();
    // (0.111.0) a commit of this device, or of the host itself, is in the folder; told before the copy's state says so, and before the
    // request leaves the outbox: whoever keeps a list of them has it before a crash could lose it
    void ownPlaced(qint64 seq, const QString &actor, const QJsonArray &ops, const QStringList &paths);
    void committed(const QString &opId, qint64 seq);
    // the request was refused (no part of it was applied); it moved to the drafts
    void rejected(const QString &opId, const QJsonArray &rejects);
    void draftKept(const QString &opId, const QString &reason);
    // (0.111.0) told before `rejected`: what the host did not refuse of this request goes on as a request of its own
    void divided(const QString &opId, const QString &other);
    // 0.111.0: this copy has something that its host does not have (the host was set back, or another device hosts now that did not get it
    // yet). The session has stopped; the device goes on by itself and meets the host then.
    // `inDoubt`: the host has counted less than this copy knows of it, so its drive was put back as a whole (HostSession::inDoubt)
    void apart(bool inDoubt);
    // 0.111.0: the meeting is finished, becomeCopy() can be called
    void metUp();
    void meetingTold(const QList<qb::collab::Conflict> &conflicts, const QList<qb::collab::ReconcilePlan::Note> &notes);
    void meetingFailed(const QString &code, const QString &why);
    // 0.111.0: how far this device has counted now (to be kept outside the folder)
    void counted(const qb::collab::VersionSite &site);
    // 0.114.0: another program has written these files (lookForStrangers); told when they are dealt with
    void strangersFound(const qb::collab::KnownFiles::Strangers &found);
    // (0.111.0) The host did not delete these items, or put them into the Trash: another device writes in one of them, or changed it
    // meanwhile. The rest of the request is sent again; a window that has them no more takes them back.
    void notRemoved(const QString &opId, const QStringList &items);
    // (0.111.0, ClientSettle.cpp) the host did not take this change as it is: it is brought together with what came before it ...
    void wasSetAside(const QString &opId);
    // ... and this became another thing than its window has ...
    void cameBack(const qb::collab::ClientSession::Became &became);
    // ... and it is over
    void asideDone(const QString &opId);
    // (0.111.0) the answer to this question was not taken (`holder`: who writes in the document now, "" = something else came before it):
    // the question is still there
    void answerRefused(const QString &question, const QString &code, const QString &holder);
    void problem(const QString &opId, const QString &code);
    void lockGranted(const QString &resource);
    void lockDenied(const QString &resource, const QString &holder, const QString &reason);
    void lockRevoked(const QString &resource, const QString &reason);
    void locksChanged();
    // the host says that a request for a document this session holds is over (the asker gave up or took over)
    void editEnded(const QString &resource, const QString &askerDevice);
    void editAsked(const QString &resource, const QString &askerName, qint64 waitMs);
    void editStatus(const QString &resource, bool declined, qint64 waitMs, bool mayForce, const QString &holder);
    void epochChanged(qint64 from, qint64 to);
    // the host's answer to the join: its signed membership and the chain of proofs of its authority (package 6 reads them)
    void joinedInfo(const QJsonObject &membership, const QJsonArray &proofs);
    void failedWith(const QString &code, const QString &why);

private:
    struct Other {
        QString name;
        QString device;
        QString session;
        bool unreachable = false;
    };
    void setState(State s);
    void fail(const QString &code, const QString &why);
    void send(const QJsonObject &m);
    void onFrame(const net::Frame &f);
    void onMessage(const QJsonObject &m);
    void onWelcome(const QJsonObject &m);
    void onJoined(const QJsonObject &m);
    void onManifest(const QJsonObject &m);
    void onEvent(const QJsonObject &m);
    void onResult(const QJsonObject &m);
    void onLockTable(const QJsonObject &m);
    void onError(const QJsonObject &m);
    void onBlobReceived(const QString &hash);
    void onBlobFailed(const QString &hash, const QString &code);
    void tick();

    void startFullSync();
    void pumpDownloads();
    void placeFullSync();
    void noteReplaced();
    void takeGrants();
    void processEvents();
    QList<QJsonObject> nextEvents() const;
    bool isNeededNow(const QString &hash) const;
    void applyEvents();
    bool placeFiles(const QJsonArray &files, QString *error);
    // `there` (0.115.0): the host's versions, where they are known: what is newer there is not set apart
    bool takeStrangers(const KnownFiles::Strangers &found, const Manifest &here, const VersionMap &there = {});
    void checkSyncDone();
    void tellHave();
    qint64 m_haveTold = -1;
    void becomeReady();
    void pumpOutbox();
    void sendRequest(const OutboxEntry &e);
    QJsonArray rebased(const QJsonArray &units);
    void toDraft(const QString &opId, const QString &reason, const QJsonArray &rejects = {});
    bool saveReplicaState(bool ready, QString *error = nullptr);
    QString statePath() const;
    void meet(const Manifest &there);
    void endMeeting();
    void tellOthersWriting();
    bool hostWasPutBack() const;
    void stopForMeeting(bool inDoubt);
    void dropHeldFor(const QString &resource, const QString &reason);
    // ClientSettle.cpp
    const VersionMap &versionsNow() const;
    QJsonObject madeFrom(const QList<proto::Unit> &units, const Newer &newer) const;
    void setAside(const QString &opId);
    void keepForWaiting(const QJsonArray &ops);
    bool sideHere(const QList<OutboxEntry> &aside, ReconcileInput *in, QHash<QString, QString> *contents);
    bool settleAside();
    void asideResult(const QJsonObject &m);
    void flushReleases();
    QString sendLockRequest(const QStringList &resources);
    void askWaitingLocks();
    void hostCannotSave(const QString &code);

    Config m_cfg;
    std::unique_ptr<Outbox> m_outbox;
    QPointer<net::Link> m_link; // (a link that is deleted under the session reads as gone)
    QPointer<BlobHub> m_hub;
    QList<QMetaObject::Connection> m_conns;
    State m_state = State::Idle;
    QString m_failure;
    bool m_ready = false;
    bool m_needsKey = false; // 0.113.0
    QString m_joinRe;        // ... the JOIN whose answer counts
    qint64 m_epoch = 0, m_seq = 0, m_head = 0;
    QString m_role;
    QStringList m_hostCaps; // 0.105.0 (item 250)
    QHash<QString, qint64> m_revs;
    QSet<QString> m_ownRevs; // "resource@rev" produced by this session's own commits
    QMap<qint64, QJsonObject> m_events;
    bool m_applying = false;
    bool m_resyncAsked = false;
    // the full copy
    bool m_full = false;
    int m_fullSyncs = 0;
    int m_fullTries = 0;
    qint64 m_toldAgainAt = -1; // (0.111.0) after this commit the next ones were asked for once more, so many times (onBlobFailed)
    int m_toldAgain = 0;
    // 0.111.0
    VersionStore m_versions;
    bool m_versioned = false;
    int m_epochTries = 0;
    VersionMap m_versionsThere; // of the running copy
    QJsonObject m_siteThere;
    std::unique_ptr<Meeting> m_meeting;
    QMap<int, Manifest> m_pages;
    int m_pagesExpected = 0;
    QString m_manifestRe;
    bool m_manifestHere = false; // (0.111.0) the list of the running copy has come: m_target, m_plan and m_toFetch are of it
    qint64 m_revsEpoch = 0;      // the epoch m_revs and m_ownRevs are of
    QHash<QString, qint64> m_replacedFrom;
    Newer m_replacedKeys;
    Replaced m_replaced;
    QStringList m_untold; // 0.114.0: files that the full copy replaced before the drive had no room to note it: told with the next one
    Manifest m_target;
    ManifestDiff m_plan;
    QStringList m_toFetch;   // hashes still to get
    QSet<QString> m_inFlightBlobs;
    // the outbox
    QString m_inFlight;       // the operation id sent and not answered
    bool m_requestSent = false; // its request went out (the contents first)
    QJsonObject m_asideRequest;           // the request that brings the changes together that are set aside, on its way
    QList<Conflict> m_asideConflicts;
    QList<ReconcilePlan::Note> m_asideNotes;
    QStringList m_asideBlobs;
    qint64 m_asideSeq = 0, m_asideLookAt = 0;
    int m_asideTries = 0;
    bool m_noWaiting = false;
    QString m_asideFor;                   // the document that the rest of them waits for: another device writes in it
    QHash<QString, qint64> m_asideWaits;  // documents that another device writes in: since when they are waited for
    QSet<QString> m_ofService;            // operations that no window made: every window takes them in
    QHash<QString, QStringList> m_lockReqs; // message id -> resources asked
    QList<std::pair<QString, QString>> m_answers; // hand-overs waiting for the outbox to empty
    QHash<QString, int> m_blobRetries;
    qint64 m_retryAt = 0;
    qint64 m_lastHb = 0;
    SilenceWatch m_silence;  // 0.111.0: whether the host is still heard
    qint64 m_silentSince = -1; // the last connection ended because nothing came any more: when the host was heard last
    // locks
    QHash<QString, proto::Token> m_held;
    // (0.111.0) locks the host granted while commits it told before are still arriving here: they count from the moment the last of
    // these is in the folder. (Before, a device could write on over the text of the one that had the lock before it.)
    struct Grant {
        proto::Token token;
        qint64 after = 0;
    };
    QList<Grant> m_grants;
    // (0.111.0) requests the host confirmed whose commit is not in this copy yet: the place it has (sequence, epoch). They stay in the
    // outbox until it is: when the host goes for good in between, they are sent to the next one.
    QHash<QString, QPair<qint64, qint64>> m_confirmed;
    void settleConfirmed(const QStringList &told = {}); // `told`: ownPlaced() was told for this one
    QHash<QString, int> m_structureTries;
    QHash<QString, Other> m_others;
    QHash<QString, qint64> m_waitUntil; // resource -> local time when taking over becomes possible
    QStringList m_releasing;
    int m_hostFull = 0;
    QStringList m_waitingLocks; // asked for while a change of this device to the same document was still on its way
    QSet<QString> m_forceOffered;
    Extension m_extension;
    std::function<bool(qint64, const QStringList &, const QJsonArray &)> m_hostOlder;
    bool m_wasHosts = false; // (0.111.0) the files are those this device had as the host: a whole project, although it is no copy of the new host's yet
    // 0.114.0: the folder is compared with the host's list of files at the next connection. Changed: another program wrote into it. First: nothing is known
    // yet of what Live Sync put there (a copy of an earlier version), so a file with the host's version and another content is one that nobody knows.
    // (Unlike, 0.115.0: other files at the same number, compareAll. An earlier version reads it as First)
    enum class Compare { No, Changed, First, Unlike };
    Compare m_compare = Compare::No;
    qint64 m_olderHead = -1; // the host's state is older than this copy: its number (what the copy has is kept before it is replaced)
    QJsonArray m_setBacks;
    bool keepBeforeOlder();
    std::function<qint64()> m_free;
};

} // namespace collab
} // namespace qb
