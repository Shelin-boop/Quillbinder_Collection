#include "core/BackupFonts.h"

#include "AppInfo.h"
#include "core/FontFile.h"
#include "core/PathSafety.h"
#include "core/ProjectCheck.h"
#include "core/SafeSave.h"
#include "core/TestSwitches.h"
#include "core/Zip.h"
#include "core/crypto/Vault.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QRegularExpression>
#include <cerrno>
#include <cstring>
#include <unistd.h>

namespace qb {
namespace backup {
namespace fonts {

namespace {
const QString kMark = QStringLiteral("quillbinder-fonts");
constexpr int kFormat = 1;
constexpr qint64 kLookAgainMs = qint64(30) * 24 * 3600 * 1000; // a font in the folder is read again after so long
constexpr const char *kReadme = "README.txt";

QString hexOf(const QByteArray &hash) { return QString::fromLatin1(hash.toHex()); }

// the SHA-256 of a file; "" when it cannot be read whole
QString shaOf(const QString &path, const std::atomic<bool> *cancel)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash h(QCryptographicHash::Sha256);
    QByteArray buf(1 << 20, Qt::Uninitialized);
    qint64 got = 0;
    for (;;) {
        if (cancel && cancel->load())
            return QString();
        const qint64 n = f.read(buf.data(), buf.size());
        if (n < 0)
            return QString();
        if (n == 0)
            break;
        h.addData(QByteArrayView(buf.constData(), n));
        got += n;
    }
    return got == f.size() ? hexOf(h.result()) : QString();
}

// Copies a file under a name that is not there yet, and reads the copy again. `sha`: what both must be
bool copyChecked(const QString &from, const QString &to, const QString &sha, QString *why, const std::atomic<bool> *cancel)
{
    const auto no = [why](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (const QString fake = QB_TEST_ENV("QB_TEST_FONT_COPY_FAILS"); !fake.isEmpty() && to.contains(fake))
        return no(QStringLiteral("QB_TEST_FONT_COPY_FAILS"));
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly))
        return no(in.errorString());
    QFile out(to);
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return no(out.errorString());
    QString bad;
    QByteArray buf(1 << 20, Qt::Uninitialized);
    for (;;) {
        if (cancel && cancel->load()) {
            bad = QObject::tr("cancelled");
            break;
        }
        const qint64 n = in.read(buf.data(), buf.size());
        if (n < 0)
            bad = in.errorString();
        if (n <= 0)
            break;
        if (out.write(buf.constData(), n) != n) {
            bad = out.errorString();
            break;
        }
    }
    if (bad.isEmpty() && !out.flush())
        bad = out.errorString();
    if (bad.isEmpty() && ::fsync(out.handle()) != 0 && errno != EINVAL && errno != ENOTSUP && errno != EOPNOTSUPP && errno != ENOSYS)
        bad = QString::fromLocal8Bit(std::strerror(errno));
    out.close();
    if (bad.isEmpty() && out.error() != QFileDevice::NoError)
        bad = out.errorString();
    if (bad.isEmpty() && shaOf(to, cancel) != sha)
        bad = QObject::tr("the copy differs from the font");
    if (bad.isEmpty())
        return true;
    QFile::remove(to);
    return no(bad);
}

// the names a font has, read once for each file (its bytes are its name)
QStringList familiesOf(const QString &path, const QString &sha)
{
    static QMutex lock;
    static QHash<QString, QStringList> known;
    {
        QMutexLocker g(&lock);
        if (const auto it = known.constFind(sha); it != known.constEnd())
            return *it;
    }
    QByteArray bytes;
    if (!vault::readFile(path, &bytes))
        return {}; // (the key is locked: it is asked again next time)
    const fontfile::Info info = fontfile::inspect(bytes);
    QStringList names = info.families().mid(0, 4);
    QMutexLocker g(&lock);
    known.insert(sha, names);
    return names;
}

QFileInfoList fontsIn(const QString &projectFolder)
{
    QFileInfoList out;
    const QFileInfo dir(projectFolder + QLatin1Char('/') + fontfile::folderName());
    if (!dir.isDir() || pathsafety::isLink(dir))
        return out;
    for (const QFileInfo &fi : QDir(dir.filePath()).entryInfoList(QDir::Files, QDir::Name))
        if (fontfile::isFontName(fi.fileName()) && !pathsafety::isLink(fi))
            out << fi;
    return out;
}

QJsonObject readNote(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

qint64 stampOf(const QFileInfo &fi) { return fi.lastModified().toMSecsSinceEpoch(); }

void writeReadme(const QString &folder, const QString &projectId, bool encrypted)
{
    QStringList p;
    p << QObject::tr("FONTS OF THE BACKUPS OF PROJECT #%1").arg(projectId);
    p << QObject::tr("The backups beside this folder with #%1 in their names leave the fonts of the project out and take them from here, so that the "
                     "same font files do not lie in every backup.")
             .arg(projectId);
    p << QObject::tr("Please do not delete this folder. A backup without it still has every text, but not its fonts. Copy it along when you copy "
                     "a backup to another place, or make a backup that has everything in one file: File > Back Up > Back Up To...");
    p << QObject::tr("%1 takes away by itself what no backup needs any more.").arg(QLatin1String(QB_APP_NAME));
    if (encrypted)
        p << QObject::tr("The fonts of this project are encrypted, like its other files. Restore From Backup and Help > Encryption of Projects > "
                         "Decrypt a Project... decrypt them with the rest.");
    QFile f(folder + QLatin1Char('/') + QLatin1String(kReadme));
    if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        f.write((p.join(QStringLiteral("\n\n")) + QLatin1Char('\n')).toUtf8());
}
} // namespace

QString folderName(const QString &projectId) { return QStringLiteral("Quillbinder fonts #") + projectId; }

bool isFolderName(const QString &name, QString *projectId)
{
    static const QRegularExpression form(QStringLiteral("^Quillbinder fonts #([0-9A-Z]{5})$"));
    const QRegularExpressionMatch m = form.match(name);
    if (m.hasMatch() && projectId)
        *projectId = m.captured(1);
    return m.hasMatch();
}

bool isStoredName(const QString &file)
{
    static const QRegularExpression form(QStringLiteral("^[0-9a-f]{64}\\.(ttf|otf|ttc|otc)$"));
    return form.match(file).hasMatch();
}

QByteArray toComment(const List &list, bool withPaths)
{
    QJsonArray fonts;
    for (const Font &f : list.fonts) {
        QJsonObject o{{QStringLiteral("file"), f.file}};
        if (withPaths) {
            o.insert(QStringLiteral("path"), f.path);
            o.insert(QStringLiteral("size"), f.size);
            if (!f.families.isEmpty())
                o.insert(QStringLiteral("families"), QJsonArray::fromStringList(f.families));
        }
        fonts.append(o);
    }
    const QByteArray json = QJsonDocument(QJsonObject{{kMark, kFormat}, {QStringLiteral("folder"), list.folder}, {QStringLiteral("fonts"), fonts}})
                                .toJson(QJsonDocument::Compact);
    return json.size() > 0xFFFF ? QByteArray() : json;
}

List fromComment(const QByteArray &comment)
{
    List l;
    l.state = List::State::Inside;
    if (!comment.contains(kMark.toLatin1()))
        return l; // (none, or the words of another program)
    l.state = List::State::Unknown;
    const QJsonObject o = QJsonDocument::fromJson(comment).object();
    if (o.value(kMark).toInt() != kFormat)
        return l; // (of a later version)
    const QString folder = o.value(QStringLiteral("folder")).toString();
    if (!isFolderName(folder))
        return l;
    QList<Font> fonts;
    for (const QJsonValue &v : o.value(QStringLiteral("fonts")).toArray()) {
        const QJsonObject e = v.toObject();
        Font f;
        f.file = e.value(QStringLiteral("file")).toString();
        f.path = e.value(QStringLiteral("path")).toString();
        f.size = qint64(e.value(QStringLiteral("size")).toDouble(-1));
        for (const QJsonValue &n : e.value(QStringLiteral("families")).toArray())
            f.families << n.toString();
        if (!isStoredName(f.file))
            return l;
        fonts << f;
    }
    l.state = List::State::Beside;
    l.folder = folder;
    l.fonts = fonts;
    return l;
}

List listOf(const QString &backupFile)
{
    if (backupFile.endsWith(QLatin1String(".gpg"), Qt::CaseInsensitive))
        return List();
    bool ok = false;
    const QByteArray comment = ZipReader::commentOf(backupFile, &ok);
    return ok ? fromComment(comment) : List();
}

qint64 sizeIn(const QString &projectFolder)
{
    qint64 n = 0;
    for (const QFileInfo &fi : fontsIn(projectFolder))
        n += fi.size();
    return n;
}

bool store(const QString &projectFolder, const QString &place, const QString &backupFolder, const QString &projectId, const QString &noteFile,
           bool encrypted, List *list, QString *why, const std::atomic<bool> *cancel)
{
    const auto no = [why](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    list->state = List::State::Beside;
    list->folder = folderName(projectId);
    list->fonts.clear();
    const QFileInfoList files = fontsIn(projectFolder);
    if (files.isEmpty())
        return true;
    if (!isFolderName(list->folder))
        return no(QStringLiteral("no project ID"));
    const QString folder = QDir(backupFolder).filePath(list->folder);
    if (!QDir().mkpath(folder))
        return no(QObject::tr("the folder cannot be created"));
    writeReadme(folder, projectId, encrypted);

    QJsonObject note = readNote(noteFile);
    const QString at = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    if (note.value(QStringLiteral("folder")).toString() != at)
        note = QJsonObject{{QStringLiteral("folder"), at}};
    QJsonObject seen = note.value(QStringLiteral("seen")).toObject(), stored = note.value(QStringLiteral("stored")).toObject(), seenNow, storedNow;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool good = true;
    QString bad;
    for (const QFileInfo &fi : files) {
        // what it is called there: its bytes
        const QJsonObject s = seen.value(fi.fileName()).toObject();
        QString sha = s.value(QStringLiteral("sha")).toString();
        if (sha.isEmpty() || qint64(s.value(QStringLiteral("size")).toDouble(-1)) != fi.size() || qint64(s.value(QStringLiteral("time")).toDouble(-1)) != stampOf(fi))
            sha = shaOf(fi.filePath(), cancel);
        if (sha.isEmpty()) {
            good = false;
            bad = QStringLiteral("%1: not readable").arg(fi.fileName());
            break;
        }
        seenNow.insert(fi.fileName(), QJsonObject{{QStringLiteral("size"), fi.size()}, {QStringLiteral("time"), stampOf(fi)}, {QStringLiteral("sha"), sha}});
        Font font;
        font.file = sha + QLatin1Char('.') + fi.suffix();
        font.path = (place.isEmpty() ? QString() : place + QLatin1Char('/')) + fontfile::folderName() + QLatin1Char('/') + fi.fileName();
        font.size = fi.size();
        font.families = familiesOf(fi.filePath(), sha);

        // is it there, whole?
        const QString target = folder + QLatin1Char('/') + font.file;
        QFileInfo there(target);
        const QJsonObject t = stored.value(font.file).toObject();
        const qint64 checked = qint64(t.value(QStringLiteral("checked")).toDouble(0));
        const bool asBefore = there.isFile() && there.size() == fi.size() && qint64(t.value(QStringLiteral("time")).toDouble(-1)) == stampOf(there);
        qint64 checkedNow = checked;
        if (!asBefore || checked > now || now - checked > kLookAgainMs) {
            bool whole = there.isFile() && there.size() == fi.size() && shaOf(target, cancel) == sha;
            if (!whole && !(cancel && cancel->load())) {
                QString copyWhy;
                if (there.exists() && !QFile::remove(target))
                    copyWhy = QObject::tr("a file of this name is in the way and cannot be removed");
                else
                    whole = copyChecked(fi.filePath(), target, sha, &copyWhy, cancel);
                bad = copyWhy;
            }
            if (!whole) {
                good = false;
                bad = QDir::toNativeSeparators(target) + QStringLiteral(": ") + bad;
                break;
            }
            checkedNow = now;
            there = QFileInfo(target);
        }
        storedNow.insert(font.file, QJsonObject{{QStringLiteral("time"), stampOf(there)}, {QStringLiteral("checked"), checkedNow}});
        list->fonts << font;
    }
    if (good) {
        QJsonObject next = note;
        next.insert(QStringLiteral("seen"), seenNow);
        next.insert(QStringLiteral("stored"), storedNow);
        if (next != note)
            safesave::writeFile(noteFile, QJsonDocument(next).toJson(QJsonDocument::Compact));
        return true;
    }
    list->fonts.clear();
    return no(bad);
}

bool allThere(const QString &backupFolder, const List &list)
{
    const QString folder = QDir(backupFolder).filePath(list.folder) + QLatin1Char('/');
    for (const Font &f : list.fonts)
        if (const QFileInfo fi(folder + f.file); !fi.isFile() || (f.size >= 0 && fi.size() != f.size))
            return false;
    return true;
}

QString find(const Font &font, const QString &folderName, const QStringList &backupFolders)
{
    if (!isStoredName(font.file) || !isFolderName(folderName))
        return QString();
    for (const QString &dir : backupFolders) {
        if (dir.isEmpty())
            continue;
        const QString path = QDir(dir).filePath(folderName) + QLatin1Char('/') + font.file;
        if (const QFileInfo fi(path); fi.isFile() && !pathsafety::isLink(fi) && shaOf(path, nullptr) == font.file.left(64))
            return path;
    }
    return QString();
}

Back bringBack(const List &list, const QString &into, const QStringList &backupFolders)
{
    Back back;
    if (list.state != List::State::Beside)
        return back;
    for (const Font &f : list.fonts) {
        const QString name = f.path.section(QLatin1Char('/'), -1), folder = f.path.section(QLatin1Char('/'), -2, -2);
        if (!pathsafety::isSafeRelative(f.path) || !fontfile::isFontName(name) || folder != fontfile::folderName())
            continue; // (no font of a project: such an entry was not made by this program)
        const QString to = into + QLatin1Char('/') + f.path;
        if (QFileInfo::exists(to))
            continue;
        const QString from = find(f, list.folder, backupFolders);
        if (from.isEmpty()) {
            back.missing << (f.families.isEmpty() ? name : f.families.first());
            continue;
        }
        QString why;
        QDir().mkpath(QFileInfo(to).absolutePath());
        if (copyChecked(from, to, f.file.left(64), &why, nullptr))
            ++back.put;
        else
            back.failed << name + QStringLiteral(": ") + why;
    }
    back.missing.removeDuplicates();
    return back;
}

QString missingText(const Back &back, const QString &folder)
{
    QStringList names = back.missing;
    for (const QString &f : back.failed)
        names << f;
    if (names.isEmpty())
        return QString();
    return QObject::tr("Every text of the backup is there, but these fonts are not: %1. They belong into the folder \"%2\" beside the backup. The "
                       "texts keep the names of their fonts and show in them again on a device that has them.")
        .arg(names.join(QStringLiteral(", ")), folder);
}

QStringList unneeded(const QString &backupFolder, const QString &projectId, QString *why, const QSet<QString> &inUse)
{
    const QString folder = QDir(backupFolder).filePath(folderName(projectId));
    const QDateTime young = QDateTime::currentDateTime().addDays(-kYoungDays);
    QStringList old;
    for (const QFileInfo &fi : QDir(folder).entryInfoList(QDir::Files, QDir::Name))
        if (isStoredName(fi.fileName()) && !inUse.contains(fi.fileName()) && fi.lastModified() < young)
            old << fi.absoluteFilePath();
    if (old.isEmpty())
        return {};
    // every backup of this project, also in a folder inside the backup folder (sorted by hand)
    const QRegularExpression mine(QLatin1Char('#') + QRegularExpression::escape(projectId) + QStringLiteral("(?![0-9A-Z])"));
    QStringList dirs{backupFolder};
    for (const QFileInfo &d : QDir(backupFolder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden))
        if (!isFolderName(d.fileName()))
            dirs << d.absoluteFilePath();
    // ... and those that a cleanup put aside (core/ProjectCleanup.h): they may come back
    for (const QFileInfo &d : QDir(backupFolder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (projectcheck::isAsideFolder(d.fileName()))
            for (QDirIterator it(d.absoluteFilePath(), QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories); it.hasNext();)
                dirs << it.next();
    QSet<QString> needed;
    for (const QString &dir : std::as_const(dirs)) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files | QDir::Hidden)) {
            const QString name = fi.fileName();
            if (!mine.match(name).hasMatch() || !(name.contains(QLatin1String(".zip"), Qt::CaseInsensitive) || name.contains(QLatin1String(".gpg"), Qt::CaseInsensitive)))
                continue;
            const List l = listOf(fi.absoluteFilePath());
            if (l.state == List::State::Unknown) {
                if (why)
                    *why = name;
                return {};
            }
            for (const Font &f : l.fonts)
                needed.insert(f.file);
        }
    }
    old.removeIf([&needed](const QString &f) { return needed.contains(QFileInfo(f).fileName()); });
    return old;
}

int cleanUp(const QString &backupFolder, const QString &projectId, const QSet<QString> &inUse)
{
    int gone = 0;
    for (const QString &f : unneeded(backupFolder, projectId, nullptr, inUse))
        gone += QFile::remove(f) ? 1 : 0;
    if (gone > 0) {
        QDir dir(QDir(backupFolder).filePath(folderName(projectId)));
        if (dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot) == QStringList{QLatin1String(kReadme)}) {
            dir.remove(QLatin1String(kReadme));
            QDir().rmdir(dir.path());
        }
    }
    return gone;
}

} // namespace fonts
} // namespace backup
} // namespace qb
