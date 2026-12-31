#include "core/ProjectCleanup.h"

#include "core/Backup.h"
#include "core/BackupFonts.h"
#include "core/BinderItem.h"
#include "core/OldPassages.h"
#include "core/PathSafety.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/Snapshots.h"
#include "core/collab/Gate.h"
#include "core/collab/PathClass.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>

#include <algorithm>

namespace qb {
namespace cleanup {

namespace pc = projectcheck;
using pc::Area;

namespace {

QString say(const char *text) { return QCoreApplication::translate("qb::cleanup", text); }
QString shown(const QString &path) { return QDir::toNativeSeparators(path); }
QString stamp(const QDateTime &t) { return t.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")); }
QDateTime timeOf(const QJsonValue &v) { return QDateTime::fromString(v.toString(), QStringLiteral("yyyy-MM-ddTHH:mm:ss")); }

// The project belongs to several devices, whether or not they are connected now
bool shared(const Project *p)
{
    return p->isFollower() || QFileInfo::exists(p->folderPath() + QLatin1String("/livesync/authority.json")) || QFileInfo::exists(p->folderPath() + QLatin1String("/livesync-replica.json"));
}

// Of a shared project: the devices have it in common
bool ofAllDevices(const QString &rel)
{
    const collab::PathKind kind = collab::classify(rel).kind;
    return kind != collab::PathKind::DeviceLocal && kind != collab::PathKind::Unknown;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// what may go

QSet<Area> areasThatMayGo(const Project *p)
{
    QSet<Area> l{Area::KeptAside, Area::SyncCopies, Area::Leftovers, Area::LayoutsOld};
    if (!shared(p)) {
        l << Area::LiveSyncKept;
        if (p->scrivenerPath.isEmpty())
            l << Area::PicturesUnused << Area::FontsUnused;
    }
    return l;
}

bool snapshotsMayGo(const Project *p) { return !shared(p) && p->scrivenerPath.isEmpty(); }

QHash<QString, int> onlyPlaceOfFiles(const pc::Result &r, const QStringList &going)
{
    const QSet<QString> goes(going.begin(), going.end());
    QHash<QString, int> stay;
    for (const pc::LostFile &f : r.lostFiles) {
        QString newest;
        for (const pc::Copy &c : r.copies) { // (the newest first)
            if (!f.copies.contains(c.path))
                continue;
            if (!goes.contains(c.path) || stay.contains(c.path)) {
                newest.clear();
                break;
            }
            if (newest.isEmpty())
                newest = c.path;
        }
        if (!newest.isEmpty())
            ++stay[newest];
    }
    // (one that stays for a later file may have the earlier ones as well)
    for (auto it = stay.begin(); it != stay.end(); ++it) {
        int n = 0;
        for (const pc::LostFile &f : r.lostFiles)
            n += f.copies.contains(it.key()) && std::all_of(f.copies.begin(), f.copies.end(), [&](const QString &c) { return goes.contains(c); }) ? 1 : 0;
        it.value() = n;
    }
    return stay;
}

int lostWith(const pc::Result &r, const QStringList &going, qint64 *bytes)
{
    const QSet<QString> goes(going.begin(), going.end());
    int n = 0;
    for (const pc::LostFile &f : r.lostFiles)
        if (std::all_of(f.copies.begin(), f.copies.end(), [&](const QString &c) { return goes.contains(c); })) {
            ++n;
            if (bytes)
                *bytes += f.bytes;
        }
    return n;
}

Wanted suggested(const Project *p, const pc::Result &r, QHash<QString, int> *keeps)
{
    Wanted w;
    w.areas = areasThatMayGo(p);
    if (snapshotsMayGo(p) && 10 * r.thinBytes > r.bytes)
        w.snapshots = Wanted::Thin;
    for (const pc::Copy &c : r.copies)
        if (c.backup && c.rule == pc::Copy::CouldGo && c.state == pc::Copy::Compared && !c.aside && !c.waiting)
            w.backups << c.path;
    const QHash<QString, int> only = onlyPlaceOfFiles(r, w.backups);
    for (auto it = only.cbegin(); it != only.cend(); ++it)
        w.backups.removeAll(it.key());
    if (keeps)
        *keeps = only;
    return w;
}

QList<Thing> thingsOf(const Project *p, const pc::Result &r, const Wanted &w)
{
    QList<Thing> l;
    QSet<QString> unread;
    for (const pc::Problem &x : r.problems)
        if (x.kind == pc::Problem::Unreadable)
            unread << x.file;
    const bool limited = shared(p);
    const auto add = [&](const QString &rel, bool snapshot) {
        if (unread.contains(rel) || !r.state.contains(rel))
            return;
        if (limited && ofAllDevices(rel))
            return;
        Thing t;
        t.folder = p->folderPath();
        t.rel = rel;
        t.path = t.folder + QLatin1Char('/') + rel;
        t.bytes = r.state.value(rel).first;
        t.changed = r.state.value(rel).second;
        t.snapshot = snapshot;
        t.title = snapshot ? r.snapshotTitles.value(rel) : QString();
        l << t;
    };
    const QSet<Area> may = areasThatMayGo(p);
    for (const pc::AreaSum &s : r.areas)
        if (w.areas.contains(s.area) && may.contains(s.area) && pc::couldGo(s.area))
            for (const QString &rel : s.list)
                add(rel, false);
    if (snapshotsMayGo(p)) {
        if (w.snapshots == Wanted::Thin)
            for (const QString &rel : r.thin)
                add(rel, true);
        else if (w.snapshots == Wanted::None)
            for (auto it = r.snapshotTitles.cbegin(); it != r.snapshotTitles.cend(); ++it)
                add(it.key(), true);
    }
    for (const pc::Copy &c : r.copies) {
        if (!w.backups.contains(c.path) || !c.backup || c.aside || c.waiting || c.state != pc::Copy::Compared)
            continue;
        Thing t;
        t.project = false;
        t.path = c.path;
        t.folder = c.folder;
        t.rel = pc::relativeTo(c.folder, c.path);
        t.bytes = c.bytes;
        t.changed = c.changed;
        l << t;
    }
    std::stable_sort(l.begin(), l.end(), [](const Thing &a, const Thing &b) { return a.project != b.project ? a.project : a.path < b.path; });
    return l;
}

// ---------------------------------------------------------------------------------------------------------------------
// the list of a place

namespace {

QString listOf(const QString &place) { return place + QLatin1String("/list.json"); }
QString partOf(const QString &place, const Aside::File &f) { return place + (f.project ? QLatin1String("/project/") : QLatin1String("/backups/")) + f.rel; }
// the folder in which the place lies: ".../<folder>/Quillbinder put aside #ID/<time>"
QString folderOf(const QString &place) { return QFileInfo(QFileInfo(place).absolutePath()).absolutePath(); }
QStringList placesOf(const Aside &a) { return QStringList{a.place} + a.others; }

bool writeList(const Aside &a, QString *error)
{
    static const char *const states[] = {"moving", "aside", "deleting"};
    QJsonArray files;
    for (const Aside::File &f : a.files) {
        QJsonObject o{{QStringLiteral("project"), f.project}, {QStringLiteral("file"), f.rel}, {QStringLiteral("bytes"), f.bytes}};
        if (f.snapshot) {
            o.insert(QStringLiteral("snapshot"), true);
            if (!f.title.isEmpty())
                o.insert(QStringLiteral("title"), f.title);
        }
        files << o;
    }
    QJsonObject o{{QStringLiteral("format"), 1},
                        {QStringLiteral("state"), QLatin1String(states[int(a.state)])},
                        {QStringLiteral("project"), a.projectId},
                        {QStringLiteral("device"), a.device},
                        {QStringLiteral("folder"), a.project},
                        {QStringLiteral("when"), stamp(a.when)},
                        {QStringLiteral("until"), stamp(a.until)},
                        {QStringLiteral("others"), QJsonArray::fromStringList(a.others)},
                        {QStringLiteral("main"), a.main},
                        {QStringLiteral("lost"), a.lost},
                        {QStringLiteral("files"), files}};
    if (a.encrypted)
        o.insert(QStringLiteral("encrypted"), true);
    if (!a.titles.isEmpty())
        o.insert(QStringLiteral("titles"), QString::fromLatin1(a.titles.toBase64()));
    return safesave::writeFile(listOf(a.place), QJsonDocument(o).toJson(), error);
}

} // namespace

qint64 Aside::bytes() const
{
    qint64 n = 0;
    for (const File &f : files)
        n += f.bytes;
    return n;
}

Aside readPlace(const QString &place, QString *why)
{
    Aside a;
    QFile f(listOf(place));
    const auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return Aside();
    };
    if (!f.open(QIODevice::ReadOnly))
        return no(QStringLiteral("%1: %2").arg(shown(f.fileName()), f.errorString()));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString state = o.value(QStringLiteral("state")).toString();
    if (state != QLatin1String("moving") && state != QLatin1String("aside") && state != QLatin1String("deleting"))
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 is damaged.")).arg(shown(f.fileName())));
    a.state = state == QLatin1String("moving") ? Aside::Moving : state == QLatin1String("aside") ? Aside::Done : Aside::Deleting;
    a.projectId = o.value(QStringLiteral("project")).toString();
    a.device = o.value(QStringLiteral("device")).toString();
    a.project = o.value(QStringLiteral("folder")).toString();
    a.when = timeOf(o.value(QStringLiteral("when")));
    a.until = timeOf(o.value(QStringLiteral("until")));
    for (const QJsonValue &v : o.value(QStringLiteral("others")).toArray())
        a.others << v.toString();
    a.main = o.value(QStringLiteral("main")).toString();
    a.lost = o.value(QStringLiteral("lost")).toInt();
    a.encrypted = o.value(QStringLiteral("encrypted")).toBool();
    a.titles = QByteArray::fromBase64(o.value(QStringLiteral("titles")).toString().toLatin1());
    for (const QJsonValue &v : o.value(QStringLiteral("files")).toArray()) {
        const QJsonObject x = v.toObject();
        Aside::File e;
        e.project = x.value(QStringLiteral("project")).toBool();
        e.rel = x.value(QStringLiteral("file")).toString();
        e.bytes = x.value(QStringLiteral("bytes")).toInteger();
        e.snapshot = x.value(QStringLiteral("snapshot")).toBool();
        e.title = x.value(QStringLiteral("title")).toString();
        // (a list that somebody changed must not reach out of its folder)
        const QString clean = QDir::cleanPath(e.rel);
        if (e.rel.isEmpty() || clean != e.rel || QDir::isAbsolutePath(clean) || clean == QLatin1String("..") || clean.startsWith(QLatin1String("../")))
            return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 is damaged.")).arg(shown(f.fileName())));
        a.files << e;
    }
    a.place = place;
    return a;
}

// ---------------------------------------------------------------------------------------------------------------------
// this device's own list

namespace {

QString notesFile() { return dataDir() + QLatin1String("/cleanups.json"); }
QString clean(const QString &folder) { return QDir::cleanPath(QFileInfo(folder).absoluteFilePath()); }
// One name for one place, only for comparing (on Windows it is the long form that nobody types): a link, the letter of a mapped drive, a short name, capitals
QString place(const QString &folder)
{
    const QString real = pathsafety::realPath(folder);
    return real.isEmpty() ? clean(folder) : real;
}
// (the disk is asked only when the names differ: a network drive that is away can take long to answer)
bool samePlace(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    return clean(a).compare(clean(b), cs) == 0 || place(a) == place(b);
}

QList<Noted> readNotes(bool *damaged = nullptr)
{
    QList<Noted> l;
    QFile f(notesFile());
    if (!f.exists())
        return l;
    QJsonParseError e{};
    const QJsonDocument d = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll(), &e) : QJsonDocument();
    if (damaged)
        *damaged = !d.isArray();
    for (const QJsonValue &v : d.array()) {
        const QJsonObject o = v.toObject();
        Noted n;
        n.first = o.value(QStringLiteral("place")).toString();
        n.projectId = o.value(QStringLiteral("id")).toString();
        n.project = o.value(QStringLiteral("project")).toString();
        n.until = timeOf(o.value(QStringLiteral("until")));
        n.moving = o.value(QStringLiteral("moving")).toBool();
        if (!n.first.isEmpty())
            l << n;
    }
    return l;
}

// One cleanup in the list, or out of it. (Its folder's name is its time: the backup folder may have another name now than when it was put aside, such as the
// letter of a drive that is not there any more)
bool note(const Noted &x, bool there, QString *error)
{
    QDir().mkpath(dataDir());
    QLockFile lock(notesFile() + QLatin1String(".lock"));
    lock.setStaleLockTime(0);
    lock.tryLock(5000);
    bool damaged = false;
    QList<Noted> l = readNotes(&damaged);
    if (damaged) // (kept beside it, as with every list that cannot be read)
        QFile::copy(notesFile(), notesFile() + QStringLiteral(".damaged-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    l.erase(std::remove_if(l.begin(), l.end(), [&](const Noted &n) { return n.projectId == x.projectId && QFileInfo(n.first).fileName() == QFileInfo(x.first).fileName(); }), l.end());
    if (there)
        l << x;
    QJsonArray a;
    for (const Noted &n : std::as_const(l))
        a << QJsonObject{{QStringLiteral("place"), n.first}, {QStringLiteral("id"), n.projectId}, {QStringLiteral("project"), n.project}, {QStringLiteral("until"), stamp(n.until)}, {QStringLiteral("moving"), n.moving}};
    if (a.isEmpty())
        return !QFile::exists(notesFile()) || QFile::remove(notesFile());
    return safesave::writeFile(notesFile(), QJsonDocument(a).toJson(), error);
}

} // namespace

QList<Noted> noted(const QString &projectFolder)
{
    QList<Noted> l;
    for (const Noted &n : readNotes())
        if (samePlace(n.project, projectFolder))
            l << n;
    return l;
}

Noted cutOff(const QString &projectFolder)
{
    for (const Noted &n : readNotes())
        if (n.moving && samePlace(n.project, projectFolder))
            return n;
    return Noted();
}

Noted overdue(const QString &projectFolder, const QDateTime &now)
{
    for (const Noted &n : readNotes())
        if (!n.moving && n.until.isValid() && n.until <= now && samePlace(n.project, projectFolder))
            return n;
    return Noted();
}

QList<Aside> asidesIn(const QString &folder, const QString &projectId)
{
    QList<Aside> l;
    const QDir d(QDir(folder).filePath(pc::asideFolderName(projectId)));
    for (const QString &n : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::Reversed))
        if (const Aside a = readPlace(d.filePath(n)); a.isValid() && a.projectId == projectId)
            l << a;
    return l;
}

int cameBack(const QList<Aside> &asides, const QString &projectFolder)
{
    QSet<QString> there;
    for (const Aside &first : asides)
        for (const QString &p : placesOf(first)) {
            const Aside a = p == first.place ? first : readPlace(p);
            if (a.state != Aside::Done)
                continue;
            for (const Aside::File &f : a.files) {
                const QFileInfo at(f.project ? projectFolder + QLatin1Char('/') + f.rel : QDir(folderOf(a.place)).filePath(f.rel));
                if (at.isFile() && at.size() == f.bytes && QFileInfo::exists(partOf(a.place, f)))
                    there << at.filePath();
            }
        }
    return int(there.size());
}

QList<Aside> asidesOf(const QString &projectFolder, const QString &projectId, const QStringList &folders)
{
    QStringList l, seen; // (each folder once, by the name the writer knows)
    const auto add = [&](const QString &folder) {
        if (const QString d = place(folder); !seen.contains(d)) {
            seen << d;
            l << clean(folder);
        }
    };
    for (const QString &f : folders)
        add(f);
    for (const Noted &n : noted(projectFolder))
        add(QFileInfo(QFileInfo(n.first).absolutePath()).absolutePath());
    QList<Aside> all;
    for (const QString &d : std::as_const(l))
        all += asidesIn(d, projectId);
    QSet<QString> firsts;
    for (const Aside &a : std::as_const(all))
        firsts << place(a.place);
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Aside &a) { return !a.main.isEmpty() && firsts.contains(place(a.main)); }), all.end());
    std::stable_sort(all.begin(), all.end(), [](const Aside &a, const Aside &b) { return a.when > b.when; });
    return all;
}

bool forget(const Noted &n, QString *error) { return note(n, false, error); }

// ---------------------------------------------------------------------------------------------------------------------
// moving

namespace {

QByteArray shaOf(const QString &path, qint64 *size)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    *size = 0;
    for (QByteArray part = f.read(1024 * 1024); !part.isEmpty(); part = f.read(1024 * 1024)) {
        h.addData(part);
        *size += part.size();
    }
    return f.error() == QFileDevice::NoError ? h.result() : QByteArray();
}

bool sameBytes(const QString &a, const QString &b)
{
    qint64 na = 0, nb = 0;
    if (QFileInfo(a).size() != QFileInfo(b).size())
        return false;
    const QByteArray x = shaOf(a, &na), y = shaOf(b, &nb);
    return !x.isEmpty() && x == y && na == nb;
}

// One file from here to there, the bytes as they are. On one drive it only gets another name; else it is copied, read again and compared, and only then
// does the original go. Never over a file that is there
bool move(const QString &from, const QString &to, QString *why)
{
    const QString fake = QB_TEST_ENV("QB_TEST_CLEANUP_FAILS"); // (the suites: a part of the name of a file that cannot be moved)
    if (!fake.isEmpty() && from.contains(fake)) {
        *why = QStringLiteral("(a test's switch)");
        return false;
    }
    if (QFileInfo::exists(to)) {
        *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "there is another file with this name"));
        return false;
    }
    if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
        *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "the folder %1 could not be made")).arg(shown(QFileInfo(to).absolutePath()));
        return false;
    }
    if (!QB_TEST_ENV_SET("QB_TEST_CLEANUP_COPIES") && savebatch::replace(from, to))
        return true;
    // another drive
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly)) {
        *why = in.errorString();
        return false;
    }
    const QDateTime changed = QFileInfo(from).lastModified();
    QSaveFile out(to);
    if (!out.open(QIODevice::WriteOnly)) {
        *why = out.errorString();
        return false;
    }
    for (QByteArray part = in.read(1024 * 1024); !part.isEmpty(); part = in.read(1024 * 1024))
        if (safesave::writeRaw(out, part) != part.size())
            break;
    const bool read = in.error() == QFileDevice::NoError && in.atEnd();
    in.close();
    if (!read || !safesave::commit(out)) {
        *why = !read ? in.errorString() : out.errorString();
        out.cancelWriting();
        return false;
    }
    if (!sameBytes(from, to)) {
        QFile::remove(to);
        *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "its copy is not the same"));
        return false;
    }
    if (QFile f(to); f.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
        f.setFileTime(changed, QFileDevice::FileModificationTime);
    QFile original(from);
    if (!original.remove()) { // (it stays where it was, and the copy goes)
        *why = original.errorString();
        QFile::remove(to);
        return false;
    }
    return true;
}

