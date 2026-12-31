// The OpenPGP layer over RNP (0.99.0): see OpenPgp.h. Without RNP (QB_HAVE_RNP not set) every call fails with
// Error::Unavailable.
#include "core/crypto/OpenPgp.h"

#include "core/Paths.h"
#include "core/SafeSave.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimeZone>
#include <cstring>
#include <utility>
#include <vector>
#include <zlib.h>

#ifdef QB_HAVE_RNP
#include <rnp/rnp.h>
#include <rnp/rnp_err.h>
#endif

namespace qb {
namespace crypto {

namespace {
QString say(const char *text) { return QCoreApplication::translate("qb::crypto", text); }
} // namespace

void wipe(QByteArray &data)
{
    if (data.isEmpty())
        return;
    volatile char *p = data.data(); // (detaches first: the bytes wiped are this buffer's own)
    for (qsizetype i = 0; i < data.size(); ++i)
        p[i] = 0;
    data.clear();
}

QString errorText(Error error)
{
    switch (error) {
    case Error::None:
        return QString();
    case Error::Unavailable:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This build of Quillbinder has no encryption."));
    case Error::WrongPassphrase:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The passphrase is not right."));
    case Error::Locked:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The key is locked: enter its passphrase first."));
    case Error::NoSecretKey:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file is encrypted to a key whose secret part is not on this device."));
    case Error::Damaged:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file is damaged or was changed after it was encrypted."));
    case Error::Unprotected:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file was encrypted without an integrity check (an old kind of OpenPGP file) and is not opened."));
    case Error::ForeignKey:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "Quillbinder uses only OpenPGP keys of version 4 on Curve25519 (Ed25519 and Cv25519)."));
    case Error::NotAKey:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file holds no OpenPGP key."));
    case Error::UnknownKey:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The key is not in Quillbinder's key ring."));
    case Error::NoRecipient:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "There is no key to encrypt to."));
    case Error::TooLarge:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The decrypted text would be too large."));
    case Error::Io:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file could not be read or written."));
    case Error::Failed:
        break;
    }
    return say(QT_TRANSLATE_NOOP("qb::crypto", "The encryption failed."));
}

QString groupedFingerprint(const QString &fingerprint)
{
    static const QRegularExpression hex(QStringLiteral("^[0-9A-Fa-f]{40}$"));
    if (!hex.match(fingerprint).hasMatch())
        return fingerprint;
    const QString f = fingerprint.toUpper();
    QString out;
    for (int i = 0; i < 10; ++i) {
        if (i)
            out += i == 5 ? QLatin1String("  ") : QLatin1String(" ");
        out += f.mid(i * 4, 4);
    }
    return out;
}

bool looksEncrypted(const QByteArray &head)
{
    const QByteArray start = head.left(64).trimmed();
    if (start.startsWith("-----BEGIN PGP MESSAGE-----"))
        return true;
    if (head.isEmpty())
        return false;
    const auto b = static_cast<unsigned char>(head.at(0));
    if (!(b & 0x80))
        return false;
    const int tag = (b & 0x40) ? (b & 0x3f) : ((b >> 2) & 0x0f);
    return tag == 1 || tag == 3; // a public-key or a symmetric-key encrypted session key
}

QStringList messageKeyIds(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? messageKeyIdsIn(f.read(16 * 1024)) : QStringList();
}

QStringList messageKeyIdsIn(const QByteArray &d)
{
    QStringList out;
    const auto at = [&d](qsizetype i) { return static_cast<unsigned char>(d.at(i)); };
    qsizetype pos = 0;
    while (pos + 2 < d.size()) {
        const unsigned char b = at(pos);
        if (!(b & 0x80))
            break;
        int tag;
        qsizetype len, body;
        if (b & 0x40) {
            tag = b & 0x3f;
            const unsigned char o1 = at(pos + 1);
            if (o1 < 192) {
                len = o1;
                body = pos + 2;
            } else if (o1 < 224 && pos + 2 < d.size()) {
                len = (qsizetype(o1 - 192) << 8) + at(pos + 2) + 192;
                body = pos + 3;
            } else if (o1 == 255 && pos + 5 < d.size()) {
                len = (qsizetype(at(pos + 2)) << 24) | (qsizetype(at(pos + 3)) << 16) | (qsizetype(at(pos + 4)) << 8) | at(pos + 5);
                body = pos + 6;
            } else {
                break;
            }
        } else {
            tag = (b >> 2) & 0x0f;
            const int type = b & 3;
            if (type == 3)
                break;
            const int n = type == 0 ? 1 : type == 1 ? 2 : 4;
            if (pos + n >= d.size())
                break;
            len = 0;
            for (int i = 1; i <= n; ++i)
                len = (len << 8) | at(pos + i);
            body = pos + 1 + n;
        }
        if (tag != 1)
            break;
        if (body + 9 <= d.size() && at(body) == 3)
            out << QString::fromLatin1(d.mid(body + 1, 8).toHex().toUpper());
        pos = body + len;
    }
    return out;
}

bool isWholeMessage(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const qint64 size = f.size();
    qint64 pos = 0;
    int sessionKeys = 0;
    bool data = false;
    auto byte = [&f, &pos](int *b) {
        char c;
        if (!f.seek(pos) || f.read(&c, 1) != 1)
            return false;
        ++pos;
        *b = static_cast<unsigned char>(c);
        return true;
    };
    while (pos < size) {
        if (data)
            return false; // nothing may follow the encrypted data
        int b = 0;
        if (!byte(&b) || !(b & 0x80))
            return false;
        int tag;
        if (b & 0x40) {
            tag = b & 0x3f;
            // new format: one length, or partial lengths (a power of two each) until a last whole one
            for (;;) {
                int o1 = 0;
                if (!byte(&o1))
                    return false;
                qint64 len;
                bool partial = false;
                if (o1 < 192) {
                    len = o1;
                } else if (o1 < 224) {
                    int o2 = 0;
                    if (!byte(&o2))
                        return false;
                    len = (qint64(o1 - 192) << 8) + o2 + 192;
                } else if (o1 == 255) {
                    len = 0;
                    for (int i = 0; i < 4; ++i) {
                        int o = 0;
                        if (!byte(&o))
                            return false;
                        len = (len << 8) | o;
                    }
                } else {
                    len = qint64(1) << (o1 & 0x1f);
                    partial = true;
                }
                if (len > size - pos)
                    return false; // cut off
                pos += len;
                if (!partial)
                    break;
            }
        } else {
            tag = (b >> 2) & 0x0f;
            const int type = b & 3;
            if (type == 3)
                return false; // a length "to the end": cannot be told whole
            qint64 len = 0;
            for (int i = 0; i < (type == 0 ? 1 : type == 1 ? 2 : 4); ++i) {
                int o = 0;
                if (!byte(&o))
                    return false;
                len = (len << 8) | o;
            }
            if (len > size - pos)
                return false;
            pos += len;
        }
        if (tag == 1 || tag == 3)
            ++sessionKeys;
        else if (tag == 18 || tag == 20)
            data = true;
        else
            return false;
    }
    return sessionKeys > 0 && data && pos == size;
}

