#include "core/DecryptCopy.h"

#include "core/Backup.h"
#include "core/BackupFonts.h"
#include "core/FontFile.h"
#include "core/OldVersion.h"
#include "core/PathSafety.h"
#include "core/Project.h"
#include "core/Zip.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>
#include <memory>

namespace qb {
namespace decryptcopy {

namespace {

namespace pk = crypto::projectkeys;

constexpr int kUp = 8;             // folders around a chosen one that are looked at
constexpr int kDown = 4;           // ... and levels below it
constexpr int kMostFolders = 4000; // a whole drive that somebody chose
constexpr int kMostFound = 200;
constexpr qint64 kKeyFileMax = 1024 * 1024;

QString say(const char *text) { return QCoreApplication::translate("qb::decryptcopy", text); }

QByteArray small(const QString &path)
{
    QFile f(path);
    return f.size() <= 16 * kKeyFileMax && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// the project file of the folder ("" when it has none)
QString indexOf(const QString &folder)
{
    const QStringList l = QDir(folder).entryList({QStringLiteral("*.qbx")}, QDir::Files | QDir::Hidden, QDir::Name);
    return l.isEmpty() ? QString() : folder + QLatin1Char('/') + l.first();
}

bool isProject(const QString &folder) { return QFileInfo::exists(crypto::markerPath(folder)) || !indexOf(folder).isEmpty(); }

void addProjectFile(Source &s, const QByteArray &file)
{
    const QByteArray key = pk::lockedKeyIn(file);
    if (key.isEmpty())
        return;
    s.words = true;
    if (!s.files.contains(file))
        s.files << file;
    if (!s.locked.contains(key))
        s.locked << key;
}

// the number of the sheet and of the project, as the locked key itself says them
void readSheet(Source &s)
{
    for (const QByteArray &key : std::as_const(s.locked)) {
        crypto::KeyRing ring;
        if (const crypto::ImportReport r = ring.importKeys(key); r.imported.size() == 1) {
            s.sheet = pk::sheetNumber(r.imported.first());
            s.id = ring.key(r.imported.first()).userId.section(QLatin1Char('#'), 1);
            return;
        }
    }
}

bool projectAt(const QString &folder, Source *s)
{
    const crypto::ProjectSettings set = crypto::settingsOf(folder);
    const QString index = indexOf(folder);
    s->keyIds = index.isEmpty() ? QStringList() : crypto::messageKeyIds(index);
    if (s->keyIds.isEmpty() && set.isEncryptedFolder()) { // (a project file that is missing or not encrypted yet: any other file of it)
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        for (int n = 0; it.hasNext() && s->keyIds.isEmpty() && n < 500; ++n)
            s->keyIds = crypto::messageKeyIds(it.next());
    }
    if (s->keyIds.isEmpty())
        return false;
    s->kind = Source::Kind::Project;
    s->path = folder;
    s->title = QFileInfo(folder).completeBaseName();
    for (const QString &name : {QStringLiteral("keys/project.json"), QStringLiteral("keys/copy/project.json")})
        addProjectFile(*s, small(folder + QLatin1Char('/') + name));
    if (!set.keySet.isEmpty())
        addProjectFile(*s, pk::keptOf(set.keySet).projectFile);
    readSheet(*s);
    return true;
}

bool isBackupName(const QString &file)
{
    return file.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive) || file.endsWith(QLatin1String(".zip.gpg"), Qt::CaseInsensitive);
}

bool backupAt(const QString &file, Source *s)
{
    const QFileInfo fi(file);
    if (const backup::Locked l = backup::lockedBackup(file); l.is) {
        s->keyIds = l.keyIds;
        s->locked << l.recoveryKey;
        s->words = true;
    } else if (s->keyIds = crypto::messageKeyIds(file); !s->keyIds.isEmpty()) {
        // (the inner part of a backup that was unpacked by hand: the locked key lies beside it)
        if (const QByteArray key = small(fi.absolutePath() + QLatin1Char('/') + pk::recoveryKeyName()); !key.isEmpty()) {
            s->locked << key;
            s->words = true;
        }
    } else if (const ZipReader zr(file); zr.isValid()) {
        // a backup that was decrypted by hand: the project's files in it are still encrypted, each on its own
        const QStringList names = zr.fileNames();
        for (const QString &n : names) {
            if (n.count(QLatin1Char('/')) == 1 && n.endsWith(QLatin1String(".qbx"), Qt::CaseInsensitive) && s->keyIds.isEmpty())
                s->keyIds = crypto::messageKeyIdsIn(zr.fileData(n).left(16 * 1024));
            if (n.section(QLatin1Char('/'), 1) == QLatin1String("keys/project.json"))
                addProjectFile(*s, zr.fileData(n));
        }
    }
    if (s->keyIds.isEmpty())
        return false;
    s->kind = Source::Kind::Backup;
    s->path = file;
    s->title = fi.fileName();
    s->made = fi.lastModified();
    readSheet(*s);
    return true;
}

// who may open a file of the project: the ring that was filled for it, or this device's
crypto::Error decryptFile(const crypto::KeyRing *own, const QString &from, const QString &to)
{
    if (own)
        return own->decryptFile(from, to);
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    return crypto::KeyRing::device().decryptFile(from, to);
}

// what a copy does not need: the project's keys, and what belongs to one device or to Live Sync
bool leftOut(const QString &rel)
{
    return rel == crypto::markerName() || rel.startsWith(QLatin1String("keys/")) || rel.endsWith(QLatin1String(".qbconvert")) || oldversion::leftOut(rel);
}

QString freeName(const QString &into, const QString &name, const QString &suffix)
{
    const QString base = say(QT_TRANSLATE_NOOP("qb::decryptcopy", "%1 (decrypted)")).arg(name);
    for (int n = 1;; ++n) {
        const QString p = into + QLatin1Char('/') + (n == 1 ? base : base + QStringLiteral(" %1").arg(n)) + suffix;
        if (!QFileInfo::exists(p))
            return p;
    }
}

// Takes away the folder in which a copy is made: what can be read first, the mark last (when something stays, the next start still knows it). True: it is gone
bool removePart(const QString &part)
{
    for (const QString &in : {QStringLiteral("/work"), QStringLiteral("/copy")})
        if (QFileInfo::exists(part + in) && !pathsafety::removeTreeInside(part + in, part))
            return false;
    return pathsafety::removeTreeInside(part, QFileInfo(part).absolutePath()) && !QFileInfo::exists(part);
}

// The note about a copy that is being made (sweepLeftovers()): a file with the folder's place, which is locked as long as the program works on it
class Note {
public:
    explicit Note(const QString &part) : m_part(part)
    {
        const QString dir = backup::workDirectory();
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        m_name = QStringLiteral("decrypting-%1.txt").arg(QUuid::createUuid().toString(QUuid::Id128));
        m_path = dir + QLatin1Char('/') + m_name;
        m_lock = std::make_unique<QLockFile>(m_path + QLatin1String(".lock"));
        m_lock->setStaleLockTime(0); // (stale only when its process is gone)
        write(m_lock->tryLock(0) ? m_path : QString(), part.toUtf8());
    }
    ~Note()
    {
        if (!QFileInfo::exists(m_part))
            QFile::remove(m_path);
    }
    // in the new folder, before anything else is there
    void mark() const { write(m_part + QLatin1Char('/') + m_name, "Quillbinder\n"); }

private:
    static void write(const QString &path, const QByteArray &text)
    {
        QFile f(path);
        if (!path.isEmpty() && f.open(QIODevice::WriteOnly))
            f.write(text);
    }
    QString m_part, m_name, m_path;
    std::unique_ptr<QLockFile> m_lock;
};

} // namespace

QList<Source> find(const QString &chosen, QString *why)
{
    QList<Source> l;
    const auto none = [&](const QString &w) {
        if (why && l.isEmpty())
            *why = w;
        return l;
    };
    const QFileInfo fi(chosen);
    if (chosen.trimmed().isEmpty() || !fi.exists())
        return none(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "There is no such file or folder.")));
    if (!crypto::available())
        return none(crypto::accessText(crypto::Access::Unavailable, QString()));
    const QString start = QDir::cleanPath(fi.absoluteFilePath());
    if (fi.isFile() && isBackupName(start)) {
        Source s;
        if (backupAt(start, &s))
            l << s;
        return none(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "This file is no encrypted backup. An ordinary backup can be read as it is: it is a ZIP file.")));
    }
    // the project that it is, or that it lies in
    QString folder = fi.isDir() ? start : fi.absolutePath();
    for (int n = 0; n < kUp; ++n) {
        if (isProject(folder)) {
            Source s;
            if (projectAt(folder, &s))
                l << s;
            return none(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "This project is not encrypted. Its files can be read as they are.")));
        }
        const QString up = QFileInfo(folder).absolutePath();
        if (up == folder)
            break;
        folder = up;
    }
    if (!fi.isDir())
        return none(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "This file is no encrypted backup, and it does not lie in a project's folder.")));
    // the projects and the backups in it
    QList<Source> backups;
    QList<QPair<QString, int>> todo{{start, 0}};
    for (int n = 0; !todo.isEmpty() && n < kMostFolders && l.size() + backups.size() < kMostFound; ++n) {
        const auto [dir, depth] = todo.takeFirst();
        if (isProject(dir)) {
            Source s;
            if (projectAt(dir, &s))
                l << s;
            continue;
        }
        const QFileInfoList in = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
        for (const QFileInfo &e : in) {
            if (e.isDir()) {
                if (depth < kDown)
                    todo << qMakePair(e.absoluteFilePath(), depth + 1);
            } else if (isBackupName(e.fileName()) && backups.size() < kMostFound) {
                Source s;
                if (backupAt(e.absoluteFilePath(), &s))
                    backups << s;
            }
        }
    }
    std::stable_sort(backups.begin(), backups.end(), [](const Source &a, const Source &b) { return a.made > b.made; });
    l += backups;
    return none(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "There is no encrypted project and no encrypted backup in this folder.")));
}

