#include "core/collab/KnownFiles.h"

#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/SyncSafety.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/PathClass.h"
#include "core/crypto/Vault.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <memory>

namespace qb {
namespace collab {

namespace {
constexpr qsizetype kBefore = 150;     // earlier contents of one file (a text that is saved every few seconds: an evening's; what is older counts as unknown)
constexpr qint64 kLogMost = 256 * 1024;
QString allFile(const QString &file) { return file + QStringLiteral(".json"); }
QString logFile(const QString &file) { return file + QStringLiteral(".log"); }
} // namespace

bool KnownFiles::counts(const QString &path)
{
    switch (classify(path).kind) {
    case PathKind::Marker:
    case PathKind::Font:
    case PathKind::Derived:
    case PathKind::DeviceLocal:
    case PathKind::Internal:
    case PathKind::Unknown: return false;
    default: return true;
    }
}

KnownFiles::KnownFiles(const QString &file) : m_file(file)
{
    QFile f(allFile(file));
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray raw = f.readAll();
        const QJsonObject o = QJsonDocument::fromJson(raw).object();
        if (o.value(QStringLiteral("v")).toInt() == 1) {
            m_new = false;
            m_allSize = raw.size();
            m_run = o.value(QStringLiteral("run")).toInt();
            m_epoch = qint64(o.value(QStringLiteral("epoch")).toDouble(-1));
            m_seq = qint64(o.value(QStringLiteral("seq")).toDouble(-1));
            const QJsonObject files = o.value(QStringLiteral("files")).toObject();
            m_files.reserve(files.size());
            for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
                const QJsonArray a = it.value().toArray();
                Entry e;
                e.sha = a.at(0).toString();
                e.before = a.at(1).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
                e.coming = a.at(2).toString();
                m_files.insert(it.key(), e);
            }
        }
    }
    if (m_new)
        return;
    QFile l(logFile(file));
    if (!l.open(QIODevice::ReadOnly))
        return;
    m_logSize = l.size();
    if (l.readLine().trimmed() != QByteArray::number(m_run)) { // (of a list before this one)
        m_logSize = 0;
        return;
    }
    while (!l.atEnd()) {
        const QByteArray b = l.readLine();
        const QJsonArray a = QJsonDocument::fromJson(b).array(); // (a line that was cut off is none)
        const QString kind = a.at(0).toString(), path = a.at(1).toString(), sha = a.at(2).toString();
        if (kind == QLatin1String("is"))
            note(path, sha);
        else if (kind == QLatin1String("comes"))
            m_files[path].coming = sha;
        else if (kind == QLatin1String("state")) {
            m_epoch = path.toLongLong();
            m_seq = sha.toLongLong();
        }
    }
}

KnownFiles::~KnownFiles() { write(); }

void KnownFiles::remove(const QString &file)
{
    QFile::remove(allFile(file));
    QFile::remove(logFile(file));
}

bool KnownFiles::isOwn(const QString &path, const QString &sha) const
{
    const auto it = m_files.constFind(path);
    return it != m_files.constEnd() && !sha.isEmpty() && (it->sha == sha || it->coming == sha || it->before.contains(brief(sha)));
}

void KnownFiles::note(const QString &path, const QString &sha)
{
    Entry &e = m_files[path];
    e.coming.clear();
    if (e.sha == sha)
        return;
    if (!e.sha.isEmpty()) {
        e.before.removeAll(brief(e.sha));
        e.before << brief(e.sha);
        while (e.before.size() > kBefore)
            e.before.removeFirst();
    }
    e.sha = sha;
}

void KnownFiles::line(const QString &kind, const QString &path, const QString &sha)
{
    m_new = false;
    m_waiting += QJsonDocument(QJsonArray{kind, path, sha}).toJson(QJsonDocument::Compact) + '\n';
}

void KnownFiles::comes(const QString &path, const QString &sha)
{
    if (!counts(path) || sha.isEmpty() || now(path) == sha)
        return;
    m_files[path].coming = sha;
    line(QStringLiteral("comes"), path, sha);
}

void KnownFiles::is(const QString &path, const QString &sha)
{
    if (!counts(path))
        return;
    if (const auto it = m_files.constFind(path); it != m_files.constEnd() ? it->sha == sha && it->coming.isEmpty() : sha.isEmpty())
        return;
    note(path, sha);
    line(QStringLiteral("is"), path, sha);
}

void KnownFiles::follow(const Manifest &all)
{
    QSet<QString> there;
    for (const ManifestEntry &e : all.entries)
        if (counts(e.path)) {
            there.insert(e.path);
            is(e.path, e.sha256);
        }
    const QStringList known = m_files.keys();
    for (const QString &p : known)
        if (!there.contains(p))
            is(p, QString());
    m_new = false;
}

