#include "core/collab/Blobs.h"

#include "core/SafeSave.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStorageInfo>

namespace qb {
namespace collab {

using namespace proto;

QString sha256Hex(const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()); }

bool isHashHex(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^[0-9a-f]{64}$"));
    return re.match(s).hasMatch();
}

// ---------------------------------------------------------------- BlobStore

QString BlobStore::path(const QString &hash) const { return m_dir + QLatin1Char('/') + hash; }
QString BlobStore::partialPath(const QString &hash) const
{
    // LIVESYNC-1: in a folder whose files are sealed, the bytes of a transfer that is not whole yet must not lie as plain text in the
    // project's folder (a sync program carries it): they go to the program's private folder (owner only, removed at the program's end)
    // (0.112.0: and not as plain text there either, the folder can be on a disk: crypto/Veil.h)
    if (isHashHex(hash) && vault::seals(path(hash))) {
        const QString priv = vault::privateFolder();
        if (!priv.isEmpty())
            return priv + QStringLiteral("/livesync-partial/") +
                   QString::fromLatin1(QCryptographicHash::hash(m_dir.toUtf8(), QCryptographicHash::Sha256).toHex().left(16)) + QLatin1Char('/') + hash +
                   QStringLiteral(".part");
    }
    return m_dir + QStringLiteral("/partial/") + hash + QStringLiteral(".part");
}
void BlobStore::dropStalePartials(qint64 olderThanMs)
{
    // the partial files of the folder itself: those of a sealed folder are leftovers of an earlier version (plain text), all go
    const bool sealed = vault::seals(path(QString(64, QLatin1Char('0'))));
    const QDir d(m_dir + QStringLiteral("/partial"));
    for (const QFileInfo &fi : d.entryInfoList(QDir::Files | QDir::NoDotAndDotDot))
        if (sealed || fi.lastModified().toMSecsSinceEpoch() < olderThanMs)
            QFile::remove(fi.absoluteFilePath());
}
bool BlobStore::has(const QString &hash) const { return isHashHex(hash) && QFileInfo(path(hash)).isFile(); }
qint64 BlobStore::size(const QString &hash) const { return has(hash) ? QFileInfo(path(hash)).size() : -1; }
qint64 BlobStore::partialSize(const QString &hash) const
{
    if (!isHashHex(hash))
        return 0;
    if (vault::seals(path(hash)))
        return veil::sizeOf(partialPath(hash));
    const QFileInfo fi(partialPath(hash));
    return fi.isFile() ? fi.size() : 0;
}
bool BlobStore::reserve(const QString &hash, const net::Link *who)
{
    QPointer<const net::Link> &p = m_reserved[hash];
    if (p && p != who && p->state() == net::Link::State::Ready)
        return false;
    p = who;
    return true;
}
void BlobStore::release(const QString &hash, const net::Link *who)
{
    if (const auto it = m_reserved.constFind(hash); it != m_reserved.constEnd() && (!it.value() || it.value() == who))
        m_reserved.erase(it);
}
void BlobStore::dropPartial(const QString &hash) { veil::remove(partialPath(hash)); }

QString BlobStore::put(const QByteArray &bytes, QString *error)
{
    const QString hash = sha256Hex(bytes);
    if (has(hash))
        return hash;
    QDir().mkpath(m_dir);
    if (!safesave::writeFile(path(hash), bytes, error))
        return QString();
    return hash;
}

bool BlobStore::read(const QString &hash, QByteArray *bytes, QString *error) const
{
    if (!isHashHex(hash)) {
        if (error)
            *error = QStringLiteral("not a hash");
        return false;
    }
    return vault::readFile(path(hash), bytes, error);
}

bool BlobStore::readHostsFile(const QString &hash, QByteArray *content) const
{
    QByteArray d;
    if (!read(hash, &d) || (vault::isSealedData(d.left(64)) && !vault::unseal(path(hash), d)))
        return false;
    *content = d;
    return true;
}

bool BlobStore::remove(const QString &hash) { return isHashHex(hash) && safesave::removeFile(path(hash)); }

QStringList BlobStore::hashes() const
{
    QStringList out;
    for (const QString &n : QDir(m_dir).entryList(QDir::Files))
        if (isHashHex(n))
            out << n;
    return out;
}

// ---------------------------------------------------------------- BlobHub

BlobHub::BlobHub(net::Link *link, BlobStore *store, QObject *parent) : QObject(parent), m_link(link), m_store(store)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(10);
    connect(&m_timer, &QTimer::timeout, this, &BlobHub::pump);
    m_free = [store] {
        QDir().mkpath(store->dir());
        return QStorageInfo(store->dir()).bytesAvailable();
    };
}