bool deviceOpens(const Source &source) { return crypto::unlockForKeyIds(source.keyIds) || pk::openForKeyIds(source.keyIds); }

bool openWithWords(crypto::KeyRing &ring, const Source &source, const QString &words, QString *why)
{
    QString said;
    for (const QByteArray &key : source.locked) {
        if (!pk::unlockRecovery(ring, key, words, nullptr, &said))
            continue;
        // (the project's own keys, too: a file that was not encrypted anew yet after a change needs an earlier one)
        for (const QByteArray &file : source.files)
            pk::addProjectKeys(ring, file);
        return true;
    }
    if (why)
        *why = said.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::decryptcopy", "The files with the keys of this project (in its folder \"keys\") are missing or damaged. Choose a backup of the project instead: the same words open it.")) : said;
    return false;
}

bool openWithKeyFile(crypto::KeyRing &ring, const Source &source, const QString &file, const QString &passphrase, QString *why)
{
    const auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    const QFileInfo fi(file);
    QStringList files;
    if (fi.isDir()) {
        for (const QFileInfo &e : QDir(file).entryInfoList({QStringLiteral("*.asc"), QStringLiteral("*.gpg"), QStringLiteral("*.pgp"), QStringLiteral("*.key")}, QDir::Files, QDir::Name))
            files << e.absoluteFilePath();
    } else if (fi.exists()) {
        files << fi.absoluteFilePath();
    }
    bool secret = false, opened = false;
    crypto::Error last = crypto::Error::None;
    for (const QString &f : std::as_const(files)) {
        if (QFileInfo(f).size() > kKeyFileMax)
            continue;
        for (const QString &key : ring.importKeys(small(f)).withSecret) {
            secret = true;
            QByteArray p = passphrase.toUtf8();
            crypto::Error e = ring.unlock(key, p);
            if (e == crypto::Error::WrongPassphrase) { // (the words of a recovery key, typed with capitals or line breaks)
                p = pk::normalWords(passphrase).toUtf8();
                e = ring.unlock(key, p);
            }
            crypto::wipe(p);
            if (e != crypto::Error::None) {
                last = e;
                continue;
            }
            opened = true;
            if (source.keyIds.contains(ring.key(key).encryptionFingerprint.right(16).toUpper()))
                return true;
        }
    }
    if (opened)
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "The passphrase is right, but this project was encrypted with another key.")));
    if (secret)
        return fail(crypto::errorText(last));
    return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "There is no secret key in it. The file is called \"%1\" and lies in your folder \"Quillbinder Keys\".")).arg(crypto::keyfolder::myKeySecretName()));
}