// The key IDs that a file of this project is encrypted to now
QSet<QString> keyIdsAt(const vault::Place &p)
{
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    QSet<QString> l;
    for (const QString &f : p.recipients)
        l << crypto::KeyRing::device().key(f).encryptionFingerprint.right(16).toUpper();
    return l;
}

// The key that a cleanup's files are encrypted to, when this device can open it: the project's key of today and its earlier ones are open anyway, but the
// project may have been decrypted, or encrypted anew, since then. In the window's thread: a key store may ask
void openKeysOf(const Aside &a)
{
    QByteArray head = a.titles.left(16 * 1024);
    for (int i = 0; a.encrypted && head.isEmpty() && i < a.files.size(); ++i)
        if (QFile f(partOf(a.place, a.files.at(i))); a.files.at(i).project && f.open(QIODevice::ReadOnly))
            if (const QByteArray x = f.read(16 * 1024); vault::isSealedData(x))
                head = x;
    if (const QStringList ids = crypto::messageKeyIdsIn(head); !ids.isEmpty() && !crypto::unlockForKeyIds(ids))
        crypto::projectkeys::openForKeyIds(ids);
}

bool opened(QByteArray &data, QString *why)
{
    crypto::Error e = crypto::Error::None;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    const QByteArray plain = crypto::KeyRing::device().decrypt(data, &e, qint64(4) << 30);
    if (e != crypto::Error::None)
        *why = crypto::errorText(e);
    else
        data = plain;
    return e == crypto::Error::None;
}

