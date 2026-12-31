#include "core/Backup.h"
#include "core/Platform.h"
#include "AppInfo.h"
#include "core/BackupFonts.h"
#include "core/PathSafety.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/Zip.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"
#include "text/TextUtil.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QThread>
#include <QTimeZone>

#include <algorithm>
#include <memory>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLockFile>
#include <QMutex>
#include <QRegularExpression>
#include <QSettings>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUuid>
#include <io.h>

#include "core/TestSwitches.h"
#include <QSet>

namespace qb {
namespace backup {

namespace {
std::function<void(const QString &, qint64, qint64, bool *)> &progressHandler()
{
    static std::function<void(const QString &, qint64, qint64, bool *)> h;
    return h;
}

qint64 sizeOf(const QString &dir)
{
    qint64 n = 0;
    // (0.111.0: Live Sync's own folders are never packed, see Zip.cpp: they do not count)
    const QString skip1 = dir + QLatin1String("/livesync/"), skip2 = dir + QLatin1String("/livesync-local/");
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.startsWith(skip1) && !path.startsWith(skip2))
            n += it.fileInfo().size();
    }
    return n;
}

std::atomic<int> g_busy{0}; // backups being made by this program

// ------------------------------------------------------------------ 0.111.0: room on the drives

std::function<Space(const QString &)> &spaceProbe()
{
    static std::function<Space(const QString &)> probe;
    return probe;
}

std::function<void(const QString &)> &fullDriveHandler()
{
    static std::function<void(const QString &)> h;
    return h;
}

// `bytes` more on the drive leave `spare` free (a drive that does not say how much it has free is tried)
bool leavesFree(const Space &s, qint64 bytes, qint64 spare) { return s.free < 0 || s.total <= 0 || s.free - bytes >= spare; }

// Which folders the writer was told about, and for which projects. One warning for a folder: a project that was told stays quiet
// until a backup of it had room there; another project is told only when a backup had room there since the last warning.
struct Told {
    QSet<QString> projects;
    bool full = false; // told, and no backup had room there since
};
QHash<QString, Told> &toldFolders()
{
    static QHash<QString, Told> t; // (the window's thread)
    return t;
}
QString placeKey(const QString &folder) { return QDir::cleanPath(QFileInfo(folder).absoluteFilePath()); }

bool noteFull(const QString &folder, const QString &project)
{
    Told &t = toldFolders()[placeKey(folder)];
    const bool tell = !t.full && !t.projects.contains(project);
    t.full = t.full || tell;
    t.projects.insert(project);
    return tell;
}

void noteRoom(const QString &folder, const QString &project)
{
    const auto it = toldFolders().find(placeKey(folder));
    if (it == toldFolders().end())
        return;
    it->projects.remove(project);
    it->full = false;
}

QString sizeText(qint64 bytes) { return QLocale().formattedDataSize(qMax<qint64>(0, bytes), 1, QLocale::DataSizeSIFormat); }

bool isIncomplete(const QString &file) { return QFileInfo(file).completeBaseName().contains(QLatin1String(" (incomplete")); }

// 0.81.0 (audit of 0.80.0, F-01): the age of a backup is the date and time in its name, "<title> bak yyyy-MM-dd
// HH-mm-ss", then the number of a second backup in that second ("... (2)"), then the file's time. Before, the whole
// name was compared, title first: after the title changed to one that sorts earlier ("Zebra" to "Apple"), every new
// backup counted as the oldest and the clean-up deleted it at once, while the backup reported success.
QString ageKey(const QFileInfo &fi)
{
    static const QRegularExpression stamp(QStringLiteral(" bak (\\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2})(?: \\((\\d+)\\))?"));
    const QString name = fi.completeBaseName();
    QString date, number = QStringLiteral("1");
    QRegularExpressionMatchIterator it = stamp.globalMatch(name);
    while (it.hasNext()) { // the last one: a title may hold " bak <date>" itself
        const QRegularExpressionMatch m = it.next();
        date = m.captured(1);
        number = m.captured(2).isEmpty() ? QStringLiteral("1") : m.captured(2);
    }
    if (date.isEmpty())
        date = fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    return date + QLatin1Char(' ') + number.rightJustified(3, QLatin1Char('0')) + QLatin1Char(' ')
           + fi.lastModified().toString(QStringLiteral("yyyyMMddHHmmsszzz"));
}

// 0.99.0: the names of backups, plain and encrypted ("<name>.zip", "<name>.zip.gpg")
QStringList backupPatterns(const QString &pattern = QStringLiteral("* bak *"))
{
    return {pattern + QLatin1String(".zip"), pattern + QLatin1String(".zip.gpg")};
}

// ".zip.gpg" or ".zip"
QString backupExtension(const QString &fileName)
{
    return fileName.endsWith(QLatin1String(".zip.gpg"), Qt::CaseInsensitive) ? QStringLiteral(".zip.gpg") : QStringLiteral(".zip");
}

QStringList zipsIn(const QString &dir, const QStringList &patterns)
{
    QStringList out;
    QFileInfoList files = QDir(dir).entryInfoList(patterns, QDir::Files);
    // oldest first
    QHash<QString, QString> key;
    for (const QFileInfo &fi : std::as_const(files))
        key.insert(fi.absoluteFilePath(), ageKey(fi));
    std::sort(files.begin(), files.end(), [&key](const QFileInfo &a, const QFileInfo &b) {
        const QString &ka = key[a.absoluteFilePath()], &kb = key[b.absoluteFilePath()];
        return ka != kb ? ka < kb : a.fileName() < b.fileName();
    });
    for (const QFileInfo &fi : std::as_const(files))
        out << fi.absoluteFilePath();
    return out;
}

// ------------------------------------------------------------------ 0.90.3: names, the work folder, putting in place

// "<title> bak <date time>[ (n)][ @<code>][ (incomplete[ n])].zip": 1 = up to the time, 2 = n, 3 = the code of the device that
// made it (0.111.0), 4 = the incomplete note, 5 = its n
const QRegularExpression &ownForm()
{
    static const QRegularExpression own(QStringLiteral(
        "^(.+ bak \\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2})(?: \\((\\d+)\\))?(?: @([2-9A-HJKMNP-Z]{4}))?"
        "( \\(incomplete(?: (\\d+))?\\))?\\.zip(?:\\.gpg)?$"));
    return own;
}

// The title in a backup's name of the program's own form ("<title> bak <date time>..."); "" for any other name.
QString ownTitle(const QString &fileName)
{
    const QRegularExpressionMatch m = ownForm().match(fileName);
    if (!m.hasMatch())
        return QString();
    const QString upToTime = m.captured(1); // "<title> bak yyyy-MM-dd HH-mm-ss"
    return upToTime.left(upToTime.size() - 24);
}

// 0.91.0: the backups in dir that this program made of the project with this title (its safe file name form), oldest
// first: the only files the clean-up counts and may delete. 0.111.0: on this device (`code`), and those without a code.
QStringList ownBackupsOf(const QString &dir, const QString &title, const QString &code)
{
    QStringList out;
    const QStringList all = zipsIn(dir, backupPatterns());
    for (const QString &f : all) {
        const QString name = QFileInfo(f).fileName();
        if (!isOwnBackupName(name) || ownTitle(name) != title)
            continue;
        const QString madeBy = ownForm().match(name).captured(3);
        if (madeBy.isEmpty() || madeBy == code)
            out << f;
    }
    return out;
}

// The backup's name with another number of its second ("... (3).zip"; the note "(incomplete)" stays behind it).
QString numberedName(const QString &fileName, int n)
{
    const QRegularExpressionMatch m = ownForm().match(fileName);
    const QString ext = backupExtension(fileName);
    if (!m.hasMatch())
        return fileName.left(fileName.size() - (fileName.endsWith(ext, Qt::CaseInsensitive) ? ext.size() : 0))
               + QStringLiteral(" (%1)").arg(n) + ext;
    return m.captured(1) + QStringLiteral(" (%1)").arg(n) + (m.captured(3).isEmpty() ? QString() : QLatin1String(" @") + m.captured(3))
           + m.captured(4) + ext;
}

QByteArray sha1Of(const QString &file, qint64 *size)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha1);
    if (!h.addData(&f) || f.error() != QFileDevice::NoError)
        return {};
    if (size)
        *size = f.size();
    return h.result();
}

bool syncFile(QFile &f)
{
    return platform::commitFile(f.handle());
}

enum class Put { Done, Failed, Cancelled };

// Copies a finished backup straight to its final name (never over a file that is there: NewOnly), synced, then read
// again and compared with what was sent. No temporary name in the backup folder: a program that watches the folder
// sees one file that is written once and closed. A copy that fails, differs or is cancelled is removed again.
Put copyInto(const QString &staged, const QString &target, QString *why, const std::atomic<bool> *cancel)
{
    QFile in(staged);
    if (!in.open(QIODevice::ReadOnly)) {
        *why = in.errorString();
        return Put::Failed;
    }
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        *why = out.errorString();
        return Put::Failed;
    }
    QCryptographicHash sent(QCryptographicHash::Sha1);
    qint64 copied = 0;
    bool ok = true, stopped = false;
    for (;;) {
        if (cancel && cancel->load()) {
            stopped = true;
            break;
        }
        const QByteArray piece = in.read(1 << 20);
        if (piece.isEmpty())
            break;
        if (out.write(piece) != piece.size()) {
            ok = false;
            *why = out.errorString();
            break;
        }
        sent.addData(piece);
        copied += piece.size();
    }
    if (!stopped && ok) {
        if (in.error() != QFileDevice::NoError) {
            ok = false;
            *why = in.errorString();
        } else if (copied != in.size()) {
            ok = false;
            *why = QObject::tr("the copy differs from the backup");
        } else if (!out.flush()) {
            ok = false;
            *why = out.errorString();
        } else if (!syncFile(out)) {
            ok = false;
            *why = QString::fromLocal8Bit(std::strerror(errno));
        }
    }
    out.close();
    if (!stopped && ok && out.error() != QFileDevice::NoError) {
        ok = false;
        *why = out.errorString();
    }
    if (!stopped && ok) {
        qint64 size = -1;
        if (sha1Of(target, &size) != sent.result() || size != copied) {
            ok = false;
            *why = QObject::tr("the copy differs from the backup");
        }
    }
    if (stopped || !ok) {
        QFile::remove(target);
        return stopped ? Put::Cancelled : Put::Failed;
    }
    return Put::Done;
}