namespace {

// --- a small reader of OpenPGP packet headers (RFC 4880 section 4.2), to name what a key file holds before RNP reads
// it: the version and the algorithm of each key packet (RNP cannot read keys of version 5 or 6 at all)
struct KeyPacket {
    int tag = 0;      // 5 secret key, 6 public key, 7 secret subkey, 14 public subkey
    int version = 0;
    int algorithm = 0;
    qsizetype start = 0, end = 0; // of the whole packet in the data
};

// every packet's (tag, start, body start, end); false when the data is no sequence of whole packets
bool scanPackets(const QByteArray &data, QList<KeyPacket> *keys, QList<QPair<qsizetype, qsizetype>> *spans,
                 QList<int> *tags)
{
    const auto *p = reinterpret_cast<const unsigned char *>(data.constData());
    const qsizetype n = data.size();
    qsizetype i = 0;
    while (i < n) {
        const qsizetype start = i;
        const unsigned char b = p[i++];
        if (!(b & 0x80))
            return false;
        int tag;
        qsizetype len = 0;
        if (b & 0x40) { // new format
            tag = b & 0x3f;
            if (i >= n)
                return false;
            const unsigned char l0 = p[i++];
            if (l0 < 192) {
                len = l0;
            } else if (l0 < 224) {
                if (i >= n)
                    return false;
                len = ((l0 - 192) << 8) + p[i++] + 192;
            } else if (l0 == 255) {
                if (i + 4 > n)
                    return false;
                len = (qsizetype(p[i]) << 24) | (qsizetype(p[i + 1]) << 16) | (qsizetype(p[i + 2]) << 8) | p[i + 3];
                i += 4;
            } else {
                return false; // partial lengths: never used by key packets
            }
        } else { // old format
            tag = (b >> 2) & 0x0f;
            const int lt = b & 3;
            const int bytes = lt == 0 ? 1 : lt == 1 ? 2 : lt == 2 ? 4 : 0;
            if (bytes == 0) {
                len = n - i; // indeterminate: to the end
            } else {
                if (i + bytes > n)
                    return false;
                for (int k = 0; k < bytes; ++k)
                    len = (len << 8) | p[i + k];
                i += bytes;
            }
        }
        if (len < 0 || i + len > n)
            return false;
        if (tag == 5 || tag == 6 || tag == 7 || tag == 14) {
            KeyPacket k;
            k.tag = tag;
            k.start = start;
            k.end = i + len;
            if (len >= 1)
                k.version = p[i];
            const qsizetype algoAt = k.version == 3 || k.version == 2 ? 7 : 5;
            if (len > algoAt)
                k.algorithm = p[i + algoAt];
            if (keys)
                keys->append(k);
        }
        if (spans)
            spans->append({start, i + len});
        if (tags)
            tags->append(tag);
        i += len;
    }
    return true;
}

QString algorithmName(int algorithm)
{
    switch (algorithm) {
    case 1: case 2: case 3: return QStringLiteral("RSA");
    case 16: case 20: return QStringLiteral("ElGamal");
    case 17: return QStringLiteral("DSA");
    case 18: return QStringLiteral("ECDH");
    case 19: return QStringLiteral("ECDSA");
    case 22: return QStringLiteral("EdDSA");
    case 25: return QStringLiteral("X25519");
    case 26: return QStringLiteral("X448");
    case 27: return QStringLiteral("Ed25519");
    case 28: return QStringLiteral("Ed448");
    default: break;
    }
    return QStringLiteral("%1").arg(algorithm);
}

// why a key packet of this kind is refused ("" when it may be read)
QString packetRefusal(const KeyPacket &k)
{
    if (k.version == 5 || k.version == 6)
        return say(QT_TRANSLATE_NOOP("qb::crypto", "It is a key of version %1 (Quillbinder uses keys of version 4).")).arg(k.version);
    if (k.version != 4)
        return say(QT_TRANSLATE_NOOP("qb::crypto", "It is a key of version %1 (Quillbinder uses keys of version 4).")).arg(k.version);
    if (k.algorithm == 18 || k.algorithm == 22)
        return QString(); // the curve is looked at once RNP has read the key
    if (k.algorithm >= 29 && k.algorithm != 100)
        return say(QT_TRANSLATE_NOOP("qb::crypto", "It uses an algorithm Quillbinder does not use (%1, possibly post-quantum).")).arg(algorithmName(k.algorithm));
    return say(QT_TRANSLATE_NOOP("qb::crypto", "It is an %1 key (Quillbinder uses Ed25519 and Cv25519 keys only).")).arg(algorithmName(k.algorithm));
}

// the armored blocks of a text, or the data itself when it is binary
QList<QByteArray> armorBlocks(const QByteArray &data)
{
    QList<QByteArray> blocks;
    qsizetype from = 0;
    for (;;) {
        const qsizetype begin = data.indexOf("-----BEGIN PGP ", from);
        if (begin < 0)
            break;
        const qsizetype endTag = data.indexOf("-----END PGP ", begin);
        if (endTag < 0) {
            blocks.append(data.mid(begin)); // cut off: RNP says so
            break;
        }
        qsizetype end = data.indexOf("-----", endTag + 13);
        end = end < 0 ? data.size() : end + 5;
        blocks.append(data.mid(begin, end - begin));
        from = end;
    }
    if (blocks.isEmpty() && !data.trimmed().isEmpty())
        blocks.append(data);
    return blocks;
}

} // namespace

#ifdef QB_HAVE_RNP

