#pragma once
// The real network link of Live Sync (0.99.0): TLS 1.3 (Botan, linked statically) over a QTcpSocket, with the frames of
// Frames.h inside. One thread, nothing blocks. 1.0 (card N3): over any byte stream (ByteStream.h): a TCP socket in the local
// network, or the stream of an iroh connection over the internet (IrohLink.h); the TLS, the proofs and the frames are the same.
//
// 0.100.0 (LIVESYNC-5): the TLS handshake shows a throwaway key and certificate made for this one connection on both sides,
// so what a stranger sees of a device is different every time and says nothing about it. The device's own key is shown
// only inside the encrypted channel and only to a peer that has shown that it belongs there:
//   1. the client sends {"t":"KNOCK","m":[...]}: a message authentication code over the channel binding (the TLS exporter,
//      different for every connection) for each secret it shares with the server it means (the secret of a pairing, or the
//      one made from the server's pin); or {"t":"KNOCK","pair":true} to ask for pairing. The server answers a knock that no
//      secret fits (or "pair" while its window is closed) with {"t":"ERROR","code":"NOT_PAIRED"} and closes.
//   2. the server sends {"t":"ID","k":<public key>,"s":<signature>}: its device key signs the label and the channel binding.
//   3. the client checks it against its policy, and sends its own ID (its signature covers the server's pin as well).
//   4. the server checks the signature and its policy; a key that the matched secret does not belong to is refused.
// Only then both sides send {"t":"HELLO","v":2,"id":<own device id>}; the link is Ready when the peer's HELLO has come
// within 5 s and its id is that of the key it proved. A HELLO of another "v" (0.99.x sends 1) ends the link with the
// code PROTOCOL_VERSION (0.100.0: no compatibility with 0.99.x). A signature that does not fit ends it with IDENTITY_MISMATCH.
//
// Trust is decided by a TrustPolicy at the moment the peer's proof arrives (a certificate or a name is never trusted):
//   - paired:  the pin is in the peer store (or the project's membership); a server meets an unknown key with the frame
//              {"t":"ERROR","code":"NOT_PAIRED"} and closes, saying nothing else; a client refuses a server it does not know
//   - pairing: any key is taken, but the link is marked Pairing: only the pairing exchange may run on it
//   - pinned:  a client that expects exactly one key (a project's host)
//   - joining: (1.0, card N4) a client that pairs with a join code: its knock asks for pairing and carries a MAC of the code's
//              one-time secret over the channel binding ({"t":"KNOCK","pair":true,"j":...}); a server admits it while that
//              secret is one of its open invitations, whether its pairing window is open or not, and marks it Pairing
#include "core/collab/net/ByteStream.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Link.h"
#include "core/collab/net/PeerStore.h"

#include <QHash>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <functional>
#include <memory>

namespace qb {
namespace collab {
namespace net {

// the "v" of the HELLO both sides send first (0.111.0: 3, every device may write without a connection; 0.100.0: 2; 0.99.x: 1). Another one is
// refused with PROTOCOL_VERSION.
constexpr int kHelloVersion = 3;
// ... and between Quillbinder and a translation server, which has a protocol of its own over the same connections (0.110.0 and later)
constexpr int kTranslationHello = 2;

struct TrustPolicy {
    // Reject: the handshake is stopped (IDENTITY_MISMATCH). Unknown: handshake done, then NOT_PAIRED (a client treats it
    // as Reject). Pairing, Paired, Member: taken, with that trust.
    using Verdict = PeerInfo::Trust;
    static constexpr Verdict Reject = PeerInfo::Trust::None;
    std::function<Verdict(const QByteArray &pin, bool isServer)> decide;
    // 0.100.0: the secrets of the devices this side knows. A client knocks with all of them; a server accepts a knock made with one of
    // them. `pin` is the device the secret belongs to (empty when any device that knows the secret may use it: the secret made from
    // this device's own pin); a link whose proof is of another key than the secret's device is refused.
    struct KnockKey {
        QByteArray secret;
        QByteArray pin;
    };
    std::function<QList<KnockKey>()> knockKeys;
    // a server: does it also take a knock made from its own pin (a device that knows the pin of this one: a project's member that never
    // paired with it)? Unset: yes when `knockKeys` is not set either (a policy that only decides), else no.
    std::function<bool()> acceptOwnPin;
    // a client: asks for pairing instead of knocking with a secret
    bool asksPairing = false;
    // a server: may a pairing be asked for now
    std::function<bool()> pairingOpen;
    // a server (0.110.0): a paired device that asks for pairing while that is open gets it, instead of a connection as the paired device
    // it was: it forgot this side and has nothing to do with such a connection (0.111.0: the same for a member of a shared project)
    bool pairsAgain = false;
    // 1.0 (card N4): a client: the one-time secret of a join code (with asksPairing); a server: the secrets of its open
    // invitations (a pairing knock made with one of them is admitted as Pairing, the window closed or not)
    QByteArray joinSecret;
    std::function<QList<QByteArray>()> joinSecrets;
    int hello = kHelloVersion;

