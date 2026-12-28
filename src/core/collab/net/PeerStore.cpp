// The paired devices: see PeerStore.h.
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/DeviceIdentity.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace qb {
namespace collab {
namespace net {

PeerStore::PeerStore(const QString &dir, QObject *parent) : QObject(parent), file(QDir(dir).filePath(QStringLiteral("peers.json")))
{
    reload();
}

void PeerStore::reload()
{
    QFile f(file);
    m_unreadable = false;
    if (!f.exists()) {
        list.clear();
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) { // (another program holds it, the drive: that is no damaged list)
        m_unreadable = true;
        return;
    }
    list.clear();
    bool good = true;
    QList<PeerRecord> read;
    {
        QJsonParseError e;
        const QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &e);
        f.close();
        good = e.error == QJsonParseError::NoError && d.isObject();
        if (good) {
            for (const QJsonValue &v : d.object().value(QStringLiteral("peers")).toArray()) {
                const QJsonObject o = v.toObject();
                PeerRecord r;
                r.pin = QByteArray::fromHex(o.value(QStringLiteral("pin")).toString().toLatin1());
                if (r.pin.size() != 32) {
                    good = false;
                    break;
                }
                r.name = o.value(QStringLiteral("name")).toString();
                r.instanceId = o.value(QStringLiteral("instance")).toString();
                r.publicKey = QByteArray::fromBase64(o.value(QStringLiteral("key")).toString().toLatin1());
                r.pairedAt = o.value(QStringLiteral("pairedAt")).toInteger();
                r.discoveryKey = QByteArray::fromBase64(o.value(QStringLiteral("dsk")).toString().toLatin1());
                r.myKey = QByteArray::fromBase64(o.value(QStringLiteral("mykey")).toString().toLatin1());
                // 0.100.0: a pairing made by 0.99.x or by a test build with one key for all devices (no key of each direction) is
                // not used; the device is paired again
                r.legacy = o.value(QStringLiteral("legacy")).toBool() || r.discoveryKey.size() != 16 || r.myKey.size() != 16;
                r.server = o.value(QStringLiteral("server")).toBool();
                const QJsonObject vault = o.value(QStringLiteral("vault")).toObject();
                r.vaultOf = vault.value(QStringLiteral("of")).toString();
                r.vaultFingerprint = vault.value(QStringLiteral("fingerprint")).toString();
                r.vaultKey = vault.value(QStringLiteral("openpgp")).toString().toLatin1();
                r.vaultProof = QByteArray::fromBase64(vault.value(QStringLiteral("proof")).toString().toLatin1());
                r.address = o.value(QStringLiteral("address")).toString();
                r.port = quint16(o.value(QStringLiteral("port")).toInt());
                read.append(r);
            }
        }
    }
    if (!good) {
        QFile::remove(file + QStringLiteral(".bad"));
        QFile::rename(file, file + QStringLiteral(".bad"));
        return;
    }
    list = read;
}

bool PeerRecord::announces(const QString &id, qint64 hour) const
{
    if (legacy || discoveryKey.isEmpty())
        return false;
    // (the id this device announces itself is made with myKey and never matches: the ones it hears are the peer's)
    // LIVESYNC-10: devices on a local network often have clocks that differ by hours (a hardware clock in local time, a tablet
    // never set): the ids of 12 hours before and after are tried (25 HMACs per peer)
    for (qint64 h = hour - 12; h <= hour + 12; ++h)
        if (id == DeviceIdentity::announcedId(discoveryKey, h))
            return true;
    return false;
}

QString PeerRecord::announcedFor(qint64 hour) const
{
    if (legacy || myKey.isEmpty())
        return QString();
    return DeviceIdentity::announcedId(myKey, hour);
}

void PeerRecord::makeKeys(PeerRecord &a, PeerRecord &b)
{
    a.myKey = b.discoveryKey = DeviceIdentity::newDiscoveryKey();
    b.myKey = a.discoveryKey = DeviceIdentity::newDiscoveryKey();
}

QByteArray PeerRecord::pairSecret() const
{
    if (legacy || myKey.isEmpty() || discoveryKey.isEmpty())
        return QByteArray();
    return DeviceIdentity::pairSecret(myKey, discoveryKey);
}

bool PeerStore::contains(const QByteArray &pin) const { return find(pin); }

bool PeerStore::find(const QByteArray &pin, PeerRecord *out) const
{
    for (const PeerRecord &r : list) {
        if (r.pin == pin && !r.legacy) { // (a pairing of 0.99.x is no trust)
            if (out)
                *out = r;
            return true;
        }
    }
    return false;
}

bool PeerStore::save(const QList<PeerRecord> &next, QString *error) const
{
    QJsonArray a;
    for (const PeerRecord &r : next) {
        QJsonObject o;
        o[QStringLiteral("pin")] = QString::fromLatin1(r.pin.toHex());
        o[QStringLiteral("name")] = r.name;
        o[QStringLiteral("instance")] = r.instanceId;
        o[QStringLiteral("key")] = QString::fromLatin1(r.publicKey.toBase64());
        o[QStringLiteral("pairedAt")] = r.pairedAt;
        if (r.legacy)
            o[QStringLiteral("legacy")] = true;
        if (r.server)
            o[QStringLiteral("server")] = true;
        if (!r.vaultOf.isEmpty())
            o[QStringLiteral("vault")] = QJsonObject{{QStringLiteral("of"), r.vaultOf}, {QStringLiteral("fingerprint"), r.vaultFingerprint},
                                                     {QStringLiteral("openpgp"), QString::fromLatin1(r.vaultKey)}, {QStringLiteral("proof"), QString::fromLatin1(r.vaultProof.toBase64())}};
        if (!r.address.isEmpty()) {
            o[QStringLiteral("address")] = r.address;
            o[QStringLiteral("port")] = int(r.port);
        }
        if (!r.discoveryKey.isEmpty())
            o[QStringLiteral("dsk")] = QString::fromLatin1(r.discoveryKey.toBase64());
        if (!r.myKey.isEmpty())
            o[QStringLiteral("mykey")] = QString::fromLatin1(r.myKey.toBase64());
        a.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("v")] = 3;
    root[QStringLiteral("peers")] = a;
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    f.setDirectWriteFallback(false);
    // (the secrets of the pairings are in it: for this user alone, item 176)
    const bool opened = f.open(QIODevice::WriteOnly);
    if (opened)
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // (a drive without such rights: as it was)
    if (!opened || f.write(QJsonDocument(root).toJson()) < 0 || !f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

bool PeerStore::add(const PeerRecord &peer, QString *error)
{
    if (peer.pin.size() != 32) {
        if (error)
            *error = QStringLiteral("pin");
        return false;
    }
    if (m_unreadable)
        reload();
    if (m_unreadable) {
        if (error)
            *error = QStringLiteral("the list of paired devices cannot be read");
        return false;
    }
    QList<PeerRecord> next = list;
    PeerRecord r = peer;
    if (r.pairedAt == 0)
        r.pairedAt = QDateTime::currentSecsSinceEpoch();
    bool replaced = false;
    for (PeerRecord &x : next) {
        if (x.pin == r.pin) {
            x = r;
            replaced = true;
        }
    }
    if (!replaced)
        next.append(r);
    if (!save(next, error))
        return false;
    list = next;
    emit changed();
    return true;
}

bool PeerStore::remove(const QByteArray &pin, QString *error)
{
    QList<PeerRecord> next;
    for (const PeerRecord &r : list)
        if (r.pin != pin)
            next.append(r);
    if (next.size() == list.size())
        return false;
    if (!save(next, error))
        return false;
    list = next;
    emit changed();
    return true;
}

} // namespace net
} // namespace collab
} // namespace qb
