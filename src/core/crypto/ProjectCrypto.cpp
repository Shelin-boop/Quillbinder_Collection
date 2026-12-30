// The encrypted project and the encrypted backups (0.99.0, item 113, part 2): see ProjectCrypto.h.
#include "core/crypto/ProjectCrypto.h"

#include "core/PathSafety.h"
#include "core/Platform.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/SyncSafety.h"
#include "core/TestSwitches.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"

#include "AppInfo.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QThread>

#include <algorithm>

namespace qb {
namespace crypto {

namespace {
QString say(const char *text) { return QCoreApplication::translate("qb::crypto", text); }

const char *kFormat = "quillbinder-encryption";
const QLatin1String kConvertSuffix(".qbconvert");
constexpr qint64 kMarkerMax = 256 * 1024; // (0.112.0: it can carry some public keys)

bool isFingerprint(const QString &f)
{
    static const QRegularExpression hex(QStringLiteral("^[0-9A-F]{40}$"));
    return hex.match(f).hasMatch();
}

bool writeMarker(const QString &folder, const ProjectSettings &s, QString *error)
{
    QString why;
    if (!safesave::writeFile(markerPath(folder), markerContent(s), &why)) {
        if (error)
            *error = why;
        return false;
    }
    savebatch::syncDir(folder);
    return true;
}

// no switch on: the marker goes
bool removeMarker(const QString &folder, QString *error)
{
    const QString m = markerPath(folder);
    if (QFile::exists(m) && !QFile::remove(m)) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "%1 could not be removed.")).arg(QDir::toNativeSeparators(m));
        return false;
    }
    savebatch::syncDir(folder);
    return true;
}

bool publicKeysHere(const Recipients &r, QString *error)
{
    if (!r.isComplete()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The project needs the writer's key and the recovery key."));
        return false;
    }
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    for (const QString &f : r.owners()) {
        if (!KeyRing::device().contains(f)) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The key %1 is not in Quillbinder's key ring.")).arg(groupedFingerprint(f));
            return false;
        }
    }
    return true;
}

// every file of the folder that the conversion handles: all but the plain ones; leftovers of a conversion cut off go
QStringList filesToConvert(const QString &folder)
{
    const QString root = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    QStringList out;
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString rel = path.mid(root.size() + 1);
        if (vault::isPlainName(rel))
            continue;
        const QString name = it.fileName();
        if (name.endsWith(kConvertSuffix) || name.contains(kConvertSuffix + QLatin1Char('.'))) {
            QFile::remove(path); // never project data: what a conversion cut off left
            continue;
        }
        out << path;
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool headSealed(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    return vault::isSealedData(f.read(64));
}

// one file into its new form: written whole beside it, synced (QSaveFile in the layer), renamed over it in one step
Error convertOne(const QString &path, bool toEncrypted, const QStringList &recipients)
{
    const QString tmp = path + kConvertSuffix;
    Error e;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        e = toEncrypted ? KeyRing::device().encryptFile(path, tmp, recipients) : KeyRing::device().decryptFile(path, tmp);
    }
    if (e != Error::None) {
        QFile::remove(tmp);
        return e;
    }
    QFile::setPermissions(tmp, QFile::permissions(path));
    if (!savebatch::replace(tmp, path)) {
        QFile::remove(tmp);
        return Error::Io;
    }
    return Error::None;
}

