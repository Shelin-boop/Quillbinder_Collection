#pragma once
// A very small HTTP server for the setup page (0.111.0), on Qt's sockets, in the main thread. It knows what one page needs and nothing
// more: GET, HEAD and POST of short forms, one answer per connection. Everything a stranger in the network can send has a limit: the
// length of the head and of the body, the time for both, the number of connections in all and from one address. A request is handed on
// whole and checked, or it is answered with an error here.
#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QTcpServer>

#include <functional>

class QTcpSocket;

namespace qbns {

struct HttpRequest {
    QByteArray method;                       // GET, HEAD or POST
    QByteArray path;                         // as sent, without the query ("/pair"); a query is refused: nothing here takes one
    QHash<QByteArray, QByteArray> headers;   // names in lower case
    QHash<QString, QString> form;            // the fields of a POST
    QHostAddress from;
    QByteArray header(const char *name) const { return headers.value(QByteArray(name)); }
    QByteArray cookie(const QByteArray &name) const;
};

struct HttpAnswer {
    int status = 200;
    QByteArray type = "text/html; charset=utf-8";
    QByteArray body;
    QList<QPair<QByteArray, QByteArray>> headers;
};

class HttpServer : public QObject
{
    Q_OBJECT
public:
    static constexpr int kMaxHead = 16 * 1024;
    static constexpr int kMaxBody = 8 * 1024;
    static constexpr int kMaxConnections = 64;
    static constexpr int kMaxPerAddress = 16;
    static constexpr int kTimeMs = 10000;

    using Handler = std::function<HttpAnswer(const HttpRequest &)>;
    explicit HttpServer(Handler handler, QObject *parent = nullptr);
    ~HttpServer() override;
    bool listen(const QHostAddress &address, quint16 port, QString *error = nullptr);
    quint16 port() const { return m_server.serverPort(); }
    void close();
    // whose connections are taken (unset: everybody's); any other is closed at once, without an answer
    void setAllowed(std::function<bool(const QHostAddress &)> allowed) { m_allowed = std::move(allowed); }

    // the pieces, for the checks: what `raw` holds. 0 = more has to come, 200 = *out is the request, else the status of the error
    static int parse(const QByteArray &raw, HttpRequest *out);
    static QByteArray statusText(int status);

private:
    void take();
    void answer(QTcpSocket *s, const HttpAnswer &a, bool withBody);
    QTcpServer m_server;
    Handler m_handler;
    std::function<bool(const QHostAddress &)> m_allowed;
    struct Connection {
        QHostAddress from;
        QByteArray raw;
        bool answered = false;
    };
    QHash<QTcpSocket *, Connection> m_connections;
};

} // namespace qbns
