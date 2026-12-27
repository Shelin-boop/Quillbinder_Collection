#include "core/crypto/Veil.h"

#include "core/SafeSave.h"
#include "core/third_party/monocypher/monocypher.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>

#include <algorithm>
#include <cstring>

namespace qb {
namespace veil {

struct Key {
    uint8_t key[32];
    QMutex lock;
    QList<QPair<qint64, QByteArray>> patches; // written over what was there already: the newest last
    Key() { QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(key), reinterpret_cast<quint32 *>(key) + 8); }
    ~Key()
    {
        crypto_wipe(key, sizeof key);
        for (auto &p : patches)
            crypto_wipe(p.second.data(), size_t(p.second.size()));
    }
};

namespace {
QMutex g_lock;
QHash<QString, std::shared_ptr<Key>> g_keys; // by the file's path

QString clean(const QString &path) { return QDir::cleanPath(QFileInfo(path).absoluteFilePath()); }

// the key stream is of blocks of 64 bytes, counted from the start of the file: any place of it can be read by itself
void cross(const Key &k, qint64 at, const char *in, char *out, qint64 n)
{
    static const uint8_t nonce[8] = {}; // (every file has a key of its own)
    qint64 block = at / 64;
    if (const qint64 into = at % 64; into && n > 0) {
        uint8_t stream[64];
        crypto_chacha20_djb(stream, nullptr, 64, k.key, nonce, uint64_t(block));
        const qint64 part = std::min<qint64>(n, 64 - into);
        for (qint64 i = 0; i < part; ++i)
            out[i] = char(uint8_t(in[i]) ^ stream[into + i]);
        crypto_wipe(stream, sizeof stream);
        in += part;
        out += part;
        n -= part;
        ++block;
    }
    if (n > 0)
        crypto_chacha20_djb(reinterpret_cast<uint8_t *>(out), reinterpret_cast<const uint8_t *>(in), size_t(n), k.key, nonce, uint64_t(block));
}
} // namespace

File::File(const QString &path) : m_file(path) {}

File::~File()
{
    if (isOpen())
        close();
}

bool File::open(OpenMode mode)
{
    const QString path = clean(m_file.fileName());
    if (mode & Append)
        mode |= WriteOnly; // (as QFile has it)
    const bool writes = mode & WriteOnly;
    {
        QMutexLocker l(&g_lock);
        std::shared_ptr<Key> k = g_keys.value(path);
        const bool there = k && m_file.exists();
        if (writes && ((mode & Truncate) || !there)) {
            k = std::make_shared<Key>();
            g_keys.insert(path, k);
            mode |= Truncate;
        } else if (!there) {
            setErrorString(QStringLiteral("this file was not written by this run of the program"));
            return false;
        }
        m_key = k;
    }
    OpenMode raw = ReadOnly;
    if (writes)
        raw = (mode & Truncate) ? OpenMode(ReadWrite | Truncate) : OpenMode(ReadWrite);
    // (nothing waits in Qt's buffer: a full drive is told by the write that did not fit, not by nobody when the file is closed)
    if (!m_file.open(raw | Unbuffered)) {
        setErrorString(m_file.errorString());
        return false;
    }
    if (writes)
        m_file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QIODevice::open((mode & ~OpenMode(Truncate)) | Unbuffered);
    if (mode & Append)
        return seek(m_file.size());
    return true;
}

void File::close()
{
    QIODevice::close();
    m_file.close();
    m_at = 0;
}

bool File::seek(qint64 pos)
{
    if (pos < 0 || pos > m_file.size() || !QIODevice::seek(pos))
        return false;
    m_at = pos;
    return true;
}

qint64 File::readData(char *data, qint64 maxSize)
{
    if (!m_file.seek(m_at))
        return -1;
    const qint64 n = m_file.read(data, maxSize);
    if (n <= 0)
        return n;
    cross(*m_key, m_at, data, data, n);
    {
        QMutexLocker l(&m_key->lock);
        for (const auto &[from, bytes] : std::as_const(m_key->patches)) {
            const qint64 a = std::max(from, m_at), b = std::min(from + bytes.size(), m_at + n);
            if (a < b)
                std::memcpy(data + (a - m_at), bytes.constData() + (a - from), size_t(b - a));
        }
    }
    m_at += n;
    return n;
}

qint64 File::writeData(const char *data, qint64 maxSize)
{
    if (openMode() & Append)
        m_at = m_file.size();
    qint64 done = 0;
    if (const qint64 over = std::min(maxSize, m_file.size() - m_at); over > 0) {
        QMutexLocker l(&m_key->lock);
        m_key->patches.append({m_at, QByteArray(data, over)});
        m_at += over;
        done = over;
    }
    QByteArray piece;
    while (done < maxSize) {
        const qint64 n = std::min<qint64>(maxSize - done, 1 << 20);
        piece.resize(n);
        cross(*m_key, m_at, data + done, piece.data(), n);
        if (!m_file.seek(m_at) || m_file.write(piece) != n) {
            setErrorString(m_file.errorString());
            return done > 0 ? done : -1;
        }
        m_at += n;
        done += n;
    }
    return done;
}

qint64 sizeOf(const QString &path)
{
    {
        QMutexLocker l(&g_lock);
        if (!g_keys.contains(clean(path)))
            return 0;
    }
    const QFileInfo fi(path);
    return fi.isFile() ? fi.size() : 0;
}

bool remove(const QString &path)
{
    {
        QMutexLocker l(&g_lock);
        g_keys.remove(clean(path));
    }
    return safesave::removeFile(path);
}

} // namespace veil
} // namespace qb
