// The join code and the link: see JoinCode.h.
#include "core/collab/JoinCode.h"

#include "core/collab/Registry.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace qb {
namespace collab {

QString JoinCode::text() const
{
    QStringList parts{QStringLiteral("qbjoin1"), server.host, server.pin.isEmpty() ? QStringLiteral("-") : server.pin.toLower(),
                      server.secret.isEmpty() ? QStringLiteral("-") : server.secret, endpoint.toLower(),
                      QString::fromLatin1(secret.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)), uuid};
    if (server.port > 0 || server.quicPort > 0)
        parts << QString::number(server.port) << QString::number(server.quicPort);
    return parts.join(QLatin1Char('~'));
}

QString JoinCode::link() const
{
    // (the line has only letters, digits and "-_~.:" in it: nothing to escape but the colons of an IPv6 address)
    return joinScheme() + QStringLiteral("://join?code=") + QString::fromLatin1(QUrl::toPercentEncoding(text(), "~-_."));
}

bool isJoinLink(const QString &text)
{
    return text.trimmed().startsWith(joinScheme() + QStringLiteral("://join"), Qt::CaseInsensitive);
}

bool parseJoinCode(const QString &textOrLink, JoinCode *out, QString *why)
{
    auto no = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    QString t = textOrLink;
    t.remove(QRegularExpression(QStringLiteral("\\s")));
    if (isJoinLink(t)) {
        const QUrl url(t);
        const QString code = QUrlQuery(url).queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
        if (!url.isValid() || url.host().compare(QLatin1String("join"), Qt::CaseInsensitive) != 0 || code.isEmpty())
            return no(QCoreApplication::translate("qb::wan", "This link is not a whole join link. Ask the host for a new one."));
        t = code;
    }
    if (t.isEmpty())
        return no(QCoreApplication::translate("qb::wan", "Paste the join code or the link that the host's invitation shows."));
    const QStringList parts = t.split(QLatin1Char('~'));
    if (parts.first() != QLatin1String("qbjoin1") || (parts.size() != 7 && parts.size() != 9)) {
        if (parts.first() == QLatin1String("qbserver1"))
            return no(QCoreApplication::translate("qb::wan", "This is a server code, not a join code. A server code goes into File > Options > Live "
                                                             "Sync; the join code comes from the host's invitation."));
        return no(QCoreApplication::translate("qb::wan", "This is not a join code. It starts with \"qbjoin1~\"; the host's invitation shows it."));
    }
    WanServer s;
    QString w;
    if (!parseServerCode(QStringList{QStringLiteral("qbserver1"), parts.at(1), parts.at(2), parts.at(3)}.join(QLatin1Char('~')), &s, &w))
        return no(w);
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    const QString endpoint = parts.at(4).toLower();
    if (!hex.match(endpoint).hasMatch())
        return no(QCoreApplication::translate("qb::wan", "The join code does not name the host's device. Ask the host for a new one."));
    static const QRegularExpression b64(QStringLiteral("^[A-Za-z0-9_-]{43}$"));
    const QByteArray secret = QByteArray::fromBase64(parts.at(5).toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    if (!b64.match(parts.at(5)).hasMatch() || secret.size() != 32)
        return no(QCoreApplication::translate("qb::wan", "The join code is not whole. Copy it again, or ask the host for a new one."));
    if (!Registry::isUuid(parts.at(6)))
        return no(QCoreApplication::translate("qb::wan", "The join code does not name a project. Ask the host for a new one."));
    if (parts.size() == 9) {
        bool ok1 = false, ok2 = false;
        s.port = parts.at(7).toInt(&ok1);
        s.quicPort = parts.at(8).toInt(&ok2);
        if (!ok1 || !ok2 || s.port < 0 || s.port > 65535 || s.quicPort < 0 || s.quicPort > 65535)
            return no(QCoreApplication::translate("qb::wan", "The join code is not whole. Copy it again, or ask the host for a new one."));
    }
    if (out) {
        out->server = s;
        out->endpoint = endpoint;
        out->secret = secret;
        out->uuid = parts.at(6);
    }
    return true;
}

} // namespace collab
} // namespace qb