// (the store may be gone already: a link that ends goes a moment after its session. What it had reserved there is free by itself.)
BlobHub::~BlobHub()
{
    for (const In &in : std::as_const(m_in))
        if (in.own)
            veil::remove(in.part);
}

// the file of a transfer that is not whole yet: one that nobody else can read when the store is that of an encrypted project
static std::unique_ptr<QIODevice> partFile(bool veiled, const QString &part)
{
    if (veiled)
        return std::make_unique<veil::File>(part);
    return std::make_unique<QFile>(part);
}

// a transfer has ended: its file is kept to go on with later, or goes
void BlobHub::leave(const In &in, bool keepPart)
{
    if (in.part.isEmpty())
        return;
    if (in.own)
        veil::remove(in.part);
    else if (!keepPart)
        m_store->dropPartial(in.hash);
    if (!in.own)
        m_store->release(in.hash, m_link);
}

bool BlobHub::isReceiving(const QString &hash) const
{
    for (const In &in : m_in)
        if (in.hash == hash)
            return true;
    return false;
}

bool BlobHub::handleMessage(const QJsonObject &m)
{
    const QString type = m.value(QStringLiteral("t")).toString();
    if (is(type, T::BLOB_PUT)) {
        const QString transfer = m.value(QStringLiteral("transfer")).toString();
        const QString hash = m.value(QStringLiteral("hash")).toString();
        const qint64 size = qint64(m.value(QStringLiteral("size")).toDouble());
        const qint64 offset = qint64(m.value(QStringLiteral("offset")).toDouble());
        const QString re = m.value(QStringLiteral("id")).toString();
        auto refuse = [&](const char *code) {
            m_link->sendJson(errorMessage(QLatin1String(code), re, QString(), m.value(QStringLiteral("p")).toString()));
            emit failed(hash, QLatin1String(code));
            return true;
        };
        if (size > kMaxBlobBytes)
            return refuse("TOO_BIG");
        if (m_in.size() >= 64)
            return refuse("HOST_BUSY");
        if (m_store->has(hash)) { // already here: take the data frames and drop them, finish at BLOB_DONE
            m_in.insert(transfer, In{hash, size, size, QString(), false, false});
            return true;
        }
        In in{hash, size, offset, m_store->partialPath(hash), isReceiving(hash) || !m_store->reserve(hash, m_link), vault::seals(m_store->path(hash))};
        if (in.own)
            in.part.insert(in.part.size() - 5, QLatin1Char('-') + QString::fromLatin1(transferBytes(transfer).toHex()));
        const qint64 have = in.own ? 0 : m_store->partialSize(hash);
        if (const qint64 free = m_free(); free >= 0 && free < size - have + kSpareBytes) { // (-1: the system does not say)
            leave(in, true);
            return refuse("NO_SPACE");
        }
        QDir().mkpath(QFileInfo(in.part).absolutePath());
        if (offset != have) { // not where the partial file ends: start again if the sender starts at 0, else refuse
            if (offset != 0) {
                leave(in, true);
                return refuse("BAD_FRAME");
            }
            m_store->dropPartial(hash);
        }
        // (an empty blob has no data frames; BLOB_DONE finishes it)
        m_in.insert(transfer, in);
        return true;
    }
    if (is(type, T::BLOB_DONE)) {
        const QString transfer = m.value(QStringLiteral("transfer")).toString();
        if (!m_in.contains(transfer))
            return true;
        const In in = m_in.take(transfer);
        finishIn(transfer, in);
        return true;
    }
    return false;
}

