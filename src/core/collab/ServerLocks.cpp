#include "core/collab/ServerLocks.h"

#include "core/Platform.h"
#include "core/TestSwitches.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/net/DeviceIdentity.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRegularExpression>

namespace qb {
namespace collab {
namespace serverlocks {

namespace {
QString nameOf(Purpose p)
{
    return p == Purpose::Share  ? QStringLiteral("quillbinder server lock share")
        : p == Purpose::Change ? QStringLiteral("quillbinder server change of the locks")
                               : QStringLiteral("quillbinder server emergency opening");
}
// (nothing may be missing in the question without a word: a device that calls itself " ", or the last ones of very many)
QStringList namesIn(const QJsonObject &o, const char *name)
{
    QStringList l;
    const QJsonArray a = o.value(QLatin1String(name)).toArray();
    for (const QJsonValue &v : a) {
        if (l.size() == 20) {
            l << QLatin1Char('+') + QString::number(a.size() - l.size());
            break;
        }
        const QString s = v.toString().simplified().left(100);
        l << (s.isEmpty() ? QStringLiteral("?") : s);
    }
    return l;
}
QByteArray b64(const QJsonObject &o, const char *name) { return QByteArray::fromBase64(o.value(QLatin1String(name)).toString().toLatin1()); }
QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }
} // namespace

QByteArray toText(Purpose purpose, const QString &locks, const QString &server, const QByteArray &secret)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("for"), nameOf(purpose)}, {QStringLiteral("v"), 1}, {QStringLiteral("locks"), locks}, {QStringLiteral("server"), server},
                                     {QStringLiteral("secret"), b64(secret)}}).toJson(QJsonDocument::Compact);
}

QByteArray fromText(Purpose purpose, const QByteArray &text, const QString &locks, const QString &server)
{
    const QJsonObject o = QJsonDocument::fromJson(text).object();
    if (o.value(QStringLiteral("for")).toString() != nameOf(purpose) || o.value(QStringLiteral("v")).toInt() != 1 || locks.isEmpty()
        || o.value(QStringLiteral("locks")).toString() != locks || server.isEmpty() || o.value(QStringLiteral("server")).toString() != server)
        return QByteArray();
    const QByteArray s = b64(o, "secret");
    return s.size() == 32 ? s : QByteArray();
}

QJsonObject LockChange::toJson() const
{
    return {{QStringLiteral("locks"), QJsonArray::fromStringList(locks)}, {QStringLiteral("devices"), QJsonArray::fromStringList(devices)},
            {QStringLiteral("added"), QJsonArray::fromStringList(added)}, {QStringLiteral("removed"), QJsonArray::fromStringList(removed)}};
}

LockChange LockChange::fromJson(const QJsonObject &o) { return {namesIn(o, "locks"), namesIn(o, "devices"), namesIn(o, "added"), namesIn(o, "removed")}; }

QJsonObject VaultPeer::toJson() const
{
    return {{QStringLiteral("key"), b64(publicKey)}, {QStringLiteral("name"), name}, {QStringLiteral("port"), int(port)},
            {QStringLiteral("announce"), b64(announce)}, {QStringLiteral("mine"), b64(mine)},
            {QStringLiteral("fingerprint"), key.fingerprint}, {QStringLiteral("openpgp"), QString::fromLatin1(key.publicKey)}, {QStringLiteral("proof"), b64(key.proof)}};
}

bool VaultPeer::fromJson(const QJsonObject &o, VaultPeer *out)
{
    VaultPeer v;
    v.publicKey = b64(o, "key");
    v.name = o.value(QStringLiteral("name")).toString().left(100);
    const int port = o.value(QStringLiteral("port")).toInt();
    v.port = quint16(port);
    v.announce = b64(o, "announce");
    v.mine = b64(o, "mine");
    if (v.publicKey.isEmpty() || port < 1 || port > 65535 || v.announce.size() != 16 || v.mine.size() != 16 || v.name.isEmpty())
        return false;
    v.key.device = net::DeviceIdentity::deviceIdOfPin(net::DeviceIdentity::pinOfPublicKey(v.publicKey));
    v.key.name = v.name;
    v.key.fingerprint = o.value(QStringLiteral("fingerprint")).toString();
    v.key.publicKey = o.value(QStringLiteral("openpgp")).toString().toLatin1();
    v.key.proof = b64(o, "proof");
    if (!serverkeys::isProven(v.key, v.publicKey))
        return false;
    *out = v;
    return true;
}

bool isAtHome(const QHostAddress &localIn, const QHostAddress &peerIn)
{
    if (QB_TEST_ENV_SET("QB_TEST_AWAY"))
        return false;
    const auto plain = [](const QHostAddress &a) { // (::ffff:192.168.1.2 is 192.168.1.2)
        bool v4 = false;
        const quint32 n = a.toIPv4Address(&v4);
        return v4 ? QHostAddress(n) : a;
    };
    const QHostAddress local = plain(localIn), peer = plain(peerIn);
    if (local.isNull() || peer.isNull())
        return false;
    if (local.isLoopback() && peer.isLoopback()) // the server runs on this very computer
        return true;
    // (made by a VPN or a container program; and a mobile network, whose other users can have addresses beside this device's own)
    static const QRegularExpression made(QStringLiteral("(^|[^a-z])(tun|tap|wg|ppp|utun|ipsec|zt|veth|docker|virbr|vmnet|vboxnet|br-|tailscale|zerotier|nordlynx|hamachi|rmnet|ccmni|pdp|wwan|wwp)|vpn|wireguard|openvpn"),
                                         QRegularExpression::CaseInsensitiveOption);
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        if (!(i.flags() & QNetworkInterface::IsUp) || (i.flags() & (QNetworkInterface::IsLoopBack | QNetworkInterface::IsPointToPoint)))
            continue;
        // (Windows: the names say little there, "Ethernet 3" can be a VPN's adapter, and those of WireGuard and OpenVPN have a type that Qt
        // does not know: Windows itself is asked what is hardware)
        const auto type = i.type();
        if ((type != QNetworkInterface::Ethernet && type != QNetworkInterface::Wifi) || !platform::isNetworkHardware(i.index()))
            continue;
        if (made.match(i.name()).hasMatch() || made.match(i.humanReadableName()).hasMatch())
            continue;
        for (const QNetworkAddressEntry &a : i.addressEntries())
            if (a.ip() == local && a.prefixLength() > 0 && a.prefixLength() < (local.protocol() == QAbstractSocket::IPv4Protocol ? 32 : 128)
                && peer.isInSubnet(a.ip(), a.prefixLength()))
                return true;
    }
    return false;
}

} // namespace serverlocks
} // namespace collab
} // namespace qb
