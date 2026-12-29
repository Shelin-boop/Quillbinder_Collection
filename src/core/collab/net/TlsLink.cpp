// The TLS 1.3 link and the listener of Live Sync: see TlsLink.h.
#include "core/collab/net/TlsLink.h"

#include "core/TestSwitches.h"

#include <cstdio>
#include "core/collab/net/RunningTime.h"
#include "core/collab/net/TlsInternal.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QTimer>

#ifdef QB_HAVE_BOTAN_TLS
#include <botan/credentials_manager.h>
#include <botan/ec_group.h>
#include <botan/ecdsa.h>
#include <botan/tls.h>
#include <botan/tls_exceptn.h>
#include <botan/tls_policy.h>
#include <botan/tls_session_manager_noop.h>
#include <botan/x509cert.h>
#endif

namespace qb {
namespace collab {
namespace net {

using Trust = PeerInfo::Trust;

// ---- trust policies ----

static std::function<QList<TrustPolicy::KnockKey>()> peerKeys(const PeerStore *peers)
{
    return [peers] {
        QList<TrustPolicy::KnockKey> l;
        if (peers)
            for (const PeerRecord &r : peers->peers()) {
                const QByteArray sec = r.pairSecret();
                if (!sec.isEmpty())
                    l.append({sec, r.pin});
            }
        return l;
    };
}

TrustPolicy TrustPolicy::paired(const PeerStore *peers)
{
    TrustPolicy p;
    p.decide = [peers](const QByteArray &pin, bool isServer) {
        if (peers && peers->contains(pin))
            return Trust::Paired;
        return isServer ? Trust::Unknown : Reject;
    };
    p.knockKeys = peerKeys(peers);
    return p;
}

TrustPolicy TrustPolicy::pairing(std::function<bool()> open)
{
    TrustPolicy p;
    p.decide = [open](const QByteArray &, bool isServer) {
        if (open && !open())
            return isServer ? Trust::Unknown : Reject;
        return Trust::Pairing;
    };
    p.asksPairing = true;
    p.pairingOpen = open ? open : std::function<bool()>([] { return true; });
    return p;
}

TrustPolicy TrustPolicy::pairedOrPairing(const PeerStore *peers, std::function<bool()> windowOpen)
{
    TrustPolicy p;
    p.decide = [peers, windowOpen](const QByteArray &pin, bool isServer) {
        if (peers && peers->contains(pin))
            return Trust::Paired;
        if (windowOpen && windowOpen())
            return Trust::Pairing;
        return isServer ? Trust::Unknown : Reject;
    };
    p.knockKeys = peerKeys(peers);
    p.pairingOpen = windowOpen;
    return p;
}

TrustPolicy TrustPolicy::pinned(const QByteArray &pin, const PeerStore *peers)
{
    TrustPolicy p;
    p.decide = [pin](const QByteArray &seen, bool) { return seen == pin ? Trust::Paired : Reject; };
    p.acceptOwnPin = [] { return true; };
    p.knockKeys = [pin, peers] {
        QList<KnockKey> l;
        PeerRecord r;
        if (peers && peers->find(pin, &r) && !r.pairSecret().isEmpty())
            l.append({r.pairSecret(), pin});
        l.append({DeviceIdentity::pinSecret(pin), QByteArray()});
        return l;
    };
    return p;
}

TrustPolicy TrustPolicy::joining(const QByteArray &secret)
{
    TrustPolicy p;
    p.decide = [](const QByteArray &, bool isServer) { return isServer ? Trust::Unknown : Trust::Pairing; };
    p.asksPairing = true;
    p.joinSecret = secret;
    return p;
}

QByteArray joinKnockMac(const QByteArray &secret, const QByteArray &binding)
{
    return QMessageAuthenticationCode::hash(QByteArrayLiteral("QB-LS-JOIN1 ") + binding, secret, QCryptographicHash::Sha256);
}

#ifndef QB_HAVE_BOTAN_TLS

// a build without Botan TLS: a link that fails at once
struct TlsLink::Impl {};
bool TlsLink::available() { return false; }
TlsLink::TlsLink(QTcpSocket *socket, Role r, DeviceIdentity *self, TrustPolicy trust, QObject *parent)
    : TlsLink(new TcpStream(socket), r, self, std::move(trust), parent)
{
}
TlsLink::TlsLink(ByteStream *stream, Role r, DeviceIdentity *, TrustPolicy, QObject *parent) : Link(parent), sock(stream), role(r)
{
    sock->setParent(this);
    QTimer::singleShot(0, this, [this] { failWith(QStringLiteral("NO_TLS")); });
}
TlsLink::~TlsLink() = default;
TlsLink *TlsLink::connectTo(const QString &, quint16, DeviceIdentity *self, TrustPolicy trust, QObject *parent)
{
    return new TlsLink(new QTcpSocket, Role::Client, self, std::move(trust), parent);
}
bool TlsLink::send(const Frame &) { return false; }
qint64 TlsLink::bytesWaiting() const { return 0; }
void TlsLink::close(const QString &c) { failWith(c); }
void TlsLink::setTimeouts(int, int) {}
void TlsLink::setClock(std::function<qint64()>) {}
void TlsLink::setState(State s)
{
    st = s;
    emit stateChanged(s);
}
void TlsLink::failWith(const QString &c)
{
    if (st == State::Closed)
        return;
    code = c;
    setState(State::Closed);
    emit closed(c);
}
void TlsLink::sendBytesForTest(const QByteArray &) {}
void TlsLink::onConnected() {}
void TlsLink::onReadyRead() {}
void TlsLink::onSocketClosed() {}
void TlsLink::activated() {}
void TlsLink::onFrames(const QList<Frame> &) {}
void TlsLink::sendIdentity() {}
void TlsLink::sendHello() {}
void TlsLink::onAuthFrame(const Frame &) {}
QByteArray TlsLink::tlsPeerCertificate() const { return QByteArray(); }
void TlsLink::sendRaw(const Frame &) {}

#else

namespace {

// the key this side shows in the TLS handshake: made for this connection alone (LIVESYNC-5)
class Creds : public Botan::Credentials_Manager {
public:
    explicit Creds(DeviceIdentity::Impl *id) : id(id) {}
    std::vector<Botan::X509_Certificate> cert_chain(const std::vector<std::string> &, const std::vector<Botan::AlgorithmIdentifier> &,
                                                    const std::string &, const std::string &) override
    {
        return {*id->cert};
    }
    std::shared_ptr<Botan::Private_Key> private_key_for(const Botan::X509_Certificate &, const std::string &, const std::string &) override
    {
        return id->key;
    }

private:
    DeviceIdentity::Impl *id;
};

// TLS 1.3 only, ECDSA P-256 certificates, AES-GCM, a client certificate always, no tickets
class Pol : public Botan::TLS::Policy {
public:
    bool allow_tls12() const override { return false; }
    bool allow_tls13() const override { return true; }
    std::vector<std::string> allowed_ciphers() const override { return {"AES-256/GCM", "AES-128/GCM"}; }
    std::vector<std::string> allowed_signature_hashes() const override { return {"SHA-256", "SHA-384"}; }
    std::vector<std::string> allowed_signature_methods() const override { return {"ECDSA"}; }
    std::vector<std::string> allowed_key_exchange_methods() const override { return {"ECDH"}; }
    std::vector<Botan::TLS::Group_Params> key_exchange_groups() const override
    {
        return {Botan::TLS::Group_Params::X25519, Botan::TLS::Group_Params::SECP256R1};
    }
    bool require_client_certificate_authentication() const override { return true; }
    bool request_client_certificate_authentication() const override { return true; }
    size_t new_session_tickets_upon_handshake_success() const override { return 0; }
};

QByteArray toQ(std::span<const uint8_t> d) { return QByteArray(reinterpret_cast<const char *>(d.data()), qsizetype(d.size())); }

} // namespace

struct TlsLink::Impl {
    // the callbacks, as a separate object that outlives a moment of re-entry
    struct CB : Botan::TLS::Callbacks {
        TlsLink *q = nullptr;
        TrustPolicy trust;
        bool server = false;
        FrameReader reader;
        QList<Frame> inbox;
        bool active = false;

