#include "ServerCore.h"

#include "core/translation/NamedKeyStore.h"
#include "core/translation/Wire.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkInterface>
#include <algorithm>

namespace qbts {

using qb::collab::Discovery;
using qb::collab::net::DeviceIdentity;
using qb::collab::net::Frame;
using qb::collab::net::Link;
using qb::collab::net::PairingSession;
using qb::collab::net::PeerInfo;
using qb::collab::net::PeerRecord;
using qb::collab::net::PeerStore;
using qb::collab::net::TlsServer;
using qb::collab::net::TrustPolicy;
namespace wire = qb::translation;

namespace {
QString text(const char *t) { return QCoreApplication::translate("qbts::ServerCore", t); }
qint64 hourNow() { return QDateTime::currentMSecsSinceEpoch() / 3600000; }
} // namespace

QString ServerCore::keyEntry() { return QStringLiteral("Quillbinder Translation Server key"); }

ServerCore::ServerCore(const Config &config, Worker *worker, QObject *parent)
    : QObject(parent)
    , m_cfg(config)
    , m_worker(worker)
    , m_id(config.identity)
{
    m_peers = std::make_unique<PeerStore>(m_cfg.dir);
    connect(m_worker, &Worker::answered, this, &ServerCore::onAnswered);
    connect(m_worker, &Worker::stateChanged, this, [this] {
        tellAll();
        emit changed();
    });
    // (nobody answered the question in time: that is no yes)
    connect(&m_window, &qb::collab::net::PairingWindow::closed, this, [this] { answerDevice(false); });
    m_hourly.setInterval(60000);
    connect(&m_hourly, &QTimer::timeout, this, &ServerCore::announce);
}

ServerCore::~ServerCore()
{
    turnOff();
    // (what is left of the connections looks into the list of the devices, which goes now)
    for (const QPointer<TlsServer> &s : std::as_const(m_ending))
        delete s.data();
}

bool ServerCore::ensureIdentity(QString *error)
{
    if (m_id)
        return true;
    QDir().mkpath(m_cfg.dir);
    // (the pairings' secrets are in this folder: for this user alone)
    QFile::setPermissions(m_cfg.dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qb::translation::NamedKeyStore keys(m_cfg.keys ? *m_cfg.keys : qb::crypto::KeyStore::system(), keyEntry());
    QString why;
    m_ownId = DeviceIdentity::loadOrCreate(m_cfg.dir, keys, &why);
    if (!m_ownId && error)
        *error = text(QT_TRANSLATE_NOOP("qbts::ServerCore", "This computer's key store does not hand over the server's key. Unlock it, then press Turn On. (%1)")).arg(why);
    m_id = m_ownId.get();
    return m_id != nullptr;
}

// ---------------------------------------------------------------- on and off

bool ServerCore::turnOn(QString *error)
{
    if (m_server)
        return true;
    if (!ensureIdentity(error))
        return false;
    // (every device of the network may ask; the writer answers, see startPairing())
    TrustPolicy trust = TrustPolicy::pairedOrPairing(m_peers.get(), [] { return true; });
    trust.hello = qb::collab::net::kTranslationHello;
    trust.pairsAgain = true;   // (a device that forgot this server)
    auto server = std::make_unique<TlsServer>(m_id, std::move(trust));
    // (TlsServer takes a free port when the one asked for is taken; here the firewall is open for this one only)
    if (!server->listen(m_cfg.address, m_cfg.port) || (m_cfg.port && server->port() != m_cfg.port)) {
        if (error)
            *error = text(QT_TRANSLATE_NOOP("qbts::ServerCore", "Port %1 is in use by another program. Choose another port.")).arg(m_cfg.port);
        return false;
    }
    m_server = std::move(server);
    connect(m_server.get(), &TlsServer::newLink, this, &ServerCore::onLink);
    m_askId = QString::fromLatin1(DeviceIdentity::newDiscoveryKey().left(8).toHex());
    if (m_cfg.discovery) {
        m_discovery.reset(Discovery::createUdp(m_cfg.udp));
        m_discovery->setService(qb::collab::mdns::translationServiceName());
        m_discovery->setAcceptLoopback(m_cfg.udp.onlyLoopback);
        connect(m_discovery.get(), &Discovery::restarted, this, [this] {
            m_announcedKey.clear();   // (announced again, at the addresses there are now)
            announce();
            tellAll();
            emit changed();
        });
        m_discovery->startAndKeep();
        m_hourly.start();
    }
    announce();
    emit changed();
    emit devicesChanged();
    return true;
}

void ServerCore::turnOff()
{
    if (!m_server)
        return;
    m_hourly.stop();
    answerDevice(false);
    if (m_running.stop)
        *m_running.stop = true;
    const QList<Client> clients = std::exchange(m_clients, {});
    for (const Client &c : clients)
        if (c.link) {
            c.link->disconnect(this);
            c.link->close();
        }
    if (m_discovery)
        m_discovery->stop();   // (says goodbye)
    m_discovery.reset();
    m_announcedKey.clear();
    m_server->close();
    // the links are the server's children: they get a moment to send their last words
    TlsServer *old = m_server.release();
    old->disconnect(this);
    m_ending.removeAll(nullptr);
    m_ending << old;
    QTimer::singleShot(300, old, &QObject::deleteLater);
    emit changed();
    emit devicesChanged();
}

quint16 ServerCore::port() const { return m_server ? m_server->port() : m_cfg.port; }
void ServerCore::setPort(quint16 port) { m_cfg.port = port; }

void ServerCore::setName(const QString &name)
{
    if (name == m_cfg.name)
        return;
    m_cfg.name = name;
    tellAll();
}

// ---------------------------------------------------------------- the devices

QString ServerCore::deviceName(const QByteArray &pin) const
{
    PeerRecord r;
    return m_peers->find(pin, &r) ? r.name : QString();
}

QList<ServerCore::Device> ServerCore::devices() const
{
    QList<Device> out;
    for (const PeerRecord &r : m_peers->peers()) {
        Device d{r.pin, r.name, false, m_seen.value(r.pin)};
        for (const Client &c : m_clients)
            d.connected = d.connected || c.pin == r.pin;
        out << d;
    }
    return out;
}

bool ServerCore::removeDevice(const QByteArray &pin, QString *error)
{
    if (!m_peers->remove(pin, error))
        return false;
    const QList<Client> all = m_clients;
    for (const Client &c : all)
        if (c.pin == pin && c.link)
            c.link->close(QStringLiteral("REMOVED"));
    announce();
    emit devicesChanged();
    return true;
}

// each paired device knows the server by an id of its own, which changes every hour; one more is for the devices that want to ask
void ServerCore::announce()
{
    if (!m_discovery || !m_server || !m_discovery->running())
        return;
    QList<Discovery::Pub> now;
    for (const PeerRecord &r : m_peers->peers())
        if (const QString id = r.announcedFor(hourNow()); !id.isEmpty())
            now << Discovery::Pub{id, false};
    now << Discovery::Pub{m_askId, true};
    QString key;
    for (const Discovery::Pub &p : std::as_const(now))
        key += p.id + (p.pairing ? QLatin1Char('!') : QLatin1Char(' '));
    if (key == m_announcedKey && m_discovery->published() == !now.isEmpty())
        return;
    m_announcedKey = key;
    m_discovery->publishSet(now, m_server->port());
}

// ---------------------------------------------------------------- a new device

void ServerCore::answerDevice(bool allow)
{
    if (m_pairing)
        m_pairing->confirm(allow);
}

// A device that is not known asks whether it may use the server; the writer sees its name and says yes or no. A yes pairs the two
// (core/collab/net/Pairing.h): from then on each knows the other's key, and the device is let in from every network it comes from.
// The digits of that exchange, which Live Sync's writers compare, are not shown here (the writer's decision, 2026-12-24): the first
// connection trusts the network it is made in. One question at a time, five in ten minutes, two minutes for the answer.
void ServerCore::startPairing(TlsLink *link)
{
    auto refuse = [link](const QString &code) {
        link->sendJson({{QStringLiteral("t"), QStringLiteral("PAIR_REFUSED")}, {QStringLiteral("code"), code}});
        link->close(code);
    };
    if (m_pairing)
        return refuse(QStringLiteral("PAIRING_BUSY"));
    if (!m_window.open())
        return refuse(QStringLiteral("PAIRING_LIMIT"));
    // (a device that forgot the server and comes back proved with its key that it is the one in the list: it was allowed already)
    const bool known = m_peers->contains(link->peer().pin);
    const QString from = QHostAddress(link->stream()->peerAddress()).toString();
    m_pairing = new PairingSession(PairingSession::Role::Host, link, m_id, m_peers.get(), &m_window, link, m_cfg.name);
    connect(m_pairing.data(), &PairingSession::codeReady, this, [this, known, from] {
        if (known)
            return answerDevice(true);
        m_asking = m_pairing ? m_pairing->peerName() : QString();
        emit deviceAsks(m_asking, from);
    });
    connect(m_pairing.data(), &PairingSession::finished, this, [this](bool ok, const QString &reason) {
        m_window.close();
        m_asking.clear();
        announce();
        emit deviceAnswered(ok, reason);
        emit devicesChanged();
    });
    // (the session goes with its link, or the next device would find the server busy)
    connect(link, &Link::closed, this, [this, session = m_pairing] {
        QTimer::singleShot(0, this, [session] { delete session.data(); });
    });
}

// ---------------------------------------------------------------- the connections

void ServerCore::onLink(TlsLink *link)
{
    const QHostAddress from(link->stream()->peerAddress());
    if (m_cfg.allowed ? !m_cfg.allowed(from) : !wire::isLocalAddress(from))
        return link->close(QStringLiteral("NOT_LOCAL"));
    connect(link, &Link::stateChanged, this, [this, link](Link::State st) {
        if (st != Link::State::Ready)
            return;
        const PeerInfo peer = link->peer();
        if (peer.trust == PeerInfo::Trust::Pairing)
            return startPairing(link);
        if (peer.trust != PeerInfo::Trust::Paired)
            return link->close(QStringLiteral("NOT_PAIRED"));
        connect(link, &Link::frameReceived, this, [this, link](const Frame &f) { onFrame(link, f); });
    });
    connect(link, &Link::closed, this, [this, link] {
        if (m_running.key && m_running.link == link)
            *m_running.stop = true;   // nobody waits for this answer any more
        const qsizetype before = m_clients.size();
        m_clients.removeIf([link](const Client &c) { return !c.link || c.link == link; });
        if (m_clients.size() != before) {
            m_seen.insert(link->peer().pin, QDateTime::currentMSecsSinceEpoch());
            emit changed();
            emit devicesChanged();
        }
    });
}

// The device has said its first word on this connection. (A device tries several addresses of the server at once and keeps the
// connection that is there first; on the others it says nothing, so they do not count.)
ServerCore::Client *ServerCore::admit(TlsLink *link)
{
    const QByteArray pin = link->peer().pin;
    // a device has one connection: a new one takes the place of one that broke without a word
    const QList<Client> all = m_clients;
    for (const Client &c : all)
        if (c.pin == pin && c.link)
            c.link->close(QStringLiteral("REPLACED"));
    Client c;
    c.link = link;
    c.pin = pin;
    c.name = deviceName(pin);
    m_clients.prepend(c);   // (its first question comes before the next one of a device that has many)
    m_seen.insert(pin, QDateTime::currentMSecsSinceEpoch());
    emit changed();
    emit devicesChanged();
    return clientOf(link);
}

ServerCore::Client *ServerCore::clientOf(const TlsLink *link)
{
    for (Client &c : m_clients)
        if (c.link == link)
            return &c;
    return nullptr;
}

void ServerCore::tellState(TlsLink *link)
{
    QString state;
    switch (m_worker->state()) {
    case Worker::State::NoModel: state = wire::state::noModel(); break;
    case Worker::State::Resting: state = wire::state::resting(); break;
    case Worker::State::Loading: state = wire::state::loading(); break;
    case Worker::State::Ready: state = wire::state::ready(); break;
    case Worker::State::Problem: state = wire::state::problem(); break;
    }
    link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_STATE")},
                    {QStringLiteral("v"), wire::kWireVersion},
                    {QStringLiteral("name"), m_cfg.name},
                    {QStringLiteral("model"), m_worker->modelTitle()},
                    {QStringLiteral("prompt"), m_worker->modelPrompt()},
                    {QStringLiteral("state"), state},
                    {QStringLiteral("port"), int(port())},
                    {QStringLiteral("addrs"), QJsonArray::fromStringList(m_cfg.addresses ? m_cfg.addresses() : addresses())}});
}