// A file of the project comes back: as it is, or, when the project was encrypted, decrypted, or given other keys meanwhile, as its files are now. Else a
// decrypted project could not read it any more, an encrypted one had a readable file in it, and a device that was let in later had no key for it
bool moveBack(const Aside &a, const QString &from, const QString &to, QString *why)
{
    const vault::Place there = vault::placeOf(to);
    QFile in(from);
    if (!in.open(QIODevice::ReadOnly)) {
        *why = in.errorString();
        return false;
    }
    const QByteArray head = in.peek(16 * 1024);
    const bool was = a.encrypted && vault::isSealedData(head);
    bool same = was == there.seals() || (a.encrypted && !was); // (a file that was not encrypted in an encrypted project: another program's)
    if (same && was) {
        const QStringList ids = crypto::messageKeyIdsIn(head);
        same = QSet<QString>(ids.begin(), ids.end()) == keyIdsAt(there);
    }
    if (same) {
        in.close();
        return move(from, to, why);
    }
    QByteArray plain = in.readAll();
    const bool read = in.error() == QFileDevice::NoError && plain.size() == in.size();
    in.close();
    if (!read) {
        *why = in.errorString();
        return false;
    }
    if (was && !opened(plain, why))
        return false;
    QByteArray data;
    if (QFileInfo::exists(to)) { // (cut off after the copy, or another file)
        if (!vault::readFile(to, &data) || data != plain) {
            *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "there is another file with this name"));
            return false;
        }
    } else {
        data = plain;
        if (!vault::seal(to, data, why))
            return false;
        QSaveFile out(to);
        if (!QDir().mkpath(QFileInfo(to).absolutePath()) || !out.open(QIODevice::WriteOnly) || safesave::writeRaw(out, data) != data.size() || !safesave::commit(out)) {
            *why = out.errorString();
            return false;
        }
        if (QByteArray back; !vault::readFile(to, &back) || back != plain) {
            QFile::remove(to);
            *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "its copy is not the same"));
            return false;
        }
        const QDateTime changed = QFileInfo(from).lastModified();
        if (QFile f(to); f.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
            f.setFileTime(changed, QFileDevice::FileModificationTime);
    }
    QFile original(from);
    if (!original.remove()) {
        *why = original.errorString();
        return false;
    }
    return true;
}