    static TrustPolicy paired(const PeerStore *peers);
    // every key is taken for a pairing exchange (the host's window is open); `open` says whether it is still
    static TrustPolicy pairing(std::function<bool()> open = nullptr);
    // the peers first; where they do not know the key and the window is open: pairing
    static TrustPolicy pairedOrPairing(const PeerStore *peers, std::function<bool()> windowOpen);
    // only this pin, as Paired; the secrets: the pairing with it when `peers` has one, and the one made from the pin
    static TrustPolicy pinned(const QByteArray &pin, const PeerStore *peers = nullptr);
    // 1.0 (card N4): any key, for a pairing asked for with a join code's one-time secret
    static TrustPolicy joining(const QByteArray &secret);
};

// the MAC a join knock carries: HMAC-SHA-256 of the channel binding with the join code's one-time secret
QByteArray joinKnockMac(const QByteArray &secret, const QByteArray &binding);

class TlsLink : public Link {
    Q_OBJECT
public:
    enum class Role { Client, Server };
    static bool available();
    static constexpr int kHandshakeMs = 10000;
    static constexpr int kHelloMs = 5000;
    static constexpr int kLingerMs = 3000; // (1.0) how long the side that closes waits for the peer to close first

    // takes the socket (it becomes this link's child). A client socket may still be connecting; the handshake starts when
    // it is connected.
    TlsLink(QTcpSocket *socket, Role role, DeviceIdentity *self, TrustPolicy trust, QObject *parent = nullptr);
    // 1.0 (card N3): the same over any byte stream (it becomes this link's child); the handshake starts when it is Open
    TlsLink(ByteStream *stream, Role role, DeviceIdentity *self, TrustPolicy trust, QObject *parent = nullptr);
    ~TlsLink() override;
    // a client link to a host and port
    static TlsLink *connectTo(const QString &host, quint16 port, DeviceIdentity *self, TrustPolicy trust, QObject *parent = nullptr);

    State state() const override { return st; }
    PeerInfo peer() const override { return info; }
    bool send(const Frame &frame) override;
    qint64 bytesWaiting() const override;
    void close(const QString &code = QString()) override;
    // deletes this link once its socket has sent what was still to be written and is closed (at the latest after 5 s); a link
    // deleted at once would drop the last words of a refusal (NOT_PAIRED) together with its socket
    void deleteWhenDone();

    // for the tests
    void setTimeouts(int handshakeMs, int helloMs);
    // the clock of the frame reader's rate limit
    void setClock(std::function<qint64()> nowMs);
    // does not send the HELLO (a test that plays a client which stays silent)
    void setSilent(bool silent) { quiet = silent; }
    // sends these bytes inside the TLS connection as they are (a test that plays a broken peer; not used by the program)
    void sendBytesForTest(const QByteArray &bytes);
    // the TLS version the connection ended up with ("TLS v1.3"), empty before the handshake
    QString protocol() const { return proto; }
    // the certificate the other end showed in the TLS handshake (a throwaway one of that connection; DER), empty before it
    QByteArray tlsPeerCertificate() const;
    // what the link runs over (a TcpStream, or an IrohStream over the internet)
    ByteStream *stream() const { return sock; }
    // a client that plays a forger: its proof of identity carries a damaged signature
    void setForgedProofForTest(bool on) { forgeProof = on; }
    // a client that stays where a stranger would: it sends no knock (the server's answer is the test)
    void setNoKnockForTest(bool on) { noKnock = on; }
    // 1.0 (card N4): the join code's one-time secret this pairing link was admitted with (a server) or asked with (a client);
    // empty for any other link
    QByteArray joinSecret() const { return joinedWith; }

