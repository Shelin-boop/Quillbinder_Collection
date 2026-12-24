#pragma once
// The server without its window: it listens for the writer's devices (Live Sync's encrypted link, core/collab/net), pairs new ones by
// the six digits, takes their questions in turn and sends the answers back (core/translation/Wire.h). Everything lives in the main
// thread and nothing waits; the model works in the Worker's thread.
//
// Kept in the server's data folder: peers.json (the paired devices), device.json (the certificate), and the server's key in the key
// store. What the devices ask and what the model answers is written nowhere, and nothing of it is in a message or a log.
#include "Worker.h"

#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Discovery.h"
#include "core/collab/net/Pairing.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>

namespace qbts {

class ServerCore : public QObject
{
    Q_OBJECT
public:
    struct Config {
        QString dir;                                        // the server's data folder
        qb::crypto::KeyStore *keys = nullptr;               // where the server's key is kept
        qb::collab::net::DeviceIdentity *identity = nullptr;    // the checks: this one instead
        QHostAddress address = QHostAddress(QHostAddress::AnyIPv4);
        quint16 port = 0;                                   // 0: a free one (the checks)
        bool discovery = true;
        qb::collab::mdns::UdpOptions udp;
        QString name;                                       // what the devices show
        std::function<bool(const QHostAddress &)> allowed;  // whose connections are taken (unset: the local network's)
    };
    ServerCore(const Config &config, Worker *worker, QObject *parent = nullptr);
    ~ServerCore() override;
    static QString keyEntry();                              // "Quillbinder Translation Server key"

    bool turnOn(QString *error = nullptr);
    void turnOff();
    bool isOn() const { return m_server != nullptr; }
    quint16 port() const;
    void setPort(quint16 port);                             // takes effect with the next turnOn()
    QString name() const { return m_cfg.name; }
    void setName(const QString &name);

    struct Device {
        QByteArray pin;
        QString name;
        bool connected = false;
        qint64 lastSeen = 0;                                // ms since 1970; 0: not since the server's start
    };
    QList<Device> devices() const;
    // its connection ends at once, and it can connect again only after a new pairing
    bool removeDevice(const QByteArray &pin, QString *error = nullptr);

    // the pairing window: open for two minutes; pairingCode() comes when a device has connected, then confirm()
    bool openPairing(QString *error = nullptr);
    void closePairing();
    bool isPairingOpen();
    qint64 pairingRemainingMs();
    void confirm(bool match);

    // the device whose question the model works on now (empty: none), and how many wait
    QString workingFor() const { return m_workingFor; }
    bool isWorking() const { return m_running.key != 0; }
    int waiting() const;
    quint64 answeredCount() const { return m_answered; }

signals:
    void changed();                                         // on or off, a device came or went, work began or ended
    void devicesChanged();
    void pairingCode(const QString &code, const QString &deviceName);
    void pairingFinished(bool paired, const QString &reason);
    void pairingWindowChanged();

private:
    using TlsLink = qb::collab::net::TlsLink;
    struct Client {
        QPointer<TlsLink> link;
        QByteArray pin;
        QString name;
        struct Waiting {
            qint64 n = 0;                                   // the device's number of the question
            Question question;
        };
        QList<Waiting> waiting;
    };
    void onLink(TlsLink *link);
    void startPairing(TlsLink *link);
    void onFrame(TlsLink *link, const qb::collab::net::Frame &frame);
    void onAsk(Client &c, const QJsonObject &o);
    void next();
    void onAnswered(quint64 key, const QStringList &answers, const QString &code);
    void tellState(TlsLink *link);
    void tellAll();
    void announce();
    bool ensureIdentity(QString *error);
    Client *clientOf(const TlsLink *link);
    QString deviceName(const QByteArray &pin) const;

    Config m_cfg;
    Worker *m_worker;
    std::unique_ptr<qb::collab::net::DeviceIdentity> m_ownId;
    qb::collab::net::DeviceIdentity *m_id = nullptr;
    std::unique_ptr<qb::collab::net::PeerStore> m_peers;
    std::unique_ptr<qb::collab::net::TlsServer> m_server;
    std::unique_ptr<qb::collab::Discovery> m_discovery;
    qb::collab::net::PairingWindow m_window;
    QPointer<qb::collab::net::PairingSession> m_pairing;
    QString m_pairId, m_announcedKey;
    QTimer m_hourly;                                        // the ids that the devices know change every hour
    QList<Client> m_clients;                                // the paired devices that are connected, in the order of their turns
    QHash<QByteArray, qint64> m_seen;
    struct Running {
        quint64 key = 0;                                    // 0: nothing is being worked on
        QPointer<TlsLink> link;
        qint64 n = 0;
        std::shared_ptr<std::atomic_bool> stop;
    } m_running;
    QString m_workingFor;
    quint64 m_nextKey = 1, m_answered = 0;
};

} // namespace qbts