// The titles of the snapshots of an encrypted project, out of the list and into one encrypted piece of it
bool sealTitles(Aside &a, const QString &projectFolder, QString *why)
{
    const QString as = projectFolder + QLatin1String("/snapshots/titles.json"); // (encrypted as a file there would be; none is written)
    a.encrypted = vault::placeOf(as).reads();
    if (!vault::seals(as))
        return true;
    QJsonObject titles;
    for (Aside::File &f : a.files)
        if (!f.title.isEmpty()) {
            titles.insert(f.rel, f.title);
            f.title.clear();
        }
    if (titles.isEmpty())
        return true;
    QByteArray data = QJsonDocument(titles).toJson(QJsonDocument::Compact);
    if (!vault::seal(as, data, why))
        return false;
    a.titles = data;
    return true;
}

bool openTitles(Aside &a, QString *why)
{
    if (a.titles.isEmpty())
        return true;
    QByteArray data = a.titles;
    if (!opened(data, why))
        return false;
    const QJsonObject titles = QJsonDocument::fromJson(data).object();
    for (Aside::File &f : a.files)
        if (f.title.isEmpty())
            f.title = titles.value(f.rel).toString();
    return true;
}

// The folders of a place that have nothing in them any more
void removeEmpty(const QString &dir)
{
    for (const QString &d : QDir(dir).entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks))
        removeEmpty(dir + QLatin1Char('/') + d);
    QDir().rmdir(dir);
}

QString readmeOf(const QString &aside) { return aside + QLatin1String("/README.txt"); }

// A place with nothing in it: its list goes, and the folder around it when no other cleanup is in it
void endPlace(const QString &place)
{
    removeEmpty(place + QLatin1String("/project"));
    removeEmpty(place + QLatin1String("/backups"));
    const QStringList left = QDir(place).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    if (!left.isEmpty() && left != QStringList{QStringLiteral("list.json")})
        return;
    QFile::remove(listOf(place));
    const QString aside = QFileInfo(place).absolutePath();
    QDir().rmdir(place);
    if (QDir(aside).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot) == QStringList{QStringLiteral("README.txt")})
        QFile::remove(readmeOf(aside));
    QDir().rmdir(aside);
}

} // namespace

