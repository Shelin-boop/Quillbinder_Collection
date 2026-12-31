// A key for every project, and a key for every device (0.113.0): see ProjectKeys.h.
#include "core/crypto/ProjectKeys.h"

#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/Vault.h"

#include "AppInfo.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>
#include <QUuid>

#include <algorithm>
#include <memory>

namespace qb {
namespace crypto {
namespace projectkeys {

namespace {

QString say(const char *text) { return QCoreApplication::translate("qb::crypto", text); }

constexpr qint64 kFileMax = 256 * 1024;
const char *kProjectFormat = "quillbinder-project-keys";
const char *kDeviceFormat = "quillbinder-project-access";
const char *kKeptFormat = "quillbinder-kept-project";

QString now() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODate); }

QByteArray randomPassphrase()
{
    quint32 r[8];
    QRandomGenerator::system()->fillRange(r);
    QByteArray b = QByteArray(reinterpret_cast<const char *>(r), sizeof r).toHex();
    std::fill(std::begin(r), std::end(r), 0U);
    return b;
}

QString oneLine(QString s) { return s.replace(QLatin1Char('\n'), QLatin1Char(' ')).left(200); }

QByteArray sha(const QByteArray &b) { return QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex(); }

QByteArray readPlain(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(kFileMax) : QByteArray();
}

QByteArray lines(const QStringList &l) { return l.join(QLatin1Char('\n')).toUtf8() + '\n'; }

bool writePrivate(const QString &path, const QByteArray &data, QString *error)
{
    const QString dir = QFileInfo(path).absolutePath();
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (!safesave::writeFile(path, data, error))
        return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

// ---- grants: who let in whom

struct Grant {
    QString device, name, fingerprint, right, made, by;
    int number = 0; // it was given after so many changes of the project's file (ProjectFile::number): one that is given after a removal counts again
    QByteArray publicKey, signature;
};
struct Removed {
    QString fingerprint, name, device; // (device: its id in Live Sync, when it was known)
    int at = 0; // the change that took the access away: every grant up to it counts no more
};

QByteArray grantText(const QString &set, const Grant &g)
{
    return lines({QStringLiteral("Quillbinder access to a project 1"), set, g.fingerprint, g.right, g.made, g.by, g.device, oneLine(g.name), QString::number(g.number)});
}

QJsonObject toJson(const Grant &g)
{
    return {{QStringLiteral("device"), g.device}, {QStringLiteral("name"), g.name}, {QStringLiteral("fingerprint"), g.fingerprint},
            {QStringLiteral("right"), g.right}, {QStringLiteral("made"), g.made}, {QStringLiteral("by"), g.by}, {QStringLiteral("number"), g.number},
            {QStringLiteral("publicKey"), QString::fromLatin1(g.publicKey)}, {QStringLiteral("signature"), QString::fromLatin1(g.signature.toBase64())}};
}

Grant grantOf(const QJsonObject &o)
{
    Grant g;
    g.device = o.value(QStringLiteral("device")).toString().left(200);
    g.name = oneLine(o.value(QStringLiteral("name")).toString());
    g.fingerprint = o.value(QStringLiteral("fingerprint")).toString().toUpper();
    g.right = o.value(QStringLiteral("right")).toString();
    g.made = o.value(QStringLiteral("made")).toString().left(40);
    g.by = o.value(QStringLiteral("by")).toString().toUpper();
    g.number = o.value(QStringLiteral("number")).toInt();
    g.publicKey = o.value(QStringLiteral("publicKey")).toString().toLatin1();
    g.signature = QByteArray::fromBase64(o.value(QStringLiteral("signature")).toString().toLatin1());
    return g;
}

QJsonArray toJson(const QList<Grant> &l)
{
    QJsonArray a;
    for (const Grant &g : l)
        a.append(toJson(g));
    return a;
}

QList<Grant> grantsOf(const QJsonValue &v)
{
    QList<Grant> l;
    for (const QJsonValue &x : v.toArray())
        if (l.size() < 32)
            l << grantOf(x.toObject());
    return l;
}

Right rightOf(const QString &w)
{
    for (Right r : {Right::Reader, Right::LetsIn, Right::Own, Right::Server})
        if (w == rightWord(r))
            return r;
    return Right::None;
}

// (each check makes a key ring of its own; the same signatures are looked at again and again, so what was right once is remembered)
bool signedBy(const QByteArray &text, const QByteArray &signature, const QString &fingerprint, const QByteArray &publicKey)
{
    static QSet<QByteArray> right;
    const QByteArray id = sha(text + '\0' + signature + '\0' + fingerprint.toLatin1() + '\0' + publicKey);
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    if (right.contains(id))
        return true;
    if (!KeyRing::isSignedBy(text, signature, fingerprint, publicKey))
        return false;
    if (right.size() > 5000)
        right.clear();
    right.insert(id);
    return true;
}

struct Root {
    QString fingerprint;
    QByteArray publicKey;
};

// What this device knows about a project: a device that was taken off seals nothing that counts any more. (Whom it had let in before stays; so a
// device that was taken off and can still write into the folder could name one more. The host of Live Sync takes nothing from it, and it has not got
// the new key: docs/dev-notes/live-sync.md, 0.113.0.)
struct Trust {
    QHash<QString, int> removed; // Removed::at
    bool out(const Grant &g) const
    {
        const auto it = removed.constFind(g.fingerprint);
        return it != removed.constEnd() && g.number <= it.value();
    }
    void add(const QList<Removed> &l)
    {
        for (const Removed &r : l)
            removed.insert(r.fingerprint, qMax(removed.value(r.fingerprint), r.at));
    }
};

// The right at the end of the line that begins at the recovery key; None when one signature is wrong or somebody gave what they may not give
Right follow(const QString &set, const Root &root, const QList<Grant> &line)
{
    if (line.isEmpty())
        return Right::None;
    QString by = root.fingerprint;
    QByteArray key = root.publicKey;
    Right who = Right::Own;
    for (const Grant &g : line) {
        const Right r = rightOf(g.right);
        if (g.by != by || !mayGive(who, r) || !signedBy(grantText(set, g), g.signature, by, key))
            return Right::None;
        by = g.fingerprint;
        key = g.publicKey;
        who = r;
    }
    return who;
}

// ---- the two kinds of files

struct DeviceFile {
    QString set, recovery, since, current, sealedBy; // (recovery: what this file leads back to; whoever vouches for the file vouches for it)
    QByteArray proof;
    QList<Grant> grants, sealer; // from the recovery key to the device; to the one that sealed the file (empty: it is in the first line)
    QByteArray message, signature;
    bool isValid() const { return !set.isEmpty() && !grants.isEmpty() && !message.isEmpty(); }
    const Grant &device() const { return grants.last(); }
    ServerKey card() const { return {device().device, device().name, device().fingerprint, device().publicKey, proof, false}; }
};

QByteArray signedText(const DeviceFile &f)
{
    return lines({QStringLiteral("Quillbinder project key for a device 1"), f.set, f.recovery, f.device().fingerprint, f.since, f.current, f.sealedBy,
                  QString::fromLatin1(sha(f.message))});
}

QByteArray toBytes(const DeviceFile &f)
{
    QJsonObject o{{QStringLiteral("format"), QLatin1String(kDeviceFormat)},
                  {QStringLiteral("version"), 1},
                  {QStringLiteral("set"), f.set},
                  {QStringLiteral("recoveryKey"), f.recovery},
                  {QStringLiteral("since"), f.since},
                  {QStringLiteral("current"), f.current},
                  {QStringLiteral("proof"), QString::fromLatin1(f.proof.toBase64())},
                  {QStringLiteral("grants"), toJson(f.grants)},
                  {QStringLiteral("sealedBy"), f.sealedBy},
                  {QStringLiteral("message"), QString::fromLatin1(f.message.toBase64())},
                  {QStringLiteral("signature"), QString::fromLatin1(f.signature.toBase64())}};
    if (!f.sealer.isEmpty())
        o.insert(QStringLiteral("sealer"), toJson(f.sealer));
    return QJsonDocument(o).toJson();
}

DeviceFile deviceFileOf(const QByteArray &bytes)
{
    DeviceFile f;
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String(kDeviceFormat))
        return f;
    f.set = o.value(QStringLiteral("set")).toString();
    f.recovery = o.value(QStringLiteral("recoveryKey")).toString();
    f.since = o.value(QStringLiteral("since")).toString();
    f.current = o.value(QStringLiteral("current")).toString();
    f.sealedBy = o.value(QStringLiteral("sealedBy")).toString();
    f.proof = QByteArray::fromBase64(o.value(QStringLiteral("proof")).toString().toLatin1());
    f.grants = grantsOf(o.value(QStringLiteral("grants")));
    f.sealer = grantsOf(o.value(QStringLiteral("sealer")));
    f.message = QByteArray::fromBase64(o.value(QStringLiteral("message")).toString().toLatin1());
    f.signature = QByteArray::fromBase64(o.value(QStringLiteral("signature")).toString().toLatin1());
    return f;
}

// Whose word a device file is: the right of its device, None when it does not count
Right rightIn(const DeviceFile &f, const QString &set, const Root &root, const Trust &trust = {})
{
    if (!f.isValid() || f.set != set || f.recovery != root.fingerprint)
        return Right::None;
    const Right r = follow(set, root, f.grants);
    if (r == Right::None)
        return r;
    // sealed by the device itself, by one that let it in (or let in the one that did), or by one of the writer's own
    const Grant *sealer = nullptr;
    for (const Grant &g : f.grants)
        if (g.fingerprint == f.sealedBy)
            sealer = &g;
    if (!sealer) {
        if (f.sealer.isEmpty() || f.sealer.last().fingerprint != f.sealedBy || follow(set, root, f.sealer) != Right::Own)
            return Right::None;
        sealer = &f.sealer.last();
    }
    if (trust.out(*sealer) && f.sealedBy != f.device().fingerprint)
        return Right::None;
    return signedBy(signedText(f), f.signature, f.sealedBy, sealer->publicKey) ? r : Right::None;
}

struct Successor { // one recovery key in place of another
    QString from, to, made;
    QByteArray toPublic;
    QList<Grant> grants; // of the device that made it, under the old one
    QByteArray signature;
};

QByteArray successorText(const QString &set, const Successor &s)
{
    return lines({QStringLiteral("Quillbinder new recovery key 1"), set, s.from, s.to, s.made});
}

// The project was encrypted before 0.113 with the key that its writer had for everything, and that key signed the first recovery key of its own
struct ChangedOver {
    QString writer, recovery;
    QByteArray recoveryPublic, signature;
};

QByteArray changedOverText(const QString &set, const ChangedOver &c)
{
    return lines({QStringLiteral("Quillbinder keys of a project from before 0.113 1"), set, c.writer, c.recovery});
}

struct ProjectFile {
    QString set, id, recovery, made, device, current, sealedBy;
    ChangedOver from;
    QByteArray recoveryPublic, recoverySecret, message, signature;
    QList<Removed> removed;
    int number = 0; // it grows with each change
    QList<Grant> sealer;
    QList<Successor> history;
    bool isValid() const { return !set.isEmpty() && !recovery.isEmpty() && !recoverySecret.isEmpty() && !sealer.isEmpty(); }
    Root root() const { return {recovery, recoveryPublic}; }
    QStringList removedKeys() const
    {
        QStringList l;
        for (const Removed &r : removed)
            l << r.fingerprint;
        return l;
    }
};

QByteArray signedText(const ProjectFile &f)
{
    QStringList removed;
    for (const Removed &r : f.removed)
        removed << r.fingerprint + QLatin1Char(':') + QString::number(r.at) + QLatin1Char(':') + r.device;
    return lines({QStringLiteral("Quillbinder keys of a project 1"), f.set, f.id, f.recovery, f.made, oneLine(f.device), f.current,
                  QString::number(f.number), removed.join(QLatin1Char(',')), f.sealedBy, QString::fromLatin1(sha(f.recoverySecret)), QString::fromLatin1(sha(f.message))});
}

QByteArray toBytes(const ProjectFile &f)
{
    QJsonArray removed, history;
    for (const Removed &r : f.removed)
        removed.append(QJsonObject{{QStringLiteral("fingerprint"), r.fingerprint}, {QStringLiteral("name"), r.name}, {QStringLiteral("device"), r.device}, {QStringLiteral("at"), r.at}});
    for (const Successor &s : f.history)
        history.append(QJsonObject{{QStringLiteral("from"), s.from},
                                   {QStringLiteral("to"), s.to},
                                   {QStringLiteral("made"), s.made},
                                   {QStringLiteral("toPublic"), QString::fromLatin1(s.toPublic)},
                                   {QStringLiteral("grants"), toJson(s.grants)},
                                   {QStringLiteral("signature"), QString::fromLatin1(s.signature.toBase64())}});
    QJsonObject o{{QStringLiteral("format"), QLatin1String(kProjectFormat)},
                                     {QStringLiteral("version"), 1},
                                     {QStringLiteral("set"), f.set},
                                     {QStringLiteral("project"), f.id},
                                     {QStringLiteral("sheet"), sheetNumber(f.recovery)},
                                     {QStringLiteral("made"), f.made},
                                     {QStringLiteral("device"), f.device},
                                     {QStringLiteral("recoveryKey"), f.recovery},
                                     {QStringLiteral("recoveryPublic"), QString::fromLatin1(f.recoveryPublic)},
                                     {QStringLiteral("recoveryLocked"), QString::fromLatin1(f.recoverySecret)},
                                     {QStringLiteral("current"), f.current},
                                     {QStringLiteral("number"), f.number},
                                     {QStringLiteral("removed"), removed},
                                     {QStringLiteral("replaced"), history},
                                     {QStringLiteral("sealedBy"), f.sealedBy},
                                     {QStringLiteral("sealer"), toJson(f.sealer)},
                                     {QStringLiteral("message"), QString::fromLatin1(f.message.toBase64())},
                                     {QStringLiteral("signature"), QString::fromLatin1(f.signature.toBase64())}};
    if (!f.from.writer.isEmpty())
        o.insert(QStringLiteral("changedOver"), QJsonObject{{QStringLiteral("writer"), f.from.writer},
                                                            {QStringLiteral("recoveryKey"), f.from.recovery},
                                                            {QStringLiteral("recoveryPublic"), QString::fromLatin1(f.from.recoveryPublic)},
                                                            {QStringLiteral("signature"), QString::fromLatin1(f.from.signature.toBase64())}});
    return QJsonDocument(o).toJson();
}

ProjectFile projectFileFrom(const QByteArray &bytes)
{
    ProjectFile f;
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String(kProjectFormat))
        return f;
    f.set = o.value(QStringLiteral("set")).toString();
    f.id = o.value(QStringLiteral("project")).toString();
    f.made = o.value(QStringLiteral("made")).toString();
    f.device = oneLine(o.value(QStringLiteral("device")).toString());
    f.recovery = o.value(QStringLiteral("recoveryKey")).toString();
    f.recoveryPublic = o.value(QStringLiteral("recoveryPublic")).toString().toLatin1();
    f.recoverySecret = o.value(QStringLiteral("recoveryLocked")).toString().toLatin1();
    f.current = o.value(QStringLiteral("current")).toString();
    if (const QJsonObject c = o.value(QStringLiteral("changedOver")).toObject(); !c.isEmpty())
        f.from = {c.value(QStringLiteral("writer")).toString(), c.value(QStringLiteral("recoveryKey")).toString(), c.value(QStringLiteral("recoveryPublic")).toString().toLatin1(),
                  QByteArray::fromBase64(c.value(QStringLiteral("signature")).toString().toLatin1())};
    for (const QJsonValue &v : o.value(QStringLiteral("removed")).toArray())
        f.removed << Removed{v.toObject().value(QStringLiteral("fingerprint")).toString(), v.toObject().value(QStringLiteral("name")).toString(),
                             v.toObject().value(QStringLiteral("device")).toString(), v.toObject().value(QStringLiteral("at")).toInt()};
    f.number = o.value(QStringLiteral("number")).toInt();
    for (const QJsonValue &v : o.value(QStringLiteral("replaced")).toArray()) {
        const QJsonObject h = v.toObject();
        f.history << Successor{h.value(QStringLiteral("from")).toString(), h.value(QStringLiteral("to")).toString(), h.value(QStringLiteral("made")).toString(),
                               h.value(QStringLiteral("toPublic")).toString().toLatin1(), grantsOf(h.value(QStringLiteral("grants"))),
                               QByteArray::fromBase64(h.value(QStringLiteral("signature")).toString().toLatin1())};
    }
    f.sealedBy = o.value(QStringLiteral("sealedBy")).toString();
    f.sealer = grantsOf(o.value(QStringLiteral("sealer")));
    f.message = QByteArray::fromBase64(o.value(QStringLiteral("message")).toString().toLatin1());
    f.signature = QByteArray::fromBase64(o.value(QStringLiteral("signature")).toString().toLatin1());
    return f;
}

bool isWhole(const ProjectFile &f, const Trust &trust = {})
{
    return f.isValid() && f.sealer.last().fingerprint == f.sealedBy && !trust.out(f.sealer.last())
        && follow(f.set, f.root(), f.sealer) == Right::Own && signedBy(signedText(f), f.signature, f.sealedBy, f.sealer.last().publicKey);
}

// the recovery key that counts now, for a device that remembers an earlier one ("" when the way from there to here is not signed)
bool leadsTo(const ProjectFile &f, const Root &from, const Trust &trust)
{
    Root at = from;
    for (int step = 0; step <= f.history.size(); ++step) {
        if (at.fingerprint == f.recovery)
            return true;
        const auto it = std::find_if(f.history.begin(), f.history.end(), [&](const Successor &s) { return s.from == at.fingerprint; });
        if (it == f.history.end() || it->grants.isEmpty() || trust.out(it->grants.last())
            || follow(f.set, at, it->grants) != Right::Own
            || !signedBy(successorText(f.set, *it), it->signature, it->grants.last().fingerprint, it->grants.last().publicKey))
            return false;
        at = {it->to, it->toPublic};
    }
    return false;
}

// the project was changed over by somebody who had the writer's key `writer`, and these are its keys still
bool comesFrom(const ProjectFile &f, const QString &writer)
{
    if (writer.isEmpty() || f.from.writer != writer)
        return false;
    QByteArray key;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        key = KeyRing::device().exportPublicKey(writer);
    }
    Trust trust;
    trust.add(f.removed);
    return !key.isEmpty() && signedBy(changedOverText(f.set, f.from), f.from.signature, writer, key) && leadsTo(f, {f.from.recovery, f.from.recoveryPublic}, trust);
}

