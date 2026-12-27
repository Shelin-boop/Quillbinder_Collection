#pragma once
// Live Sync in a window (0.99.0): what MainWindow does when its project is shared (section 4 of the design). The window opens
// the folder as a follower of its program's service: the service holds the sessions and writes the shared files; the window
// captures what its saves would write, hands it to the service, applies what the service says arrived (a remote commit into
// the open documents without overwriting unsaved text), takes the document's lock at the first key and gives it up when the
// document is no longer shown.
#include "core/Project.h"
#include "core/Snapshots.h"
#include "core/collab/ServiceClient.h"

#include <QObject>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <memory>

namespace qb {
namespace livesync {
class LiveSyncControl;
}
class MainWindow;
class Project;
class CoOpWindow;
namespace collab {
class Service;
}

namespace ui {
// Where a window finds its service. A program with Live Sync on a desktop reaches the service process through its local
// socket (started when needed); Android and the tests give the service they run in their own process.
void setInProcessLiveSyncService(collab::Service *service);
collab::Service *inProcessLiveSyncService();
// the program's own control of Live Sync (made at the first call; a service of its own that starts when Live Sync is on and is used)
livesync::LiveSyncControl *programLiveSyncControl();
// Live Sync's folder as this program uses it (the in-process service's, else the program's own)
QString liveSyncDir();
// "Keep hosting when the last window is closed" (File > Options > Live Sync): the windows tell it to the service when they attach
void setLiveSyncKeepHosting(bool on);
bool liveSyncKeepHosting();
} // namespace ui

class LiveSyncGlue : public QObject {
    Q_OBJECT
public:
    // `client` is attached (the project's folder is taken by the service); it becomes this object's child
    LiveSyncGlue(MainWindow *window, collab::ServiceClient *client);
    ~LiveSyncGlue() override;

    collab::ServiceClient *client() const { return m_client; }
    // after the window has adopted the project: the capture, the events, the lock gate
    void begin(Project *project);
    // before the project goes: pending changes sent, locks given up, the gate removed
    void end();
    // (0.111.0) everything saved is with the service, which keeps it on the disk; false with the reason: the project must not close
    // without a question
    bool handOver(QString *why, int timeoutMs = 5000) { return m_ended || (m_sharingOver ? keepAsOwn(why) : m_client->handOver(why, timeoutMs)); }

    // for the status of a window: the reasons a document may not be changed here
    QString whyReadOnly() const;
    // takes the explicit lock of a document and waits (running the event loop) for the answer; false with the reason
    bool lockAndWait(const QString &docId, QString *why, int timeoutMs = 6000);
    // 0.105.0 (item 250): Co-Op in this window (null before begin())
    CoOpWindow *coOp() const { return m_coop; }

private:
    void onEvent(qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &ops, const QStringList &paths);
    void onState();
    void onLockResult(const QString &resource, bool granted, const QString &text);
    static QString refusalText(const QString &holder, const QString &reason);
    // how long ago another writer moved in the document, or took it over, ms; -1: neither was seen (0.110.0)
    qint64 sinceOther(const QString &docId) const;
    void releaseUnused();
    // the sharing ended: what is not in the folder yet is written into it, and the window saves by itself from then on
    bool keepAsOwn(QString *why);
    QString titleOf(const QString &id) const;

    MainWindow *m_window;
    collab::ServiceClient *m_client;
    QPointer<Project> m_project;
    QTimer m_release;
    QSet<QString> m_wanted; // documents whose lock was asked for by the editor
    QHash<QString, qint64> m_askingSince; // 0.106.2: since when a refused lock is asked for again while the editor holds keys
    QHash<QString, qint64> m_takenAt;     // 0.110.0: when another device took a document over from this window (until its lock is back)
    bool m_ended = false;
    bool m_sharingOver = false; // the sharing ended, and the last changes could not be written into the folder yet
    int m_lastState = -1;
    bool m_refusedNote = false; // the note that changes are not saved is shown
    bool m_offlineNote = false; // the "Not connected" note is shown (it has no time limit)
    CoOpWindow *m_coop = nullptr;                    // 0.105.0 (item 250)
    void readLive(const QString &docId);             // a document written live is read from its commit (once the writing stopped)
    std::unique_ptr<snapshots::RemoteJobs> m_jobs; // the snapshot jobs of this window's project: done by the host through the service
    QString m_jobsFolder;
};

} // namespace qb
