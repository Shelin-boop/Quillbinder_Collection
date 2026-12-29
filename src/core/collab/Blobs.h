#pragma once
// Live Sync's blobs (0.99.0), section 3.5: file contents travel by their SHA-256, in data frames of at most 256 KiB, checked
// when they are whole, and resumable (a partial file is kept and the next BLOB_GET names the offset).
//   BlobStore  a folder of blobs named by their hash (the host's `livesync/incoming`, a client's `livesync-local/blobs`)
//   BlobHub    the blob traffic of one link: receives BLOB_PUT / data / BLOB_DONE, sends a blob, asks for one
// Limits: a blob is at most 2 GiB; before a transfer starts the free space must cover its size + 64 MiB (NO_SPACE); a sender
// does not queue more than 8 MiB on a link (it waits until the link has sent them).
#include "core/collab/net/Link.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <functional>

namespace qb {
namespace collab {

constexpr qint64 kMaxBlobBytes = qint64(2) * 1024 * 1024 * 1024;
constexpr qint64 kSpareBytes = qint64(64) * 1024 * 1024;
constexpr qint64 kSendWindowBytes = qint64(8) * 1024 * 1024;

QString sha256Hex(const QByteArray &bytes);
bool isHashHex(const QString &s);

class BlobStore {
public:
    explicit BlobStore(const QString &dir) : m_dir(dir) {}
    QString dir() const { return m_dir; }
    QString path(const QString &hash) const;
    QString partialPath(const QString &hash) const;
    bool has(const QString &hash) const;
    qint64 size(const QString &hash) const; // -1 when not there
    // stores `bytes` under their hash (checked); the hash is returned (empty with *error on failure)
    QString put(const QByteArray &bytes, QString *error = nullptr);
    // the bytes of a blob (false with a reason when it is not there or not readable)
    bool read(const QString &hash, QByteArray *bytes, QString *error = nullptr) const;
    // 0.112.0: what is in a file of the host whose bytes lie here. In an encrypted project they are the encrypted file, as the host has it
    // on its drive, with this folder's own encryption around it: both are taken off. (read() gives the bytes, for the drive.)
    bool readHostsFile(const QString &hash, QByteArray *content) const;
    bool remove(const QString &hash);
    QStringList hashes() const;
    qint64 partialSize(const QString &hash) const; // 0 when none
    void dropPartial(const QString &hash);
    // LIVESYNC-1: partial files that nothing wrote to since `olderThanMs` (ms since 1970); in a sealed folder every one (plain leftovers)
    void dropStalePartials(qint64 olderThanMs);
    // (0.111.0) one transfer at a time writes the partial file of a content; a second one (two devices send the same content at the same
    // time) gets a file of its own. Before, each broke the other's, and both devices sent it again and again.
    bool reserve(const QString &hash, const net::Link *who);
    void release(const QString &hash, const net::Link *who);

private:
    QString m_dir;
    QHash<QString, QPointer<const net::Link>> m_reserved;
};

class BlobHub : public QObject {
    Q_OBJECT
public:
    BlobHub(net::Link *link, BlobStore *store, QObject *parent = nullptr);
    ~BlobHub() override;
    // from now on the contents go into this store (nothing may be on its way)
    void setStore(BlobStore *store) { m_store = store; }
    // the free bytes of the drive that holds the store (a test replaces it)
    void setFreeSpaceProbe(std::function<qint64()> probe) { m_free = std::move(probe); }

    // BLOB_PUT and BLOB_DONE: true when the message was one of them (consumed). A failure is reported by failed().
    bool handleMessage(const QJsonObject &message);
    // a data frame; true when it belonged to a transfer under way
    bool handleData(const net::Frame &frame);

    // Sends a blob: BLOB_PUT {transfer, hash, size, offset}, the data frames and BLOB_DONE. `re` is the id of the request it
    // answers ("" for an unprompted upload). `sourcePath`: a file whose raw bytes are the blob (a stored project file);
    // empty: the store's blob. Returns false (nothing sent) when the blob is not there.
    bool send(const QString &hash, const QString &re, const QString &sourcePath = QString(), qint64 offset = 0);
    // ... from memory (0.111.0; not empty)
    bool sendBytes(const QString &hash, const QString &re, const QByteArray &bytes, qint64 offset = 0);
    // several of them for one request: idle() comes when all are on their way (0.111.0: before, after the first small one, and the host
    // had to answer that a content was missing)
    void sendAll(const QStringList &hashes);
    // BLOB_GET for `hash`, from the end of its partial file; returns the request's message id
    QString request(const QString &hash);
    // a BLOB_MISSING or other error answered a request: reports failed(hash, code)
    void requestFailed(const QString &re, const QString &code);
    bool isReceiving(const QString &hash) const;
    int receivingCount() const { return m_in.size(); }
    int sendingCount() const { return m_out.size(); }

signals:
    void received(const QString &hash);
    void failed(const QString &hash, const QString &code);
    // everything queued for sending has been sent
    void idle();

private:
    struct In {
        QString hash;
        qint64 size = 0;
        qint64 have = 0;
        QString part;     // the file it goes into
        bool own = false; // ... which no other transfer goes on with
        bool veiled = false; // 0.112.0: ... and which nobody but this program can read (crypto/Veil.h)
    };
    struct Out {
        QString transfer, hash, sourcePath, re;
        QByteArray bytes; // the whole blob when it comes from a sealed store
        bool fromMemory = false;
        qint64 size = 0, offset = 0;
        bool begun = false; // the other side was told of it
    };
    bool m_hold = false;
    void pump();
    void finishIn(const QString &transfer, const In &in);
    void failIn(const QString &transfer, const QString &code);
    void leave(const In &in, bool keepPart);
    net::Link *m_link;
    BlobStore *m_store;
    QHash<QString, In> m_in;           // transfer id -> state
    QHash<QString, QString> m_requests; // message id -> hash
    QList<Out> m_out;
    QTimer m_timer;
    std::function<qint64()> m_free;
};

} // namespace collab
} // namespace qb
