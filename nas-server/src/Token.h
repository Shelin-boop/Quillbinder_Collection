#pragma once
// The third lock (0.112.0): a token, a small ESP32 board on a USB charger somewhere in the home network. While it answers, the lock is open.
// Its program is nas-server/token/quillbinder-token/quillbinder-token.ino; this file is the server's side of what the two say to each other.
//
// The idea is that of Tang and of an oblivious pseudorandom function: the token has a secret number s, and can multiply a point with it. It
// never learns what for, and what it answers is worth nothing to anybody but the one who asked.
//   When a lock is made: the server chooses a random c, keeps C = c·G, computes K = c·S (S = s·G is the token's public key), seals the lock's
//   share with K, and forgets c and K. From what it keeps, K follows only with s (Diffie-Hellman).
//   When it asks: it chooses a random r, sends X = r·C, gets Y = s·X, and has K = r⁻¹·Y. X and Y look random, each time anew.
// The curve is Curve25519 (X25519): Monocypher here, libsodium on the token.
//
// Who is meant: when a token is paired, both sides compute a common key (an X25519 exchange with S). With it every question and every answer is
// signed (HMAC-SHA256), so the token answers its own server only, and says nothing at all to anybody else. The common key lies in the lock box
// and is no secret of the lock: with a copy of the NAS's folders, and in the home network besides, one could ask the token.
//
// The packets (UDP, all of a fixed length; numbers in brackets are bytes):
//   1 HELLO  "QBTK" 1 1  nonce(16) server(16) E(32) zeros(26)       96   server to all; heard only while the token's button says so
//   2 HERE   "QBTK" 1 2  nonce(16) S(32) mac(32)                    86
//   3 MAKE   "QBTK" 1 3  nonce(16) id(8) mac(32)                    62   the server keeps the token: the token keeps the server
//   4 DONE   "QBTK" 1 4  nonce(16) id(8) mac(32)                    62
//   5 ASK    "QBTK" 1 5  id(8) nonce(16) X(32) mac(32)              94
//   6 GIVE   "QBTK" 1 6  id(8) nonce(16) Y(32) mac(32)              94
// A question is never shorter than its answer, so a token cannot be used to flood somebody else.
#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>

class QUdpSocket;

namespace qbns {

// a token as the server knows it
struct Token {
    QByteArray publicKey; // S (32)
    QByteArray auth;      // the common key (32)
    QString address;      // where it answered last
    QByteArray id() const; // (8) out of the public key
    QString name() const;  // "3F-A2": the token says the same name on its serial port
    bool isValid() const { return publicKey.size() == 32 && auth.size() == 32; }
};

namespace tokenwire {
constexpr quint16 kPort = 50579;       // the token's
constexpr quint16 kServerPort = 50578; // the server's; another one when it is taken

// ---- pairing
struct Hello {
    QByteArray nonce, server, secret; // secret: e (never sent)
    static Hello make(const QByteArray &server);
    QByteArray packet() const;
};
// the answer HERE: the token, with the common key; an invalid one when the answer is not one to this question
Token tokenOf(const Hello &h, const QByteArray &packet);
QByteArray makePacket(const Hello &h, const Token &t);
bool isDone(const Hello &h, const Token &t, const QByteArray &packet);

// ---- the lock
struct Lock {
    QByteArray point;  // C
    QByteArray shared; // K
};
Lock newLock(const Token &t);
struct Question {
    QByteArray nonce, blind; // blind: r (never sent)
    QByteArray packet;
};
Question ask(const Token &t, const QByteArray &point);
// K, or nothing when this is not the answer to this question
QByteArray sharedOf(const Token &t, const Question &q, const QByteArray &packet);
} // namespace tokenwire

// The conversation over the network: packets are sent again until an answer is there (Wi-Fi loses some, broadcasts most of all). A token is
// asked where it was the last time, and then with a call to the whole home network, so that it may get another address from the router.
class TokenLink : public QObject
{
    Q_OBJECT
public:
    struct Config {
        quint16 tokenPort = tokenwire::kPort, ownPort = tokenwire::kServerPort;
        bool onlyLoopback = false; // the checks: the token runs on this computer
        int againMs = 700;         // sent again after this time
        int askMs = 7000;          // a question is given up after this time
        int pairMs = 120000;       // a token is looked for so long
        int othersMs = 2500;       // after the first answer: is there a second token whose button was pressed?
    };
    explicit TokenLink(const Config &config, QObject *parent = nullptr);
    ~TokenLink() override;

    enum class Pairing {
        None,
        Looking,
        Done,      // see paired()
        Several,   // more than one answered: none is taken
        NotFound,
        NoNetwork, // nothing can be sent
    };
    Pairing pairing() const { return m_pairing; }
    // `server`: 16 bytes, by which the token knows its server again. `address`: where the token is, when it is not found by itself
    void pair(const QByteArray &server, const QString &address);
    void stopPairing();

    struct Ask {
        Token token;
        QByteArray point;
    };
    // asks all of them at once, with `tag` in the answers. A round that runs is given up, without asked().
    void ask(int tag, const QList<Ask> &tokens);
    bool isAsking() const { return !m_asks.isEmpty(); }
    void stop();

    // an address that may be typed: a number (IPv4) of a home network
    static bool isAddress(const QString &address);

signals:
    void pairingChanged();
    void paired(const qbns::Token &token);
    // `shared`: K. The address: where this answer came from
    void answered(int tag, const QByteArray &id, const QByteArray &shared, const QString &address);
    void asked(int tag); // the round is over

private:
    struct Open {
        Token token;
        tokenwire::Question question;
    };
    struct Found {
        Token token;
        QHostAddress from;
    };
    bool ready();
    void read();
    void sendAgain();
    void sendTo(const QByteArray &packet, const QString &address, bool everywhere);
    void endPairing(Pairing p);
    void setPairing(Pairing p);

    Config m_cfg;
    std::unique_ptr<QUdpSocket> m_socket;
    QTimer m_again, m_askEnd, m_pairEnd, m_others;
    QList<Open> m_asks;
    int m_tag = 0, m_round = 0;
    Pairing m_pairing = Pairing::None;
    tokenwire::Hello m_hello;
    QString m_typed;
    QList<Found> m_found;
    bool m_making = false; // the only one that answered is being told that it is taken
};

} // namespace qbns