QString keysBeside(const Source &source)
{
    const QString at = QFileInfo(source.path).absolutePath();
    for (const QString &d : {at, QFileInfo(at).absolutePath()}) {
        if (QFileInfo::exists(d + QLatin1Char('/') + crypto::keyfolder::myKeySecretName()))
            return d;
        const QFileInfoList in = QDir(d).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::Reversed);
        for (const QFileInfo &e : in)
            if (QFileInfo::exists(e.absoluteFilePath() + QLatin1Char('/') + crypto::keyfolder::myKeySecretName()))
                return e.absoluteFilePath();
    }
    return QString();
}

Result make(const Source &source, const crypto::KeyRing *own, const QString &where, const std::function<bool(int, int)> &progress)
{
    Result r;
    const QString into = QDir::cleanPath(QFileInfo(where).absoluteFilePath());
    QString part;
    const auto fail = [&](const QString &why) {
        if (!part.isEmpty() && QFileInfo::exists(part))
            removePart(part);
        r.ok = false;
        r.folder.clear();
        r.projectFile.clear();
        r.error = why;
        return r;
    };
    const auto stop = [&] {
        r.stopped = true;
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "It was stopped. There is no copy.")));
    };
    if (!QFileInfo(into).isDir())
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "The folder for the copy is not there: %1")).arg(QDir::toNativeSeparators(into)));
    for (QString d = into;;) { // (a readable copy inside an encrypted project would be sent to its other devices and go into its backups)
        if (isProject(d))
            return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "This folder belongs to a project. Choose another place for the copy.")));
        const QString up = QFileInfo(d).absolutePath();
        if (up == d)
            break;
        d = up;
    }
    const bool zipped = source.kind == Source::Kind::Backup;
    const qint64 bytes = zipped ? 3 * QFileInfo(source.path).size() : oldversion::sizeOf(source.path);
    if (const backup::Space sp = backup::spaceAt(into); sp.total > 0 && sp.free >= 0 && sp.free < bytes + qMin<qint64>(backup::spaceReserve(sp.total), 200 * 1000 * 1000))
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "There is not enough space for the copy (%1 MB are needed).")).arg(bytes / 1000000 + 1));
    part = freeName(into, QFileInfo(source.path).completeBaseName(), QStringLiteral(".part"));
    const QString work = part + QStringLiteral("/work"), copy = part + QStringLiteral("/copy");
    const Note note(part);
    const bool made = QDir().mkdir(part);
    if (made)
        note.mark();
    if (!made || !QDir().mkdir(work) || !QDir().mkdir(copy))
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "Nothing can be written into this folder: %1")).arg(QDir::toNativeSeparators(into)));

    // a backup: its ZIP file, out of what is around it
    QString zip = source.path;
    if (zipped) {
        QString sealed = source.path, why;
        if (backup::lockedBackup(source.path).is) {
            sealed = work + QStringLiteral("/locked");
            if (!ZipReader(source.path).extractFile(pk::lockedBackupName(), sealed, &why))
                return fail(why);
        }
        if (progress && !progress(0, 0))
            return stop();
        if (!crypto::messageKeyIds(sealed).isEmpty()) {
            zip = work + QStringLiteral("/backup.zip");
            if (const crypto::Error e = decryptFile(own, sealed, zip); e != crypto::Error::None)
                return fail(crypto::errorText(e));
        }
    }
    const std::unique_ptr<ZipReader> zr = zipped ? std::make_unique<ZipReader>(zip) : nullptr;
    if (zr && !zr->isValid())
        return fail(zr->errorString());

    // its files. A backup has the project's folder in it, and for a project in Scrivener format the program's own folder beside it
    QStringList names;
    if (zr) {
        for (const QString &n : zr->fileNames())
            if (!n.endsWith(QLatin1Char('/')))
                names << n;
    } else {
        QDirIterator it(source.path, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext())
            names << it.next().mid(source.path.size() + 1);
    }
    names.sort();
    QStringList tops;
    if (zr)
        for (const QString &n : std::as_const(names))
            if (const QString t = n.section(QLatin1Char('/'), 0, 0); n.contains(QLatin1Char('/')) && !tops.contains(t))
                tops << t;
    const QString top = tops.size() == 1 ? tops.first() + QLatin1Char('/') : QString();
    int done = 0;
    for (const QString &name : std::as_const(names)) {
        if (progress && !progress(done, int(names.size())))
            return stop();
        ++done;
        const QString rel = name.startsWith(top) ? name.mid(top.size()) : name;
        if (leftOut(tops.size() > 1 ? rel.section(QLatin1Char('/'), 1) : rel))
            continue;
        if (zr && !pathsafety::isSafeRelative(name)) {
            r.failed << name;
            continue;
        }
        const QString to = copy + QLatin1Char('/') + rel;
        QDir().mkpath(QFileInfo(to).absolutePath());
        QString from = source.path + QLatin1Char('/') + name, why;
        if (zr) {
            from = work + QStringLiteral("/file");
            QFile::remove(from);
            if (!zr->extractFile(name, from, &why)) {
                r.failed << rel + QStringLiteral(": ") + why;
                continue;
            }
        }
        if (crypto::messageKeyIds(from).isEmpty()) {
            QFile f(from);
            if (zr ? f.rename(to) : f.copy(to))
                ++r.copied;
            else
                r.failed << rel + QStringLiteral(": ") + f.errorString();
        } else if (const crypto::Error e = decryptFile(own, from, to); e == crypto::Error::None) {
            ++r.decrypted;
        } else {
            QFile::remove(to);
            r.failed << rel + QStringLiteral(": ") + crypto::errorText(e);
        }
    }
    // 0.114.0: the fonts that lie beside the backup (BackupFonts.h), encrypted as in the project
    if (zr) {
        const backup::fonts::List beside = backup::fonts::fromComment(zr->comment());
        for (const backup::fonts::Font &f : beside.fonts) {
            if (progress && !progress(done, int(names.size())))
                return stop();
            const QString rel = f.path.startsWith(top) ? f.path.mid(top.size()) : f.path;
            if (!pathsafety::isSafeRelative(rel) || rel.section(QLatin1Char('/'), -2, -2) != fontfile::folderName() || !fontfile::isFontName(rel.section(QLatin1Char('/'), -1)))
                continue;
            const QString from = backup::fonts::find(f, beside.folder, {QFileInfo(source.path).absolutePath()}), to = copy + QLatin1Char('/') + rel;
            if (QFileInfo::exists(to))
                continue;
            QDir().mkpath(QFileInfo(to).absolutePath());
            const crypto::Error e = from.isEmpty() ? crypto::Error::Io : crypto::messageKeyIds(from).isEmpty() ? (QFile::copy(from, to) ? crypto::Error::None : crypto::Error::Io) : decryptFile(own, from, to);
            if (e == crypto::Error::None) {
                ++r.decrypted;
            } else {
                QFile::remove(to);
                r.failed << rel + QStringLiteral(": ")
                                + (from.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::decryptcopy", "the font %1 is not in the folder \"%2\" beside the backup; no text is missing")).arg(f.families.isEmpty() ? f.file : f.families.first(), beside.folder)
                                                  : crypto::errorText(e));
            }
        }
    }
    if (r.decrypted + r.copied == 0)
        return fail(r.failed.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::decryptcopy", "There is no project in it.")) : r.failed.first());
    if (progress && !progress(done, int(names.size())))
        return stop();

    // (the name of the project's folder: a backup of an encrypted project does not carry the title in its own)
    const QFileInfo called(top.isEmpty() ? source.path : top.chopped(1));
    const QString folder = freeName(into, called.completeBaseName(), called.suffix().isEmpty() || tops.size() > 1 ? QString() : QLatin1Char('.') + called.suffix());
    if (!QDir().rename(copy, folder))
        return fail(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "Nothing can be written into this folder: %1")).arg(QDir::toNativeSeparators(into)));
    removePart(part);
    r.folder = folder;
    r.projectFile = indexOf(folder);
    for (const QString &t : std::as_const(tops))
        if (r.projectFile.isEmpty() && t.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive))
            r.projectFile = tops.size() == 1 ? folder : folder + QLatin1Char('/') + t;
    r.ok = true;
    return r;
}

