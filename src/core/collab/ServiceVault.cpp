// The service of a device and the locks of a server's encrypted projects (0.112.0): what the device answers when the server asks
// (core/collab/ServerLocks.h has the words that go to and fro).
#include "core/collab/Service.h"

#include "core/collab/ServerKeys.h"
#include "core/collab/ServerLocks.h"
#include "core/collab/net/ByteStream.h"
#include "core/collab/net/TlsLink.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"

#include <QJsonArray>
#include <QTcpSocket>

#include <algorithm>

namespace qb {
namespace collab {

using net::TlsLink;
namespace pk = crypto::projectkeys;

namespace {
constexpr qint64 kNotHeardMs = 60000, kMostPauseMs = 300000;
constexpr qsizetype kMostMessage = 64 * 1024;
const QString kChange = QStringLiteral("change");

// the public part of one of the writer's keys
QJsonObject keyJson(const QString &fingerprint)
{
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    const crypto::KeyRing &ring = crypto::KeyRing::device();
    const QByteArray key = ring.exportPublicKey(fingerprint);
    if (key.isEmpty())
        return {};
    return {{QStringLiteral("fingerprint"), fingerprint}, {QStringLiteral("name"), ring.key(fingerprint).userId}, {QStringLiteral("publicKey"), QString::fromLatin1(key)}};
}
} // namespace

Service::VaultInfo Service::vaultOf(const QString &server) const
{
    VaultInfo v;
    if (m_peers)
        for (const net::PeerRecord &r : m_peers->peers())
            if (!server.isEmpty() && r.vaultOf == server)
                v.peer = r.deviceId();
    const VaultState s = m_vaults.value(server);
    v.heard = s.heard;
    v.open = s.open;
    v.ticked = s.ticked;
    return v;
}

crypto::ServerKey Service::serverKeyOf(const QString &peer) const
{
    crypto::ServerKey k;
    if (m_peers)
        for (const net::PeerRecord &r : m_peers->peers())
            if (r.deviceId() == peer && !r.vaultOf.isEmpty()) {
                k.device = peer;
                k.name = r.name;
                k.fingerprint = r.vaultFingerprint;
                k.publicKey = r.vaultKey;
                k.proof = r.vaultProof;
            }
    return k;
}

QJsonObject Service::vaultAnswer(TlsLink *link, const QJsonObject &vault)
{
    net::PeerRecord server;
    if (!m_peers->find(link->peer().pin, &server) || !server.vaultOf.isEmpty())
        return {};
    const QString id = server.deviceId();
    VaultState s = m_vaults.value(id);
    s.heard = true;
    s.heardAt = m_clock ? m_clock->now() : 0;
    s.pause = kNotHeardMs;
    s.open = vault.value(QStringLiteral("open")).toBool();
    s.ticked = vault.value(QStringLiteral("ticked")).toBool(true);
    bool atHome = false;
    if (const auto *tcp = qobject_cast<const net::TcpStream *>(link->stream())) // (over the internet: another kind of stream)
        atHome = serverlocks::isAtHome(tcp->socket()->localAddress(), tcp->socket()->peerAddress());
    if (const QJsonObject peer = vault.value(QStringLiteral("peer")).toObject(); !peer.isEmpty())
        takeVaultPeer(server, link->peer().address, peer, &s);
    QJsonArray answers;
    for (const QJsonValue &v : vault.value(QStringLiteral("asks")).toArray()) {
        if (answers.size() >= 4)
            break;
        if (const QJsonObject a = vaultAnswerOne(server, atHome, v.toObject(), &s); !a.isEmpty())
            answers.append(a);
    }
    // (what was asked while the locks were closed is over when they are open. 0.115.0: a change of the locks is asked for while they are open, and it is
    // over when the server does not ask for it any more: another device has answered, or it was taken back on the page)
    const auto asks = vault.value(QStringLiteral("asks")).toArray();
    const bool change = std::any_of(asks.begin(), asks.end(), [](const QJsonValue &v) { return v.toObject().value(QStringLiteral("kind")).toString() == kChange; });
    for (auto it = s.talks.begin(); it != s.talks.end(); ++it)
        if ((it.key() == kChange ? !change : s.open) && std::exchange(it->asking, false))
            emit vaultAskEnded(id, it.key());
    m_vaults.insert(id, s);
    QJsonObject o;
    if (!answers.isEmpty())
        o.insert(QStringLiteral("answers"), answers);
    if (const QString peer = vaultOf(id).peer; !peer.isEmpty())
        o.insert(QStringLiteral("knows"), peer);
    // 0.113.0: which key is this device's own, so that the server asks for it anew when it is another one
    if (const QString own = pk::deviceKey().fingerprint; !own.isEmpty())
        o.insert(QStringLiteral("deviceKey"), own);
    o.insert(QStringLiteral("knowsAsks"), QJsonArray{kChange}); // 0.115.0
    return o;
}

QJsonObject Service::vaultAnswerOne(const net::PeerRecord &server, bool atHome, const QJsonObject &ask, VaultState *s)
{
    if (pk::deviceKeyBusy()) // (another question waits for the key store just now: no answer yet, and the server asks again)
        return {};
    const QString kind = ask.value(QStringLiteral("kind")).toString(), nonce = ask.value(QStringLiteral("nonce")).toString();
    QJsonObject o{{QStringLiteral("kind"), kind}, {QStringLiteral("nonce"), nonce}};
    const auto with = [&o](const char *state) {
        o.insert(QStringLiteral("state"), QLatin1String(state));
        return o;
    };
    if (kind == QLatin1String("keys")) {
        const crypto::keyfolder::Roles roles = crypto::keyfolder::roles();
        const QJsonObject writer = roles.complete() ? keyJson(roles.mine) : QJsonObject(), recovery = roles.complete() ? keyJson(roles.recovery) : QJsonObject();
        QJsonObject keys;
        if (!writer.isEmpty() && !recovery.isEmpty())
            keys = {{QStringLiteral("writer"), writer}, {QStringLiteral("recovery"), recovery}};
        // 0.113.0: the device's own key opens the locks. It is made here when there is none yet; only its public part is told, so it may be locked now.
        if (pk::deviceKey().fingerprint.isEmpty())
            pk::readyDeviceKey();
        if (const QString own = pk::deviceKey().fingerprint; !own.isEmpty())
            if (const QJsonObject device = keyJson(own); !device.isEmpty())
                keys.insert(QStringLiteral("device"), device);
        if (keys.isEmpty())
            return with("nokey");
        o.insert(QStringLiteral("keys"), keys);
        return with("given");
    }
    // (what the writer is always asked: 0.115.0, a change of the locks as well)
    const bool change = kind == kChange, asked = change || kind == QLatin1String("emergency");
    if ((!asked && kind != QLatin1String("open")) || nonce.isEmpty())
        return {};
    const QString id = server.deviceId();
    QString writer = ask.value(QStringLiteral("writer")).toString();
    VaultTalk &t = s->talks[kind];
    if (t.nonce != nonce) {
        if (t.asking)
            emit vaultAskEnded(id, kind);
        t = VaultTalk();
        t.nonce = nonce;
        t.change = serverlocks::LockChange::fromJson(ask.value(QStringLiteral("what")).toObject());
    }
    const auto askWriter = [&](const QString &needsKey) {
        t.asking = true;
        t.needsKey = needsKey;
        // (later: the question is a window, and this is the middle of an answer)
        QMetaObject::invokeMethod(this, [this, id, name = server.name, kind, needsKey] { emit vaultAsked(id, name, kind, needsKey); }, Qt::QueuedConnection);
        return with("asking");
    };
    bool has = false, open = false;
    const bool own = !writer.isEmpty() && writer == pk::deviceKey().fingerprint; // 0.113.0
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        has = crypto::KeyRing::device().hasSecret(writer);
        if (const QString recovery = ask.value(QStringLiteral("recovery")).toString(); !has && asked && crypto::KeyRing::device().hasSecret(recovery)) {
            writer = recovery; // (the writer's key is lost, and the recovery key was brought to this device)
            has = true;
        }
        open = has && crypto::KeyRing::device().isUnlocked(writer);
    }
    if (!has)
        return with("nokey");
    if (t.refused || (!asked && s->refusedOpen))
        return with("refused");
    if (t.asking)
        return with("asking");
    if (!t.allowed && (asked || !atHome))
        return askWriter(QString());
    if (own && !open && t.toldLocked) // (the key store did not answer; it is tried again when the writer presses the button of the question)
        return with("locked");
    if (own ? !pk::readyDeviceKey() : !crypto::unlockWithKept(writer))
        return t.toldLocked ? with("locked") : (t.toldLocked = true, askWriter(writer));
    const QByteArray message = ask.value(QStringLiteral("message")).toString().toLatin1();
    QByteArray text;
    crypto::Error e = crypto::Error::Damaged;
    if (!message.isEmpty() && message.size() <= kMostMessage) {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        text = crypto::KeyRing::device().decrypt(message, &e, kMostMessage);
    }
    if (!open && !own)
        vault::lockWhenIdle(writer);
    QByteArray secret = serverlocks::fromText(change ? serverlocks::Purpose::Change : asked ? serverlocks::Purpose::Emergency : serverlocks::Purpose::Share, text, ask.value(QStringLiteral("id")).toString(), id);
    crypto::wipe(text);
    if (e != crypto::Error::None || secret.isEmpty()) // (not for this server, or damaged: never told what was in it)
        return with("nokey");
    o.insert(QStringLiteral("secret"), QString::fromLatin1(secret.toBase64()));
    crypto::wipe(secret);
    return with("given");
}

QList<Service::VaultQuestion> Service::vaultQuestions() const
{
    QList<VaultQuestion> l;
    if (!m_peers)
        return l;
    for (const net::PeerRecord &r : m_peers->peers())
        if (const auto v = m_vaults.constFind(r.deviceId()); v != m_vaults.constEnd())
            for (auto it = v->talks.constBegin(); it != v->talks.constEnd(); ++it)
                if (it->asking)
                    l.append({r.deviceId(), r.name, it.key(), it->needsKey, it->change});
    return l;
}

void Service::answerVault(const QString &server, const QString &kind, bool allow)
{
    const auto it = m_vaults.find(server);
    if (it == m_vaults.end() || !it->talks.contains(kind))
        return;
    VaultTalk &t = it->talks[kind];
    if (!t.asking)
        return;
    t.asking = false;
    t.allowed = allow;
    t.refused = !allow;
    if ((allow && kind != kChange) || kind == QLatin1String("open")) // (an Emergency Opening that was allowed takes an earlier no back)
        it->refusedOpen = !allow;
    emit vaultAskEnded(server, kind);
    // (the server asks again as soon as this device asks it for its projects)
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.deviceId() == server)
            fetchFrom(r, addressesOfPeer(r));
}

