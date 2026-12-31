// The program's folder was moved: the paths in its data folder follow; see MovedFolder.h.
#include "core/MovedFolder.h"

#include "core/SafeSave.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSettings>
#include <QUuid>
#include <QVariant>

#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace qb {
namespace portable {

namespace {

QString noteOf(const QString &data) { return data + QLatin1String("/place.json"); }
bool same(const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) == 0; }
QString parentOf(const QString &dir) { return dir.contains(QLatin1Char('/')) ? dir.left(dir.lastIndexOf(QLatin1Char('/'))) : QString(); }
bool isDrive(const QString &p) { return p.size() >= 2 && p.at(0).isLetter() && p.at(1) == QLatin1Char(':'); }

// Windows asks for a disk in a window of its own when a drive letter has a reader without a card
struct NoDiskWindow {
#ifdef Q_OS_WIN
    DWORD before = 0;
    NoDiskWindow() { ::SetThreadErrorMode(SEM_FAILCRITICALERRORS, &before); }
    ~NoDiskWindow() { ::SetThreadErrorMode(before, nullptr); }
#endif
};

QJsonObject readObject(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

// `text` with every `from` in it, written with either slash and in any case, as `to`. Only whole names: "E:/Quill" is not in "E:/Quillbinder"
QString replaced(const QString &text, const QString &from, const QString &to, const std::function<bool(const QString &was, const QString &is)> &may = {})
{
    if (from.isEmpty() || text.size() < from.size())
        return text;
    QString plain = text;
    plain.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QString out;
    qsizetype done = 0;
    for (qsizetype at = plain.indexOf(from, 0, Qt::CaseInsensitive); at >= 0; at = plain.indexOf(from, at + 1, Qt::CaseInsensitive)) {
        const qsizetype end = at + from.size();
        if (at < done || (at > 0 && plain.at(at - 1).isLetterOrNumber()) || (end < plain.size() && !QStringLiteral("/\"|;").contains(plain.at(end))))
            continue;
        if (may && !may(plain.mid(at), to + plain.mid(end)))
            continue;
        const bool native = text.mid(at, from.size() + 1).contains(QLatin1Char('\\'));
        out += text.mid(done, at - done) + (native ? QDir::toNativeSeparators(to) : to);
        done = end;
    }
    return done == 0 ? text : out + text.mid(done);
}

using Follow = std::function<QString(const QString &)>;

QJsonValue followed(const QJsonValue &v, const Follow &follow)
{
    if (v.isString())
        return follow(v.toString());
    if (v.isArray()) {
        QJsonArray a;
        for (const QJsonValue &x : v.toArray())
            a << followed(x, follow);
        return a;
    }
    if (v.isObject()) {
        QJsonObject o;
        const QJsonObject was = v.toObject();
        for (auto it = was.begin(); it != was.end(); ++it)
            o.insert(follow(it.key()), followed(it.value(), follow));
        return o;
    }
    return v;
}

QVariant followed(const QVariant &v, const Follow &follow)
{
    switch (v.typeId()) {
    case QMetaType::QString:
        return follow(v.toString());
    case QMetaType::QStringList: {
        QStringList l;
        for (const QString &x : v.toStringList())
            l << follow(x);
        return l;
    }
    case QMetaType::QVariantList: {
        QVariantList l;
        for (const QVariant &x : v.toList())
            l << followed(x, follow);
        return l;
    }
    case QMetaType::QVariantMap: {
        QVariantMap m;
        const QVariantMap was = v.toMap();
        for (auto it = was.begin(); it != was.end(); ++it)
            m.insert(it.key(), followed(it.value(), follow));
        return m;
    }
    default:
        return v;
    }
}

// The files of the data folder that name places. Not the projects in it (they are the same wherever they lie), nor anything that is signed
QStringList filesWithPlaces(const QString &data)
{
    QStringList l;
    for (const char *d : {"", "/livesync", "/keyring", "/keyring/projects"})
        for (const QFileInfo &f : QDir(data + QLatin1String(d)).entryInfoList({QStringLiteral("*.json")}, QDir::Files | QDir::Hidden, QDir::Name))
            if (f.size() < 64 * 1024 * 1024 && f.filePath() != noteOf(data))
                l << f.filePath();
    if (QFileInfo::exists(data + QLatin1String("/backups-due.txt")))
        l << data + QLatin1String("/backups-due.txt");
    QDirIterator it(data + QLatin1String("/settings"), {QStringLiteral("*.ini")}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        l << it.next();
    return l;
}

// *changed: a path in it followed
bool followIn(const QString &file, const Follow &follow, bool *changed)
{
    if (file.endsWith(QLatin1String(".ini"))) {
        QSettings s(file, QSettings::IniFormat);
        for (const QString &k : s.allKeys()) {
            const QVariant was = s.value(k), is = followed(was, follow);
            if (is != was) {
                s.setValue(k, is);
                *changed = true;
            }
        }
        s.sync();
        return s.status() == QSettings::NoError;
    }
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = f.readAll();
    if (f.error() != QFileDevice::NoError)
        return false;
    f.close();
    QByteArray next = raw;
    if (file.endsWith(QLatin1String(".txt"))) {
        QStringList lines = QString::fromUtf8(raw).split(QLatin1Char('\n'));
        for (QString &x : lines)
            x = follow(x);
        next = lines.join(QLatin1Char('\n')).toUtf8();
    } else {
        const QJsonDocument d = QJsonDocument::fromJson(raw);
        if (d.isNull()) // (damaged: whoever reads it deals with that)
            return true;
        const QJsonDocument n = d.isArray() ? QJsonDocument(followed(QJsonValue(d.array()), follow).toArray()) : QJsonDocument(followed(QJsonValue(d.object()), follow).toObject());
        if (n != d)
            next = n.toJson();
    }
    if (next == raw)
        return true;
    *changed = true;
    return safesave::writeFile(file, next);
}

// A data folder from before 0.115 has no note: a joined project that is named at another place, and lies here
QString guessed(const QString &data)
{
    const QString copies = QStringLiteral("/livesync/replicas/");
    for (const QJsonValue &v : readObject(data + QStringLiteral("/livesync/registry.json")).value(QStringLiteral("projects")).toArray()) {
        const QString folder = QDir::cleanPath(QDir::fromNativeSeparators(v.toObject().value(QStringLiteral("folder")).toString()));
        const qsizetype at = folder.lastIndexOf(copies, -1, Qt::CaseInsensitive);
        if (at > 0 && !same(folder.left(at), data) && !QFileInfo::exists(folder) && QFileInfo::exists(data + folder.mid(at)))
            return folder.left(at);
    }
    return QString();
}

} // namespace

QString followedPath(const QString &text, const QString &from, const QString &to)
{
    QString s = replaced(text, from, to);
    if (s != text)
        return s;
    // beside the data folder: only what is there now, and is gone from where it was. (A path to the end of the text)
    const auto went = [](const QString &was, const QString &is) { return !QFileInfo::exists(was) && QFileInfo::exists(is); };
    s = replaced(text, parentOf(from), parentOf(to), went);
    if (s == text && isDrive(from) && isDrive(to) && same(from.mid(2), to.mid(2)))
        s = replaced(text, from.left(2), to.left(2), went);
    return s;
}

FolderMove followMovedData(const QString &dataIn)
{
    FolderMove m;
    const QString data = QDir::cleanPath(QDir(dataIn).absolutePath());
    if (!QFileInfo(data).isDir()) // (the first start: the next one notes the place)
        return m;
    if (const QString was = readObject(noteOf(data)).value(QStringLiteral("data")).toString(); !was.isEmpty() && same(was, data))
        return m;
    const NoDiskWindow quiet;
    QLockFile lock(data + QLatin1String("/place.lock")); // (the window and the service of Live Sync may start together)
    lock.setStaleLockTime(0);
    lock.tryLock(20000);
    const QJsonObject note = readObject(noteOf(data));
    QString was = note.value(QStringLiteral("data")).toString(), id = note.value(QStringLiteral("id")).toString();
    if (!was.isEmpty() && same(was, data))
        return m;
    if (was.isEmpty())
        was = guessed(data);
    if (!was.isEmpty()) {
        m.from = was;
        const bool there = QFileInfo(was).isDir();
        const QString other = there ? readObject(noteOf(was)).value(QStringLiteral("id")).toString() : QString();
        // (without numbers, from before 0.115: a data folder at the old place counts as the same one)
        if (there && (id.isEmpty() ? QFileInfo::exists(was + QLatin1String("/livesync/registry.json")) : other == id)) {
            m.copy = true;
            return m;
        }
        const Follow follow = [&](const QString &s) { return followedPath(s, was, data); };
        for (const QString &f : filesWithPlaces(data)) {
            bool changed = false;
            if (!followIn(f, follow, &changed))
                m.failed << f;
            else if (changed)
                m.files << f;
        }
    }
    if (m.failed.isEmpty())
        safesave::writeFile(noteOf(data), QJsonDocument(QJsonObject{{QStringLiteral("data"), data}, {QStringLiteral("id"), id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : id}}).toJson());
    return m;
}

} // namespace portable
} // namespace qb
