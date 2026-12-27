#pragma once
// The devices this device has paired with (0.99.0): `peers.json` in the Live Sync folder of the data folder. Each entry is a
// pin (the SHA-256 of the peer's public key), the name the peer gave itself and its instance id (the opaque id it publishes
// for discovery). A key that is not in this list is not trusted by anything; removing an entry is how a device is unpaired.
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

namespace qb {
namespace collab {
namespace net {

struct PeerRecord {
    QByteArray pin; // 32 bytes
    QByteArray publicKey; // DER SubjectPublicKeyInfo (empty for a device paired before 0.99.0 test builds)
    QString name;
    QString instanceId;
    // 0.100.0 (LIVESYNC-11): one key of each direction per pairing, both made at pairing. A pairing of the writer's own devices
    // is therefore retired alone: the removed device holds no key that is still in use.
    QByteArray discoveryKey; // the key this peer announces itself to this device with (DeviceIdentity::announcedId): the one it made for us
    QByteArray myKey;        // the key this device announces itself to this peer with: the one made here
    qint64 pairedAt = 0; // seconds since 1970
    // paired by 0.99.x (no discovery key): not trusted any more, kept in the list only so that the writer sees it and pairs again
    bool legacy = false;
    // 0.111.0: the device said (when it was paired, or with its list of projects) that it is a Quillbinder server
    bool server = false;
    // 0.112.0: this is the other name of a server, under which it hosts encrypted projects (core/collab/ServerLocks.h): the id of the name
    // it was paired under, and the OpenPGP key of the server, signed by this name (core/collab/ServerKeys.h)
    QString vaultOf, vaultFingerprint;
    QByteArray vaultKey, vaultProof;
    // 0.112.0: where a server answered last. A device that starts finds it there, also in a network that does not carry the calls by which
    // devices find each other
    QString address;
    quint16 port = 0;
    QString deviceId() const { return QString::fromLatin1(pin.left(16).toHex()); }
    // the id this peer announces now (or up to 12 hours before or after: the clocks of two devices differ) is `id`; a legacy peer never
    bool announces(const QString &id, qint64 hour) const;
    // the id this device announces for this peer in this hour (empty for a legacy record)
    QString announcedFor(qint64 hour) const;
    // the secret both devices of the pairing hold (empty for a legacy record)
    QByteArray pairSecret() const;
    // makes the two keys of one pairing for the two records of it (a: this device's record of the other, b: the other's of this one)
    static void makeKeys(PeerRecord &a, PeerRecord &b);
};

class PeerStore : public QObject {
    Q_OBJECT
public:
    // the list in <dir>/peers.json (read now; a missing file is an empty list, a damaged one is kept aside as peers.json.bad
    // and the list starts empty: nothing is trusted that cannot be read; one that cannot be opened just now stays, and nothing is
    // written over it, item 176)
    explicit PeerStore(const QString &dir, QObject *parent = nullptr);

    QString filePath() const { return file; }
    QList<PeerRecord> peers() const { return list; }
    bool contains(const QByteArray &pin) const;
    bool find(const QByteArray &pin, PeerRecord *out = nullptr) const;
    // false when the file cannot be written (the list in memory is then left as it was)
    bool add(const PeerRecord &peer, QString *error = nullptr);
    // false when there is no such pin or the file cannot be written
    bool remove(const QByteArray &pin, QString *error = nullptr);
    // reads the file again (another process may have changed it)
    void reload();
    // the file is there but could not be opened at the last reading
    bool unreadable() const { return m_unreadable; }

signals:
    void changed();

private:
    bool save(const QList<PeerRecord> &next, QString *error) const;
    QString file;
    QList<PeerRecord> list;
    bool m_unreadable = false;
};

} // namespace net
} // namespace collab
} // namespace qb
