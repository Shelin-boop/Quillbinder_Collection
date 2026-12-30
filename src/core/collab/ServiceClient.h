#pragma once
// Live Sync, the window's end of the link to its service (0.99.0). A window of a shared project opens the folder as a follower
// (collab/Gate.h): it never writes the shared files, its writes are captured. This class takes the captured change sets,
// makes units of them (collab/ChangeUnits.h) and sends them to the service as change requests; it asks for the locks of
// the editor, and it tells the window what the service tells it (a commit is in the folder, a lock was granted or taken, the
// state of the connection). The follower it keeps answers the questions "may this be changed here" from that state.
#include "core/collab/ChangeUnits.h"
#include "core/collab/Gate.h"
#include "core/collab/net/Link.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <functional>

namespace qb {
namespace collab {

// The follower of a window: what the service said about the project, kept for the questions of the program.
class LiveFollower : public Follower {
public:
    LiveFollower() = default;
    // the explicit lock of the document is held by this device; the editor may change it
    bool holdsLock(const QString &resource) const { return m_mine.contains(resource); }
    QStringList mine() const { return m_mine.values(); }
    void setMine(const QStringList &resources) { m_mine = QSet<QString>(resources.begin(), resources.end()); }
    // (0.111.0) ServiceClient knows what waits
    bool hasUnsent() const override { return m_unsent && m_unsent(); }
    bool isWithHost() const override { return m_withHost && m_withHost(); }
    void writeUnsent(const QString &dir, CopyTally *tally) const override
    {
        if (m_writeUnsent)
            m_writeUnsent(dir, tally);
    }
    // without the lock the text is still read-only for the editor (the first key asks for it), but other changes are decided
    // by the host at commit time
    QString whyNotChangeable(const QString &resource) const override { return Follower::whyNotChangeable(resource); }

protected:
    void indexWasRead() override
    {
        if (m_read)
            m_read();
    }
    void fileWasRead(const QString &relativePath, const QString &sha256) override
    {
        if (m_fileRead)
            m_fileRead(relativePath, sha256);
    }

private:
    friend class ServiceClient;
    QSet<QString> m_mine;
    std::function<void()> m_read;
    std::function<void(const QString &, const QString &)> m_fileRead;
    std::function<bool()> m_unsent, m_withHost;
    std::function<void(const QString &, CopyTally *)> m_writeUnsent;
};

class ServiceClient : public QObject {
    Q_OBJECT
public:
    // `link` is Ready (a LocalLink to the service, or one end of a MemLink pair); the client takes it as its child
    explicit ServiceClient(net::Link *link, QObject *parent = nullptr);
    ~ServiceClient() override;

    // the follower to give Project::open; valid for the client's life
    LiveFollower *follower() { return &m_follower; }

    struct Attached {
        bool ok = false;
        QString code; // NOT_SHARED, PROBLEM, TIMEOUT, LINK
        QString uuid, title, hostName;
        bool host = false;
        bool ready = false;
        QString text;
    };
    // Asks the service to take this folder; waits (running the event loop) at most `timeoutMs` for the answer. After it, the state
    // below is current.
    Attached attach(const QString &folder, bool keepHosting, int timeoutMs = 8000);
    bool isAttached() const { return !m_uuid.isEmpty(); }
    QString uuid() const { return m_uuid; }
    QString folder() const { return m_folder; }
    bool linkAlive() const;

    // ---- state as the service last told it
    bool isHost() const { return m_host; }
    int stateCode() const { return m_state; } // ShareState
    bool replicaReady() const { return m_ready; }
    bool readOnly() const { return m_readOnly; }
    QString readOnlyReason() const { return m_readOnlyReason; }
    int pendingCount() const { return m_pending; }
    int draftCount() const { return m_drafts; }
    // (0.111.0) titles: "kept" (deleted here or there, changed on the other side), "place" (moved to two places), "trash" (changed here, in
    // the Trash of the others)
    QJsonObject takeMet() { return std::exchange(m_met, QJsonObject()); }
    qint64 seq() const { return m_seq; }
    qint64 epoch() const { return m_epoch; }          // the hosting epoch of the project as the service knows it
    QString hostDeviceId() const { return m_hostId; }
    QString hostName() const { return m_hostName; }
    bool holds(const QString &resource) const { return m_follower.holdsLock(resource); }
    QString heldBy(const QString &resource) const { return m_held.value(resource); }
    // the lease and epoch of this device's own lock, as the service reports them (empty / 0 when not held)
    QString heldLease(const QString &resource) const { return m_tokens.value(resource).toObject().value(QStringLiteral("lease")).toString(); }
    qint64 heldEpoch(const QString &resource) const { return qint64(m_tokens.value(resource).toObject().value(QStringLiteral("epoch")).toDouble()); }
    QHash<QString, QString> heldElsewhere() const { return m_held; }
    bool unreachable(const QString &resource) const { return m_unreachable.contains(resource); }