// Why one step under the final name: docs/design-decisions.md, entry 4.
// Puts a finished backup of the work folder into the backup folder, in one step: renamed there (one drive), else
// copied straight to the final name. *finalPath: where it is now. The waiting file is gone only when the backup is
// in the folder, whole.
Put putInPlace(const QString &staged, const QString &dir, QString *finalPath, QString *why, const std::atomic<bool> *cancel)
{
    if (!QDir().mkpath(dir)) {
        *why = QObject::tr("the folder cannot be created");
        return Put::Failed;
    }
    const QString ownName = QFileInfo(staged).fileName();
    QString target = QDir(dir).filePath(ownName);
    if (QFileInfo::exists(target)) {
        // a file of this name came into the folder after the name was chosen
        qint64 a = -1, b = -2;
        const QByteArray ours = sha1Of(staged, &a);
        if (!ours.isEmpty() && ours == sha1Of(target, &b) && a == b) {
            // this very backup: it was put in place before, and the program ended before the waiting file was removed
            QFile::remove(staged);
            *finalPath = target;
            return Put::Done;
        }
        // (0.99.0: an encrypted backup is judged by its packets: no key is needed for it)
        if (target.endsWith(QLatin1String(".gpg")) ? !crypto::isWholeMessage(target) : ZipWriter::verify(target) < 0) {
            // not a whole ZIP file: what an earlier copy of this backup left when the program ended in the middle
            if (!QFile::remove(target)) {
                *why = QObject::tr("a file of this name is in the way and cannot be removed");
                return Put::Failed;
            }
        } else {
            // another whole backup of this name stays; ours gets the next free number of its second
            for (int n = 2; QFileInfo::exists(target) && n < 100; ++n)
                target = QDir(dir).filePath(numberedName(ownName, n));
            if (QFileInfo::exists(target)) {
                *why = QObject::tr("a file of this name is in the way and cannot be removed");
                return Put::Failed;
            }
        }
    }
    // (test builds: QB_TEST_BACKUP_COPY takes the way of two drives on one)
    if (QB_TEST_ENV_SET("QB_TEST_BACKUP_COPY") || !savebatch::replace(staged, target)) {
        const Put r = copyInto(staged, target, why, cancel);
        if (r != Put::Done)
            return r;
        QFile::remove(staged);
    }
    // 0.70.0 (audit A F-11): the new backup's name reaches the disk before older backups are deleted
    savebatch::syncDir(dir);
    *finalPath = target;
    return Put::Done;
}

// The work folder says where its backups belong (for the writer who finds one waiting there).
void noteTarget(const QString &work, const QString &dir)
{
    const QString note = work + QLatin1String("/target.txt");
    const QByteArray text = QDir::toNativeSeparators(QFileInfo(dir).absoluteFilePath()).toUtf8() + '\n';
    QFile f(note);
    if (f.open(QIODevice::ReadOnly) && f.readAll() == text)
        return;
    f.close();
    safesave::writeFile(note, text);
}

// Item 193 (0.102.0): while an encrypted backup is made or restored, its content lies unencrypted in the work folder.
// The folder is the writer's alone; each such file has a lock file beside it ("<file>.lock", naming the process), so
// that what a crash left is told from what another window is working on, and goes at the next start; every removal is
// checked, and a file that cannot be removed is named to the writer (never passed over).
QMutex g_plainLeftLock; // (a backup's worker thread)
QStringList g_plainLeft;

bool removePlain(const QString &path)
{
    if (!QFile::exists(path) || QFile::remove(path) || !QFile::exists(path))
        return true;
    QFile f(path); // (a file that cannot be removed but can be written keeps no text)
    const bool emptied = f.open(QIODevice::ReadWrite) && f.resize(0);
    f.close();
    if (emptied)
        return true;
    QMutexLocker lock(&g_plainLeftLock);
    const QString shown = QDir::toNativeSeparators(path);
    if (!g_plainLeft.contains(shown))
        g_plainLeft << shown;
    return false;
}

std::function<void(const QStringList &)> &plainLeftHandler()
{
    static std::function<void(const QStringList &)> h;
    return h;
}

// tells the window about the files that stayed (in the window's thread)
void tellPlainLeft()
{
    QStringList l;
    {
        QMutexLocker lock(&g_plainLeftLock);
        l.swap(g_plainLeft);
    }
    if (l.isEmpty())
        return;
    for (const QString &s : std::as_const(l))
        std::fprintf(stderr, "Quillbinder: an unencrypted work file of an encrypted backup could not be removed: %s\n", qPrintable(s));
    if (plainLeftHandler())
        plainLeftHandler()(l);
}

// the lock beside a plain file: held as long as this object lives
std::unique_ptr<QLockFile> lockPlain(const QString &path)
{
    auto l = std::make_unique<QLockFile>(path + QLatin1String(".lock"));
    // Windows 0.106.0 (v0903, the second round): when Qt's lock cannot write its file (a full drive), Qt keeps the file open and
    // never closes it, so it can be removed neither here nor later, and it stays behind empty. A few bytes are tried first: no room
    // for them, no lock (the work that follows fails on the same drive and says so; nothing of it is left to be told apart)
    {
        QFile probe(path + QLatin1String(".lock.probe"));
        const bool room = probe.open(QIODevice::WriteOnly) && probe.write(QByteArray(64, ' ')) == 64 && probe.flush();
        probe.close();
        QFile::remove(probe.fileName());
        if (!room)
            return l;
    }
    l->setStaleLockTime(0); // (a lock is stale only when its process is gone)
    // (without it the file is kept by its age alone)
    if (!l->tryLock(0) && l->error() == QLockFile::UnknownError) {
        // Windows 0.106.0 (v0903: a full drive): the lock file was made but its content could not be written; Qt removes it on
        // Linux, on Windows it stayed behind, empty. Nobody holds an empty lock file.
        const QFileInfo fi(path + QLatin1String(".lock"));
        if (fi.exists() && fi.size() == 0)
            QFile::remove(fi.filePath());
    }
    return l;
}

void ownerOnly(const QString &dir)
{
    Q_UNUSED(dir); // (Windows: the folder is inside the writer's own data folder, which only the writer may read)
}

bool makeWorkFolder(const QString &work)
{
    if (!QDir().mkpath(work))
        return false;
    ownerOnly(workDirectory());
    if (QDir::cleanPath(work) != QDir::cleanPath(workDirectory()))
        ownerOnly(work);
    QDir().mkpath(work + QLatin1String("/notes")); // (0.114.0: BackupFonts.h, and what the last backup held)
    return true;
}

// What a backup or a restore left in `dir` that was cut off (a crash, the power): removed at once when its lock file
// says that its process is gone, else once it is an hour old (a younger one may be the work of another window, still
// running).
void sweepFiles(const QString &dir, const QStringList &patterns)
{
    const QDateTime limit = QDateTime::currentDateTime().addSecs(-3600);
    const QFileInfoList files = QDir(dir).entryInfoList(patterns, QDir::Files);
    for (const QFileInfo &fi : files) {
        const QString path = fi.absoluteFilePath();
        const QString lockFile = path + QLatin1String(".lock");
        const bool hadLock = QFile::exists(lockFile);
        QLockFile l(lockFile);
        l.setStaleLockTime(0);
        if (hadLock ? !l.tryLock(0) : fi.lastModified() >= limit)
            continue;
        removePlain(path);
    }
    // lock files whose file is gone
    const QFileInfoList locks = QDir(dir).entryInfoList({QStringLiteral("*.lock")}, QDir::Files | QDir::Hidden);
    for (const QFileInfo &fi : locks) {
        const QString path = fi.absoluteFilePath();
        if (QFile::exists(path.chopped(5)))
            continue;
        QLockFile l(path);
        l.setStaleLockTime(0);
        (void)l.tryLock(0); // (a stale one goes when it is taken and given back)
    }
}

void sweepWork(const QString &work)
{
    sweepFiles(work, {QStringLiteral("*.part")});
    // 0.99.0 (encryption review L7): the plain ZIP file of a restore of an encrypted backup (restore-<id>.zip, in the work
    // directory above this folder) that a crash left
    sweepFiles(workDirectory(), {QStringLiteral("restore-*.zip")});
}
} // namespace

void setPlainLeftHandler(std::function<void(const QStringList &)> handler)
{
    plainLeftHandler() = std::move(handler);
}

