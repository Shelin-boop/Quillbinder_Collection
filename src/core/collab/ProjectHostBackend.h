#pragma once
// Live Sync, the host's Project (0.99.0): a HostBackend that keeps the authoritative, headless Project of the hosted folder.
// When the host applies a commit it writes the files and the project file as the commit says (HostSession); this class then
// takes the new state into its Project (the operations through the binder model, the changed documents read again), lets the
// Project's own code recompute what depends on it (word and character counts, modified times, the list of documents with
// their titles, written to the project file and contents-by-title.txt), and the host sends the results to every replica as
// files like any others. What the Project changes by itself (the first opening of a day starts a new writing session, counts found
// different at the opening) is written and told to the replicas in the same way. The Project is never changed by anyone else: the windows of the host's device are followers of the
// service, like every other device's.
#include "core/collab/HostSession.h"

#include <QElapsedTimer>
#include <QString>
#include <QTimer>

#include <memory>

class QThread;
namespace qb {
class Project;
namespace collab {

class ProjectHostBackend : public HostBackend {
public:
    explicit ProjectHostBackend(const QString &folder);
    ~ProjectHostBackend() override;
    // opens the Project (false with a reason when it cannot be read)
    bool open(QString *error = nullptr);
    Project *project() const { return m_project.get(); }

    QStringList derivedPaths() const override;
    bool afterCommit(const OpList &ops, const QStringList &putPaths, const QStringList &removedPaths, QString *error) override;
    // 0.100.0 (item 132): an encrypted project's file is sealed whole (about 0.2 s at 1,000 documents), so a commit of texts alone
    // keeps the new counts in memory (Project::stageIndexCounts) and the file is written later, in one piece: `idleMs` after the
    // last such commit, at the latest `maxMs` after the first, sealed on a thread of its own and then published as a commit of the
    // project file alone. A full save (binder commit), a reopen, the session's stop and this object's end write or drop it first.
    bool flushPending(bool publish, QString *error) override;
    bool settle(QString *error) override;
    void hold(bool on) override;
    void sameContentWritten(const QStringList &paths) override;
    // both in ms; the tests shorten them (the defaults, 2000 and 10000, also from QB_LS_COUNTS_IDLE_MS and QB_LS_COUNTS_MAX_MS)
    void setCountsDelays(int idleMs, int maxMs);
    bool hasPendingCounts() const;
    // the time (microseconds) the window's thread spent on each write of held-back counts (placing the file and telling the replicas)
    QList<qint64> derivedWriteMicros() const { return m_derivedUs; }

private:
    struct SealJob;
    void armCountsTimer(bool backOff = false);
    void startSeal();
    void finishSeal(bool publish);
    bool saveByItself();
    QString m_folder;
    std::unique_ptr<Project> m_project;
    QTimer m_countsTimer;
    QTimer m_saveAgain; // a save of the Project's own changes that failed or could not be told yet
    QElapsedTimer m_pendingSince;
    int m_idleMs = 2000, m_maxMs = 10000;
    QList<qint64> m_derivedUs;
    std::shared_ptr<SealJob> m_job;
    std::unique_ptr<QThread> m_thread;
};

} // namespace collab
} // namespace qb