void sweepLeftovers()
{
    const QFileInfoList notes = QDir(backup::workDirectory()).entryInfoList({QStringLiteral("decrypting-*.txt")}, QDir::Files);
    for (const QFileInfo &fi : notes) {
        QLockFile lock(fi.absoluteFilePath() + QLatin1String(".lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0))
            continue; // (another window is making it)
        const QString part = QString::fromUtf8(small(fi.absoluteFilePath()));
        if (part.endsWith(QLatin1String(".part")) && QFileInfo(part).isAbsolute()) {
            if (!QFileInfo::exists(part) && fi.lastModified().daysTo(QDateTime::currentDateTime()) < 90)
                continue; // (perhaps its drive is not there now)
            if (QFileInfo::exists(part + QLatin1Char('/') + fi.fileName())) {
                if (!removePart(part))
                    continue; // (once more at the next start)
            } else {
                QDir().rmdir(part); // (ended before the mark was there: nothing is in it; a folder with something in it stays)
            }
        }
        QFile::remove(fi.absoluteFilePath());
    }
}

bool settle(const Result &r, QString *why)
{
    if (!r.ok || !r.projectFile.endsWith(QLatin1String(".qbx"), Qt::CaseInsensitive))
        return r.ok;
    backup::giveNewId(r.folder);
    const std::unique_ptr<Project> p = Project::open(r.projectFile, why);
    if (!p)
        return false;
    p->setTitle(say(QT_TRANSLATE_NOOP("qb::decryptcopy", "%1 (decrypted)")).arg(p->title()));
    return p->save(why);
}

} // namespace decryptcopy
} // namespace qb
