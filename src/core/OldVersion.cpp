#include "core/OldVersion.h"

#include "core/Backup.h"
#include "core/PathSafety.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QSaveFile>
#include <QThread>

namespace qb {
namespace oldversion {

namespace {

constexpr int kRounds = 30;      // looks at the folder until nothing changed any more
constexpr int kRoundWait = 200;  // ms between them

QString say(const char *text) { return QCoreApplication::translate("qb::oldversion", text); }

struct Stamp {
    qint64 size = 0, time = 0;
    bool operator==(const Stamp &o) const { return size == o.size && time == o.time; }
};

QMap<QString, Stamp> look(const QString &folder)
{
    QMap<QString, Stamp> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString rel = fi.absoluteFilePath().mid(folder.size() + 1);
        if (!leftOut(rel))
            m.insert(rel, {fi.size(), fi.lastModified().toMSecsSinceEpoch()});
    }
    return m;
}

// "" when it is there and the same to the last byte
QString copyOne(const QString &from, const QString &to)
{
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly))
        return QStringLiteral("%1: %2").arg(QFileInfo(from).fileName(), in.errorString());
    QDir().mkpath(QFileInfo(to).absolutePath());
    QSaveFile out(to);
    if (!out.open(QIODevice::WriteOnly))
        return QStringLiteral("%1: %2").arg(QFileInfo(to).fileName(), out.errorString());
    constexpr qint64 kPart = 1024 * 1024;
    while (!in.atEnd()) {
        const QByteArray b = in.read(kPart);
        if (b.isEmpty() || out.write(b) != b.size())
            return QStringLiteral("%1: %2").arg(QFileInfo(from).fileName(), in.error() != QFileDevice::NoError ? in.errorString() : out.errorString());
    }
    if (in.error() != QFileDevice::NoError || !safesave::commit(out))
        return QStringLiteral("%1: %2").arg(QFileInfo(from).fileName(), in.error() != QFileDevice::NoError ? in.errorString() : out.errorString());
    QFile a(from), b(to);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly))
        return QStringLiteral("%1: %2").arg(QFileInfo(to).fileName(), a.isOpen() ? b.errorString() : a.errorString());
    while (true) {
        const QByteArray x = a.read(kPart), y = b.read(kPart);
        if (x != y)
            return say(QT_TRANSLATE_NOOP("qb::oldversion", "The copy of the file %1 is not the same as the file.")).arg(QFileInfo(from).fileName());
        if (x.isEmpty())
            return a.error() == QFileDevice::NoError && b.error() == QFileDevice::NoError ? QString() : QFileInfo(from).fileName();
    }
}

} // namespace

bool leftOut(const QString &rel)
{
    const QString name = rel.mid(rel.lastIndexOf(QLatin1Char('/')) + 1);
    return rel.startsWith(QLatin1String("livesync/")) || rel.startsWith(QLatin1String("livesync-local/")) || rel == QLatin1String("livesync-replica.json")
        || rel == QLatin1String("settings/journal.json") || rel == QLatin1String("settings/lock") || rel.startsWith(QLatin1String("settings/lock-work-"))
        || name == QLatin1String("quillbinder.lock") || name.startsWith(QLatin1String("quillbinder.lock-work-")) || savebatch::isStaged(name);
}

qint64 sizeOf(const QString &folder)
{
    qint64 n = 0;
    for (const Stamp &s : look(QDir::cleanPath(folder)))
        n += s.size;
    return n;
}

QString placeBeside(const QString &folder)
{
    const QFileInfo fi(QDir::cleanPath(folder));
    const QString suffix = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    const QString base = say(QT_TRANSLATE_NOOP("qb::oldversion", "%1 (old version %2)")).arg(fi.completeBaseName(), QDate::currentDate().toString(Qt::ISODate));
    for (int n = 1;; ++n) {
        const QString p = fi.absolutePath() + QLatin1Char('/') + (n == 1 ? base : base + QStringLiteral(" %1").arg(n)) + suffix;
        if (!QFileInfo::exists(p))
            return p;
    }
}

