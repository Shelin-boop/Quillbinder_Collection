// Live Sync over the internet, the service's side: see WanNode.h.
#include "core/collab/WanNode.h"

#include "core/WanEngine.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QHostAddress>
#include <QPasswordDigestor>
#include <QRegularExpression>
#include <QSet>

namespace qb {
namespace collab {

QString WanServer::relayUrl() const
{
    if (host.isEmpty())
        return QString();
    const QHostAddress a(host);
    const QString p = port > 0 && port != 443 ? QStringLiteral(":%1").arg(port) : QString();
    return (a.protocol() == QAbstractSocket::IPv6Protocol ? QStringLiteral("https://[%1]").arg(host) : QStringLiteral("https://") + host) + p;
}

QString officialServerHost() { return QStringLiteral("quillbinder.net"); }

QString cleanLoginName(const QString &text)
{
    const QString n = text.trimmed().toLower();
    static const QRegularExpression rx(QStringLiteral("^[a-z0-9][a-z0-9._-]{0,31}$"));
    return rx.match(n).hasMatch() ? n : QString();
}

QString wanLoginKey(const QString &name, const QString &password)
{
    const QString n = cleanLoginName(name);
    if (n.isEmpty() || password.isEmpty())
        return QString();
    const QByteArray salt = QCryptographicHash::hash("quillbinder-login-1:" + n.toLatin1(), QCryptographicHash::Sha256).left(8);
    return QString::fromLatin1(QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, password.toUtf8(), salt, 600000, 32).toHex());
}

QString cleanServerHost(const QString &text)
{
    QString h = text.trimmed();
    if (h.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
        h = h.mid(8);
    else if (h.startsWith(QLatin1String("http://"), Qt::CaseInsensitive))
        h = h.mid(7);
    const int slash = h.indexOf(QLatin1Char('/'));
    if (slash >= 0)
        h = h.left(slash);
    if (h.startsWith(QLatin1Char('['))) { // [IPv6] or [IPv6]:port
        const int end = h.indexOf(QLatin1Char(']'));
        if (end < 0)
            return QString();
        h = h.mid(1, end - 1);
    } else if (h.count(QLatin1Char(':')) == 1) { // host:port (the ports of the server are fixed)
        h = h.left(h.indexOf(QLatin1Char(':')));
    }
    h = h.toLower();
    if (h.isEmpty() || h.size() > 253)
        return QString();
    const QHostAddress a(h);
    if (!a.isNull())
        return a.protocol() == QAbstractSocket::IPv6Protocol ? a.toString() : h;
    static const QRegularExpression name(QStringLiteral("^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?(\\.[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?)*$"));
    return name.match(h).hasMatch() ? h : QString();
}

bool parseServerCode(const QString &code, WanServer *out, QString *why)
{
    auto no = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    const QStringList parts = code.trimmed().split(QLatin1Char('~'));
    if (parts.size() != 4 || parts.at(0) != QLatin1String("qbserver1"))
        return no(QCoreApplication::translate("qb::wan", "This is not a server code. It starts with \"qbserver1~\" and is printed by the sync server's install script."));
    const QString host = cleanServerHost(parts.at(1));
    if (host.isEmpty())
        return no(QCoreApplication::translate("qb::wan", "The server code names no valid server address."));
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    const QString fp = parts.at(2).toLower();
    if (fp != QLatin1String("-") && !hex.match(fp).hasMatch())
        return no(QCoreApplication::translate("qb::wan", "The server code's key fingerprint is not valid."));
    static const QRegularExpression token(QStringLiteral("^([A-Za-z0-9_-]{16,128}|-)$")); // ("-": a public server has no secret)
    if (!token.match(parts.at(3)).hasMatch())
        return no(QCoreApplication::translate("qb::wan", "The server code's secret is not valid."));
    if (out) {
        out->host = host;
        out->pin = fp == QLatin1String("-") ? QString() : fp;
        out->secret = parts.at(3) == QLatin1String("-") ? QString() : parts.at(3);
        out->quicPort = 0;
    }
    return true;
}

QString wanAddress(const QString &endpointId) { return QStringLiteral("iroh:") + endpointId.toLower(); }

QString endpointOfAddress(const QString &address)
{
    static const QRegularExpression rx(QStringLiteral("^iroh:([0-9a-f]{64})$"));
    const auto m = rx.match(address);
    return m.hasMatch() ? m.captured(1) : QString();
}

bool isWanAddress(const QString &address) { return address.startsWith(QLatin1String("iroh:")); }

WanNode::WanNode(const QByteArray &key, int testFlags, QObject *parent) : QObject(parent), m_key(key), m_flags(testFlags)
{
    m_id = wan::endpointIdOf(key);
}

WanNode::~WanNode()
{
    const QList<wan::Endpoint *> eps = m_eps.values();
    m_eps.clear();
    qDeleteAll(eps);
}

QList<wan::Endpoint *> WanNode::endpoints() const { return m_eps.values(); }

wan::Endpoint *WanNode::endpoint(const WanServer &server, QString *error)
{
    if (!server.isSet()) {
        if (error)
            *error = QCoreApplication::translate("qb::wan", "No sync server is set.");
        return nullptr;
    }
    const QString k = server.key();
    if (wan::Endpoint *e = m_eps.value(k)) {
        if (m_servers.value(k) == server)
            return e;
        m_eps.remove(k); // (the secret or the port changed: a new endpoint)
        delete e;
    }
    wan::Endpoint::Settings st;
    st.key = m_key;
    st.relayUrl = server.relayUrl();
    st.pin = server.pin;
    st.secret = server.secret;
    st.quicPort = server.quicPort;
    st.testFlags = m_flags;
    std::unique_ptr<wan::Endpoint> made = wan::Endpoint::create(st, error);
    if (!made)
        return nullptr;
    wan::Endpoint *e = made.release();
    if (m_id.isEmpty())
        m_id = e->id();
    m_eps.insert(k, e);
    m_servers.insert(k, server);
    connect(e, &wan::Endpoint::relayChanged, this, &WanNode::relayChanged);
    connect(e, &wan::Endpoint::incoming, this, [this, e](quint64 conn, const QString &peer) {
        auto *s = net::IrohStream::accept(e, conn, peer, this);
        connect(s, &net::ByteStream::opened, this, [this, s] {
            disconnect(s, nullptr, this, nullptr);
            emit incoming(s);
        });
        connect(s, &net::ByteStream::failed, this, [this, s] {
            if (s->error() == QLatin1String("NO_DIRECT_PATH"))
                emit incomingWithoutDirectPath(s->peerId());
            s->deleteLater();
        });
    });
    emit relayChanged();
    return e;
}

void WanNode::keepOnly(const QList<WanServer> &servers)
{
    QSet<QString> keep;
    for (const WanServer &s : servers)
        keep.insert(s.key());
    for (auto it = m_eps.begin(); it != m_eps.end();) {
        if (!keep.contains(it.key())) {
            wan::Endpoint *e = it.value();
            m_servers.remove(it.key());
            it = m_eps.erase(it);
            delete e;
        } else {
            ++it;
        }
    }
    emit relayChanged();
}

net::IrohStream *WanNode::dial(const WanServer &server, const QString &peerId, QObject *parent, QString *error)
{
    wan::Endpoint *e = endpoint(server, error);
    if (!e)
        return nullptr;
    return net::IrohStream::dial(e, peerId, parent);
}

} // namespace collab
} // namespace qb