// ---- the secret part

struct SecretKey {
    QString fingerprint;
    QByteArray key, passphrase; // (armored, locked by the passphrase, which lies beside it: both are encrypted together)
};

struct KeySet {
    QString set, current;
    QList<SecretKey> keys; // oldest first
    ~KeySet()
    {
        for (SecretKey &k : keys) {
            wipe(k.key);
            wipe(k.passphrase);
        }
    }
    int indexOf(const QString &f) const
    {
        for (int i = 0; i < keys.size(); ++i)
            if (keys.at(i).fingerprint == f)
                return i;
        return -1;
    }
};

// encrypted to one key; only the keys from `since` on
QByteArray sealKeys(const KeySet &ks, const QString &since, const QString &fingerprint, const QByteArray &publicKey, QString *error)
{
    QJsonArray keys;
    for (int i = qMax(0, ks.indexOf(since)); i < ks.keys.size(); ++i)
        keys.append(QJsonObject{{QStringLiteral("fingerprint"), ks.keys.at(i).fingerprint},
                                {QStringLiteral("key"), QString::fromLatin1(ks.keys.at(i).key)},
                                {QStringLiteral("passphrase"), QString::fromLatin1(ks.keys.at(i).passphrase)}});
    QByteArray plain = QJsonDocument(QJsonObject{{QStringLiteral("set"), ks.set}, {QStringLiteral("current"), ks.current}, {QStringLiteral("keys"), keys}})
                           .toJson(QJsonDocument::Compact);
    KeyRing ring;
    Error e = ring.importKeys(publicKey).imported.contains(fingerprint) ? Error::None : Error::NotAKey;
    const QByteArray message = e == Error::None ? ring.encrypt(plain, {fingerprint}, &e) : QByteArray();
    wipe(plain);
    if (message.isEmpty() && error)
        *error = errorText(e);
    return message;
}

bool openKeys(const KeyRing &ring, const QByteArray &message, KeySet *ks, Error *error)
{
    QByteArray plain = ring.decrypt(message, error, kFileMax);
    if (plain.isEmpty())
        return false;
    const QJsonObject o = QJsonDocument::fromJson(plain).object();
    wipe(plain);
    ks->set = o.value(QStringLiteral("set")).toString();
    ks->current = o.value(QStringLiteral("current")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("keys")).toArray()) {
        const QJsonObject k = v.toObject();
        ks->keys << SecretKey{k.value(QStringLiteral("fingerprint")).toString(), k.value(QStringLiteral("key")).toString().toLatin1(),
                              k.value(QStringLiteral("passphrase")).toString().toLatin1()};
    }
    if (ks->indexOf(ks->current) < 0) {
        *error = Error::Damaged;
        return false;
    }
    return true;
}

// the keys of a project that were opened in this run of the program
QHash<QString, QSet<QString>> &openSets()
{
    static QHash<QString, QSet<QString>> sets;
    return sets;
}

bool takeKeys(const KeySet &ks, const Root &recovery, QStringList *keyIds, QString *error)
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    KeyRing &ring = KeyRing::device();
    bool added = false;
    for (const SecretKey &k : ks.keys) {
        if (!ring.hasSecret(k.fingerprint)) {
            // (looked at in a ring of its own first: it must be this key and no other)
            KeyRing look;
            if (look.importKeys(k.key).withSecret != QStringList{k.fingerprint} || !ring.importKeys(look.exportSecretKey(k.fingerprint)).withSecret.contains(k.fingerprint)) {
                if (error)
                    *error = errorText(Error::Damaged);
                return false;
            }
            added = true;
        }
        if (!ring.isUnlocked(k.fingerprint))
            if (const Error e = ring.unlock(k.fingerprint, k.passphrase); e != Error::None) {
                if (error)
                    *error = errorText(e);
                return false;
            }
        if (keyIds)
            *keyIds << ring.key(k.fingerprint).encryptionFingerprint.right(16).toUpper();
        openSets()[ks.set].insert(k.fingerprint);
    }
    if (!takePublicKey(recovery.fingerprint, recovery.publicKey, error))
        return false;
    if (added && !ring.save(KeyRing::deviceDir(), error))
        return false;
    return true;
}

// The marker names this recovery key, or one that it took the place of (new words were cut off between the files with the keys and the marker:
// settle() finishes that)
bool fits(const ProjectFile &p, const Recipients &r)
{
    return p.recovery == r.recovery || std::any_of(p.history.begin(), p.history.end(), [&](const Successor &s) { return s.from == r.recovery; });
}

// ---- what this device keeps outside the projects

QString keptFolder() { return KeyRing::deviceDir() + QStringLiteral("/projects"); }

bool isSetId(const QString &set)
{
    static const QRegularExpression form(QStringLiteral("^[0-9a-f]{32}$"));
    return form.match(set).hasMatch();
}

