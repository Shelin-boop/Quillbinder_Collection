#pragma once
// The program ends on the device that hosts, and a Quillbinder server (nas-server/) is connected: the server takes the hosting over before (0.115.0). Until then the
// hosting just stopped, the writer was asked about it first, and the other devices voted for a new host after half a minute, where enough of them were there.
//
// It is the planned hand-over of Handover.h, nothing else: until the server has said that it hosts, this device does; when it does not come about, everything is as
// it was. A device that is no server is never chosen: a tablet is put away the next moment.
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace qb {
namespace collab {

class Service;

class HandToServer : public QObject
{
    Q_OBJECT
public:
    explicit HandToServer(Service *service, QObject *parent = nullptr);
    ~HandToServer() override;

    // the server that could host this project of ours at once: connected, allowed to host, its copy complete ("" = none); `name`: as the writer knows it.
    // With `complete` false also one that has not said (yet) that its copy is complete: it was connected a moment ago, or is comparing
    static QString serverFor(const Service &service, const QString &uuid, QString *name = nullptr, bool complete = true);
    // the projects that this device hosts and that have a server connected, or that are just being handed over (by this device itself: Authority::checkHandback)
    static QStringList projects(const Service &service);

    // begins with these projects; `finished` comes in any case, also when there is nothing to do (one turn later)
    void start(const QStringList &uuids);
    // gives up: what is not decided yet stays with this device
    void stop();
    bool isRunning() const { return m_running; }
    // those that another device hosts now, and those that stayed here
    QStringList handed() const { return m_handed; }
    QStringList left() const { return m_left; }
    // the server that is waited for, as the writer knows it
    QString serverName() const { return m_name; }

    // how long all of it may take
    void setPatience(qint64 ms) { m_patienceMs = ms; }

signals:
    void finished();

private:
    void tick();
    void end();
    QPointer<Service> m_svc;
    QStringList m_left, m_handed;
    QHash<QString, qint64> m_tried; // project -> when its server was asked last (ms since the begin)
    QString m_name;
    QTimer m_timer;
    QElapsedTimer m_since;
    qint64 m_patienceMs = 20000;
    bool m_running = false;
};

} // namespace collab
} // namespace qb