// 0.113.0: one encrypted file, encrypted to other keys. What is written is decrypted again and compared before it takes the place of the old one.
constexpr qint64 kInMemory = 16 * 1024 * 1024;
Error renewOne(const QString &path, const QStringList &recipients)
{
    const QString tmp = path + kConvertSuffix;
    Error e = Error::None;
    KeyRing &ring = KeyRing::device();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return Error::Io;
    if (f.size() <= kInMemory) {
        const QByteArray sealed = f.readAll();
        f.close();
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        QByteArray plain = ring.decrypt(sealed, &e);
        if (e != Error::None)
            return e;
        const QByteArray fresh = ring.encrypt(plain, recipients, &e);
        if (e == Error::None) {
            QSaveFile out(tmp);
            if (!out.open(QIODevice::WriteOnly) || out.write(fresh) != fresh.size() || !safesave::commit(out))
                e = Error::Io;
        }
        if (e == Error::None) {
            QFile again(tmp);
            Error back = Error::None;
            if (!again.open(QIODevice::ReadOnly) || ring.decrypt(again.readAll(), &back) != plain || back != Error::None)
                e = Error::Damaged;
        }
        wipe(plain);
    } else {
        f.close();
        const QString between = path + kConvertSuffix + QStringLiteral(".plain"); // (readable for this program alone: Veil.h)
        QByteArray hash;
        {
            veil::File plain(between);
            if (!plain.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return Error::Io;
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            e = ring.decryptTo(path, plain);
        }
        if (e == Error::None) {
            veil::File plain(between);
            QCryptographicHash h(QCryptographicHash::Sha256);
            if (!plain.open(QIODevice::ReadOnly) || !h.addData(&plain) || !plain.seek(0))
                e = Error::Io;
            hash = h.result();
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            if (e == Error::None)
                e = ring.encryptFrom(plain, tmp, recipients);
            Error back = Error::None;
            if (e == Error::None && (ring.decryptFileSha256(tmp, &back) != hash || back != Error::None))
                e = Error::Damaged;
        }
        veil::remove(between);
        QFile::remove(between);
    }
    if (e == Error::None) {
        QFile::setPermissions(tmp, QFile::permissions(path));
        if (!savebatch::replace(tmp, path))
            e = Error::Io;
    }
    if (e != Error::None)
        QFile::remove(tmp);
    return e;
}

// the key ids that a file encrypted to these keys names
QSet<QString> idsOf(const QStringList &recipients)
{
    QSet<QString> ids;
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    for (const QString &f : recipients)
        ids.insert(KeyRing::device().key(f).encryptionFingerprint.right(16).toUpper());
    return ids;
}

// The conversion itself, in the direction the marker names (written by the caller). `renew`: encrypted files get other keys
bool runConversion(const QString &folder, bool toEncrypted, const QStringList &recipients, const Progress &progress,
                   QString *error, bool renew = false)
{
    const QSet<QString> ids = renew ? idsOf(recipients) : QSet<QString>();
    const QStringList files = filesToConvert(folder);
    const int total = int(files.size());
    int done = 0, converted = 0;
    QStringList failed;
    QSet<QString> dirs;
    // the tests' switch: the conversion stops after this many files as if the program were killed (nothing more is done)
    bool stopOk = false;
    const int stopAfter = QB_TEST_ENV("QB_TEST_CONVERT_STOP").toInt(&stopOk);
    for (const QString &f : files) {
        if (progress && !progress(done, total)) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The conversion was stopped after %1 of %2 files; the next opening of the project finishes it."))
                             .arg(done)
                             .arg(total);
            return false;
        }
        bool again = false;
        if (renew && headSealed(f)) {
            const QStringList has = messageKeyIds(f);
            again = QSet<QString>(has.begin(), has.end()) != ids;
        }
        if (again || headSealed(f) != toEncrypted) {
            if (stopOk && converted >= stopAfter) {
                if (error)
                    *error = QStringLiteral("stopped by QB_TEST_CONVERT_STOP after %1 files").arg(converted);
                return false;
            }
            const Error e = again ? renewOne(f, recipients) : convertOne(f, toEncrypted, recipients);
            if (e != Error::None)
                failed << QStringLiteral("%1: %2").arg(QDir(folder).relativeFilePath(f), errorText(e));
            else
                ++converted;
            dirs.insert(QFileInfo(f).absolutePath());
        }
        ++done;
    }
    if (progress)
        progress(total, total);
    for (const QString &d : std::as_const(dirs))
        savebatch::syncDir(d);
    if (!failed.isEmpty()) {
        if (error) {
            QStringList named = failed.mid(0, 10);
            if (failed.size() > 10)
                named << say(QT_TRANSLATE_NOOP("qb::crypto", "and %1 more")).arg(failed.size() - 10);
            *error = (toEncrypted ? say(QT_TRANSLATE_NOOP("qb::crypto", "%1 of %2 files could not be encrypted; the project opens as it is and the next opening "
                                        "tries again:\n%3"))
                                  : say(QT_TRANSLATE_NOOP("qb::crypto", "%1 of %2 files could not be decrypted; the project opens as it is and the next opening "
                                        "tries again:\n%3")))
                         .arg(failed.size())
                         .arg(total)
                         .arg(named.join(QLatin1Char('\n')));
        }
        return false;
    }
    return true;
}

bool journalWaiting(const QString &folder, QString *error)
{
    if (QFile::exists(QDir(folder).filePath(QStringLiteral("settings/journal.json")))) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "A save of another computer is still arriving in the project folder (settings/journal.json). Open the "
                         "project once, or try again in a few minutes."));
        return true;
    }
    return false;
}

QSet<QString> &keyStoreTried()
{
    static QSet<QString> tried;
    return tried;
}

ImportKeysHandler &importHandler()
{
    static ImportKeysHandler h;
    return h;
}
} // namespace

bool Recipients::isComplete() const { return isFingerprint(writer) && isFingerprint(recovery) && writer != recovery; }