struct Record {
    Kept k;
    QByteArray deviceFile;
    QStringList keyIds;
    Trust removed;
    Root root; // the recovery key that this device goes by
    QString unfinished; // a new project key that this device made, until the project's marker names it (settle())
    QString before; // changed over on another device: the key from before 0.113, until the project's own file has come with the new one (open())
    bool isValid() const { return !k.set.isEmpty() && !root.fingerprint.isEmpty(); }
    Trust trust() const { return removed; }
};

Record recordOf(const QString &set)
{
    Record r;
    if (!isSetId(set))
        return r;
    QFile f(keptFolder() + QLatin1Char('/') + set + QStringLiteral(".json"));
    if (!f.open(QIODevice::ReadOnly))
        return r;
    const QJsonObject o = QJsonDocument::fromJson(f.read(4 * kFileMax)).object();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String(kKeptFormat) || o.value(QStringLiteral("set")).toString() != set)
        return r;
    const auto text = [&](const char *n) { return o.value(QLatin1String(n)).toString(); };
    const auto list = [&](const char *n) {
        QStringList l;
        for (const QJsonValue &v : o.value(QLatin1String(n)).toArray())
            l << v.toString();
        return l;
    };
    r.k.set = set;
    r.k.id = text("project");
    r.k.title = text("title");
    r.k.folder = text("folder");
    r.k.confirmed = text("confirmed");
    r.k.tested = text("tested");
    r.k.oldFolder = text("oldFolder");
    r.k.oldMade = text("oldMade");
    r.k.offList = o.value(QStringLiteral("offList")).toBool();
    r.k.right = rightOf(text("right"));
    r.k.projectFile = text("projectFile").toUtf8();
    r.deviceFile = text("deviceFile").toUtf8();
    const QJsonObject gone = o.value(QStringLiteral("removed")).toObject();
    for (auto it = gone.begin(); it != gone.end(); ++it)
        r.removed.removed.insert(it.key(), it.value().toInt());
    r.keyIds = list("keyIds");
    r.unfinished = text("unfinished");
    r.before = text("before");
    r.root = {text("recoveryKey"), text("recoveryPublic").toLatin1()};
    r.k.recovery = r.root.fingerprint;
    r.k.sheet = sheetNumber(r.root.fingerprint);
    r.k.sheetMade = text("made");
    r.k.sheetDevice = text("device");
    return r;
}

bool keep(const Record &r, QString *error = nullptr)
{
    const auto list = [](const QStringList &l) { return QJsonArray::fromStringList(l); };
    QJsonObject gone;
    for (auto it = r.removed.removed.begin(); it != r.removed.removed.end(); ++it)
        gone.insert(it.key(), it.value());
    const QJsonObject o{{QStringLiteral("format"), QLatin1String(kKeptFormat)},
                        {QStringLiteral("version"), 1},
                        {QStringLiteral("offList"), r.k.offList},
                        {QStringLiteral("set"), r.k.set},
                        {QStringLiteral("project"), r.k.id},
                        {QStringLiteral("title"), r.k.title},
                        {QStringLiteral("folder"), r.k.folder},
                        {QStringLiteral("confirmed"), r.k.confirmed},
                        {QStringLiteral("tested"), r.k.tested},
                        {QStringLiteral("oldFolder"), r.k.oldFolder},
                        {QStringLiteral("oldMade"), r.k.oldMade},
                        {QStringLiteral("right"), rightWord(r.k.right)},
                        {QStringLiteral("made"), r.k.sheetMade},
                        {QStringLiteral("device"), r.k.sheetDevice},
                        {QStringLiteral("recoveryKey"), r.root.fingerprint},
                        {QStringLiteral("recoveryPublic"), QString::fromLatin1(r.root.publicKey)},
                        {QStringLiteral("projectFile"), QString::fromUtf8(r.k.projectFile)},
                        {QStringLiteral("deviceFile"), QString::fromUtf8(r.deviceFile)},
                        {QStringLiteral("removed"), gone},
                        {QStringLiteral("keyIds"), list(r.keyIds)},
                        {QStringLiteral("unfinished"), r.unfinished},
                        {QStringLiteral("before"), r.before}};
    const QString path = keptFolder() + QLatin1Char('/') + r.k.set + QStringLiteral(".json");
    const QByteArray bytes = QJsonDocument(o).toJson();
    QFile there(path);
    if (there.open(QIODevice::ReadOnly) && there.readAll() == bytes)
        return true;
    there.close();
    return writePrivate(path, bytes, error);
}

template<typename F>
void edit(const QString &set, F change)
{
    Record r = recordOf(set);
    if (!r.isValid())
        return;
    change(r);
    keep(r);
}

// ---- reading a project's files

QString copyOf(const QString &rel) { return QStringLiteral("keys/copy/") + rel.mid(5); }

// the project file that counts: the first good one of the two in the folder. `r`: what this device knows (it may know nothing yet)
ProjectFile goodProjectFile(const QString &folder, const Record &r, QByteArray *bytes = nullptr)
{
    for (const QString &rel : {projectFileName(), copyOf(projectFileName())}) {
        const QByteArray b = readPlain(folder + QLatin1Char('/') + rel);
        const ProjectFile f = projectFileFrom(b);
        if (!f.isValid() || (r.isValid() && (f.set != r.k.set || !leadsTo(f, r.root, r.trust()))) || !isWhole(f, r.trust()))
            continue;
        if (bytes)
            *bytes = b;
        return f;
    }
    return {};
}

QList<DeviceFile> deviceFiles(const QString &folder, const QString &rel)
{
    QList<DeviceFile> l;
    for (const QString &name : {rel, copyOf(rel)})
        if (const DeviceFile f = deviceFileOf(readPlain(folder + QLatin1Char('/') + name)); f.isValid() && deviceFileName(f.device().fingerprint) == rel)
            l << f;
    return l;
}

QStringList deviceFileNames(const QString &folder)
{
    QSet<QString> names;
    for (const char *d : {"/keys", "/keys/copy"})
        for (const QString &n : QDir(folder + QLatin1String(d)).entryList({QStringLiteral("device-*.json")}, QDir::Files))
            if (isKeyFile(QStringLiteral("keys/") + n))
                names.insert(QStringLiteral("keys/") + n);
    QStringList l(names.begin(), names.end());
    l.sort();
    return l;
}

// everything that this device needs for a change: its own right, the keys, and the project's files as they are
struct Work {
    QString error;
    ProjectFile project;
    Record record;
    DeviceFile own;
    KeySet keys;
    Right right = Right::None;
    Access access = Access::NoSecretKey;
    bool ok() const { return access == Access::Ready; }
};

// Opens this device's access. `folder` empty: from what the device keeps (the project is not at hand: a backup)
void openAccess(Work &w, const QString &set, const QString &folder, const QString &writer)
{
    w.record = recordOf(set);
    if (!w.record.isValid()) {
        w.error = say(QT_TRANSLATE_NOOP("qb::crypto", "This device has no access to the project."));
        return;
    }
    const DeviceKey me = deviceKey();
    QByteArray bytes;
    w.project = folder.isEmpty() ? ProjectFile() : goodProjectFile(folder, w.record, &bytes);
    if (!w.project.isValid()) { // (damaged, or not from somebody who may: what this device kept is good)
        bytes = w.record.k.projectFile;
        w.project = projectFileFrom(bytes);
    }
    if (me.fingerprint.isEmpty() || !w.project.isValid()) {
        w.error = say(QT_TRANSLATE_NOOP("qb::crypto", "This device has no access to the project."));
        return;
    }
    // the newest access of this device: the one with the key that the project uses now
    Trust trust = w.record.trust();
    trust.add(w.project.removed);
    QList<DeviceFile> files = folder.isEmpty() ? QList<DeviceFile>() : deviceFiles(folder, deviceFileName(me.fingerprint));
    files << deviceFileOf(w.record.deviceFile);
    std::stable_sort(files.begin(), files.end(), [&](const DeviceFile &a, const DeviceFile &b) { return (a.current == writer) > (b.current == writer); });
    for (const DeviceFile &f : std::as_const(files)) {
        if (!f.isValid() || f.device().fingerprint != me.fingerprint)
            continue;
        Right r = rightIn(f, w.project.set, w.project.root(), trust);
        if (r == Right::None) // (a file from before the words were made anew)
            r = rightIn(f, w.record.k.set, w.record.root, w.record.trust());
        if (r == Right::None)
            continue;
        QString why;
        KeyStore::Status store = KeyStore::Status::Ok;
        bool lost = false;
        if (!readyDeviceKey(&why, &store, &lost)) {
            w.access = lost ? Access::NoSecretKey : Access::NeedsDeviceKey;
            w.error = why;
            return;
        }
        Error e = Error::None;
        KeySet ks;
        {
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            if (!openKeys(KeyRing::device(), f.message, &ks, &e) || ks.set != w.project.set) {
                w.error = errorText(e == Error::None ? Error::Damaged : e);
                continue;
            }
        }
        w.own = f;
        w.right = r;
        std::swap(w.keys.set, ks.set);
        std::swap(w.keys.current, ks.current);
        std::swap(w.keys.keys, ks.keys);
        w.record.k.projectFile = bytes;
        w.access = Access::Ready;
        break;
    }
    if (!w.ok() && w.error.isEmpty())
        w.error = say(QT_TRANSLATE_NOOP("qb::crypto", "This device has no access to the project."));
}

// remembers what a project's files say now
bool remember(Work &w, QString *error)
{
    Record &r = w.record;
    Record before = recordOf(r.k.set);
    r.root = w.project.root();
    r.k.id = w.project.id;
    r.k.sheetMade = w.project.made;
    r.k.sheetDevice = w.project.device;
    r.k.right = w.right;
    if (before.isValid() && before.root.fingerprint != r.root.fingerprint)
        r.k.confirmed = r.k.tested = QString(); // (another sheet)
    r.deviceFile = toBytes(w.own);
    r.removed.add(w.project.removed);
    return keep(r, error);
}

// the sealed parts, made anew by this device
bool seal(DeviceFile &f, const KeySet &ks, const QString &recovery, const QString &me, QString *error)
{
    f.set = ks.set;
    f.recovery = recovery;
    f.current = ks.current;
    f.sealedBy = me;
    f.message = sealKeys(ks, f.since, f.device().fingerprint, f.device().publicKey, error);
    if (f.message.isEmpty())
        return false;
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    Error e = Error::None;
    f.signature = KeyRing::device().sign(signedText(f), me, &e);
    if (f.signature.isEmpty() && error)
        *error = errorText(e);
    return !f.signature.isEmpty();
}

bool seal(ProjectFile &f, const KeySet &ks, const QString &me, const QList<Grant> &myGrants, QString *error)
{
    f.current = ks.current;
    f.sealedBy = me;
    f.sealer = myGrants;
    ++f.number;
    f.message = sealKeys(ks, QString(), f.recovery, f.recoveryPublic, error);
    if (f.message.isEmpty())
        return false;
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    Error e = Error::None;
    f.signature = KeyRing::device().sign(signedText(f), me, &e);
    if (f.signature.isEmpty() && error)
        *error = errorText(e);
    return !f.signature.isEmpty();
}

bool sign(Grant &g, const QString &set, const KeyRing &ring, const QString &by, QString *error)
{
    g.by = by;
    Error e = Error::None;
    g.signature = ring.sign(grantText(set, g), by, &e);
    if (g.signature.isEmpty() && error)
        *error = errorText(e);
    return !g.signature.isEmpty();
}

Grant grantFor(const ServerKey &card, Right right, const ProjectFile &project)
{
    Grant g;
    g.device = card.device;
    g.name = oneLine(card.name);
    g.fingerprint = card.fingerprint;
    g.publicKey = card.publicKey;
    g.right = rightWord(right);
    g.made = now();
    g.number = project.number + 1;
    return g;
}

void put(Files &files, const QString &rel, const QByteArray &content)
{
    files.insert(rel, content);
    files.insert(copyOf(rel), content);
}

struct NewRecovery {
    QString fingerprint, words;
    QByteArray publicKey, locked;
    KeyRing ring; // with the key, open to sign
};

