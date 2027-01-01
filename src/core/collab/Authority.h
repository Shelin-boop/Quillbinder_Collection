#pragma once
// Who hosts a shared project, and how that changes (0.99.0), sections 6.3 to 6.6 of the design. One Authority object per project
// and device. It keeps the device's view in `livesync/authority.json` (written before any message that depends on it is sent),
// the signed membership, and the chain of proofs that says why the current host may host:
//   founding   the device that shared the project
//   handover   the old host's signed hand-over to a named target (planned: DRAINING -> PREPARED -> RETIRED, target FOLLOWER ->
//              PREPARED -> ACTIVE)
//   failover   a member's own proof after the host was lost, with the signed votes of a majority (three or more devices)
// A message that announces hosting counts only when its chain verifies against the signed membership; anything else comes from an
// unknown device and is refused with a warning. The service of package 5 drives an Authority through the small interface at the
// end of this file (HostingBackend: what the device can do, Authority's public functions: what happened).
#include "core/collab/Clock.h"
#include "core/collab/Drafts.h"
#include "core/collab/Membership.h"
#include "core/collab/proto/Messages.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <functional>
#include <memory>

namespace qb {
namespace collab {
namespace net {
class DeviceIdentity;
}

// ---- times (developer values, not options; the tests move a ManualClock over them)
constexpr qint64 kFailoverMs = 30000;       // the host is lost after this long without contact
constexpr qint64 kRankStaggerMs = 5000;     // rank k starts 30 s + 5 s x (k - 1) after the last contact
constexpr qint64 kElectionRoundMs = 10000;  // a candidate waits this long for votes
constexpr qint64 kElectionRetryMs = 5000;   // and this long after a failed round
constexpr qint64 kDrainMs = 10000;          // a planned handover lets the clients flush for at most this long
constexpr qint64 kHandoverWaitMs = 15000;   // the old host waits this long for READY
constexpr qint64 kTargetWaitMs = 10000;     // the target waits this long for its replica to reach the handover state
constexpr qint64 kPendingMs = 30000;        // a PREPARED target without COMMIT goes back to FOLLOWER
constexpr qint64 kVoteSlackMs = 2000;       // a voter counts the host as lost this much earlier than a candidate does (the clocks of two devices differ by about a heartbeat) [helper's choice]
constexpr qint64 kLockGraceMs = 5000;       // a new host after a failover: first lock requests wait this long while the editors ask again
constexpr qint64 kResendMs = 3000;          // the old host resends a proof that was not answered
constexpr qint64 kHandbackMs = 60000;       // the highest-priority device must be online and in sync this long
// 0.116.0: a Quillbinder server that is the first in the order is the main host of the project, and any other host only stands in for it
constexpr qint64 kServerQuietMs = 3000;     // it gets the hosting back when it has everything and nothing was written this long
constexpr qint64 kServerAgainMs = 10000;    // and it is tried again this soon when that did not come about (then after twice the time each, up to kHandbackMs)
constexpr qint64 kServerAloneMs = 120000;   // the device that stands in was not heard this long: the server hosts again, without the votes of others
constexpr qint64 kWriteAgainMs = 10000;     // a file of the hosting that could not be written is tried again this often

enum class AuthState { Follower, Active, Draining, Prepared, Retired };
QString authStateName(AuthState s);

// ---------------------------------------------------------------- proofs

struct Vote {
    QString voter;
    QByteArray signature;
};

struct Proof {
    enum Kind { Founding, Handover, Failover, Checkpoint };
    Kind kind = Founding;
    QString project;
    qint64 epoch = 0;     // the epoch this proof opens
    qint64 previous = 0;  // the epoch it follows (0 for the founding)
    QString host;         // the device that hosts from `epoch` on
    QString signer;       // founding: the host; handover: the old host; failover: the new host
    qint64 baseSeq = 0;   // the state the new host starts from
    QString baseHash;     // its state hash
    QString locksDigest;  // handover: SHA-256 of the lock table that moves along
    QList<Vote> votes;    // failover with three or more devices
    QByteArray signature;
    // Checkpoint (0.100.0, AU-21): stands for the first steps of a chain that is getting long. `epoch`, `host`, `baseSeq` and
    // `baseHash` are those of the last step it replaces; `locksDigest` holds the running digest of the steps it replaces (see
    // chainDigests); `signer` is the device that checked those steps and wrote this record. It is only ever the first step of a chain.

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &o, Proof *out, QString *why = nullptr);
    QByteArray signingBytes() const;
    bool operator==(const Proof &o) const { return toJson() == o.toJson(); }
};

// what a voter signs: the project, the epoch asked for, the candidate and the state it offers
QByteArray voteBytes(const QString &project, qint64 epoch, const QString &candidate, qint64 baseSeq, const QString &baseHash, const QString &voter);
// "more than half of all the devices of the project, the candidate counted"; 0 for two devices (the other takes over alone)
int votesNeeded(int deviceCount);
// (0.111.0) the fewest votes a new host's proof may have: 0 of two devices, 2 of more (its own and another device's)
int fewestVotes(int deviceCount);

Proof makeFounding(const QString &project, qint64 epoch, const net::DeviceIdentity &host);
Proof makeHandover(const QString &project, qint64 previous, qint64 epoch, const QString &target, qint64 seq, const QString &hash,
                   const QString &locksDigest, const net::DeviceIdentity &oldHost);
Proof makeFailover(const QString &project, qint64 previous, qint64 epoch, qint64 baseSeq, const QString &baseHash, const QList<Vote> &votes,
                   const net::DeviceIdentity &newHost);
QString locksDigestOf(const QJsonArray &locks);

struct ChainResult {
    bool ok = false;
    QString why;
    qint64 epoch = 0;
    QString host;
    qint64 baseSeq = 0;   // where the last step forks from the one before
    QString baseHash;
};
// The running SHA-256 of a chain, one value per step: the digest of step i covers every step up to i, so that two chains that
// share a digest share their whole history up to that step. A checkpoint holds the digest of the steps it replaces.
QList<QByteArray> chainDigests(const QList<Proof> &chain);
constexpr int kChainCompactAbove = 800; // a device shortens the chain it keeps when it holds more steps than this ...
constexpr int kChainKeep = 400;         // ... and keeps this many of the newest steps as they are
// The chain with all but its newest `keep` steps replaced by one checkpoint signed by `who` (a member that holds the whole
// chain), or the chain unchanged when it is not longer than `keep` + 1. The result verifies against the same trusted chain.
QList<Proof> compactedChain(const QList<Proof> &chain, const net::DeviceIdentity &who, int keep = kChainKeep);
// Checks a chain from its founding (or from a checkpoint) against the membership. Steps that are identical to one of `trusted` (checked earlier) are
// taken as they are; a chain that has no step in common with the trusted one, or whose first common step has another history
// (another founding, a checkpoint that does not fit what is trusted), fails. Without a trusted chain a checkpoint counts on its
// signer's word (a device that joins is given its chain by the host it is paired with).
ChainResult verifyChain(const QList<Proof> &chain, const Membership &members, const QList<Proof> &trusted = {});

// ---------------------------------------------------------------- the persisted view

struct AuthorityRecord {
    QString project;
    qint64 epoch = 0;
    QString host;
    AuthState state = AuthState::Follower;
    qint64 highest = 0;           // the highest epoch this device has seen, promised or voted for (never lowered)
    QList<Proof> chain;
    // old host, while handing over
    QString hoTarget;
    qint64 hoEpoch = 0, hoSeq = 0;
    QString hoHash;
    bool hoHasProof = false;
    Proof hoProof;                 // valid in RETIRED
    QJsonArray hoLocks;            // the lock table that moves along (kept so that a restarted old host can resend the same proof)
    // target, while prepared
    qint64 pendEpoch = 0, pendSeq = 0;
    QString pendFrom, pendHash;
    QHash<qint64, QString> votes;  // epoch -> candidate this device voted for
    // 0.116.0, the main server while another device stands in for it: that device's hand-over back to it, signed in advance
    bool hasBack = false;
    Proof back;
    qint64 saves = 0;              // (0.111.0) counts up with every write: which of two records is the newer one

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &o, AuthorityRecord *out, QString *why = nullptr);
};

