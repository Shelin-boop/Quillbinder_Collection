#pragma once
// Live Sync, a device meets its host again (0.111.0). While a device is not connected it works with a HostSession of its own on its copy
// of the project (HostSession::Options::solo). When the host is there again, this class brings both states together, step by step, while
// the writer goes on writing here:
//   the host's list of files, its project file and its versions are compared with those here (Reconcile.h),
//   what is new here goes to the host as commits that name their versions, what was changed on both sides becomes a question,
//   then the host's files that differ from those here are fetched.
// It is finished when nothing is left to send and every content is here: the copy can become the host's state in one step (which the
// owner, ClientSession, does). Any interruption loses nothing: the next meeting begins with a new comparison.
#include "core/collab/Blobs.h"
#include "core/collab/Clock.h"
#include "core/collab/Manifest.h"
#include "core/collab/Reconcile.h"
#include "core/collab/Versions.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <functional>

namespace qb {
namespace collab {

class HostSession;

class Meeting : public QObject {
    Q_OBJECT
public:
    struct Config {
        HostSession *own = nullptr;   // what this device works with by itself
        QString uuid, deviceId;
        Clock *clock = nullptr;
        BlobStore *store = nullptr;   // the contents on their way
        std::function<void(const QJsonObject &)> send;
        std::function<bool(const QStringList &hashes)> upload; // contents of the store to the host; `sent()` is called when all are on their way
        std::function<QString(const QString &hash)> fetch; // the id of the request
        std::function<QString(const QString &deviceId)> nameOf;
        // asked when both sides have something new for the other one, before the first change: true when the copy that is made first (a
        // backup) is finished, or there can be none
        std::function<bool()> backupMade;
    };
    explicit Meeting(const Config &config, QObject *parent = nullptr);

    // the host's list, whole, with its versions and its own counter
    void begin(const Manifest &there, const VersionMap &versions, const VersionSite &hostSite);
    // a commit of the host (this device's own ones, too); false: one is missing in between, the list is needed again
    bool event(const QJsonObject &m);
    void result(const QJsonObject &m);
    void received(const QString &hash);
    void failedToFetch(const QString &hash, const QString &code);
    void sent();
    bool requestIsOut() const { return m_requestSent; }
    // the documents that other devices are writing in
    void setOthersWriting(const QSet<QString> &docs);
    void tick();
    void stop(); // nothing comes from it any more (its own session may go before it)
    // looks what is to do next (also when something changed here)
    void step();

    bool isDone() const { return m_done; }
    bool isCurrent() const; // (nothing was changed here since)
    const Manifest &there() const { return m_there; }
    const VersionMap &versions() const { return m_versions; }
    // what the copy here has to do to become the host's state (every content is in the store)
    const ManifestDiff &difference() const { return m_difference; }
    // for the status: what is still to send, and whether it waits for a document that is being written in elsewhere
    int left() const { return int(m_queue.size()); }
    bool isWaiting() const { return m_waits; }
    bool reads(const QString &path, QByteArray *out) const; // a content of the host that is here

signals:
    void finished();
    void needsList();
    void failed(const QString &code, const QString &why);
    // the host took a request with these questions and these things worth telling
    void told(const QList<qb::collab::Conflict> &conflicts, const QList<qb::collab::ReconcilePlan::Note> &notes);

private:
    ReconcileInput input();
    bool want(const QStringList &paths); // fetches the host's contents of these paths; true when all of them are here
    bool plan();
    void sendNext();
    void sendRequest();
    void later(qint64 ms) { m_retryAt = m_cfg.clock->now() + ms; }
    void again();

    Config m_cfg;
    bool m_begun = false, m_done = false, m_waits = false, m_inStep = false;
    Manifest m_there;
    VersionMap m_versions;
    VersionSite m_hostSite;
    QString m_indexPath;
    QSet<QString> m_fetching;
    QHash<QString, int> m_failures;
    ManifestDiff m_difference;
    // the plan
    QList<ReconcilePlan::Request> m_queue;
    QHash<QString, QByteArray> m_contents;
    QList<Conflict> m_conflicts;
    QList<ReconcilePlan::Note> m_notes;
    qint64 m_plannedFor = -1;   // the number of the own session when the plan was made
    qint64 m_plannedThere = -1; // ... and of the host
    QJsonObject m_request;      // on its way
    bool m_requestSent = false;
    qint64 m_ownSeq = 0;        // the host's number of this device's last commit there: the list is right from there on
    int m_refusals = 0;
    int m_rounds = 0;           // plans with something to send, one after the other, while nothing was changed here ...
    qint64 m_roundsAt = -1;     // ... since this number of the own session
    qint64 m_retryAt = 0;
    QHash<QString, qint64> m_writing; // a document that another device writes in -> since when (0: not any more)
    QSet<QString> m_yield;
    QHash<QString, VersionSite> m_unlike; // the same version and another content: nobody can say why, so the writer is asked (once: this device's count then)
};

} // namespace collab
} // namespace qb
