#pragma once
// Live Sync: the keys of the Quillbinder servers that an encrypted project is on (0.112.0). Such a server (nas-server/) has an OpenPGP key
// of its own; the project's marker names it (crypto::ServerKey), and every device encrypts what it writes to that key as well.
//
// The marker is a plain file that every device gets, and that a sync program may carry about: a name and a key in it say nothing by
// themselves, or whoever can change the file could have the project encrypted to a key of their own. So the server signs the
// fingerprint of its OpenPGP key with the key of its device identity, the one that the writer's devices know from the pairing or from
// the project's signed list of devices, and a device uses the key only when that signature is right.
#include "core/crypto/ProjectCrypto.h"

#include <QByteArray>
#include <QString>
#include <functional>

namespace qb {
namespace collab {
namespace net {
class DeviceIdentity;
}
namespace serverkeys {

// what the server's device key signs
QByteArray proofText(const QString &device, const QString &fingerprint);
// the entry for the marker, made by the server itself (publicKey: armored, of the ring that holds the server's key)
crypto::ServerKey make(const net::DeviceIdentity &identity, const QString &name, const QString &fingerprint, const QByteArray &publicKey);
// the signature is that of this device key (DER, SubjectPublicKeyInfo), and the key belongs to the device the entry names
bool isProven(const crypto::ServerKey &key, const QByteArray &devicePublicKey);

// Takes the keys that the marker of this project names and that are proven into this device's ring. `keyOf`: the public key of a device
// ("" when it is not known). *missing: the names of the servers whose key is not in the ring afterwards. False when the marker names no
// server.
bool take(const QString &projectFolder, const std::function<QByteArray(const QString &device)> &keyOf, QStringList *missing = nullptr);
// On the server: the public keys of the writer and of the recovery key, which it needs to encrypt and which only the marker brings.
bool takeOwners(const QString &projectFolder, QString *error = nullptr);

} // namespace serverkeys
} // namespace collab
} // namespace qb
