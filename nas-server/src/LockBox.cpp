#include "LockBox.h"
#include "KeyFile.h"

#include "core/collab/ServerLocks.h"
#include "core/crypto/OpenPgp.h"
#include "core/third_party/monocypher/monocypher.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>

#include <algorithm>
#include <utility>

using namespace qb;
namespace sl = qb::collab::serverlocks;

namespace qbns {

namespace {

constexpr char kFileHead[] = "Quillbinder key file 1";

const uint8_t *u(const QByteArray &b) { return reinterpret_cast<const uint8_t *>(b.constData()); }
uint8_t *u(QByteArray &b) { return reinterpret_cast<uint8_t *>(b.data()); }
QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }
QByteArray unb64(const QJsonValue &v) { return QByteArray::fromBase64(v.toString().toLatin1()); }

QByteArray hash(const QByteArray &text)
{
    QByteArray h(32, 0);
    crypto_blake2b(u(h), 32, u(text), size_t(text.size()));
    return h;
}

// nonce (24), mac (16), the text; bound to what it is for
QByteArray seal(const QByteArray &key, const QByteArray &what, const QByteArray &plain)
{
    const QByteArray nonce = randomBytes(24);
    QByteArray mac(16, 0), text(plain.size(), 0);
    crypto_aead_lock(u(text), u(mac), u(key), u(nonce), u(what), size_t(what.size()), u(plain), size_t(plain.size()));
    return nonce + mac + text;
}

std::optional<QByteArray> unseal(const QByteArray &key, const QByteArray &what, const QByteArray &sealed)
{
    if (sealed.size() < 40 || key.size() != 32)
        return std::nullopt;
    QByteArray plain(sealed.size() - 40, 0);
    if (crypto_aead_unlock(u(plain), u(sealed) + 24, u(key), u(sealed), u(what), size_t(what.size()), u(sealed) + 40, size_t(plain.size())) != 0)
        return std::nullopt;
    return plain;
}

// the key that wraps K: made from one share of each lock
QByteArray keyOf(const QString &id, const QHash<QString, QByteArray> &shares)
{
    QByteArray text = "Quillbinder locks 1\n" + id.toUtf8() + '\n';
    QStringList names = shares.keys();
    std::sort(names.begin(), names.end());
    for (const QString &n : std::as_const(names))
        text += n.toUtf8() + '\0' + shares.value(n);
    const QByteArray k = hash(text);
    crypto::wipe(text);
    return k;
}

QByteArray checkOf(const QString &id, const QString &kind, const QByteArray &share) { return hash("Quillbinder lock check 1\n" + id.toUtf8() + '\n' + kind.toUtf8() + '\n' + share); }

QByteArray keyOfFile(const QString &id, const QByteArray &secret) { return hash("Quillbinder lock file 1\n" + id.toUtf8() + '\n' + secret); }

QByteArray keyOfToken(const QString &id, const QByteArray &shared) { return hash("Quillbinder lock token 1\n" + id.toUtf8() + '\n' + shared); }

QJsonObject toJson(const LockBox::Owner &o)
{
    return {{QStringLiteral("fingerprint"), o.fingerprint}, {QStringLiteral("name"), o.name}, {QStringLiteral("publicKey"), QString::fromLatin1(o.publicKey)}};
}
LockBox::Owner ownerOf(const QJsonObject &o)
{
    return {o.value(QStringLiteral("fingerprint")).toString(), o.value(QStringLiteral("publicKey")).toString().toLatin1(), o.value(QStringLiteral("name")).toString()};
}

QJsonObject toJson(const LockBox::Allowed &a)
{
    QJsonObject o{{QStringLiteral("device"), a.device}, {QStringLiteral("name"), a.name}, {QStringLiteral("writer"), toJson(a.writer)}, {QStringLiteral("recovery"), toJson(a.recovery)}};
    if (!a.own.fingerprint.isEmpty())
        o.insert(QStringLiteral("own"), toJson(a.own));
    return o;
}

QByteArray hashOf(const QJsonArray &allowed) { return hash(QJsonDocument(allowed).toJson(QJsonDocument::Compact)); }

// a message to the keys of the allowed devices and, for the emergency, the recovery keys of those that have no key of their own
QByteArray encryptTo(const QList<LockBox::Allowed> &allowed, bool recovery, const QByteArray &text, QString *error)
{
    crypto::KeyRing ring;
    QStringList names;
    QList<LockBox::Owner> to;
    for (const LockBox::Allowed &a : allowed) {
        to << a.key();
        if (recovery && a.own.fingerprint.isEmpty())
            to << a.recovery;
    }
    for (const LockBox::Owner &o : std::as_const(to)) {
        if (names.contains(o.fingerprint))
            continue;
        const crypto::ImportReport r = ring.importKeys(o.publicKey);
        if (!r.imported.contains(o.fingerprint)) {
            *error = QStringLiteral("the public key %1 cannot be used").arg(o.fingerprint);
            return QByteArray();
        }
        names << o.fingerprint;
    }
    crypto::Error e = crypto::Error::None;
    const QByteArray m = ring.encrypt(text, names, &e, true);
    if (e != crypto::Error::None)
        *error = crypto::errorText(e);
    return m;
}

} // namespace