Report putAside(const QString &projectFolder, const QString &projectId, const QString &main, const QList<Thing> &things, const QDateTime &now, QString *first, const Progress &progress)
{
    Report r;
    first->clear();
    const auto no = [&](const QString &why) {
        r.error = why;
        return r;
    };
    if (things.isEmpty())
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "Nothing was chosen.")));
    // the places: beside the backups for what lies in the project, and in its own folder for each backup, so that it only gets another name there
    QMap<QString, QList<Thing>> folders;
    const QString home = clean(main);
    QHash<QString, QString> names{{home, home}}; // (a folder with two names is one place: it has one list)
    for (const Thing &t : things) {
        QString &at = names[t.project ? home : clean(t.folder)];
        if (at.isEmpty()) {
            at = clean(t.folder);
            for (auto it = folders.cbegin(); it != folders.cend(); ++it)
                if (samePlace(it.key(), at))
                    at = it.key();
            if (samePlace(home, at))
                at = home;
        }
        folders[at] << t;
    }
    if (!folders.contains(home))
        folders.insert(home, {}); // (it names the others)
    QList<Aside> places;
    QHash<QString, QList<Thing>> thingsAt; // the same as the files of its list
    const QString name = now.toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    for (auto it = folders.cbegin(); it != folders.cend(); ++it) {
        Aside a;
        const QString base = QDir(it.key()).filePath(pc::asideFolderName(projectId));
        a.place = base + QLatin1Char('/') + name;
        for (int n = 2; QFileInfo::exists(a.place); ++n)
            a.place = base + QLatin1Char('/') + name + QStringLiteral(" (%1)").arg(n);
        a.projectId = projectId;
        a.device = backup::deviceCode();
        a.project = projectFolder;
        a.when = now;
        a.until = now.addDays(kDays);
        for (const Thing &t : it.value()) {
            Aside::File f;
            f.project = t.project;
            f.rel = t.rel;
            f.bytes = t.bytes;
            f.snapshot = t.snapshot;
            f.title = t.title;
            a.files << f;
        }
        thingsAt.insert(a.place, it.value());
        if (it.key() == home)
            places.prepend(a);
        else
            places << a;
    }
    for (int i = 1; i < places.size(); ++i) {
        places.first().others << places.at(i).place;
        places[i].main = places.first().place;
    }
    // the lists first: what is about to move, before anything does
    const auto forget = [&] {
        for (const Aside &a : std::as_const(places))
            endPlace(a.place);
    };
    for (Aside &a : places) {
        QString why;
        if (!sealTitles(a, projectFolder, &why)) {
            forget();
            return no(why);
        }
        if (!QDir().mkpath(a.place) || !writeList(a, &why)) {
            forget();
            return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "The folder %1 could not be made or written: %2")).arg(shown(a.place), why));
        }
        const QString readme = readmeOf(QFileInfo(a.place).absolutePath());
        if (!QFileInfo::exists(readme))
            safesave::writeFile(readme, say(QT_TRANSLATE_NOOP("qb::cleanup", "Quillbinder put these files aside when a project was cleaned up (Project > Check and Clean Up...).\n"
                                                                             "Undo the Cleanup... in the same window brings them back.\n"
                                                                             "Please do not change anything in this folder by hand.\n")).toUtf8());
    }
    Noted n;
    n.first = places.first().place;
    n.projectId = projectId;
    n.project = projectFolder;
    n.until = places.first().until;
    n.moving = true;
    QString why;
    if (!note(n, true, &why)) {
        forget();
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "The program's own folder could not be written: %1")).arg(why));
    }
    *first = n.first;
    int done = 0;
    bool stop = false;
    for (Aside &a : places) {
        QList<Aside::File> there;
        const QList<Thing> own = thingsAt.value(a.place);
        for (qsizetype i = 0; i < a.files.size(); ++i) {
            const Aside::File &f = a.files.at(i);
            const Thing &t = own.at(i);
            const QString from = f.project ? projectFolder + QLatin1Char('/') + f.rel : QDir(folderOf(a.place)).filePath(f.rel);
            if (stop || (progress && !progress(done, int(things.size()), from))) {
                stop = true;
                break;
            }
            ++done;
            const QFileInfo fi(from);
            QString reason;
            if (!fi.exists())
                reason = say(QT_TRANSLATE_NOOP("qb::cleanup", "it is not there any more"));
            else if (fi.size() != t.bytes || (t.changed.isValid() && fi.lastModified() != t.changed))
                reason = say(QT_TRANSLATE_NOOP("qb::cleanup", "it was changed meanwhile"));
            else if (!move(from, partOf(a.place, f), &reason))
                reason = reason.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::cleanup", "it could not be moved")) : reason;
            if (reason.isEmpty()) {
                ++r.files;
                r.bytes += f.bytes;
            } else {
                r.left << QStringLiteral("%1: %2").arg(shown(from), reason);
            }
            const QString crash = QB_TEST_ENV("QB_TEST_CLEANUP_CRASH"); // (the suites: the program ends without a word after so many files)
            if (!crash.isEmpty() && r.files >= crash.toInt())
                _exit(77);
            if (reason.isEmpty() || QFileInfo::exists(partOf(a.place, f)))
                there << f;
        }
        if (stop)
            break;
        if (there.size() < a.files.size()) { // the list names what lies there and nothing else (when it cannot be written, it names too much, which does no harm)
            a.files = there;
            writeList(a, &why);
        }
    }
    if (stop)
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped.")));
    r.ok = r.files > 0;
    if (!r.ok) { // nothing lies there, so there is nothing to bring back either
        r.error = say(QT_TRANSLATE_NOOP("qb::cleanup", "No file could be put aside."));
        if (note(n, false, &why)) {
            forget();
            first->clear();
        }
    }
    return r;
}

namespace {

// The lists of a cleanup say what is there now, with this state
bool say_(const QString &first, Aside::State state, const QDateTime &until, QString *error, int lost = -1)
{
    const Aside a = readPlace(first, error);
    if (!a.isValid())
        return false;
    bool ok = true;
    for (int i = int(a.others.size()); i >= 0; --i) { // (the first one last: it speaks for all)
        Aside x = i == 0 ? a : readPlace(a.others.at(i - 1));
        if (!x.isValid())
            continue; // (a folder that cannot be reached now)
        x.state = state;
        if (until.isValid())
            x.until = until;
        if (lost >= 0 && i == 0)
            x.lost = lost;
        if (state == Aside::Done)
            x.files.erase(std::remove_if(x.files.begin(), x.files.end(), [&](const Aside::File &f) { return !QFileInfo::exists(partOf(x.place, f)); }), x.files.end());
        ok = writeList(x, error) && ok;
    }
    Noted n;
    n.first = first;
    n.projectId = a.projectId;
    n.project = a.project;
    n.until = until.isValid() ? until : a.until;
    n.moving = state == Aside::Moving;
    QString why;
    return note(n, true, ok ? error : &why) && ok;
}

} // namespace

bool settle(const QString &first, int lost, QString *error) { return say_(first, Aside::Done, QDateTime(), error, lost); }
bool keepLonger(const QString &first, const QDateTime &now, QString *error)
{
    const QDateTime until = now.addDays(kDays);
    if (readPlace(first).isValid())
        return say_(first, Aside::Done, until, error);
    for (Noted n : readNotes()) // (its folder is out of reach: the question comes again then)
        if (n.first == first) {
            n.until = until;
            return note(n, true, error);
        }
    return true;
}

