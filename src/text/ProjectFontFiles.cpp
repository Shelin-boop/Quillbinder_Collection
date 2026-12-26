#include "text/ProjectFontFiles.h"

#include "core/crypto/Vault.h"
#include "text/FontFaces.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QSet>

namespace qb {
namespace projectfonts {

namespace {
struct Seen {
    qint64 size = -1, time = 0;
    fontfile::Info info;
};
QHash<QString, Seen> g_seen;        // by path
QSet<QString> g_known;              // the file names given to Qt
QSet<QString> g_families;           // lower case: the families that came with a project

bool sameAsBefore(const QFileInfo &fi)
{
    const auto it = g_seen.constFind(fi.filePath());
    return it != g_seen.constEnd() && it->size == fi.size() && it->time == fi.lastModified().toMSecsSinceEpoch();
}

// reads and checks the file; the bytes only when it is a sound font
QByteArray readChecked(const QFileInfo &fi, fontfile::Info *info)
{
    QByteArray bytes;
    QString why;
    fontfile::Info i;
    // (an encrypted file is a little larger than the font in it)
    if (fi.isSymLink() || fi.size() > fontfile::kMaxBytes + 1024 * 1024 || !vault::readFile(fi.filePath(), &bytes, &why)) {
        i.error = why.isEmpty() ? QStringLiteral("not readable") : why;
        bytes.clear();
        *info = i;
        return bytes; // (not kept: a locked key may be opened later)
    }
    if (!fontfile::check(fi.fileName(), bytes, &why, &i)) {
        i.ok = false;
        i.error = why;
        bytes.clear();
    }
    g_seen.insert(fi.filePath(), Seen{fi.size(), fi.lastModified().toMSecsSinceEpoch(), i});
    *info = i;
    return bytes;
}
} // namespace

Stored look(const QString &path)
{
    const QFileInfo fi(path);
    Stored s;
    s.file = fi.fileName();
    s.path = path;
    s.size = fi.size();
    if (sameAsBefore(fi))
        s.info = g_seen.value(fi.filePath()).info;
    else
        readChecked(fi, &s.info);
    return s;
}

QList<Stored> stored(const QString &folder)
{
    QList<Stored> out;
    const QDir dir(folder + QLatin1Char('/') + fontfile::folderName());
    for (const QString &name : dir.entryList(QDir::Files, QDir::Name))
        if (fontfile::isFontName(name))
            out << look(dir.filePath(name));
    return out;
}

Added add(const QString &path, QString *why)
{
    const QFileInfo fi(path);
    const QString name = fi.fileName();
    if (g_known.contains(name))
        return Added::Already;
    fontfile::Info info;
    QByteArray bytes;
    if (sameAsBefore(fi)) {
        info = g_seen.value(fi.filePath()).info;
        if (!info.ok) {
            if (why)
                *why = info.error;
            return Added::Refused;
        }
    }
    // the system's own font wins: every face is of a family that is here and did not come with a project
    auto systemHas = [](const fontfile::Info &i) {
        for (const fontfile::Face &f : i.faces) {
            bool has = false;
            for (const QString &n : f.families)
                has = has || (QFontDatabase::hasFamily(n) && !cameWithProject(n));
            if (!has)
                return false;
        }
        return true;
    };
    if (info.ok && systemHas(info))
        return Added::SystemHas;
    bytes = readChecked(fi, &info); // the very bytes that are checked are the ones Qt gets
    if (!info.ok || bytes.isEmpty()) {
        if (why)
            *why = info.error;
        return Added::Refused;
    }
    if (systemHas(info))
        return Added::SystemHas;
    const QStringList before = QFontDatabase::families();
    const int id = QFontDatabase::addApplicationFontFromData(bytes);
    if (id < 0) {
        if (why)
            *why = QStringLiteral("the system's font library does not read it");
        g_seen[fi.filePath()].info.ok = false;
        g_seen[fi.filePath()].info.error = QStringLiteral("the system's font library does not read it");
        return Added::Refused;
    }
    g_known.insert(name);
    for (const QString &f : QFontDatabase::applicationFontFamilies(id))
        if (!before.contains(f, Qt::CaseInsensitive))
            g_families.insert(f.toLower());
    return Added::Registered;
}

QStringList addAll(const QString &folder, int budgetMs, QStringList *arrived)
{
    QStringList left;
    const QDir dir(folder + QLatin1Char('/') + fontfile::folderName());
    if (!dir.exists())
        return left;
    QElapsedTimer t;
    t.start();
    bool any = false;
    for (const QString &name : dir.entryList(QDir::Files, QDir::Name)) {
        if (!fontfile::isFontName(name))
            continue;
        const QString path = dir.filePath(name);
        if (t.elapsed() >= budgetMs) {
            left << path;
        } else if (add(path) == Added::Registered) {
            any = true;
            if (arrived)
                *arrived << look(path).info.families();
        }
    }
    if (any)
        fontfaces::fontsAdded(); // (the designs of the new fonts are families of their own before a text is laid out)
    return left;
}

bool cameWithProject(const QString &family)
{
    if (g_families.isEmpty())
        return false;
    const QString f = family.trimmed().toLower();
    if (g_families.contains(f))
        return true;
    // a design that text/FontFaces.h made a family of its own ("Source Serif 4 Display")
    const QHash<QString, QString> made = fontfaces::separatedFamilies();
    for (auto it = made.constBegin(); it != made.constEnd(); ++it)
        if (it.key().toLower() == f)
            return g_families.contains(it.value().toLower());
    return false;
}

QStringList familiesNow(const QStringList &families)
{
    QStringList out = families;
    const QHash<QString, QString> made = fontfaces::separatedFamilies();
    for (auto it = made.constBegin(); it != made.constEnd(); ++it)
        if (families.contains(it.value(), Qt::CaseInsensitive) && !out.contains(it.key(), Qt::CaseInsensitive))
            out << it.key();
    return out;
}

} // namespace projectfonts
} // namespace qb