QByteArray randomBytes(int n)
{
    QByteArray b((n + 3) / 4 * 4, 0);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(b.data()), reinterpret_cast<quint32 *>(b.data() + b.size()));
    b.truncate(n);
    return b;
}

LockBox::Secrets::~Secrets()
{
    crypto::wipe(deviceKey);
    crypto::wipe(passphrase);
}

LockBox::State LockBox::load()
{
    m_o = QJsonObject();
    QFile f(m_path);
    if (!f.exists())
        return m_state = State::Missing;
    if (!f.open(QIODevice::ReadOnly))
        return m_state = State::Damaged;
    const QJsonObject o = QJsonDocument::fromJson(f.read(1024 * 1024)).object();
    const bool ok = o.value(QStringLiteral("format")).toString() == QLatin1String("quillbinder-server-locks") && o.value(QStringLiteral("v")).toInt() == 1
        && !o.value(QStringLiteral("id")).toString().isEmpty() && !o.value(QStringLiteral("locks")).toObject().isEmpty() && !o.value(QStringLiteral("wrapped")).toString().isEmpty()
        && !o.value(QStringLiteral("secrets")).toString().isEmpty();
    if (!ok)
        return m_state = State::Damaged;
    m_o = o;
    return m_state = State::Ok;
}

bool LockBox::make(const Choice &c, const Secrets &s, QHash<QString, QByteArray> *made, QString *error)
{
    if ((!c.devices && !c.file && c.tokens.isEmpty()) || c.allowed.isEmpty() || s.isEmpty() || s.deviceKey.isEmpty() || (c.file && c.fileSecret.size() != 32)) {
        *error = QStringLiteral("no lock was chosen, or a part of it is missing");
        return false;
    }
    const QString id = QString::fromLatin1(randomBytes(16).toHex());
    QByteArray k = randomBytes(32);
    QHash<QString, QByteArray> shares;
    QJsonObject locks;
    if (c.devices) {
        const QByteArray share = randomBytes(32);
        shares.insert(QLatin1String(kDevices), share);
        const QByteArray message = encryptTo(c.allowed, false, sl::toText(sl::Purpose::Share, id, c.server, share), error);
        if (message.isEmpty())
            return false;
        locks.insert(QLatin1String(kDevices), QJsonObject{{QStringLiteral("message"), QString::fromLatin1(message)}, {QStringLiteral("check"), b64(checkOf(id, QLatin1String(kDevices), share))}});
    }
    if (c.file) {
        const QByteArray share = randomBytes(32);
        shares.insert(QLatin1String(kFile), share);
        locks.insert(QLatin1String(kFile),
                     QJsonObject{{QStringLiteral("address"), c.place.address}, {QStringLiteral("user"), c.place.user}, {QStringLiteral("password"), c.place.password},
                                 {QStringLiteral("sealed"), b64(seal(keyOfFile(id, c.fileSecret), "file\n" + id.toUtf8(), share))},
                                 {QStringLiteral("check"), b64(checkOf(id, QLatin1String(kFile), share))}});
    }
    if (!c.tokens.isEmpty()) {
        const QByteArray share = randomBytes(32);
        shares.insert(QLatin1String(kToken), share);
        QJsonArray list;
        for (const Token &t : c.tokens) {
            tokenwire::Lock l = tokenwire::newLock(t);
            if (!t.isValid() || l.shared.isEmpty()) {
                *error = QStringLiteral("a token cannot be used");
                return false;
            }
            list.append(QJsonObject{{QStringLiteral("publicKey"), b64(t.publicKey)}, {QStringLiteral("auth"), b64(t.auth)}, {QStringLiteral("address"), t.address},
                                    {QStringLiteral("point"), b64(l.point)}, {QStringLiteral("sealed"), b64(seal(keyOfToken(id, l.shared), "token\n" + id.toUtf8(), share))}});
            crypto::wipe(l.shared);
        }
        locks.insert(QLatin1String(kToken), QJsonObject{{QStringLiteral("tokens"), list}, {QStringLiteral("check"), b64(checkOf(id, QLatin1String(kToken), share))}});
    }
    const QByteArray emergency = encryptTo(c.allowed, true, sl::toText(sl::Purpose::Emergency, id, c.server, k), error);
    if (emergency.isEmpty())
        return false;
    QJsonArray allowed;
    for (const Allowed &a : c.allowed)
        allowed.append(toJson(a));
    // (the projects are encrypted to the keys of this list, and it lies in the file as it is: its hash is among the secrets, so that nobody who
    // gets at the file can add a key of their own)
    QByteArray secrets = QJsonDocument(QJsonObject{{QStringLiteral("deviceKey"), b64(s.deviceKey)}, {QStringLiteral("passphrase"), b64(s.passphrase)}, {QStringLiteral("fingerprint"), s.fingerprint},
                                                   {QStringLiteral("allowed"), b64(hashOf(allowed))}})
                             .toJson(QJsonDocument::Compact);
    const QJsonObject o{{QStringLiteral("format"), QStringLiteral("quillbinder-server-locks")},
                        {QStringLiteral("v"), 1},
                        {QStringLiteral("id"), id},
                        {QStringLiteral("locks"), locks},
                        {QStringLiteral("wrapped"), b64(seal(keyOf(id, shares), "key\n" + id.toUtf8(), k))},
                        {QStringLiteral("secrets"), b64(seal(k, "secrets\n" + id.toUtf8(), secrets))},
                        {QStringLiteral("emergency"), QString::fromLatin1(emergency)},
                        {QStringLiteral("allowed"), allowed},
                        // (what a server of 0.112.0 looks for, should one be put back)
                        {QStringLiteral("writer"), toJson(c.allowed.first().writer)},
                        {QStringLiteral("recovery"), toJson(c.allowed.first().recovery)},
                        {QStringLiteral("addition"), c.addition}};
    crypto::wipe(secrets);
    crypto::wipe(k);
    // (the box is tried before it takes the place of the one before)
    LockBox tried(m_path);
    tried.m_o = o;
    const std::optional<Secrets> back = tried.open(shares);
    if (!back || back->passphrase != s.passphrase || back->deviceKey != s.deviceKey) {
        *error = QStringLiteral("the new locks do not open");
        return false;
    }
    if (!KeyFile::writePrivate(m_path, QJsonDocument(o).toJson(), error))
        return false;
    m_o = o;
    m_state = State::Ok;
    if (made)
        *made = shares;
    return true;
}