void sweepLeftovers()
{
    const QString top = workDirectory();
    if (!QDir(top).exists())
        return;
    makeWorkFolder(top);
    sweepFiles(top, {QStringLiteral("restore-*.zip")});
    for (const QString &d : QDir(top).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        sweepFiles(QDir(top).filePath(d), {QStringLiteral("*.part")});
    tellPlainLeft();
}

void setProgressHandler(std::function<void(const QString &, qint64, qint64, bool *)> handler)
{
    progressHandler() = std::move(handler);
}

QString defaultDirectory()
{
    return dataDir() + QLatin1String("/Backups");
}

QString folderToLookIn(const QString &chosen)
{
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    for (const QString &d : {chosen.isEmpty() ? defaultDirectory() : chosen, documents})
        if (!d.isEmpty() && QFileInfo(d).isDir())
            return d;
    return QDir::homePath();
}

QString workDirectory()
{
    return dataDir() + QLatin1String("/backup-work");
}

QString workFolderFor(const QString &backupFolder)
{
    const QString place = QDir::cleanPath(QFileInfo(backupFolder).absoluteFilePath());
    return workDirectory() + QLatin1Char('/')
           + QString::fromLatin1(QCryptographicHash::hash(place.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
}

QString idFromSeed(const QString &seed)
{
    static const char alphabet[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ"; // 31: no 0, O, 1, I, L
    const QByteArray h = QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha256);
    quint64 n = 0;
    for (int i = 0; i < 8; ++i)
        n = (n << 8) | quint8(h.at(i));
    QString id;
    for (int i = 0; i < 5; ++i) {
        id += QLatin1Char(alphabet[n % 31]);
        n /= 31;
    }
    return id;
}

QString projectId(const Project *p)
{
    // a project in Scrivener format: the Identifier of its .scrivx, as the working copy's state keeps it
    QString seed;
    QByteArray bytes; // (0.99.0: these files are read through the vault: decrypted in an encrypted project)
    if (!p->scrivenerPath.isEmpty() && vault::readFile(p->settingsDir() + QLatin1String("/scrivener-sync.json"), &bytes))
        seed = QJsonDocument::fromJson(bytes).object().value(QStringLiteral("identifier")).toString().toUpper();
    // Quillbinder's own format: the seed of a copy the program made (giveNewId), else the id of the Draft folder
    // (made once with the project, and it cannot be deleted)
    if (seed.isEmpty() && vault::readFile(p->settingsDir() + QLatin1String("/backup-id.txt"), &bytes))
        seed = QString::fromUtf8(bytes.left(200)).trimmed();
    if (seed.isEmpty() && p->draft())
        seed = p->draft()->id;
    if (seed.isEmpty())
        seed = p->title();
    return idFromSeed(seed);
}

bool giveNewId(const QString &projectFolder)
{
    const QString dir = projectFolder + QLatin1String("/settings");
    if (!QDir().mkpath(dir))
        return false;
    // 0.99.0: the copy of an encrypted project keeps it encrypted (its marker came with it); written checked
    vault::Scope encrypted(projectFolder);
    const QByteArray seed = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8() + '\n';
    return safesave::writeFile(dir + QLatin1String("/backup-id.txt"), seed);
}

QString claimId(Project *p)
{
    if (!p || p->folderPath().isEmpty() || p->scrivenerPath.size()) // (a Scrivener project's ID is its .scrivx's own)
        return QString();
    const QString here = QFileInfo(p->folderPath()).canonicalFilePath();
    if (here.isEmpty())
        return QString();
    const QString id = projectId(p);
    QSettings st;
    const QString key = QStringLiteral("backupIds/") + id;
    const QString owner = st.value(key).toString();
    // (0.113.0: the old version that Change Over... put aside is a copy that the program made; its backups are kept apart without a word)
    if (owner != here)
        for (const crypto::projectkeys::Kept &k : crypto::projectkeys::kept())
            if (!k.oldFolder.isEmpty() && QFileInfo(k.oldFolder).canonicalFilePath() == here) {
                if (giveNewId(p->folderPath()))
                    st.setValue(QStringLiteral("backupIds/") + projectId(p), here);
                return QString();
            }
    if (owner.isEmpty() || owner == here) {
        st.setValue(key, here);
        return QString();
    }
    // the first folder: still a project there, and still with this ID? (Its ID changes only by giveNewId, which writes
    // settings/backup-id.txt: the same seed file, or none in both, is the same ID. Nothing of it is opened or written.)
    auto seedIn = [](const QString &folder) {
        vault::Scope encrypted(folder);
        QByteArray bytes;
        return vault::readFile(folder + QLatin1String("/settings/backup-id.txt"), &bytes) ? QString::fromUtf8(bytes.left(200)).trimmed()
                                                                                         : QString();
    };
    const bool stillOwns = QFileInfo(owner).isDir() && QFileInfo::exists(Project::resolveProjectFile(owner))
                           && seedIn(owner) == seedIn(p->folderPath());
    if (!stillOwns) {
        st.setValue(key, here); // moved or renamed: the ID goes with it
        return QString();
    }
    if (!giveNewId(p->folderPath()))
        return QString();
    const QString newId = projectId(p);
    st.setValue(QStringLiteral("backupIds/") + newId, here);
    return QObject::tr("This project folder is a copy of %1, made outside the program: both had the same backup ID, so their "
                       "backups would have replaced each other's. This copy now has an ID of its own (#%2); its backups are kept "
                       "apart from now on.")
        .arg(QDir::toNativeSeparators(owner), newId);
}

QString nameStart(const Project *p)
{
    // 0.109.0 (the audit of 2026-12-18, item 397): an encrypted project's backups do not carry its title in their names
    // (the backup folder, a cloud): "Encrypted project #<ID>"
    if (p->isEncrypted())
        return QStringLiteral("Encrypted project #") + projectId(p);
    return text::safeFileName(p->title()) + QLatin1String(" #") + projectId(p);
}

namespace {
// "<title> #<ID>" without its ID; the title itself when it carries none
QString withoutId(const QString &title)
{
    static const QRegularExpression id(QStringLiteral(" #[2-9A-HJKMNP-Z]{5}$"));
    const QRegularExpressionMatch m = id.match(title);
    return m.hasMatch() ? title.left(m.capturedStart()) : title;
}
} // namespace

bool isOwnBackupName(const QString &fileName)
{
    const QRegularExpressionMatch m = ownForm().match(fileName);
    if (!m.hasMatch())
        return false;
    // the second backup of a second is "(2)" and the second incomplete one "(incomplete 2)": a "(1)" was made elsewhere
    for (int group : {2, 5})
        if (!m.captured(group).isEmpty() && m.captured(group).toInt() < 2)
            return false;
    return true;
}

QString deviceCode()
{
    static const QRegularExpression form(QStringLiteral("^[2-9A-HJKMNP-Z]{4}$"));
    const QString file = dataDir() + QLatin1String("/backup-device.txt");
    auto kept = [&file] {
        QFile f(file);
        const QString c = f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.read(100)).trimmed() : QString();
        return form.match(c).hasMatch() ? c : QString();
    };
    QString code = kept();
    if (!code.isEmpty())
        return code;
    // made once: two programs of this device that start together agree on one
    QDir().mkpath(dataDir());
    QLockFile lock(file + QLatin1String(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(5000))
        return kept();
    code = kept();
    if (!code.isEmpty())
        return code;
    code = idFromSeed(QUuid::createUuid().toString()).left(4);
    return safesave::writeFile(file, code.toLatin1() + '\n') ? code : QString();
}

QStringList namesToDelete(const QStringList &names, int keep, const QDate &today)
{
    if (keep <= 0)
        return {};
    struct Backup {
        QString name;
        QDateTime made;
        int number; // the second one of a second has 2
    };
    QList<Backup> all;
    for (const QString &name : names) {
        if (!isOwnBackupName(name) || isIncomplete(name))
            continue;
        const QRegularExpressionMatch m = ownForm().match(name);
        const QDate date = QDate::fromString(m.captured(1).right(19).left(10), QStringLiteral("yyyy-MM-dd"));
        const QTime time = QTime::fromString(m.captured(1).right(8), QStringLiteral("HH-mm-ss"));
        if (date.isValid() && time.isValid())
            all << Backup{name, QDateTime(date, time, QTimeZone::UTC), qMax(1, m.captured(2).toInt())}; // (the time as it is written)
    }
    std::stable_sort(all.begin(), all.end(), [](const Backup &a, const Backup &b) {
        return a.made != b.made ? a.made < b.made : a.number < b.number;
    });
    const qsizetype before = all.size() - keep; // those before this one are not among the newest `keep`
    QStringList out;
    for (qsizetype i = 0; i < before; ++i) {
        const QDate day = all.at(i).made.date();
        const bool lastOfItsDay = all.at(i + 1).made.date() != day; // (there is a next one: keep is 1 at least)
        if (!lastOfItsDay || day < today.addDays(-kDailyDays))
            out << all.at(i).name;
    }
    return out;
}

QString keptText()
{
    return QObject::tr("Beside these newest backups, the last backup of each day stays for %1 days. The others are deleted when a new "
                       "backup is made.")
        .arg(kDailyDays);
}

Space spaceAt(const QString &folder)
{
    QString at = placeKey(folder);
    while (!QFileInfo::exists(at)) { // a folder that is not made yet: the drive it will be on
        const QString up = QFileInfo(at).absolutePath();
        if (up == at)
            break;
        at = up;
    }
    if (spaceProbe())
        return spaceProbe()(placeKey(folder));
    Space s;
    const QStorageInfo disk(at);
    if (!disk.isValid() || !disk.isReady())
        return s;
    s.drive = QString::fromLocal8Bit(disk.device()) + QLatin1Char('|') + disk.rootPath();
    if (disk.bytesTotal() > 0 && disk.bytesAvailable() >= 0) {
        s.total = disk.bytesTotal();
        s.free = disk.bytesAvailable();
    }
    return s;
}

qint64 spaceReserve(qint64 driveTotal) { return qMin<qint64>(qint64(2000) * 1000 * 1000, driveTotal / 10); }

void setSpaceProbe(std::function<Space(const QString &)> probe) { spaceProbe() = std::move(probe); }

void setFullDriveHandler(std::function<void(const QString &)> handler) { fullDriveHandler() = std::move(handler); }

void tellFullDrive(const QString &text)
{
    if (fullDriveHandler())
        fullDriveHandler()(text);
}

bool isBusy() { return g_busy.load() > 0; }

QString projectKey(const Project *p)
{
    QString place = QFileInfo(p->displayFolder()).absoluteFilePath();
    const QString canonical = QFileInfo(place).canonicalFilePath();
    if (!canonical.isEmpty())
        place = canonical;
    return QString::fromLatin1(QCryptographicHash::hash(QDir::cleanPath(place).toUtf8(), QCryptographicHash::Sha1).toHex().left(8));
}

QString formerProjectFolder(const Project *p, const QString &dirIn)
{
    const QString dir = dirIn.isEmpty() ? defaultDirectory() : dirIn;
    // the folder kept its name when the project's title changed: it is found by its key
    const QStringList found = QDir(dir).entryList({QStringLiteral("* ") + projectKey(p)}, QDir::Dirs | QDir::NoDotAndDotDot);
    return found.isEmpty() ? QString() : QDir(dir).filePath(found.first());
}

namespace {
// 0.93.0: the files of `all` (backups of any project) that are this project's, in the way Restore From Backup offers them
QStringList mineOf(const Project *p, const QStringList &all)
{
    const QString mine = text::safeFileName(p->title());
    const QString begins = mine + QLatin1String(" bak "), beginsWithId = mine + QLatin1String(" #");
    QStringList out;
    for (const QString &f : all) {
        const QString name = QFileInfo(f).fileName();
        // a name in the program's own form says exactly which title it is of; any other one (a sync program's copy)
        // is taken by how it begins. 0.92.0: with this project's ID, with another ID (a project of the same title)
        // or without one (a backup of a version before): all are offered, so that nothing gets out of reach
        const QString title = ownTitle(name);
        if (title.isEmpty() ? (name.startsWith(begins) || (name.startsWith(beginsWithId) && withoutId(name.left(name.indexOf(QLatin1String(" bak ")))) == mine))
                            : withoutId(title) == mine)
            out << f;
        else if (p->isEncrypted() && name.startsWith(nameStart(p) + QLatin1String(" bak "))) // (397)
            out << f;
    }
    return out;
}
} // namespace

QStringList backupsFor(const Project *p, const QString &dirIn)
{
    const QString dir = dirIn.isEmpty() ? defaultDirectory() : dirIn;
    return mineOf(p, zipsIn(dir, backupPatterns()));
}

QStringList waitingBackupsFor(const Project *p, const QString &dirIn)
{
    const QString dir = dirIn.isEmpty() ? defaultDirectory() : dirIn;
    // the work folders a backup of this project can wait in: that of the backup folder, and (0.70.0 to 0.90.4) those of
    // the project's own folder in it
    QStringList works{workFolderFor(dir)};
    const QString plainTitle = text::safeFileName(p->title());
    works << workFolderFor(QDir(dir).filePath(plainTitle + QLatin1Char(' ') + projectKey(p)));
    const QString former = formerProjectFolder(p, dir);
    if (!former.isEmpty())
        works << workFolderFor(former);
    // 0.111.0: and those for a backup folder chosen before
    for (const QString &d : QDir(workDirectory()).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        works << workDirectory() + QLatin1Char('/') + d;
    works.removeDuplicates();
    QStringList out;
    for (const QString &w : std::as_const(works))
        out << mineOf(p, zipsIn(w, backupPatterns()));
    return out;
}

QStringList formerBackupsFor(const Project *p, const QString &dir)
{
    const QString former = formerProjectFolder(p, dir);
    return former.isEmpty() ? QStringList() : zipsIn(former, backupPatterns());
}

// 0.93.0: one backup of the project's own folder of 0.70.0 to 0.90.4 into the backup folder, under its name, never
// over a file that is there: a hard link where the drive allows (one step, no copy; fails when the name exists), else a
// copy straight to the final name that is read again and compared (copyInto, NewOnly). The original goes after that.
namespace {
bool moveOne(const QString &from, const QString &to, QString *why)
{
    if (QFileInfo::exists(to)) {
        *why = QObject::tr("a backup of this name is already in the backup folder");
        return false;
    }
    if (copyInto(from, to, why, nullptr) != Put::Done)
        return false;
    if (!QFile::remove(from)) {
        *why = QObject::tr("it is in the backup folder now, but the original could not be removed");
        return false;
    }
    return true;
}
} // namespace

MoveReport moveFormerBackups(const Project *p, const QString &dirIn)
{
    MoveReport r;
    const QString dir = dirIn.isEmpty() ? defaultDirectory() : dirIn;
    r.from = formerProjectFolder(p, dir);
    if (r.from.isEmpty())
        return r;
    QStringList all = zipsIn(r.from, backupPatterns());
    if (!all.isEmpty() && !QDir().mkpath(dir)) {
        r.left << QObject::tr("the backup folder cannot be created");
        return r;
    }
    for (const QString &f : std::as_const(all)) {
        const QString name = QFileInfo(f).fileName();
        QString why;
        if (moveOne(f, QDir(dir).filePath(name), &why))
            r.moved << name;
        else
            r.left << name + QLatin1String(": ") + why;
    }
    if (!r.moved.isEmpty())
        savebatch::syncDir(dir);
    // the folder goes when nothing is left in it (a rmdir: it fails by itself when something is there)
    r.folderRemoved = QDir().rmdir(r.from);
    return r;
}

namespace {
// 0.93.0: a backup of the clean-up that cannot be deleted is told, once per file and session, with the reason
// (tests: QB_TEST_FAIL_REMOVE holds a part of the file's name)
bool removeBackupFile(const QString &path, QStringList *notes)
{
    static QSet<QString> told;
    QString why;
    bool ok;
    const QString fake = QB_TEST_ENV("QB_TEST_FAIL_REMOVE");
    if (!fake.isEmpty() && path.contains(fake)) {
        ok = false;
        why = QObject::tr("Permission denied");
    } else {
        QFile f(path);
        ok = f.remove() || !QFile::exists(path);
        why = f.errorString();
    }
    if (!ok && notes && !told.contains(path)) {
        told.insert(path);
        *notes << QObject::tr("%1: %2").arg(QDir::toNativeSeparators(path), why);
    }
    return ok;
}
} // namespace

namespace {
// Which of this project's backups in `dir` go after the backup `made` (it is never one of them, whatever its name says, 0.81.0).
// The older complete ones go only after a complete backup (namesToDelete says which); then incomplete ones older than the oldest
// complete one that stays are of no more use.
// After an incomplete backup the older complete ones stay until a complete one is made; of the incomplete ones, the newest `keep`
// stay (0.81.0: before, they were never deleted, so a project with a file that cannot be read collected incomplete backups without
// end). `waiting`: the folder is the work folder: the number of incomplete ones that wait is kept down at every backup.
// 0.90.3: only files named as this program names its backups count; a copy a sync program made of a backup
// ("... bak <date>-<computer>-safeBackup-0001.zip") counted as a backup of that moment, and six of them pushed every real older
// backup out of a folder that keeps five. 0.91.0: and of those only the ones with this project's title; 0.111.0: of this device.
QStringList overdue(const QString &dir, const QString &mine, const QString &code, int keep, const QString &made, bool madeComplete, bool waiting)
{
    QStringList out;
    if (keep <= 0)
        return out;
    QStringList complete, incomplete; // oldest first
    for (const QString &f : ownBackupsOf(dir, mine, code))
        (isIncomplete(f) ? incomplete : complete) << f;
    if (madeComplete) {
        QStringList names;
        for (const QString &f : std::as_const(complete))
            names << QFileInfo(f).fileName();
        const QStringList gone = namesToDelete(names, keep, QDate::currentDate());
        const QSet<QString> goes(gone.begin(), gone.end());
        QString oldestLeft;
        for (const QString &f : std::as_const(complete)) {
            if (f != made && goes.contains(QFileInfo(f).fileName()))
                out << f;
            else if (oldestLeft.isEmpty())
                oldestLeft = ageKey(QFileInfo(f));
        }
        if (!waiting && !oldestLeft.isEmpty())
            for (const QString &f : std::as_const(incomplete))
                if (f != made && ageKey(QFileInfo(f)) < oldestLeft)
                    out << f;
    }
    if (!madeComplete || waiting) {
        qsizetype over = incomplete.size() - keep;
        for (const QString &f : std::as_const(incomplete)) {
            if (over <= 0)
                break;
            if (f == made)
                continue;
            out << f;
            --over;
        }
    }
    return out;
}
} // namespace

// ------------------------------------------------------------------ 0.114.0: nothing has changed since the last backup
//
// The program makes a backup when a project closes and with each manual save, also when nothing was written since the one before: two equal files
// lay beside each other then, and pushed an older one out. What the last complete backup held (each file's size and checksum, as they were
// packed) is noted in the work folder now: work/notes/last-<ID>.json. An automatic backup is not made when the project's files are the same, and only when
// that last backup is still in the backup folder and its bytes are the same as when it was put there. In any doubt it is made.
namespace {
struct LastNote {
    QString file;          // its name in the backup folder
    qint64 size = -1;
    QString sha;           // of the finished file
    QHash<QString, ZipWriter::Written> files; // (by shortNameOf: a project may be encrypted, and this note is not)
    QHash<QString, qint64> times; // of the files (ms); -1: too close to the backup to say anything
    QSet<QString> fonts;   // beside it (BackupFonts.h)
};

QString shortNameOf(const QString &inZip) { return QString::fromLatin1(QCryptographicHash::hash(inZip.toUtf8(), QCryptographicHash::Sha256).toHex().left(24)); }

QString lastNoteFile(const QString &work, const QString &id) { return work + QLatin1String("/notes/last-") + id + QLatin1String(".json"); }

// how a device shows the project, and the copies of the project file made at each opening: a backup for these alone holds nothing new
bool countsAsChange(const QString &name)
{
    static const QRegularExpression view(QStringLiteral("(^|/)settings/(ui(-[^/]*)?\\.json|spare-copy(-[23])?\\.qbx)$"));
    return !view.match(name).hasMatch();
}

QString sha256Of(const QString &file)
{
    QFile f(file);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !h.addData(&f) || f.error() != QFileDevice::NoError)
        return QString();
    return QString::fromLatin1(h.result().toHex());
}

void writeLastNote(const QString &path, const LastNote &n)
{
    QJsonObject files;
    for (auto it = n.files.constBegin(); it != n.files.constEnd(); ++it)
        files.insert(it.key(), QJsonArray{double(it->size), double(it->crc), double(n.times.value(it.key(), -1))});
    QStringList fonts(n.fonts.begin(), n.fonts.end());
    fonts.sort();
    const QJsonObject o{{QStringLiteral("version"), 1}, {QStringLiteral("backup"), n.file}, {QStringLiteral("size"), double(n.size)},
                        {QStringLiteral("sha256"), n.sha}, {QStringLiteral("files"), files}, {QStringLiteral("fonts"), QJsonArray::fromStringList(fonts)}};
    if (!safesave::writeFile(path, QJsonDocument(o).toJson(QJsonDocument::Compact)))
        QFile::remove(path); // (an old note would speak of another state)
}

bool readLastNote(const QString &path, LastNote *n)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value(QStringLiteral("version")).toInt() != 1)
        return false;
    n->file = o.value(QStringLiteral("backup")).toString();
    n->size = qint64(o.value(QStringLiteral("size")).toDouble(-1));
    n->sha = o.value(QStringLiteral("sha256")).toString();
    const QJsonObject files = o.value(QStringLiteral("files")).toObject();
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        const QJsonArray a = it.value().toArray();
        n->files.insert(it.key(), ZipWriter::Written{quint64(a.at(0).toDouble()), quint32(a.at(1).toDouble())});
        n->times.insert(it.key(), qint64(a.at(2).toDouble(-1)));
    }
    for (const QJsonValue &v : o.value(QStringLiteral("fonts")).toArray())
        n->fonts.insert(v.toString());
    return !n->file.isEmpty() && n->size > 0 && n->sha.size() == 64 && !n->files.isEmpty();
}

// "<name in the ZIP file>, <path>" of everything that is packed for a project; false when something in it cannot be followed
using Packed = QList<QPair<QString, QString>>;
} // namespace

