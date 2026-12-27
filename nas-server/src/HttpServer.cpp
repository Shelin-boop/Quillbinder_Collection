#include "HttpServer.h"

#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

namespace qbns {

namespace {
// a header's name: the letters RFC 9110 allows
bool isToken(const QByteArray &s)
{
    if (s.isEmpty())
        return false;
    for (const char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || QByteArrayView("!#$%&'*+-.^_`|~").contains(c)))
            return false;
    return true;
}
QHostAddress plain(const QHostAddress &a)
{
    bool v4 = false;
    const quint32 n = a.toIPv4Address(&v4);
    return v4 ? QHostAddress(n) : a;
}
} // namespace

QByteArray HttpRequest::cookie(const QByteArray &name) const
{
    for (const QByteArray &part : header("cookie").split(';')) {
        const QByteArray p = part.trimmed();
        if (p.startsWith(name + '='))
            return p.mid(name.size() + 1);
    }
    return QByteArray();
}

QByteArray HttpServer::statusText(int status)
{
    switch (status) {
    case 200: return "OK";
    case 303: return "See Other";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 413: return "Content Too Large";
    case 415: return "Unsupported Media Type";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    default: return "Error";
    }
}

int HttpServer::parse(const QByteArray &raw, HttpRequest *out)
{
    const qsizetype end = raw.indexOf("\r\n\r\n");
    if (end < 0)
        return raw.size() > kMaxHead ? 431 : 0;
    if (end > kMaxHead)
        return 431;
    const QList<QByteArray> lines = raw.left(end).split('\n');
    HttpRequest r;
    {
        const QList<QByteArray> first = lines.first().trimmed().split(' ');
        if (first.size() != 3 || !first.at(2).startsWith("HTTP/1."))
            return 400;
        r.method = first.at(0);
        r.path = first.at(1);
    }
    if (r.method != "GET" && r.method != "HEAD" && r.method != "POST")
        return 405;
    if (!r.path.startsWith('/') || r.path.size() > 200)
        return 400;
    for (const char c : std::as_const(r.path))
        if (c <= ' ' || c > '~' || c == '?' || c == '%' || c == '#')
            return 404;
    if (lines.size() > 100)
        return 431;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        QByteArray l = lines.at(i);
        if (l.endsWith('\r'))
            l.chop(1);
        const qsizetype colon = l.indexOf(':');
        if (colon <= 0 || !isToken(l.left(colon)) || l.contains('\0') || l.contains('\r'))
            return 400;
        const QByteArray name = l.left(colon).toLower();
        // (a second one of these would let two readers of the request understand it differently)
        if (r.headers.contains(name) && (name == "content-length" || name == "host" || name == "origin" || name == "content-type"))
            return 400;
        const QByteArray value = l.mid(colon + 1).trimmed();
        r.headers.insert(name, r.headers.contains(name) ? r.headers.value(name) + (name == "cookie" ? "; " : ", ") + value : value);
    }
    if (r.headers.contains("transfer-encoding"))
        return 501;
    qint64 length = 0;
    if (r.headers.contains("content-length")) {
        const QByteArray v = r.header("content-length");
        bool ok = !v.isEmpty() && v.size() <= 9;
        for (const char c : v)
            ok = ok && c >= '0' && c <= '9';
        if (!ok)
            return 400;
        length = v.toLongLong();
    }
    if (length > kMaxBody)
        return 413;
    if (r.method != "POST" && length > 0)
        return 400;
    if (raw.size() - (end + 4) < length)
        return 0;
    if (r.method == "POST") {
        if (length > 0 && r.header("content-type").split(';').first().trimmed().toLower() != "application/x-www-form-urlencoded")
            return 415;
        QByteArray body = raw.mid(end + 4, length);
        body.replace('+', ' ');
        const QList<QByteArray> parts = body.split('&');
        if (parts.size() > 20)
            return 400;
        for (const QByteArray &p : parts) {
            const qsizetype eq = p.indexOf('=');
            if (eq > 0)
                r.form.insert(QUrl::fromPercentEncoding(p.left(eq)), QUrl::fromPercentEncoding(p.mid(eq + 1)));
        }
        body.fill('\0');
    }
    *out = r;
    return 200;
}

