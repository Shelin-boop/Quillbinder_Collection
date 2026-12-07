#pragma once
// 1.0 (card N3, item 164): what a TlsLink runs over. Live Sync's TLS 1.3, its proofs of identity and its frames travel over
// a byte stream: a TCP socket in the local network (TcpStream, here), or the one stream of an iroh connection over the
// internet (IrohStream, collab/net/IrohLink.h). Nothing above the Link boundary knows which.
//
// A stream starts Connecting (opened() when it is Open; failed() with error() when it never opens), carries bytes in
// both directions while Open, and ends Closed: ended() after an Open stream ended, by either side.
#include <QObject>
#include <QString>

class QTcpSocket;

namespace qb {
namespace collab {
namespace net {

class ByteStream : public QObject {
    Q_OBJECT
public:
    enum class State { Connecting, Open, Closing, Closed };
    explicit ByteStream(QObject *parent = nullptr) : QObject(parent) {}

    virtual State state() const = 0;
    // queues all of `bytes` for sending (nothing happens when the stream is not Open)
    virtual void write(const QByteArray &bytes) = 0;
    // what has arrived and was not read yet
    virtual QByteArray readAll() = 0;
    virtual qint64 bytesAvailable() const = 0;
    // bytes queued and not yet on the wire (Live Sync's flow control)
    virtual qint64 bytesToWrite() const = 0;
    // the peer's address for the writer's information and a log ("192.168.1.5", "iroh:<id>")
    virtual QString peerAddress() const = 0;
    // a short label of the two ends for a test build's trace
    virtual QString describe() const = 0;
    // ends the stream after what is still to be written: the peer reads everything, then the end
    virtual void finish() = 0;
    // drops the stream at once
    virtual void abort() = 0;
    // why it could not open or ended ("" for a normal end): a code for Link::closed (CONNECT_FAILED, NO_DIRECT_PATH ...)
    QString error() const { return err; }
    // true: the stream ends its own Connecting within a time of its own (with a code that says why); the link's handshake
    // time then starts when it is Open. false (TCP): the link's handshake time covers the connecting too
    virtual bool limitsItsOwnConnect() const { return false; }

signals:
    void opened();
    void readyRead();
    // an Open stream ended (the peer ended it, or the network)
    void ended();
    // the stream never opened (error() says why)
    void failed();
    void stateChanged(qb::collab::net::ByteStream::State state);

protected:
    QString err;
};

// a TCP socket as a ByteStream (it becomes the stream's child)
class TcpStream : public ByteStream {
    Q_OBJECT
public:
    explicit TcpStream(QTcpSocket *socket, QObject *parent = nullptr);
    QTcpSocket *socket() const { return sock; }

    State state() const override;
    void write(const QByteArray &bytes) override;
    QByteArray readAll() override;
    qint64 bytesAvailable() const override;
    qint64 bytesToWrite() const override;
    QString peerAddress() const override;
    QString describe() const override;
    void finish() override;
    void abort() override;

private:
    QTcpSocket *sock;
    bool wasOpen = false;
};

} // namespace net
} // namespace collab
} // namespace qb

Q_DECLARE_METATYPE(qb::collab::net::ByteStream::State)
