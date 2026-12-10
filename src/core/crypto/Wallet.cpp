// The Quillbinder wallet: see Wallet.h.
#include "core/crypto/Wallet.h"

#include "core/Paths.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QRecursiveMutex>
#include <QSaveFile>
#include <QStringList>
#include <atomic>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <sys/resource.h>
#endif

#ifdef QB_HAVE_BOTAN_TLS
#include <botan/aead.h>
#include <botan/auto_rng.h>
#include <botan/exceptn.h>
#include <botan/pwdhash.h>
#include <botan/secmem.h>
#endif

namespace qb {
namespace crypto {

namespace {

const char kMagic[] = "QBWALLET1\n";
constexpr int kSaltBytes = 16;
constexpr int kNonceBytes = 12;
constexpr int kKeyBytes = 32;
constexpr int kTagBytes = 16;
constexpr qint64 kMaxFile = 16 * 1024 * 1024;

QString say(const char *text) { return QCoreApplication::translate("qb::crypto", text); }

std::atomic<bool> &answeredWrong()
{
    static std::atomic<bool> b{false};
    return b;
}
QMutex handlerMutex;
Wallet::UnlockHandler &handler()
{
    static Wallet::UnlockHandler h;
    return h;
}

} // namespace

namespace {
// 0.100.0 (AU-26): a plain copy of a secret is overwritten when it is no longer needed (volatile: the compiler may not leave it out)
void wipeBytes(QByteArray &data)
{
    if (data.isEmpty())
        return;
    volatile char *p = data.data(); // (detaches first: the bytes wiped are this buffer's own)
    for (qsizetype i = 0; i < data.size(); ++i)
        p[i] = 0;
    data.clear();
}
// LIVESYNC-7: while a wallet is unlocked no core file is written for this process (a core file of a crash would hold the key and
// the entries); the limit is given back when the last wallet is locked
QMutex coreMutex;
int unlockedWallets = 0;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
rlimit savedCore{};
#endif
void noCoreDumps(bool on)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QMutexLocker l(&coreMutex);
    if (on) {
        if (unlockedWallets++ == 0 && getrlimit(RLIMIT_CORE, &savedCore) == 0) {
            rlimit zero = savedCore;
            zero.rlim_cur = 0;
            setrlimit(RLIMIT_CORE, &zero);
        }
    } else if (unlockedWallets > 0 && --unlockedWallets == 0) {
        setrlimit(RLIMIT_CORE, &savedCore);
    }
#else
    Q_UNUSED(on);
#endif
}

void wipeEntries(QHash<QString, QByteArray> &entries)
{
    for (auto it = entries.begin(); it != entries.end(); ++it)
        wipeBytes(it.value());
    entries.clear();
}
} // namespace

struct Wallet::Impl {
    // 0.103.0: the key store's calls come from several threads; held only for a call, never while the writer is asked
    QRecursiveMutex mutex;
    QString file;
    bool unlocked = false;
    QHash<QString, QByteArray> entries;
    quint32 m = 0, t = 0, p = 0;
    QByteArray salt;
#ifdef QB_HAVE_BOTAN_TLS
    Botan::secure_vector<uint8_t> key;
#endif

    void wipe()
    {
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            it.value().detach();
            it.value().fill('\0');
        }
        entries.clear();
#ifdef QB_HAVE_BOTAN_TLS
        Botan::zap(key);
        key.clear();
#endif
        if (unlocked)
            noCoreDumps(false);
        unlocked = false;
    }
};

#ifdef QB_HAVE_BOTAN_TLS