QStringList Recipients::list() const
{
    QStringList l = owners();
    if (!servers.isEmpty() && available()) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        for (const ServerKey &s : servers)
            if (!l.contains(s.fingerprint) && KeyRing::device().contains(s.fingerprint))
                l << s.fingerprint;
    }
    return l;
}

QStringList backupRecipients(const Recipients &r)
{
    QStringList l = r.owners();
    if (!r.servers.isEmpty() && available()) {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        for (const ServerKey &s : r.servers)
            if (!l.contains(s.fingerprint) && (KeyRing::device().hasSecret(s.fingerprint) || (s.reader && KeyRing::device().contains(s.fingerprint))))
                l << s.fingerprint;
    }
    return l;
}

QByteArray markerContent(const ProjectSettings &s)
{
    QJsonObject o;
    o.insert(QStringLiteral("format"), QLatin1String(kFormat));
    o.insert(QStringLiteral("version"), s.keySet.isEmpty() ? 1 : 2);
    if (!s.keySet.isEmpty())
        o.insert(QStringLiteral("projectKeys"), s.keySet);
    o.insert(QStringLiteral("encryptedProject"), s.encryptedProject);
    o.insert(QStringLiteral("encryptedBackups"), s.encryptedBackups || s.encryptedProject);
    o.insert(QStringLiteral("writerKey"), s.recipients.writer);
    o.insert(QStringLiteral("recoveryKey"), s.recipients.recovery);
    if (!s.converting.isEmpty()) {
        o.insert(QStringLiteral("converting"), s.converting);
        o.insert(QStringLiteral("convertingDevice"), s.convertingDevice);
        o.insert(QStringLiteral("convertingSince"), s.convertingSince);
        if (s.converting == QLatin1String("renew")) {
            o.insert(QStringLiteral("writerKeyBefore"), s.before.writer);
            o.insert(QStringLiteral("recoveryKeyBefore"), s.before.recovery);
        }
    }
    // 0.112.0: the servers, and for them the public keys of the other two (a server encrypts to all of them)
    if (s.encryptedProject && !s.recipients.servers.isEmpty()) {
        QJsonArray servers;
        for (const ServerKey &k : s.recipients.servers) {
            QJsonObject e{{QStringLiteral("device"), k.device},
                          {QStringLiteral("name"), k.name},
                          {QStringLiteral("fingerprint"), k.fingerprint},
                          {QStringLiteral("publicKey"), QString::fromLatin1(k.publicKey)},
                          {QStringLiteral("proof"), QString::fromLatin1(k.proof.toBase64())}};
            if (k.reader)
                e.insert(QStringLiteral("reader"), true);
            servers.append(e);
        }
        o.insert(QStringLiteral("servers"), servers);
        QJsonObject keys;
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        for (const QString &f : s.recipients.owners())
            if (const QByteArray key = KeyRing::device().exportPublicKey(f); !key.isEmpty())
                keys.insert(f, QString::fromLatin1(key));
        o.insert(QStringLiteral("publicKeys"), keys);
    }
    return QJsonDocument(o).toJson();
}

QHash<QString, QByteArray> ownersKeys(const QString &projectFolder)
{
    QHash<QString, QByteArray> out;
    QFile f(markerPath(projectFolder));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QJsonObject keys = QJsonDocument::fromJson(f.read(kMarkerMax)).object().value(QStringLiteral("publicKeys")).toObject();
    for (auto it = keys.begin(); it != keys.end(); ++it)
        if (isFingerprint(it.key().toUpper()))
            out.insert(it.key().toUpper(), it.value().toString().toLatin1());
    return out;
}

bool takePublicKey(const QString &fingerprint, const QByteArray &publicKey, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!available())
        return fail(errorText(Error::Unavailable));
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    KeyRing &ring = KeyRing::device();
    if (ring.contains(fingerprint))
        return true;
    // (looked at in a ring of its own first: the data may hold other keys, or a secret one)
    KeyRing look;
    const ImportReport r = look.importKeys(publicKey);
    if (r.error != Error::None || r.imported != QStringList{fingerprint} || !r.withSecret.isEmpty())
        return fail(errorText(r.error == Error::None ? Error::NotAKey : r.error));
    if (!ring.importKeys(look.exportPublicKey(fingerprint)).imported.contains(fingerprint))
        return fail(errorText(Error::Failed));
    QString why;
    if (!ring.save(KeyRing::deviceDir(), &why)) {
        ring.removeKey(fingerprint);
        return fail(why);
    }
    return true;
}

QString markerName() { return QStringLiteral("encryption.json"); }

QString markerPath(const QString &projectFolder) { return QDir(projectFolder).filePath(markerName()); }