    // ---- what the window does
    // (0.111.0) What the window's saves would write goes to the service from now on, by itself: the sets of a save at once, a file
    // that is written alone (a mind map) after a moment. stopFollowing(): not any more (before the window goes).
    void follow();
    void stopFollowing();
    // Hands over what the follower captured (follow() does it; at the end of a save it can be called by hand). Returns the number of
    // requests made; the reason for a failure is in lastError(). A request goes when the service has the one before: what the
    // service cannot take (its disk is full) is kept here in its order, joined, and tried again every few seconds.
    int sendCaptured();
    QString lastError() const { return m_error; }
    // the service could not take the last request, and it is tried again (signal `refused`; `takenAgain` when it is over)
    bool isRefused() const { return m_refused; }
    // everything captured is with the service, which keeps it on the disk: waits (running the event loop) for its answers. False
    // with the reason when something is not: the window must not close without asking.
    bool handOver(QString *why, int timeoutMs = 5000);
    // what was captured and is not with the service, in order (the sharing ended: the window writes it itself, then forgets it here)
    QList<FileChange> unsent();
    void forgetUnsent();
    // (0.111.0) while eventApplied is told: an operation of that commit which this window could not take in. It is not counted as
    // known here: else the next save would undo it for everybody.
    void notTaken(const Op &op) { m_notTaken << op; }
    // The operations that could not be taken in; once one is after all (the folder it is about came back), it counts as known.
    const OpList &missed() const { return m_missed; }
    void nowTaken(const Op &op)
    {
        m_missed.removeOne(op);
        m_indexOps << op;
    }
    // this window deletes something, and the host has not said yet whether it does
    bool isRemoving() const;
    // this window made the item and deleted it for good since, and neither has come back as a commit
    bool isMadeAndRemoved(const QString &id) const;
    // (0.111.0) files that this window hands over without having them in its project (a recovery draft that is taken over): when their
    // commit comes, takeIn() reads them like another device's
    void putFiles(const QList<QPair<QString, QByteArray>> &files);
    bool isPutHere(const QString &path) { return m_putHere.remove(path); }
    // the project file as this window knows it, without what it handed over and was not told as a commit yet
    QByteArray knownIndex();
    // the same with this window's own changes that no commit was told of yet: what its next save is compared with
    QByteArray expectedIndex();
    // some change of the project file is on its way
    bool indexOnItsWay() const;
    // the opIds of requests sent and not yet answered by a commit, rejection or draft
    QStringList inFlight() const { return m_open; }
    bool busy() const { return !m_open.isEmpty() || !m_unsent.isEmpty(); }
    void lock(const QStringList &resources);
    void unlock(const QStringList &resources);
    // 0.105.0 (item 250, Co-Op): the window's live stream of a document it holds the lock of (collab/CoOp.h)
    void sendLive(const QJsonObject &live);
    void askToEdit(const QString &resource);
    void cancelAsk(const QString &resource);
    void takeOver(const QString &resource);
    void answerEdit(const QString &resource, bool handOver, const QString &askerDevice = QString());
    void requestBackup();
    // A snapshot job of the shared project (op: take, rename, delete, rollBack) done by its host through the service; waits (running
    // the event loop) for the answer. False with *code (the host's reason code, or LINK / TIMEOUT) and *text.
    bool snapshotJob(const QJsonObject &body, QString *code, QString *text, int timeoutMs = 20000);
    void stopSharing();
    // "Transfer Hosting...": the service starts a planned hand-over to this paired device
    void transferHosting(const QString &targetDeviceId);
    void detach();
    // waits (running the event loop) until every request sent is answered (or the time is up); true when none is open
    bool flush(int timeoutMs = 5000);
    // (1.0, card N4) the service's last W_NET for this project: the network state of the status icons (Service::netJson)
    QJsonObject netState() const { return m_net; }

signals:
    void stateChanged();
    void netChanged();
    // a commit is in the folder; paths are relative. `own`: this window asked for it, so it has what the commit holds (also when the
    // host tells it again after a broken connection)
    void eventApplied(qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &ops, const QStringList &paths,
                      const QJsonObject &revs);
    void replicaReplaced();
    void liveReceived(const QJsonObject &live); // 0.105.0 (item 250): another window's or device's Co-Op stream
    void sharingEnded(); // 0.100.0 (S-F05)
    void committed(const QString &opId, qint64 seq);
    void rejected(const QString &opId, const QJsonArray &rejects);
    void draftKept(const QString &opId, const QString &reason);
    // (0.111.0) this device's changes were brought together with the others': takeMet() says what the writer has to know
    void metOthers();
    // (0.111.0) the answer to this question (collab/Questions.h) did not become a change; the question is still there
    void answerLost(const QString &question, const QString &text);
    // (0.111.0) these items were deleted (or put into the Trash) here, and the host did not do it: takeBack() (collab/TakeIn.h)
    void notRemoved(const QStringList &items);
    void problem(const QString &opId, const QString &code);
    void refused(const QString &reason); // (0.111.0) the service could not keep a change: this window still has it
    void takenAgain();
    void lockGranted(const QString &resource);
    void lockDenied(const QString &resource, const QString &holder, const QString &reason);
    void lockRevoked(const QString &resource, const QString &reason);
    void editAsked(const QString &resource, const QString &askerName, qint64 waitMs);
    void editStatus(const QString &resource, bool declined, qint64 waitMs, bool mayForce, const QString &holder);
    void serviceGone();
    void quitRequested();

protected:
    void connectNotify(const QMetaMethod &signal) override;

private:
    struct Change {
        QString id;
        WindowChange what;
        QString indexPath;
        qint64 seen = 0;
        OpList after; // see Taken
    };
    struct Taken { // by the service; its commit was not told yet
        QString opId;
        OpList ops;
        // (0.111.0) what other devices changed and this window took in since: it stands above the window's own change in its project
        OpList after;
        QHash<QString, QString> files; // what it wrote whole: the path and the SHA-256
        QStringList removed;           // the items it deletes for good
    };
    int collect();
    void sendNext();
    void onSubmitted(const QJsonObject &m);
    void onEvent(const QJsonObject &m);
    QJsonObject m_net;
    void onFrame(const net::Frame &f);
    void applyState(const QJsonObject &m);
    void sendMsg(const QJsonObject &m);
    QString nextId();