Report putBack(const QString &first, const QString &projectFolder, const Progress &progress, bool shared)
{
    Report r;
    QString why;
    const Aside main = readPlace(first, &why);
    if (!main.isValid()) {
        r.error = why;
        return r;
    }
    int total = 0, done = 0;
    QList<Aside> places;
    QStringList others;
    for (const QString &p : placesOf(main)) {
        Aside a = p == first ? main : readPlace(p, &why);
        if (!a.isValid()) {
            if (QFileInfo::exists(QFileInfo(p).absolutePath()) && !QFileInfo::exists(p))
                continue; // (it was put back already)
            r.left << QStringLiteral("%1: %2").arg(shown(p), why);
            others << p;
            continue;
        }
        total += int(a.files.size());
        places << a;
    }
    Noted n;
    n.first = first;
    n.projectId = main.projectId;
    n.project = projectFolder;
    n.until = main.until;
    std::reverse(places.begin(), places.end()); // (the first one speaks for all, so it goes last)
    bool stop = false;
    for (Aside &a : places) {
        QList<Aside::File> stay;
        for (const Aside::File &f : std::as_const(a.files)) {
            const QString from = partOf(a.place, f);
            const QString to = f.project ? projectFolder + QLatin1Char('/') + f.rel : QDir(folderOf(a.place)).filePath(f.rel);
            if (stop || (progress && !progress(done, total, to))) {
                stop = true;
                stay << f;
                continue;
            }
            ++done;
            if (shared && f.project && ofAllDevices(f.rel) && QFileInfo::exists(from)) {
                stay << f;
                ++r.waiting;
                continue;
            }
            QString reason;
            if (!QFileInfo::exists(from)) {
                if (!QFileInfo::exists(to))
                    reason = say(QT_TRANSLATE_NOOP("qb::cleanup", "it is not there any more"));
            } else if (QFileInfo::exists(to) && sameBytes(from, to)) { // (cut off after the copy)
                QFile::remove(from);
                ++r.files;
                r.bytes += f.bytes;
            } else if (f.project ? moveBack(a, from, to, &reason) : move(from, to, &reason)) {
                ++r.files;
                r.bytes += f.bytes;
            } else {
                stay << f;
            }
            if (!reason.isEmpty())
                r.left << QStringLiteral("%1: %2").arg(shown(to), reason);
        }
        a.files = stay;
        if (a.place == first)
            a.others = others;
        if (stay.isEmpty() && (a.place != first || others.isEmpty())) {
            if (a.place == first) // (before its list: cut off here, nothing asks for a list that is not there)
                note(n, false, &why);
            endPlace(a.place);
            if (a.place != first)
                others.removeAll(a.place);
        } else {
            if (a.place != first && !others.contains(a.place))
                others << a.place;
            a.state = Aside::Done;
            if (!writeList(a, &why))
                r.left << QStringLiteral("%1: %2").arg(shown(listOf(a.place)), why);
        }
    }
    note(n, QFileInfo::exists(listOf(first)), &why);
    r.ok = !stop && r.left.isEmpty();
    if (stop)
        r.error = say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped."));
    return r;
}

Report deleteForGood(const QString &first, const pc::Result &checked, const Progress &progress)
{
    Report r;
    QString why;
    const Aside main = readPlace(first, &why);
    const auto no = [&](const QString &text) {
        r.error = text;
        return r;
    };
    if (!main.isValid())
        return no(why);
    if (main.state == Aside::Moving)
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "This cleanup was not finished.")));
    QList<Aside> places;
    QStringList others; // those that still have something
    for (const QString &p : placesOf(main)) {
        const Aside a = p == first ? main : readPlace(p, &why);
        if (!a.isValid()) {
            if (QFileInfo::exists(QFileInfo(p).absolutePath()) && !QFileInfo::exists(p))
                continue; // (it is gone already)
            r.left << QStringLiteral("%1: %2").arg(shown(p), why);
            others << p;
            continue;
        }
        if (!checked.aside.contains(p)) // (a second lock: nothing is deleted that was not looked through)
            return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "It was not looked through.")));
        places << a;
    }
    if (!checked.ok || !checked.findings.isEmpty() || !checked.asideUnread.isEmpty())
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "It was not looked through.")));
    for (const pc::Copy &c : checked.copies)
        if (c.aside && c.state != pc::Copy::Compared)
            return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 could not be read: %2")).arg(QFileInfo(c.path).fileName(), c.reason));
    if (!say_(first, Aside::Deleting, QDateTime(), &why))
        return no(why);
    int total = 0, done = 0;
    for (const Aside &a : std::as_const(places))
        total += int(a.files.size());
    Noted n;
    n.first = first;
    n.projectId = main.projectId;
    n.project = main.project;
    n.until = main.until;
    std::reverse(places.begin(), places.end());
    bool stop = false;
    for (Aside &a : places) {
        QList<Aside::File> stay;
        for (const Aside::File &f : std::as_const(a.files)) {
            const QString path = partOf(a.place, f);
            if (stop || (progress && !progress(done, total, path))) {
                stop = true;
                stay << f;
                continue;
            }
            ++done;
            QFile file(path);
            if (!file.exists())
                continue;
            if (file.size() != f.bytes || !file.remove()) {
                stay << f;
                r.left << QStringLiteral("%1: %2").arg(shown(path), file.error() == QFileDevice::NoError ? say(QT_TRANSLATE_NOOP("qb::cleanup", "it was changed meanwhile")) : file.errorString());
                continue;
            }
            ++r.files;
            r.bytes += f.bytes;
        }
        a.files = stay;
        a.state = Aside::Done;
        if (a.place == first)
            a.others = others;
        if (stay.isEmpty() && (a.place != first || others.isEmpty())) {
            if (a.place == first)
                note(n, false, &why);
            endPlace(a.place);
        } else {
            if (a.place != first)
                others << a.place;
            writeList(a, &why);
        }
    }
    note(n, QFileInfo::exists(listOf(first)), &why);
    // the fonts beside the backups that no backup needs any more
    QSet<QString> folders;
    for (const Aside &x : std::as_const(places))
        folders << folderOf(x.place);
    for (const QString &d : std::as_const(folders))
        backup::fonts::cleanUp(d, main.projectId);
    r.ok = !stop && r.left.isEmpty();
    if (stop)
        r.error = say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped."));
    return r;
}

// ---------------------------------------------------------------------------------------------------------------------