bool backupProject(Project *p, const QString &dirIn, int keep, QString *outPath, QString *error, Where where, bool *waiting,
                   QStringList *cleanupNotes, const FrozenView *frozen, FullDrive *full, bool *unchanged)
{
    if (unchanged)
        *unchanged = false;
    if (full)
        *full = FullDrive();
    struct Busy {
        Busy() { ++g_busy; }
        ~Busy() { --g_busy; }
    } busy;
    if (cleanupNotes)
        cleanupNotes->clear();
    if (waiting)
        *waiting = false;
    // (0.90.3: an empty *error after a backup means "complete": a text left in it from an earlier step is not kept)
    if (error)
        error->clear();
    // 0.99.0 (encryption review M3): a marker that cannot be read is not "all off": no plain backup of a project whose
    // files or backups may be encrypted
    {
        const QString problem = crypto::markerProblem(p->folderPath());
        if (!problem.isEmpty()) {
            if (error)
                *error = problem + QLatin1Char(' ') + QObject::tr("No backup was made.");
            return false;
        }
    }
    // 0.91.0: every backup goes straight into the folder given (see Backup.h); the backups of this project are those
    // that carry its title, and only they are counted and cleaned up
    const QString dir = dirIn.isEmpty() ? defaultDirectory() : dirIn;
    // 0.92.0: "<title> #<ID>": the backups of this project, and no other project's of the same title (Backup.h)
    const QString plainTitle = text::safeFileName(p->title());
    const QString mine = nameStart(p);
    const QString code = deviceCode(); // 0.111.0: whose backup it is (Backup.h)
    // Backups that waited for the project's own folder of 0.70.0 to 0.90.4 (it could not be reached then) wait in
    // that folder's work folder; they are put into the backup folder with this backup.
    QStringList formerWork;
    QStringList otherWork; // 0.111.0: the work folders of other backup folders
    if (where == Where::BackupFolder) {
        const QString wouldBe = QDir(dir).filePath(plainTitle + QLatin1Char(' ') + projectKey(p));
        formerWork << workFolderFor(wouldBe);
        const QString former = formerProjectFolder(p, dir);
        if (!former.isEmpty() && QDir::cleanPath(former) != QDir::cleanPath(wouldBe))
            formerWork << workFolderFor(former);
        for (const QString &d : QDir(workDirectory()).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString other = workDirectory() + QLatin1Char('/') + d;
            if (other != workFolderFor(dir) && !formerWork.contains(other))
                otherWork << other;
        }
    }
    // 0.64.1: a backup is made only of a project whose latest changes were saved (before, a failed save
    // was passed over and the backup reported success without them)
    // (0.99.0: not for a frozen view of a shared project: it is the state at one commit, and the host's commits write the files)
    if (!frozen) {
        QString why;
        if (!p->save(&why)) {
            if (error)
                *error = QObject::tr("The project could not be saved first, so no backup was made: %1").arg(why);
            return false;
        }
    }
    // 0.90.3: packed and checked in the program's own work folder for this backup folder; the backup folder gets
    // only the finished file (see Backup.h). Before, the backup was written as "<name>.zip.part" inside the backup
    // folder and renamed there, in view of every program that watches the folder.
    const QString work = workFolderFor(dir);
    if (!makeWorkFolder(work)) {
        if (error)
            *error = QObject::tr("Cannot create the work folder for backups %1").arg(QDir::toNativeSeparators(work));
        return false;
    }
    noteTarget(work, dir);
    sweepWork(work);
    // 0.99.0 (item 113): encrypted backups ("<name>.zip.gpg", to the project's two keys). Only the public keys are needed:
    // the packing thread gets a key ring of its own with them (KeyRing::device() stays the window thread's). Never
    // written plain instead: a backup that cannot be encrypted is not made.
    const crypto::ProjectSettings cs = crypto::settingsOf(p->folderPath());
    const bool sealBackup = cs.encryptedBackups;
    const QStringList recipients = crypto::backupRecipients(cs.recipients);
    std::unique_ptr<crypto::KeyRing> sealRing;
    bool canCheck = false; // a recipient's secret key is unlocked here: the check decrypts what was written
    if (sealBackup) {
        QString why;
        if (!cs.recipients.isComplete()) {
            why = QObject::tr("the project's keys are not named in %1").arg(crypto::markerName());
        } else {
            sealRing = std::make_unique<crypto::KeyRing>();
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            crypto::KeyRing &device = crypto::KeyRing::device();
            for (const QString &f : recipients) {
                const QByteArray pub = device.exportPublicKey(f);
                if (pub.isEmpty() || !sealRing->importKeys(pub).imported.contains(f)) {
                    why = QObject::tr("the key %1 is not in Quillbinder's key ring").arg(crypto::groupedFingerprint(f));
                    break;
                }
                canCheck = canCheck || (device.hasSecret(f) && device.isUnlocked(f));
            }
        }
        if (!why.isEmpty()) {
            if (error)
                *error = QObject::tr("The backups of this project are encrypted, but no encrypted backup can be made: %1. No "
                                     "backup was made.")
                             .arg(why);
            return false;
        }
    }
    // 0.113.0: a project with a key of its own: the locked recovery key lies in the backup as well, so that this one file and the six words
    // are enough (crypto/ProjectKeys.h)
    QByteArray lockedKey, readme, readmeBeside;
    if (sealBackup && !cs.keySet.isEmpty()) {
        const crypto::projectkeys::Info keys = crypto::projectkeys::read(p->folderPath());
        const crypto::projectkeys::Kept kept = crypto::projectkeys::keptOf(cs.keySet);
        lockedKey = crypto::projectkeys::lockedRecoveryKey(p->folderPath());
        if (lockedKey.isEmpty()) {
            if (error)
                *error = QObject::tr("The backups of this project are encrypted, but no encrypted backup can be made: %1. No "
                                     "backup was made.")
                             .arg(QObject::tr("the files in the project's folder \"keys\" are missing"));
            return false;
        }
        const auto text = [&](const QString &fontsFolder) {
            return crypto::projectkeys::backupReadme(keys.ok ? keys.id : kept.id, crypto::projectkeys::sheetNumber(cs.recipients.recovery),
                                                     crypto::projectkeys::lockedBackupName(), fontsFolder)
                .toUtf8();
        };
        readme = text(QString());
        readmeBeside = text(fonts::folderName(projectId(p)));
    }
    const QString ext = sealBackup && lockedKey.isEmpty() ? QStringLiteral(".zip.gpg") : QStringLiteral(".zip");
    const QString stem = mine + QLatin1String(" bak ")
                         + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    const QString by = code.isEmpty() ? QString() : QLatin1String(" @") + code;
    // two backups in the same second (File > Save twice with "back up with each manual save",
    // 0.21): the second gets a number instead of failing. The name must be free in the backup folder and among
    // the backups that wait in the work folder.
    auto taken = [&dir, &work](const QString &name) {
        return QFile::exists(QDir(dir).filePath(name)) || QFile::exists(QDir(work).filePath(name));
    };
    // 0.111.0: and no other backup is being packed under it (the one the host of a shared project makes every hour can run beside
    // the one of a project that closes): its lock file is there from the moment it chose its name
    auto beingMade = [&work](const QString &numbered) {
        const QString other = QDir(work).filePath(numbered + QLatin1String(".zip.part"));
        return QFile::exists(other) || QFile::exists(other + QLatin1String(".lock"));
    };
    QString numbered = stem + by; // the name without its extension
    QString name = numbered + ext;
    for (int n = 2; (taken(name) || beingMade(numbered)) && n < 100; ++n) {
        numbered = stem + QStringLiteral(" (%1)").arg(n) + by;
        name = numbered + ext;
    }
    // written under a temporary name, checked, then renamed: a backup that was cut off
    // (a crash, a full disk) never looks like a finished one (0.20)
    // (0.99.0: an encrypted backup is packed as "<name>.zip.part" too, then encrypted beside it; that one goes)
    const QString part = QDir(work).filePath(numbered + QLatin1String(".zip")) + QLatin1String(".part");
    // item 193: the lock of the file (of every backup, so that a cut-off one goes at the next start); what an encrypted
    // backup leaves unencrypted is told when this function ends
    const std::unique_ptr<QLockFile> partLock = lockPlain(part);
    struct TellAtEnd {
        ~TellAtEnd() { tellPlainLeft(); }
    } tellAtEnd;
    // what the work needs from the project, taken here in the window's thread
    const QString shownTitle = p->title(); // (0.111.0: a hosted project can be stopped while the copy is packed: p is gone then)
    const QString projectDisplay = p->displayFolder();
    const QString display = frozen ? frozen->folder : projectDisplay;
    const QString folderName = QFileInfo(projectDisplay).fileName(); // (0.99.0: a frozen view is packed under the project's name)
    const QString working = p->scrivenerPath.isEmpty() ? QString() : p->folderPath();
    const QString workingName = working.isEmpty() ? QString()
                                                  : QObject::tr("%1 - working copy of %2").arg(QFileInfo(projectDisplay).completeBaseName(),
                                                                                              QLatin1String(QB_APP_NAME))
                                                        + QLatin1Char('/') + QFileInfo(working).fileName();
    // 0.114.0: the fonts, which lie beside the backups (BackupFonts.h)
    const QString id = projectId(p);
    const QString fontHome = working.isEmpty() ? display : working, fontPlace = working.isEmpty() ? folderName : workingName;
    const bool sealedProject = cs.encryptedProject;
    const bool mayFindSame = unchanged != nullptr && where == Where::BackupFolder;
    struct Result {
        bool unchanged = false; // 0.114.0: none was made: `path` is the last one, and nothing has changed since
        bool again = false;     // 0.114.0: once more, with the fonts inside
        bool packed = false; // finished and checked in the work folder
        bool cancelled = false;
        QStringList skipped;
        QString why;            // why it could not be packed
        QString staged;         // the finished backup in the work folder
        Put put = Put::Failed;  // whether it reached the backup folder
        QString putWhy;
        QString path;           // where it is in the backup folder
        // 0.111.0: the drive that has too little room ("" when none): `tight` names the folder, the numbers as they were
        QString tight;
        Space space;
        qint64 needed = 0, spare = 0;
        bool dropped = false;   // not even kept in the work folder
    } res;
    std::atomic<qint64> done{0};
    std::atomic<bool> cancel{false};
    // 0.70.0 (audit A U-06): packing and checking run in a thread of their own; the window's thread waits with
    // the progress window of the handler (drawn, its Cancel button working, the freeze watchdog fed)
    auto dropPart = [&] {
        if (sealBackup) {
            removePlain(part);
            veil::remove(part);
        } else {
            QFile::remove(part);
        }
    };
    const qint64 everything = sizeOf(display) + (working.isEmpty() ? 0 : sizeOf(working));
    std::atomic<qint64> total{everything};
    const bool asChosen = where == Where::AsChosen;
    const auto storeFonts = [&](fonts::List *list, QString *why = nullptr) {
        fonts::List own;
        return fonts::store(fontHome, fontPlace, dir, id, work + QLatin1String("/notes/fonts-") + id + QLatin1String(".json"), sealedProject, list ? list : &own,
                            why, &cancel);
    };
    const auto sameAsLast = [&](const fonts::List &beside, QString *last) {
        LastNote note;
        if (!readLastNote(lastNoteFile(work, id), &note))
            return false;
        const QString file = QDir(dir).filePath(note.file);
        if (QFileInfo(file).size() != note.size || isIncomplete(note.file))
            return false;
        QSet<QString> leftOut, stored;
        for (const fonts::Font &f : beside.fonts) {
            leftOut.insert(f.path);
            stored.insert(f.file);
        }
        if (stored != note.fonts)
            return false;
        QStringList skipped;
        Packed files = ZipWriter::filesOf(display, folderName, &skipped);
        if (!working.isEmpty())
            files += ZipWriter::filesOf(working, workingName, &skipped);
        if (!skipped.isEmpty())
            return false;
        qsizetype found = 0;
        for (const auto &[inZip, path] : std::as_const(files)) {
            if (leftOut.contains(inZip) || !countsAsChange(inZip))
                continue;
            const QString name = shortNameOf(inZip);
            const auto was = note.files.constFind(name);
            const QFileInfo fi(path);
            if (was == note.files.constEnd() || quint64(fi.size()) != was->size)
                return false;
            ++found;
            const qint64 time = note.times.value(name, -1);
            if (time >= 0 && fi.lastModified().toMSecsSinceEpoch() == time)
                continue;
            ZipWriter::Written now;
            if (!ZipWriter::lookAt(path, &now) || now.size != was->size || now.crc != was->crc)
                return false;
        }
        if (found != note.files.size() || sha256Of(file) != note.sha) // (a file that is gone is a change as well)
            return false;
        *last = file;
        return true;
    };
    // 0.114.0: `beside`: the fonts that lie beside the backups and are left out of this one
    auto pack = [&](const fonts::List &beside) {
        const bool leaves = !beside.fonts.isEmpty();
        QSet<QString> leftOut;
        for (const fonts::Font &f : beside.fonts)
            leftOut.insert(f.path);
        LastNote note;
        const QDateTime begun = QDateTime::currentDateTime();
        // 0.111.0: is there room? (Asked here and not in the window's thread: a network drive that is gone can take its time to
        // answer.) In the work folder the backup is only put together when the backup folder is on another drive: a tenth of the
        // reserve is enough then, so that a small system drive does not keep a large backup drive from being used.
        const Space here = spaceAt(work), there = spaceAt(dir);
        const bool oneDrive = !here.drive.isEmpty() && here.drive == there.drive;
        const qint64 packs = total.load(), needHere = sealBackup ? 2 * packs : packs; // (an encrypted one is made beside the plain ZIP file; when that one is gone, it
                                                                // is put into its own ZIP file: never more than twice the size)
        const qint64 spareHere = asChosen ? 0 : spaceReserve(here.total) / 10;
        if (!leavesFree(here, needHere, spareHere) || (oneDrive && !asChosen && !leavesFree(here, packs, spaceReserve(here.total)))) {
            res.tight = oneDrive ? dir : work;
            res.space = here;
            res.needed = needHere;
            res.spare = oneDrive ? spaceReserve(here.total) : spareHere;
            return;
        }
        {
            // 0.112.0: the ZIP file that an encrypted backup is made of can be read by this program alone (crypto/Veil.h): it lay in the work
            // folder as plain text for that time, on the disk
            ZipWriter zw(sealBackup ? std::unique_ptr<QIODevice>(std::make_unique<veil::File>(part)) : std::make_unique<QFile>(part));
            if (!zw.isOpen()) {
                res.why = zw.errorString();
                return;
            }
            zw.setProgress(&done, &cancel);
            if (leaves) {
                zw.leaveOut(leftOut);
                zw.setComment(fonts::toComment(beside, true));
            }
            if (!asChosen) { // (their times, before they are read)
                Packed files = ZipWriter::filesOf(display, folderName);
                if (!working.isEmpty())
                    files += ZipWriter::filesOf(working, workingName);
                for (const auto &[inZip, path] : std::as_const(files)) {
                    const QDateTime when = QFileInfo(path).lastModified();
                    note.times.insert(shortNameOf(inZip), when.msecsTo(begun) > 3000 ? when.toMSecsSinceEpoch() : -1);
                }
            }
            // a project in Scrivener format: the .scriv is the project; the working copy holds
            // what only this program knows (keywords, collections, styles, objects ...)
            bool ok = zw.addDirectory(display, folderName);
            if (!working.isEmpty() && !zw.cancelled())
                ok = zw.addDirectory(working, workingName) && ok;
            res.skipped = zw.skipped();
            res.cancelled = zw.cancelled();
            if (!zw.close() || !ok) {
                res.why = zw.errorString();
                dropPart();
                return;
            }
            const QHash<QString, ZipWriter::Written> written = zw.written();
            for (auto it = written.constBegin(); it != written.constEnd(); ++it)
                if (countsAsChange(it.key()))
                    note.files.insert(shortNameOf(it.key()), it.value());
        }
        QString why;
        veil::File veiled(part);
        if (sealBackup ? !veiled.open(QIODevice::ReadOnly) || ZipWriter::verify(veiled, &why) < 0 : ZipWriter::verify(part, &why) < 0) {
            veiled.close();
            dropPart();
            res.why = why;
            return;
        }
        // 0.65.0 (audit F03): a backup with files missing says so in its name, and never counts as one of the backups
        // to keep: older complete backups are deleted only after a complete one
        QString finished = name;
        if (!res.skipped.isEmpty()) {
            const QString base = numbered;
            finished = base + QLatin1String(" (incomplete)") + ext;
            for (int n = 2; taken(finished) && n < 100; ++n)
                finished = base + QStringLiteral(" (incomplete %1)").arg(n) + ext;
        }
        // 0.111.0: one backup after the other from here on: another one that is being made (by this program or by another one of
        // this device) would take this finished file for one that waits
        QLockFile turn(work + QLatin1String("/put.lock"));
        turn.setStaleLockTime(0);
        QElapsedTimer waited;
        waited.start();
        while (!turn.tryLock(50)) {
            if (cancel.load()) {
                veiled.close();
                dropPart();
                res.cancelled = true;
                return;
            }
            if (turn.error() != QLockFile::LockFailedError || waited.elapsed() > 120000)
                break;
        }
        res.staged = QDir(work).filePath(finished);
        if (sealBackup) {
            // 0.99.0: encrypted from the checked ZIP file; then the backup's own check of what was written: decrypted again
            // and compared with the ZIP file where a recipient's key is unlocked here, else its packets read (whole, not cut
            // off: without the secret key nothing more can be told)
            const QString sealedPart = res.staged + QLatin1String(lockedKey.isEmpty() ? ".part" : ".locked.part"); // (never the name of the plain one)
            QByteArray plainSha;
            {
                QCryptographicHash h(QCryptographicHash::Sha256);
                if (veiled.seek(0) && h.addData(&veiled))
                    plainSha = h.result();
            }
            const crypto::Error e = plainSha.isEmpty() || !veiled.seek(0) ? crypto::Error::Io : sealRing->encryptFrom(veiled, sealedPart, recipients);
            veiled.close();
            dropPart();
            QString checkWhy;
            if (e != crypto::Error::None) {
                checkWhy = QObject::tr("it could not be encrypted: %1").arg(crypto::errorText(e));
            } else if (canCheck) {
                crypto::Error d = crypto::Error::None;
                QByteArray back;
                {
                    crypto::SharedRing ring; // (0.112.0: the window goes on saving while a large backup is checked)
                    back = crypto::KeyRing::device().decryptFileSha256(sealedPart, &d, [&ring] { ring.between(); });
                }
                if (d != crypto::Error::None)
                    checkWhy = QObject::tr("the encrypted backup could not be decrypted again: %1").arg(crypto::errorText(d));
                else if (back != plainSha)
                    checkWhy = QObject::tr("the encrypted backup, decrypted again, differs from the backup");
            } else if (!crypto::isWholeMessage(sealedPart)) {
                // (0.99.0, L6: this is all the check that a project of switch 1 only can make when its key is not unlocked on
                // this computer: the message's packets are whole, but it is not decrypted again; the manual says so)
                checkWhy = QObject::tr("the encrypted backup is not whole");
            }
            if (checkWhy.isEmpty() && !lockedKey.isEmpty()) { // 0.113.0
                const QString box = res.staged + QLatin1String(".box.part");
                ZipWriter zw(box);
                const bool written = zw.isOpen() && (!leaves || zw.setComment(fonts::toComment(beside, false)))
                                     && zw.addFile(QStringLiteral("README.txt"), leaves ? readmeBeside : readme)
                                     && zw.addFile(crypto::projectkeys::recoveryKeyName(), lockedKey, false)
                                     && zw.addFileFromDisk(crypto::projectkeys::lockedBackupName(), sealedPart, false);
                if (!zw.close() || !written) {
                    checkWhy = zw.errorString().isEmpty() ? QObject::tr("the ZIP file could not be written") : zw.errorString();
                } else {
                    { // (the reader keeps a large file open, and Windows gives an open file no other name: it goes before the file is put in place)
                        const ZipReader again(box);
                        if ((!again.check(crypto::projectkeys::lockedBackupName(), &checkWhy) || again.fileData(crypto::projectkeys::recoveryKeyName()) != lockedKey)
                            && checkWhy.isEmpty())
                            checkWhy = QObject::tr("the encrypted backup is not whole");
                    }
                    if (checkWhy.isEmpty() && !savebatch::replace(box, sealedPart))
                        checkWhy = QObject::tr("the encrypted backup is not whole");
                }
                QFile::remove(box);
            }
            if (!checkWhy.isEmpty()) {
                QFile::remove(sealedPart);
                res.why = checkWhy;
                res.staged.clear();
                return;
            }
            if (!savebatch::replace(sealedPart, res.staged)) {
                QFile::remove(sealedPart);
                res.staged.clear();
                return;
            }
        } else if (!savebatch::replace(part, res.staged)) {
            dropPart();
            res.staged.clear();
            return;
        }
        res.packed = true;
        if (!asChosen && res.skipped.isEmpty()) {
            note.sha = sha256Of(res.staged);
            note.size = QFileInfo(res.staged).size();
        }
        // backups that could not be put into the backup folder before go first, oldest first (those of every
        // project: they all belong into this folder)
        bool takes = true;
        // 0.111.0: a file goes into the backup folder only when that leaves the reserve of its drive. On one drive the file is moved
        // and takes no more room: one that waits goes always; the new one was looked at before it was packed, and once more here (the
        // project can be larger than its folder: a link to a folder elsewhere is packed with its files)
        auto roomFor = [&](const QString &file) {
            if (oneDrive && (asChosen || file != res.staged))
                return true;
            const Space now = spaceAt(dir);
            const qint64 size = oneDrive ? 0 : QFileInfo(file).size(), spare = asChosen ? 0 : spaceReserve(now.total);
            if (leavesFree(now, size, spare))
                return true;
            res.tight = dir;
            res.space = now;
            res.needed = size;
            res.spare = spare;
            return false;
        };
        const QStringList waitingOnes = zipsIn(work, backupPatterns(QStringLiteral("*")));
        for (const QString &w : waitingOnes) {
            if (QFileInfo(w).fileName() == finished)
                continue;
            if (!roomFor(w)) {
                takes = false;
                break;
            }
            QString at, whyNot;
            if (putInPlace(w, dir, &at, &whyNot, &cancel) != Put::Done) {
                takes = false;
                break; // the folder does not take them now; the new backup says why
            }
        }
        // 0.91.0: and those that waited for this project's own folder of 0.70.0 to 0.90.4
        for (const QString &fw : std::as_const(formerWork)) {
            if (!takes)
                break;
            const QStringList formerOnes = zipsIn(fw, backupPatterns(QStringLiteral("*")));
            for (const QString &w : formerOnes) {
                if (!roomFor(w)) {
                    takes = false;
                    break;
                }
                QString at, whyNot;
                if (putInPlace(w, dir, &at, &whyNot, &cancel) != Put::Done) {
                    takes = false;
                    break;
                }
            }
            if (takes && QDir(fw).exists()) { // nothing waits there any more: the folder goes with its note
                QFile::remove(fw + QLatin1String("/target.txt"));
                QDir().rmdir(fw);
            }
        }
        // 0.111.0: and this project's that wait for a backup folder chosen before (the writer chose another one, because the drive
        // of that one is full or gone): without this they stayed in the work folder for good
        for (const QString &ow : std::as_const(otherWork)) {
            if (!takes)
                break;
            for (const QString &w : ownBackupsOf(ow, mine, code)) {
                QString at, whyNot;
                if (!roomFor(w) || putInPlace(w, dir, &at, &whyNot, &cancel) != Put::Done) {
                    takes = false;
                    break;
                }
            }
        }
        if (cancel.load()) {
            res.cancelled = true;
            return;
        }
        res.tight.clear(); // (what counts from here on is this backup)
        if (roomFor(res.staged))
            res.put = putInPlace(res.staged, dir, &res.path, &res.putWhy, &cancel);
        if (leaves && QB_TEST_ENV_SET("QB_TEST_FONTS_GONE")) { // (the checks: somebody deletes the folder just now, and it cannot be made again)
            const QString gone = QDir(dir).filePath(beside.folder);
            pathsafety::removeTree(gone);
            QFile f(gone);
            (void)f.open(QIODevice::WriteOnly);
        }
        if (res.put == Put::Cancelled) {
            res.cancelled = true;
        } else if (leaves && (res.put != Put::Done || (!fonts::allThere(dir, beside) && !storeFonts(nullptr)))) {
            // 0.114.0: it waits, or the fonts went meanwhile: it needs them inside
            QFile::remove(res.put == Put::Done ? res.path : res.staged);
            res.again = true;
        } else if (res.put == Put::Done && !asChosen && !note.sha.isEmpty()) {
            note.file = QFileInfo(res.path).fileName();
            for (const fonts::Font &f : beside.fonts)
                note.fonts.insert(f.file);
            writeLastNote(lastNoteFile(work, id), note);
        } else if (res.put != Put::Done && !asChosen) {
            // it waits in the work folder: it stays there, so the reserve of that drive holds
            const Space now = spaceAt(work);
            if (!leavesFree(now, 0, spaceReserve(now.total))) {
                QFile::remove(res.staged);
                res.dropped = true;
                if (res.tight.isEmpty()) {
                    res.tight = work;
                    res.space = now;
                    res.spare = spaceReserve(now.total);
                }
            }
        }
    };
    auto work_ = [&] {
        fonts::List beside;
        if (!asChosen) {
            // (with less room than the backup would need with everything in it, it would wait in the work folder: with its fonts inside then)
            const qint64 ofFonts = fonts::sizeIn(fontHome);
            const Space there = ofFonts > 0 ? spaceAt(dir) : Space();
            QString why;
            if (ofFonts > 0 && leavesFree(there, everything, spaceReserve(there.total)) && storeFonts(&beside, &why) && fonts::toComment(beside, true).size() > 0)
                total.store(everything - ofFonts);
            else
                beside = fonts::List();
            if (!why.isEmpty() && !cancel.load())
                qWarning("Backup: the fonts go into the backup, not beside it: %s", qPrintable(why));
            if (cancel.load()) {
                res.cancelled = true;
                return;
            }
            if (mayFindSame && (ofFonts == 0 || !beside.fonts.isEmpty()) && sameAsLast(beside, &res.path)) {
                res.unchanged = true;
                return;
            }
        }
        pack(beside);
        if (res.again && !res.cancelled) {
            res = Result();
            done.store(0);
            total.store(everything);
            pack(fonts::List());
        }
        // a font that no backup needs any more goes (asked once a day: every backup in the folder is looked at for it)
        if (res.put == Put::Done && !asChosen && keep > 0 && QFileInfo(QDir(dir).filePath(fonts::folderName(id))).isDir()) {
            static QMutex lock;
            static QHash<QString, QDate> asked;
            const QString key = placeKey(dir) + QLatin1Char('|') + id;
            bool now;
            {
                QMutexLocker g(&lock);
                now = asked.value(key) != QDate::currentDate();
                asked.insert(key, QDate::currentDate());
            }
            QSet<QString> inUse;
            for (const fonts::Font &f : std::as_const(beside.fonts))
                inUse.insert(f.file);
            if (now)
                fonts::cleanUp(dir, id, inUse);
        }
    };
    if (progressHandler() || (frozen && frozen->keepAlive)) {
        QThread *t = QThread::create(work_);
        t->start();
        QElapsedTimer clock;
        clock.start();
        const bool shown = progressHandler() && !(frozen && frozen->quiet);
        // (0.111.0: with a frozen view the program goes on meanwhile, also the typing in its windows: they wait 5 ms at most)
        while (!t->wait(frozen && frozen->keepAlive ? 5 : 50)) {
            bool stop = false;
            if (shown && progressHandler())
                progressHandler()(QObject::tr("Backing up \"%1\"...").arg(shownTitle), done.load(), total.load(), &stop);
            if (frozen && frozen->keepAlive)
                frozen->keepAlive();
            if (stop)
                cancel.store(true);
        }
        delete t;
        if (shown && progressHandler())
            progressHandler()(QString(), total.load(), total.load(), nullptr); // done: the progress window goes
    } else {
        work_();
    }
    if (res.cancelled) {
        QFile::remove(part);
        if (!res.staged.isEmpty())
            QFile::remove(res.staged);
        if (error)
            *error = QObject::tr("The backup was cancelled.");
        return false;
    }
    if (res.unchanged) {
        *unchanged = true;
        if (outPath)
            *outPath = res.path;
        return true;
    }
    // 0.111.0: too little room (FullDrive in Backup.h)
    const QString shownFolder = QDir::toNativeSeparators(dir), shownWork = QDir::toNativeSeparators(work);
    if (!res.tight.isEmpty() && asChosen) {
        if (!res.staged.isEmpty())
            QFile::remove(res.staged);
        if (error)
            *error = res.tight == dir
                         ? QObject::tr("The backup does not fit into %1: it needs %2, and %3 are free there. Choose another folder.")
                               .arg(shownFolder, sizeText(res.needed), sizeText(res.space.free))
                         : QObject::tr("The backup does not fit on the drive of the program's work folder %1, where every backup is put "
                                       "together first: it can need %2, and %3 are free there. Delete files you no longer need on this "
                                       "drive.")
                               .arg(shownWork, sizeText(res.needed), sizeText(res.space.free));
        return false;
    }
    if (!asChosen) {
        if (!res.tight.isEmpty()) {
            const bool tell = noteFull(res.tight, mine);
            if (full)
                *full = FullDrive{true, tell, res.tight};
        }
        if (res.packed && !res.dropped)
            noteRoom(work, mine);
        if (res.put == Put::Done)
            noteRoom(dir, mine);
    }
    if (!res.tight.isEmpty() && (!res.packed || res.dropped)) {
        const QString safe = QLatin1String("\n\n") + QObject::tr("No older backup was deleted, and your text is saved.");
        if (error && res.tight == dir)
            *error = QObject::tr("No backup was made: the drive of the backup folder %1 is nearly full. %2 are free there, and the "
                                 "program leaves %3 free. Choose a backup folder on another drive (File > Options > Backup), or delete "
                                 "old backups by hand.")
                         .arg(shownFolder, sizeText(res.space.free), sizeText(res.spare))
                     + safe;
        else if (error && res.packed)
            *error = QObject::tr("No backup was made: it could not be put into the backup folder %1 (%2), and the drive of the program's "
                                 "work folder %3, where it would wait, is nearly full (%4 are free). Choose another backup folder "
                                 "(File > Options > Backup), or delete files you no longer need on this drive.")
                         .arg(shownFolder, res.putWhy, shownWork, sizeText(res.space.free))
                     + safe;
        else if (error)
            *error = QObject::tr("No backup was made: the drive of the program's work folder %1, where every backup is put together "
                                 "first, is nearly full. %2 are free there. Delete files you no longer need on this drive.")
                         .arg(shownWork, sizeText(res.space.free))
                     + safe;
        return false;
    }
    if (!res.packed) {
        QFile::remove(part); // (0.99.0: never a plain ZIP file left of an encrypted backup)
        const QString shown = QDir(work).filePath(name);
        if (error)
            *error = res.why.isEmpty() ? QObject::tr("Could not write the backup %1").arg(shown)
                                       : QObject::tr("Could not write or check the backup %1: %2").arg(shown, res.why);
        return false;
    }
    if (res.put != Put::Done) {
        const QString shownDir = shownFolder;
        if (asChosen) {
            // the writer chose this folder a moment ago and can choose another: nothing is kept for it
            QFile::remove(res.staged);
            if (error)
                *error = QObject::tr("The backup could not be put into %1: %2").arg(shownDir, res.putWhy);
            return false;
        }
        // The backup is whole and stays in the work folder; the next backup into this folder puts it in place. Of
        // those of this project that wait, the same ones stay as in the backup folder.
        for (const QString &f : overdue(work, mine, code, keep, QFileInfo(res.staged).absoluteFilePath(), res.skipped.isEmpty(), true))
            QFile::remove(f);
        if (waiting)
            *waiting = true;
        if (outPath)
            *outPath = res.staged;
        if (error && !res.tight.isEmpty())
            *error = QObject::tr("The drive of the backup folder %1 is nearly full: %2 are free there, and the program leaves %3 free. "
                                 "The new backup is kept in %4 until there is room. Choose another backup folder (File > Options > "
                                 "Backup), or delete old backups by hand.")
                         .arg(shownDir, sizeText(res.space.free), sizeText(res.spare), shownWork)
                     + QLatin1String("\n\n") + QObject::tr("No older backup was deleted, and your text is saved.");
        else if (error)
            *error = QObject::tr("The backup was made, but it could not be put into the backup folder %1: %2\n\nIt is kept "
                                 "in %3, and the next backup will put it in place.")
                         .arg(shownDir, res.putWhy, QDir::toNativeSeparators(work));
        return false;
    }
    const QString path = res.path;
    if (outPath)
        *outPath = path;
    if (error && !res.skipped.isEmpty())
        *error = QObject::tr("The backup is incomplete: %n file(s) could not be read and (is|are) missing from it: %1. Older "
                             "backups were kept.", nullptr, int(res.skipped.size()))
                     .arg(res.skipped.join(QLatin1String(", ")));
    if (keep > 0 && where == Where::BackupFolder) {
        const QString made = QFileInfo(path).absoluteFilePath();
        for (const QString &f : overdue(dir, mine, code, keep, made, res.skipped.isEmpty(), false))
            removeBackupFile(f, cleanupNotes);
        // 0.81.0 (audit of 0.80.0, F-01): the clean-up must have left the new backup in place
        if (!QFileInfo::exists(made)) {
            if (outPath)
                outPath->clear();
            if (error)
                *error = QObject::tr("The new backup %1 is not there after older backups were cleaned up. No backup was made; "
                                     "please make one with File > Back Up > Back Up To...")
                             .arg(QDir::toNativeSeparators(made));
            return false;
        }
    }
    return true;
}