// ---------------------------------------------------------------- what the service gives

// What the device can do for a project. Implemented by the service (package 5); the tests have a fake. Functions that start or
// stop hosting return after the change is made.
class HostingBackend {
public:
    virtual ~HostingBackend() = default;
    virtual qint64 seq() const = 0;         // the commits this device holds (host: its head; client: its replica's)
    virtual QString stateHash() const = 0;  // the state hash of those files
    virtual bool replicaReady() const = 0;  // the copy is complete and may be hosted from
    // (0.111.0) this device works by itself and began with exactly the state of commit `seq` of that epoch: what it has beyond is its own
    virtual bool wentOnFrom(qint64 seq, qint64 epoch) const { Q_UNUSED(seq); Q_UNUSED(epoch); return false; }
    // (0.111.0) what this device has is brought together with any host's state, whichever is further: the versions say what is newer
    virtual bool reconciles() const { return false; }
    virtual bool canHost(QString *why) const { Q_UNUSED(why); return true; } // writable folder, free space ...
    // called just before startHosting() when this device hosts without the lock table the devices last had (it won an election, or
    // it hosted and restarted): the table starts empty and the devices that were editing get a short time to ask for their locks
    // again before anyone else is given one
    virtual void lockTableLost() {}
    // this device starts hosting `epoch` (a new host session; the lock table starts from `locks`, which is empty after a failover)
    virtual bool startHosting(qint64 epoch, const QJsonArray &locks, QString *error) = 0;
    // this device stops hosting at once (BYE to its clients); it is a client from now on
    virtual void stopHosting() = 0;
    // the clients connect to this device from now on (also at start-up and after every change of host)
    virtual void followHost(const QString &hostDeviceId, qint64 epoch) = 0;
    // after a host change: make the copy again from the new host's manifest
    virtual void resyncFromHost() {}
    // 0.114.0: the files of this copy are not what they should be with this number of commits: did another program write into the folder?
    virtual void lookAtFiles() {}
    // planned handover, old host
    virtual void setAcceptingLocks(bool on) { Q_UNUSED(on); }
    virtual void setAcceptingCommits(bool on) { Q_UNUSED(on); }
    // 0.113.0: what the host itself still has to write is written and told, before the state for the next host is named
    virtual void settle() {}
    virtual bool drained() const { return true; }       // the clients flushed what they had
    virtual QJsonArray lockTable() const { return QJsonArray(); }
    virtual bool busy() const { return false; }         // a handover or a backup is running (no handback now)
    virtual bool holdsAll(const QString &deviceId) const { Q_UNUSED(deviceId); return true; } // (0.116.0, host) that device's copy is complete, and has the last commit
    // reunion
    virtual bool backupBeforeRejoin(QString *error) { Q_UNUSED(error); return true; } // a ZIP backup of what the old host holds
    // the commits this device authored after `afterSeq` in an epoch before `beforeEpoch` (its log or its ledger)
    virtual QList<AuthoredCommit> authoredCommits(qint64 afterSeq, qint64 beforeEpoch) { Q_UNUSED(afterSeq); Q_UNUSED(beforeEpoch); return {}; }
    // the unconfirmed outbox entries become drafts; returns how many
    virtual int outboxToDrafts(const QString &reason) { Q_UNUSED(reason); return 0; }
    // the commits above were turned into drafts: they must not be turned again
    virtual void reunionDone(qint64 afterSeq, qint64 newEpoch) { Q_UNUSED(afterSeq); Q_UNUSED(newEpoch); }
};