namespace {

void costs(quint32 *m, quint32 *t, quint32 *p)
{
    if (QB_TEST_ENV_SET("QB_TEST_WALLET_FAST")) { // the tests: a cheap setting, so that the suite is quick
        *m = 1024;
        *t = 1;
        *p = 1;
        return;
    }
    *m = 64 * 1024; // 64 MiB, 3 passes, one lane: about half a second on a desktop; Android's low-memory phones cope
    *t = 3;
    *p = 1;
}

Botan::secure_vector<uint8_t> derive(const QString &passphrase, const QByteArray &salt, quint32 m, quint32 t, quint32 p)
{
    const auto family = Botan::PasswordHashFamily::create_or_throw("Argon2id");
    const auto hash = family->from_params(m, t, p);
    QByteArray pw = passphrase.normalized(QString::NormalizationForm_C).toUtf8();
    Botan::secure_vector<uint8_t> out(kKeyBytes);
    hash->derive_key(out.data(), out.size(), pw.constData(), size_t(pw.size()),
                     reinterpret_cast<const uint8_t *>(salt.constData()), size_t(salt.size()));
    wipeBytes(pw); // (AU-26)
    return out;
}

// LIVESYNC-7: the body of the wallet (JSON, as before: {"entries":{"name":"base64",...}}) is written and read here without Qt's JSON
// classes, so that no copy of a secret lies around as a QString or QJsonValue in freed memory: the base64 text exists only in a
// secure_vector (zeroed when freed) and the decoded bytes only where they are kept
const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void putText(Botan::secure_vector<uint8_t> &out, const QByteArray &t) { out.insert(out.end(), t.begin(), t.end()); }

void putBase64(Botan::secure_vector<uint8_t> &out, const QByteArray &in)
{
    const auto *b = reinterpret_cast<const uint8_t *>(in.constData());
    const size_t n = size_t(in.size());
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t(b[i]) << 16) | (i + 1 < n ? uint32_t(b[i + 1]) << 8 : 0) | (i + 2 < n ? uint32_t(b[i + 2]) : 0);
        out.push_back(uint8_t(kB64[(v >> 18) & 63]));
        out.push_back(uint8_t(kB64[(v >> 12) & 63]));
        out.push_back(i + 1 < n ? uint8_t(kB64[(v >> 6) & 63]) : uint8_t('='));
        out.push_back(i + 2 < n ? uint8_t(kB64[v & 63]) : uint8_t('='));
    }
}

// a name as a quoted JSON string (names are no secrets)
QByteArray quotedName(const QString &name)
{
    QByteArray j = QJsonDocument(QJsonArray{name}).toJson(QJsonDocument::Compact); // ["name"]
    return j.mid(1, j.size() - 2);
}

Botan::secure_vector<uint8_t> bodyOf(const QHash<QString, QByteArray> &entries)
{
    Botan::secure_vector<uint8_t> out;
    putText(out, QByteArrayLiteral("{\"entries\":{"));
    QStringList names = entries.keys();
    names.sort();
    bool first = true;
    for (const QString &n : std::as_const(names)) {
        if (!first)
            out.push_back(',');
        first = false;
        putText(out, quotedName(n));
        putText(out, QByteArrayLiteral(":\""));
        putBase64(out, entries.value(n));
        out.push_back('"');
    }
    putText(out, QByteArrayLiteral("}}"));
    return out;
}

