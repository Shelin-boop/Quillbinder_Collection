#pragma once
// 0.110.0: this device's side of the writer's own translation server (Wire.h): finding a server in the network, pairing with it, and
// asking it. The Translation Helper gets it as a table of the AI engine's kind (tools/QbAi.h) whose load() connects and whose
// answer() is worked out at the server, so that everything around the model (the prompts, the text around, other words, the rules)
// stays the helper's own and is the same as with a model on this computer.
//
// Everything of the network lives in the main thread; nothing there waits. The table's functions are called from a worker thread,
// which waits for the main thread's answer and lets go when its caller cancels.
//
// Kept in <data folder>/translation-server: peers.json (the server this device is paired with; PeerStore), server.json (where it was
// reached last, its other addresses, and what it said about itself), device.json (this device's certificate; its key is in the key store under
// deviceKeyEntry()). One server at a time: pairing with another one takes its place.
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Discovery.h"
#include "core/collab/net/Pairing.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"
#include "tools/QbAi.h"

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QWaitCondition>
#include <atomic>
#include <functional>
#include <memory>

namespace qb {
namespace translation {

class ServerLink : public QObject
{
    Q_OBJECT
public:
    struct Config {
        QString dir;                                  // "": the standard one
        crypto::KeyStore *keys = nullptr;             // null: crypto::KeyStore::system()
        collab::net::DeviceIdentity *identity = nullptr;   // the checks: instead of the one kept in `dir`
        collab::mdns::UdpOptions udp;
        bool discovery = true;
        QString deviceName;                           // what the server's list calls this device
        int dialMs = 4000, searchMs = 4000;           // how long an address is tried, and how long the network is searched
        int firstMs = 1000, stepMs = 250;             // the address of the last time has this moment alone; then one more every ...
        int pingMs = 5000, silentMs = 20000;          // while an answer is awaited
        int pauseMs = 1000, quickMs = 3000;           // after a pause: a server that says nothing for so long is looked for again
        int idleMs = 120000;                          // a connection without questions is closed after this
    };
    explicit ServerLink(const Config &config, QObject *parent = nullptr);
    ~ServerLink() override;
    // the program's own (main thread; made at the first call)
    static ServerLink &instance();
    static void shutdownInstance();                   // closeForExit() of the program's own, when there is one
    static QString deviceKeyEntry();                  // "Translation server device key"
    void setDeviceName(const QString &name) { m_cfg.deviceName = name; }

    // ---- the server this device is paired with (from any thread)
    struct Info {
        QString name;                                 // empty: none
        QString host;
        quint16 port = 0;
        QStringList others;                           // its other addresses ("100.80.0.20:50574"): in a VPN it has another one than at home
        QString model, prompt;                        // what it said last ("Hy-MT3 7B (Tencent)", "hy-mt")
        bool isSet() const { return !name.isEmpty(); }
    };
    Info info() const;
    bool isConnected() const { return m_link && m_link->state() == collab::net::Link::State::Ready; }

    // ---- finding and pairing (main thread)
    struct Found {
        QString id;                                   // the one it has for devices that do not know it yet
        QString host;
        quint16 port = 0;
    };
    // looks for the servers of the network, until stopSearch()
    void startSearch();
    void stopSearch();
    QList<Found> found() const;
    // Connects with the server at this address. The paired one, at a new address, is recognized by its key and asks nothing; at
    // another one the writer is asked whether this device may use it: pairingWaits(). pairingFinished() follows in both cases.
    void pair(const QString &host, quint16 port);
    void cancelPairing();
    bool isPairing() const { return !m_pairLink.isNull(); }
    // this device forgets its server (the server's own list keeps the device until it is removed there)
    bool forget(QString *error = nullptr);
    // connects now and tells whether it works: checked(ok, a sentence for the writer)
    void check();

    // ---- asking (from a worker thread; also from the main thread while nothing has to be waited for)
    const qbai_api *table() const;
    void closeForExit();                              // the program ends: every waiting question comes back at once

    // the writer's sentence for a code (a TS_FAIL, a link's close code, a pairing's reason)
    static QString sentence(const QString &code, const QString &serverName);

signals:
    void infoChanged();                               // another server, or it told something new
    void foundChanged();
    void pairingWaits(const QString &serverName);     // the question stands on the server's screen
    void pairingFinished(bool paired, const QString &reason);
    void checked(bool ok, const QString &text);
    void connectedChanged();

public:
    // one question and its answer, shared by the thread that waits and the main thread
    struct Ask {
        quint64 n = 0;
        QJsonObject message;                          // the TS_ASK; empty: only the connection is wanted
        QMutex mutex;
        QWaitCondition ready;
        bool done = false;
        int status = QBAI_ERROR;
        QStringList answers;
        QString error;
        // (the main thread's alone)
        bool sent = false;
        int lost = 0;                                 // how often the connection broke while it was out
        std::function<void()> then;                   // called once it is done
        void finish(int withStatus, const QStringList &withAnswers, const QString &withError);
    };

private:
    friend struct TableCalls;                         // the functions of table()
    void submit(const std::shared_ptr<Ask> &ask);     // main thread
    void drop(quint64 n);
    void connectNow();
    void dial(const QString &host, quint16 port);
    void onReady(collab::net::TlsLink *link);
    void onFrame(const collab::net::Frame &frame);
    void onLost(const QString &code);
    void dialNext();
    void dialFailed(const QString &code);
    void endDialing();
    void askToPair();
    void lookThroughFound();
    void giveUp(const QString &code);                 // every waiting question comes back with this code
    void flush();
    void endPairing();
    void settle();                                    // the timers after a change of what is awaited
    bool ensureIdentity(QString *error);
    collab::net::PeerRecord record() const;
    void readServer();
    void writeServer(const Info &info);
    void setInfo(const Info &info);
    collab::Discovery *discovery();
    void releaseDiscovery();
    QString dir() const;

    Config m_cfg;
    std::unique_ptr<collab::net::DeviceIdentity> m_ownId;
    collab::net::DeviceIdentity *m_id = nullptr;
    std::unique_ptr<collab::net::PeerStore> m_peers;
    std::unique_ptr<collab::Discovery> m_discovery;
    bool m_searching = false;                         // for the pairing window
    bool m_locating = false;                          // for the paired server, whose address has changed
    QPointer<collab::net::TlsLink> m_link, m_pairLink;
    QList<QPointer<collab::net::TlsLink>> m_dialing;  // the addresses that are being tried; the first that answers is taken
    QStringList m_queue, m_tried;                     // "host:port": still to be tried, and tried already
    bool m_connecting = false;
    QPointer<collab::net::PairingSession> m_pairing;
    QString m_pairHost;
    quint16 m_pairPort = 0;
    QHash<quint64, std::shared_ptr<Ask>> m_asks;      // waiting for the connection or for the server
    std::atomic<quint64> m_next{1};
    bool m_greeted = false;                           // the server has told its state on this connection
    QString m_state, m_refusal;
    QTimer m_stepTimer, m_searchTimer, m_pingTimer, m_quickTimer, m_idleTimer;
    qint64 m_lastHeard = 0;
    std::atomic_bool m_closed{false};
    mutable QMutex m_infoMutex;
    Info m_info;
};

} // namespace translation
} // namespace qb