bool makeRecovery(NewRecovery &r, const QString &id, QString *error)
{
    r.words = passphrase::generate(6);
    if (r.words.isEmpty()) {
        if (error)
            *error = errorText(Error::Failed);
        return false;
    }
    QByteArray pass = r.words.toUtf8();
    Error e = Error::None;
    // 0.114.0 (a writer in Kleopatra: "what password, I only have six words"): GnuPG's window for the passphrase shows the key's name, and it is the only
    // place in it that can say what is wanted. (Short enough for every library. Its beginning stays: EncryptionPage goes by it, and projectIdIn())
    const QString name = QStringLiteral("Quillbinder recovery key #") + id;
    const QString hint = QStringLiteral(" (") + say(QT_TRANSLATE_NOOP("qb::crypto", "password: the six words, with one space between them")) + QLatin1Char(')');
    r.fingerprint = r.ring.createProgramKey((name + hint).toUtf8().size() < 128 ? name + hint : name, pass, KeyRing::Passphrase::Words, &e);
    if (e == Error::None)
        e = r.ring.unlockToSign(r.fingerprint, pass);
    wipe(pass);
    r.publicKey = r.ring.exportPublicKey(r.fingerprint);
    r.locked = r.ring.exportSecretKey(r.fingerprint);
    if (e != Error::None || r.publicKey.isEmpty() || r.locked.isEmpty()) {
        if (error)
            *error = errorText(e == Error::None ? Error::Failed : e);
        return false;
    }
    return true;
}

bool addKey(KeySet &ks, const QString &id, QString *error)
{
    KeyRing ring;
    SecretKey k;
    k.passphrase = randomPassphrase();
    Error e = Error::None;
    k.fingerprint = ring.createProgramKey(QStringLiteral("Quillbinder project #") + id, k.passphrase, KeyRing::Passphrase::Random, &e);
    k.key = ring.exportSecretKey(k.fingerprint);
    if (k.fingerprint.isEmpty() || k.key.isEmpty()) {
        if (error)
            *error = errorText(e == Error::None ? Error::Failed : e);
        return false;
    }
    ks.current = k.fingerprint;
    ks.keys << k;
    return true;
}

struct OwnCard {
    QString device, name;
    std::function<QByteArray(const QString &)> prove;
    QString provenFor; // (a signature is made once)
    QByteArray proof;
};
OwnCard &card()
{
    static OwnCard c;
    return c;
}

QString &givenKey()
{
    static QString f;
    return f;
}

QString deviceKeyFile(const char *suffix) { return KeyRing::deviceDir() + QStringLiteral("/device-key.") + QLatin1String(suffix); }

} // namespace

// ------------------------------------------------------------------------------------------ names

QString deviceFileName(const QString &fingerprint) { return QStringLiteral("keys/device-") + fingerprint.left(16).toLower() + QStringLiteral(".json"); }

bool isKeyFile(const QString &rel)
{
    static const QRegularExpression form(QStringLiteral("^keys/(?:copy/)?(?:project|device-[0-9a-f]{16})\\.json$"));
    return form.match(rel).hasMatch();
}

QString sheetNumber(const QString &f) { return f.size() < 8 ? QString() : f.left(4) + QLatin1Char('-') + f.mid(4, 4); }

QString rightWord(Right r)
{
    switch (r) {
    case Right::Reader: return QStringLiteral("reader");
    case Right::LetsIn: return QStringLiteral("lets-in");
    case Right::Own: return QStringLiteral("own");
    case Right::Server: return QStringLiteral("server");
    case Right::None: break;
    }
    return QString();
}

bool mayGive(Right who, Right what)
{
    return what != Right::None && (who == Right::Own || (who == Right::LetsIn && what == Right::Reader));
}

bool writeFiles(const QString &folder, const Files &files, QString *error)
{
    if (!QDir(folder).mkpath(QStringLiteral("keys/copy"))) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The folder %1 could not be made.")).arg(QDir::toNativeSeparators(folder + QStringLiteral("/keys/copy")));
        return false;
    }
    // (the second copies first: one of the two is whole at any moment)
    for (const bool copies : {true, false})
        for (auto it = files.begin(); it != files.end(); ++it) {
            if (!isKeyFile(it.key()) || it.key().startsWith(QLatin1String("keys/copy/")) != copies)
                continue;
            const QString path = folder + QLatin1Char('/') + it.key();
            if (it.value().isNull()) {
                if (QFile::exists(path) && !platform::removeFile(path)) { // (Windows: also one that is being read at that moment)
                    if (error)
                        *error = say(QT_TRANSLATE_NOOP("qb::crypto", "%1 could not be removed.")).arg(QDir::toNativeSeparators(path));
                    return false;
                }
            } else if (!safesave::writeFile(path, it.value(), error)) {
                return false;
            }
        }
    savebatch::syncDir(folder + QStringLiteral("/keys/copy"));
    savebatch::syncDir(folder + QStringLiteral("/keys"));
    return true;
}

// ------------------------------------------------------------------------------------------ this device's key

void setOwnCard(const QString &device, const QString &name, const std::function<QByteArray(const QString &)> &prove)
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    card() = OwnCard{device, name, prove, QString(), QByteArray()};
}

ServerKey ownCard()
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    OwnCard &own = card();
    const DeviceKey k = deviceKey();
    if (own.prove && !k.fingerprint.isEmpty() && own.provenFor != k.fingerprint) {
        own.proof = own.prove(k.fingerprint);
        own.provenFor = k.fingerprint;
    }
    ServerKey c;
    c.device = own.device;
    c.name = own.name.isEmpty() ? QSysInfo::machineHostName() : own.name;
    c.proof = own.provenFor == k.fingerprint ? own.proof : QByteArray();
    c.fingerprint = k.fingerprint;
    c.publicKey = k.publicKey;
    return c;
}

void setDeviceKey(const QString &fingerprint)
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    givenKey() = fingerprint;
}

void lockProjects()
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    for (const QSet<QString> &keys : std::as_const(openSets()))
        for (const QString &f : keys)
            KeyRing::device().lock(f);
    openSets().clear();
}

DeviceKey deviceKey()
{
    DeviceKey k;
    if (!available())
        return k;
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    KeyRing &ring = KeyRing::device();
    if (!givenKey().isEmpty()) {
        if (ring.contains(givenKey()))
            k = {givenKey(), ring.exportPublicKey(givenKey())};
        return k;
    }
    const QString f = QJsonDocument::fromJson(readPlain(deviceKeyFile("json"))).object().value(QStringLiteral("fingerprint")).toString();
    if (f.isEmpty())
        return k;
    // (another program window that began earlier can have written its key ring without this key: it has a file of its own)
    if (!ring.hasSecret(f) && !ring.importKeys(readPlain(deviceKeyFile("asc"))).withSecret.contains(f))
        return k;
    k.fingerprint = f;
    k.publicKey = ring.exportPublicKey(f);
    return k;
}

namespace {
thread_local int keyWaits = 0; // this thread makes the device's key ready just now, further up on the stack
struct KeyWait {
    KeyWait() { ++keyWaits; }
    ~KeyWait() { --keyWaits; }
};
QString notNow() { return say(QT_TRANSLATE_NOOP("qb::crypto", "This device's key is being made ready just now. Try again in a moment.")); }
} // namespace

bool deviceKeyBusy() { return keyWaits > 0; }

bool newDeviceKey(QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const KeyWait wait;
    if (!available())
        return fail(errorText(Error::Unavailable));
    QByteArray pass = randomPassphrase();
    KeyRing ring;
    Error e = Error::None;
    const QString f = ring.createProgramKey(QStringLiteral("Quillbinder device key"), pass, KeyRing::Passphrase::Random, &e);
    if (f.isEmpty())
        return fail(errorText(e));
    // the passphrase first, read back: a key without it opens nothing
    QString why;
    QByteArray back;
    KeyStore::Status st = KeyStore::system().write(KeyStore::passphraseEntry(f), pass, &why);
    if (st == KeyStore::Status::Ok)
        st = KeyStore::system().read(KeyStore::passphraseEntry(f), &back, &why);
    const bool kept = st == KeyStore::Status::Ok && back == pass;
    wipe(back);
    if (kept) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        QByteArray secret = ring.exportSecretKey(f);
        const bool written = writePrivate(deviceKeyFile("asc"), secret, &why)
                             && writePrivate(deviceKeyFile("json"), QJsonDocument(QJsonObject{{QStringLiteral("fingerprint"), f}, {QStringLiteral("made"), now()}}).toJson(), &why);
        if (written && KeyRing::device().importKeys(secret).withSecret.contains(f)) {
            KeyRing::device().save(KeyRing::deviceDir());
            KeyRing::device().unlockToSign(f, pass);
            wipe(secret);
            wipe(pass);
            return true;
        }
        wipe(secret);
    }
    wipe(pass);
    return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "This device's key could not be kept: %1"))
                    .arg(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::crypto", "the key store of this device does not answer")) : why));
}

bool readyDeviceKey(QString *error, KeyStore::Status *store, bool *lost)
{
    if (store)
        *store = KeyStore::Status::Ok;
    if (lost)
        *lost = false;
    if (!available()) {
        if (error)
            *error = errorText(Error::Unavailable);
        return false;
    }
    DeviceKey k = deviceKey();
    if (!givenKey().isEmpty()) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (KeyRing::device().isUnlocked(givenKey()))
            return true;
        if (error)
            *error = errorText(Error::Locked);
        return false;
    }
    // (Found with a device that was updated from 0.112: while the first call waited for the key store, a second one came out of the event loop. It
    // waited 20 s for the lock file of the first, which could not go on meanwhile; the program stood still, and all its connections ended.)
    if (deviceKeyBusy()) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (!k.fingerprint.isEmpty() && KeyRing::device().isUnlocked(k.fingerprint))
            return true;
        if (error)
            *error = notNow();
        return false;
    }
    const KeyWait wait;
    if (k.fingerprint.isEmpty()) {
        QDir().mkpath(KeyRing::deviceDir());
        QLockFile turn(deviceKeyFile("lock"));
        turn.setStaleLockTime(0); // (as long as that program runs it is making the key: its key store may wait for the writer's password)
        const bool mine = turn.tryLock(5000); // (another program of this device is making it)
        k = deviceKey();
        if (k.fingerprint.isEmpty() && (mine || turn.error() != QLockFile::LockFailedError))
            return newDeviceKey(error);
        if (k.fingerprint.isEmpty()) {
            if (error)
                *error = notNow();
            return false;
        }
    }
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        Error e = Error::None;
        if (KeyRing::device().isUnlocked(k.fingerprint) && !KeyRing::device().sign("ready", k.fingerprint, &e).isEmpty())
            return true;
    }
    QByteArray pass;
    QString why;
    const KeyStore::Status st = KeyStore::system().read(KeyStore::passphraseEntry(k.fingerprint), &pass, &why);
    if (store)
        *store = st;
    if (st == KeyStore::Status::Ok) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        const Error e = KeyRing::device().unlockToSign(k.fingerprint, pass);
        wipe(pass);
        if (e == Error::None)
            return true;
        if (lost)
            *lost = e == Error::WrongPassphrase;
        why = errorText(e);
    } else if (st == KeyStore::Status::NotFound) {
        if (lost)
            *lost = true;
        why = say(QT_TRANSLATE_NOOP("qb::crypto", "the key store of this device does not have the passphrase of this device's key any more"));
    }
    if (error)
        *error = say(QT_TRANSLATE_NOOP("qb::crypto", "This device's key cannot be used: %1"))
                     .arg(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::crypto", "the key store of this device does not answer")) : why);
    return false;
}

// ------------------------------------------------------------------------------------------ what the files say

const Device *Info::find(const QString &fingerprint) const
{
    for (const Device &d : devices)
        if (d.card.fingerprint == fingerprint)
            return &d;
    return nullptr;
}