int b64v(uint8_t c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// reads the body written by bodyOf (and by the versions before, which used Qt's JSON: the same shape, escapes in the values
// are only "\/"); false when it does not have that shape
bool parseBody(const Botan::secure_vector<uint8_t> &buf, QHash<QString, QByteArray> *out)
{
    size_t i = 0;
    const size_t n = buf.size();
    auto ws = [&] {
        while (i < n && (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t' || buf[i] == '\r'))
            ++i;
    };
    auto lit = [&](const char *t) {
        ws();
        for (; *t; ++t, ++i)
            if (i >= n || buf[i] != uint8_t(*t))
                return false;
        return true;
    };
    // a string's raw bytes (after the opening quote up to the closing one); escapes are kept as they are
    auto str = [&](size_t *from, size_t *to) {
        ws();
        if (i >= n || buf[i] != '"')
            return false;
        *from = ++i;
        while (i < n && buf[i] != '"')
            i += (buf[i] == '\\') ? 2 : 1;
        if (i >= n)
            return false;
        *to = i++;
        return true;
    };
    if (!lit("{") || !lit("\"entries\"") || !lit(":") || !lit("{"))
        return false;
    ws();
    if (i < n && buf[i] == '}') {
        ++i;
    } else {
        for (;;) {
            size_t k0, k1, v0, v1;
            if (!str(&k0, &k1) || !lit(":") || !str(&v0, &v1))
                return false;
            QByteArray rawKey("[\"");
            rawKey.append(reinterpret_cast<const char *>(buf.data()) + k0, qsizetype(k1 - k0));
            rawKey.append("\"]");
            const QString name = QJsonDocument::fromJson(rawKey).array().at(0).toString();
            QByteArray value;
            uint32_t acc = 0;
            int bits = 0;
            for (size_t j = v0; j < v1; ++j) {
                uint8_t c = buf[j];
                if (c == '\\' && j + 1 < v1 && buf[j + 1] == '/') {
                    c = '/';
                    ++j;
                }
                if (c == '=')
                    break;
                const int v = b64v(c);
                if (v < 0) {
                    value.fill('\0');
                    return false;
                }
                acc = (acc << 6) | uint32_t(v);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    value.append(char((acc >> bits) & 0xff));
                }
            }
            out->insert(name, value);
            ws();
            if (i < n && buf[i] == ',') {
                ++i;
                continue;
            }
            if (!lit("}"))
                return false;
            break;
        }
    }
    return lit("}");
}

QByteArray seal(const Wallet::Impl &d, const QHash<QString, QByteArray> &entries)
{
    QJsonObject header;
    header[QStringLiteral("v")] = 1;
    header[QStringLiteral("kdf")] = QStringLiteral("argon2id");
    header[QStringLiteral("m")] = int(d.m);
    header[QStringLiteral("t")] = int(d.t);
    header[QStringLiteral("p")] = int(d.p);
    header[QStringLiteral("salt")] = QString::fromLatin1(d.salt.toBase64());
    Botan::AutoSeeded_RNG rng;
    QByteArray nonce(kNonceBytes, '\0');
    rng.randomize(reinterpret_cast<uint8_t *>(nonce.data()), size_t(nonce.size()));
    header[QStringLiteral("nonce")] = QString::fromLatin1(nonce.toBase64());
    QByteArray head = QByteArray(kMagic) + QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n';

    auto aead = Botan::AEAD_Mode::create_or_throw("AES-256/GCM", Botan::Cipher_Dir::Encryption);
    aead->set_key(d.key);
    aead->set_associated_data(reinterpret_cast<const uint8_t *>(head.constData()), size_t(head.size()));
    aead->start(reinterpret_cast<const uint8_t *>(nonce.constData()), size_t(nonce.size()));
    Botan::secure_vector<uint8_t> buf = bodyOf(entries); // (LIVESYNC-7)
    aead->finish(buf);
    QByteArray out = head;
    out.append(reinterpret_cast<const char *>(buf.data()), qsizetype(buf.size()));
    Botan::zap(buf);
    return out;
}

} // namespace

#endif // QB_HAVE_BOTAN_TLS

Wallet::Wallet(const QString &file) : d(new Impl) { d->file = file; }
Wallet::~Wallet()
{
    d->wipe();
}

bool Wallet::available()
{
#ifdef QB_HAVE_BOTAN_TLS
    return true;
#else
    return false;
#endif
}

QString Wallet::standardPath() { return QDir::cleanPath(dataDir() + QStringLiteral("/wallet.qbw")); }

Wallet &Wallet::standard()
{
    static Wallet w(standardPath());
    return w;
}

QString Wallet::filePath() const { return d->file; }
bool Wallet::exists() const { return QFileInfo::exists(d->file); }
bool Wallet::isUnlocked() const
{
    QMutexLocker g(&d->mutex);
    return d->unlocked;
}

void Wallet::lock()
{
    QMutexLocker g(&d->mutex);
    d->wipe();
}

bool Wallet::discard(bool keepBeside, QString *error)
{
    QMutexLocker g(&d->mutex);
    d->wipe();
    if (!QFileInfo::exists(d->file))
        return true;
    QFile f(d->file);
    if (keepBeside) {
        const QString beside = d->file + QStringLiteral(".forgotten");
        if ((QFileInfo::exists(beside) && !QFile::remove(beside)) || !f.rename(beside)) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file cannot be written.")) + QLatin1Char(' ') + f.errorString();
            return false;
        }
        return true;
    }
    if (!f.remove()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file cannot be written.")) + QLatin1Char(' ') + f.errorString();
        return false;
    }
    return true;
}

