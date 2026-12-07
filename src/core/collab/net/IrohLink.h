#pragma once
// 1.0 (card N3, item 164): Live Sync over the internet. An IrohStream is the one byte stream of an iroh connection
// (core/WanEngine.h, libqbwan); a TlsLink runs over it as over a TCP socket, so Live Sync's TLS 1.3, its proofs and its
// frames are the same inside (the relay and iroh see only ciphertext of ciphertext).
//
// No project data through the relay: a stream is Open only while its connection's path is direct. A new connection waits
// for the direct path at most kDirectWaitMs and then fails with NO_DIRECT_PATH (the writer gets the help window); an Open
// stream whose path turns relayed ends with PATH_RELAYED (the link closes as any lost link: Not connected, the changes kept
// as drafts; it is dialed again and opens once the path is direct). The relay only finds the peer and passes the first
// bytes of iroh's own set-up.
//
// A WanNode (collab/WanNode.h) holds the device's endpoints: one per sync server (the program's, and a project's own where one is set), all
// with the device's one internet key, so a device has one endpoint id. It exists only while WAN is on.
#include "core/collab/net/ByteStream.h"

#include <QHash>
#include <QPointer>
#include <QTimer>
#include <memory>

namespace qb {
namespace wan {
class Endpoint;
}
namespace collab {
namespace net {

class IrohStream : public ByteStream {
    Q_OBJECT
public:
    static constexpr int kDirectWaitMs = 6000;
    // a stream that is not Open this long after the direct wait began ends with CONNECT_FAILED (the connection through the
    // server did not come up); TlsLink's handshake time starts only when the stream is Open
    static constexpr int kConnectMs = 15000;
    // a connection to `peerId` (64 hex digits); fails with CONNECT_FAILED when it cannot start
    static IrohStream *dial(wan::Endpoint *ep, const QString &peerId, QObject *parent = nullptr);
    // a connection that came in (its stream is open)
    static IrohStream *accept(wan::Endpoint *ep, quint64 conn, const QString &peerId, QObject *parent = nullptr);
    ~IrohStream() override;

    State state() const override { return st; }
    void write(const QByteArray &bytes) override;
    QByteArray readAll() override;
    qint64 bytesAvailable() const override { return in.size(); }
    qint64 bytesToWrite() const override;
    QString peerAddress() const override { return QStringLiteral("iroh:") + peer; }
    QString describe() const override;
    void finish() override;
    void abort() override;
    bool limitsItsOwnConnect() const override { return true; }

    QString peerId() const { return peer; }
    quint64 connection() const { return conn; }
    // QBWAN_PATH_* now, and the remote address of a direct path
    int path() const { return curPath; }
    QString pathAddress() const { return curAddress; }
    // the text of the library for a failure (for a log or a detail line)
    QString detail() const { return text; }

    // a test's shorter wait for the direct path
    static void setDirectWaitForTest(int ms);

private:
    IrohStream(wan::Endpoint *ep, QObject *parent);
    void wire();
    void onConnected(quint64 c, int status, const QString &t);
    void onReadable(quint64 c);
    void onWritable(quint64 c);
    void onPath(quint64 c, int p, const QString &address);
    void onClosed(quint64 c, int status, const QString &t);
    void drain();
    void flush();
    void open();
    void fail(const QString &code, const QString &why = QString());
    void endNow(const QString &code);
    void setSt(State s);

    QPointer<wan::Endpoint> ep;
    quint64 conn = 0;
    QString peer;
    QByteArray in, out;
    State st = State::Connecting;
    bool connected = false;  // the connection is up (its path may still be relayed)
    bool finishing = false;  // finish() was called: the end goes out once `out` is empty
    bool closeSent = false;
    int curPath = 0;
    QString curAddress;
    QString text;
    QTimer directWait;
    QTimer connectCap;
    QTimer finishCap;
};

} // namespace net
} // namespace collab
} // namespace qb