bool BlobHub::handleData(const net::Frame &frame)
{
    QByteArray t16, bytes;
    quint64 offset = 0;
    if (!frame.dataParts(&t16, &offset, &bytes))
        return false;
    const QString transfer = QString::fromLatin1(t16.toHex());
    auto it = m_in.find(transfer);
    if (it == m_in.end())
        return false;
    if (m_store->has(it->hash)) { // already here
        it->have += bytes.size();
        return true;
    }
    if (qint64(offset) != it->have || it->have + bytes.size() > it->size) {
        failIn(transfer, QStringLiteral("BAD_FRAME"));
        return true;
    }
    // (0.111.0: nothing is left in Qt's buffer. A full disk or a quota shows when the bytes leave it; before, a small piece looked written,
    // the file was not whole at the end, and the device set the change aside as a recovery draft and did not send it again.)
    const std::unique_ptr<QIODevice> f = partFile(it->veiled, it->part);
    const bool written = f->open(QIODevice::Append | QIODevice::Unbuffered) && f->write(bytes) == bytes.size();
    f->close();
    if (!written) {
        failIn(transfer, QStringLiteral("STORAGE_FAILED"));
        return true;
    }
    it->have += bytes.size();
    return true;
}

void BlobHub::failIn(const QString &transfer, const QString &code)
{
    const In in = m_in.take(transfer);
    m_link->sendJson(errorMessage(code, QString(), QString()));
    leave(in, code == QLatin1String("STORAGE_FAILED"));
    emit failed(in.hash, code);
}

void BlobHub::finishIn(const QString &, const In &in)
{
    if (m_store->has(in.hash)) {
        leave(in, false);
        emit received(in.hash);
        return;
    }
    const QString part = in.part;
    if (in.have != in.size || QFileInfo(part).size() != in.size) {
        leave(in, false);
        m_link->sendJson(errorMessage(QStringLiteral("BAD_FRAME"), QString(), QStringLiteral("the blob is not whole")));
        emit failed(in.hash, QStringLiteral("BAD_FRAME"));
        return;
    }
    // the hash over the whole file, in pieces
    const std::unique_ptr<QIODevice> f = partFile(in.veiled, part);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (in.size > 0) {
        if (!f->open(QIODevice::ReadOnly)) {
            leave(in, true);
            emit failed(in.hash, QStringLiteral("STORAGE_FAILED"));
            return;
        }
        while (!f->atEnd())
            h.addData(f->read(1 << 20));
        f->close(); // (Windows deletes no file that is open)
    }
    if (QString::fromLatin1(h.result().toHex()) != in.hash) {
        leave(in, false);
        m_link->sendJson(errorMessage(QStringLiteral("HASH_MISMATCH"), QString(), QString()));
        emit failed(in.hash, QStringLiteral("HASH_MISMATCH"));
        return;
    }
    bool ok = false;
    if (in.size == 0) {
        ok = !m_store->put(QByteArray()).isEmpty();
    } else if (!vault::seals(m_store->path(in.hash))) {
        QDir().mkpath(m_store->dir());
        ok = !in.veiled && QFile::rename(part, m_store->path(in.hash)); // (veiled: the project is not encrypted any more since; it is sent again)
    } else {
        // LIVESYNC-8: an encrypted store gets the file encrypted in pieces, from the partial file into the blob's place
        QDir().mkpath(m_store->dir());
        bool handled = false;
        ok = f->open(QIODevice::ReadOnly) && vault::sealFile(*f, m_store->path(in.hash), m_store->path(in.hash), nullptr, &handled) && handled;
        f->close();
    }
    leave(in, !ok);
    if (!ok) {
        emit failed(in.hash, QStringLiteral("STORAGE_FAILED"));
        return;
    }
    emit received(in.hash);
}

QString BlobHub::request(const QString &hash)
{
    const QJsonObject m = make(QLatin1String(T::BLOB_GET), QString(),
                               QJsonObject{{QStringLiteral("hash"), hash}, {QStringLiteral("offset"), double(m_store->partialSize(hash))}});
    const QString id = m.value(QStringLiteral("id")).toString();
    m_requests.insert(id, hash);
    m_link->sendJson(m);
    return id;
}

void BlobHub::requestFailed(const QString &re, const QString &code)
{
    const auto it = m_requests.find(re);
    if (it == m_requests.end())
        return;
    const QString hash = it.value();
    m_requests.erase(it);
    emit failed(hash, code);
}