    net::Link *m_link;
    LiveFollower m_follower;
    QString m_uuid, m_folder, m_hostName, m_readOnlyReason, m_error;
    bool m_host = false, m_ready = false, m_readOnly = false;
    int m_state = 0, m_pending = 0, m_drafts = 0;
    qint64 m_seq = 0;
    qint64 m_epoch = 0;
    QString m_hostId;
    QHash<QString, QString> m_held;
    QJsonObject m_tokens, m_met;
    QSet<QString> m_unreachable;
    QStringList m_open;
    // (0.111.0) the requests not answered by the service, oldest first; m_sentId: the first of them is on its way
    QList<Change> m_unsent;
    QString m_sentId;
    bool m_refused = false;
    void tellRead();
    QJsonObject m_filesRead; // 0.114.0: path -> SHA-256, not told yet
    QTimer m_again, m_flushSoon, m_readSoon;
    // The project file this window's own is compared with: as it was read, with the operations of the commits it was told since
    // (put in when it is needed), and then with what it handed over itself. The file in the folder is no measure: it can be newer
    // than what this window has taken in, and the difference would undo what the other device changed.
    QByteArray m_index;
    bool m_indexKnown = false;
    OpList m_indexOps, m_notTaken, m_missed;
    QSet<QString> m_putHere;
    QList<Taken> m_taken;
    void keepItems(const QString &opId, const QStringList &items);
    QHash<QString, QStringList> m_earlyNotRemoved;
    QList<proto::FileOp> m_trees; // the folders of deleted items whose deletion is not saved in the project file yet
    void divided(const QString &opId, const QString &other, const OpList &ops);
    QHash<QString, std::pair<QString, OpList>> m_earlyDivided;
    // (Aside: it waits for what another device changed. This window goes on showing it, until the service says that both are together.)
    enum class Outcome { None, Commit, NoCommit, Aside };
    QHash<QString, Outcome> m_earlyResults;
    void setOutcome(const QString &opId, Outcome o);
    void forget(const QJsonArray &opIds); // (their commits are in what this window knows)
    QSet<QString> m_early; // commits and results told before the service's answer gave their operation id
    bool m_replaced = false; // the folder was made again from the host's files: this window's project is of the state before
    qint64 m_seen = 0;       // the number of the last commit message this window has taken in (the service counts them)
    qint64 m_told = 0;       // ... and of the last one that came
    void projectRead();
    QList<QJsonObject> m_waiting; // commits that came before the window listens
    QSet<QString> m_wrote; // the operations of this window whose commit has not been told yet (see onFrame, EVENT)
    QHash<QString, QJsonObject> m_answers; // by "re"
    int m_counter = 0;
    bool m_gone = false;
};

} // namespace collab
} // namespace qb