QStringList Wallet::entries() const
{
    QMutexLocker g(&d->mutex);
    QStringList l = d->entries.keys();
    l.sort();
    return l;
}

#ifndef QB_HAVE_BOTAN_TLS

static Wallet::Result notBuilt(QString *error)
{
    if (error)
        *error = say(QT_TRANSLATE_NOOP("qb::crypto", "This build of Quillbinder has no wallet."));
    return Wallet::Result::Failed;
}
Wallet::Result Wallet::create(const QString &, QString *e) { return notBuilt(e); }
Wallet::Result Wallet::unlock(const QString &, QString *e) { return notBuilt(e); }
Wallet::Result Wallet::changePassphrase(const QString &, const QString &, QString *e) { return notBuilt(e); }
Wallet::Result Wallet::write(const QString &, const QByteArray &, QString *e) { return notBuilt(e); }
Wallet::Result Wallet::read(const QString &, QByteArray *, QString *e) const { return notBuilt(e); }
Wallet::Result Wallet::remove(const QString &, QString *e) { return notBuilt(e); }

#else

// writes the whole file; the old one stays whole when this fails
static Wallet::Result save(Wallet::Impl &d, const QHash<QString, QByteArray> &entries, QString *error)
{
    try {
        const QByteArray data = seal(d, entries);
        QDir().mkpath(QFileInfo(d.file).absolutePath());
        QSaveFile f(d.file);
        f.setDirectWriteFallback(false);
        if (!f.open(QIODevice::WriteOnly)) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file cannot be written.")) + QLatin1Char(' ') + f.errorString();
            return Wallet::Result::Failed;
        }
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (f.write(data) != data.size() || !f.commit()) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file cannot be written.")) + QLatin1Char(' ') + f.errorString();
            return Wallet::Result::Failed;
        }
        return Wallet::Result::Ok;
    } catch (const std::exception &e) {
        if (error)
            *error = QString::fromUtf8(e.what());
        return Wallet::Result::Failed;
    }
}

Wallet::Result Wallet::create(const QString &passphrase, QString *error)
{
    QMutexLocker g(&d->mutex);
    if (exists()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "There is a wallet already."));
        return Result::Exists;
    }
    if (passphrase.isEmpty()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet's passphrase must not be empty."));
        return Result::Failed;
    }
    try {
        d->wipe();
        costs(&d->m, &d->t, &d->p);
        Botan::AutoSeeded_RNG rng;
        d->salt = QByteArray(kSaltBytes, '\0');
        rng.randomize(reinterpret_cast<uint8_t *>(d->salt.data()), size_t(d->salt.size()));
        d->key = derive(passphrase, d->salt, d->m, d->t, d->p);
    } catch (const std::exception &e) {
        d->wipe();
        if (error)
            *error = QString::fromUtf8(e.what());
        return Result::Failed;
    }
    const Result r = save(*d, {}, error);
    if (r != Result::Ok) {
        d->wipe();
        return r;
    }
    d->unlocked = true;
    noCoreDumps(true);
    return Result::Ok;
}