void forgetSnapshots(Project *p, const QList<Thing> &things)
{
    QMap<QString, QStringList> gone;
    for (const Thing &t : things)
        if (t.snapshot && !QFileInfo::exists(t.path))
            gone[t.rel.section(QLatin1Char('/'), 1, 1)] << QFileInfo(t.rel).fileName();
    for (auto it = gone.cbegin(); it != gone.cend(); ++it)
        snapshots::changeTitles(p, it.key(), it.value(), {});
}

void rememberSnapshots(Project *p, const QList<Aside::File> &files)
{
    QMap<QString, QMap<QString, QString>> back;
    for (const Aside::File &f : files)
        if (f.snapshot && QFileInfo::exists(p->folderPath() + QLatin1Char('/') + f.rel))
            back[f.rel.section(QLatin1Char('/'), 1, 1)].insert(QFileInfo(f.rel).fileName(), f.title);
    for (auto it = back.cbegin(); it != back.cend(); ++it)
        snapshots::changeTitles(p, it.key(), {}, it.value());
}

QString faultAfter(const pc::Result &before, const pc::Result &after, const QList<Thing> &things, const Report &moved, bool isShared)
{
    if (!after.ok)
        return after.stopped ? say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped.")) : after.error;
    if (!after.asideUnread.isEmpty())
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 cannot be read any more.")).arg(after.asideUnread.first());
    int aside = after.asideFiles;
    for (const pc::Copy &c : after.copies) {
        if (!c.aside)
            continue;
        ++aside;
        if (c.state != pc::Copy::Compared)
            return say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 could not be read: %2")).arg(QFileInfo(c.path).fileName(), c.reason);
    }
    if (aside != moved.files)
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 files were put aside, and %2 are there.")).arg(moved.files).arg(aside);
    QSet<QString> went;
    for (const Thing &t : things)
        if (t.project)
            went << t.rel;
    for (auto it = before.state.cbegin(); it != before.state.cend(); ++it) {
        const QString &rel = it.key();
        if (after.state.contains(rel) || went.contains(rel) || rel.endsWith(QLatin1String(".qbstage")) || rel.startsWith(QLatin1String("settings/lock")) || rel == QLatin1String("settings/journal.json"))
            continue;
        if (isShared && collab::classify(rel).kind != collab::PathKind::Unknown) // (another device may have deleted it)
            continue;
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 is missing in the project.")).arg(shown(rel));
    }
    if (isShared)
        return QString();
    if (after.documents != before.documents || after.words != before.words)
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "The project has %1 documents with %2 words, and had %3 with %4.")).arg(after.documents).arg(after.words).arg(before.documents).arg(before.words);
    if (after.problems.size() > before.problems.size())
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 cannot be read any more.")).arg(shown(after.problems.last().file));
    return QString();
}

// ---------------------------------------------------------------------------------------------------------------------

namespace {

void run(const Steps &s, const std::function<void()> &work)
{
    if (s.aside)
        s.aside(work);
    else
        work();
}

bool until(const Steps &s, const std::function<bool()> &there)
{
    if (there())
        return true;
    if (s.wait)
        return s.wait(there);
    QElapsedTimer t;
    t.start();
    while (!there() && t.elapsed() < 60000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return there();
}

pc::Result lookAgain(const pc::Options &o, const Steps &s)
{
    pc::Result r;
    run(s, [&] {
        r = pc::look(o, [&](pc::Step, int done, int total, const QString &what) { return !s.progress || s.progress(Stage::Count, done, total, what); });
    });
    return r;
}

// The findings go into the collection, and are there when this ends
bool keep(Project *p, const QList<pc::Finding> &findings, const Steps &s, QString *why)
{
    if (findings.isEmpty())
        return true;
    if (s.progress && !s.progress(Stage::Keep, 0, 0, QString())) {
        *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped."));
        return false;
    }
    const QString folder = p->folderPath();
    const QList<oldpassages::Part> parts = oldpassages::partsOf(findings, QDateTime::currentDateTime(), oldpassages::namesIn(folder));
    // (what was compared, not what was meant: each sentence of the findings has to stand in the files that are written)
    QSet<QString> has;
    for (const oldpassages::Part &x : parts) {
        oldpassages::Content c;
        if (!oldpassages::parse(x.json, &c, why))
            return false;
        for (const pc::Finding &f : std::as_const(c.entries))
            for (const pc::Passage &q : f.passages)
                for (const QString &t : q.sentences)
                    has << pc::compared(t);
    }
    for (const pc::Finding &f : findings)
        for (const pc::Passage &q : f.passages)
            for (const QString &t : q.sentences)
                if (!has.contains(pc::compared(t))) {
                    *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "A sentence could not be written into the collection."));
                    return false;
                }
    if (!oldpassages::write(folder, parts, why))
        return false;
    QString missing;
    if (!until(s, [&] { return oldpassages::areThere(folder, parts, &missing); })) {
        *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "%1 is not on the disk as it was written.")).arg(shown(missing));
        return false;
    }
    return true;
}

// A shared project: the device that hosts it has the collection, too. While it does not, nothing goes: this device's copy may be made anew from the host's
bool reachedHost(const Project *p, const Steps &s, QString *why)
{
    if (!p->isFollower() || until(s, [&] { return p->follower()->isWithHost(); }))
        return true;
    *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "The collection \"Old Passages\" did not reach the device that hosts the project. Is it connected?"));
    return false;
}

// Reads everything once more, until every sentence is kept. *why: what is wrong
pc::Result settled(Project *p, const pc::Options &o, const Steps &s, int *passages, QString *why)
{
    pc::Result r;
    for (int n = 0; n < 4; ++n) {
        r = lookAgain(o, s);
        if (!r.ok) {
            *why = r.stopped ? say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped.")) : r.error;
            return r;
        }
        if (r.findings.isEmpty()) {
            reachedHost(p, s, why);
            return r;
        }
        // (another device wrote meanwhile, or a sentence has gone since the look before)
        if (!keep(p, r.findings, s, why))
            return r;
        *passages += int(r.findings.size());
    }
    *why = say(QT_TRANSLATE_NOOP("qb::cleanup", "Not every sentence of the old copies is kept."));
    return r;
}

} // namespace

int waitsForSharing(const Project *p, const QString &first)
{
    int n = 0;
    if (shared(p))
        for (const QString &x : placesOf(first))
            for (const Aside::File &f : readPlace(x).files)
                n += f.project && ofAllDevices(f.rel) ? 1 : 0;
    return n;
}