namespace {

QString fromRnp(char *s)
{
    const QString r = s ? QString::fromUtf8(s) : QString();
    rnp_buffer_destroy(s);
    return r;
}

QByteArray normalized(const QByteArray &passphrase)
{
    return QString::fromUtf8(passphrase).normalized(QString::NormalizationForm_C).toUtf8();
}

// a key handle that goes away with its scope
struct Key {
    rnp_key_handle_t h = nullptr;
    Key() = default;
    explicit Key(rnp_key_handle_t k) : h(k) {}
    Key(const Key &) = delete;
    Key &operator=(const Key &) = delete;
    Key(Key &&o) noexcept : h(o.h) { o.h = nullptr; }
    Key &operator=(Key &&o) noexcept
    {
        if (this != &o) {
            if (h)
                rnp_key_handle_destroy(h);
            h = o.h;
            o.h = nullptr;
        }
        return *this;
    }
    ~Key() { if (h) rnp_key_handle_destroy(h); }
    explicit operator bool() const { return h != nullptr; }
};

Key locate(rnp_ffi_t ffi, const char *type, const QString &id)
{
    rnp_key_handle_t h = nullptr;
    if (rnp_locate_key(ffi, type, id.toUpper().toLatin1().constData(), &h) != RNP_SUCCESS)
        return Key();
    return Key(h);
}

QString fingerprintOf(rnp_key_handle_t h)
{
    char *f = nullptr;
    rnp_key_get_fprint(h, &f);
    return fromRnp(f).toUpper();
}

QString stringOf(rnp_result_t (*get)(rnp_key_handle_t, char **), rnp_key_handle_t h)
{
    char *s = nullptr;
    if (get(h, &s) != RNP_SUCCESS)
        return QString();
    return fromRnp(s);
}

bool flag(rnp_result_t (*get)(rnp_key_handle_t, bool *), rnp_key_handle_t h)
{
    bool b = false;
    return get(h, &b) == RNP_SUCCESS && b;
}

// whether a key packet that RNP has read is of the one kind Quillbinder uses; why not, when asked
bool partOk(rnp_key_handle_t h, bool primary, QString *why)
{
    uint32_t version = 0;
    rnp_key_get_version(h, &version);
    const QString alg = stringOf(rnp_key_get_alg, h);
    const QString curve = stringOf(rnp_key_get_curve, h);
    bool ok = version == 4;
    if (primary)
        ok = ok && alg == QLatin1String("EDDSA") && curve == QLatin1String("Ed25519");
    else
        ok = ok && ((alg == QLatin1String("ECDH") && curve == QLatin1String("Curve25519"))
                    || (alg == QLatin1String("EDDSA") && curve == QLatin1String("Ed25519")));
    if (!ok && why) {
        if (version != 4)
            *why = say(QT_TRANSLATE_NOOP("qb::crypto", "It is a key of version %1 (Quillbinder uses keys of version 4).")).arg(version);
        else if (!curve.isEmpty())
            *why = say(QT_TRANSLATE_NOOP("qb::crypto", "It uses the curve %1 (Quillbinder uses Ed25519 and Cv25519 keys only).")).arg(curve);
        else
            *why = say(QT_TRANSLATE_NOOP("qb::crypto", "It is an %1 key (Quillbinder uses Ed25519 and Cv25519 keys only).")).arg(alg);
    }
    return ok;
}

// the newest valid subkey of a primary key that encrypts (Cv25519)
Key encryptionSubkey(rnp_key_handle_t primary)
{
    size_t count = 0;
    rnp_key_get_subkey_count(primary, &count);
    Key best;
    uint32_t bestTime = 0;
    for (size_t i = 0; i < count; ++i) {
        rnp_key_handle_t s = nullptr;
        if (rnp_key_get_subkey_at(primary, i, &s) != RNP_SUCCESS)
            continue;
        Key sub(s);
        bool enc = false, valid = false;
        rnp_key_allows_usage(s, "encrypt", &enc);
        rnp_key_is_valid(s, &valid);
        uint32_t created = 0;
        rnp_key_get_creation(s, &created);
        if (enc && valid && partOk(s, false, nullptr) && stringOf(rnp_key_get_alg, s) == QLatin1String("ECDH")
            && (!best || created >= bestTime)) {
            bestTime = created;
            best = std::move(sub);
        }
    }
    return best;
}

std::vector<Key> subkeys(rnp_key_handle_t primary)
{
    std::vector<Key> list;
    size_t count = 0;
    rnp_key_get_subkey_count(primary, &count);
    for (size_t i = 0; i < count; ++i) {
        rnp_key_handle_t s = nullptr;
        if (rnp_key_get_subkey_at(primary, i, &s) == RNP_SUCCESS)
            list.emplace_back(s);
    }
    return list;
}

QByteArray exportKey(rnp_key_handle_t h, uint32_t flags)
{
    rnp_output_t out = nullptr;
    if (rnp_output_to_memory(&out, 0) != RNP_SUCCESS)
        return QByteArray();
    QByteArray r;
    if (rnp_key_export(h, out, flags | RNP_KEY_EXPORT_SUBKEYS) == RNP_SUCCESS) {
        uint8_t *buf = nullptr;
        size_t len = 0;
        rnp_output_memory_get_buf(out, &buf, &len, false);
        r = QByteArray(reinterpret_cast<const char *>(buf), qsizetype(len));
    }
    rnp_output_destroy(out);
    return r;
}

// the output of a decryption or an encryption: into a buffer (with a limit) or into a file
// 0.114.0: how many bytes lie inside the encrypted packet of a message (without its version, its prefix and its integrity check), counted from
// the packets' lengths while the message is written: the ways to pack below need it.
class Inside
{
public:
    void add(const char *data, qint64 n)
    {
        while (n > 0) {
            if (m_left > 0) { // the packet's content
                const qint64 k = qMin(m_left, n);
                m_left -= k;
                data += k;
                n -= k;
                continue;
            }
            const int b = static_cast<unsigned char>(*data++);
            --n;
            if (m_want == 0 && !m_goesOn) { // a packet begins
                m_old = !(b & 0x40);
                m_encrypted = (m_old ? (b >> 2) & 0x0f : b & 0x3f) == 18;
                m_length = 0;
                m_want = m_old ? ((b & 3) == 0 ? 1 : (b & 3) == 1 ? 2 : 4) : -1; // (-1: the first byte of a length tells how many follow)
                continue;
            }
            if (m_want > 0) { // the next byte of a length
                m_length = (m_length << 8) | b;
                if (--m_want == 0)
                    begin(m_length + m_more, false);
                continue;
            }
            m_length = m_more = 0; // the first byte of a length
            if (b < 192) {
                begin(b, false);
            } else if (b < 224) {
                m_length = b - 192;
                m_more = 192;
                m_want = 1;
            } else if (b == 255) {
                m_want = 4;
            } else {
                begin(qint64(1) << (b & 31), true);
            }
        }
    }
    qint64 size() const { return m_sum - 41; } // (1 for the version, 18 for the prefix, 22 for the integrity check)

private:
    void begin(qint64 length, bool goesOn)
    {
        m_left = length;
        m_goesOn = goesOn;
        m_want = goesOn ? -1 : 0;
        m_more = 0;
        if (m_encrypted)
            m_sum += length;
    }
    qint64 m_left = 0, m_length = 0, m_more = 0, m_sum = 0;
    int m_want = 0;
    bool m_old = false, m_encrypted = false, m_goesOn = false;
};

struct Sink {
    Inside *inside = nullptr; // (an encryption: counts along)
    QByteArray *buffer = nullptr;
    QIODevice *file = nullptr;
    QCryptographicHash *hash = nullptr; // (0.99.0: the text is only hashed)
    qint64 limit = -1;
    qint64 written = 0;
    bool tooLarge = false;
    bool failed = false;
    // (a decryption: RNP has found the session key before the first piece of the text comes, and holds no key of the ring while it hands
    // over a piece; read in its stream-parse.cpp, 0.18.1)
    std::function<void()> between;
};

bool sinkWrite(void *ctx, const void *buf, size_t len)
{
    auto *s = static_cast<Sink *>(ctx);
    if (s->limit >= 0 && s->written + qint64(len) > s->limit) {
        s->tooLarge = true;
        return false;
    }
    if (s->buffer) {
        s->buffer->append(static_cast<const char *>(buf), qsizetype(len));
    } else if (s->hash) {
        s->hash->addData(QByteArrayView(static_cast<const char *>(buf), qsizetype(len)));
    } else if (s->file) {
        if (s->file->write(static_cast<const char *>(buf), qint64(len)) != qint64(len)) {
            s->failed = true;
            return false;
        }
    }
    s->written += qint64(len);
    if (s->inside)
        s->inside->add(static_cast<const char *>(buf), qint64(len));
    if (s->between)
        s->between();
    return true;
}

void sinkClose(void *, bool) {}

struct Source {
    QIODevice *file = nullptr;
    bool failed = false;
};

bool sourceRead(void *ctx, void *buf, size_t len, size_t *read)
{
    auto *s = static_cast<Source *>(ctx);
    const qint64 n = s->file->read(static_cast<char *>(buf), qint64(len));
    if (n < 0) {
        s->failed = true;
        return false;
    }
    *read = size_t(n);
    return true;
}

void sourceClose(void *) {}

// 0.114.0: whether a file is packed before it is encrypted. Encrypted bytes look random and pack no more, so until 0.113 an encrypted project
// and its backups took two to three times the room of the readable ones. What does not get smaller (a picture, a recording, a ZIP file) is
// left as it is: packing it took time for nothing. Told from the content, not from the name: up to three pieces, from the beginning, the
// middle and the end, must lose a twentieth of their size together.
constexpr qint64 kTryPiece = 16 * 1024;
constexpr qint64 kTooSmallToPack = 128;

bool getsSmaller(const QList<QByteArray> &pieces)
{
    qint64 before = 0, after = 0;
    for (const QByteArray &p : pieces) {
        QByteArray out(qsizetype(compressBound(uLong(p.size()))), Qt::Uninitialized);
        uLongf n = uLongf(out.size());
        if (compress2(reinterpret_cast<Bytef *>(out.data()), &n, reinterpret_cast<const Bytef *>(p.constData()), uLong(p.size()), 1) != Z_OK)
            return false;
        wipe(out);
        before += p.size();
        after += qint64(n);
    }
    return after < before - before / 20;
}

bool worthPacking(const QByteArray &plain)
{
    const qint64 n = plain.size();
    if (n < kTooSmallToPack)
        return false;
    QList<QByteArray> pieces;
    const auto piece = [&](qint64 at, qint64 len) { pieces << QByteArray::fromRawData(plain.constData() + at, qsizetype(len)); };
    if (n <= 3 * kTryPiece) {
        piece(0, n);
    } else {
        piece(0, kTryPiece);
        piece((n - kTryPiece) / 2, kTryPiece);
        piece(n - kTryPiece, kTryPiece);
    }
    return getsSmaller(pieces);
}

// (the device stands where it stood; one that cannot go back is not packed)
bool worthPacking(QIODevice &plain)
{
    if (plain.isSequential())
        return false;
    const qint64 from = plain.pos(), n = plain.size() - from;
    if (n < kTooSmallToPack)
        return false;
    QList<QByteArray> pieces;
    bool ok = true;
    const auto piece = [&](qint64 at, qint64 len) {
        ok = ok && plain.seek(from + at);
        if (ok)
            pieces << plain.read(len);
        ok = ok && pieces.last().size() == len;
    };
    if (n <= 3 * kTryPiece) {
        piece(0, n);
    } else {
        piece(0, kTryPiece);
        piece((n - kTryPiece) / 2, kTryPiece);
        piece(n - kTryPiece, kTryPiece);
    }
    const bool back = plain.seek(from);
    const bool pack = ok && back && getsSmaller(pieces);
    for (QByteArray &p : pieces)
        wipe(p);
    return pack;
}

// 0.114.0: the ways to pack a message, one after the other until its size is one that every version reads. RNP 0.18.1 reads a message in blocks of
// 32768 bytes, and when what lies inside the encrypted packet ends exactly with a block, it never comes to the integrity check behind it and calls
// an intact file damaged: one size in 32768. This version reads such files (tools/crypto-patches/rnp-0.18.1-end-of-message.patch); 0.99.0 to 0.113
// do not, so none is written any more. Another way to pack gives another size (ZIP is ZLIB without its frame of 6 bytes). The few sizes just
// behind the block are passed over as well: there the rest of the packed data and the check lie alone in the next block. That nobody has seen fail.
struct Packing {
    const char *algorithm;
    int level;
};
constexpr Packing kPacked[] = {{"ZLIB", 6}, {"ZIP", 6}, {"ZLIB", 1}, {"Uncompressed", 0}};
constexpr Packing kAsItIs[] = {{"Uncompressed", 0}, {"ZLIB", 6}, {"ZIP", 6}, {"ZLIB", 1}};
constexpr int kWays = 4;
constexpr qint64 kReadBlock = 32768;
bool anySize = false; // (a test makes files as 0.113 and earlier did)

bool everyVersionReads(const Inside &inside)
{
    return anySize || inside.size() < kReadBlock || inside.size() % kReadBlock > 8;
}

// the password provider of a ring: never gives a passphrase (keys are unlocked with unlock()), but notes that one
// was asked for, which tells a locked key from a missing one
struct Asked {
    bool asked = false;
};

bool noPassphrase(rnp_ffi_t, void *ctx, rnp_key_handle_t, const char *, char *, size_t)
{
    if (ctx)
        static_cast<Asked *>(ctx)->asked = true;
    return false;
}

} // namespace