Wallet::Result Wallet::unlock(const QString &passphrase, QString *error)
{
    QMutexLocker g(&d->mutex);
    QFile f(d->file);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "There is no wallet yet."));
        return Result::NotFound;
    }
    if (f.size() > kMaxFile || f.size() < qint64(sizeof(kMagic)) + kTagBytes) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file is damaged."));
        return Result::Failed;
    }
    const QByteArray all = f.readAll();
    f.close();
    const int nl = all.indexOf('\n', int(sizeof(kMagic)) - 1);
    if (!all.startsWith(kMagic) || nl < 0) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file is damaged."));
        return Result::Failed;
    }
    const QByteArray head = all.left(nl + 1);
    const QJsonObject h = QJsonDocument::fromJson(head.mid(int(sizeof(kMagic)) - 1)).object();
    const QByteArray salt = QByteArray::fromBase64(h.value(QStringLiteral("salt")).toString().toLatin1());
    const QByteArray nonce = QByteArray::fromBase64(h.value(QStringLiteral("nonce")).toString().toLatin1());
    const qint64 m = h.value(QStringLiteral("m")).toInteger(), t = h.value(QStringLiteral("t")).toInteger(),
                 p = h.value(QStringLiteral("p")).toInteger();
    if (h.value(QStringLiteral("v")).toInt() != 1 || h.value(QStringLiteral("kdf")).toString() != QLatin1String("argon2id")
        || salt.size() != kSaltBytes || nonce.size() != kNonceBytes || m < 8 || m > kMaxMemoryKiB || t < 1
        || t > kMaxPasses || p < 1 || p > kMaxLanes) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file is damaged or from a newer version."));
        return Result::Failed;
    }
    const QByteArray sealed = all.mid(nl + 1);
    try {
        d->wipe();
        auto key = derive(passphrase, salt, quint32(m), quint32(t), quint32(p));
        auto aead = Botan::AEAD_Mode::create_or_throw("AES-256/GCM", Botan::Cipher_Dir::Decryption);
        aead->set_key(key);
        aead->set_associated_data(reinterpret_cast<const uint8_t *>(head.constData()), size_t(head.size()));
        aead->start(reinterpret_cast<const uint8_t *>(nonce.constData()), size_t(nonce.size()));
        Botan::secure_vector<uint8_t> buf(sealed.begin(), sealed.end());
        try {
            aead->finish(buf);
        } catch (const Botan::Invalid_Authentication_Tag &) {
            Botan::zap(key);
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The passphrase is wrong."));
            return Result::WrongPassphrase;
        }
        const bool parsed = parseBody(buf, &d->entries); // (LIVESYNC-7: no Qt JSON, no base64 text outside the secure vector)
        Botan::zap(buf);
        if (!parsed) {
            d->wipe();
            Botan::zap(key);
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet file is damaged."));
            return Result::Failed;
        }
        d->key = std::move(key);
        d->salt = salt;
        d->m = quint32(m);
        d->t = quint32(t);
        d->p = quint32(p);
        d->unlocked = true;
        noCoreDumps(true);
        return Result::Ok;
    } catch (const std::exception &e) {
        d->wipe();
        if (error)
            *error = QString::fromUtf8(e.what());
        return Result::Failed;
    }
}

Wallet::Result Wallet::changePassphrase(const QString &oldPassphrase, const QString &newPassphrase, QString *error)
{
    QMutexLocker g(&d->mutex);
    if (!d->unlocked) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet is locked."));
        return Result::Locked;
    }
    if (newPassphrase.isEmpty()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet's passphrase must not be empty."));
        return Result::Failed;
    }
    // the old passphrase is checked again (a wallet left open on a screen must not be re-keyed by a passer-by)
    {
        Wallet probe(d->file);
        const Result r = probe.unlock(oldPassphrase, error);
        if (r != Result::Ok)
            return r;
    }
    try {
        Impl n;
        n.file = d->file;
        costs(&n.m, &n.t, &n.p);
        Botan::AutoSeeded_RNG rng;
        n.salt = QByteArray(kSaltBytes, '\0');
        rng.randomize(reinterpret_cast<uint8_t *>(n.salt.data()), size_t(n.salt.size()));
        n.key = derive(newPassphrase, n.salt, n.m, n.t, n.p);
        const Result r = save(n, d->entries, error);
        if (r != Result::Ok) {
            n.wipe();
            return r;
        }
        d->key = n.key;
        d->salt = n.salt;
        d->m = n.m;
        d->t = n.t;
        d->p = n.p;
        n.wipe();
        return Result::Ok;
    } catch (const std::exception &e) {
        if (error)
            *error = QString::fromUtf8(e.what());
        return Result::Failed;
    }
}

