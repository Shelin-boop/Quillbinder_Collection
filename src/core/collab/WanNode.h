#pragma once
// 1.0 (card N3, item 164): the service's side of Live Sync over the internet. The writer switches it on (WAN; off by
// default, and off again after a restart unless "keep WAN on after a restart" is set); only then is libqbwan loaded and a
// WanNode made (core/WanEngine.h; with WAN off no module, no thread, no socket of it exist).
//
// The sync server (item 165) only finds and connects: a device is online at it with its endpoint; another device dials it by
// its endpoint id through the server, and iroh finds the direct path. Live Sync's link runs only over a direct path
// (net/IrohLink.h). Which server: the program's setting (a host name or IP address), or a project's own where one is set.
// Its secret is the key of a user's login (0.115.0: wanLoginKey, from the user name and the password the writer types), or it
// comes, with the server's key fingerprint (pin), from the server code the install script prints, pasted once:
//     qbserver1~<host>~<fingerprint or ->~<secret>
// The node keeps one endpoint per server, all with the device's one internet key (one endpoint id), and hands every
// connection that came in and found its direct path to the listener (TlsServer::adopt).
#include "core/collab/net/IrohLink.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

namespace qb {
namespace collab {

struct WanServer {
    QString host;     // a host name or an IP address (IPv6 without brackets); "" = none set
    QString pin;      // the SHA-256 of the certificate's public key, 64 hex digits; "" = the ordinary roots (a domain)
    QString secret;   // what the server lets this device in by: a login's key or a server code's secret; "" = none
    int quicPort = 0; // 0: the default (7842)
    int port = 0;     // the relay's HTTPS port: 0 = 443 (a server's ports are fixed; another one only for a test relay)
    bool isSet() const { return !host.isEmpty(); }
    // "https://<host>" (IPv6 in brackets; ":<port>" for a port other than 443)
    QString relayUrl() const;
    // what tells two servers apart (host and pin)
    QString key() const { return host.toLower() + QLatin1Char('|') + QString::number(port) + QLatin1Char('|') + pin.toLower(); }
    bool operator==(const WanServer &o) const
    {
        return host == o.host && pin == o.pin && secret == o.secret && quicPort == o.quicPort && port == o.port;
    }
};

// the address of the project's public server. The program offers it nowhere by itself (0.115.0); the settings of a device that had
// chosen it before are read as this address
QString officialServerHost();
// 0.115.0: a server's login. The user name as the server keeps it (small letters, no white space around it), "" when it cannot be one
QString cleanLoginName(const QString &text);
// The key of a login, which the server compares: PBKDF2 (HMAC-SHA-256, 600000 rounds, a salt made from the name), 64 hex digits; ""
// without a name or a password. It takes about a second (several on a tablet): not on the interface's thread. The server's
// install script works out the same key (login_key in packaging/server/install-relay.sh): change both or none.
QString wanLoginKey(const QString &name, const QString &password);
// A server code (qbserver1~<host>~<fingerprint or ->~<secret, or - for a public server>) as the install script prints it; false with a sentence for the
// writer when it is not one
bool parseServerCode(const QString &code, WanServer *out, QString *why = nullptr);
// a host as the writer typed it ("example.org", "203.0.113.5", "[2001:db8::1]", "https://example.org/"): the plain host, or ""
QString cleanServerHost(const QString &text);

// "iroh:<64 hex digits>" (how an endpoint stands among a device's addresses), and back ("" when it is not one)
QString wanAddress(const QString &endpointId);
QString endpointOfAddress(const QString &address);
bool isWanAddress(const QString &address);

class WanNode : public QObject {
    Q_OBJECT
public:
    // `key`: the device's internet key (32 bytes); `testFlags`: QBWAN_TEST_* of the suites
    WanNode(const QByteArray &key, int testFlags, QObject *parent = nullptr);
    ~WanNode() override;

    // the endpoint id of this device (64 hex digits)
    QString id() const { return m_id; }
    // the endpoint at `server`, made at the first call (loads the library); nullptr with the reason
    wan::Endpoint *endpoint(const WanServer &server, QString *error = nullptr);
    // only these servers keep their endpoints (the others are closed)
    void keepOnly(const QList<WanServer> &servers);
    // the endpoint at `server` when it was made, else nullptr
    wan::Endpoint *made(const WanServer &server) const { return m_eps.value(server.key()); }
    QList<wan::Endpoint *> endpoints() const;
    // a stream to `peerId` through `server`; nullptr with the reason when the endpoint cannot be made
    net::IrohStream *dial(const WanServer &server, const QString &peerId, QObject *parent, QString *error = nullptr);

signals:
    // a connection that came in has its direct path: the listener takes it (the node lets go of it)
    void incoming(qb::collab::net::IrohStream *stream);
    // a connection that came in found no direct path (it is closed; no project data passed)
    void incomingWithoutDirectPath(const QString &peerId);
    // an endpoint's state at its server changed
    void relayChanged();

private:
    QByteArray m_key;
    int m_flags = 0;
    QString m_id;
    QHash<QString, wan::Endpoint *> m_eps; // by WanServer::key()
    QHash<QString, WanServer> m_servers;
};

} // namespace collab
} // namespace qb