struct KeyRing::Private {
    rnp_ffi_t ffi = nullptr;
    mutable Asked asked;
    mutable QString detail;
    Private()
    {
        if (rnp_ffi_create(&ffi, RNP_KEYSTORE_GPG, RNP_KEYSTORE_GPG) != RNP_SUCCESS)
            ffi = nullptr;
        if (ffi)
            rnp_ffi_set_pass_provider(ffi, noPassphrase, &asked);
    }
    ~Private()
    {
        if (ffi)
            rnp_ffi_destroy(ffi);
    }
    void note(const char *what, rnp_result_t r) const
    {
        detail = QStringLiteral("%1: %2").arg(QLatin1String(what), QString::fromUtf8(rnp_result_to_string(r)));
    }
    Key primary(const QString &fingerprint) const
    {
        Key k = locate(ffi, "fingerprint", fingerprint);
        if (k && !flag(rnp_key_is_primary, k.h))
            return Key();
        return k;
    }
    QString create(const QString &userId, const QByteArray &passphrase, bool quick, Error *error);
    // imports binary or armored key data as it is
    rnp_result_t importRaw(const QByteArray &data, uint32_t flags) const
    {
        rnp_input_t in = nullptr;
        rnp_result_t r = rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), false);
        if (r != RNP_SUCCESS)
            return r;
        char *results = nullptr;
        r = rnp_import_keys(ffi, in, flags, &results);
        rnp_buffer_destroy(results);
        rnp_input_destroy(in);
        return r;
    }
    // the encryption itself, from input to output (both made by the caller)
    Error runEncrypt(rnp_input_t in, rnp_output_t out, const QStringList &recipients, const Packing &packing)
    {
        if (recipients.isEmpty())
            return Error::NoRecipient;
        rnp_op_encrypt_t op = nullptr;
        rnp_result_t r = rnp_op_encrypt_create(&op, ffi, in, out);
        if (r != RNP_SUCCESS) {
            note("encrypt", r);
            return Error::Failed;
        }
        Error result = Error::None;
        for (const QString &f : recipients) {
            const Key k = primary(f);
            if (!k) {
                result = Error::UnknownKey;
                break;
            }
            if (!partOk(k.h, true, nullptr) || !encryptionSubkey(k.h)) {
                result = Error::ForeignKey;
                break;
            }
            // RNP picks the key's subkey that encrypts
            r = rnp_op_encrypt_add_recipient(op, k.h);
            if (r != RNP_SUCCESS) {
                note("encrypt: recipient", r);
                result = Error::Failed;
                break;
            }
        }
        if (result == Error::None) {
            r = rnp_op_encrypt_set_cipher(op, "AES256");
            if (r == RNP_SUCCESS)
                r = rnp_op_encrypt_set_aead(op, "None"); // SEIPD version 1 with MDC
            if (r == RNP_SUCCESS)
                r = rnp_op_encrypt_set_compression(op, packing.algorithm, packing.level);
            if (r == RNP_SUCCESS)
                r = rnp_op_encrypt_set_armor(op, false);
            if (r == RNP_SUCCESS)
                r = rnp_op_encrypt_execute(op);
            if (r != RNP_SUCCESS) {
                note("encrypt", r);
                result = Error::Failed;
            }
        }
        rnp_op_encrypt_destroy(op);
        return result;
    }

    Error runDecrypt(rnp_input_t in, rnp_output_t out, const Sink &sink, QStringList *recipients)
    {
        rnp_op_verify_t op = nullptr;
        rnp_result_t r = rnp_op_verify_create(&op, ffi, in, out);
        if (r != RNP_SUCCESS) {
            note("decrypt", r);
            return Error::Failed;
        }
        rnp_op_verify_set_flags(op, RNP_VERIFY_IGNORE_SIGS_ON_DECRYPT);
        asked.asked = false;
        r = rnp_op_verify_execute(op);
        char *mode = nullptr, *cipher = nullptr;
        bool valid = false;
        rnp_op_verify_get_protection_info(op, &mode, &cipher, &valid);
        const QString protection = fromRnp(mode);
        rnp_buffer_destroy(cipher);
        // the keys the message names; whether one of them is here, secret and unlocked (then a failure is the message's
        // fault, not a locked key's: RNP also asks for the other recipients' keys when the first one's text is damaged)
        QStringList named;
        size_t count = 0;
        rnp_op_verify_get_recipient_count(op, &count);
        for (size_t i = 0; i < count; ++i) {
            rnp_recipient_handle_t rh = nullptr;
            char *keyid = nullptr;
            if (rnp_op_verify_get_recipient_at(op, i, &rh) == RNP_SUCCESS && rnp_recipient_get_keyid(rh, &keyid) == RNP_SUCCESS)
                named.append(fromRnp(keyid).toUpper());
        }
        rnp_op_verify_destroy(op);
        bool openKey = false;
        for (const QString &id : std::as_const(named)) {
            const Key k = locate(ffi, "keyid", id);
            openKey = openKey || (k && flag(rnp_key_have_secret, k.h) && !flag(rnp_key_is_locked, k.h));
        }
        if (recipients)
            *recipients = named;
        Error result = Error::None;
        if (sink.tooLarge) {
            result = Error::TooLarge;
        } else if (sink.failed) {
            result = Error::Io;
        } else if (r != RNP_SUCCESS) {
            note("decrypt", r);
            if (asked.asked && !openKey && sink.written == 0) // (with text there was a key; another decryption may have asked since)
                result = Error::Locked;
            else if (r == RNP_ERROR_NO_SUITABLE_KEY || r == RNP_ERROR_KEY_NOT_FOUND)
                result = Error::NoSecretKey;
            else
                result = Error::Damaged;
        } else if (protection == QLatin1String("cfb")) {
            result = Error::Unprotected; // no integrity check
        } else if (protection == QLatin1String("none") || protection.isEmpty() || !valid) {
            result = Error::Damaged; // not encrypted at all, or the check failed
        }
        return result;
    }
};

bool available() { return true; }
void writeAnySizeForTests(bool on) { anySize = on; }

QString libraryVersion()
{
    return QStringLiteral("RNP %1, %2 %3").arg(QString::fromLatin1(rnp_version_string()),
                                               QString::fromLatin1(rnp_backend_string()),
                                               QString::fromLatin1(rnp_backend_version()));
}

KeyRing::KeyRing() : d(new Private) {}
KeyRing::~KeyRing() = default;

QString KeyRing::errorDetail() const { return d->detail; }

bool KeyRing::load(const QString &dir, QString *error)
{
    if (!d->ffi) {
        if (error)
            *error = errorText(Error::Unavailable);
        return false;
    }
    const struct { const char *name; uint32_t flags; } parts[] = {
        {"pubring.gpg", RNP_LOAD_SAVE_PUBLIC_KEYS}, {"secring.gpg", RNP_LOAD_SAVE_SECRET_KEYS}};
    for (const auto &part : parts) {
        QFile f(dir + QLatin1Char('/') + QLatin1String(part.name));
        if (!f.exists())
            continue;
        if (!f.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("%1: %2").arg(f.fileName(), f.errorString());
            return false;
        }
        const QByteArray data = f.readAll();
        if (data.isEmpty())
            continue;
        rnp_input_t in = nullptr;
        rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), false);
        const rnp_result_t r = rnp_load_keys(d->ffi, RNP_KEYSTORE_GPG, in, part.flags);
        rnp_input_destroy(in);
        if (r != RNP_SUCCESS) {
            d->note("load", r);
            if (error)
                *error = QStringLiteral("%1: %2").arg(f.fileName(), d->detail);
            return false;
        }
    }
    return true;
}