// The server hosts encrypted projects under another name, which exists only while the locks are open: it is told here, by the name that
// this device was paired with. A second one never takes the place of the first in silence.
void Service::takeVaultPeer(const net::PeerRecord &server, const QString &address, const QJsonObject &peer, VaultState *s)
{
    serverlocks::VaultPeer v;
    if (!serverlocks::VaultPeer::fromJson(peer, &v))
        return;
    const QByteArray pin = net::DeviceIdentity::pinOfPublicKey(v.publicKey);
    if (pin == m_id->pin() || pin == server.pin)
        return;
    const QString id = server.deviceId();
    for (const net::PeerRecord &r : m_peers->peers())
        if (r.vaultOf == id && r.pin != pin) {
            if (!std::exchange(s->toldOther, true))
                emit notice(tr("\"%1\" has another key for encrypted projects now, and this device does not use it. If you have set up its locks anew, remove \"%1\" "
                               "from the devices of Live Sync and pair it again. If it was not you, somebody knows the password of its page.").arg(server.name));
            return;
        }
    net::PeerRecord r;
    if (m_peers->find(pin, &r) && r.vaultOf != id) // (a device that was paired by itself, or belongs to another server)
        return;
    const net::PeerRecord before = r;
    r.pin = pin;
    r.publicKey = v.publicKey;
    r.name = v.name;
    r.discoveryKey = v.announce;
    r.myKey = v.mine;
    r.server = true;
    r.vaultOf = id;
    r.vaultFingerprint = v.key.fingerprint;
    r.vaultKey = v.key.publicKey;
    r.vaultProof = v.key.proof;
    if (const QHostAddress at(address); !at.isNull()) {
        bool v4 = false;
        const quint32 n = at.toIPv4Address(&v4);
        learnAddress(r.deviceId(), v4 ? QHostAddress(n).toString() : at.toString(), v.port);
    }
    if (before.vaultOf == r.vaultOf && before.name == r.name && before.discoveryKey == r.discoveryKey && before.myKey == r.myKey && before.vaultFingerprint == r.vaultFingerprint
        && before.vaultKey == r.vaultKey && before.vaultProof == r.vaultProof)
        return;
    if (m_peers->add(r))
        emit devicesChanged();
}

// A server that starts asks its devices by itself, as far as it knows where they are. So that it does, every device calls each of its
// servers once when it starts and when it was let in there. One that knows of a server's locks and did not hear of it for a while calls
// again, seldom.
void Service::tickVaults()
{
    if (m_cfg.server || !m_clock)
        return;
    const qint64 now = m_clock->now();
    const QList<net::PeerRecord> all = m_peers->peers();
    for (const net::PeerRecord &r : all) {
        if (!r.server || r.legacy || !r.vaultOf.isEmpty())
            continue;
        VaultState &s = m_vaults[r.deviceId()];
        if (s.pause > 0) {
            const bool knows = std::any_of(all.begin(), all.end(), [id = r.deviceId()](const net::PeerRecord &x) { return x.vaultOf == id; });
            if (!knows || (s.heard && now - s.heardAt < kNotHeardMs) || now - s.askedAt < s.pause)
                continue;
        }
        s.askedAt = now;
        s.pause = std::clamp(s.pause * 2, kNotHeardMs, kMostPauseMs);
        fetchFrom(r, addressesOfPeer(r));
    }
}

} // namespace collab
} // namespace qb