bool putAside(const QString &where, const QString &copy, const std::function<bool(int, int)> &progress, QString *error)
{
    const QString folder = QDir::cleanPath(QFileInfo(where).absoluteFilePath()), part = copy + QStringLiteral(".part");
    const auto fail = [&](const QString &why) {
        if (QFileInfo::exists(part))
            pathsafety::removeTree(part);
        if (error)
            *error = why;
        return false;
    };
    if (QFileInfo::exists(copy))
        return fail(say(QT_TRANSLATE_NOOP("qb::oldversion", "There is a file or folder with the name of the copy already: %1")).arg(copy));
    if (QFileInfo::exists(part) && !pathsafety::removeTree(part)) // (of a try that was cut off)
        return fail(QDir::toNativeSeparators(part));
    QMap<QString, Stamp> now = look(folder), had;
    qint64 bytes = 0;
    for (const Stamp &s : std::as_const(now))
        bytes += s.size;
    if (now.isEmpty())
        return fail(say(QT_TRANSLATE_NOOP("qb::oldversion", "There is nothing to copy.")));
    QDir().mkpath(QFileInfo(copy).absolutePath());
    if (const backup::Space sp = backup::spaceAt(QFileInfo(copy).absolutePath()); sp.total > 0 && sp.free >= 0 && sp.free < bytes + backup::spaceReserve(sp.total))
        return fail(say(QT_TRANSLATE_NOOP("qb::oldversion", "There is not enough space for a copy of the project (%1 MB are needed).")).arg(bytes / 1000000 + 1));
    int done = 0;
    for (int round = 0;; ++round) {
        QString problem;
        for (auto it = now.constBegin(); it != now.constEnd(); ++it) {
            if (had.contains(it.key()) && had.value(it.key()) == it.value())
                continue;
            if (progress && !progress(qMin(done++, int(now.size())), int(now.size())))
                return fail(say(QT_TRANSLATE_NOOP("qb::oldversion", "It was stopped.")));
            // (a file that is replaced or goes away in this moment: the next look sees it)
            if (const QString why = copyOne(folder + QLatin1Char('/') + it.key(), part + QLatin1Char('/') + it.key()); !why.isEmpty()) {
                problem = why;
                had.remove(it.key());
            } else {
                had.insert(it.key(), it.value());
            }
        }
        for (const QString &rel : had.keys())
            if (!now.contains(rel)) {
                QFile::remove(part + QLatin1Char('/') + rel);
                had.remove(rel);
            }
        const QMap<QString, Stamp> next = look(folder);
        if (problem.isEmpty() && next == had && !QFileInfo::exists(folder + QStringLiteral("/settings/journal.json")))
            break;
        if (round >= kRounds)
            return fail(problem.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::oldversion", "The project changed again and again while it was copied. Stop writing on every device for a moment, and try again.")) : problem);
        now = next;
        QThread::msleep(kRoundWait);
    }
    if (progress)
        progress(int(now.size()), int(now.size()));
    // (Windows: a folder cannot get another name while a program, such as a virus scanner, has one of its new files open)
    bool named = QDir().rename(part, copy);
    for (int tries = 0; !named && tries < 25; ++tries) {
        QThread::msleep(kRoundWait);
        named = QDir().rename(part, copy);
    }
    if (!named)
        return fail(say(QT_TRANSLATE_NOOP("qb::oldversion", "The copy could not get its name: %1")).arg(copy));
    savebatch::syncDir(QFileInfo(copy).absolutePath());
    return true;
}

bool remove(const QString &copy, QString *error)
{
    const QFileInfo fi(copy);
    if (copy.isEmpty() || !fi.exists())
        return true;
    if (fi.isSymLink() || !fi.isDir() || QDir(copy).entryList({QStringLiteral("*.qbx")}, QDir::Files).isEmpty() || !QFileInfo::exists(copy + QStringLiteral("/encryption.json"))) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::oldversion", "%1 is not the old version of an encrypted project. Nothing was deleted.")).arg(QDir::toNativeSeparators(copy));
        return false;
    }
    // (Windows: a file stays while another program, such as a virus scanner, reads it)
    bool gone = pathsafety::removeTree(copy);
    for (int tries = 0; !gone && tries < 25; ++tries) {
        QThread::msleep(kRoundWait);
        gone = pathsafety::removeTree(copy);
    }
    if (!gone) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::oldversion", "%1 could not be deleted completely.")).arg(QDir::toNativeSeparators(copy));
        return false;
    }
    return true;
}

} // namespace oldversion
} // namespace qb