bool KeyRing::save(const QString &dir, QString *error) const
{
    if (!d->ffi) {
        if (error)
            *error = errorText(Error::Unavailable);
        return false;
    }
    if (!QDir().mkpath(dir)) {
        if (error)
            *error = QStringLiteral("%1: not made").arg(dir);
        return false;
    }
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const struct { const char *name; uint32_t flags; } parts[] = {
        {"pubring.gpg", RNP_LOAD_SAVE_PUBLIC_KEYS}, {"secring.gpg", RNP_LOAD_SAVE_SECRET_KEYS}};
    for (const auto &part : parts) {
        rnp_output_t out = nullptr;
        rnp_output_to_memory(&out, 0);
        const rnp_result_t r = rnp_save_keys(d->ffi, RNP_KEYSTORE_GPG, out, part.flags);
        QByteArray data;
        if (r == RNP_SUCCESS) {
            uint8_t *buf = nullptr;
            size_t len = 0;
            rnp_output_memory_get_buf(out, &buf, &len, false);
            data = QByteArray(reinterpret_cast<const char *>(buf), qsizetype(len));
        }
        rnp_output_destroy(out);
        if (r != RNP_SUCCESS) {
            d->note("save", r);
            if (error)
                *error = d->detail;
            return false;
        }
        const QString path = dir + QLatin1Char('/') + QLatin1String(part.name);
        if (!safesave::writeFile(path, data, error))
            return false;
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    return true;
}

QList<KeyInfo> KeyRing::keys() const
{
    QList<KeyInfo> list;
    if (!d->ffi)
        return list;
    rnp_identifier_iterator_t it = nullptr;
    if (rnp_identifier_iterator_create(d->ffi, &it, "fingerprint") != RNP_SUCCESS)
        return list;
    const char *id = nullptr;
    QStringList fingerprints;
    while (rnp_identifier_iterator_next(it, &id) == RNP_SUCCESS && id)
        fingerprints.append(QString::fromLatin1(id).toUpper());
    rnp_identifier_iterator_destroy(it);
    for (const QString &f : std::as_const(fingerprints)) {
        const KeyInfo k = key(f);
        if (!k.fingerprint.isEmpty())
            list.append(k);
    }
    return list;
}

KeyInfo KeyRing::key(const QString &fingerprint) const
{
    KeyInfo info;
    if (!d->ffi)
        return info;
    const Key k = d->primary(fingerprint);
    if (!k)
        return info;
    info.fingerprint = fingerprintOf(k.h);
    info.userId = stringOf(rnp_key_get_primary_uid, k.h);
    uint32_t created = 0;
    rnp_key_get_creation(k.h, &created);
    info.created = QDateTime::fromSecsSinceEpoch(created, QTimeZone(QTimeZone::UTC));
    const Key sub = encryptionSubkey(k.h);
    if (sub) {
        info.encryptionFingerprint = fingerprintOf(sub.h);
        info.secret = flag(rnp_key_have_secret, sub.h);
        info.unlocked = info.secret && !flag(rnp_key_is_locked, sub.h);
    } else {
        info.secret = flag(rnp_key_have_secret, k.h);
    }
    return info;
}

bool KeyRing::contains(const QString &fingerprint) const { return d->ffi && bool(d->primary(fingerprint)); }

bool KeyRing::hasSecret(const QString &fingerprint) const { return key(fingerprint).secret; }

QString KeyRing::createKey(const QString &userId, const QByteArray &passphrase, Error *error)
{
    return d->create(userId, passphrase, false, error);
}

QString KeyRing::createProgramKey(const QString &userId, const QByteArray &passphrase, Passphrase kind, Error *error)
{
    if (d->ffi)
        rnp_set_timestamp(d->ffi, uint64_t(kKeyTime));
    const QString f = d->create(userId, passphrase, kind == Passphrase::Random, error);
    if (d->ffi)
        rnp_set_timestamp(d->ffi, 0);
    return f;
}

QString KeyRing::Private::create(const QString &userId, const QByteArray &passphrase, bool quick, Error *error)
{
    auto fail = [&](Error e, const char *what, rnp_result_t r) {
        note(what, r);
        if (error)
            *error = e;
        return QString();
    };
    if (!ffi)
        return fail(Error::Unavailable, "create", RNP_ERROR_NOT_SUPPORTED);
    QByteArray pass = normalized(passphrase);
    const QByteArray uid = userId.toUtf8();
    rnp_op_generate_t op = nullptr;
    rnp_result_t r = rnp_op_generate_create(&op, ffi, "EDDSA");
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_userid(op, uid.constData());
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_expiration(op, 0);
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_password(op, pass.constData());
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_cipher(op, "AES256");
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_hash(op, "SHA256");
    if (r == RNP_SUCCESS && quick)
        r = rnp_op_generate_set_protection_iterations(op, 1024);
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_execute(op);
    rnp_key_handle_t ph = nullptr;
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_get_key(op, &ph);
    if (op)
        rnp_op_generate_destroy(op);
    if (r != RNP_SUCCESS) {
        wipe(pass);
        return fail(Error::Failed, "create the primary key", r);
    }
    Key primary(ph);
    const QString fingerprint = fingerprintOf(primary.h);
    // the subkey's binding signature is made with the primary key: open it for that
    r = rnp_key_unlock(primary.h, pass.constData());
    op = nullptr;
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_subkey_create(&op, ffi, primary.h, "ECDH");
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_curve(op, "Curve25519");
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_expiration(op, 0);
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_password(op, pass.constData());
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_cipher(op, "AES256");
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_set_protection_hash(op, "SHA256");
    if (r == RNP_SUCCESS && quick)
        r = rnp_op_generate_set_protection_iterations(op, 1024);
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_execute(op);
    rnp_key_handle_t sh = nullptr;
    if (r == RNP_SUCCESS)
        r = rnp_op_generate_get_key(op, &sh);
    if (op)
        rnp_op_generate_destroy(op);
    rnp_key_lock(primary.h);
    if (r != RNP_SUCCESS) {
        rnp_key_remove(primary.h, RNP_KEY_REMOVE_PUBLIC | RNP_KEY_REMOVE_SECRET | RNP_KEY_REMOVE_SUBKEYS);
        wipe(pass);
        return fail(Error::Failed, "create the encryption subkey", r);
    }
    Key sub(sh);
    // GnuPG (and RFC 7748) expect a Cv25519 secret key whose low and high bits are already set; RNP 0.18 makes them so,
    // this only makes sure (the old fault of RNP issue 1018)
    bool tweaked = true;
    if (rnp_key_unlock(sub.h, pass.constData()) == RNP_SUCCESS) {
        rnp_key_25519_bits_tweaked(sub.h, &tweaked);
        rnp_key_lock(sub.h);
    }
    if (!tweaked && rnp_key_unprotect(sub.h, pass.constData()) == RNP_SUCCESS) {
        rnp_key_25519_bits_tweak(sub.h);
        rnp_key_protect(sub.h, pass.constData(), "AES256", nullptr, "SHA256", quick ? 1024 : 0);
    }
    wipe(pass);
    if (error)
        *error = Error::None;
    return fingerprint;
}

QByteArray KeyRing::exportPublicKey(const QString &fingerprint, Error *error) const
{
    const Key k = d->ffi ? d->primary(fingerprint) : Key();
    if (error)
        *error = !d->ffi ? Error::Unavailable : !k ? Error::UnknownKey : Error::None;
    return k ? exportKey(k.h, RNP_KEY_EXPORT_ARMORED | RNP_KEY_EXPORT_PUBLIC) : QByteArray();
}

QByteArray KeyRing::exportSecretKey(const QString &fingerprint, Error *error) const
{
    const Key k = d->ffi ? d->primary(fingerprint) : Key();
    if (error)
        *error = !d->ffi ? Error::Unavailable : !k ? Error::UnknownKey : !flag(rnp_key_have_secret, k.h) ? Error::NoSecretKey : Error::None;
    return k && flag(rnp_key_have_secret, k.h) ? exportKey(k.h, RNP_KEY_EXPORT_ARMORED | RNP_KEY_EXPORT_SECRET) : QByteArray();
}

ImportReport KeyRing::importKeys(const QByteArray &data)
{
    ImportReport report;
    auto refuse = [&](const QString &fingerprint, Error e, const QString &why) {
        report.refused.append({fingerprint, why});
        if (report.error == Error::None)
            report.error = e;
    };
    if (!d->ffi) {
        refuse(QString(), Error::Unavailable, errorText(Error::Unavailable));
        return report;
    }
    const QList<QByteArray> blocks = armorBlocks(data);
    if (blocks.isEmpty())
        refuse(QString(), Error::NotAKey, errorText(Error::NotAKey));
    for (const QByteArray &block : blocks) {
        // binary packets: armored text is decoded first
        QByteArray binary = block;
        if (block.trimmed().startsWith("-----BEGIN PGP ")) {
            rnp_input_t in = nullptr;
            rnp_output_t out = nullptr;
            rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(block.constData()), size_t(block.size()), false);
            rnp_output_to_memory(&out, 0);
            const rnp_result_t r = rnp_dearmor(in, out);
            binary.clear();
            if (r == RNP_SUCCESS) {
                uint8_t *buf = nullptr;
                size_t len = 0;
                rnp_output_memory_get_buf(out, &buf, &len, false);
                binary = QByteArray(reinterpret_cast<const char *>(buf), qsizetype(len));
            }
            rnp_input_destroy(in);
            rnp_output_destroy(out);
            if (r != RNP_SUCCESS) {
                refuse(QString(), Error::NotAKey, errorText(Error::NotAKey));
                continue;
            }
        }
        QList<KeyPacket> keyPackets;
        QList<QPair<qsizetype, qsizetype>> spans;
        QList<int> tags;
        if (!scanPackets(binary, &keyPackets, &spans, &tags) || keyPackets.isEmpty()) {
            refuse(QString(), Error::NotAKey, errorText(Error::NotAKey));
            continue;
        }
        // the transferable keys: from one primary key packet to the next; one whose packets are of another kind is
        // left out before RNP sees it
        QByteArray accepted;
        qsizetype groupStart = -1;
        QString groupRefusal, versionRefusal; // (a packet of another version is named first: it says the most)
        auto closeGroup = [&](qsizetype end) {
            if (groupStart < 0)
                return;
            if (groupRefusal.isEmpty() && versionRefusal.isEmpty())
                accepted += binary.mid(groupStart, end - groupStart);
            else
                refuse(QString(), Error::ForeignKey, versionRefusal.isEmpty() ? groupRefusal : versionRefusal);
            groupStart = -1;
            groupRefusal.clear();
            versionRefusal.clear();
        };
        int keyIndex = 0;
        for (int i = 0; i < spans.size(); ++i) {
            const int tag = tags.at(i);
            if (tag == 5 || tag == 6) {
                closeGroup(spans.at(i).first);
                groupStart = spans.at(i).first;
            }
            if (tag == 5 || tag == 6 || tag == 7 || tag == 14) {
                const KeyPacket &kp = keyPackets.at(keyIndex++);
                const QString why = packetRefusal(kp);
                if (!why.isEmpty() && kp.version != 4 && versionRefusal.isEmpty())
                    versionRefusal = why;
                else if (!why.isEmpty() && groupRefusal.isEmpty())
                    groupRefusal = why;
            }
        }
        closeGroup(binary.size());
        if (accepted.isEmpty())
            continue;
        // read by RNP into a ring of its own; each key checked there, then taken into this ring
        KeyRing scratch;
        const rnp_result_t r = scratch.d->importRaw(accepted, RNP_LOAD_SAVE_PUBLIC_KEYS | RNP_LOAD_SAVE_SECRET_KEYS);
        if (r != RNP_SUCCESS) {
            d->note("import", r);
            refuse(QString(), Error::NotAKey, errorText(Error::NotAKey));
            continue;
        }
        for (const KeyInfo &found : scratch.keys()) {
            const Key k = scratch.d->primary(found.fingerprint);
            QString why;
            bool ok = partOk(k.h, true, &why);
            const std::vector<Key> subs = subkeys(k.h);
            for (const Key &s : subs)
                ok = ok && partOk(s.h, false, &why);
            if (ok && flag(rnp_key_is_revoked, k.h)) {
                ok = false;
                why = say(QT_TRANSLATE_NOOP("qb::crypto", "The key was revoked."));
            }
            if (ok && !encryptionSubkey(k.h)) {
                ok = false;
                why = flag(rnp_key_is_expired, k.h) ? say(QT_TRANSLATE_NOOP("qb::crypto", "The key has expired."))
                                                     : say(QT_TRANSLATE_NOOP("qb::crypto", "The key has no valid subkey that encrypts (Cv25519)."));
            }
            if (!ok) {
                refuse(found.fingerprint, Error::ForeignKey, why);
                continue;
            }
            // a secret part without a passphrase would lie open in the key ring: only the public part is taken
            bool secret = flag(rnp_key_have_secret, k.h);
            bool open = secret && !flag(rnp_key_is_protected, k.h);
            for (const Key &s : subs)
                if (flag(rnp_key_have_secret, s.h)) {
                    secret = true;
                    open = open || !flag(rnp_key_is_protected, s.h);
                }
            if (open) {
                report.refused.append({found.fingerprint, say(QT_TRANSLATE_NOOP("qb::crypto", "Its secret part has no passphrase and was not taken (its public part was)."))});
                secret = false;
            }
            const QByteArray bytes = exportKey(k.h, secret ? RNP_KEY_EXPORT_SECRET : RNP_KEY_EXPORT_PUBLIC);
            const rnp_result_t ri = d->importRaw(bytes, RNP_LOAD_SAVE_PUBLIC_KEYS | RNP_LOAD_SAVE_SECRET_KEYS);
            QByteArray wiped = bytes;
            wipe(wiped);
            if (ri != RNP_SUCCESS) {
                d->note("import", ri);
                refuse(found.fingerprint, Error::Failed, errorText(Error::Failed));
                continue;
            }
            report.imported.append(found.fingerprint);
            if (secret)
                report.withSecret.append(found.fingerprint);
        }
    }
    if (report.imported.isEmpty() && report.error == Error::None)
        report.error = Error::NotAKey;
    return report;
}