ProjectSettings settingsOf(const QString &projectFolder, QString *error)
{
    ProjectSettings s;
    QFile f(markerPath(projectFolder));
    if (!f.exists())
        return s;
    if (!f.open(QIODevice::ReadOnly)) {
        s.unreadable = true;
        if (error)
            *error = f.errorString();
        return s;
    }
    QJsonParseError pe;
    const QJsonDocument d = QJsonDocument::fromJson(f.read(kMarkerMax), &pe);
    const QJsonObject o = d.object();
    if (pe.error != QJsonParseError::NoError || o.value(QStringLiteral("format")).toString() != QLatin1String(kFormat)) {
        s.unreadable = true;
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "%1 is not Quillbinder's encryption marker.")).arg(QDir::toNativeSeparators(f.fileName()));
        return s;
    }
    s.recipients.writer = o.value(QStringLiteral("writerKey")).toString().toUpper();
    s.recipients.recovery = o.value(QStringLiteral("recoveryKey")).toString().toUpper();
    s.keySet = o.value(QStringLiteral("projectKeys")).toString();
    s.encryptedProject = o.value(QStringLiteral("encryptedProject")).toBool();
    s.encryptedBackups = o.value(QStringLiteral("encryptedBackups")).toBool() || s.encryptedProject;
    s.converting = o.value(QStringLiteral("converting")).toString();
    if (s.converting != QLatin1String("encrypt") && s.converting != QLatin1String("decrypt") && s.converting != QLatin1String("renew"))
        s.converting.clear();
    s.before = Recipients{o.value(QStringLiteral("writerKeyBefore")).toString().toUpper(), o.value(QStringLiteral("recoveryKeyBefore")).toString().toUpper(), {}};
    s.convertingDevice = o.value(QStringLiteral("convertingDevice")).toString();
    s.convertingSince = o.value(QStringLiteral("convertingSince")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("servers")).toArray()) {
        const QJsonObject k = v.toObject();
        ServerKey key;
        key.device = k.value(QStringLiteral("device")).toString();
        key.name = k.value(QStringLiteral("name")).toString().left(200);
        key.fingerprint = k.value(QStringLiteral("fingerprint")).toString().toUpper();
        key.publicKey = k.value(QStringLiteral("publicKey")).toString().toLatin1();
        key.proof = QByteArray::fromBase64(k.value(QStringLiteral("proof")).toString().toLatin1());
        key.reader = k.value(QStringLiteral("reader")).toBool();
        if (isFingerprint(key.fingerprint) && !key.device.isEmpty() && s.recipients.servers.size() < 16)
            s.recipients.servers << key;
    }
    return s;
}

QString markerProblem(const QString &projectFolder)
{
    const ProjectSettings s = settingsOf(projectFolder);
    if (s.unreadable)
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The file %1 of this project, which says whether its files and backups are encrypted, cannot be read. "
                   "Nothing was changed, and no backup is made, until it is back (an earlier version of it may be in a "
                   "backup or in your sync program's version history)."))
            .arg(markerName());
    if (s.isEncryptedFolder()) {
        if (!s.recipients.isComplete())
            return say(QT_TRANSLATE_NOOP("qb::crypto", "The file %1 of this project does not name both keys of the project. Nothing was changed, and no backup "
                       "is made, until it is back (an earlier version of it may be in a backup or in your sync program's "
                       "version history)."))
                .arg(markerName());
        return QString();
    }
    // no switch on: an encrypted project file says that the marker went missing
    const QStringList files = QDir(projectFolder).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)}, QDir::Files);
    for (const QString &f : files) {
        QFile in(QDir(projectFolder).filePath(f));
        if (in.open(QIODevice::ReadOnly) && vault::isSealedData(in.read(64)))
            return say(QT_TRANSLATE_NOOP("qb::crypto", "The project file of this project is encrypted, but its file %1 is missing. Nothing was changed, and "
                       "no backup is made, until it is back (an earlier version of it may be in a backup or in your sync "
                       "program's version history)."))
                .arg(markerName());
    }
    return QString();
}

bool unlockedHere(const Recipients &recipients)
{
    if (!available() || !recipients.isComplete())
        return false;
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    for (const QString &f : recipients.list())
        if (KeyRing::device().hasSecret(f) && KeyRing::device().isUnlocked(f))
            return true;
    return false;
}

QString tempFolderBase() { return vault::active() ? vault::privateFolder() : QDir::tempPath(); }

// ---- switch 1

bool backupsEncrypted(const Project *p) { return p && settingsOf(p->folderPath()).encryptedBackups; }

bool canChangeBackupEncryption(const Project *p, QString *reason)
{
    if (!available()) {
        if (reason)
            *reason = errorText(Error::Unavailable);
        return false;
    }
    if (p && settingsOf(p->folderPath()).encryptedProject) {
        if (reason)
            *reason = say(QT_TRANSLATE_NOOP("qb::crypto", "The backups of an encrypted project are always encrypted."));
        return false;
    }
    return p != nullptr;
}

