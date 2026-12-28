#include "Token.h"
#include "LockBox.h"

#include "core/crypto/OpenPgp.h"
#include "core/third_party/monocypher/monocypher.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QUdpSocket>

#include <algorithm>

using namespace qb;

namespace qbns {

namespace {
const uint8_t *u(const QByteArray &b) { return reinterpret_cast<const uint8_t *>(b.constData()); }
uint8_t *u(QByteArray &b) { return reinterpret_cast<uint8_t *>(b.data()); }

QByteArray head(char type) { return QByteArray("QBTK\x01", 5) + type; }
QByteArray hmac(const QByteArray &key, const QByteArray &text) { return QMessageAuthenticationCode::hash(text, key, QCryptographicHash::Sha256); }

// secret · point; empty when the point is one of the few that make every secret alike
QByteArray times(const QByteArray &secret, const QByteArray &point)
{
    QByteArray out(32, 0);
    crypto_x25519(u(out), u(secret), u(point));
    return out == QByteArray(32, 0) ? QByteArray() : out;
}
QByteArray publicOf(const QByteArray &secret)
{
    QByteArray out(32, 0);
    crypto_x25519_public_key(u(out), u(secret));
    return out;
}

// the text in front of the mac, when the packet has the kind and the length and the mac is right
bool isSigned(const QByteArray &packet, char type, qsizetype size, const QByteArray &auth)
{
    if (packet.size() != size || !packet.startsWith(head(type)))
        return false;
    const QByteArray mac = hmac(auth, packet.left(size - 32));
    return crypto_verify32(u(mac), u(packet) + size - 32) == 0;
}
} // namespace

QByteArray Token::id() const { return QCryptographicHash::hash(publicKey, QCryptographicHash::Sha256).left(8); }
QString Token::name() const { return QString::fromLatin1(id().left(2).toHex('-').toUpper()); }

namespace tokenwire {

Hello Hello::make(const QByteArray &server) { return {randomBytes(16), server.leftJustified(16, '\0', true), randomBytes(32)}; }

QByteArray Hello::packet() const { return head(1) + nonce + server + publicOf(secret) + QByteArray(26, '\0'); }

Token tokenOf(const Hello &h, const QByteArray &packet)
{
    Token t;
    if (packet.size() != 86 || packet.mid(6, 16) != h.nonce)
        return t;
    const QByteArray key = packet.mid(22, 32);
    QByteArray common = times(h.secret, key);
    if (common.isEmpty())
        return t;
    const QByteArray auth = hmac(common, "Quillbinder token 1 pair" + h.nonce + h.server + publicOf(h.secret) + key);
    crypto::wipe(common);
    if (!isSigned(packet, 2, 86, auth))
        return t;
    t.publicKey = key;
    t.auth = auth;
    return t;
}

QByteArray makePacket(const Hello &h, const Token &t)
{
    const QByteArray p = head(3) + h.nonce + t.id();
    return p + hmac(t.auth, p);
}

bool isDone(const Hello &h, const Token &t, const QByteArray &packet) { return packet.mid(6, 24) == h.nonce + t.id() && isSigned(packet, 4, 62, t.auth); }

Lock newLock(const Token &t)
{
    QByteArray c = randomBytes(32);
    const Lock l{publicOf(c), times(c, t.publicKey)};
    crypto::wipe(c);
    return l;
}

Question ask(const Token &t, const QByteArray &point)
{
    Question q;
    q.nonce = randomBytes(16);
    q.blind = randomBytes(32);
    const QByteArray p = head(5) + t.id() + q.nonce + times(q.blind, point);
    q.packet = p + hmac(t.auth, p);
    return q;
}

QByteArray sharedOf(const Token &t, const Question &q, const QByteArray &packet)
{
    if (packet.mid(6, 24) != t.id() + q.nonce || !isSigned(packet, 6, 94, t.auth))
        return QByteArray();
    QByteArray out(32, 0);
    crypto_x25519_inverse(u(out), u(q.blind), u(packet) + 30);
    return out;
}

} // namespace tokenwire

using namespace tokenwire;

// ---------------------------------------------------------------- over the network

TokenLink::TokenLink(const Config &config, QObject *parent) : QObject(parent), m_cfg(config)
{
    m_again.setInterval(m_cfg.againMs);
    connect(&m_again, &QTimer::timeout, this, &TokenLink::sendAgain);
    for (QTimer *t : {&m_askEnd, &m_pairEnd, &m_others})
        t->setSingleShot(true);
    connect(&m_askEnd, &QTimer::timeout, this, [this] {
        for (Open &o : m_asks)
            crypto::wipe(o.question.blind);
        m_asks.clear();
        emit asked(m_tag);
    });
    connect(&m_pairEnd, &QTimer::timeout, this, [this] { endPairing(Pairing::NotFound); });
    connect(&m_others, &QTimer::timeout, this, [this] {
        if (m_found.size() != 1)
            return endPairing(Pairing::Several);
        m_making = true;
        sendAgain();
    });
}

TokenLink::~TokenLink() { stop(); }

bool TokenLink::isAddress(const QString &address)
{
    static const QHostAddress::NetworkLayerProtocol v4 = QHostAddress::IPv4Protocol;
    const QHostAddress a(address);
    return a.protocol() == v4 && a.toString() == address && (a.isPrivateUse() || a.isLinkLocal() || a.isLoopback());
}

bool TokenLink::ready()
{
    if (m_socket)
        return true;
    auto s = std::make_unique<QUdpSocket>();
    const QHostAddress at(m_cfg.onlyLoopback ? QHostAddress::LocalHost : QHostAddress::AnyIPv4);
    if (!s->bind(at, m_cfg.ownPort, QUdpSocket::DontShareAddress) && !s->bind(at, 0))
        return false;
    m_socket = std::move(s);
    connect(m_socket.get(), &QUdpSocket::readyRead, this, &TokenLink::read);
    return true;
}

void TokenLink::sendTo(const QByteArray &packet, const QString &address, bool everywhere)
{
    if (!m_socket)
        return;
    if (!address.isEmpty())
        m_socket->writeDatagram(packet, QHostAddress(address), m_cfg.tokenPort);
    if (!everywhere)
        return;
    if (m_cfg.onlyLoopback) {
        m_socket->writeDatagram(packet, QHostAddress(QStringLiteral("127.255.255.255")), m_cfg.tokenPort);
        return;
    }
    // (every network this computer is in; the NAS may have two, and those of its containers)
    for (const QNetworkInterface &ni : QNetworkInterface::allInterfaces()) {
        const auto f = ni.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning) || (f & QNetworkInterface::IsLoopBack) || !(f & QNetworkInterface::CanBroadcast))
            continue;
        for (const QNetworkAddressEntry &e : ni.addressEntries())
            if (e.ip().protocol() == QHostAddress::IPv4Protocol && !e.broadcast().isNull())
                m_socket->writeDatagram(packet, e.broadcast(), m_cfg.tokenPort);
    }
}