QStringList ServerCore::addresses()
{
    QStringList out;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const auto flags = i.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        // the inner networks of virtual machines and containers: no other device reaches them
        static const QStringList inner{QStringLiteral("vEthernet (Default Switch"), QStringLiteral("vEthernet (WSL"), QStringLiteral("vEthernet (nat"),
                                       QStringLiteral("VMware Network Adapter"), QStringLiteral("VirtualBox")};
        if (std::any_of(inner.begin(), inner.end(), [&i](const QString &p) { return i.humanReadableName().startsWith(p); }))
            continue;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && wire::isLocalAddress(e.ip()))
                out << e.ip().toString();
    }
    out.removeDuplicates();
    return out;
}

void ServerCore::tellAll()
{
    for (const Client &c : std::as_const(m_clients))
        if (c.link)
            tellState(c.link);
}

void ServerCore::onFrame(TlsLink *link, const Frame &frame)
{
    bool ok = false;
    const QJsonObject o = frame.object(&ok);
    const QString t = o.value(QStringLiteral("t")).toString();
    if (!ok)
        return link->close(QStringLiteral("BAD_FRAME"));
    if (t == QLatin1String("TS_HELLO")) {
        if (o.value(QStringLiteral("v")).toInt() != wire::kWireVersion) {
            tellState(link);   // (it says the server's version; the device tells its writer)
            return link->close(QStringLiteral("PROTOCOL_VERSION"));
        }
        if (!clientOf(link) && !admit(link))
            return;
        m_worker->wake();
        return tellState(link);
    }
    Client *c = clientOf(link);
    if (!c)
        return;
    if (t == QLatin1String("TS_ASK")) {
        onAsk(*c, o);
    } else if (t == QLatin1String("TS_STOP")) {
        const qint64 n = o.value(QStringLiteral("n")).toInteger();
        c->waiting.removeIf([n](const Client::Waiting &w) { return w.n == n; });
        if (m_running.key && m_running.link == link && m_running.n == n)
            *m_running.stop = true;
        emit changed();
    } else if (t == QLatin1String("TS_PING")) {
        link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_PONG")}});
    }
    // (anything else is of a later version and is left alone)
}