void KnownFiles::stateIs(qint64 epoch, qint64 seq)
{
    if (m_epoch != epoch || m_seq != seq) {
        m_epoch = epoch;
        m_seq = seq;
        line(QStringLiteral("state"), QString::number(epoch), QString::number(seq));
    }
    write();
}

QStringList KnownFiles::below(const QString &prefix) const
{
    QStringList l;
    for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it)
        if (it.key().startsWith(prefix))
            l << it.key();
    return l;
}

KnownFiles::Strangers KnownFiles::compare(const Manifest &here, const QStringList &only) const
{
    Strangers s;
    const auto look = [&](const QString &path, const QString &sha) {
        const auto it = m_files.constFind(path);
        const bool known = it != m_files.constEnd();
        if (sha.isEmpty()) {
            if (known && !it->sha.isEmpty())
                s.gone << path;
        } else if (!known) {
            s.other << path;
        } else if (it->sha != sha && it->coming != sha) {
            (it->before.contains(brief(sha)) ? s.older : s.other) << path;
        }
    };
    if (!only.isEmpty()) {
        for (const QString &p : only)
            if (counts(p)) {
                const ManifestEntry *e = here.find(p);
                look(p, e ? e->sha256 : QString());
            }
        return s;
    }
    QSet<QString> there;
    for (const ManifestEntry &e : here.entries)
        if (counts(e.path)) {
            there.insert(e.path);
            look(e.path, e.sha256);
        }
    for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it)
        if (!there.contains(it.key()))
            look(it.key(), QString());
    s.gone.sort();
    return s;
}

namespace {
// The project file, a text, notes, a mind map, a document's file: the program gives them their names itself, so "text-LAPTOP.rtf" beside a "text.rtf" is never one of
// its own. (Of a picture, an object, a tool's data, or a file in settings nobody can say that: "notes-2.json" beside "notes.json" may be the writer's.)
bool hasFixedName(PathKind k)
{
    return k == PathKind::Index || k == PathKind::Text || k == PathKind::Notes || k == PathKind::MindMap || k == PathKind::MediaFile;
}
// the files that are nothing without a document in the binder; the ids of the others (objects, a tool's data) are not in it
bool belongsToDocument(PathKind k)
{
    return k == PathKind::Text || k == PathKind::Notes || k == PathKind::MindMap || k == PathKind::MediaFile || k == PathKind::DocPicture;
}

// moves the file into settings/conflicts, under its own name ("" = that did not work. Windows: a file that another program has open cannot be moved;
// savebatch::replace tries for 3 s)
QString moveAside(const QString &folder, const QString &path)
{
    const QString dir = folder + QStringLiteral("/settings/conflicts");
    QString name = path;
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    const int dot = int(name.lastIndexOf(QLatin1Char('.')));
    QString to = dir + QLatin1Char('/') + name;
    for (int n = 2; QFileInfo::exists(to); ++n)
        to = dir + QLatin1Char('/') + name.left(dot) + QStringLiteral(" (%1)").arg(n) + name.mid(dot);
    return QDir().mkpath(dir) && savebatch::replace(folder + QLatin1Char('/') + path, to) ? to : QString();
}
} // namespace

QString KnownFiles::keep(const QString &folder, const QString &path)
{
    QString what = path.left(path.lastIndexOf(QLatin1Char('.')));
    what.replace(QLatin1Char('/'), QLatin1Char('-'));
    return syncsafe::keepCopy(folder + QLatin1Char('/') + path, folder + QStringLiteral("/settings"), what);
}