const Device *Info::byDevice(const QString &device) const
{
    for (const Device &d : devices)
        if (!device.isEmpty() && d.card.device == device)
            return &d;
    return nullptr;
}

bool hasFiles(const QString &folder)
{
    return QFile::exists(folder + QLatin1Char('/') + projectFileName()) || QFile::exists(folder + QLatin1Char('/') + copyOf(projectFileName()));
}

Info read(const QString &folder)
{
    Info i;
    const QString set = settingsOf(folder).keySet;
    const Record r = recordOf(set);
    const ProjectFile p = goodProjectFile(folder, r);
    if (!p.isValid() || p.set != set) {
        i.why = say(QT_TRANSLATE_NOOP("qb::crypto", "The files with the keys of this project (in its folder \"keys\") are missing or damaged."));
        return i;
    }
    i.ok = true;
    i.set = p.set;
    i.id = p.id;
    i.current = p.current;
    i.recovery = p.recovery;
    i.sheet = sheetNumber(p.recovery);
    i.sheetMade = p.made;
    i.sheetDevice = p.device;
    i.removed = p.removedKeys();
    Trust trust = r.trust();
    trust.add(p.removed);
    const QString me = deviceKey().fingerprint;
    QHash<QString, QString> names;
    for (const QString &rel : deviceFileNames(folder))
        for (const DeviceFile &f : deviceFiles(folder, rel)) {
            const Right right = rightIn(f, p.set, p.root(), trust);
            if (right == Right::None || trust.out(f.device()) || i.removed.contains(f.device().fingerprint))
                continue;
            Device d;
            d.card = f.card();
            d.right = right;
            d.made = f.device().made;
            d.by = f.device().by;
            d.here = d.card.fingerprint == me;
            if (d.here)
                i.here = right;
            names.insert(d.card.fingerprint, d.card.name);
            i.devices << d;
            break;
        }
    for (const Removed &r : p.removed)
        if (!r.device.isEmpty() && !i.byDevice(r.device))
            i.out << r.device;
    for (Device &d : i.devices)
        d.by = names.value(d.by);
    std::stable_sort(i.devices.begin(), i.devices.end(), [](const Device &a, const Device &b) { return a.made < b.made; });
    return i;
}

// ------------------------------------------------------------------------------------------ a new key

Created create(const QString &id, const QString &title) { return createFrom(QString(), id, title); }

Created createFrom(const QString &writer, const QString &id, const QString &title, const QList<QPair<ServerKey, Right>> &others)
{
    Created c;
    if (!readyDeviceKey(&c.error))
        return c;
    const ServerKey me = ownCard();
    KeySet ks;
    ks.set = QUuid::createUuid().toString(QUuid::Id128);
    NewRecovery rec;
    if (!makeRecovery(rec, id, &c.error) || !addKey(ks, id, &c.error))
        return c;
    Work w;
    w.record.k.set = ks.set;
    w.record.k.title = title;
    Grant g = grantFor(me, Right::Own, ProjectFile());
    if (!sign(g, ks.set, rec.ring, rec.fingerprint, &c.error))
        return c;
    w.own.grants = {g};
    w.own.since = ks.current;
    w.own.proof = me.proof;
    ProjectFile &p = w.project;
    p.set = ks.set;
    p.id = id;
    p.recovery = rec.fingerprint;
    p.recoveryPublic = rec.publicKey;
    p.recoverySecret = rec.locked;
    p.made = now();
    p.device = oneLine(me.name);
    if (!writer.isEmpty()) {
        p.from = {writer, p.recovery, p.recoveryPublic, {}};
        std::lock_guard<std::recursive_mutex> l(deviceRingLock());
        Error e = Error::None;
        p.from.signature = KeyRing::device().sign(changedOverText(p.set, p.from), writer, &e);
        if (p.from.signature.isEmpty()) {
            c.error = errorText(e);
            return c;
        }
    }
    if (!seal(w.own, ks, p.recovery, me.fingerprint, &c.error) || !seal(p, ks, me.fingerprint, w.own.grants, &c.error))
        return c;
    for (const auto &[card, right] : others) { // (let in by the project's recovery key, as this device itself)
        KeyRing look;
        if (card.fingerprint == me.fingerprint || look.importKeys(card.publicKey).imported != QStringList{card.fingerprint}) {
            c.error = errorText(Error::NotAKey);
            return c;
        }
        DeviceFile f;
        Grant o = grantFor(card, right, ProjectFile());
        if (!sign(o, ks.set, rec.ring, rec.fingerprint, &c.error))
            return c;
        f.grants = {o};
        f.since = ks.current;
        f.proof = card.proof;
        f.sealer = w.own.grants; // (this device is not in the other one's line)
        if (!seal(f, ks, p.recovery, me.fingerprint, &c.error))
            return c;
        put(c.files, deviceFileName(card.fingerprint), toBytes(f));
    }
    if (!takeKeys(ks, p.root(), &w.record.keyIds, &c.error))
        return c;
    w.right = Right::Own;
    w.record.k.projectFile = toBytes(p);
    if (!remember(w, &c.error))
        return c;
    put(c.files, projectFileName(), w.record.k.projectFile);
    put(c.files, deviceFileName(me.fingerprint), toBytes(w.own));
    c.recipients = Recipients{ks.current, p.recovery, {}};
    c.words = rec.words;
    c.sheet = sheetNumber(p.recovery);
    c.set = ks.set;
    c.ok = true;
    return c;
}

// ------------------------------------------------------------------------------------------ opening

// The project's own file must be encrypted to a key of this project: whoever can write into the folder could put the marker and the keys of
// another project there, and the next save would be readable for all who have access to that one.
static bool belongs(const QString &folder, const QStringList &keyIds)
{
    const QStringList files = QDir(folder).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)}, QDir::Files);
    for (const QString &f : files) {
        const QStringList ids = messageKeyIds(folder + QLatin1Char('/') + f);
        if (!ids.isEmpty() && std::none_of(ids.begin(), ids.end(), [&](const QString &id) { return keyIds.contains(id.toUpper()); }))
            return false;
    }
    return true;
}

// A copy of a shared project that was changed over on another device just now: its marker and its keys are there, and Live Sync has not come to take this
// device's access. The writer's own key from before says that the new ones are right (comesFrom()); only a key whose secret part is here counts.
static void takeChangeOver(const QString &folder, const QString &set)
{
    const QString old = keyBefore(folder);
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (old.isEmpty() || !KeyRing::device().hasSecret(old))
            return;
    }
    const QString title = QFileInfo(folder).completeBaseName();
    const QByteArray project = projectFileOf(folder);
    if (projectFileFrom(project).set == set && acceptChangeOver(old, accessFile(folder, deviceKey().fingerprint), project, title, nullptr))
        setPlace(set, title, folder);
}

Access open(const QString &folder, QString *why)
{
    const ProjectSettings s = settingsOf(folder);
    const auto no = [&](Access a, const QString &text) {
        if (why)
            *why = text;
        return a;
    };
    if (!s.keySet.isEmpty() && !recordOf(s.keySet).isValid())
        takeChangeOver(folder, s.keySet);
    const Record had = recordOf(s.keySet);
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (had.isValid() && had.unfinished.isEmpty() && had.before.isEmpty() && had.root.fingerprint == s.recipients.recovery && openSets().value(s.keySet).contains(s.recipients.writer)
            && KeyRing::device().isUnlocked(s.recipients.writer) && KeyRing::device().contains(s.recipients.recovery) && belongs(folder, had.keyIds))
            return Access::Ready;
    }
    Work w;
    openAccess(w, s.keySet, folder, s.recipients.writer);
    if (!w.ok())
        return no(w.access, w.error);
    if (!fits(w.project, s.recipients) || w.keys.indexOf(s.recipients.writer) < 0) {
        // the project has got a new key since, and this device was not given it
        return no(Access::NoSecretKey, say(QT_TRANSLATE_NOOP("qb::crypto", "This device has access only to earlier versions of the project: its key was changed since, and nobody "
                                                             "let this device in again.")));
    }
    QStringList keyIds;
    QString problem;
    if (!takeKeys(w.keys, w.project.root(), &keyIds, &problem))
        return no(Access::NoSecretKey, problem);
    for (const QString &id : w.record.keyIds)
        if (!keyIds.contains(id))
            keyIds << id;
    w.record.keyIds = keyIds;
    const bool here = belongs(folder, keyIds);
    if (here) {
        w.record.before.clear();
    } else if (s.converting.isEmpty() && s.encryptedProject) {
        // A copy on another device while the project is changed over: its marker has come, and its own file comes a moment later. Until then, and
        // in this one folder alone, that file may have the key from before (every old project has the same one: it would let any of them pass).
        const auto old = [&] {
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            return KeyRing::device().key(w.record.before).encryptionFingerprint.right(16).toUpper();
        };
        if (w.record.before.isEmpty() || QDir::cleanPath(w.record.k.folder) != QDir::cleanPath(folder) || !belongs(folder, {old()}))
            return no(Access::MarkerDamaged, say(QT_TRANSLATE_NOOP("qb::crypto", "The files with the keys in this folder belong to another project.")));
    }
    w.record.k.folder = folder;
    // (a change that this device began and that the project has not got yet: what this device kept of it is needed for settle())
    if (!w.record.unfinished.isEmpty() && w.record.unfinished != s.recipients.writer && QDir::cleanPath(recordOf(s.keySet).k.folder) == QDir::cleanPath(folder))
        return Access::Ready;
    w.record.unfinished.clear();
    remember(w, nullptr);
    return Access::Ready;
}