bool KeyRing::removeKey(const QString &fingerprint, bool secretOnly)
{
    const Key k = d->ffi ? d->primary(fingerprint) : Key();
    if (!k)
        return false;
    // (RNP refuses to remove a secret part that is not there)
    bool secret = flag(rnp_key_have_secret, k.h);
    for (const Key &s : subkeys(k.h))
        secret = secret || flag(rnp_key_have_secret, s.h);
    if (secretOnly && !secret)
        return true;
    const uint32_t flags = (secretOnly ? 0 : RNP_KEY_REMOVE_PUBLIC) | (secret ? RNP_KEY_REMOVE_SECRET : 0) | RNP_KEY_REMOVE_SUBKEYS;
    const rnp_result_t r = rnp_key_remove(k.h, flags);
    if (r != RNP_SUCCESS)
        d->note("remove", r);
    return r == RNP_SUCCESS;
}

Error KeyRing::unlock(const QString &fingerprint, const QByteArray &passphrase)
{
    if (!d->ffi)
        return Error::Unavailable;
    const Key k = d->primary(fingerprint);
    if (!k)
        return Error::UnknownKey;
    QByteArray pass = normalized(passphrase);
    Error result = Error::NoSecretKey;
    const std::vector<Key> subs = subkeys(k.h);
    std::vector<rnp_key_handle_t> opened; // by this call (locked again when another part fails)
    for (const Key &s : subs) {
        bool enc = false;
        rnp_key_allows_usage(s.h, "encrypt", &enc);
        if (!enc || !flag(rnp_key_have_secret, s.h))
            continue;
        if (!flag(rnp_key_is_locked, s.h)) {
            if (result == Error::NoSecretKey)
                result = Error::None;
            continue;
        }
        const rnp_result_t r = rnp_key_unlock(s.h, pass.constData());
        if (r == RNP_ERROR_BAD_PASSWORD) {
            result = Error::WrongPassphrase;
            break;
        }
        if (r != RNP_SUCCESS) {
            d->note("unlock", r);
            result = Error::Failed;
            break;
        }
        opened.push_back(s.h);
        result = Error::None;
    }
    wipe(pass);
    if (result != Error::None)
        for (rnp_key_handle_t h : opened)
            rnp_key_lock(h);
    return result;
}

Error KeyRing::unlockToSign(const QString &fingerprint, const QByteArray &passphrase)
{
    const Error e = unlock(fingerprint, passphrase);
    if (e != Error::None)
        return e;
    const Key k = d->primary(fingerprint);
    if (!flag(rnp_key_have_secret, k.h))
        return Error::NoSecretKey;
    if (!flag(rnp_key_is_locked, k.h))
        return Error::None;
    QByteArray pass = normalized(passphrase);
    const rnp_result_t r = rnp_key_unlock(k.h, pass.constData());
    wipe(pass);
    if (r != RNP_SUCCESS)
        d->note("unlock to sign", r);
    return r == RNP_SUCCESS ? Error::None : r == RNP_ERROR_BAD_PASSWORD ? Error::WrongPassphrase : Error::Failed;
}