Wallet::Result Wallet::write(const QString &entry, const QByteArray &secret, QString *error)
{
    QMutexLocker g(&d->mutex);
    if (!d->unlocked) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet is locked."));
        return Result::Locked;
    }
    QHash<QString, QByteArray> next = d->entries;
    next.insert(entry, secret);
    const Result r = save(*d, next, error);
    if (r == Result::Ok) {
        QHash<QString, QByteArray> old;
        old.swap(d->entries);
        d->entries = next; // (only after the file is whole: the memory never shows what the file does not hold)
        // (AU-26) the copy of the entries that was kept for the write is overwritten, and the replaced secret with it
        wipeEntries(old);
    }
    wipeEntries(next);
    return r;
}

Wallet::Result Wallet::read(const QString &entry, QByteArray *secret, QString *error) const
{
    QMutexLocker g(&d->mutex);
    if (!d->unlocked) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet is locked."));
        return Result::Locked;
    }
    const auto it = d->entries.constFind(entry);
    if (it == d->entries.constEnd())
        return Result::NotFound;
    if (secret)
        *secret = it.value();
    return Result::Ok;
}

Wallet::Result Wallet::remove(const QString &entry, QString *error)
{
    QMutexLocker g(&d->mutex);
    if (!d->unlocked) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet is locked."));
        return Result::Locked;
    }
    if (!d->entries.contains(entry))
        return Result::NotFound;
    QHash<QString, QByteArray> next = d->entries;
    next.remove(entry);
    const Result r = save(*d, next, error);
    if (r == Result::Ok) {
        QHash<QString, QByteArray> old;
        old.swap(d->entries);
        d->entries = next;
        wipeEntries(old); // (AU-26) the removed secret is overwritten
    }
    wipeEntries(next);
    return r;
}

#endif // QB_HAVE_BOTAN_TLS

void Wallet::setUnlockHandler(UnlockHandler h)
{
    QMutexLocker l(&handlerMutex);
    handler() = std::move(h);
}

bool Wallet::hasUnlockHandler()
{
    QMutexLocker l(&handlerMutex);
    return bool(handler()) || QB_TEST_ENV_SET("QB_TEST_WALLET_PASSPHRASE");
}

Wallet::Result Wallet::ensureUnlocked(QString *error)
{
    if (!available()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "This build of Quillbinder has no wallet."));
        return Result::Failed;
    }
    if (isUnlocked())
        return Result::Ok;
    UnlockHandler h;
    {
        QMutexLocker l(&handlerMutex);
        h = handler();
    }
    if (!h && QB_TEST_ENV_SET("QB_TEST_WALLET_PASSPHRASE")) {
        const QString pw = QB_TEST_ENV("QB_TEST_WALLET_PASSPHRASE");
        h = [pw](bool, QString *out) {
            *out = pw;
            return true;
        };
    }
    if (!h) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet cannot be asked for its passphrase here."));
        return Result::Locked;
    }
    const bool creating = !exists();
    for (int attempt = 0; attempt < 3; ++attempt) {
        QString pw;
        answeredWrong().store(attempt > 0);
        const bool answered = h(creating, &pw);
        answeredWrong().store(false);
        if (!answered) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The wallet stays locked."));
            return Result::Locked;
        }
        if (isUnlocked()) // (another call that waited for the same answer was first)
            return Result::Ok;
        const Result r = creating ? create(pw, error) : unlock(pw, error);
        if (r == Result::Ok)
            return r;
        if (r != Result::WrongPassphrase)
            return r;
    }
    return Result::WrongPassphrase;
}

bool Wallet::lastAnswerWrong() { return answeredWrong().load(); }

} // namespace crypto
} // namespace qb