bool openForKeyIds(const QStringList &keyIds)
{
    if (!available())
        return false;
    for (const Kept &k : kept()) {
        const Record r = recordOf(k.set);
        if (std::none_of(keyIds.begin(), keyIds.end(), [&](const QString &id) { return r.keyIds.contains(id.toUpper()); }))
            continue;
        Work w;
        openAccess(w, k.set, QString(), QString());
        if (w.ok() && takeKeys(w.keys, w.project.root(), nullptr, nullptr))
            return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------ the words

QString normalWords(const QString &typed, QStringList *unknown)
{
    // 0.115.0: words copied out of a PDF can hold one sign for "ff", "fi", or "fl" (and signs that nobody sees): the letters count
    QString plain = typed.normalized(QString::NormalizationForm_KC);
    plain.removeIf([](QChar c) { return c.category() == QChar::Other_Format; });
    const QStringList l = plain.toLower().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (unknown) {
        static const QSet<QString> known(passphrase::words().begin(), passphrase::words().end());
        for (const QString &w : l)
            if (!known.contains(w))
                *unknown << w;
    }
    return l.join(QLatin1Char(' '));
}

bool unlockRecovery(KeyRing &ring, const QByteArray &locked, const QString &words, QString *fingerprint, QString *error)
{
    const ImportReport r = ring.importKeys(locked);
    if (r.withSecret.size() != 1) {
        if (error)
            *error = errorText(r.error == Error::None ? Error::NotAKey : r.error);
        return false;
    }
    if (fingerprint)
        *fingerprint = r.withSecret.first();
    QByteArray pass = normalWords(words).toUtf8();
    const Error e = ring.unlockToSign(r.withSecret.first(), pass);
    wipe(pass);
    if (e != Error::None && error)
        *error = e == Error::WrongPassphrase ? say(QT_TRANSLATE_NOOP("qb::crypto", "These are not the words of this project.")) : errorText(e);
    return e == Error::None;
}

QByteArray lockedKeyIn(const QByteArray &projectFile)
{
    const ProjectFile p = projectFileFrom(projectFile);
    return p.isValid() ? p.recoverySecret : QByteArray();
}

bool addProjectKeys(KeyRing &ring, const QByteArray &projectFile)
{
    const ProjectFile p = projectFileFrom(projectFile);
    KeySet ks;
    Error e = Error::None;
    if (!p.isValid() || !openKeys(ring, p.message, &ks, &e))
        return false;
    bool all = true;
    for (const SecretKey &k : ks.keys)
        all = ring.importKeys(k.key).withSecret.contains(k.fingerprint) && ring.unlock(k.fingerprint, k.passphrase) == Error::None && all;
    return all;
}

QByteArray projectFileOf(const QString &folder)
{
    const Record r = recordOf(settingsOf(folder).keySet);
    QByteArray b;
    if (goodProjectFile(folder, r, &b).isValid())
        return b;
    return r.k.projectFile;
}

bool wordsOpen(const QByteArray &projectFile, const QString &words)
{
    const ProjectFile p = projectFileFrom(projectFile);
    KeyRing ring;
    QString f;
    return p.isValid() && unlockRecovery(ring, p.recoverySecret, words, &f) && f == p.recovery;
}

Opened openWithWords(const QString &folder, const QString &words, const QString &title)
{
    Opened o;
    const ProjectSettings s = settingsOf(folder);
    QList<ProjectFile> files;
    for (const QByteArray &b : {readPlain(folder + QLatin1Char('/') + projectFileName()), readPlain(folder + QLatin1Char('/') + copyOf(projectFileName())),
                                recordOf(s.keySet).k.projectFile})
        if (const ProjectFile p = projectFileFrom(b); p.isValid() && p.set == s.keySet)
            files << p;
    if (files.isEmpty()) {
        o.error = say(QT_TRANSLATE_NOOP("qb::crypto", "The files with the keys of this project (in its folder \"keys\") are missing or damaged. A backup of the project has them, too."));
        return o;
    }
    for (const ProjectFile &p : std::as_const(files)) {
        KeyRing ring;
        QString f;
        // (the words open the recovery key, and only the real one: so everything that it signed is right as well)
        if (!unlockRecovery(ring, p.recoverySecret, words, &f, &o.error) || f != p.recovery) {
            o.wrongWords = true;
            continue;
        }
        o.wrongWords = false;
        ProjectFile real = p;
        real.recoveryPublic = ring.exportPublicKey(f);
        Error e = Error::None;
        KeySet ks;
        if (!isWhole(real) || !openKeys(ring, p.message, &ks, &e) || ks.set != p.set || !fits(p, s.recipients) || ks.indexOf(s.recipients.writer) < 0) {
            o.error = say(QT_TRANSLATE_NOOP("qb::crypto", "The words are right, but the files with the keys of this project were changed by somebody or something else. Restore the project "
                          "from a backup; the same words open it."));
            continue;
        }
        Work w;
        w.record = recordOf(p.set);
        w.record.k.set = p.set;
        if (!title.isEmpty())
            w.record.k.title = title;
        w.record.k.folder = folder;
        w.project = real;
        bool lost = false;
        if (!readyDeviceKey(&o.error, nullptr, &lost) && (!lost || !newDeviceKey(&o.error))) {
            // the key store does not answer: the words open the project all the same, for as long as the program runs
            QString why;
            if (!takeKeys(ks, real.root(), &w.record.keyIds, &why))
                return o;
            if (!w.record.isValid()) {
                w.record.root = real.root();
                w.record.k.right = Right::Own;
                w.record.k.projectFile = toBytes(real);
                keep(w.record);
            }
            o.session = true;
            o.ok = true;
            return o;
        }
        const ServerKey me = ownCard();
        Grant g = grantFor(me, Right::Own, real);
        if (!sign(g, p.set, ring, p.recovery, &o.error))
            return o;
        w.own.grants = {g};
        w.own.since = ks.keys.first().fingerprint;
        w.own.proof = me.proof;
        if (!seal(w.own, ks, p.recovery, me.fingerprint, &o.error) || !takeKeys(ks, real.root(), &w.record.keyIds, &o.error))
            return o;
        w.right = Right::Own;
        w.record.removed.removed.remove(me.fingerprint);
        // it had been taken off, and whoever has the sheet lets it in again
        if (p.removedKeys().contains(me.fingerprint)) {
            w.project.removed.removeIf([&](const Removed &x) { return x.fingerprint == me.fingerprint; });
            if (!seal(w.project, ks, me.fingerprint, w.own.grants, &o.error))
                return o;
            put(o.files, projectFileName(), toBytes(w.project));
        }
        w.record.k.projectFile = toBytes(w.project);
        if (!remember(w, &o.error))
            return o;
        setConfirmed(p.set);
        setTested(p.set);
        put(o.files, deviceFileName(me.fingerprint), toBytes(w.own));
        o.error.clear();
        o.ok = true;
        return o;
    }
    return o;
}

// ------------------------------------------------------------------------------------------ letting in and taking away

static Files letInWith(Work &w, const QString &folder, const ServerKey &card, Right right, QString *error)
{
    Files files;
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return Files();
    };
    if (!mayGive(w.right, right))
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "This device may not let others into the project. Only the devices of the project's owner can, and those that got "
                                          "the permission.")));
    const QString me = deviceKey().fingerprint;
    if (card.fingerprint == me)
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "This device has access already.")));
    KeyRing look;
    if (look.importKeys(card.publicKey).imported != QStringList{card.fingerprint})
        return fail(errorText(Error::NotAKey));
    const Info now = read(folder);
    // taken off before: only one of the owner's devices takes that back
    if (w.project.removedKeys().contains(card.fingerprint)) {
        if (w.right != Right::Own)
            return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "The owner of the project took the access away from this device. Only the owner can give it again.")));
        w.project.removed.removeIf([&](const Removed &x) { return x.fingerprint == card.fingerprint; });
        if (!seal(w.project, w.keys, me, w.own.grants, error))
            return {};
        put(files, projectFileName(), toBytes(w.project));
    }
    DeviceFile f;
    Grant g = grantFor(card, right, w.project);
    {
        std::lock_guard<std::recursive_mutex> l(deviceRingLock());
        if (!sign(g, w.keys.set, KeyRing::device(), me, error))
            return {};
    }
    f.grants = w.own.grants;
    f.grants << g;
    f.proof = card.proof;
    // the writer's own devices get the earlier keys, too, so that old backups open everywhere; others only the one that counts now
    // (one that had access before keeps what it had: its files may still be encrypted to it)
    f.since = right == Right::Own ? w.keys.keys.first().fingerprint : w.keys.current;
    if (const Device *had = now.find(card.fingerprint); had && right != Right::Own)
        for (const DeviceFile &old : deviceFiles(folder, deviceFileName(card.fingerprint)))
            if (w.keys.indexOf(old.since) >= 0) {
                f.since = old.since;
                break;
            }
    if (!seal(f, w.keys, w.project.recovery, me, error))
        return {};
    put(files, deviceFileName(card.fingerprint), toBytes(f));
    // the same device with a new key (its key store was emptied): the old one opens nothing any more
    for (const Device &d : now.devices)
        if (!card.device.isEmpty() && d.card.device == card.device && d.card.fingerprint != card.fingerprint)
            put(files, deviceFileName(d.card.fingerprint), QByteArray());
    return files;
}

static bool openForChange(Work &w, const QString &folder, QString *error)
{
    const ProjectSettings s = settingsOf(folder);
    openAccess(w, s.keySet, folder, s.recipients.writer);
    if (w.ok() && w.keys.current == s.recipients.writer)
        return true;
    if (error)
        *error = w.ok() ? say(QT_TRANSLATE_NOOP("qb::crypto", "This device does not have the project's present key.")) : w.error;
    return false;
}

Files letIn(const QString &folder, const ServerKey &card, Right right, QString *error)
{
    Work w;
    return openForChange(w, folder, error) ? letInWith(w, folder, card, right, error) : Files();
}

Files setRight(const QString &folder, const QString &fingerprint, Right right, QString *error)
{
    const Info i = read(folder);
    const Device *d = i.find(fingerprint);
    if (!d || i.here != Right::Own) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "Only a device of the project's owner can change this."));
        return {};
    }
    return letIn(folder, d->card, right, error);
}

Files renewOwnCard(const QString &folder, QString *error)
{
    const ServerKey me = ownCard();
    const Info i = read(folder);
    const Device *d = i.find(me.fingerprint);
    if (!d || d->right != Right::Own || me.device.isEmpty() || (d->card.device == me.device && d->card.name == oneLine(me.name) && d->card.proof == me.proof))
        return {};
    // (a signature is another one each time: one that is there and names the same device stays)
    if (d->card.device == me.device && d->card.name == oneLine(me.name) && !d->card.proof.isEmpty() && me.proof.isEmpty())
        return {};
    Work w;
    if (!openForChange(w, folder, error))
        return {};
    Grant g = grantFor(me, Right::Own, w.project);
    g.made = d->made;
    {
        std::lock_guard<std::recursive_mutex> l(deviceRingLock());
        if (!sign(g, w.keys.set, KeyRing::device(), me.fingerprint, error))
            return {};
    }
    // (its own line, once more: what this device signed under the entry before goes on counting, it is the same key)
    if (w.own.grants.size() > 1 && w.own.grants.last().by == me.fingerprint)
        w.own.grants.removeLast();
    w.own.grants << g;
    w.own.proof = me.proof;
    Files files;
    if (!seal(w.own, w.keys, w.project.recovery, me.fingerprint, error))
        return {};
    put(files, deviceFileName(me.fingerprint), toBytes(w.own));
    return files;
}

// everybody's access anew, with the project key that counts now
static bool resealAll(Work &w, const QString &folder, const QStringList &without, Files *files, QString *error)
{
    const QString me = deviceKey().fingerprint;
    const Info now = read(folder);
    for (const QString &rel : deviceFileNames(folder))
        put(*files, rel, QByteArray());
    for (const Device &d : now.devices) {
        if (without.contains(d.card.fingerprint) || d.card.fingerprint == me)
            continue;
        DeviceFile f;
        Grant g = grantFor(d.card, d.right, w.project);
        g.made = d.made;
        {
            std::lock_guard<std::recursive_mutex> l(deviceRingLock());
            if (!sign(g, w.keys.set, KeyRing::device(), me, error))
                return false;
        }
        f.grants = w.own.grants;
        f.grants << g;
        f.proof = d.card.proof;
        f.since = w.keys.current;
        for (const DeviceFile &old : deviceFiles(folder, deviceFileName(d.card.fingerprint)))
            if (w.keys.indexOf(old.since) >= 0) {
                f.since = old.since;
                break;
            }
        if (!seal(f, w.keys, w.project.recovery, me, error))
            return false;
        put(*files, deviceFileName(d.card.fingerprint), toBytes(f));
    }
    if (!seal(w.own, w.keys, w.project.recovery, me, error) || !seal(w.project, w.keys, me, w.own.grants, error))
        return false;
    put(*files, deviceFileName(me), toBytes(w.own));
    put(*files, projectFileName(), toBytes(w.project));
    w.record.k.projectFile = toBytes(w.project);
    return true;
}

// (from the project's files alone; a device without access can ask, too)
static ProjectFile unsettled(const QString &folder)
{
    const ProjectSettings s = settingsOf(folder);
    if (s.keySet.isEmpty() || !s.converting.isEmpty())
        return {};
    const Record r = recordOf(s.keySet);
    // this device began it, and not even the files with the keys got into the project
    if (!r.unfinished.isEmpty() && r.unfinished != s.recipients.writer && QDir::cleanPath(r.k.folder) == QDir::cleanPath(folder))
        if (const ProjectFile mine = projectFileFrom(r.k.projectFile); mine.isValid() && mine.current == r.unfinished)
            return mine;
    const ProjectFile p = goodProjectFile(folder, r);
    if (!p.isValid() || p.set != s.keySet || (p.current == s.recipients.writer && p.recovery == s.recipients.recovery))
        return {};
    return p;
}

