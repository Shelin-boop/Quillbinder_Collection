// The byte streams of Live Sync's links: see ByteStream.h.
#include "core/collab/net/ByteStream.h"

#include <QHostAddress>
#include <QTcpSocket>

namespace qb {
namespace collab {
namespace net {

TcpStream::TcpStream(QTcpSocket *socket, QObject *parent) : ByteStream(parent), sock(socket)
{
    qRegisterMetaType<qb::collab::net::ByteStream::State>();
    sock->setParent(this);
    wasOpen = sock->state() == QAbstractSocket::ConnectedState;
    // (Android 0.109.1) Live Sync's messages are small and, while someone writes, come every 80 ms: each goes out at once instead of
    // waiting until the other side has acknowledged the one before (Nagle's rule; with the other side's delayed acknowledgement that
    // can hold a message back for up to 200 ms). S-F09 on two emulated tablets: a word took 0.55 to 0.8 s from Desk to Laptop.
    if (wasOpen)
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(sock, &QTcpSocket::connected, this, [this] {
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        wasOpen = true;
        emit stateChanged(State::Open);
        emit opened();
    });
    connect(sock, &QTcpSocket::readyRead, this, &ByteStream::readyRead);
    connect(sock, &QTcpSocket::disconnected, this, [this] {
        if (wasOpen)
            emit ended();
    });
    connect(sock, &QAbstractSocket::errorOccurred, this, [this] {
        if (!wasOpen) {
            err = QStringLiteral("CONNECT_FAILED");
            emit failed();
        }
    });
    connect(sock, &QAbstractSocket::stateChanged, this, [this](QAbstractSocket::SocketState s) {
        if (s == QAbstractSocket::UnconnectedState || s == QAbstractSocket::ClosingState)
            emit stateChanged(state());
    });
}

ByteStream::State TcpStream::state() const
{
    switch (sock->state()) {
    case QAbstractSocket::ConnectedState:
        return State::Open;
    case QAbstractSocket::ClosingState:
        return State::Closing;
    case QAbstractSocket::UnconnectedState:
        return State::Closed;
    default:
        return State::Connecting;
    }
}

void TcpStream::write(const QByteArray &bytes)
{
    if (sock->state() == QAbstractSocket::ConnectedState)
        sock->write(bytes);
}

QByteArray TcpStream::readAll() { return sock->readAll(); }
qint64 TcpStream::bytesAvailable() const { return sock->bytesAvailable(); }
qint64 TcpStream::bytesToWrite() const { return sock->bytesToWrite(); }
QString TcpStream::peerAddress() const { return sock->peerAddress().toString(); }

QString TcpStream::describe() const
{
    return QStringLiteral("%1->%2").arg(unsigned(sock->localPort())).arg(unsigned(sock->peerPort()));
}

void TcpStream::finish()
{
    if (sock->state() == QAbstractSocket::ConnectedState)
        sock->disconnectFromHost(); // (after what is still to be written)
}

void TcpStream::abort()
{
    if (sock->state() != QAbstractSocket::UnconnectedState)
        sock->abort();
}

} // namespace net
} // namespace collab
} // namespace qb