bool setBackupsEncrypted(Project *p, bool on, const Recipients &recipients, QString *error, const QString &keySet)
{
    if (!p)
        return false;
    ProjectSettings s = settingsOf(p->folderPath());
    if (s.encryptedProject) {
        if (!on || (recipients.isComplete() && recipients != s.recipients)) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The backups of an encrypted project are always encrypted, to the project's keys."));
            return false;
        }
        return true;
    }
    if (!on) {
        if (!s.encryptedBackups)
            return true;
        if (!removeMarker(p->folderPath(), error))
            return false;
        // (0.113.0: the project's keys go with it. The backups that were made carry what opens them, and this device keeps its own.)
        if (!s.keySet.isEmpty() && projectkeys::hasFiles(p->folderPath()))
            pathsafety::removeTreeInside(p->folderPath() + QLatin1Char('/') + projectkeys::folderName(), p->folderPath());
        return true;
    }
    if (!available()) {
        if (error)
            *error = errorText(Error::Unavailable);
        return false;
    }
    if (!publicKeysHere(recipients, error))
        return false;
    s.encryptedBackups = true;
    s.recipients = recipients;
    s.keySet = keySet;
    return writeMarker(p->folderPath(), s, error);
}

// ---- switch 2

bool projectEncrypted(const Project *p) { return p && settingsOf(p->folderPath()).encryptedProject; }

bool canChangeProjectEncryption(const Project *p, QString *reason)
{
    if (!p)
        return false;
    if (!available()) {
        if (reason)
            *reason = errorText(Error::Unavailable);
        return false;
    }
    if (!p->scrivenerPath.isEmpty()) {
        if (reason)
            *reason = say(QT_TRANSLATE_NOOP("qb::crypto", "A project in Scrivener format cannot be encrypted: Scrivener cannot read encrypted files. Its "
                          "backups can be encrypted."));
        return false;
    }
    // 0.112.0: a server hosts it, or did and has not been taken off its list
    if (const QList<ServerKey> l = settingsOf(p->folderPath()).recipients.servers; std::any_of(l.begin(), l.end(), [](const ServerKey &k) { return !k.reader; })) {
        if (reason)
            *reason = say(QT_TRANSLATE_NOOP("qb::crypto", "This project is on a server. Take it off the server first: on the server's page choose Transfer Hosting... and this "
                          "device, then set the server to None in Hosted Projects... (in the menu of the Live Sync button)."));
        return false;
    }
    // 0.99.0 (encryption review M1): another computer or window that has the project open would write its files in the old
    // way while they are converted (a late file would lie in a folder no longer in the vault)
    {
        const syncsafe::LockState st = syncsafe::judge(syncsafe::readLock(p->settingsDir() + QStringLiteral("/lock")),
                                                       syncsafe::staleAfterSeconds(), platform::processAlive);
        if (st == syncsafe::LockState::OtherDevice || st == syncsafe::LockState::OtherWindow) {
            if (reason)
                *reason = say(QT_TRANSLATE_NOOP("qb::crypto", "Another computer or another Quillbinder window has this project open. Close it there first: its "
                              "saves would otherwise reach the project's folder in the old way while its files are "
                              "converted."));
            return false;
        }
    }
    return !journalWaiting(p->folderPath(), reason);
}

Recipients recipientsOf(const Project *p) { return p ? settingsOf(p->folderPath()).recipients : Recipients(); }

bool encryptFolder(const QString &folder, const Recipients &recipients, const Progress &progress, QString *error, const QString &keySet)
{
    if (!available()) {
        if (error)
            *error = errorText(Error::Unavailable);
        return false;
    }
    ProjectSettings s = settingsOf(folder);
    if (s.encryptedProject && s.converting.isEmpty())
        return true;
    const Recipients r = s.encryptedProject && s.recipients.isComplete() ? s.recipients : recipients;
    if (r != s.recipients || !keySet.isEmpty())
        s.keySet = keySet;
    if (!publicKeysHere(r, error) || journalWaiting(folder, error))
        return false;
    // 1. the marker first, with the direction: from now on every reader takes both kinds of files, and an opening finishes
    s.encryptedProject = true;
    s.encryptedBackups = true;
    s.recipients = r;
    s.converting = QStringLiteral("encrypt");
    s.convertingDevice = syncsafe::machineKey();
    s.convertingSince = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    if (!writeMarker(folder, s, error))
        return false;
    vault::add(folder, r.list(), vault::projectPlainNames(), true);
    // 2. every file on its own; 3. the marker's final state only when all are done
    const bool ok = runConversion(folder, true, r.list(), progress, error);
    vault::remove(folder);
    if (!ok)
        return false;
    s.converting.clear();
    s.convertingDevice.clear();
    s.convertingSince.clear();
    return writeMarker(folder, s, error);
}

