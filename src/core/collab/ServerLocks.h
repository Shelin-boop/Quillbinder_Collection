#pragma once
// The locks of a Quillbinder server's encrypted projects, as the server and the writer's devices talk about them (0.112.0; the locks
// themselves: nas-server/src/LockBox.h). The server asks its paired devices again and again which projects they have for it
// (PROJECT_LIST); beside that question it can say:
//   "vault": { "open": bool, "ticked": bool (0.113.0: this device is one of those that may open the locks),
//              "peer": the other name under which it hosts encrypted projects (while they are open), see VaultPeer
//              "asks": [ { "kind": "open" | "emergency" | "change" (0.115.0) | "keys", "id": the locks, "nonce": this closing, "message": OpenPGP,
//                          "writer": the key this device should open it with, "recovery": the other one (emergency, change),
//                          "what": the locks as they would be (change), see LockChange } ] }
// and the device answers beside its list of projects:
//   "vault": { "knows": the pin of that other name, as it is known here, "deviceKey": which key is this device's own (0.113.0),
//              "knowsAsks": [ "change" ] the questions of later versions that this device can put to the writer (0.115.0),
//              "answers": [ { "kind", "nonce", "state": given | asking | refused | locked | nokey, "secret", "keys" } ] }
// Versions of before 0.112.0 pass over both.
//
// "open": the share of the lock "own devices". It is in the message, encrypted to the key of every device that the writer has allowed (0.112.1;
// before: to one key of the writer), together with the id of the server that may have it. In the same home network the device gives it by
// itself; from elsewhere it asks the writer.
// "emergency": the key that opens all locks at once: the writer is always asked.
// "change" (0.115.0): somebody wants other locks on the server's page. The password of that page is not enough for it: one of the devices that the
// locks allow so far has to say yes. The writer is always asked, and the answer is a number that only such a device can read. A version of before
// 0.115.0 passes over this question.
// "keys": the public keys that the server needs when the locks are made: of the device itself ("device", 0.113.0: it opens the locks), and of the writer and
// the recovery key, when it has them (projects without keys of their own are encrypted to the writer's).
#include "core/collab/net/PeerStore.h"
#include "core/crypto/ProjectCrypto.h"

#include <QByteArray>
#include <QHostAddress>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {
namespace serverlocks {

// what an OpenPGP message of the server holds
enum class Purpose { Share, Emergency, Change };
QByteArray toText(Purpose purpose, const QString &locks, const QString &server, const QByteArray &secret);
// the secret, when the text is of this purpose and for this server and these locks; else empty
QByteArray fromText(Purpose purpose, const QByteArray &text, const QString &locks, const QString &server);

// 0.115.0: what a change of the locks would bring, for the question on the device
struct LockChange {
    QStringList locks;   // "token", "devices", "file"
    QStringList devices; // that may open them, and may open them already now
    QStringList added;   // ... and cannot open them now
    QStringList removed; // that cannot open them any more
    bool isEmpty() const { return locks.isEmpty(); }
    QJsonObject toJson() const;
    static LockChange fromJson(const QJsonObject &o); // (from the network: short names, not too many)
};

// The other name of a server: a device identity of its own, which exists only while its locks are open
struct VaultPeer {
    QByteArray publicKey; // DER SubjectPublicKeyInfo
    QString name;
    quint16 port = 0;
    QByteArray announce, mine; // the two keys of the pairing, as the device keeps them (PeerRecord::discoveryKey, myKey)
    crypto::ServerKey key;     // its OpenPGP key, signed
    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &o, VaultPeer *out); // false for anything that is not whole, or whose signature is wrong
};

// The other end of a connection is in the same home network: this end of it is a network card or Wi-Fi of this device (no VPN, nothing
// that a program made), and the other end is in the network of that card.
bool isAtHome(const QHostAddress &local, const QHostAddress &peer);

} // namespace serverlocks
} // namespace collab
} // namespace qb
