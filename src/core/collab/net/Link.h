#pragma once
// The boundary between Live Sync's protocol and the network (0.99.0): a Link carries frames to one peer. TlsLink is the
// real one (TLS 1.3 over a TCP socket); MemLink is a fake network for the tests; a transport over the internet would be
// one more Link. Nothing above this boundary knows what carries the frames.
#include "core/collab/net/Frames.h"

#include <QCoreApplication>
#include <QEvent>
#include <QObject>
#include <QString>

namespace qb {
namespace collab {
namespace net {

// what a link knows of the other end
struct PeerInfo {
    enum class Trust {
        None,    // not known yet (the handshake is not done)
        Unknown, // a key we have not paired with and do not take now (the link says NOT_PAIRED and closes)
        Pairing, // a key we have not paired with, taken only for a pairing exchange
        Paired,  // the key is in the peer store
        Member,  // the key is in the signed membership of the project asked for
    };
    QByteArray publicKey; // the peer's public key (DER SubjectPublicKeyInfo), for signed records (membership)
    QByteArray pin;      // SHA-256 of the peer's public key (DER SubjectPublicKeyInfo), 32 bytes
    QString deviceId;    // the first 16 bytes of the pin as hex (32 characters); what the peer's HELLO must say
    QString address;     // the peer's network address (for the writer's information only)
    Trust trust = Trust::None;
};

class Link : public QObject {
    Q_OBJECT
public:
    enum class State { Connecting, Handshaking, Ready, Closed };
    explicit Link(QObject *parent = nullptr) : QObject(parent) {}

    virtual State state() const = 0;
    virtual PeerInfo peer() const = 0;
    // false when the link is not ready or the frame is not allowed (too big, unknown kind): nothing is sent then
    virtual bool send(const Frame &frame) = 0;
    // bytes accepted but not yet on the wire (for the protocol's flow control)
    virtual qint64 bytesWaiting() const = 0;
    // (0.111.0) the other end is this program itself or one of its windows: any number of messages a second is right. A window was cut off
    // from its service, and could only read from then on, when the service told it of some hundred changes at once.
    virtual void setOwnProgram() {}
    // closes at once; the code (BAD_FRAME, ...) is what closed() reports
    virtual void close(const QString &code = QString()) = 0;
    // the code the link was closed with ("" for a normal close); valid once state() is Closed
    QString closeCode() const { return code; }

    bool sendJson(const QJsonObject &o) { return send(Frame::json(o)); }
    bool sendData(const QByteArray &transfer16, quint64 offset, const QByteArray &bytes)
    {
        return send(Frame::data(transfer16, offset, bytes));
    }

signals:
    void stateChanged(qb::collab::net::Link::State state);
    // a frame of the peer (only once the link is Ready)
    void frameReceived(const qb::collab::net::Frame &frame);
    void closed(const QString &code);

protected:
    // (0.113.0) What came in is worked on while the link (and its socket) is on the stack, and that work can run an event loop of its own: a
    // question, or the key store of the system that waits for its password. When the other end closes the link meanwhile, deleteLater() would
    // free it in the middle of its own work. A link that is busy is freed after that instead.
    class Busy {
    public:
        explicit Busy(Link *l) : link(l) { ++link->m_busy; }
        ~Busy()
        {
            if (--link->m_busy == 0 && link->m_freeAfter)
                QCoreApplication::postEvent(link, new QEvent(freeEvent()));
        }
        Busy(const Busy &) = delete;
        Busy &operator=(const Busy &) = delete;

    private:
        Link *link;
    };
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::DeferredDelete && m_busy > 0) {
            m_freeAfter = true;
            return true;
        }
        if (e->type() == freeEvent()) {
            if (m_busy == 0)
                delete this; // (as QObject does it for deleteLater(); busy again: once more after that)
            return true;
        }
        return QObject::event(e);
    }

    QString code;

private:
    static QEvent::Type freeEvent()
    {
        static const int type = QEvent::registerEventType();
        return QEvent::Type(type);
    }
    int m_busy = 0;
    bool m_freeAfter = false;
};

} // namespace net
} // namespace collab
} // namespace qb

Q_DECLARE_METATYPE(qb::collab::net::Frame)
Q_DECLARE_METATYPE(qb::collab::net::Link::State)