bool renewFolder(const QString &folder, const Recipients &recipients, const QString &keySet, const Progress &progress, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!available())
        return fail(errorText(Error::Unavailable));
    ProjectSettings s = settingsOf(folder);
    if (!s.encryptedProject || (!s.converting.isEmpty() && s.converting != QLatin1String("renew")))
        return fail(say(QT_TRANSLATE_NOOP("qb::crypto", "The project is not encrypted.")));
    if (!publicKeysHere(recipients, error) || journalWaiting(folder, error))
        return false;
    // (both keys, or a file could be opened by nobody here)
    const Recipients old = s.converting.isEmpty() ? s.recipients : s.before;
    if (!unlockedHere(recipients) || (!unlockedHere(old) && !unlockWithKept(old.writer)))
        return fail(errorText(Error::Locked));
    // the marker first: whoever writes from now on writes for the new keys, and an opening finishes what is cut off
    s.before = old;
    s.recipients = recipients;
    s.keySet = keySet;
    s.converting = QStringLiteral("renew");
    s.convertingDevice = syncsafe::machineKey();
    s.convertingSince = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    if (!writeMarker(folder, s, error))
        return false;
    vault::add(folder, recipients.list(), vault::projectPlainNames(), true);
    const bool ok = runConversion(folder, true, recipients.list(), progress, error, true);
    vault::remove(folder);
    if (!ok)
        return false;
    s.converting.clear();
    s.convertingDevice.clear();
    s.convertingSince.clear();
    s.before = Recipients();
    return writeMarker(folder, s, error);
}

bool decryptFolder(const QString &folder, const Progress &progress, QString *error)
{
    ProjectSettings s = settingsOf(folder);
    if (!s.encryptedProject)
        return true;
    QString fp;
    const Access a = accessFor(folder, &fp);
    if (a != Access::Ready) {
        if (error)
            *error = a == Access::NeedsPassphrase ? errorText(Error::Locked) : accessText(a, folder);
        return false;
    }
    if (journalWaiting(folder, error))
        return false;
    s.converting = QStringLiteral("decrypt");
    s.convertingDevice = syncsafe::machineKey();
    s.convertingSince = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    if (!writeMarker(folder, s, error))
        return false;
    vault::add(folder, s.recipients.list(), vault::projectPlainNames(), false);
    const bool ok = runConversion(folder, false, s.recipients.list(), progress, error);
    vault::remove(folder);
    if (!ok)
        return false;
    // the backups' switch stays as it was before the project was encrypted: on (the writer turns it off on its own)
    s.encryptedProject = false;
    s.converting.clear();
    s.convertingDevice.clear();
    s.convertingSince.clear();
    return writeMarker(folder, s, error);
}

bool finishConversion(const QString &folder, const Progress &progress, QString *error)
{
    if (error)
        error->clear();
    const ProjectSettings s = settingsOf(folder);
    if (s.converting == QLatin1String("encrypt"))
        return encryptFolder(folder, s.recipients, progress, error);
    if (s.converting == QLatin1String("decrypt"))
        return decryptFolder(folder, progress, error);
    if (s.converting == QLatin1String("renew"))
        return renewFolder(folder, s.recipients, s.keySet, progress, error);
    // 0.113.0: the files with the project's own keys are missing or damaged: this device puts back what it has of them
    if (const QMap<QString, QByteArray> files = projectkeys::repair(folder); !files.isEmpty() && !projectkeys::writeFiles(folder, files, error))
        return false;
    // ... and a change of the keys that did not get as far as the marker
    if (!projectkeys::isSettled(folder) && projectkeys::read(folder).here == projectkeys::Right::Own) {
        const projectkeys::Changed c = projectkeys::settle(folder, error);
        return c.ok && changeKeys(folder, c.recipients, c.files, progress, error);
    }
    return true;
}

bool changeKeys(const QString &folder, const Recipients &recipients, const QMap<QString, QByteArray> &files, const Progress &progress, QString *error,
                const QString &keySet)
{
    ProjectSettings s = settingsOf(folder);
    const QString set = keySet.isEmpty() ? s.keySet : keySet;
    if (set.isEmpty() || !publicKeysHere(recipients, error))
        return false;
    QMap<QString, QByteArray> all = files;
    if (set != s.keySet) // (other keys: nobody's access to the old ones stays behind)
        for (const QString &d : {QStringLiteral("keys/"), QStringLiteral("keys/copy/")})
            for (const QString &n : QDir(folder + QLatin1Char('/') + d).entryList(QDir::Files))
                if (projectkeys::isKeyFile(d + n) && !all.contains(d + n))
                    all.insert(d + n, QByteArray());
    if (!projectkeys::writeFiles(folder, all, error))
        return false;
    if (s.recipients != recipients || s.keySet != set) {
        if (s.encryptedProject) {
            if (!renewFolder(folder, recipients, set, progress, error))
                return false;
        } else { // (only its backups are encrypted: nothing is there to be encrypted once more)
            s.encryptedBackups = true;
            s.recipients = recipients;
            s.keySet = set;
            if (!writeMarker(folder, s, error))
                return false;
        }
    }
    projectkeys::open(folder); // (this device goes by the new state from now on)
    return true;
}