        void tls_emit_data(std::span<const uint8_t> data) override
        {
            if (q && q->sock && q->sock->state() == ByteStream::State::Open)
                q->sock->write(QByteArray(reinterpret_cast<const char *>(data.data()), qsizetype(data.size())));
        }
        void tls_record_received(uint64_t, std::span<const uint8_t> data) override
        {
            const QList<Frame> f = reader.feed(toQ(data));
            inbox.append(f);
        }
        // 1.0 (card L): the peer's close_notify: this side closes at once (after the records before it), see failWith
        bool closeNotify = false;
        void tls_alert(Botan::TLS::Alert a) override
        {
            if (a.type() == Botan::TLS::Alert::CloseNotify)
                closeNotify = true;
        }
        void tls_session_activated() override { active = true; }
        QByteArray peerCert;
        void tls_verify_cert_chain(const std::vector<Botan::X509_Certificate> &chain,
                                   const std::vector<std::optional<Botan::OCSP::Response>> &,
                                   const std::vector<Botan::Certificate_Store *> &, Botan::Usage_Type, std::string_view,
                                   const Botan::TLS::Policy &) override
        {
            // the certificate of the handshake is a throwaway one and proves nothing about the device: only that it is well formed
            // and signed by its own key (the channel binding ties the identity proof of the device to this very connection)
            const auto reject = [&] {
                throw Botan::TLS::TLS_Exception(Botan::TLS::Alert::BadCertificate, "the peer's certificate is not accepted");
            };
            if (chain.size() != 1 || !chain[0].is_self_signed())
                reject();
            const auto key = chain[0].subject_public_key();
            if (!key || key->algo_name() != "ECDSA" || !chain[0].check_signature(*key))
                reject();
            peerCert = toQ(chain[0].BER_encode());
        }
    };