namespace {
QString dueFile() { return dataDir() + QLatin1String("/backups-due.txt"); }
QStringList dueList()
{
    QFile f(dueFile());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
QString placeOf(const QString &projectFile)
{
    const QString canonical = QFileInfo(projectFile).canonicalFilePath();
    return canonical.isEmpty() ? QFileInfo(projectFile).absoluteFilePath() : canonical;
}
} // namespace

bool markDue(const QString &projectFile)
{
    QStringList list = dueList();
    const QString place = placeOf(projectFile);
    if (list.contains(place))
        return true;
    list << place;
    QDir().mkpath(QFileInfo(dueFile()).absolutePath());
    return safesave::writeFile(dueFile(), list.join(QLatin1Char('\n')).toUtf8() + '\n'); // 0.93.0: the result is told
}

bool isDue(const QString &projectFile) { return dueList().contains(placeOf(projectFile)); }

bool clearDue(const QString &projectFile)
{
    QStringList list = dueList();
    if (!list.removeAll(placeOf(projectFile)))
        return false;
    if (list.isEmpty())
        QFile::remove(dueFile());
    else
        safesave::writeFile(dueFile(), list.join(QLatin1Char('\n')).toUtf8() + '\n');
    return true;
}

bool takeDue(const QString &projectFile)
{
    if (!isDue(projectFile))
        return false;
    clearDue(projectFile);
    return true;
}

Locked lockedBackup(const QString &zipFile)
{
    Locked l;
    if (zipFile.endsWith(QLatin1String(".gpg"), Qt::CaseInsensitive))
        return l;
    const ZipReader zr(zipFile);
    const QString inner = crypto::projectkeys::lockedBackupName(), key = crypto::projectkeys::recoveryKeyName();
    if (!zr.isValid() || !zr.fileNames().contains(inner) || !zr.fileNames().contains(key))
        return l;
    l.keyIds = crypto::messageKeyIdsIn(zr.head(inner, 16 * 1024));
    l.recoveryKey = zr.fileData(key);
    crypto::KeyRing ring;
    if (const crypto::ImportReport r = ring.importKeys(l.recoveryKey); r.imported.size() == 1) {
        l.sheet = crypto::projectkeys::sheetNumber(r.imported.first());
        l.id = crypto::projectkeys::projectIdIn(ring.key(r.imported.first()).userId);
    }
    l.is = !l.keyIds.isEmpty();
    return l;
}

// fontDirs: the folders that may have the folder with the fonts in them
static QString restoreFrom(const QString &zipFile, const QString &intoParent, QString *projectFile, QString *error, crypto::Error *kind, const QString &words,
                           const QStringList &fontDirs, QString *fontNote)
{
    if (kind)
        *kind = crypto::Error::None;
    // 0.113.0: the locked backup is taken out of its ZIP file first, and then it is a backup like the others
    const auto shut = [&](crypto::Error e, const QString &why) {
        if (kind)
            *kind = e;
        if (error)
            *error = QObject::tr("%1 could not be decrypted: %2 Nothing was restored.").arg(QDir::toNativeSeparators(zipFile), why);
        return QString();
    };
    if (const Locked box = lockedBackup(zipFile); box.is) {
        crypto::KeyRing own;
        QString why;
        if (!words.isEmpty() && !crypto::projectkeys::unlockRecovery(own, box.recoveryKey, words, nullptr, &why))
            return shut(crypto::Error::WrongPassphrase, why);
        makeWorkFolder(workDirectory());
        const QString id = workDirectory() + QStringLiteral("/restore-") + QUuid::createUuid().toString(QUuid::Id128);
        const QString sealed = id + QStringLiteral("-locked.zip"), plain = id + QStringLiteral(".zip");
        const std::unique_ptr<QLockFile> plainLock = lockPlain(plain), sealedLock = lockPlain(sealed);
        crypto::Error e = crypto::Error::None;
        auto decrypt = [&] {
            if (!ZipReader(zipFile).extractFile(crypto::projectkeys::lockedBackupName(), sealed, &why)) {
                e = crypto::Error::Io;
                return;
            }
            if (!words.isEmpty()) {
                e = own.decryptFile(sealed, plain);
            } else {
                std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
                e = crypto::KeyRing::device().decryptFile(sealed, plain);
            }
            QFile::remove(sealed);
        };
        if (progressHandler()) {
            QThread *t = QThread::create(decrypt);
            t->start();
            while (!t->wait(50)) {
                bool stop = false;
                progressHandler()(QObject::tr("Decrypting \"%1\"...").arg(QFileInfo(zipFile).completeBaseName()), 0, 0, &stop);
            }
            delete t;
            progressHandler()(QString(), 0, 0, nullptr);
        } else {
            decrypt();
        }
        QFile::remove(sealed);
        if (e != crypto::Error::None) {
            removePlain(plain);
            tellPlainLeft();
            return shut(e, why.isEmpty() ? crypto::errorText(e) : why);
        }
        const QString dest = restoreFrom(plain, intoParent, projectFile, error, nullptr, words, fontDirs, fontNote);
        removePlain(plain);
        tellPlainLeft();
        return dest;
    }
    // 0.99.0 (item 113): an encrypted backup is decrypted into the work folder (needs a recipient's secret key, unlocked:
    // the window asks first), restored from there as any backup, and the plain copy goes
    if (zipFile.endsWith(QLatin1String(".gpg"), Qt::CaseInsensitive)) {
        const QString work = workDirectory();
        makeWorkFolder(work);
        const QString plain = work + QStringLiteral("/restore-") + QUuid::createUuid().toString(QUuid::Id128) + QStringLiteral(".zip");
        const std::unique_ptr<QLockFile> plainLock = lockPlain(plain); // item 193
        crypto::Error e = crypto::Error::None;
        auto decrypt = [&] {
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            e = crypto::KeyRing::device().decryptFile(zipFile, plain);
        };
        if (progressHandler()) {
            QThread *t = QThread::create(decrypt);
            t->start();
            while (!t->wait(50)) {
                bool stop = false;
                progressHandler()(QObject::tr("Decrypting \"%1\"...").arg(QFileInfo(zipFile).completeBaseName()), 0, 0, &stop);
            }
            delete t;
            progressHandler()(QString(), 0, 0, nullptr);
        } else {
            decrypt();
        }
        if (e != crypto::Error::None) {
            removePlain(plain);
            tellPlainLeft();
            if (kind)
                *kind = e;
            if (error)
                *error = QObject::tr("%1 could not be decrypted: %2 Nothing was restored.")
                             .arg(QDir::toNativeSeparators(zipFile), crypto::errorText(e));
            return QString();
        }
        const QString dest = restoreFrom(plain, intoParent, projectFile, error, nullptr, QString(), fontDirs, fontNote);
        removePlain(plain);
        tellPlainLeft();
        return dest;
    }
    ZipReader zr(zipFile);
    if (!zr.isValid()) {
        // 0.81.0 (audit of 0.80.0, U-01): the reader knows ZIP64 now (backups of 2 GiB and more, 65,535 files and
        // more), so this is a damaged file; the reason is given, and the way that may still help
        if (error)
            *error = QObject::tr("%1 could not be read as a ZIP file (%2). If the file is whole, an archive program of "
                                 "your system may still unpack it.")
                         .arg(QDir::toNativeSeparators(zipFile), zr.errorString());
        return QString();
    }
    // the backup's first folder is the project (a .scriv or a project folder); a project in Scrivener format
    // has its working copy beside it
    QString top;
    for (const QString &n : zr.fileNames()) {
        const QString first = n.section(QLatin1Char('/'), 0, 0);
        if (!first.isEmpty() && n.contains(QLatin1Char('/'))) {
            top = first;
            break;
        }
    }
    if (top.isEmpty()) {
        if (error)
            *error = QObject::tr("The backup holds no project folder.");
        return QString();
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm"));
    QString dest = QDir(intoParent).filePath(QObject::tr("%1 (restored %2)").arg(QFileInfo(top).completeBaseName(), stamp));
    for (int n = 2; QFileInfo::exists(dest) && n < 100; ++n)
        dest = QDir(intoParent).filePath(QObject::tr("%1 (restored %2, %3)").arg(QFileInfo(top).completeBaseName(), stamp).arg(n));
    // 0.81.0 (audit of 0.80.0, F-02): a restore that cannot fit is not started
    const quint64 needed = zr.totalSize();
    const QStorageInfo disk(intoParent);
    if (disk.isValid() && disk.bytesAvailable() >= 0 && needed > quint64(disk.bytesAvailable())) {
        if (error)
            *error = QObject::tr("The backup needs %1 MB, but only %2 MB are free on the drive of %3. Nothing was restored.")
                         .arg(QLocale().toString(double(needed) / 1e6, 'f', 1), QLocale().toString(double(disk.bytesAvailable()) / 1e6, 'f', 1),
                              QDir::toNativeSeparators(intoParent));
        return QString();
    }
    if (!QDir().mkpath(dest)) {
        if (error)
            *error = QObject::tr("Cannot create %1").arg(QDir::toNativeSeparators(dest));
        return QString();
    }
    // unpacked in a thread of its own, as a backup is made: the window shows the progress and Cancel
    QStringList failed;
    bool unpacked = false;
    std::atomic<qint64> done{0};
    std::atomic<bool> cancel{false};
    zr.setProgress(&done, &cancel);
    auto work = [&] { unpacked = zr.extractAll(dest, &failed); };
    if (progressHandler()) {
        QThread *t = QThread::create(work);
        t->start();
        while (!t->wait(50)) {
            bool stop = false;
            progressHandler()(QObject::tr("Restoring \"%1\"...").arg(QFileInfo(zipFile).completeBaseName()), done.load(),
                              qint64(needed), &stop);
            if (stop)
                cancel.store(true);
        }
        delete t;
        progressHandler()(QString(), qint64(needed), qint64(needed), nullptr);
    } else {
        work();
    }
    if (zr.cancelled()) {
        pathsafety::removeTreeInside(dest, intoParent);
        if (error)
            *error = QObject::tr("The restore was cancelled; the files written so far were removed.");
        return QString();
    }
    if (!unpacked) {
        // 0.81.0 (audit of 0.80.0, F-02, F-03): the files that are missing are named, with the reason
        constexpr int kNamed = 20;
        QStringList named = failed.mid(0, kNamed);
        if (failed.size() > kNamed)
            named << QObject::tr("and %n more", nullptr, int(failed.size() - kNamed));
        if (error)
            *error = QObject::tr("Not every file of the backup could be restored into %1. Not restored (%n):\n%2", nullptr,
                                 int(failed.size()))
                         .arg(QDir::toNativeSeparators(dest), named.join(QLatin1Char('\n')));
        // what was written stays: the writer can look at it
    }
    // 0.114.0: the fonts that lie beside the backup
    if (const fonts::List beside = fonts::fromComment(zr.comment()); beside.state == fonts::List::State::Beside) {
        const fonts::Back back = fonts::bringBack(beside, dest, fontDirs);
        if (fontNote)
            *fontNote = fonts::missingText(back, beside.folder);
    }
    const QString projectDir = QDir(dest).filePath(top);
    // 0.92.0: the restored project is a project of its own, with its own backups (not for a .scriv: its ID comes
    // from Scrivener's identifier)
    if (!top.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive) && QDir(projectDir).exists()) {
        // 0.113.0: this device gets access of its own to the project that the words opened (what is written into it is encrypted, also the id)
        if (!words.isEmpty() && !crypto::settingsOf(projectDir).keySet.isEmpty()) {
            crypto::projectkeys::Opened o = crypto::projectkeys::openWithWords(projectDir, words);
            QString why = o.error;
            if ((!o.ok || !crypto::projectkeys::writeFiles(projectDir, o.files, &why)) && error)
                *error = why;
        } else if (!crypto::settingsOf(projectDir).keySet.isEmpty()) {
            crypto::projectkeys::open(projectDir);
        }
        giveNewId(projectDir);
        // 0.99.0 (Live Sync): a restored backup is a project of its own, never a second copy of a shared one: whatever of
        // Live Sync's identity and state a ZIP file might hold (a hand-made one) does not stay
        for (const char *name : {"livesync", "livesync-local"})
            if (QFileInfo(projectDir + QLatin1Char('/') + QLatin1String(name)).exists())
                pathsafety::removeTreeInside(projectDir + QLatin1Char('/') + QLatin1String(name), projectDir);
        QFile::remove(projectDir + QStringLiteral("/livesync-replica.json"));
    }
    if (projectFile) {
        if (top.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) {
            *projectFile = projectDir;
        } else {
            const QStringList qbx = QDir(projectDir).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX)}, QDir::Files);
            *projectFile = qbx.isEmpty() ? QString() : QDir(projectDir).filePath(qbx.first());
        }
    }
    return dest;
}

QString restore(const QString &zipFile, const QString &intoParent, QString *projectFile, QString *error, crypto::Error *kind, const QString &words,
                QString *fontNote, const QString &alsoIn)
{
    if (fontNote)
        fontNote->clear();
    return restoreFrom(zipFile, intoParent, projectFile, error, kind, words, {QFileInfo(zipFile).absolutePath(), alsoIn}, fontNote);
}

} // namespace backup
} // namespace qb