// ---- opening

// The passphrase kept on this device. (A wrong one, or a store that refused, is not tried again in this session; a passphrase typed later
// and kept is: unlockAndRemember.)
bool canSign(const QString &fingerprint)
{
    std::lock_guard<std::recursive_mutex> g(deviceRingLock());
    return !KeyRing::device().sign("Quillbinder", fingerprint).isEmpty();
}

bool unlockToSignWithKept(const QString &fingerprint)
{
    if (canSign(fingerprint))
        return true;
    QByteArray pass;
    if (KeyStore::system().read(KeyStore::passphraseEntry(fingerprint), &pass) != KeyStore::Status::Ok)
        return false;
    Error e;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        e = KeyRing::device().unlockToSign(fingerprint, pass);
    }
    wipe(pass);
    return e == Error::None;
}

bool unlockWithKept(const QString &fingerprint)
{
    KeyRing &ring = KeyRing::device();
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        if (ring.isUnlocked(fingerprint))
            return true;
        if (!ring.hasSecret(fingerprint) || keyStoreTried().contains(fingerprint))
            return false;
    }
    QByteArray pass;
    const KeyStore::Status st = KeyStore::system().read(KeyStore::passphraseEntry(fingerprint), &pass);
    if (st == KeyStore::Status::Ok) {
        Error e;
        {
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            e = ring.unlock(fingerprint, pass);
        }
        wipe(pass);
        if (e == Error::None)
            return true;
    }
    if (st == KeyStore::Status::Ok || st == KeyStore::Status::Denied)
        keyStoreTried().insert(fingerprint);
    return false;
}

Access accessFor(const QString &projectFolder, QString *fingerprint, QString *why)
{
    const ProjectSettings s = settingsOf(projectFolder);
    if (!markerProblem(projectFolder).isEmpty())
        return Access::MarkerDamaged;
    if (!s.isEncryptedFolder())
        return Access::Plain;
    if (fingerprint)
        *fingerprint = s.recipients.writer;
    if (!available())
        return Access::Unavailable;
    if (!s.keySet.isEmpty()) // 0.113.0
        return projectkeys::open(projectFolder, why);
    // REST-5 (0.100.0): the ring's lock is not held while the key store answers (that can take as long as the writer's
    // wallet prompt); it is taken for each look at the ring
    KeyRing &ring = KeyRing::device();
    // 0.99.0 (encryption review H3): every write is encrypted to both keys, so both public keys must be here; a device
    // with only its secret key would open the project and fail at every save
    QString missing;
    QStringList locked;
    bool unlocked = false;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        for (const QString &f : s.recipients.owners())
            if (!ring.contains(f)) {
                missing = f;
                break;
            }
        for (const QString &f : s.recipients.list()) {
            if (f.isEmpty() || !ring.hasSecret(f))
                continue;
            if (ring.isUnlocked(f)) {
                unlocked = true;
                break;
            }
            locked << f;
        }
    }
    auto ready = [&] {
        if (!missing.isEmpty()) {
            if (fingerprint)
                *fingerprint = missing;
            return Access::PublicKeyMissing;
        }
        return Access::Ready;
    };
    if (unlocked)
        return ready();
    for (const QString &f : std::as_const(locked))
        if (unlockWithKept(f))
            return ready();
    if (!locked.isEmpty()) {
        if (fingerprint)
            *fingerprint = locked.first();
        return Access::NeedsPassphrase;
    }
    return Access::NoSecretKey;
}

bool unlockForKeyIds(const QStringList &keyIds)
{
    QStringList with;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        for (const KeyInfo &k : KeyRing::device().keys())
            if (keyIds.contains(k.encryptionFingerprint.right(16).toUpper()) && KeyRing::device().hasSecret(k.fingerprint))
                with << k.fingerprint;
    }
    return std::any_of(with.begin(), with.end(), [](const QString &f) { return unlockWithKept(f); });
}