void ServerCore::onAsk(Client &c, const QJsonObject &o)
{
    Client::Waiting w;
    w.n = o.value(QStringLiteral("n")).toInteger();
    auto refuse = [&](const QString &code) {
        c.link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_FAIL")}, {QStringLiteral("n"), w.n}, {QStringLiteral("code"), code}});
    };
    Question &q = w.question;
    q.text = o.value(QStringLiteral("text")).toString().toUtf8();
    q.begin = o.value(QStringLiteral("begin")).toString().toUtf8();
    const QJsonArray banned = o.value(QStringLiteral("banned")).toArray();
    q.maxPieces = qBound(0, o.value(QStringLiteral("max")).toInt(), wire::kMaxPieces);
    q.lines = qBound(0, o.value(QStringLiteral("lines")).toInt(), 10000);
    q.choices = qBound(0, o.value(QStringLiteral("choices")).toInt(), wire::kMaxChoices);
    if (w.n <= 0 || q.text.isEmpty() || banned.size() > wire::kMaxBanned)
        return refuse(wire::fail::bad());
    if (q.text.size() + q.begin.size() > wire::kMaxTextBytes)
        return refuse(wire::fail::tooLong());
    for (const QJsonValue &v : banned)
        if (const QByteArray b = v.toString().toUtf8(); !b.isEmpty())
            q.banned << b;
    if (m_worker->state() == Worker::State::NoModel)
        return refuse(wire::fail::noModel());
    if (c.waiting.size() >= wire::kMaxWaiting)
        return refuse(wire::fail::busy());
    q.key = m_nextKey++;
    c.waiting << w;
    next();
    emit changed();
}