HttpServer::HttpServer(Handler handler, QObject *parent) : QObject(parent), m_handler(std::move(handler))
{
    connect(&m_server, &QTcpServer::newConnection, this, &HttpServer::take);
}

HttpServer::~HttpServer() { close(); }

bool HttpServer::listen(const QHostAddress &address, quint16 port, QString *error)
{
    if (m_server.listen(address, port))
        return true;
    if (error)
        *error = m_server.errorString();
    return false;
}

void HttpServer::close()
{
    m_server.close();
    const QList<QTcpSocket *> all = m_connections.keys();
    m_connections.clear();
    for (QTcpSocket *s : all) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
}

void HttpServer::take()
{
    while (QTcpSocket *s = m_server.nextPendingConnection()) {
        const QHostAddress from = plain(s->peerAddress());
        int same = 0;
        for (const Connection &c : std::as_const(m_connections))
            same += c.from == from;
        if ((m_allowed && !m_allowed(from)) || m_connections.size() >= kMaxConnections || same >= kMaxPerAddress) {
            s->abort();
            s->deleteLater();
            continue;
        }
        Connection c;
        c.from = from;
        m_connections.insert(s, c);
        s->setReadBufferSize(kMaxHead + kMaxBody + 4);
        connect(s, &QTcpSocket::disconnected, this, [this, s] {
            m_connections.remove(s);
            s->deleteLater();
        });
        connect(s, &QTcpSocket::readyRead, this, [this, s] {
            const auto it = m_connections.find(s);
            if (it == m_connections.end())
                return;
            if (it->answered) { // (what comes after the answer is not read: one request per connection)
                s->readAll();
                return;
            }
            it->raw += s->readAll();
            HttpRequest r;
            const int state = parse(it->raw, &r);
            if (state == 0)
                return;
            it->answered = true;
            it->raw.fill('\0'); // (a password may be in it)
            it->raw.clear();
            if (state != 200) {
                HttpAnswer a;
                a.status = state;
                a.type = "text/plain; charset=utf-8";
                a.body = statusText(state) + '\n';
                answer(s, a, true);
                return;
            }
            r.from = it->from;
            const bool head = r.method == "HEAD";
            answer(s, m_handler(r), !head);
        });
        // (the whole request, and later the whole answer, within the time)
        QTimer::singleShot(kTimeMs, s, [this, s] {
            const auto it = m_connections.find(s);
            if (it == m_connections.end())
                return;
            if (!it->answered) {
                it->answered = true;
                HttpAnswer a;
                a.status = 408;
                a.type = "text/plain; charset=utf-8";
                a.body = "Request Timeout\n";
                answer(s, a, true);
            }
            QTimer::singleShot(kTimeMs, s, [s] { s->abort(); });
        });
    }
}

void HttpServer::answer(QTcpSocket *s, const HttpAnswer &a, bool withBody)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(a.status) + ' ' + statusText(a.status) + "\r\n";
    out += "Content-Type: " + a.type + "\r\nContent-Length: " + QByteArray::number(a.body.size()) + "\r\nConnection: close\r\n";
    // no copy of the page anywhere, nothing from another place in it, no other page around it, no address handed on to other places
    // ("no-referrer" would make a browser hide the origin of the page's own forms as well, and that origin is checked: SetupPage)
    out += "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: same-origin\r\n"
           "Cross-Origin-Resource-Policy: same-origin\r\nCross-Origin-Opener-Policy: same-origin\r\n"
           "Content-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; connect-src 'self'; img-src 'self'; "
           "form-action 'self'; base-uri 'none'; frame-ancestors 'none'\r\n";
    for (const auto &h : a.headers)
        out += h.first + ": " + h.second + "\r\n";
    out += "\r\n";
    if (withBody)
        out += a.body;
    s->write(out);
    s->disconnectFromHost();
}

} // namespace qbns
