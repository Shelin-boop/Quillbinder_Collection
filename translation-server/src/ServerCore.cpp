#include "ServerCore.h"

#include "core/translation/NamedKeyStore.h"
#include "core/translation/Wire.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>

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
    connect(&m_window, &qb::collab::net::PairingWindow::closed, this, [this] {
        if (m_discovery)
            m_discovery->setEager(false);
        m_pairId.clear();
        announce();
        emit pairingWindowChanged();
    });
    connect(&m_window, &qb::collab::net::PairingWindow::opened, this, &ServerCore::pairingWindowChanged);
    m_hourly.setInterval(60000);
    connect(&m_hourly, &QTimer::timeout, this, &ServerCore::announce);
}

ServerCore::~ServerCore() { turnOff(); }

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
    auto server = std::make_unique<TlsServer>(m_id, TrustPolicy::pairedOrPairing(m_peers.get(), [this] { return m_window.isOpen(); }));
    // (TlsServer takes a free port when the one asked for is taken; here the firewall is open for this one only)
    if (!server->listen(m_cfg.address, m_cfg.port) || (m_cfg.port && server->port() != m_cfg.port)) {
        if (error)
            *error = text(QT_TRANSLATE_NOOP("qbts::ServerCore", "Port %1 is in use by another program. Choose another port.")).arg(m_cfg.port);
        return false;
    }
    m_server = std::move(server);
    connect(m_server.get(), &TlsServer::newLink, this, &ServerCore::onLink);
    if (m_cfg.discovery) {
        m_discovery.reset(Discovery::createUdp(m_cfg.udp));
        m_discovery->setService(qb::collab::mdns::translationServiceName());
        m_discovery->setAcceptLoopback(m_cfg.udp.onlyLoopback);
        connect(m_discovery.get(), &Discovery::restarted, this, [this] {
            m_announcedKey.clear();   // (announced again, at the addresses there are now)
            announce();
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
    if (m_window.isOpen())
        m_window.close();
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

// each paired device knows the server by an id of its own, which changes every hour; an open pairing window has one more
void ServerCore::announce()
{
    if (!m_discovery || !m_server || !m_discovery->running())
        return;
    QList<Discovery::Pub> now;
    for (const PeerRecord &r : m_peers->peers())
        if (const QString id = r.announcedFor(hourNow()); !id.isEmpty())
            now << Discovery::Pub{id, false};
    if (m_window.isOpen() && !m_pairId.isEmpty())
        now << Discovery::Pub{m_pairId, true};
    QString key;
    for (const Discovery::Pub &p : std::as_const(now))
        key += p.id + (p.pairing ? QLatin1Char('!') : QLatin1Char(' '));
    if (key == m_announcedKey && m_discovery->published() == !now.isEmpty())
        return;
    m_announcedKey = key;
    m_discovery->publishSet(now, m_server->port());
}

// ---------------------------------------------------------------- pairing

bool ServerCore::openPairing(QString *error)
{
    if (!m_server && !turnOn(error))
        return false;
    if (!m_window.open()) {
        if (error)
            *error = text(QT_TRANSLATE_NOOP("qbts::ServerCore", "Pairing was opened too often. Try again in ten minutes."));
        return false;
    }
    m_pairId = QString::fromLatin1(DeviceIdentity::newDiscoveryKey().left(8).toHex());
    if (m_discovery)
        m_discovery->setEager(true);
    announce();
    return true;
}

void ServerCore::closePairing() { m_window.close(); }
bool ServerCore::isPairingOpen() { return m_window.isOpen(); }
qint64 ServerCore::pairingRemainingMs() { return m_window.remainingMs(); }

void ServerCore::confirm(bool match)
{
    if (m_pairing)
        m_pairing->confirm(match);
}

void ServerCore::startPairing(TlsLink *link)
{
    if (m_pairing)
        return link->close(QStringLiteral("PAIRING_BUSY"));
    m_pairing = new PairingSession(PairingSession::Role::Host, link, m_id, m_peers.get(), &m_window, link, m_cfg.name);
    connect(m_pairing.data(), &PairingSession::codeReady, this,
            [this](const QString &code) { emit pairingCode(code, m_pairing ? m_pairing->peerName() : QString()); });
    connect(m_pairing.data(), &PairingSession::finished, this, [this](bool ok, const QString &reason) {
        if (ok)
            m_window.close();   // (one device, one window)
        announce();
        emit pairingFinished(ok, reason);
        emit devicesChanged();
    });
    // (the session goes with its link, or the next device would find the pairing busy)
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
        // a device has one connection: a new one takes the place of one that broke without a word
        const QList<Client> all = m_clients;
        for (const Client &c : all)
            if (c.pin == peer.pin && c.link)
                c.link->close(QStringLiteral("REPLACED"));
        Client c;
        c.link = link;
        c.pin = peer.pin;
        c.name = deviceName(peer.pin);
        m_clients.prepend(c);   // (its first question comes before the next one of a device that has many)
        m_seen.insert(peer.pin, QDateTime::currentMSecsSinceEpoch());
        connect(link, &Link::frameReceived, this, [this, link](const Frame &f) { onFrame(link, f); });
        emit changed();
        emit devicesChanged();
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
                    {QStringLiteral("state"), state}});
}

void ServerCore::tellAll()
{
    for (const Client &c : std::as_const(m_clients))
        if (c.link)
            tellState(c.link);
}

void ServerCore::onFrame(TlsLink *link, const Frame &frame)
{
    Client *c = clientOf(link);
    if (!c)
        return;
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
        m_worker->wake();
        tellState(link);
    } else if (t == QLatin1String("TS_ASK")) {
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