int ServerCore::waiting() const
{
    int n = 0;
    for (const Client &c : m_clients)
        n += int(c.waiting.size());
    return n;
}

// one question at a time; the devices take turns
void ServerCore::next()
{
    if (m_running.key)
        return;
    for (qsizetype i = 0; i < m_clients.size(); ++i) {
        if (m_clients.at(i).waiting.isEmpty() || !m_clients.at(i).link)
            continue;
        Client c = m_clients.takeAt(i);
        const Client::Waiting w = c.waiting.takeFirst();
        m_running = {w.question.key, c.link, w.n, w.question.stop};
        m_workingFor = c.name;
        m_clients << c;   // (its next turn comes after the others')
        m_worker->ask(w.question);
        return;
    }
}

void ServerCore::onAnswered(quint64 key, const QStringList &answers, const QString &code)
{
    if (key != m_running.key)
        return;
    const Running done = std::exchange(m_running, Running());
    m_workingFor.clear();
    if (done.link && done.link->state() == Link::State::Ready && !*done.stop) {
        if (code.isEmpty()) {
            ++m_answered;
            done.link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_ANSWER")},
                                 {QStringLiteral("n"), done.n},
                                 {QStringLiteral("answers"), QJsonArray::fromStringList(answers)}});
        } else {
            done.link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_FAIL")}, {QStringLiteral("n"), done.n}, {QStringLiteral("code"), code}});
        }
    }
    next();
    emit changed();
}

} // namespace qbts