bool KnownFiles::look(const QString &folder, const QString &hashes, const QStringList &docs, Manifest *here, Strangers *found, const Mine &mine) const
{
    *found = Strangers();
    *here = Manifest();
    QStringList only;
    if (docs.isEmpty()) {
        if (!Manifest::scan(folder, hashes, {}, here))
            return false;
    } else {
        for (const QString &doc : docs) {
            const QString place = QStringLiteral("content/") + doc;
            only << below(place + QLatin1Char('/'));
            QDirIterator it(folder + QLatin1Char('/') + place, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString abs = it.next();
                ManifestEntry e;
                e.path = QDir(folder).relativeFilePath(abs);
                if (!classify(e.path).replicated())
                    continue;
                e.sha256 = Manifest::fileSha256(abs, &e.size);
                if (e.sha256.isEmpty())
                    return false;
                only << e.path;
                here->entries << e;
            }
        }
        only.removeDuplicates();
        if (only.isEmpty())
            return true;
        std::sort(here->entries.begin(), here->entries.end(), [](const ManifestEntry &a, const ManifestEntry &b) { return a.path < b.path; });
    }
    *found = compare(*here, only);
    const QStringList other = found->other;
    std::unique_ptr<IndexParts> index; // (read when it is needed)
    for (const QString &path : other) {
        const PathInfo info = classify(path);
        if (knows(path) || info.kind == PathKind::Snapshot)
            continue;
        const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
        const QString place = path.left(slash + 1), name = path.mid(slash + 1);
        const QStringList beside = below(place);
        bool aside = false, fixed = false;
        for (const QString &p : beside)
            if (p.indexOf(QLatin1Char('/'), place.size()) < 0 && !now(p).isEmpty() && syncsafe::isCopyNameOf(name, p.mid(place.size()))) {
                aside = true;
                fixed = fixed || hasFixedName(classify(p).kind);
            }
        if (info.kind == PathKind::ToolData) // (a tool names its files as it likes, "old-passages.json" beside "old.json": a copy more loses nothing)
            aside = false;
        if (!fixed && mine) {
            const ManifestEntry *e = here->find(path);
            if (mine(path, e ? e->sha256 : QString()))
                continue;
        }
        if (!aside && (belongsToDocument(info.kind) || info.kind == PathKind::Conflict)) {
            if (!index) {
                QByteArray b;
                if (const QString n = syncsafe::projectFileIn(folder); n.isEmpty() || !vault::readFile(folder + QLatin1Char('/') + n, &b))
                    return false;
                index = std::make_unique<IndexParts>(b);
            }
            aside = index->isValid() && !index->has(info.id);
        }
        if (!aside)
            continue;
        const QString to = moveAside(folder, path);
        if (to.isEmpty()) // (Windows: it stays where it is and is not taken for a file of the project; the next look has it again)
            found->held << path;
        else
            found->aside << to;
        found->other.removeAll(path);
        here->entries.removeIf([&](const ManifestEntry &e) { return e.path == path; });
    }
    return true;
}

void KnownFiles::take(const Strangers &found, const Manifest &here)
{
    for (const QString &path : found.older + found.other)
        if (const ManifestEntry *e = here.find(path))
            is(path, e->sha256);
    for (const QString &path : found.other)
        if (const ManifestEntry *e = here.find(path))
            m_strange.insert(path, e->sha256);
    for (const QString &path : found.gone)
        is(path, QString());
    write();
}

bool KnownFiles::isStrange(const QString &doc, const Manifest &here) const
{
    for (auto it = m_strange.constBegin(); it != m_strange.constEnd(); ++it)
        if (const ManifestEntry *e = here.find(it.key()); e && e->sha256 == it.value() && classify(it.key()).id == doc)
            return true;
    return false;
}

QStringList KnownFiles::keysOf(const QStringList &paths, const QString &folder, const VersionMap &versions)
{
    QStringList keys;
    for (const QString &path : paths) {
        const PathInfo info = classify(path);
        if (info.kind != PathKind::Index) {
            if (info.capturable())
                keys << fileKey(path);
            continue;
        }
        keys << allKeys(IndexParts(vault::readOrEmpty(folder + QLatin1Char('/') + path)), {});
        const QStringList known = versions.keys();
        for (const QString &k : known)
            if (!k.startsWith(QLatin1String("f:")))
                keys << k;
    }
    keys.removeDuplicates();
    return keys;
}

void KnownFiles::write()
{
    if (m_waiting.isEmpty())
        return;
    if (m_allSize == 0 || m_failed || m_logSize + m_waiting.size() > qMax(kLogMost, m_allSize)) {
        writeAll();
        return;
    }
    QFile f(logFile(m_file));
    const bool begins = m_logSize == 0;
    if (!f.open(begins ? QIODevice::WriteOnly | QIODevice::Truncate : QIODevice::WriteOnly | QIODevice::Append)) {
        m_failed = true; // (the whole list the next time)
        return;
    }
    const QByteArray b = (begins ? QByteArray::number(m_run) + '\n' : QByteArray()) + m_waiting;
    if (f.write(b) != b.size() || !f.flush()) {
        m_failed = true;
        return;
    }
    m_logSize = f.size();
    m_waiting.clear();
}

void KnownFiles::writeAll()
{
    QJsonObject files;
    for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it) {
        QJsonArray a{it->sha, it->before.join(QLatin1Char(' '))};
        if (!it->coming.isEmpty())
            a.append(it->coming);
        files.insert(it.key(), a);
    }
    const QByteArray b = QJsonDocument(QJsonObject{{QStringLiteral("v"), 1}, {QStringLiteral("run"), m_run + 1}, {QStringLiteral("epoch"), double(m_epoch)},
                                                   {QStringLiteral("seq"), double(m_seq)}, {QStringLiteral("files"), files}})
                             .toJson(QJsonDocument::Compact);
    if (!safesave::writeFile(allFile(m_file), b)) {
        m_failed = true;
        return;
    }
    ++m_run;
    m_allSize = b.size();
    m_logSize = 0;
    m_waiting.clear();
    m_failed = false;
    QFile::remove(logFile(m_file)); // (one that stays names another run)
}

} // namespace collab
} // namespace qb