class Election;
class Handover;

class Authority : public QObject {
    Q_OBJECT
public:
    struct Config {
        QString project;          // the project's uuid
        QString title;            // shown in warnings
        QString folder;           // the project folder or the replica folder: `livesync/` inside it holds authority.json
        QString localRoot;        // device-local files (recovery drafts): <replica>/livesync-local
        QString keepFile;         // (0.111.0) a second place for the two files, outside the project folder ("" = none)
        bool locked = false;      // (0.113.0) the keys of the encrypted project are not at hand: its files cannot be read now, and are not damaged
        net::DeviceIdentity *identity = nullptr;
        Clock *clock = nullptr;
        HostingBackend *backend = nullptr;
        // sends a message to a member through its connection; false when not connected
        std::function<bool(const QString &deviceId, const QJsonObject &message)> send;
        std::function<bool(const QString &deviceId)> isServer; // (0.116.0) a Quillbinder server (not set: there are none)
        bool android = false;     // an Android device hosts only when the membership says so (nothing else changes here)
    };
    Authority(const Config &config, QObject *parent = nullptr);
    ~Authority() override;

    // ---- beginning
    // reads authority.json and membership.json (absent = a project this device has not joined yet; false with a reason when a file is damaged)
    bool load(QString *error = nullptr);
    // this device shares the project: founding proof for `epoch`, ACTIVE, hosting started
    bool found(const Membership &signedMembership, qint64 epoch, QString *error = nullptr);
    // this device joined: it takes the chain and the signed membership its paired host gave (verified; the host's key is
    // known from pairing), FOLLOWER
    bool joinWith(const QList<Proof> &chain, const Membership &signedMembership, QString *error = nullptr);
    // the restart rules (6.5): ACTIVE/DRAINING/PREPARED host -> ACTIVE (abort), RETIRED -> resend the proof then client, a target
    // with a proof -> ACTIVE, PREPARED without one -> FOLLOWER. Call after load()
    void start();
    bool isStarted() const { return m_started; }

