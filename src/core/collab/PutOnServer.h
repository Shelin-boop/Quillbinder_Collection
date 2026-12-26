#pragma once
// "Put on the Server" (0.111.0): gives the open project to a Quillbinder server (nas-server/), a device that runs all the time. It is
// one step for the writer and several for Live Sync, all through the public functions of the Service:
//   1. the project is shared, when it is not yet;
//   2. the server gets the Editor role and stands first in the order of the devices that may host;
//   3. the server is called (a question for its list of projects): it looks what it was given and joins by itself;
//   4. once its copy is complete, hosting is handed over to it.
// What is reached stays when the program is closed on the way: the server goes on copying whenever this device can be reached, and as
// the first in the order it gets the hosting by itself a minute after its copy is complete (Authority::checkHandback).
//
// An encrypted project is not given to a server: whoever hosts a project reads and writes its project file and documents, and the server
// has no key (and shall have none: it would open the project to everyone who reaches the server's disk).
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

namespace qb {
namespace collab {

class Service;
namespace net {
class PeerStore;
struct PeerRecord;
}

class PutOnServer : public QObject
{
    Q_OBJECT
public:
    explicit PutOnServer(Service *service, QObject *parent = nullptr);
    ~PutOnServer() override;

    // the paired devices that are servers
    static QList<net::PeerRecord> servers(const net::PeerStore &peers);

    enum class Refusal {
        None,
        NotRunning,  // Live Sync does not run
        NoServer,    // that device is not paired, or is no server
        NotOwnFormat, // a project in another program's format
        Encrypted,
        NotHost,     // another device hosts the project: the command belongs there
        OnServer     // that server hosts it already
    };
    static Refusal refusal(const Service &service, const QString &folder, const QString &serverId);
    // a sentence for the writer ("" for None)
    static QString refusalText(Refusal r);

    enum class Step { Calling, Copying, HandingOver };
    // false with *why (a sentence) when it cannot begin; then nothing was changed, except that the project may be shared now
    bool start(const QString &folder, const QString &serverId, QString *why = nullptr);
    bool isRunning() const { return m_running; }
    QString uuid() const { return m_uuid; }
    // stops watching; what was set up stays (see above)
    void stopWatching();

    // how long the server may take to come for the project (the tests: shorter)
    void setCallMs(qint64 ms) { m_callMs = ms; }

signals:
    void progress(qb::collab::PutOnServer::Step step);
    // ok: the server hosts the project. Else a code: NO_ANSWER (the server did not come within the time; it may still), ENDED (the
    // project is no longer shared here), STOPPED (Live Sync ended)
    void finished(bool ok, const QString &code);

private:
    void tick();
    void end(bool ok, const QString &code);
    void tell(Step s);
    QPointer<Service> m_svc;
    QString m_uuid, m_server;
    QTimer m_timer;
    QElapsedTimer m_away;       // since when the server is not connected for the project
    qint64 m_callMs = 60000;
    int m_ticks = 0;
    bool m_running = false, m_told = false;
    Step m_step = Step::Calling;
};

} // namespace collab
} // namespace qb