Error unlockAndRemember(const QString &fingerprint, const QByteArray &passphrase, bool *kept)
{
    if (kept)
        *kept = false;
    Error e;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        e = KeyRing::device().unlock(fingerprint, passphrase);
    }
    if (e != Error::None)
        return e;
    // (the ring's lock is not held while the key store answers: REST-5)
    const KeyStore::Status st = KeyStore::system().write(KeyStore::passphraseEntry(fingerprint), passphrase);
    if (kept)
        *kept = st == KeyStore::Status::Ok;
    if (st == KeyStore::Status::Ok)
        keyStoreTried().remove(fingerprint); // the store holds the right one now
    return e;
}

Error unlockAndRememberAsync(const QString &fingerprint, const QByteArray &passphrase, QObject *context, std::function<void(bool)> done)
{
    Error e;
    {
        std::lock_guard<std::recursive_mutex> g(deviceRingLock());
        e = KeyRing::device().unlock(fingerprint, passphrase);
    }
    if (e != Error::None)
        return e;
    KeyStore::system().writeAsync(KeyStore::passphraseEntry(fingerprint), passphrase, context,
                                  [fingerprint, done](KeyStore::Status st, const QByteArray &, const QString &) {
                                      if (st == KeyStore::Status::Ok)
                                          keyStoreTried().remove(fingerprint);   // the store holds the right one now
                                      if (done)
                                          done(st == KeyStore::Status::Ok);
                                  });
    return e;
}

QString accessText(Access access, const QString &projectFolder)
{
    const ProjectSettings s = settingsOf(projectFolder);
    switch (access) {
    case Access::Plain:
    case Access::Ready:
        return QString();
    case Access::NeedsPassphrase:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This project is encrypted. Enter the passphrase of your key to open it."));
    case Access::NeedsDeviceKey:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This device has access to the project, but its own key cannot be used now, because the key store of this device (%1) does not "
                   "answer. Nothing in the project was changed. Try again, or type the six words of the project's recovery sheet."))
            .arg(KeyStore::system().name());
    case Access::NoSecretKey:
        if (!s.keySet.isEmpty()) {
            const projectkeys::Info i = projectkeys::read(projectFolder);
            return say(QT_TRANSLATE_NOOP("qb::crypto", "This project is encrypted with a key of its own, and this device has no access to it. Nothing in the project was changed.\n\n"
                       "A device that has access can let this one in: choose Join a Project... in the menu of the Live Sync button here. Or type the six words of the "
                       "project's recovery sheet (project #%1, sheet %2)."))
                .arg(i.id, projectkeys::sheetNumber(s.recipients.recovery));
        }
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This project is encrypted to keys whose secret part is not on this device:\n\n%1 (your key)\n%2 (the "
                   "recovery key)\n\nImport your key on this device to open the project here. Nothing in the project was "
                   "changed."))
            .arg(groupedFingerprint(s.recipients.writer), groupedFingerprint(s.recipients.recovery));
    case Access::Unavailable:
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This project is encrypted, and this build of Quillbinder has no encryption. Nothing in the project was "
                   "changed."));
    case Access::PublicKeyMissing: {
        QStringList absent;
        {
            std::lock_guard<std::recursive_mutex> g(deviceRingLock());
            for (const QString &f : s.recipients.owners())
                if (!KeyRing::device().contains(f))
                    absent << groupedFingerprint(f);
        }
        return say(QT_TRANSLATE_NOOP("qb::crypto", "This project is encrypted to two keys, and the public part of %1 is not on this device, so nothing could be "
                   "saved in it here. Import it (the file recovery-key-public.asc or my-key-public.asc of your keys folder) to "
                   "open the project here. Nothing in the project was changed."))
            .arg(absent.join(QStringLiteral(", ")));
    }
    case Access::MarkerDamaged:
        if (const QString problem = markerProblem(projectFolder); !problem.isEmpty())
            return problem;
        return say(QT_TRANSLATE_NOOP("qb::crypto", "The files with the keys in this project's folder belong to another project. Nothing was changed. Restore the project from a "
                   "backup, or get the folder back as it was from your sync program's version history."));
    }
    return QString();
}

void setImportKeysHandler(ImportKeysHandler handler) { importHandler() = std::move(handler); }

const ImportKeysHandler &importKeysHandler() { return importHandler(); }

std::recursive_mutex &deviceRingLock()
{
    static std::recursive_mutex m;
    return m;
}

SharedRing::SharedRing()
{
    deviceRingLock().lock();
    m_held.start();
}

SharedRing::~SharedRing() { deviceRingLock().unlock(); }

void SharedRing::between()
{
    if (m_held.elapsed() < 25)
        return;
    deviceRingLock().unlock();
    QThread::msleep(1); // (one who waits is awake by then: a lock that is taken again at once would stay with this thread)
    deviceRingLock().lock();
    m_held.start();
}

} // namespace crypto
} // namespace qb