QByteArray KeyRing::sign(const QByteArray &data, const QString &fingerprint, Error *error) const
{
    const auto fail = [&](Error e) {
        if (error)
            *error = e;
        return QByteArray();
    };
    if (!d->ffi)
        return fail(Error::Unavailable);
    const Key k = d->primary(fingerprint);
    if (!k)
        return fail(Error::UnknownKey);
    if (!flag(rnp_key_have_secret, k.h))
        return fail(Error::NoSecretKey);
    if (flag(rnp_key_is_locked, k.h))
        return fail(Error::Locked);
    rnp_input_t in = nullptr;
    rnp_output_t out = nullptr;
    rnp_op_sign_t op = nullptr;
    rnp_result_t r = rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), false);
    if (r == RNP_SUCCESS)
        r = rnp_output_to_memory(&out, 0);
    if (r == RNP_SUCCESS)
        r = rnp_op_sign_detached_create(&op, d->ffi, in, out);
    if (r == RNP_SUCCESS)
        r = rnp_op_sign_set_hash(op, "SHA256");
    uint32_t made = 0; // (never from the future for a device whose clock is behind: createProgramKey; a writer's key of before 0.113 is younger than that)
    if (r == RNP_SUCCESS)
        r = rnp_key_get_creation(k.h, &made);
    if (r == RNP_SUCCESS)
        r = rnp_op_sign_set_creation_time(op, qMax(made, uint32_t(kKeyTime)));
    if (r == RNP_SUCCESS)
        r = rnp_op_sign_add_signature(op, k.h, nullptr);
    if (r == RNP_SUCCESS)
        r = rnp_op_sign_execute(op);
    QByteArray signature;
    if (r == RNP_SUCCESS) {
        uint8_t *buf = nullptr;
        size_t len = 0;
        rnp_output_memory_get_buf(out, &buf, &len, false);
        signature = QByteArray(reinterpret_cast<const char *>(buf), qsizetype(len));
    } else {
        d->note("sign", r);
    }
    if (op)
        rnp_op_sign_destroy(op);
    if (in)
        rnp_input_destroy(in);
    if (out)
        rnp_output_destroy(out);
    if (signature.isEmpty())
        return fail(Error::Failed);
    if (error)
        *error = Error::None;
    return signature;
}

bool KeyRing::isSignedBy(const QByteArray &data, const QByteArray &signature, const QString &fingerprint, const QByteArray &publicKey)
{
    if (signature.isEmpty() || fingerprint.isEmpty())
        return false;
    KeyRing one; // (with that one key only, so no other one can answer for it)
    if (!one.d->ffi || one.importKeys(publicKey).imported != QStringList{fingerprint})
        return false;
    rnp_input_t in = nullptr, sig = nullptr;
    rnp_op_verify_t op = nullptr;
    rnp_result_t r = rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()), false);
    if (r == RNP_SUCCESS)
        r = rnp_input_from_memory(&sig, reinterpret_cast<const uint8_t *>(signature.constData()), size_t(signature.size()), false);
    if (r == RNP_SUCCESS)
        r = rnp_op_verify_detached_create(&op, one.d->ffi, in, sig);
    if (r == RNP_SUCCESS)
        r = rnp_op_verify_execute(op);
    size_t count = 0;
    bool ok = r == RNP_SUCCESS && rnp_op_verify_get_signature_count(op, &count) == RNP_SUCCESS && count == 1;
    if (ok) {
        rnp_op_verify_signature_t one_ = nullptr;
        rnp_key_handle_t signer = nullptr;
        ok = rnp_op_verify_get_signature_at(op, 0, &one_) == RNP_SUCCESS && rnp_op_verify_signature_get_status(one_) == RNP_SUCCESS
             && rnp_op_verify_signature_get_key(one_, &signer) == RNP_SUCCESS;
        const Key k(signer);
        ok = ok && k && fingerprintOf(k.h) == fingerprint;
    }
    if (op)
        rnp_op_verify_destroy(op);
    if (in)
        rnp_input_destroy(in);
    if (sig)
        rnp_input_destroy(sig);
    return ok;
}

bool KeyRing::isUnlocked(const QString &fingerprint) const { return key(fingerprint).unlocked; }

void KeyRing::lock(const QString &fingerprint)
{
    const Key k = d->ffi ? d->primary(fingerprint) : Key();
    if (!k)
        return;
    rnp_key_lock(k.h);
    for (const Key &s : subkeys(k.h))
        rnp_key_lock(s.h);
}

void KeyRing::lockAll()
{
    for (const KeyInfo &k : keys())
        if (k.secret)
            lock(k.fingerprint);
}

Error KeyRing::changePassphrase(const QString &fingerprint, const QByteArray &oldPassphrase, const QByteArray &newPassphrase)
{
    if (!d->ffi)
        return Error::Unavailable;
    const Key k = d->primary(fingerprint);
    if (!k)
        return Error::UnknownKey;
    QByteArray oldPass = normalized(oldPassphrase), newPass = normalized(newPassphrase);
    std::vector<rnp_key_handle_t> parts;
    if (flag(rnp_key_have_secret, k.h))
        parts.push_back(k.h);
    const std::vector<Key> subs = subkeys(k.h);
    for (const Key &s : subs)
        if (flag(rnp_key_have_secret, s.h))
            parts.push_back(s.h);
    Error result = parts.empty() ? Error::NoSecretKey : Error::None;
    // first every part opened with the old passphrase, so that a wrong one changes nothing
    for (rnp_key_handle_t h : parts) {
        const bool wasLocked = flag(rnp_key_is_locked, h);
        const rnp_result_t r = rnp_key_unlock(h, oldPass.constData());
        if (wasLocked)
            rnp_key_lock(h);
        if (r != RNP_SUCCESS) {
            result = r == RNP_ERROR_BAD_PASSWORD ? Error::WrongPassphrase : Error::Failed;
            d->note("change passphrase", r);
            break;
        }
    }
    for (size_t i = 0; result == Error::None && i < parts.size(); ++i) {
        rnp_key_handle_t h = parts[i];
        const bool wasUnlocked = !flag(rnp_key_is_locked, h);
        rnp_result_t r = rnp_key_unprotect(h, oldPass.constData());
        if (r == RNP_SUCCESS)
            r = rnp_key_protect(h, newPass.constData(), "AES256", nullptr, "SHA256", 0);
        if (r != RNP_SUCCESS) {
            d->note("change passphrase", r);
            result = Error::Failed;
            break;
        }
        if (wasUnlocked)
            rnp_key_unlock(h, newPass.constData());
        else
            rnp_key_lock(h);
    }
    wipe(oldPass);
    wipe(newPass);
    return result;
}

QByteArray KeyRing::encrypt(const QByteArray &plain, const QStringList &recipients, Error *error, bool armored) const
{
    if (!d->ffi) {
        if (error)
            *error = Error::Unavailable;
        return QByteArray();
    }
    QByteArray cipher;
    const Packing *ways = worthPacking(plain) ? kPacked : kAsItIs;
    Error e = Error::None;
    for (int way = 0; way < kWays; ++way) {
        cipher.clear();
        Inside inside;
        Sink sink;
        sink.buffer = &cipher;
        sink.inside = &inside;
        rnp_input_t in = nullptr;
        rnp_output_t out = nullptr;
        rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(plain.constData()), size_t(plain.size()), false);
        rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
        e = d->runEncrypt(in, out, recipients, ways[way]);
        rnp_output_finish(out);
        rnp_output_destroy(out);
        rnp_input_destroy(in);
        if (e != Error::None || everyVersionReads(inside))
            break;
    }
    if (e == Error::None && armored) { // (as letters only now: the size inside is counted from the packets)
        QByteArray letters;
        Sink sink;
        sink.buffer = &letters;
        rnp_input_t in = nullptr;
        rnp_output_t out = nullptr;
        rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(cipher.constData()), size_t(cipher.size()), false);
        rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
        const rnp_result_t r = rnp_enarmor(in, out, "message");
        rnp_output_finish(out);
        rnp_output_destroy(out);
        rnp_input_destroy(in);
        if (r != RNP_SUCCESS) {
            d->note("encrypt: armor", r);
            e = Error::Failed;
        }
        cipher = letters;
    }
    if (error)
        *error = e;
    if (e != Error::None)
        cipher.clear();
    return cipher;
}