QStringList placesOf(const QString &first)
{
    const Aside a = readPlace(first);
    return a.isValid() ? placesOf(a) : QStringList{first};
}

QString whyNot(const Project *p, const pc::Result &r)
{
    if (!r.ok)
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "The project was not looked through."));
    for (const pc::Problem &x : r.problems)
        if (x.inUse)
            return r.syncFolder && x.kind == pc::Problem::Unreadable
                ? say(QT_TRANSLATE_NOOP("qb::cleanup", "Not every file of the project can be read. Its folder belongs to a sync program, and some files may lie only on the internet now: start that program, let it finish, and look again. If "
                                                       "that does not help, look under \"Files\": a backup may be needed."))
                : say(QT_TRANSLATE_NOOP("qb::cleanup", "Not every file of the project is in order. Look under \"Files\" first: a backup may be needed to repair it."));
    if (p->isFollower() && p->follower()->isReadOnly())
        return say(QT_TRANSLATE_NOOP("qb::cleanup", "The project is shared, and it cannot be changed here now. It has to be connected."));
    // (0.115.0: also a shared project in the folder of OneDrive or another sync program. 0.114.0 refused it by the folder's name alone, with that program switched off, too. Nothing is lost by it: the
    // collection is with the host before anything goes, and a file that such a program brings back is only there again (cameBack); Live Sync knows an older text by collab/KnownFiles.h)
    return QString();
}

Report undo(Project *p, const QString &first, const Steps &s)
{
    Report r;
    QList<Aside::File> files;
    QString why;
    for (const QString &x : placesOf(first)) {
        Aside a = readPlace(x);
        openKeysOf(a);
        openTitles(a, &why);
        files += a.files;
    }
    const QString folder = p->folderPath();
    const bool isShared = shared(p);
    run(s, [&] {
        r = putBack(first, folder, [&](int done, int total, const QString &what) { return !s.progress || s.progress(Stage::Back, done, total, what); }, isShared);
    });
    rememberSnapshots(p, files);
    if (!why.isEmpty()) {
        r.ok = false;
        r.left << say(QT_TRANSLATE_NOOP("qb::cleanup", "The titles of the snapshots: %1")).arg(why);
    }
    return r;
}

Outcome cleanUp(Project *p, const pc::Options &o, const pc::Result &before, const Wanted &w, const Steps &s)
{
    Outcome out;
    const auto no = [&](const QString &why) {
        out.error = why;
        return out;
    };
    if (const QString why = whyNot(p, before); !why.isEmpty())
        return no(why);
    const QList<Thing> things = thingsOf(p, before, w);
    if (things.isEmpty())
        return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "Nothing was chosen.")));
    const auto told = [&](Stage stage) { return !s.progress || s.progress(stage, 0, 0, QString()); };
    const QString stopped = say(QT_TRANSLATE_NOOP("qb::cleanup", "It was stopped."));
    // 1. a backup, read again and compared (another device may write meanwhile: then once more)
    for (int n = 0; out.backup.isEmpty(); ++n) {
        if (!told(Stage::Backup))
            return no(stopped);
        QString zip, why;
        bool waiting = false;
        if (!backup::backupProject(p, o.backupFolder, 0, &zip, &why, backup::Where::BackupFolder, &waiting) || !why.isEmpty())
            return no(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::cleanup", "The backup could not be made.")) : why);
        bool whole = false;
        run(s, [&] {
            whole = pc::isWhole(o, zip, &why, [&](pc::Step, int done, int total, const QString &what) { return !s.progress || s.progress(Stage::ReadBackup, done, total, what); });
        });
        if (whole)
            out.backup = zip;
        else if (!shared(p) || n == 2 || !told(Stage::ReadBackup))
            return no(say(QT_TRANSLATE_NOOP("qb::cleanup", "The backup that was just made is not the same as the project: %1")).arg(why));
    }
    // 2. the collection
    QString why;
    if (!keep(p, before.findings, s, &why) || !reachedHost(p, s, &why))
        return no(why);
    out.passages = int(before.findings.size());
    // 3. the files
    const QString folder = p->folderPath(), id = o.projectId;
    run(s, [&] {
        out.moved = putAside(folder, id, o.backupFolder, things, QDateTime::currentDateTime(), &out.first, [&](int done, int total, const QString &what) { return !s.progress || s.progress(Stage::Move, done, total, what); });
    });
    forgetSnapshots(p, things);
    // 4. everything once more
    why = out.moved.error;
    if (why.isEmpty()) {
        pc::Options again = o;
        again.aside = placesOf(out.first);
        out.after = settled(p, again, s, &out.passages, &why);
        if (why.isEmpty())
            why = faultAfter(before, out.after, things, out.moved, shared(p));
        QStringList went; // (the backups that went, by the paths of the look before)
        for (const Thing &t : things)
            if (!t.project && !QFileInfo::exists(t.path))
                went << t.path;
        if (why.isEmpty() && settle(out.first, lostWith(before, went), &why)) {
            out.ok = true;
            return out;
        }
    }
    // ... and back
    out.error = why;
    if (!out.first.isEmpty()) {
        Steps quiet = s;
        quiet.progress = [&](Stage stage, int done, int total, const QString &what) { // (this is not stopped any more)
            if (s.progress)
                s.progress(stage, done, total, what);
            return true;
        };
        const Report r = undo(p, out.first, quiet);
        out.back = r.ok;
        if (!r.ok)
            out.error += QLatin1Char('\n') + say(QT_TRANSLATE_NOOP("qb::cleanup", "Not everything could be put back:")) + QLatin1Char('\n') + (r.left.isEmpty() ? QStringList{r.error} : r.left).mid(0, 10).join(QLatin1Char('\n'));
    }
    return out;
}

Outcome deleteAside(Project *p, const pc::Options &o, const QString &first, const Steps &s)
{
    Outcome out;
    out.first = first;
    pc::Options with = o;
    with.aside = placesOf(first);
    QString why;
    out.after = settled(p, with, s, &out.passages, &why);
    if (!why.isEmpty()) {
        out.error = why;
        return out;
    }
    run(s, [&] {
        out.moved = deleteForGood(first, out.after, [&](int done, int total, const QString &what) { return !s.progress || s.progress(Stage::Delete, done, total, what); });
    });
    out.ok = out.moved.ok;
    out.error = out.moved.error.isEmpty() && !out.ok ? out.moved.left.mid(0, 10).join(QLatin1Char('\n')) : out.moved.error;
    return out;
}

} // namespace cleanup
} // namespace qb
