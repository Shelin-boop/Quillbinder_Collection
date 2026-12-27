#include "core/collab/ServerKeys.h"

#include "core/collab/net/DeviceIdentity.h"

namespace qb {
namespace collab {
namespace serverkeys {

QByteArray proofText(const QString &device, const QString &fingerprint)
{
    return "Quillbinder server key 1\n" + device.toUtf8() + '\n' + fingerprint.toUtf8() + '\n';
}

crypto::ServerKey make(const net::DeviceIdentity &identity, const QString &name, const QString &fingerprint, const QByteArray &publicKey)
{
    crypto::ServerKey k;
    k.device = identity.deviceId();
    k.name = name;
    k.fingerprint = fingerprint;
    k.publicKey = publicKey;
    k.proof = identity.sign(proofText(k.device, fingerprint));
    return k;
}

bool isProven(const crypto::ServerKey &key, const QByteArray &devicePublicKey)
{
    return !devicePublicKey.isEmpty() && !key.proof.isEmpty() && net::DeviceIdentity::deviceIdOfPin(net::DeviceIdentity::pinOfPublicKey(devicePublicKey)) == key.device
        && net::DeviceIdentity::verify(devicePublicKey, proofText(key.device, key.fingerprint), key.proof);
}

bool take(const QString &folder, const std::function<QByteArray(const QString &)> &keyOf, QStringList *missing)
{
    const crypto::ProjectSettings s = crypto::settingsOf(folder);
    for (const crypto::ServerKey &k : s.recipients.servers) {
        // (also one that is in the ring already: it may have come there for another project, and says nothing about who put it here)
        if (isProven(k, keyOf(k.device)) && crypto::takePublicKey(k.fingerprint, k.publicKey))
            continue;
        if (missing)
            *missing << k.name;
    }
    return !s.recipients.servers.isEmpty();
}

bool takeOwners(const QString &folder, QString *error)
{
    const QHash<QString, QByteArray> keys = crypto::ownersKeys(folder);
    for (const QString &f : crypto::settingsOf(folder).recipients.owners())
        if (!crypto::takePublicKey(f, keys.value(f), error))
            return false;
    return true;
}

} // namespace serverkeys
} // namespace collab
} // namespace qb