Error KeyRing::encryptFile(const QString &source, const QString &target, const QStringList &recipients) const
{
    QFile from(source);
    if (d->ffi && !from.open(QIODevice::ReadOnly))
        return Error::Io;
    return encryptFrom(from, target, recipients);
}

Error KeyRing::encryptFrom(QIODevice &plain, const QString &target, const QStringList &recipients) const
{
    if (!d->ffi)
        return Error::Unavailable;
    const Packing *ways = worthPacking(plain) ? kPacked : kAsItIs;
    const qint64 from = plain.isSequential() ? 0 : plain.pos();
    for (int way = 0;; ++way) {
        QSaveFile to(target);
        if (!to.open(QIODevice::WriteOnly))
            return Error::Io;
        Source src;
        src.file = &plain;
        Inside inside;
        Sink sink;
        sink.file = &to;
        sink.inside = &inside;
        rnp_input_t in = nullptr;
        rnp_output_t out = nullptr;
        rnp_input_from_callback(&in, sourceRead, sourceClose, &src);
        rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
        Error e = d->runEncrypt(in, out, recipients, ways[way]);
        rnp_output_finish(out);
        rnp_output_destroy(out);
        rnp_input_destroy(in);
        if (e == Error::None && (src.failed || sink.failed))
            e = Error::Io;
        if (e != Error::None) {
            to.cancelWriting();
            return e;
        }
        if (everyVersionReads(inside) || way + 1 == kWays)
            return safesave::commit(to) ? Error::None : Error::Io;
        to.cancelWriting();
        if (!(plain.isSequential() ? plain.reset() : plain.seek(from))) // once more, packed in another way
            return Error::Io;
    }
}

QByteArray KeyRing::decrypt(const QByteArray &cipher, Error *error, qint64 limit, QStringList *recipients) const
{
    if (!d->ffi) {
        if (error)
            *error = Error::Unavailable;
        return QByteArray();
    }
    QByteArray plain;
    Sink sink;
    sink.buffer = &plain;
    sink.limit = limit;
    rnp_input_t in = nullptr;
    rnp_output_t out = nullptr;
    rnp_input_from_memory(&in, reinterpret_cast<const uint8_t *>(cipher.constData()), size_t(cipher.size()), false);
    rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
    const Error e = d->runDecrypt(in, out, sink, recipients);
    rnp_output_destroy(out);
    rnp_input_destroy(in);
    if (error)
        *error = e;
    if (e != Error::None)
        wipe(plain); // a part may have come before the integrity check failed
    return plain;
}

Error KeyRing::decryptFile(const QString &source, const QString &target) const
{
    if (!d->ffi)
        return Error::Unavailable;
    QSaveFile to(target);
    if (!QFileInfo(source).isReadable() || !to.open(QIODevice::WriteOnly))
        return Error::Io;
    const Error e = decryptTo(source, to);
    if (e != Error::None) {
        to.cancelWriting();
        return e;
    }
    return safesave::commit(to) ? Error::None : Error::Io;
}

Error KeyRing::decryptTo(const QString &source, QIODevice &plain) const
{
    QFile from(source);
    if (d->ffi && !from.open(QIODevice::ReadOnly))
        return Error::Io;
    return decryptTo(from, plain);
}

Error KeyRing::decryptTo(QIODevice &source, QIODevice &plain, const std::function<void()> &between) const
{
    if (!d->ffi)
        return Error::Unavailable;
    Source src;
    src.file = &source;
    Sink sink;
    sink.file = &plain;
    sink.between = between;
    rnp_input_t in = nullptr;
    rnp_output_t out = nullptr;
    rnp_input_from_callback(&in, sourceRead, sourceClose, &src);
    rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
    const Error e = d->runDecrypt(in, out, sink, nullptr);
    rnp_output_destroy(out);
    rnp_input_destroy(in);
    return e == Error::None && src.failed ? Error::Io : e;
}

QByteArray KeyRing::decryptFileSha256(const QString &source, Error *error, const std::function<void()> &between) const
{
    auto fail = [error](Error e) {
        if (error)
            *error = e;
        return QByteArray();
    };
    if (!d->ffi)
        return fail(Error::Unavailable);
    QFile from(source);
    if (!from.open(QIODevice::ReadOnly))
        return fail(Error::Io);
    Source src;
    src.file = &from;
    QCryptographicHash h(QCryptographicHash::Sha256);
    Sink sink;
    sink.hash = &h;
    sink.between = between;
    rnp_input_t in = nullptr;
    rnp_output_t out = nullptr;
    rnp_input_from_callback(&in, sourceRead, sourceClose, &src);
    rnp_output_to_callback(&out, sinkWrite, sinkClose, &sink);
    Error e = d->runDecrypt(in, out, sink, nullptr);
    rnp_output_destroy(out);
    rnp_input_destroy(in);
    if (e == Error::None && src.failed)
        e = Error::Io;
    if (e != Error::None)
        return fail(e);
    if (error)
        *error = Error::None;
    return h.result();
}

#else // no RNP in this build

struct KeyRing::Private {};

bool available() { return false; }
void writeAnySizeForTests(bool) {}
QString libraryVersion() { return QString(); }
KeyRing::KeyRing() : d(new Private) {}
KeyRing::~KeyRing() = default;
QString KeyRing::errorDetail() const { return errorText(Error::Unavailable); }
bool KeyRing::load(const QString &, QString *error)
{
    if (error)
        *error = errorText(Error::Unavailable);
    return false;
}
bool KeyRing::save(const QString &, QString *error) const
{
    if (error)
        *error = errorText(Error::Unavailable);
    return false;
}
QList<KeyInfo> KeyRing::keys() const { return {}; }
bool KeyRing::contains(const QString &) const { return false; }
KeyInfo KeyRing::key(const QString &) const { return {}; }
bool KeyRing::hasSecret(const QString &) const { return false; }
QString KeyRing::createKey(const QString &, const QByteArray &, Error *error)
{
    if (error)
        *error = Error::Unavailable;
    return QString();
}
QString KeyRing::createProgramKey(const QString &userId, const QByteArray &passphrase, Passphrase, Error *error) { return createKey(userId, passphrase, error); }
Error KeyRing::unlockToSign(const QString &, const QByteArray &) { return Error::Unavailable; }
QByteArray KeyRing::sign(const QByteArray &, const QString &, Error *error) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}
bool KeyRing::isSignedBy(const QByteArray &, const QByteArray &, const QString &, const QByteArray &) { return false; }
QByteArray KeyRing::exportPublicKey(const QString &, Error *error) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}
QByteArray KeyRing::exportSecretKey(const QString &, Error *error) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}
ImportReport KeyRing::importKeys(const QByteArray &)
{
    ImportReport r;
    r.error = Error::Unavailable;
    r.refused.append({QString(), errorText(Error::Unavailable)});
    return r;
}
bool KeyRing::removeKey(const QString &, bool) { return false; }
Error KeyRing::unlock(const QString &, const QByteArray &) { return Error::Unavailable; }
bool KeyRing::isUnlocked(const QString &) const { return false; }
void KeyRing::lock(const QString &) {}
void KeyRing::lockAll() {}
Error KeyRing::changePassphrase(const QString &, const QByteArray &, const QByteArray &) { return Error::Unavailable; }
QByteArray KeyRing::encrypt(const QByteArray &, const QStringList &, Error *error, bool) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}
Error KeyRing::encryptFile(const QString &, const QString &, const QStringList &) const { return Error::Unavailable; }
QByteArray KeyRing::decrypt(const QByteArray &, Error *error, qint64, QStringList *) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}
Error KeyRing::decryptFile(const QString &, const QString &) const { return Error::Unavailable; }
Error KeyRing::encryptFrom(QIODevice &, const QString &, const QStringList &) const { return Error::Unavailable; }
Error KeyRing::decryptTo(const QString &, QIODevice &) const { return Error::Unavailable; }
Error KeyRing::decryptTo(QIODevice &, QIODevice &, const std::function<void()> &) const { return Error::Unavailable; }
QByteArray KeyRing::decryptFileSha256(const QString &, Error *error, const std::function<void()> &) const
{
    if (error)
        *error = Error::Unavailable;
    return QByteArray();
}

#endif // QB_HAVE_RNP

QString KeyRing::deviceDir() { return dataDir() + QLatin1String("/keyring"); }

KeyRing &KeyRing::device()
{
    static KeyRing ring;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        ring.load(deviceDir());
    }
    return ring;
}

} // namespace crypto
} // namespace qb