    // ---- what the service tells
    void peerConnected(const QString &deviceId);   // a member's connection is ready (this sends our chain)
    void peerDisconnected(const QString &deviceId);
    void heardFrom(const QString &deviceId);       // any frame of a device (the host's heartbeat renews "contact")
    void setPeerInSync(const QString &deviceId, bool inSync); // the device holds the host's head (presence)
    // a message of the hosting types (AUTHORITY, MEMBERSHIP, ELECTION_REQUEST, VOTE, HANDOVER_*) from an authenticated device;
    // true = it was one of ours
    bool handleMessage(const QString &fromDeviceId, const QJsonObject &message);

    // ---- what the service asks
    QString project() const { return m_cfg.project; }
    QString host() const { return m_rec.host; }
    bool isHost() const { return m_rec.host == selfId() && (m_rec.state == AuthState::Active || m_rec.state == AuthState::Draining || m_rec.state == AuthState::Prepared); }
    qint64 epoch() const { return m_rec.epoch; }
    AuthState state() const { return m_rec.state; }
    const AuthorityRecord &record() const { return m_rec; }
    const Membership &membership() const { return m_members; }
    QList<Proof> chain() const { return m_rec.chain; }
    QString selfId() const;
    // 0.116.0: the server that is the main host of this project: it is the first in the order ("Put on the Server", or "Transfer Hosting..." on its page,
    // make it so); "" = there is none. Any other host stands in for it: it gives the hosting back as soon as the server has everything (checkHandback). And it
    // signs that hand-over in advance and lets the server keep it (signedBack), so that the server can host again by itself when that device is gone.
    QString mainServer() const;
    // the host writes a new membership (version + 1, signed with this device's key) and tells the members
    bool publishMembership(QList<Member> members, QString *error = nullptr);
    // Stop Sharing on the host: a last list of devices that names only the host (version + 1, signed) goes to every member it can
    // reach. A member that verifies it is no member any more, so it never takes over hosting, and it keeps its copy as a project
    // of its own (sharingEnded). False when this device does not host.
    bool endSharing(QString *error = nullptr);
    // 0.112.1: the same for one device that is connected now: it keeps its copy as a project of its own and may join anew
    bool takeOut(const QString &device, QString *error = nullptr);
    // planned handover ("Transfer Hosting..."); false with a reason when it cannot start
    bool transferHosting(const QString &targetDeviceId, QString *why = nullptr);
    bool handoverRunning() const;
    void abortHandover(const QString &reason = QStringLiteral("cancelled"));
    // the text of the warning for an unknown device (translated)
    QString unknownDeviceWarning() const;
    // (item 176) this copy is replaced by a host's older state `seq`: what goes (its files, and the operations that would bring its
    // project file back) is kept as recovery drafts; the number of drafts, -1 when they could not be kept (failed() says why).
    // (0.111.0: whoever made it. Before, only what this device had made itself was kept, and what the host's own writer had written was
    // gone from all devices when the host's folder was set back.)
    int keepBeforeOlder(qint64 seq, const QStringList &paths, const QJsonArray &ops);
    // the dialog of a drafts list reads this store
    RecoveryDrafts &drafts() { return m_drafts; }