QStringList LockBox::kinds() const
{
    QStringList l;
    for (const char *k : {kToken, kDevices, kFile})
        if (has(k))
            l << QLatin1String(k);
    // (one that a later version made: it is never open here)
    for (const QString &k : m_o.value(QStringLiteral("locks")).toObject().keys())
        if (!l.contains(k))
            l << k;
    return l;
}

static QJsonObject lockOf(const QJsonObject &o, const char *kind) { return o.value(QStringLiteral("locks")).toObject().value(QLatin1String(kind)).toObject(); }

LockBox::Place LockBox::place() const
{
    const QJsonObject f = lockOf(m_o, kFile);
    return {f.value(QStringLiteral("address")).toString(), f.value(QStringLiteral("user")).toString(), f.value(QStringLiteral("password")).toString()};
}

QList<TokenLink::Ask> LockBox::tokens() const
{
    QList<TokenLink::Ask> l;
    for (const QJsonValue &v : lockOf(m_o, kToken).value(QStringLiteral("tokens")).toArray()) {
        const QJsonObject t = v.toObject();
        const TokenLink::Ask a{{unb64(t.value(QStringLiteral("publicKey"))), unb64(t.value(QStringLiteral("auth"))), t.value(QStringLiteral("address")).toString()}, unb64(t.value(QStringLiteral("point")))};
        if (a.token.isValid() && a.point.size() == 32)
            l.append(a);
    }
    return l;
}

bool LockBox::namesDevices() const { return m_o.contains(QStringLiteral("allowed")); }

QList<LockBox::Allowed> LockBox::allowed() const
{
    QList<Allowed> l;
    for (const QJsonValue &v : m_o.value(QStringLiteral("allowed")).toArray()) {
        const QJsonObject o = v.toObject();
        l.append({o.value(QStringLiteral("device")).toString(), o.value(QStringLiteral("name")).toString(), ownerOf(o.value(QStringLiteral("writer")).toObject()),
                  ownerOf(o.value(QStringLiteral("recovery")).toObject()), ownerOf(o.value(QStringLiteral("own")).toObject())});
    }
    if (l.isEmpty() && m_state == State::Ok)
        l.append({QString(), QString(), ownerOf(m_o.value(QStringLiteral("writer")).toObject()), ownerOf(m_o.value(QStringLiteral("recovery")).toObject()), Owner()});
    return l;
}

bool LockBox::allows(const QString &device) const
{
    const QList<Allowed> l = allowed();
    return !device.isEmpty() && std::any_of(l.begin(), l.end(), [&](const Allowed &a) { return a.device == device; });
}