Files repair(const QString &folder)
{
    Files files;
    const ProjectSettings s = settingsOf(folder);
    const Record r = recordOf(s.keySet);
    if (!r.isValid() || !available())
        return files;
    const auto bad = [&](const QString &rel, const std::function<bool(const QByteArray &)> &good) {
        return !good(readPlain(folder + QLatin1Char('/') + rel)) || !good(readPlain(folder + QLatin1Char('/') + copyOf(rel)));
    };
    // (both of the two are looked at: one that was damaged is made good again from the other one)
    QByteArray bytes;
    const ProjectFile there = goodProjectFile(folder, r, &bytes);
    const ProjectFile mine = projectFileFrom(r.k.projectFile);
    if (!there.isValid())
        bytes = mine.isValid() && mine.recovery == s.recipients.recovery ? r.k.projectFile : QByteArray();
    if (!bytes.isEmpty() && bad(projectFileName(), [&](const QByteArray &b) { return b == bytes; }))
        put(files, projectFileName(), bytes);
    const DeviceFile own = deviceFileOf(r.deviceFile);
    const QString me = deviceKey().fingerprint;
    if (!own.isValid() || own.device().fingerprint != me || own.current != s.recipients.writer || r.removed.out(own.device())
        || (there.isValid() && there.removedKeys().contains(me)))
        return files;
    const QString rel = deviceFileName(me);
    const auto usable = [&](const QByteArray &b) {
        const DeviceFile f = deviceFileOf(b);
        return f.isValid() && f.set == s.keySet && f.device().fingerprint == me && f.current == s.recipients.writer;
    };
    if (bad(rel, usable))
        put(files, rel, r.deviceFile);
    return files;
}

bool isSettled(const QString &folder)
{
    const ProjectFile p = unsettled(folder);
    if (!p.isValid() || p.sealedBy == deviceKey().fingerprint)
        return !p.isValid();
    // another device made them: its marker may still be on the way here (a sync program). It has the same time for it as for a save.
    const QDateTime at = QFileInfo(folder + QLatin1Char('/') + projectFileName()).lastModified();
    return at.isValid() && qAbs(at.secsTo(QDateTime::currentDateTime())) < savebatch::kOtherSaveWait;
}

Changed settle(const QString &folder, QString *error)
{
    Changed c;
    const auto done = [&] {
        if (error)
            *error = c.error;
        return c;
    };
    const ProjectSettings s = settingsOf(folder);
    const ProjectFile there = unsettled(folder);
    if (!there.isValid()) {
        c.recipients = s.recipients;
        c.ok = true;
        return done();
    }
    // The project's key and the one that its files name are not the same. The newer of the two counts: the one that comes later in the list of keys.
    Work a, b;
    openAccess(a, s.keySet, folder, there.current);
    openAccess(b, s.keySet, folder, s.recipients.writer);
    Work &w = a.ok() && (!b.ok() || a.keys.keys.size() >= b.keys.keys.size()) ? a : b;
    if (!w.ok() || w.right != Right::Own) {
        c.error = w.ok() ? say(QT_TRANSLATE_NOOP("qb::crypto", "A change of the project's keys was cut off. A device of the project's owner has to open the project once to finish it.")) : w.error;
        return done();
    }
    const ProjectFile kept = projectFileFrom(w.record.k.projectFile), mine = projectFileFrom(recordOf(s.keySet).k.projectFile);
    w.project = there;
    for (const ProjectFile &p : {kept, mine})
        if (p.isValid() && p.set == s.keySet
            && (p.history.size() > w.project.history.size() || (p.history.size() == w.project.history.size() && w.keys.indexOf(p.current) > w.keys.indexOf(w.project.current))))
            w.project = p;
    w.keys.current = w.keys.keys.last().fingerprint;
    if (!takeKeys(w.keys, w.project.root(), nullptr, &c.error) || !resealAll(w, folder, w.project.removedKeys(), &c.files, &c.error) || !remember(w, &c.error))
        return done();
    c.recipients = Recipients{w.keys.current, w.project.recovery, {}};
    c.ok = true;
    return done();
}

Changed takeAway(const QString &folder, const QStringList &fingerprints, QString *error)
{
    Changed c;
    const auto done = [&] {
        if (error)
            *error = c.error;
        return c;
    };
    Work w;
    if (!openForChange(w, folder, &c.error))
        return done();
    if (w.right != Right::Own || fingerprints.contains(deviceKey().fingerprint)) {
        c.error = w.right == Right::Own ? say(QT_TRANSLATE_NOOP("qb::crypto", "A device cannot take the access away from itself."))
                                        : say(QT_TRANSLATE_NOOP("qb::crypto", "Only a device of the project's owner can take access away."));
        return done();
    }
    const Info now = read(folder);
    for (const QString &f : fingerprints)
        if (!w.project.removedKeys().contains(f)) {
            const Device *d = now.find(f);
            w.project.removed << Removed{f, d ? d->card.name : QString(), d ? d->card.device : QString(), w.project.number + 1};
        }
    if (!addKey(w.keys, w.project.id, &c.error) || !resealAll(w, folder, fingerprints, &c.files, &c.error))
        return done();
    if (!takeKeys(w.keys, w.project.root(), nullptr, &c.error))
        return done();
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        const QString id = KeyRing::device().key(w.keys.current).encryptionFingerprint.right(16).toUpper();
        if (!w.record.keyIds.contains(id))
            w.record.keyIds << id;
    }
    w.record.unfinished = w.keys.current;
    w.record.k.folder = folder;
    if (!remember(w, &c.error)) // (kept here before the project names it: the key cannot get lost)
        return done();
    c.recipients = Recipients{w.keys.current, w.project.recovery, {}};
    c.ok = true;
    return done();
}

Changed newWords(const QString &folder, QString *error)
{
    Changed c;
    const auto done = [&] {
        if (error)
            *error = c.error;
        return c;
    };
    Work w;
    if (!openForChange(w, folder, &c.error))
        return done();
    if (w.right != Right::Own) {
        c.error = say(QT_TRANSLATE_NOOP("qb::crypto", "Only a device of the project's owner can make new recovery words."));
        return done();
    }
    const QString me = deviceKey().fingerprint;
    NewRecovery rec;
    if (!makeRecovery(rec, w.project.id, &c.error))
        return done();
    // the old line of this device signs for the new key, then the new key signs for this device
    Successor s{w.project.recovery, rec.fingerprint, now(), rec.publicKey, w.own.grants, {}};
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        s.signature = KeyRing::device().sign(successorText(w.keys.set, s), me);
    }
    Grant g = w.own.grants.last();
    g.right = rightWord(Right::Own);
    g.number = w.project.number + 1;
    if (s.signature.isEmpty() || !sign(g, w.keys.set, rec.ring, rec.fingerprint, &c.error))
        return done();
    w.project.history << s;
    w.project.recovery = rec.fingerprint;
    w.project.recoveryPublic = rec.publicKey;
    w.project.recoverySecret = rec.locked;
    w.project.made = now();
    w.project.device = oneLine(ownCard().name);
    w.own.grants = {g};
    // (not remembered yet: this device goes by the new words once the project does. The writer may still turn away from the sheet.)
    if (!resealAll(w, folder, {}, &c.files, &c.error) || !takeKeys(w.keys, w.project.root(), nullptr, &c.error))
        return done();
    c.recipients = Recipients{w.keys.current, rec.fingerprint, {}};
    c.words = rec.words;
    c.sheet = sheetNumber(rec.fingerprint);
    c.ok = true;
    return done();
}

bool accept(const QByteArray &deviceFile, const QByteArray &projectFile, const QString &granter, const QString &title, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const DeviceFile f = deviceFileOf(deviceFile);
    const ProjectFile p = projectFileFrom(projectFile);
    if (!isWhole(p) || !f.isValid() || (!granter.isEmpty() && f.sealedBy != granter) || f.device().fingerprint != deviceKey().fingerprint)
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "The answer is not the access for this device.")));
    Work w;
    w.record = recordOf(p.set);
    if (granter.isEmpty() ? !w.record.isValid() || !leadsTo(p, w.record.root, w.record.trust()) : w.record.isValid() && !leadsTo(p, w.record.root, w.record.trust()))
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "This device knows the project with other keys.")));
    Trust trust = w.record.trust();
    trust.add(p.removed);
    w.right = trust.out(f.device()) ? Right::None : rightIn(f, p.set, p.root(), trust);
    if (w.right == Right::None)
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "The access was not given by somebody who may give it.")));
    if (!readyDeviceKey(error))
        return false;
    KeySet ks;
    Error e = Error::None;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (!openKeys(KeyRing::device(), f.message, &ks, &e) || ks.set != p.set)
            return fail(errorText(e == Error::None ? Error::Damaged : e));
    }
    w.project = p;
    w.own = f;
    w.record.k.set = p.set;
    w.record.k.projectFile = projectFile;
    if (!title.isEmpty())
        w.record.k.title = title;
    w.record.removed.removed.remove(f.device().fingerprint);
    QStringList ids;
    if (!takeKeys(ks, p.root(), &ids, error))
        return false;
    for (const QString &id : std::as_const(ids))
        if (!w.record.keyIds.contains(id))
            w.record.keyIds << id;
    return remember(w, error);
}

QString sealerOf(const QByteArray &deviceFile)
{
    const DeviceFile f = deviceFileOf(deviceFile);
    return f.isValid() ? f.sealedBy : QString();
}

QByteArray accessFile(const QString &folder, const QString &fingerprint)
{
    const QString set = settingsOf(folder).keySet;
    const Record r = recordOf(set);
    const ProjectFile p = goodProjectFile(folder, r);
    if (!p.isValid() || p.set != set || p.removedKeys().contains(fingerprint))
        return {};
    Trust trust = r.trust();
    trust.add(p.removed);
    const QString rel = deviceFileName(fingerprint);
    for (const QString &name : {rel, copyOf(rel)}) {
        const QByteArray b = readPlain(folder + QLatin1Char('/') + name);
        if (const DeviceFile f = deviceFileOf(b); f.isValid() && f.device().fingerprint == fingerprint && rightIn(f, p.set, p.root(), trust) != Right::None && !trust.out(f.device()))
            return b;
    }
    return {};
}

bool hasAccess(const QString &set)
{
    const Record r = recordOf(set);
    if (!r.isValid() || r.k.right == Right::None)
        return false;
    const DeviceFile f = deviceFileOf(r.deviceFile);
    return f.isValid() && f.device().fingerprint == deviceKey().fingerprint;
}