    std::shared_ptr<CB> cb = std::make_shared<CB>();
    std::shared_ptr<Creds> creds;
    std::shared_ptr<Pol> policy = std::make_shared<Pol>();
    std::unique_ptr<Botan::TLS::Channel> chan;
    QTimer timer;
    DeviceIdentity *self = nullptr;
    DeviceIdentity::Impl ephemeral; // (the throwaway key and certificate of this connection)
};

bool TlsLink::available() { return true; }

TlsLink::TlsLink(QTcpSocket *socket, Role r, DeviceIdentity *self, TrustPolicy trust, QObject *parent)
    : TlsLink(new TcpStream(socket), r, self, std::move(trust), parent)
{
}

TlsLink::TlsLink(ByteStream *stream, Role r, DeviceIdentity *self, TrustPolicy trust, QObject *parent)
    : Link(parent), d(new Impl), sock(stream), role(r)
{
    qRegisterMetaType<qb::collab::net::Frame>();
    qRegisterMetaType<qb::collab::net::Link::State>();
    sock->setParent(this);
    d->self = self;
    d->ephemeral.key = std::make_shared<Botan::ECDSA_PrivateKey>(*sharedRng(), Botan::EC_Group::from_name("secp256r1"));
    d->ephemeral.cert = makeDeviceCertificate(*d->ephemeral.key);
    d->creds = std::make_shared<Creds>(&d->ephemeral);
    d->cb->q = this;
    d->cb->trust = std::move(trust);
    d->cb->server = r == Role::Server;
    d->timer.setSingleShot(true);
    connect(&d->timer, &QTimer::timeout, this, [this] { failWith(QStringLiteral("HANDSHAKE_TIMEOUT")); });
    connect(sock, &ByteStream::readyRead, this, &TlsLink::onReadyRead);
    connect(sock, &ByteStream::ended, this, &TlsLink::onSocketClosed);
    connect(sock, &ByteStream::failed, this, [this] {
        if (st == State::Connecting)
            failWith(sock->error().isEmpty() ? QStringLiteral("CONNECT_FAILED") : sock->error());
    });
    info.address = sock->peerAddress();
    if (!sock->limitsItsOwnConnect()) // (1.0, card N3: a stream over the internet limits its own connecting; the time starts when it is Open)
        d->timer.start(handshakeMs);
    if (sock->state() == ByteStream::State::Open) {
        QTimer::singleShot(0, this, &TlsLink::onConnected);
    } else {
        connect(sock, &ByteStream::opened, this, &TlsLink::onConnected);
    }
}

TlsLink::~TlsLink()
{
    if (d && d->cb)
        d->cb->q = nullptr;
    d->chan.reset();
}

TlsLink *TlsLink::connectTo(const QString &host, quint16 port, DeviceIdentity *self, TrustPolicy trust, QObject *parent)
{
    auto *s = new QTcpSocket;
    auto *link = new TlsLink(s, Role::Client, self, std::move(trust), parent);
    s->connectToHost(host, port);
    // A device that has no way to the address (it is in no network) fails within connectToHost(), before the caller could listen:
    // the end is told once more, when it does (0.110.0; a question to the translation server waited for it forever).
    if (link->state() == State::Closed)
        QMetaObject::invokeMethod(
            link,
            [link] {
                emit link->stateChanged(State::Closed);
                emit link->closed(link->code);
            },
            Qt::QueuedConnection);
    return link;
}

void TlsLink::setTimeouts(int h, int hello)
{
    handshakeMs = h;
    helloMs = hello;
    if (st == State::Handshaking || (st == State::Connecting && !sock->limitsItsOwnConnect()))
        d->timer.start(helloSent ? helloMs : handshakeMs);
}

void TlsLink::setClock(std::function<qint64()> nowMs) { d->cb->reader = FrameReader(std::move(nowMs)); }

void TlsLink::setState(State s)
{
    if (st == s)
        return;
    st = s;
    emit stateChanged(s);
}

void TlsLink::onConnected()
{
    if (st == State::Closed || d->chan)
        return;
    const Busy busy(this);
    info.address = sock->peerAddress();
    if (!d->timer.isActive())
        d->timer.start(handshakeMs);
    setState(State::Handshaking);
    try {
        if (role == Role::Client) {
            d->chan = std::make_unique<Botan::TLS::Client>(d->cb, std::make_shared<Botan::TLS::Session_Manager_Noop>(), d->creds,
                                                           d->policy, sharedRng(), Botan::TLS::Server_Information());
        } else {
            d->chan = std::make_unique<Botan::TLS::Server>(d->cb, std::make_shared<Botan::TLS::Session_Manager_Noop>(), d->creds,
                                                           d->policy, sharedRng());
        }
    } catch (const std::exception &) {
        failWith(QStringLiteral("TLS_ERROR"));
        return;
    }
    if (sock->bytesAvailable() > 0)
        onReadyRead();
}

void TlsLink::onReadyRead()
{
    // (Windows 0.100.0; every system since Linux 0.100.1) a server's link starts its channel in a queued call (onConnected):
    // bytes that come before it stay in the socket, which onConnected reads then. Read here, they were lost: the client's
    // first handshake message never reached the channel, and both ends ended with HANDSHAKE_TIMEOUT (Windows delivers the
    // first bytes before the queued call now and then; Linux's loop runs the queued call first, so it never showed there)
    if (st != State::Closed && !d->chan)
        return;
    const Busy busy(this); // (0.113.0: a crash when the other end closed while the work below waited for the key store)
    const QByteArray bytes = sock->readAll();
    if (st == State::Closed || !d->chan || bytes.isEmpty())
        return;
    try {
        d->chan->received_data(reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size()));
    } catch (const std::exception &) {
        failWith(QStringLiteral("TLS_ERROR"));
        return;
    }
    if (d->cb->reader.error() != FrameError::None) {
        failWith(frameErrorCode(d->cb->reader.error()));
        return;
    }
    if (d->cb->active && !helloSent && st == State::Handshaking)
        activated();
    if (st == State::Closed)
        return;
    if (!d->cb->inbox.isEmpty()) {
        const QList<Frame> frames = d->cb->inbox;
        d->cb->inbox.clear();
        onFrames(frames);
    }
    if (d->cb->closeNotify && st != State::Closed) // (1.0, card L) the peer ended the link: everything it sent before is read
        failWith(helloSeen ? QStringLiteral("CONNECTION_LOST") : QStringLiteral("HANDSHAKE_FAILED"));
    // (0.102.0) bytes that came while the frames above were worked on, when that ran an event loop of its own (a question, the key
    // store): Qt does not signal them again, and they would wait for the next packet
    if (st != State::Closed && sock->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &TlsLink::onReadyRead, Qt::QueuedConnection);
}

void TlsLink::sendRaw(const Frame &f)
{
    const QByteArray bytes = encodeFrame(f);
    if (bytes.isEmpty() || !d->chan || !d->chan->is_active())
        return;
    try {
        d->chan->send(std::span<const uint8_t>(reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size())));
    } catch (const std::exception &) {
        failWith(QStringLiteral("TLS_ERROR"));
    }
}

void TlsLink::sendBytesForTest(const QByteArray &bytes)
{
    if (!d->chan || !d->chan->is_active())
        return;
    try {
        d->chan->send(std::span<const uint8_t>(reinterpret_cast<const uint8_t *>(bytes.constData()), size_t(bytes.size())));
    } catch (const std::exception &) {
    }
}

QByteArray TlsLink::tlsPeerCertificate() const { return d->cb->peerCert; }

namespace {
QByteArray knockMac(const QByteArray &secret, const QByteArray &binding)
{
    return QMessageAuthenticationCode::hash(QByteArrayLiteral("QB-LS-KNOCK1 ") + binding, secret, QCryptographicHash::Sha256);
}
bool sameBytes(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    uchar diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        diff |= uchar(a.at(i)) ^ uchar(b.at(i));
    return diff == 0;
}
// what the device key signs: the role, the channel of this connection and (for the client) the server's pin
QByteArray proofBytes(bool serverProof, const QByteArray &binding, const QByteArray &serverPin)
{
    return (serverProof ? QByteArrayLiteral("QB-LS-ID-S1 ") : QByteArrayLiteral("QB-LS-ID-C1 ")) + binding + serverPin;
}
} // namespace

void TlsLink::activated()
{
    helloSent = true; // (the identity exchange has started; the HELLO follows it)
    proto = QStringLiteral("TLS v1.3"); // (the policy allows nothing else)
    d->timer.start(helloMs);
    try {
        const auto k = d->chan->key_material_export("QB-LS-CHANNEL-1", "", 32);
        binding = QByteArray(reinterpret_cast<const char *>(k.begin()), qsizetype(k.length()));
    } catch (const std::exception &) {
        binding.clear();
    }
    if (binding.size() != 32) {
        failWith(QStringLiteral("TLS_ERROR"));
        return;
    }
    if (role == Role::Server) {
        phase = Phase::AwaitKnock;
        return;
    }
    // the client speaks first, and only with what proves that it belongs to the server it means
    phase = Phase::AwaitServerId;
    if (noKnock) {
        sendRaw(Frame::json(QJsonObject{{QStringLiteral("t"), QStringLiteral("KNOCK")}, {QStringLiteral("m"), QJsonArray()}}));
        return;
    }
    if (d->cb->trust.asksPairing) {
        QJsonObject knock{{QStringLiteral("t"), QStringLiteral("KNOCK")}, {QStringLiteral("pair"), true}};
        if (!d->cb->trust.joinSecret.isEmpty()) { // 1.0 (card N4): the join code's secret, bound to this connection
            joinedWith = d->cb->trust.joinSecret;
            knock.insert(QStringLiteral("j"), QString::fromLatin1(joinKnockMac(joinedWith, binding).toHex()));
        }
        sendRaw(Frame::json(knock));
        return;
    }
    QJsonArray macs;
    if (d->cb->trust.knockKeys)
        for (const TrustPolicy::KnockKey &k : d->cb->trust.knockKeys())
            macs.append(QString::fromLatin1(knockMac(k.secret, binding).toHex()));
    sendRaw(Frame::json(QJsonObject{{QStringLiteral("t"), QStringLiteral("KNOCK")}, {QStringLiteral("m"), macs}}));
}

void TlsLink::sendIdentity()
{
    // the proof of this device: its public key and a signature of its key over this connection's channel binding
    QByteArray sig = d->self->sign(proofBytes(role == Role::Server, binding, role == Role::Server ? QByteArray() : info.pin));
    if (forgeProof && !sig.isEmpty())
        sig[0] = char(sig.at(0) ^ 0x5a);
    sendRaw(Frame::json(QJsonObject{{QStringLiteral("t"), QStringLiteral("ID")},
                                    {QStringLiteral("k"), QString::fromLatin1(d->self->publicKeyDer().toBase64())},
                                    {QStringLiteral("s"), QString::fromLatin1(sig.toBase64())}}));
}

void TlsLink::sendHello()
{
    phase = Phase::Hello;
    if (!quiet)
        sendRaw(Frame::json(QJsonObject{{QStringLiteral("t"), QStringLiteral("HELLO")},
                                        {QStringLiteral("v"), QB_TEST_ENV_SET("QB_LS_HELLO_V") ? QB_TEST_ENV("QB_LS_HELLO_V").toInt() : d->cb->trust.hello}, // (the switch: a fake peer of another version)
                                        {QStringLiteral("id"), d->self->deviceId()}}));
}

// the frames of the identity exchange (before the HELLO)
void TlsLink::onAuthFrame(const Frame &f)
{
    bool ok = false;
    const QJsonObject o = f.object(&ok);
    const QString t = o.value(QStringLiteral("t")).toString();
    if (!ok) {
        failWith(QStringLiteral("BAD_FRAME"));
        return;
    }
    const TrustPolicy &trust = d->cb->trust;
    const auto refuseUnknown = [&] {
        // a stranger: one word, then nothing more (no key, no name, no count)
        sendRaw(Frame::json(QJsonObject{{QStringLiteral("t"), QStringLiteral("ERROR")}, {QStringLiteral("code"), QStringLiteral("NOT_PAIRED")}}));
        info.trust = Trust::Unknown;
        failWith(QStringLiteral("NOT_PAIRED"));
    };
    if (phase == Phase::AwaitKnock) {
        if (t != QLatin1String("KNOCK")) {
            failWith(QStringLiteral("BAD_FRAME"));
            return;
        }
        bool admitted = false;
        claimedPin.clear();
        askedPairing = o.value(QStringLiteral("pair")).toBool();
        if (askedPairing) {
            const QByteArray j = QByteArray::fromHex(o.value(QStringLiteral("j")).toString().toLatin1());
            if (!j.isEmpty() && trust.joinSecrets) { // 1.0 (card N4): a pairing asked for with a join code
                for (const QByteArray &secret : trust.joinSecrets())
                    if (!secret.isEmpty() && sameBytes(j, joinKnockMac(secret, binding))) {
                        joinedWith = secret;
                        admitted = true;
                    }
            } else {
                admitted = trust.pairingOpen && trust.pairingOpen();
            }
        } else {
            const QJsonArray macs = o.value(QStringLiteral("m")).toArray();
            if (macs.size() > 8) {
                failWith(QStringLiteral("BAD_FRAME"));
                return;
            }
            QList<TrustPolicy::KnockKey> keys;
            if (trust.knockKeys)
                keys = trust.knockKeys();
            if (trust.acceptOwnPin ? trust.acceptOwnPin() : !trust.knockKeys)
                keys.append({DeviceIdentity::pinSecret(d->self->pin()), QByteArray()});
            {
                for (const TrustPolicy::KnockKey &k : std::as_const(keys)) {
                    const QByteArray want = knockMac(k.secret, binding);
                    for (const QJsonValue &m : macs)
                        if (sameBytes(QByteArray::fromHex(m.toString().toLatin1()), want)) {
                            if (!admitted)
                                claimedPin = k.pin; // (the first that fits: the secret of a pairing comes before the pin's)
                            admitted = true;
                        }
                }
            }
        }
        if (!admitted) {
            refuseUnknown();
            return;
        }
        phase = Phase::AwaitClientId;
        sendIdentity();
        return;
    }
    if (phase == Phase::AwaitServerId && t == QLatin1String("ERROR")) {
        static const QRegularExpression valid(QStringLiteral("^[A-Z_]{1,32}$"));
        const QString c = o.value(QStringLiteral("code")).toString();
        failWith(valid.match(c).hasMatch() ? c : QStringLiteral("BAD_FRAME"));
        return;
    }
    if ((phase == Phase::AwaitServerId || phase == Phase::AwaitClientId) && t == QLatin1String("ID")) {
        const QByteArray der = QByteArray::fromBase64(o.value(QStringLiteral("k")).toString().toLatin1());
        const QByteArray sig = QByteArray::fromBase64(o.value(QStringLiteral("s")).toString().toLatin1());
        const bool fromServer = phase == Phase::AwaitServerId;
        const QByteArray pin = DeviceIdentity::pinOfPublicKey(der);
        if (der.isEmpty() || der.size() > 512 || sig.isEmpty() ||
            !DeviceIdentity::verify(der, proofBytes(fromServer, binding, fromServer ? QByteArray() : d->self->pin()), sig)) {
            failWith(QStringLiteral("IDENTITY_MISMATCH"));
            return;
        }
        info.pin = pin;
        info.publicKey = der;
        info.deviceId = DeviceIdentity::deviceIdOfPin(pin);
        Trust v = trust.decide ? trust.decide(pin, role == Role::Server) : TrustPolicy::Reject;
        if (role == Role::Server && !joinedWith.isEmpty())
            v = Trust::Pairing; // (a join code's pairing: only the pairing exchange runs on it, even with a paired key)
        else if (role == Role::Server && (v == Trust::Paired || v == Trust::Member) && askedPairing && trust.pairsAgain)
            v = Trust::Pairing; // (it forgot this side, which still knows it: the same exchange, and the new pairing takes the old one's place)
        if (v == TrustPolicy::Reject || (role == Role::Client && v == Trust::Unknown)) {
            failWith(QStringLiteral("IDENTITY_MISMATCH"));
            return;
        }
        info.trust = v;
        if (role == Role::Server) {
            // (the secret of the knock belongs to a device: another key than that device's does not come in with it)
            if (v == Trust::Unknown || (!claimedPin.isEmpty() && claimedPin != pin)) {
                info.pin.clear();
                info.publicKey.clear();
                info.deviceId.clear();
                refuseUnknown();
                return;
            }
            sendHello();
        } else {
            sendIdentity();
            sendHello();
        }
        return;
    }
    failWith(QStringLiteral("BAD_FRAME"));
}

void TlsLink::onFrames(const QList<Frame> &frames)
{
    for (const Frame &f : frames) {
        if (st == State::Closed)
            return;
        if (phase != Phase::Hello) {
            onAuthFrame(f);
            continue;
        }
        if (!helloSeen) {
            // the first frame is the peer's HELLO (or, for a client, the server's ERROR)
            bool ok = false;
            const QJsonObject o = f.object(&ok);
            const QString t = o.value(QStringLiteral("t")).toString();
            if (!ok) {
                failWith(QStringLiteral("BAD_FRAME"));
                return;
            }
            if (t == QLatin1String("ERROR")) {
                static const QRegularExpression valid(QStringLiteral("^[A-Z_]{1,32}$"));
                const QString c = o.value(QStringLiteral("code")).toString();
                failWith(valid.match(c).hasMatch() ? c : QStringLiteral("BAD_FRAME"));
                return;
            }
            if (t == QLatin1String("HELLO") && o.value(QStringLiteral("v")).toInt() != d->cb->trust.hello) {
                failWith(QStringLiteral("PROTOCOL_VERSION"));
                return;
            }
            if (t != QLatin1String("HELLO") || o.value(QStringLiteral("id")).toString() != info.deviceId) {
                failWith(t == QLatin1String("HELLO") ? QStringLiteral("IDENTITY_MISMATCH") : QStringLiteral("BAD_FRAME"));
                return;
            }
            helloSeen = true;
            d->timer.stop();
            setState(State::Ready);
            continue;
        }
        emit frameReceived(f);
    }
}

bool TlsLink::send(const Frame &frame)
{
    if (st != State::Ready)
        return false;
    if (encodeFrame(frame).isEmpty())
        return false;
    sendRaw(frame);
    return st == State::Ready;
}

qint64 TlsLink::bytesWaiting() const { return sock ? sock->bytesToWrite() : 0; }

void TlsLink::failWith(const QString &c)
{
    if (st == State::Closed)
        return;
    const Busy busy(this);
    if (QB_TEST_ENV_SET("QB_LS_TRACE") && !c.isEmpty()) // (a test build's trace of the multi-process checks)
        std::fprintf(stderr, "[tls %s %s] closes in state %d, phase %d: %s\n", role == Role::Server ? "server" : "client",
                     sock ? qPrintable(sock->describe()) : "-", int(st), int(phase), qPrintable(c));
    code = c;
    closing = true;
    d->timer.stop();
    try {
        if (d->chan && d->chan->is_active())
            d->chan->close();
    } catch (const std::exception &) {
    }
    setState(State::Closed);
    if (sock) {
        if (sock->state() == ByteStream::State::Open && !d->cb->closeNotify) {
            // 1.0 (card L): the side that ends the link waits for the peer to close first (it does at the close_notify above) and
            // reads and drops what still comes in meanwhile (onReadyRead), at most kLingerMs. A socket closed with bytes it has
            // not read ends with a reset instead, and Windows throws away what the peer had received but not read yet: on
            // Windows the last messages before a close were lost now and then (the end of sharing in ls10, to-do item 168)
            QTimer::singleShot(kLingerMs, sock, [s = sock] {
                if (s->state() == ByteStream::State::Open)
                    s->finish();
            });
        } else if (sock->state() == ByteStream::State::Open) {
            sock->finish(); // (after what is still to be written)
        } else if (sock->state() != ByteStream::State::Closed) {
            sock->abort();
        }
    }
    emit closed(c);
}

void TlsLink::close(const QString &c) { failWith(c); }

void TlsLink::onSocketClosed()
{
    if (st == State::Closed)
        return;
    failWith(helloSeen ? QStringLiteral("CONNECTION_LOST") : QStringLiteral("HANDSHAKE_FAILED"));
}

#endif // QB_HAVE_BOTAN_TLS

void TlsLink::deleteWhenDone()
{
    if (!sock || sock->state() == ByteStream::State::Closed) {
        deleteLater();
        return;
    }
    connect(sock, &ByteStream::stateChanged, this, [this](ByteStream::State s) {
        if (s == ByteStream::State::Closed)
            deleteLater();
    });
    QTimer::singleShot(5000, this, &QObject::deleteLater);
}

// ---- the listener ----

TlsServer::TlsServer(DeviceIdentity *s, TrustPolicy t, QObject *parent) : QObject(parent), self(s), trust(std::move(t))
{
    server.setParent(this);
    clock = [] { return runningMs(); };
    connect(&server, &QTcpServer::newConnection, this, &TlsServer::onNew);
}

TlsServer::~TlsServer() = default;

bool TlsServer::listen(const QHostAddress &address, quint16 port)
{
    if (server.isListening())
        return true;
    if (port != 0 && server.listen(address, port))
        return true;
    return server.listen(address, 0);
}

quint16 TlsServer::port() const { return server.serverPort(); }
bool TlsServer::isListening() const { return server.isListening(); }
void TlsServer::close() { server.close(); }

int TlsServer::linkCount() const
{
    int n = 0;
    for (const TlsLink *l : links)
        if (l->state() != Link::State::Closed)
            ++n;
    return n;
}

void TlsServer::onNew()
{
    while (QTcpSocket *s = server.nextPendingConnection())
        take(new TcpStream(s), s->peerAddress().toString());
}

void TlsServer::adopt(ByteStream *stream, const QString &address) { take(stream, address); }

void TlsServer::take(ByteStream *s, const QString &addr)
{
    {
        const qint64 now = clock();
        QList<qint64> &list = attempts[addr];
        while (!list.isEmpty() && now - list.first() >= 60000)
            list.removeFirst();
        links.removeIf([](TlsLink *l) { return l->state() == Link::State::Closed; });
        int unauth = 0;
        for (TlsLink *l : std::as_const(links))
            if (l->state() != Link::State::Ready)
                ++unauth;
        QString refusal;
        // (0.111.0) An attempt that this rule refuses does not count, and neither does one whose device has proved that it is paired (below).
        // Every shared project has a connection of its own: a device with more than ten of them was refused, its refused attempts
        // counted as well, and so it never came in again.
        if (list.size() >= kAttemptsPerMinute)
            refusal = QStringLiteral("RATE_LIMIT");
        else if (links.size() >= maxLinks)
            refusal = QStringLiteral("TOO_MANY");
        else if (unauth >= maxUnauthenticated)
            refusal = QStringLiteral("TOO_MANY_UNAUTH");
        if (refusal != QLatin1String("RATE_LIMIT"))
            list.append(now);
        if (!refusal.isEmpty()) {
            if (QB_TEST_ENV_SET("QB_LS_TRACE")) // (a test build's trace of the multi-process checks)
                std::fprintf(stderr, "[tls %u] refuses %s: %s\n", unsigned(server.serverPort()), qPrintable(addr), qPrintable(refusal));
            s->abort();
            s->deleteLater();
            emit refused(addr, refusal);
            return;
        }
        auto *link = new TlsLink(s, TlsLink::Role::Server, self, trust, this);
        links.append(link);
        connect(link, &Link::stateChanged, this, [this, link, addr, now](Link::State st) {
            if (st == Link::State::Ready && (link->peer().trust == PeerInfo::Trust::Paired || link->peer().trust == PeerInfo::Trust::Member))
                attempts[addr].removeOne(now);
        });
        connect(link, &QObject::destroyed, this, [this, link] { links.removeAll(link); });
        // A link that has closed is freed, and one that is ready but says nothing is closed (before, every link that came in stayed
        // with its socket and TLS state for as long as the service ran, also those of devices that were never paired).
        connect(link, &Link::closed, link, &TlsLink::deleteWhenDone);
        auto *quiet = new QTimer(link);
        quiet->setSingleShot(true);
        quiet->setInterval(firstFrameMs);
        connect(quiet, &QTimer::timeout, link, [link] { link->close(QStringLiteral("TIMEOUT")); });
        connect(link, &Link::stateChanged, quiet, [quiet](Link::State st) {
            if (st == Link::State::Ready)
                quiet->start();
        });
        connect(link, &Link::frameReceived, quiet, &QTimer::stop, Qt::SingleShotConnection);
        emit newLink(link);
    }
}

} // namespace net
} // namespace collab
} // namespace qb