void TokenLink::sendAgain()
{
    if (m_asks.isEmpty() && m_pairing != Pairing::Looking) {
        m_again.stop();
        return;
    }
    // (the first time only where the token was: that is enough on most days, and the network stays quiet)
    for (const Open &o : std::as_const(m_asks))
        sendTo(o.question.packet, o.token.address, m_round > 0 || o.token.address.isEmpty());
    ++m_round;
    if (m_pairing != Pairing::Looking)
        return;
    if (m_making)
        sendTo(makePacket(m_hello, m_found.first().token), m_found.first().from.toString(), false);
    else
        sendTo(m_hello.packet(), m_typed, true);
}

void TokenLink::read()
{
    while (m_socket && m_socket->hasPendingDatagrams()) {
        const QNetworkDatagram d = m_socket->receiveDatagram(256);
        const QByteArray p = d.data();
        const QHostAddress from(d.senderAddress().toIPv4Address());
        if (p.size() < 62 || !p.startsWith("QBTK\x01"))
            continue;
        const char type = p.at(5);
        if (type == 2 && m_pairing == Pairing::Looking && !m_making) {
            const Token t = tokenOf(m_hello, p);
            if (t.isValid() && std::none_of(m_found.cbegin(), m_found.cend(), [&](const Found &f) { return f.token.publicKey == t.publicKey; })) {
                m_found.append({t, from});
                if (!m_others.isActive())
                    m_others.start(m_cfg.othersMs);
            }
        } else if (type == 4 && m_making && isDone(m_hello, m_found.first().token, p)) {
            Token t = m_found.first().token;
            t.address = from.toString();
            endPairing(Pairing::Done);
            emit paired(t);
        } else if (type == 6) {
            for (qsizetype i = 0; i < m_asks.size(); ++i) {
                QByteArray shared = sharedOf(m_asks.at(i).token, m_asks.at(i).question, p);
                if (shared.isEmpty())
                    continue;
                Open o = m_asks.takeAt(i);
                crypto::wipe(o.question.blind);
                const int tag = m_tag, round = m_asks.isEmpty();
                if (round)
                    m_askEnd.stop();
                emit answered(tag, o.token.id(), shared, from.toString());
                crypto::wipe(shared);
                if (round && m_asks.isEmpty())
                    emit asked(tag);
                break;
            }
        }
    }
}

void TokenLink::ask(int tag, const QList<Ask> &tokens)
{
    for (Open &o : m_asks)
        crypto::wipe(o.question.blind);
    m_asks.clear();
    m_tag = tag;
    m_round = 0;
    for (const Ask &a : tokens)
        if (a.token.isValid() && a.point.size() == 32)
            m_asks.append({a.token, tokenwire::ask(a.token, a.point)});
    m_askEnd.start(m_asks.isEmpty() || !ready() ? 0 : m_cfg.askMs);
    if (m_asks.isEmpty() || !m_socket)
        return;
    m_again.start();
    sendAgain();
}

void TokenLink::pair(const QByteArray &server, const QString &address)
{
    endPairing(Pairing::None);
    if (!ready())
        return setPairing(Pairing::NoNetwork);
    m_hello = Hello::make(server);
    m_typed = isAddress(address) ? address : QString();
    m_pairing = Pairing::Looking;
    m_pairEnd.start(m_cfg.pairMs);
    m_again.start();
    m_round = std::max(m_round, 1);
    sendAgain();
    emit pairingChanged();
}

void TokenLink::endPairing(Pairing p)
{
    m_pairEnd.stop();
    m_others.stop();
    m_making = false;
    m_found.clear();
    crypto::wipe(m_hello.secret);
    m_hello = Hello();
    setPairing(p);
}

void TokenLink::setPairing(Pairing p)
{
    if (std::exchange(m_pairing, p) != p)
        emit pairingChanged();
}

void TokenLink::stopPairing()
{
    if (m_pairing != Pairing::None)
        endPairing(Pairing::None);
}

void TokenLink::stop()
{
    for (Open &o : m_asks)
        crypto::wipe(o.question.blind);
    m_asks.clear();
    m_askEnd.stop();
    m_again.stop();
    stopPairing();
    if (m_socket) { // (this may come out of what the socket itself has just reported)
        m_socket->close();
        m_socket.release()->deleteLater();
    }
}

} // namespace qbns