Put mayPut(const QString &folder, const Files &files, const Recipients *marker, const QString &sender, QString *fingerprint, Right *right)
{
    const ProjectSettings s = settingsOf(folder);
    const ProjectFile now = goodProjectFile(folder, recordOf(s.keySet));
    if (!now.isValid() || now.set != s.keySet || !s.converting.isEmpty() || files.isEmpty())
        return Put::No;
    // both copies of a file are the same, and each file is what its name says
    ProjectFile next;
    QList<DeviceFile> access;
    QStringList gone;
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (!isKeyFile(it.key()))
            return Put::No;
        if (it.key().startsWith(QLatin1String("keys/copy/")))
            continue;
        const auto twin = files.constFind(copyOf(it.key()));
        if (twin == files.constEnd() || twin.value() != it.value() || twin.value().isNull() != it.value().isNull())
            return Put::No;
        if (it.key() == projectFileName()) {
            next = projectFileFrom(it.value());
            if (!next.isValid())
                return Put::No;
        } else if (it.value().isNull()) {
            gone << it.key();
        } else {
            const DeviceFile f = deviceFileOf(it.value());
            if (!f.isValid() || deviceFileName(f.device().fingerprint) != it.key())
                return Put::No;
            access << f;
        }
    }
    for (auto it = files.begin(); it != files.end(); ++it)
        if (it.key().startsWith(QLatin1String("keys/copy/")) && !files.contains(QStringLiteral("keys/") + it.key().mid(10)))
            return Put::No;
    Trust trust = recordOf(s.keySet).trust();
    trust.add(now.removed);
    const Info info = read(folder);
    if (next.isValid()) {
        // the project's own file: from the device that sends it, one of the writer's own, or one on which the words were just typed. (So nobody can send
        // an earlier one that was right once.)
        if (next.set != now.set || next.number <= now.number || !isWhole(next, trust) || !leadsTo(next, now.root(), trust))
            return Put::No;
        const Device *by = info.find(sender);
        const bool words = std::any_of(access.begin(), access.end(), [&](const DeviceFile &f) { return f.device().fingerprint == sender && f.grants.size() == 1; });
        if (next.sealedBy != sender || (!words && (!by || by->right != Right::Own)))
            return Put::No;
    } else if (access.size() != 1) {
        return Put::No;
    }
    const ProjectFile &p = next.isValid() ? next : now;
    trust.add(p.removed);
    for (const DeviceFile &f : std::as_const(access)) {
        const Right r = rightIn(f, p.set, p.root(), trust);
        if (r == Right::None || trust.out(f.device()) || f.current != p.current || p.removedKeys().contains(f.device().fingerprint))
            return Put::No;
        if (access.size() == 1) {
            if (fingerprint)
                *fingerprint = f.device().fingerprint;
            if (right)
                *right = r;
        }
    }
    const bool sameKeys = p.current == now.current && p.recovery == now.recovery;
    for (const QString &rel : std::as_const(gone)) {
        // a file goes when its device was taken off, or when the same device has got a new one
        const Device *d = nullptr;
        for (const Device &x : info.devices)
            if (deviceFileName(x.card.fingerprint) == rel)
                d = &x;
        if (d && !next.removedKeys().contains(d->card.fingerprint)
            && std::none_of(access.begin(), access.end(), [&](const DeviceFile &f) { return !d->card.device.isEmpty() && f.device().device == d->card.device; }))
            return Put::No;
    }
    if (marker ? marker->writer != p.current || marker->recovery != p.recovery || !marker->servers.isEmpty() : !sameKeys)
        return Put::No;
    // (with a new key, everybody who stays has to get it)
    if (!sameKeys)
        for (const Device &d : info.devices)
            if (!p.removedKeys().contains(d.card.fingerprint) && std::none_of(access.begin(), access.end(), [&](const DeviceFile &f) { return f.device().fingerprint == d.card.fingerprint; }))
                return Put::No;
    return sameKeys && access.size() == 1 ? Put::Access : Put::Keys;
}

// ------------------------------------------------------------------------------------------ what this device keeps

Kept keptOf(const QString &set) { return recordOf(set).k; }

bool mayChangeOver(const QString &folder, const Files &files, const Recipients &marker, const QString &set, const QString &sender)
{
    const ProjectSettings s = settingsOf(folder);
    if (!s.encryptedProject || !s.keySet.isEmpty() || !s.converting.isEmpty() || s.unreadable)
        return false;
    const ProjectFile p = projectFileFrom(files.value(projectFileName()));
    if (!isWhole(p) || p.set != set || p.sealedBy != sender || p.sealer.size() != 1 || p.number != 1 || !p.removed.isEmpty() || !p.history.isEmpty()
        || marker.writer != p.current || marker.recovery != p.recovery || !marker.servers.isEmpty() || !comesFrom(p, s.recipients.writer))
        return false;
    bool his = false;
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (!isKeyFile(it.key()))
            return false;
        const bool copy = it.key().startsWith(QLatin1String("keys/copy/"));
        const auto twin = files.constFind(copy ? QStringLiteral("keys/") + it.key().mid(10) : copyOf(it.key()));
        if (twin == files.constEnd() || twin.value() != it.value() || it.value().isEmpty())
            return false;
        if (copy || it.key() == projectFileName())
            continue;
        const DeviceFile f = deviceFileOf(it.value());
        if (!f.isValid() || deviceFileName(f.device().fingerprint) != it.key() || f.grants.size() != 1 || f.current != p.current || f.sealedBy != sender
            || rightIn(f, p.set, p.root()) == Right::None)
            return false;
        his = his || f.device().fingerprint == sender;
    }
    return his;
}

QString keyBeforeFile(const QString &folder) { return folder + QStringLiteral("/livesync-local/key-before.json"); }

QString keyBefore(const QString &folder)
{
    if (folder.isEmpty())
        return QString();
    if (const ProjectSettings now = settingsOf(folder); now.encryptedProject && now.keySet.isEmpty())
        return now.recipients.writer;
    QByteArray b;
    if (!QFileInfo::exists(keyBeforeFile(folder)) || !vault::readFile(keyBeforeFile(folder), &b))
        return QString();
    return QJsonDocument::fromJson(b).object().value(QStringLiteral("writer")).toString();
}

bool acceptChangeOver(const QString &writer, const QByteArray &deviceFile, const QByteArray &projectFile, const QString &title, QString *error)
{
    const ProjectFile p = projectFileFrom(projectFile);
    if (hasAccess(p.set))
        return true;
    if (!isWhole(p) || !comesFrom(p, writer)) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The answer is not the access for this device."));
        return false;
    }
    if (!accept(deviceFile, projectFile, sealerOf(deviceFile), title, error))
        return false;
    edit(p.set, [&](Record &r) { r.before = writer; });
    return true;
}

QList<Kept> kept()
{
    QList<Kept> l;
    for (const QString &n : QDir(keptFolder()).entryList({QStringLiteral("*.json")}, QDir::Files))
        if (const Record r = recordOf(n.chopped(5)); r.isValid())
            l << r.k;
    std::sort(l.begin(), l.end(), [](const Kept &a, const Kept &b) { return a.title.localeAwareCompare(b.title) < 0; });
    return l;
}

void setConfirmed(const QString &set) { edit(set, [](Record &r) { r.k.confirmed = now(); }); }
void setTested(const QString &set) { edit(set, [](Record &r) { r.k.tested = now(); }); }
void setOldVersion(const QString &set, const QString &folder)
{
    edit(set, [&](Record &r) {
        r.k.oldFolder = folder;
        r.k.oldMade = folder.isEmpty() ? QString() : now();
    });
}

void setPlace(const QString &set, const QString &title, const QString &folder)
{
    const Kept k = keptOf(set);
    if (!k.set.isEmpty() && (k.title != title || k.folder != folder))
        edit(set, [&](Record &r) {
            r.k.title = title;
            r.k.folder = folder;
        });
}

void setOffList(const QString &set, bool off)
{
    if (const Kept k = keptOf(set); !k.set.isEmpty() && k.offList != off)
        edit(set, [&](Record &r) { r.k.offList = off; });
}

void forget(const QString &set)
{
    if (isSetId(set))
        QFile::remove(keptFolder() + QLatin1Char('/') + set + QStringLiteral(".json"));
}

// ------------------------------------------------------------------------------------------ for a backup

QByteArray lockedRecoveryKey(const QString &folder) { return projectFileFrom(projectFileOf(folder)).recoverySecret; }

QString gpgCommands(const QString &system)
{
    // (the suite v0113d runs the ones for Linux, and those for Windows where there is a PowerShell)
    if (system == QLatin1String("windows"))
        return QStringLiteral("$from = \"C:\\Path\\My Novel.quillbinder\"\n"
                              "$to = \"C:\\Path\\My Novel decrypted\"\n"
                              "$from = (Get-Item -LiteralPath $from).FullName.TrimEnd(\"\\/\")\n"
                              "$key = Join-Path $from \"keys\\project.json\"\n"
                              "if (Test-Path -LiteralPath $key) {\n"
                              "  (Get-Content -LiteralPath $key -Raw | ConvertFrom-Json).recoveryLocked | gpg --import\n"
                              "}\n"
                              "Get-ChildItem -LiteralPath $from -Recurse -File | ForEach-Object {\n"
                              "  $name = $_.FullName.Substring($from.Length + 1)\n"
                              "  if ($name -notmatch \"^keys[\\\\/]\" -and $name -ne \"encryption.json\") {\n"
                              "    $file = Join-Path $to $name\n"
                              "    New-Item -ItemType Directory -Force -Path (Split-Path $file) | Out-Null\n"
                              "    gpg --quiet --output $file --decrypt $_.FullName\n"
                              "  }\n"
                              "}\n");
    if (system == QLatin1String("linux"))
        return QStringLiteral("from=\"$HOME/My Novel.quillbinder\"\n"
                              "to=\"$HOME/My Novel decrypted\"\n"
                              "from=\"${from%/}\"\n"
                              "if [ -f \"$from/keys/project.json\" ]; then\n"
                              "  grep -o '\"recoveryLocked\": *\"[^\"]*\"' \"$from/keys/project.json\" | cut -d '\"' -f 4 |\n"
                              "    sed 's/\\\\r\\\\n/\\n/g' | gpg --import\n"
                              "fi\n"
                              "find \"$from\" -type f ! -path \"$from/keys/*\" ! -name encryption.json |\n"
                              "while IFS= read -r file; do\n"
                              "  mkdir -p \"$to/$(dirname \"${file#\"$from\"/}\")\"\n"
                              "  gpg --quiet --output \"$to/${file#\"$from\"/}\" --decrypt \"$file\" < /dev/null\n"
                              "done\n");
    return QString();
}

QString backupReadme(const QString &id, const QString &sheet, const QString &locked, const QString &fontsFolder)
{
    QStringList p;
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "A BACKUP OF AN ENCRYPTED QUILLBINDER PROJECT"));
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "Project: #%1\nRecovery sheet: %2")).arg(id, sheet);
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "With Quillbinder: choose File > Back Up > Restore From Backup..., press Another Backup File... if a list comes up, and choose this ZIP file. On a device that has access to the project it opens by itself. On "
                               "any other device Quillbinder asks for the six words of the recovery sheet with the number above."));
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "Without Quillbinder, with GnuPG (Windows: Gpg4win and Kleopatra; Linux: the gpg command): unpack this ZIP file first."));
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "THE PASSWORD IS THE SIX WORDS. When a window asks for a password or a passphrase, type the six words of the recovery sheet: all of them in one line, in small letters, "
                               "with one space between them, like this:\n\n   word word word word word word"));
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "1. gpg --import %1\n   (Here it asks for the password: the six words.)\n"
                               "2. gpg --output backup.zip --decrypt %2\n3. Unpack backup.zip. It holds the project's folder.\n\n"
                               "In Kleopatra, File > Import... takes the place of 1, and File > Decrypt/Verify... that of 2.")).arg(recoveryKeyName(), locked);
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "4. The files in this folder are encrypted themselves, each on its own and with the same key. The commands below decrypt all of them into a new folder: change the two folders at their beginning, "
                               "then paste them all at once, on Windows into the window PowerShell, on Linux into a terminal. The texts are in the folder \"content\" then; contents-by-title.txt says which one is which."));
    if (!fontsFolder.isEmpty()) // 0.114.0 (core/BackupFonts.h)
        p << say(QT_TRANSLATE_NOOP("qb::crypto", "The fonts of the project are not in this backup: they lie beside it, in the folder \"%1\", encrypted with the same key. The texts are whole without them. Quillbinder puts them back by itself.")).arg(fontsFolder);
    p << say(QT_TRANSLATE_NOOP("qb::crypto", "The file %1 opens nothing without the words. Nobody can open this backup without the words or a device that has access: there is no other "
                               "way in.")).arg(recoveryKeyName());
    for (const auto &[name, system] : {std::pair<QString, QString>{QStringLiteral("Windows"), QStringLiteral("windows")}, {QStringLiteral("Linux"), QStringLiteral("linux")}})
        p << name + QStringLiteral(":\n\n") + gpgCommands(system).trimmed();
    return p.join(QStringLiteral("\n\n")) + QLatin1Char('\n');
}

} // namespace projectkeys
} // namespace crypto
} // namespace qb