    struct Impl;

private:
    friend struct Impl;
    void setState(State s);
    void onConnected();
    void onReadyRead();
    void onSocketClosed();
    void failWith(const QString &code);
    void activated();
    void onFrames(const QList<Frame> &frames);
    void sendRaw(const Frame &f);

    std::unique_ptr<Impl> d;
    ByteStream *sock = nullptr;
    Role role;
    State st = State::Connecting;
    PeerInfo info;
    QString proto;
    bool quiet = false;
    bool helloSent = false;
    bool helloSeen = false;
    bool closing = false;
    bool forgeProof = false, noKnock = false;
    enum class Phase { Tls, AwaitKnock, AwaitServerId, AwaitClientId, Hello };
    Phase phase = Phase::Tls;
    QByteArray binding;      // the TLS exporter of this connection
    QByteArray claimedPin;   // (a server) the device that the secret of the knock belongs to; empty = any
    QByteArray joinedWith;   // (1.0, card N4) the join secret of a pairing link
    bool askedPairing = false;   // (a server) the knock asked for a pairing
    void sendIdentity();
    void sendHello();
    void onAuthFrame(const Frame &f);
    int handshakeMs = kHandshakeMs, helloMs = kHelloMs;
};

// The listener of a device (0.99.0): accepts connections, hands each one over as a server-side TlsLink after the limits of
// the design: at most 32 links, at most 4 not yet Ready, 10 attempts per minute per address (0.111.0: without those
// of paired devices and without those that this limit itself refused).
class TlsServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 kPreferredPort = 50573;
    static constexpr int kMaxLinks = 32;
    static constexpr int kMaxUnauthenticated = 4;
    static constexpr int kAttemptsPerMinute = 10;
    // a link that is ready but sends no first frame within this time is closed (TIMEOUT)
    static constexpr int kFirstFrameMs = 10000;

    TlsServer(DeviceIdentity *self, TrustPolicy trust, QObject *parent = nullptr);
    ~TlsServer() override;
    // listens on the preferred port, else on a free one; the address is any IPv4 address unless a test says otherwise
    bool listen(const QHostAddress &address = QHostAddress::AnyIPv4, quint16 port = kPreferredPort);
    quint16 port() const;
    // 1.0 (card N3): a stream that came in another way (an iroh connection over the internet) is handed over as a server-side
    // link under the same limits; `address` is what the attempts per minute are counted by (the peer's endpoint, "iroh:<id>")
    void adopt(ByteStream *stream, const QString &address);
    void close();
    bool isListening() const;
    // the links that are not closed
    int linkCount() const;
    void setClock(std::function<qint64()> nowMs) { clock = std::move(nowMs); }
    // 0.111.0: a Quillbinder server hosts many projects for several devices, each with a connection of its own
    void setLimits(int linksAtMost, int notReadyAtMost)
    {
        maxLinks = linksAtMost;
        maxUnauthenticated = notReadyAtMost;
    }
    void setFirstFrameTimeout(int ms) { firstFrameMs = ms; } // (a test's shorter time; for links that come in later)

signals:
    // a link whose handshake is under way (its state changes tell the rest); the server keeps it as a child and deletes it (later)
    // when it has closed, so whoever keeps it holds a QPointer or a child of it
    void newLink(qb::collab::net::TlsLink *link);
    // a connection was refused by a limit (the code is the one a log would show: TOO_MANY, TOO_MANY_UNAUTH, RATE_LIMIT)
    void refused(const QString &address, const QString &code);

private:
    void onNew();
    void take(ByteStream *stream, const QString &address);
    DeviceIdentity *self;
    TrustPolicy trust;
    QTcpServer server;
    QList<TlsLink *> links;
    int maxLinks = kMaxLinks, maxUnauthenticated = kMaxUnauthenticated;
    QHash<QString, QList<qint64>> attempts;
    std::function<qint64()> clock;
    int firstFrameMs = kFirstFrameMs;
};

} // namespace net
} // namespace collab
} // namespace qb