bool BlobHub::send(const QString &hash, const QString &re, const QString &sourcePath, qint64 offset)
{
    if (m_link->state() != net::Link::State::Ready)
        return false;
    Out o;
    o.hash = hash;
    o.re = re;
    o.transfer = newTransferId();
    if (!sourcePath.isEmpty()) {
        const QFileInfo fi(sourcePath);
        if (!fi.isFile())
            return false;
        o.sourcePath = sourcePath;
        o.size = fi.size();
    } else {
        if (!m_store->has(hash))
            return false;
        if (vault::seals(m_store->path(hash))) {
            o.fromMemory = true; // (read when its turn comes)
        } else {
            o.sourcePath = m_store->path(hash);
            o.size = QFileInfo(o.sourcePath).size();
        }
    }
    o.offset = offset;
    m_out << o;
    pump();
    return true;
}

bool BlobHub::sendBytes(const QString &hash, const QString &re, const QByteArray &bytes, qint64 offset)
{
    if (m_link->state() != net::Link::State::Ready || bytes.isEmpty())
        return false;
    Out o;
    o.hash = hash;
    o.re = re;
    o.transfer = newTransferId();
    o.fromMemory = true;
    o.bytes = bytes;
    o.offset = offset;
    m_out << o;
    pump();
    return true;
}

void BlobHub::sendAll(const QStringList &hashes)
{
    m_hold = true;
    for (const QString &h : hashes)
        send(h, QString());
    m_hold = false;
    if (!m_out.isEmpty())
        pump();
}

void BlobHub::pump()
{
    if (m_hold)
        return;
    while (!m_out.isEmpty()) {
        Out &o = m_out.first();
        bool stalled = false;
        // (0.111.0) the other side is told of a content when its turn comes: it takes no more than some at a time
        if (!o.begun) {
            if (m_link->state() != net::Link::State::Ready)
                return;
            if (o.fromMemory) {
                if (o.bytes.isEmpty() && !m_store->read(o.hash, &o.bytes)) {
                    m_link->sendJson(errorMessage(QStringLiteral("STORAGE_FAILED"), o.re, QStringLiteral("a blob cannot be read")));
                    m_out.removeFirst();
                    continue;
                }
                o.size = o.bytes.size();
            }
            if (o.offset < 0 || o.offset > o.size)
                o.offset = 0;
            QJsonObject put = make(QLatin1String(T::BLOB_PUT), QString(),
                                   QJsonObject{{QStringLiteral("transfer"), o.transfer},
                                               {QStringLiteral("hash"), o.hash},
                                               {QStringLiteral("size"), double(o.size)},
                                               {QStringLiteral("offset"), double(o.offset)}});
            if (!o.re.isEmpty())
                put.insert(QStringLiteral("re"), o.re);
            if (!m_link->sendJson(put))
                return;
            o.begun = true;
        }
        QFile f;
        if (!o.fromMemory && o.size > 0 && o.offset < o.size) {
            f.setFileName(o.sourcePath);
            if (!f.open(QIODevice::ReadOnly) || !f.seek(o.offset)) {
                m_link->sendJson(errorMessage(QStringLiteral("STORAGE_FAILED"), QString(), QStringLiteral("a blob cannot be read")));
                m_out.removeFirst();
                continue;
            }
        }
        while (o.offset < o.size) {
            if (m_link->state() != net::Link::State::Ready)
                return; // the link is gone: the sender asks again after reconnecting
            if (m_link->bytesWaiting() > kSendWindowBytes) {
                stalled = true;
                break;
            }
            const qint64 n = qMin<qint64>(net::limits::kMaxDataBytes, o.size - o.offset);
            const QByteArray chunk = o.fromMemory ? o.bytes.mid(int(o.offset), int(n)) : f.read(n);
            if (chunk.size() != n) {
                m_link->sendJson(errorMessage(QStringLiteral("STORAGE_FAILED"), QString(), QStringLiteral("a blob cannot be read")));
                o.offset = o.size + 1;
                break;
            }
            m_link->sendData(transferBytes(o.transfer), quint64(o.offset), chunk);
            o.offset += n;
        }
        if (stalled) {
            m_timer.start();
            return;
        }
        if (o.offset == o.size)
            m_link->sendJson(make(QLatin1String(T::BLOB_DONE), QString(), QJsonObject{{QStringLiteral("transfer"), o.transfer}}));
        m_out.removeFirst();
    }
    emit idle();
}

} // namespace collab
} // namespace qb