    // ---- tests
    // called at each named point of a step; true = the process dies here (the object does nothing more)
    void setKillHook(std::function<bool(const QString &point)> hook) { m_kill = std::move(hook); }
    bool isDead() const { return m_dead; }
    void tick(); // also run on every tick of the clock

signals:
    void hostChanged(const QString &host, qint64 epoch);
    void stateChanged(qb::collab::AuthState state);
    // a device that is no member of the project (or whose proof does not hold) announced hosting, asked for votes or offered a
    // handover: refused. The service shows unknownDeviceWarning().
    void unknownDeviceRefused(const QString &deviceId, const QString &reason);
    // a member without the right to host (reader, Android not marked) claimed it
    void hostingClaimRefused(const QString &deviceId, const QString &code);
    void electionStarted(qint64 epoch);
    void electionFinished(bool won, qint64 epoch);
    void handoverFinished(bool ok, const QString &reason);
    void drainTimedOut();
    // the old host (or a client that followed it) turned what was accepted after the split into drafts
    void reunited(int drafts, const QString &newHost);
    void membershipChanged();
    // the current host's signed list of devices no longer names this device (the host stopped sharing, or took this device out):
    // it takes no part in the project any more
    void sharingEnded();
    void epochConflict(const QString &ours, const QString &theirs); // two hosts in one epoch (two groups of devices without the majority each made one)
    // a chain from another device starts with a checkpoint that is newer than everything this device holds: this device was away
    // too long to follow the chain; it has to leave the project and join again
    void rejoinNeeded();
    void failed(const QString &what); // a file could not be written; the step was not taken
    void stored();                    // (0.111.0) ... and now it could

private:
    friend class Election;
    friend class Handover;
    bool persist();
    bool persistMembership();
    void keepSecond();
    void readSecond();
    void writeFailed(const QString &why);
    void setState(AuthState s);
    bool sendTo(const QString &deviceId, const QJsonObject &m);
    void sendAuthorityTo(const QString &deviceId);
    void broadcastAuthority();
    bool killed(const char *point);
    bool refuse(const QString &from, const QJsonObject &m, const QString &code, const QString &reason, bool unknown);
    bool online(const QString &deviceId) const { return m_online.contains(deviceId); }
    qint64 floorEpoch() const;
    void onAuthority(const QString &from, const QJsonObject &m);
    void onMembership(const QString &from, const QJsonObject &m);
    // adopt a verified chain that is ahead of ours
    bool adopt(const QList<Proof> &chain, const ChainResult &r, const QString &from);
    void checkHandback();
    QJsonObject signedBack();                                   // for the main server (empty: this device does not stand in for one)
    void takeBack(const QString &from, const QJsonObject &m);   // ... and there
    void checkTakeBack();
    void blockHandback();
    // this device hosts from `proof` on, which comes without the old host's lock table; false when that could not be written
    bool hostFrom(const Proof &proof, const char *point);
    void resetHostContact();

    Config m_cfg;
    AuthorityRecord m_rec;
    Membership m_members;
    RecoveryDrafts m_drafts;
    std::unique_ptr<Election> m_election;
    std::unique_ptr<Handover> m_handover;
    QSet<QString> m_online;
    QHash<QString, qint64> m_syncSince;       // device -> clock time it became online and in sync
    QSet<QString> m_inSync;
    qint64 m_announced = 0;                   // when the members that do not follow were told last
    QHash<QString, qint64> m_answeredAt;      // "device|epoch" -> a chain was already sent back
    qint64 m_lastHostContact = 0;
    qint64 m_handbackBlockedUntil = 0;
    int m_handbackTries = 0;                  // those in a row that did not come about
    qint64 m_seqSeen = -1, m_seqSince = 0;    // the last commit, and when it was seen first
    qint64 m_hostSince = 0;
    Proof m_back;                             // what signedBack() made
    std::function<bool(const QString &)> m_kill;
    bool m_dead = false;
    bool m_started = false;
    qint64 m_startedAt = 0;
    bool m_loaded = false;
    bool m_unwritten = false; // a file of the hosting could not be written: tried again
    qint64 m_writeAgain = 0;
    // another device hosts from a later epoch on, and what this device wrote after the fork could not be kept (a full drive): its
    // announcement is looked at again later. (Before, it was looked at once, and two devices went on hosting for good.)
    void adoptLater(const QString &from, const QJsonObject &m);
    QString m_adoptFrom;
    QJsonObject m_adoptMessage;
    qint64 m_adoptAgain = 0;
    qint64 m_savedBefore = 0; // the epoch the copy before the rejoining was made for (once, not with every attempt)
};

} // namespace collab
} // namespace qb
