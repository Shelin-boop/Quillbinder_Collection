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
    QByteArray discoveryKey; // the key this peer announces itself with (DeviceIdentity::announcedId); empty for a device paired before 0.100.0
    qint64 pairedAt = 0; // seconds since 1970
    // paired by 0.99.x (no discovery key): not trusted any more, kept in the list only so that the writer sees it and pairs again
    bool legacy = false;
    QString deviceId() const { return QString::fromLatin1(pin.left(16).toHex()); }
    // the id this peer announces now (or up to 12 hours before or after: the clocks of two devices differ) is `id`; a legacy peer never
    bool announces(const QString &id, qint64 hour) const;
};

class PeerStore : public QObject {
    Q_OBJECT
public:
    // the list in <dir>/peers.json (read now; a missing file is an empty list, a damaged one is kept aside as peers.json.bad
    // and the list starts empty: nothing is trusted that cannot be read)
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

signals:
    void changed();

private:
    bool save(const QList<PeerRecord> &next, QString *error) const;
    QString file;
    QList<PeerRecord> list;
};

} // namespace net
} // namespace collab
} // namespace qb
