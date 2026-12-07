// The byte stream of an iroh connection: see IrohLink.h.
#include "core/collab/net/IrohLink.h"

#include "core/WanEngine.h"

namespace qb {
namespace collab {
namespace net {

namespace {
int directWaitMs = IrohStream::kDirectWaitMs;
constexpr int kFinishCapMs = 8000; // the library waits at most 5 s for the peer's end after ours
} // namespace

void IrohStream::setDirectWaitForTest(int ms) { directWaitMs = ms > 0 ? ms : kDirectWaitMs; }

IrohStream::IrohStream(wan::Endpoint *e, QObject *parent) : ByteStream(parent), ep(e)
{
    qRegisterMetaType<qb::collab::net::ByteStream::State>();
    directWait.setSingleShot(true);
    connect(&directWait, &QTimer::timeout, this, [this] {
        if (st == State::Connecting)
            fail(QStringLiteral("NO_DIRECT_PATH"), QStringLiteral("no direct path within %1 ms").arg(directWaitMs));
    });
    finishCap.setSingleShot(true);
    connect(&finishCap, &QTimer::timeout, this, [this] { endNow(QString()); });
    // the stream's own limit for Connecting (the link's handshake time starts when it is Open)
    connectCap.setSingleShot(true);
    connect(&connectCap, &QTimer::timeout, this, [this] {
        if (st == State::Connecting)
            fail(connected ? QStringLiteral("NO_DIRECT_PATH") : QStringLiteral("CONNECT_FAILED"),
                 connected ? QStringLiteral("no direct path") : QStringLiteral("the connection through the server did not come up"));
    });
    connectCap.start(kConnectMs + directWaitMs);
}

IrohStream *IrohStream::dial(wan::Endpoint *e, const QString &peerId, QObject *parent)
{
    auto *s = new IrohStream(e, parent);
    s->peer = peerId.trimmed().toLower();
    QString why;
    s->conn = e ? e->connectTo(s->peer, &why) : 0;
    if (!s->conn) {
        // (a queued failure: whoever made the stream connects to it first)
        QTimer::singleShot(0, s, [s, why] { s->fail(QStringLiteral("CONNECT_FAILED"), why); });
        return s;
    }
    s->wire();
    return s;
}

IrohStream *IrohStream::accept(wan::Endpoint *e, quint64 c, const QString &peerId, QObject *parent)
{
    auto *s = new IrohStream(e, parent);
    s->peer = peerId.trimmed().toLower();
    s->conn = c;
    s->connected = true;
    s->wire();
    QTimer::singleShot(0, s, [s] {
        if (s->st != State::Connecting)
            return;
        if (s->ep)
            s->curPath = s->ep->path(s->conn, &s->curAddress);
        if (s->curPath == QBWAN_PATH_DIRECT)
            s->open();
        else
            s->directWait.start(directWaitMs);
    });
    return s;
}

IrohStream::~IrohStream()
{
    if (ep && conn)
        ep->release(conn); // (closes it first when it is still open)
}

void IrohStream::wire()
{
    if (!ep)
        return;
    connect(ep, &wan::Endpoint::connected, this, &IrohStream::onConnected);
    connect(ep, &wan::Endpoint::readable, this, &IrohStream::onReadable);
    connect(ep, &wan::Endpoint::writable, this, &IrohStream::onWritable);
    connect(ep, &wan::Endpoint::pathChanged, this, &IrohStream::onPath);
    connect(ep, &wan::Endpoint::closed, this, &IrohStream::onClosed);
    // the endpoint goes (WAN switched off): the stream ends with it
    connect(ep, &QObject::destroyed, this, [this] {
        conn = 0;
        if (st == State::Connecting)
            fail(QStringLiteral("CONNECT_FAILED"), QStringLiteral("Live Sync over the internet was switched off"));
        else if (st != State::Closed) {
            err = QStringLiteral("CONNECTION_LOST");
            setSt(State::Closed);
            emit ended();
        }
    });
}

void IrohStream::setSt(State s)
{
    if (st == s)
        return;
    st = s;
    emit stateChanged(s);
}

void IrohStream::open()
{
    directWait.stop();
    connectCap.stop();
    setSt(State::Open);
    emit opened();
    drain(); // (what came before the stream was Open)
}

void IrohStream::fail(const QString &code, const QString &why)
{
    if (st == State::Closed)
        return;
    directWait.stop();
    connectCap.stop();
    err = code;
    text = why;
    if (ep && conn)
        ep->close(conn);
    setSt(State::Closed);
    emit failed();
}

// the stream ends now (the connection is gone or dropped): an Open stream reports ended()
void IrohStream::endNow(const QString &code)
{
    if (st == State::Closed)
        return;
    const bool wasOpen = st == State::Open || st == State::Closing;
    finishCap.stop();
    directWait.stop();
    connectCap.stop();
    if (!code.isEmpty())
        err = code;
    if (ep && conn)
        ep->close(conn);
    setSt(State::Closed);
    if (wasOpen)
        emit ended();
    else
        emit failed();
}

void IrohStream::onConnected(quint64 c, int status, const QString &t)
{
    if (c != conn || st != State::Connecting)
        return;
    if (status != QBWAN_OK) {
        conn = 0; // (the library has forgotten it)
        fail(QStringLiteral("CONNECT_FAILED"), t);
        return;
    }
    connected = true;
    curPath = ep ? ep->path(conn, &curAddress) : 0;
    if (curPath == QBWAN_PATH_DIRECT)
        open();
    else
        directWait.start(directWaitMs);
}

void IrohStream::onPath(quint64 c, int p, const QString &address)
{
    if (c != conn)
        return;
    curPath = p;
    curAddress = address;
    if (st == State::Connecting && connected && p == QBWAN_PATH_DIRECT)
        open();
    else if ((st == State::Open || st == State::Closing) && p == QBWAN_PATH_RELAYED)
        endNow(QStringLiteral("PATH_RELAYED")); // (no project data through the relay)
}

void IrohStream::drain()
{
    if (!ep || !conn || st == State::Connecting)
        return;
    bool got = false, end = false;
    char buf[65536];
    for (;;) {
        const qint64 n = ep->read(conn, buf, qint64(sizeof(buf)));
        if (n > 0) {
            in.append(buf, qsizetype(n));
            got = true;
            continue;
        }
        if (n == QBWAN_CLOSED || n == QBWAN_UNKNOWN)
            end = true;
        break;
    }
    if (got && st != State::Closed)
        emit readyRead();
    if (end && st != State::Closed) {
        // the peer ended its side: everything it sent is read; this side ends too
        if (st == State::Open && out.isEmpty() && ep && conn && !closeSent) {
            closeSent = true;
            ep->close(conn);
        }
        endNow(QString());
    }
}

void IrohStream::onReadable(quint64 c)
{
    if (c == conn)
        drain();
}

void IrohStream::onWritable(quint64 c)
{
    if (c == conn)
        flush();
}

void IrohStream::onClosed(quint64 c, int status, const QString &t)
{
    if (c != conn)
        return;
    if (st == State::Connecting) {
        fail(QStringLiteral("CONNECT_FAILED"), t);
        return;
    }
    drain(); // (what was received before the end)
    if (status != QBWAN_OK && text.isEmpty())
        text = t;
    endNow(status == QBWAN_OK ? QString() : QStringLiteral("CONNECTION_LOST"));
}

void IrohStream::write(const QByteArray &bytes)
{
    if (st != State::Open || bytes.isEmpty())
        return;
    out.append(bytes);
    flush();
}

void IrohStream::flush()
{
    if (!ep || !conn)
        return;
    while (!out.isEmpty()) {
        const qint64 n = ep->write(conn, out.constData(), out.size());
        if (n > 0) {
            out.remove(0, qsizetype(n));
            continue;
        }
        if (n != QBWAN_WOULD_BLOCK)
            out.clear(); // (the connection is closed: nothing more can go)
        break;
    }
    if (out.isEmpty() && finishing && !closeSent) {
        closeSent = true;
        ep->close(conn); // (the library ends the stream after what was written, then the connection)
    }
}

QByteArray IrohStream::readAll()
{
    QByteArray b;
    b.swap(in);
    return b;
}

qint64 IrohStream::bytesToWrite() const
{
    const qint64 lib = (ep && conn) ? ep->pending(conn) : 0;
    return out.size() + qMax<qint64>(0, lib);
}

QString IrohStream::describe() const
{
    const QString own = ep ? ep->id().left(4) : QStringLiteral("-");
    return QStringLiteral("iroh %1->%2 #%3").arg(own, peer.left(4)).arg(conn);
}

void IrohStream::finish()
{
    if (st != State::Open)
        return;
    finishing = true;
    setSt(State::Closing);
    finishCap.start(kFinishCapMs);
    flush();
}

void IrohStream::abort()
{
    if (st == State::Closed)
        return;
    if (st == State::Connecting) {
        fail(QStringLiteral("CONNECT_FAILED"));
        return;
    }
    endNow(QString());
}

} // namespace net
} // namespace collab
} // namespace qb
