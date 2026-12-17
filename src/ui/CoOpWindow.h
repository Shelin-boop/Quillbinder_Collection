#pragma once
// 0.105.0 (item 250): Co-Op in one window of a shared project (collab/CoOp.h has the rules and the arithmetic). LiveSyncGlue owns it.
//
//  - The writer: a document whose lock this window holds sends its changes as a live stream (at most every 80 ms; a full copy of the
//    text first and every 2 s while it types). 5 s after the last change the window gives the token up: it sends a last full copy,
//    saves, waits until the service has no change in flight (the host has the text), and only then gives the lock up.
//  - The watcher: the stream of another window or device goes into the document (DocumentStore::applyLive: no change of this
//    window), the writer's cursor blinks with its name beside it, new text is tinted in the writer's color for 5 s, and the view
//    follows the writer (Live Sync > Follow the Writer). A commit of a document that is written live is read once the writing has
//    stopped (the stream is newer than the commit); a document that fell out of step reads it at once.
//
// The settings (each device its own): livesync/coopColor (#rrggbb; empty: the standard color of the device) and livesync/coopFollow.
#include "core/collab/CoOp.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class QTextDocument;

namespace qb {
class Project;
namespace collab {
class ServiceClient;
}

class CoOpWindow : public QObject
{
    Q_OBJECT
public:
    CoOpWindow(collab::ServiceClient *client, Project *project, QObject *parent = nullptr);
    ~CoOpWindow() override;

    QString windowId() const { return m_windowId; }
    // the lock of a document was granted to this window: its changes are followed from now on (before the editor types)
    void lockGranted(const QString &docId);
    // a commit of another device changed the document's files: true when its reading waits until the live writing stops (the
    // window must not read it now); false: read it now (then readAgain() is called)
    bool deferReload(const QString &docId);
    void readAgain(const QString &docId); // the document was read from its file: the stream must bring it in step anew
    // a live message from the service
    void take(const QJsonObject &live);
    // no more stream (the project goes): the marks go
    void stop();

signals:
    // a document whose reading waited for the live writing to stop is to be read now (the glue reads it as it reads a commit)
    void reloadNow(const QString &docId);

public:
    static QString colorSetting();   // livesync/coopColor
    static bool followSetting();      // livesync/coopFollow (true at first)
    static void setFollowSetting(bool on);

    // what the checks look at
    bool writes(const QString &docId) const { return m_writers.contains(docId); }
    bool releasing(const QString &docId) const { return m_releasing.contains(docId); }
    bool watchedInStep(const QString &docId) const { return m_watched.contains(docId) && m_watched.value(docId).reader.inStep(); }
    // 0.106.2: ms since the other writer of the document last changed its text or moved its cursor, as seen here; -1: never
    qint64 sinceMoved(const QString &docId) const;
    int sentCount() const { return m_sent; }
    int appliedCount() const { return m_applied; }

private:
    struct WriterDoc {
        collab::coop::Writer writer;
        bool started = false;
        qint64 granted = 0, lastChange = 0, lastFull = 0;
        qint64 retryAt = 0; // a save that failed: the token stays, and the release is tried again then
        bool editsSinceFull = false;
    };
    struct Tint {
        int start = 0, length = 0;
        qint64 born = 0;
    };
    struct WatchedDoc {
        collab::coop::Reader reader;
        QString writerKey; // device / window of the writer
        QString name;
        QColor color;
        int cursor = -1;
        qint64 lastAt = 0;
        qint64 movedAt = 0; // 0.106.2 (item 263): the writer's last typing or cursor move (the name plate goes 2 s after it)
        bool moved = false; // (movedAt is set: the window's clock may still read 0 then)
        QList<Tint> tints;
        bool marked = false;
    };
    void hook(const QString &docId);
    void changed(const QString &docId, int pos, int removed, int added);
    void sendPending(const QString &only = QString(), bool full = false);
    void tick();
    void startRelease(const QString &docId);
    void updateMarks(const QString &docId, WatchedDoc &w, qint64 now);
    qint64 now() const { return m_clock.elapsed(); }

    collab::ServiceClient *m_client;
    QPointer<Project> m_project;
    QString m_windowId;
    QElapsedTimer m_clock;
    QTimer m_send, m_tick;
    QHash<QString, WriterDoc> m_writers;
    QHash<QString, QPointer<QTextDocument>> m_hooked;
    QHash<QString, qint64> m_releasing; // documents whose token goes once the service has nothing in flight (since when)
    QHash<QString, WatchedDoc> m_watched;
    QSet<QString> m_deferred;            // commits read once the live writing stops
    int m_sent = 0, m_applied = 0;
};

} // namespace qb
