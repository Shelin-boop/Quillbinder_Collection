#pragma once
// This device's identity for Live Sync (0.99.0): a key pair and a self-signed certificate made at the first switch-on.
// The device id and the pin come from the public key alone (the certificate is only the envelope TLS needs), so a
// session's actor is always the authenticated key.
//   key        ECDSA P-256 (see "Ed25519 probe" in docs/dev-notes/runtime-and-addons.md: Botan 3.14's TLS 1.3 cannot sign with Ed25519
//              certificates); the private key (PKCS#8) lives in the key store, entry "Live Sync device key"
//   device.json  in the Live Sync folder: the certificate, the name shown to paired devices and the instance id (the
//              opaque id that is published for discovery; random, tied to this key)
//   pin        SHA-256 over the public key's DER SubjectPublicKeyInfo (32 bytes)
//   deviceId   the first 16 bytes of the pin as hex (32 characters)
// A new key is a new device: it has to be paired again. There is no key rotation in this version.
#include "core/crypto/KeyStore.h"

#include <QByteArray>
#include <QString>
#include <memory>

namespace qb {
namespace collab {
namespace net {

class DeviceIdentity {
public:
    ~DeviceIdentity();
    DeviceIdentity(const DeviceIdentity &) = delete;
    DeviceIdentity &operator=(const DeviceIdentity &) = delete;

    // false in a build whose encryption pack has no Botan TLS (the pack of tools/get-crypto.sh before 0.99.0)
    static bool available();
    static QString keyEntry(); // "Live Sync device key"
    static QString keyAlgorithm(); // "ECDSA P-256"

    // loads the identity kept in <dir> and the key store, or makes a new one (key first, then the file). nullptr with
    // *error when the key store does not answer (*keyStatus then says how: NoBackend = no store and no wallet to ask,
    // Denied = locked or cancelled), when the key entry is damaged (never replaced silently) or the files cannot be written
    static std::unique_ptr<DeviceIdentity> loadOrCreate(const QString &dir, crypto::KeyStore &keys, QString *error = nullptr,
                                                       crypto::KeyStore::Status *keyStatus = nullptr);
    // this program's: <data folder>/livesync and crypto::KeyStore::system()
    static std::unique_ptr<DeviceIdentity> forThisDevice(QString *error = nullptr, crypto::KeyStore::Status *keyStatus = nullptr);
    static QString standardDir();
    // 0.106.2 (item 262): this device's id as its file in <dir> (standardDir() when empty) has it, read without the key store;
    // "" while Live Sync has not made the device's key yet (or the file cannot be read)
    static QString knownDeviceId(const QString &dir = QString());
    // a fresh identity that is kept nowhere (the tests, and what a man in the middle would use)
    static std::unique_ptr<DeviceIdentity> createEphemeral(const QString &name = QString(), QString *error = nullptr);

    QString name() const { return deviceName; }
    // 0.111.0: this device is a Quillbinder server (nas-server/), which runs all the time and leads the projects it is given; it says so
    // when it is paired (Pairing.h). A thing of this run of the program: kept in no file.
    void setServer(bool on) { serverDevice = on; }
    bool isServer() const { return serverDevice; }
    QString instanceId() const { return instance; }
    // 0.100.0 (AU-23, LIVESYNC-11): a discovery key is made for each pairing (newDiscoveryKey, random, 16 bytes) and given to that
    // one device. The id this device announces for that device is made from the key and the hour (announcedId), so that it changes
    // every hour and cannot be followed from network to network; only the device that holds the key can tell whose id it is.
    // Unpairing a device retires only the key it holds.
    static QByteArray newDiscoveryKey();
    // the secret two paired devices share (made from the two discovery keys of their pairing, whoever holds which); a connection
    // proves with it that the other end is paired before any device key is shown (see TlsLink.h)
    static QByteArray pairSecret(const QByteArray &keyA, const QByteArray &keyB);
    // the secret that stands for "I know the pin of the server" (devices of one project that never paired with each other)
    static QByteArray pinSecret(const QByteArray &pin);
    // 16 lower-case hex digits: HMAC-SHA-256 of the hour number under the key, shortened
    static QString announcedId(const QByteArray &discoveryKey, qint64 hour);
    QString deviceId() const;
    QByteArray pin() const { return pinBytes; }
    QByteArray certificateDer() const { return certDer; } // (only for the files of the device; it is never shown to a peer: TlsLink.h)
    QByteArray publicKeyDer() const { return spki; }

    // a signature over data (ECDSA P-256 with SHA-256, fixed r||s form), for proofs, votes and membership records
    QByteArray sign(const QByteArray &data) const;
    static bool verify(const QByteArray &publicKeyDer, const QByteArray &data, const QByteArray &signature);
    // the pin of a public key (DER SubjectPublicKeyInfo) and the id of a pin
    static QByteArray pinOfPublicKey(const QByteArray &publicKeyDer);
    static QString deviceIdOfPin(const QByteArray &pin);

    struct Impl; // (the Botan key and certificate; TlsLink.cpp reads it)
    Impl *impl() const { return d.get(); }

private:
    DeviceIdentity();
    std::unique_ptr<Impl> d;
    QString deviceName, instance;
    bool serverDevice = false;
    QByteArray pinBytes, certDer, spki;
};

} // namespace net
} // namespace collab
} // namespace qb