QStringList LockBox::writers() const
{
    QStringList l;
    for (const Allowed &a : allowed())
        if (!l.contains(a.writer.fingerprint))
            l << a.writer.fingerprint;
    return l;
}

QByteArray LockBox::messageForDevices() const { return lockOf(m_o, kDevices).value(QStringLiteral("message")).toString().toLatin1(); }
QByteArray LockBox::messageForEmergency() const { return m_o.value(QStringLiteral("emergency")).toString().toLatin1(); }

QByteArray LockBox::messageForChange(const QString &server, const QByteArray &secret, QString *error) const
{
    return encryptTo(allowed(), true, sl::toText(sl::Purpose::Change, id(), server, secret), error);
}

bool LockBox::fits(const char *kind, const QByteArray &share) const
{
    return share.size() == 32 && has(kind) && checkOf(id(), QLatin1String(kind), share) == unb64(lockOf(m_o, kind).value(QStringLiteral("check")));
}

QByteArray LockBox::shareOfFile(const QByteArray &secret) const
{
    const std::optional<QByteArray> share = secret.size() == 32 ? unseal(keyOfFile(id(), secret), "file\n" + id().toUtf8(), unb64(lockOf(m_o, kFile).value(QStringLiteral("sealed")))) : std::nullopt;
    return share && fits(kFile, *share) ? *share : QByteArray();
}

QByteArray LockBox::shareOfToken(const QByteArray &tokenId, const QByteArray &shared) const
{
    if (shared.size() != 32)
        return QByteArray();
    for (const QJsonValue &v : lockOf(m_o, kToken).value(QStringLiteral("tokens")).toArray()) {
        const QJsonObject t = v.toObject();
        if (Token{unb64(t.value(QStringLiteral("publicKey"))), {}, {}}.id() != tokenId)
            continue;
        const std::optional<QByteArray> share = unseal(keyOfToken(id(), shared), "token\n" + id().toUtf8(), unb64(t.value(QStringLiteral("sealed"))));
        if (share && fits(kToken, *share))
            return *share;
    }
    return QByteArray();
}

std::optional<LockBox::Secrets> LockBox::open(const QHash<QString, QByteArray> &shares) const
{
    const QStringList need = kinds();
    if (shares.size() != need.size())
        return std::nullopt;
    for (const QString &k : need)
        if (shares.value(k).size() != 32)
            return std::nullopt;
    std::optional<QByteArray> k = unseal(keyOf(id(), shares), "key\n" + id().toUtf8(), unb64(m_o.value(QStringLiteral("wrapped"))));
    if (!k)
        return std::nullopt;
    std::optional<Secrets> s = openWithKey(*k);
    crypto::wipe(*k);
    return s;
}

std::optional<LockBox::Secrets> LockBox::openWithKey(const QByteArray &key) const
{
    std::optional<QByteArray> text = unseal(key, "secrets\n" + id().toUtf8(), unb64(m_o.value(QStringLiteral("secrets"))));
    if (!text)
        return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(*text).object();
    crypto::wipe(*text);
    Secrets s;
    s.deviceKey = unb64(o.value(QStringLiteral("deviceKey")));
    s.passphrase = unb64(o.value(QStringLiteral("passphrase")));
    s.fingerprint = o.value(QStringLiteral("fingerprint")).toString();
    if (s.deviceKey.isEmpty() || s.passphrase.isEmpty())
        return std::nullopt;
    m_listChanged = namesDevices() && unb64(o.value(QStringLiteral("allowed"))) != hashOf(m_o.value(QStringLiteral("allowed")).toArray());
    if (m_listChanged)
        return std::nullopt;
    return s;
}

// ---------------------------------------------------------------- the key file

QByteArray LockBox::newKeyFile()
{
    const QByteArray secret = randomBytes(32).toBase64();
    return QByteArray(kFileHead) + '\n' + secret + '\n' + hash(secret).left(4).toHex() + '\n';
}

QByteArray LockBox::secretOfKeyFile(const QByteArray &content)
{
    if (content.size() > 4096)
        return QByteArray();
    QList<QByteArray> lines;
    for (const QByteArray &l : content.split('\n')) // (a program may have saved it with other line ends, or with a mark at its start)
        if (const QByteArray t = l.trimmed(); !t.isEmpty())
            lines << t;
    if (lines.size() < 3)
        return QByteArray();
    if (lines[0].startsWith("\xEF\xBB\xBF"))
        lines[0].remove(0, 3);
    if (lines.at(0) != kFileHead || hash(lines.at(1)).left(4).toHex() != lines.at(2).toLower())
        return QByteArray();
    const QByteArray s = QByteArray::fromBase64(lines.at(1));
    return s.size() == 32 ? s : QByteArray();
}

} // namespace qbns
