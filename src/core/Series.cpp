#include "core/Series.h"

#include "core/Objects.h"
#include "core/PathSafety.h"
#include "core/ProjectTypes.h"
#include "core/SafeSave.h"
#include "core/SaveBatch.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <algorithm>

namespace qb {
namespace series {

using objects::FieldDef;
using objects::FieldType;
using objects::Object;

namespace {

constexpr int kFormat = 1;
constexpr int kMostLines = 100;              // of the history of one value
constexpr int kMostEarlier = 10;             // earlier values of one field
constexpr qsizetype kMostEarlierBytes = 60 * 1024; // ... of one sheet
constexpr auto kHeadFile = "series";

const QString kName = QStringLiteral("name"), kColor = QStringLiteral("color"), kGone = QStringLiteral("gone");
const QString kOut = QStringLiteral("out"), kDeleted = QStringLiteral("deleted");

QString fieldKey(const QString &id) { return QStringLiteral("f:") + id; }
QString ownSlot(const QString &book, const QString &key) { return QStringLiteral("own:%1:%2").arg(book, key); }
QString stateSlot(const QString &book) { return QStringLiteral("state:") + book; }
QString bookSlot(const QString &book) { return QStringLiteral("book:") + book; }
QString categorySlot(const QString &c) { return QStringLiteral("cat:") + c; }
QString defSlot(const QString &c, const QString &f) { return QStringLiteral("def:%1:%2").arg(c, f); }
bool isValueKey(const QString &k) { return k == kName || k == kColor || k.startsWith(QLatin1String("f:")); }
// the field that a slot is about ("own:<book>:f:hair" -> "f:hair")
QString keyOfSlot(const QString &slot) { return slot.startsWith(QLatin1String("own:")) ? slot.section(QLatin1Char(':'), 2) : slot; }

QString stamp(const QDateTime &t) { return t.toUTC().toString(Qt::ISODate); }
QDateTime timeOf(const QJsonValue &v) { return QDateTime::fromString(v.toString(), Qt::ISODate); }
QDateTime now()
{
    QDateTime t = QDateTime::currentDateTimeUtc();
    t.setTime(QTime(t.time().hour(), t.time().minute(), t.time().second())); // (as it is in the file)
    return t;
}

bool saysNothing(const QJsonValue &v) { return v.isNull() || v.isUndefined(); }

bool isSafeCategory(const QString &c) { return pathsafety::isSafeId(c) && c != QLatin1String("images"); }

QString newLine()
{
    return QStringLiteral("%1%2").arg(quint32(QDateTime::currentSecsSinceEpoch()), 8, 16, QLatin1Char('0')).arg(QRandomGenerator::system()->generate(), 8, 16, QLatin1Char('0'));
}

void addSeen(Seen *into, const Seen &other)
{
    for (auto it = other.cbegin(); it != other.cend(); ++it)
        if (into->value(it.key(), 0) < it.value())
            into->insert(it.key(), it.value());
}

// The oldest lines go (they begin with their time). A copy of the book that is older than those is then asked about, never taken for the older one
void prune(Seen *seen, const Mark &head)
{
    while (seen->size() > kMostLines) {
        auto it = seen->begin();
        if (it.key() == head.line)
            ++it;
        seen->erase(it);
    }
}

Seen allSeen(const Entry &e)
{
    Seen s;
    for (const Version &v : e.versions)
        addSeen(&s, v.seen);
    return s;
}

// the newest for the eyes (the clock decides nothing but which of two versions is shown first)
const Version *newest(const Entry &e)
{
    const Version *best = nullptr;
    for (const Version &v : e.versions)
        if (!best || v.at > best->at || (v.at == best->at && best->head < v.head))
            best = &v;
    return best;
}

const Version *withHead(const Entry &e, const Mark &m)
{
    for (const Version &v : e.versions)
        if (!m.isNull() && v.head == m)
            return &v;
    return nullptr;
}

QByteArray bytesOf(const QJsonValue &v) { return QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact); }

void addEarlier(Entry *e, const Earlier &x)
{
    if (saysNothing(x.value))
        return;
    for (Earlier &o : e->earlier)
        if (o.value == x.value) {
            if (o.at < x.at || (o.at == x.at && o.head < x.head))
                o = x;
            return;
        }
    e->earlier << x;
}

void orderEarlier(Entry *e)
{
    std::sort(e->earlier.begin(), e->earlier.end(), [](const Earlier &a, const Earlier &b) { return a.at != b.at ? a.at > b.at : b.head < a.head; });
    if (e->earlier.size() > kMostEarlier)
        e->earlier.resize(kMostEarlier);
}

// Versions that another one knows go, equal ones become one, the order is by their marks.
void settle(Entry *e)
{
    QList<Version> left;
    for (const Version &v : std::as_const(e->versions)) {
        const Version *over = nullptr;
        for (const Version &u : std::as_const(e->versions))
            if (u.head != v.head && knows(u.seen, v.head) && !knows(v.seen, u.head))
                over = &u;
        if (!over) {
            left << v;
            continue;
        }
        // (what was the value once is kept as an earlier one, unless it was only on the way to the new one: the same run went on writing)
        if (over->head.line != v.head.line && over->value != v.value)
            addEarlier(e, Earlier{v.head, v.value, v.book, v.at});
    }
    std::sort(left.begin(), left.end(), [](const Version &a, const Version &b) { return a.head < b.head; });
    for (qsizetype i = left.size() - 1; i > 0; --i)
        for (qsizetype j = 0; j < i; ++j)
            if (left[j].value == left[i].value) {
                addSeen(&left[i].seen, left[j].seen);
                left[j] = left[i];
                left.removeAt(i);
                break;
            }
    std::sort(left.begin(), left.end(), [](const Version &a, const Version &b) { return a.head < b.head; });
    for (Version &v : left)
        prune(&v.seen, v.head);
    e->versions = left;
    orderEarlier(e);
}

bool sameEntry(const Entry &a, const Entry &b)
{
    return std::equal(a.versions.cbegin(), a.versions.cend(), b.versions.cbegin(), b.versions.cend(),
                      [](const Version &x, const Version &y) { return x.head == y.head && x.seen == y.seen && x.value == y.value; })
           && std::equal(a.earlier.cbegin(), a.earlier.cend(), b.earlier.cbegin(), b.earlier.cend(),
                         [](const Earlier &x, const Earlier &y) { return x.head == y.head && x.value == y.value; });
}

void trimEarlier(Entries *all)
{
    struct Place {
        QDateTime at;
        QString slot;
        qsizetype size;
    };
    QList<Place> places;
    qsizetype sum = 0;
    for (auto it = all->cbegin(); it != all->cend(); ++it)
        for (const Earlier &x : it->earlier) {
            places << Place{x.at, it.key(), bytesOf(x.value).size()};
            sum += places.last().size;
        }
    if (sum <= kMostEarlierBytes)
        return;
    std::stable_sort(places.begin(), places.end(), [](const Place &a, const Place &b) { return a.at < b.at; });
    for (const Place &p : std::as_const(places)) {
        if (sum <= kMostEarlierBytes)
            return;
        (*all)[p.slot].earlier.removeLast(); // (the oldest of its field)
        sum -= p.size;
    }
}

QJsonObject toJson(const Entry &e)
{
    QJsonArray vs, es;
    for (const Version &v : e.versions) {
        QJsonObject seen;
        for (auto it = v.seen.cbegin(); it != v.seen.cend(); ++it)
            if (it.key() != v.head.line)
                seen.insert(it.key(), it.value());
        QJsonObject o{{QStringLiteral("mark"), v.head.text()}, {QStringLiteral("value"), v.value}, {QStringLiteral("book"), v.book}, {QStringLiteral("at"), stamp(v.at)}};
        if (!seen.isEmpty())
            o.insert(QStringLiteral("knows"), seen);
        vs << o;
    }
    for (const Earlier &x : e.earlier)
        es << QJsonObject{{QStringLiteral("mark"), x.head.text()}, {QStringLiteral("value"), x.value}, {QStringLiteral("book"), x.book}, {QStringLiteral("at"), stamp(x.at)}};
    QJsonObject out{{QStringLiteral("now"), vs}};
    if (!es.isEmpty())
        out.insert(QStringLiteral("earlier"), es);
    return out;
}

bool fromJson(const QJsonObject &o, Entry *out)
{
    for (const QJsonValue &x : o.value(QStringLiteral("now")).toArray()) {
        const QJsonObject j = x.toObject();
        Version v;
        v.head = Mark::fromText(j.value(QStringLiteral("mark")).toString());
        if (v.head.isNull())
            return false;
        const QJsonObject seen = j.value(QStringLiteral("knows")).toObject();
        for (auto it = seen.constBegin(); it != seen.constEnd(); ++it)
            v.seen.insert(it.key(), it.value().toInt());
        v.seen.insert(v.head.line, qMax(v.head.n, v.seen.value(v.head.line)));
        v.value = j.value(QStringLiteral("value"));
        v.book = j.value(QStringLiteral("book")).toString();
        v.at = timeOf(j.value(QStringLiteral("at")));
        out->versions << v;
    }
    for (const QJsonValue &x : o.value(QStringLiteral("earlier")).toArray()) {
        const QJsonObject j = x.toObject();
        Earlier e{Mark::fromText(j.value(QStringLiteral("mark")).toString()), j.value(QStringLiteral("value")), j.value(QStringLiteral("book")).toString(), timeOf(j.value(QStringLiteral("at")))};
        if (!e.head.isNull())
            out->earlier << e;
    }
    return true;
}

// whether the value is one of the kind
bool fits(FieldType t, const QJsonValue &v)
{
    if (saysNothing(v))
        return true;
    if (t == FieldType::Objects)
        return v.isArray();
    if (t == FieldType::YesNo)
        return v.isBool();
    return v.isString();
}

bool isPlainFileName(const QString &n)
{
    return !n.isEmpty() && QFileInfo(n).fileName() == n && !n.startsWith(QLatin1Char('.')) && !n.contains(QLatin1Char('\\')) && !n.contains(QLatin1Char(':')) && n.size() < 200;
}

QString changeLinks(const QString &text, const std::function<QString(const QString &)> &other)
{
    if (!text.contains(QLatin1String("qbobj://")))
        return text;
    static const QRegularExpression re(QStringLiteral("qbobj://([A-Za-z0-9-]+)"));
    QString out;
    qsizetype last = 0;
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart(1) - last) + other(m.captured(1));
        last = m.capturedEnd(1);
    }
    return out + text.mid(last);
}

} // namespace

QString folderName() { return QStringLiteral("tooldata/series"); }
bool isPart(const QString &rel) { return rel.startsWith(folderName() + QLatin1Char('/')) && rel.endsWith(QLatin1String(".json")) && rel.count(QLatin1Char('/')) == 2; }

Mark Mark::fromText(const QString &t)
{
    const qsizetype at = t.lastIndexOf(QLatin1Char(':'));
    Mark m;
    if (at > 0) {
        m.n = t.mid(at + 1).toInt();
        if (m.n > 0)
            m.line = t.left(at);
    }
    return m;
}

bool knows(const Seen &seen, const Mark &m) { return !m.isNull() && seen.value(m.line, 0) >= m.n; }

QByteArray hashOf(const QJsonValue &v) { return QCryptographicHash::hash(bytesOf(saysNothing(v) ? QJsonValue() : v), QCryptographicHash::Sha256).toHex().left(16); }

bool merge(Entry *into, const Entry &other)
{
    const Entry before = *into;
    for (const Version &v : other.versions) {
        bool there = false;
        for (Version &m : into->versions)
            if (m.head == v.head) {
                there = true;
                addSeen(&m.seen, v.seen);
                if (m.value != v.value) { // (cannot be: a mark is used once. Should it be, nothing is lost, and every book decides the same)
                    const bool take = bytesOf(m.value) < bytesOf(v.value);
                    addEarlier(into, take ? Earlier{m.head, m.value, m.book, m.at} : Earlier{v.head, v.value, v.book, v.at});
                    if (take)
                        m = v;
                }
            }
        if (!there)
            into->versions << v;
    }
    for (const Earlier &x : other.earlier)
        addEarlier(into, x);
    settle(into);
    return !sameEntry(before, *into);
}

bool merge(Entries *into, const Entries &other)
{
    bool changed = false;
    for (auto it = other.cbegin(); it != other.cend(); ++it)
        changed = merge(&(*into)[it.key()], *it) || changed;
    if (changed)
        trimEarlier(into);
    return changed;
}

QByteArray Part::toFile() const
{
    QJsonObject es;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it)
        if (!it->versions.isEmpty() || !it->earlier.isEmpty())
            es.insert(it.key(), toJson(*it));
    QJsonObject o{{QStringLiteral("format"), kFormat}, {QStringLiteral("id"), id}, {QStringLiteral("entries"), es}, {QStringLiteral("local"), local}};
    if (!category.isEmpty())
        o.insert(QStringLiteral("category"), category);
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool Part::fromFile(const QByteArray &data, Part *out, bool *newer)
{
    if (newer)
        *newer = false;
    QJsonParseError pe;
    const QJsonDocument d = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError || !d.isObject())
        return false;
    const QJsonObject o = d.object();
    const int format = o.value(QStringLiteral("format")).toInt();
    if (format > kFormat) {
        if (newer)
            *newer = true;
        return false;
    }
    Part p;
    p.id = o.value(QStringLiteral("id")).toString();
    p.category = o.value(QStringLiteral("category")).toString();
    p.local = o.value(QStringLiteral("local")).toObject();
    if (format < 1 || !pathsafety::isSafeId(p.id))
        return false;
    const QJsonObject es = o.value(QStringLiteral("entries")).toObject();
    for (auto it = es.constBegin(); it != es.constEnd(); ++it) {
        Entry e;
        if (!fromJson(it.value().toObject(), &e))
            return false;
        p.entries.insert(it.key(), e);
    }
    *out = p;
    return true;
}

QByteArray mergeFiles(const QByteArray &standing, const QByteArray &other)
{
    Part a, b;
    if (!Part::fromFile(standing, &a) || !Part::fromFile(other, &b) || a.id != b.id || a.category != b.category)
        return QByteArray();
    merge(&a.entries, b.entries);
    for (auto it = b.local.constBegin(); it != b.local.constEnd(); ++it)
        if (!a.local.contains(it.key()))
            a.local.insert(it.key(), it.value());
    return a.toFile();
}

bool holdsObject(const QByteArray &sheet, const QByteArray &standing, const QByteArray &other)
{
    Part p;
    const QJsonObject a = QJsonDocument::fromJson(standing).object(), b = QJsonDocument::fromJson(other).object();
    if (!Part::fromFile(sheet, &p) || a.isEmpty() || b.isEmpty() || p.local.value(QStringLiteral("object")) != b.value(QStringLiteral("id")))
        return false;
    const auto nothing = [](const QJsonValue &v) { return saysNothing(v) || v == QJsonValue(QString()) || v == QJsonValue(false) || v == QJsonValue(QJsonArray()); };
    const auto known = [&](const QString &key, const QJsonValue &v) {
        if (nothing(v))
            return true;
        for (auto it = p.entries.cbegin(); it != p.entries.cend(); ++it) {
            if (keyOfSlot(it.key()) != key)
                continue;
            const QJsonValue kept = it.key() == key ? v : QJsonValue(QJsonObject{{QStringLiteral("v"), v}});
            if (std::any_of(it->versions.cbegin(), it->versions.cend(), [&](const Version &x) { return x.value == kept; })
                || std::any_of(it->earlier.cbegin(), it->earlier.cend(), [&](const Earlier &x) { return x.value == kept; }))
                return true;
        }
        return false;
    };
    const QString fields = QStringLiteral("fields");
    for (auto it = b.constBegin(); it != b.constEnd(); ++it) {
        if (it.key() == QLatin1String("modified") || it.key() == fields || it.value() == a.value(it.key()))
            continue;
        if ((it.key() != kName && it.key() != kColor) || !known(it.key(), it.value()))
            return false;
    }
    const QJsonObject fa = a.value(fields).toObject(), fb = b.value(fields).toObject();
    for (auto it = fb.constBegin(); it != fb.constEnd(); ++it)
        if (it.value() != fa.value(it.key()) && !known(fieldKey(it.key()), it.value()))
            return false;
    return true;
}

// ---------------------------------------------------------------- another book

QString Peer::book() const { return head.local.value(QStringLiteral("book")).toString(); }

Peer::Problem accessOf(const QString &folder)
{
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return Peer::NotThere;
    switch (crypto::accessFor(folder)) {
    case crypto::Access::Plain:
    case crypto::Access::Ready:
        return Peer::Ok;
    case crypto::Access::MarkerDamaged:
        return Peer::Damaged;
    default:
        return Peer::Locked;
    }
}

Peer readBook(const QString &folder, Stamps *known)
{
    Peer p;
    p.folder = folder;
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return p;
    const crypto::ProjectSettings cs = crypto::settingsOf(folder);
    if (cs.unreadable) {
        p.problem = Peer::Damaged;
        return p;
    }
    p.encrypted = cs.isEncryptedFolder();
    if (p.encrypted && !crypto::unlockedHere(cs.recipients)) {
        p.problem = Peer::Locked;
        return p;
    }
    vault::Scope open(folder);
    const QDir dir(folder + QLatin1Char('/') + folderName());
    const QString headFile = dir.filePath(QLatin1String(kHeadFile) + QStringLiteral(".json"));
    QByteArray data;
    if (!QFileInfo::exists(headFile)) {
        p.problem = Peer::NoSeries;
        return p;
    }
    if (QFile f(headFile); !f.open(QIODevice::ReadOnly))
        return p; // (this program may not read there: as if it were not on this device)
    if (!vault::readFile(headFile, &data) || !Part::fromFile(data, &p.head)) {
        p.problem = Peer::Damaged;
        return p;
    }
    if (p.head.local.value(QStringLiteral("left")).toBool()) {
        p.problem = Peer::NoSeries;
        return p;
    }
    p.problem = Peer::Ok;
    for (const QFileInfo &fi : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks)) {
        const QString id = fi.completeBaseName();
        if (id == QLatin1String(kHeadFile) || !pathsafety::isSafeId(id)) // (names that a sync program gave its copies hold a blank or a bracket)
            continue;
        const QString mark = QStringLiteral("%1/%2").arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch());
        if (known && known->value(id) == mark)
            continue;
        Part s;
        if (!vault::readFile(fi.absoluteFilePath(), &data) || !Part::fromFile(data, &s) || s.id != id || !isSafeCategory(s.category)) {
            p.unreadable << id;
            continue;
        }
        if (known)
            known->insert(id, mark);
        p.sheets.insert(id, s);
    }
    return p;
}

void News::add(const News &o)
{
    const auto join = [](QStringList *a, const QStringList &b) {
        for (const QString &s : b)
            if (!a->contains(s))
                *a << s;
    };
    join(&added, o.added);
    join(&changed, o.changed);
    join(&two, o.two);
    join(&asked, o.asked);
    again = again || o.again;
}

// ---------------------------------------------------------------- the open book

World::World(objects::Store *store, const QString &projectFolder) : QObject(store), m_store(store), m_dir(projectFolder + QLatin1Char('/') + folderName()) {}
World::~World() = default;

QString World::fileOf(const QString &id) const { return m_dir + QLatin1Char('/') + id + QStringLiteral(".json"); }

void World::load()
{
    m_state = State::None;
    m_problem.clear();
    m_head = Part();
    m_headDirty = false;
    m_sheets.clear();
    m_dirty.clear();
    m_broken.clear();
    m_newer.clear();
    m_repairable = false;
    m_sheetOf.clear();
    if (!QFileInfo(m_dir).isDir())
        return;
    const QStringList files = QDir(m_dir).entryList({QStringLiteral("*.json")}, QDir::Files);
    if (files.isEmpty())
        return;
    const QString headFile = fileOf(QLatin1String(kHeadFile));
    QByteArray data;
    bool newer = false;
    if (!vault::readFile(headFile, &data) || !Part::fromFile(data, &m_head, &newer)) {
        m_state = State::Closed;
        m_head = Part();
        m_repairable = !newer;
        m_problem = newer ? tr("The series was written by a newer version of Quillbinder.")
                          : tr("The file of the series (%1) is not there or cannot be read. The characters, places and things of this book are all here; they are not compared with the other books.")
                                .arg(QDir::toNativeSeparators(headFile));
        return;
    }
    loadSheets();
}

// (the head is known)
void World::loadSheets()
{
    QList<Part> copies; // (a sync program sets another device's file beside ours: "<id>-Workshop-safeBackup-0001.json")
    for (const QString &name : QDir(m_dir).entryList({QStringLiteral("*.json")}, QDir::Files)) {
        const QString id = name.chopped(5);
        if (id == QLatin1String(kHeadFile))
            continue;
        Part p;
        QByteArray data;
        bool newer = false;
        const bool ok = vault::readFile(m_dir + QLatin1Char('/') + name, &data) && Part::fromFile(data, &p, &newer);
        if (ok && p.id != id && (p.id == m_head.id || isSafeCategory(p.category))) {
            copies << p;
            continue;
        }
        if (!pathsafety::isSafeId(id) || id.size() > 40 || (!ok && id.contains(QLatin1String("safeBackup"))))
            continue;
        if (!ok || p.id != id || !isSafeCategory(p.category)) {
            m_broken.insert(id);
            if (newer)
                m_newer.insert(id);
            continue;
        }
        m_sheets.insert(id, p);
    }
    for (const Part &c : std::as_const(copies)) {
        if (!may(QStringLiteral("object:series_") + (c.id == m_head.id ? QString::fromLatin1(kHeadFile) : c.id)))
            continue;
        if (c.id == m_head.id) {
            if (merge(&m_head.entries, c.entries))
                m_headDirty = true;
        } else if (const auto it = m_sheets.find(c.id); it != m_sheets.end() && it->category == c.category && merge(&it->entries, c.entries)) {
            m_dirty.insert(c.id);
        }
    }
    remap();
    m_state = m_head.local.value(QStringLiteral("left")).toBool() ? State::Left : State::Active;
    if (m_state != State::Active)
        return;
    if (!m_broken.isEmpty())
        m_problem = tr("%n file(s) of the series cannot be read. The characters, places and things of this book are all here. What is damaged comes again from another book of the series when it is compared with this one.",
                       nullptr, int(m_broken.size()));
    // what was changed while nobody kept the series in step (a program of 0.115, a file that came back)
    takeObjects(true);
}

void World::takeObjects(bool fromDisk)
{
    for (Part &p : m_sheets) {
        const QString oid = objectOf(p.id);
        if (oid.isEmpty() || isOut(p) || !may(QStringLiteral("object:") + oid) || !may(QStringLiteral("object:series_") + p.id))
            continue;
        absorb(p, fromDisk);
        apply(p);
    }
}

// a damaged file is never written over before a copy of it lies in settings/conflicts
bool World::keepAside(const QString &id)
{
    const QString file = fileOf(id);
    if (!QFileInfo::exists(file))
        return true;
    const QString dir = QFileInfo(m_dir).absolutePath() + QStringLiteral("/../settings/conflicts");
    QDir().mkpath(QDir::cleanPath(dir));
    return safesave::copyFile(file, QDir::cleanPath(dir) + QStringLiteral("/series-%1-%2.json").arg(id, now().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
}

bool World::repair(const Peer &peer, const QString &bookId)
{
    if (!canRepair() || peer.problem != Peer::Ok || bookId.isEmpty() || !peer.head.entries.contains(bookSlot(bookId)) || peer.book() == bookId || !keepAside(QLatin1String(kHeadFile)))
        return false;
    m_head = Part();
    m_head.id = peer.head.id;
    m_head.entries = peer.head.entries;
    m_head.local.insert(QStringLiteral("book"), bookId);
    m_problem.clear();
    m_repairable = false;
    loadSheets();
    touchHead();
    emit changed();
    return true;
}

void World::remap()
{
    m_sheetOf.clear();
    for (auto it = m_sheets.cbegin(); it != m_sheets.cend(); ++it)
        if (const QString o = it->local.value(QStringLiteral("object")).toString(); !o.isEmpty())
            m_sheetOf.insert(o, it.key());
}

void World::loadChanged(const QStringList &paths)
{
    bool head = false;
    QStringList seen;
    for (const QString &rel : paths) {
        if (!isPart(rel))
            continue;
        const QString id = rel.section(QLatin1Char('/'), 2).chopped(5);
        QByteArray data;
        Part f;
        if (!vault::readFile(fileOf(id), &data) || !Part::fromFile(data, &f) || f.id.isEmpty())
            continue; // (gone or damaged: what is known here stays)
        if (id == QLatin1String(kHeadFile)) {
            if (m_state == State::Closed || m_state == State::None || m_head.id != f.id) {
                if (m_state == State::None || m_state == State::Closed) {
                    load(); // (the other device started or joined a series)
                    emit changed();
                    return;
                }
                continue;
            }
            const Entries theirs = f.entries;
            merge(&f.entries, m_head.entries);
            bool more = false;
            for (auto it = f.entries.cbegin(); it != f.entries.cend(); ++it)
                more = more || !sameEntry(*it, theirs.value(it.key()));
            if (m_headDirty)
                f.local = m_head.local;
            m_head = f;
            m_headDirty = m_headDirty || more;
            if (m_state == State::Active || m_state == State::Left)
                m_state = m_head.local.value(QStringLiteral("left")).toBool() ? State::Left : State::Active;
            head = true;
            continue;
        }
        if (m_state == State::None || f.id != id || !isSafeCategory(f.category))
            continue;
        m_broken.remove(id);
        auto it = m_sheets.find(id);
        if (it == m_sheets.end()) {
            m_sheets.insert(id, f);
            seen << id;
            continue;
        }
        const Entries theirs = f.entries;
        const QJsonObject mine = it->local;
        merge(&f.entries, it->entries);
        bool more = m_dirty.contains(id);
        for (auto e = f.entries.cbegin(); e != f.entries.cend(); ++e)
            more = more || !sameEntry(*e, theirs.value(e.key()));
        // what the object shows: the other device's words when the object is the one that it wrote, else what was known here
        if (const Object *o = m_store->object(f.local.value(QStringLiteral("object")).toString())) {
            QJsonObject base = f.local.value(QStringLiteral("base")).toObject();
            const QJsonObject was = mine.value(QStringLiteral("base")).toObject();
            for (const QString &key : keysOf(f, o)) {
                FieldType t;
                if (!sharedField(f.category, key, &t))
                    continue;
                const QString h = QString::fromLatin1(hashOf(valueIn(*o, key, t)));
                if (base.value(key).toArray().at(1).toString() != h && was.value(key).toArray().at(1).toString() == h)
                    base.insert(key, was.value(key));
            }
            f.local.insert(QStringLiteral("base"), base);
        }
        *it = f;
        if (more)
            m_dirty.insert(id);
        seen << id;
    }
    remap();
    if (head)
        emit changed();
    for (const QString &id : std::as_const(seen)) {
        // (a sheet whose object came as an older one is put right)
        if (Part &p = m_sheets[id]; active() && !isOut(p) && !objectOf(id).isEmpty() && may(QStringLiteral("object:") + objectOf(id)))
            apply(p);
        emit sheetChanged(objectOf(id));
    }
    if (!seen.isEmpty() && !head)
        emit changed();
    if (isDirty())
        emit dirtied();
}

void World::setPaused(bool on)
{
    const State s = on && m_state == State::Active ? State::Paused : !on && m_state == State::Paused ? State::Active : m_state;
    if (s == m_state)
        return;
    m_state = s;
    if (active())
        takeObjects(false); // (written while it was not known which of the two counts)
    emit changed();
}

// ---------------------------------------------------------------- marks and values

Mark World::next(const QString &slot, const Seen &seen)
{
    // one line is a chain for every slot: when the value that this run wrote last is not what the new one comes from, a new line begins
    const Mark last = m_last.value(slot);
    if (m_line.isEmpty() || (!last.isNull() && !knows(seen, last))) {
        m_line = newLine();
        m_n = 0;
        m_last.clear();
    }
    const Mark m{m_line, ++m_n};
    m_last.insert(slot, m);
    return m;
}

const Version &World::write(Part &p, const QString &key, const QJsonValue &value, const Seen &onTop)
{
    Entry &e = p.entries[key];
    Version v;
    v.head = next(p.id + QLatin1Char('/') + key, onTop);
    v.seen = onTop;
    v.seen.insert(v.head.line, v.head.n);
    v.value = saysNothing(value) ? QJsonValue() : value;
    v.book = book();
    v.at = now();
    e.versions << v;
    settle(&e);
    FieldType t;
    if (isValueKey(keyOfSlot(key)) && sharedField(p.category, keyOfSlot(key), &t) && t == FieldType::Picture)
        e.earlier.clear(); // (the files of pictures that were replaced are deleted)
    trimEarlier(&p.entries);
    if (&p == &m_head)
        touchHead();
    else
        touch(p.id);
    const Version *w = withHead(e, v.head);
    if (!w) // (another version says the same)
        for (const Version &x : e.versions)
            if (x.value == v.value)
                w = &x;
    return *w;
}

World::Base World::baseOf(const Part &p, const QString &key) const
{
    const QJsonArray a = p.local.value(QStringLiteral("base")).toObject().value(key).toArray();
    return Base{Mark::fromText(a.at(0).toString()), a.at(1).toString().toLatin1()};
}

void World::setBase(Part &p, const QString &key, const Base &b)
{
    const Base was = baseOf(p, key);
    if (was.head == b.head && was.hash == b.hash)
        return;
    QJsonObject all = p.local.value(QStringLiteral("base")).toObject();
    all.insert(key, QJsonArray{b.head.text(), QString::fromLatin1(b.hash)});
    p.local.insert(QStringLiteral("base"), all);
    touch(p.id);
}

bool World::hasOwn(const Part &p, const QString &key) const
{
    const auto it = p.entries.constFind(ownSlot(book(), key));
    if (it == p.entries.constEnd())
        return false;
    return std::any_of(it->versions.cbegin(), it->versions.cend(), [](const Version &v) { return v.value.isObject(); });
}

QString World::slotOf(const Part &p, const QString &key) const { return hasOwn(p, key) ? ownSlot(book(), key) : key; }

QJsonValue World::shownValue(const Part &, const QString &slot, const Version &v) const
{
    if (!slot.startsWith(QLatin1String("own:")))
        return v.value;
    const QJsonValue x = v.value.toObject().value(QStringLiteral("v"));
    return x.isUndefined() ? QJsonValue() : x;
}

const FieldDef *World::defOf(const QString &category, const QString &fieldId, FieldDef *store) const
{
    if (const objects::Category *c = m_store->category(category))
        if (const FieldDef *f = c->field(fieldId))
            return f;
    if (const Version *v = newest(m_head.entries.value(defSlot(category, fieldId)))) {
        *store = FieldDef::fromJson(v->value.toObject());
        return store;
    }
    return nullptr;
}

bool World::sharedField(const QString &category, const QString &key, FieldType *type) const
{
    *type = FieldType::Text;
    if (key == kName || key == kColor)
        return true;
    FieldDef tmp;
    if (const FieldDef *f = defOf(category, key.mid(2), &tmp)) {
        *type = f->type;
        return f->type != FieldType::Documents;
    }
    return false; // (a field that no template has: an old one that was removed; it stays with the book)
}

QString World::toShared(const QString &objectId) const { return m_sheetOf.value(objectId, objectId); }

QString World::toLocal(const QString &sheetId) const
{
    const auto it = m_sheets.constFind(sheetId);
    const QString o = it == m_sheets.constEnd() ? QString() : it->local.value(QStringLiteral("object")).toString();
    return o.isEmpty() ? sheetId : o;
}

QJsonValue World::valueIn(const Object &o, const QString &key, FieldType type) const
{
    const auto words = [](const QString &s) { return s.isEmpty() ? QJsonValue() : QJsonValue(s); };
    if (key == kName)
        return words(o.name);
    if (key == kColor)
        return o.color.isValid() ? QJsonValue(o.color.name()) : QJsonValue();
    const QString id = key.mid(2);
    switch (type) {
    case FieldType::Documents:
        return QJsonValue();
    case FieldType::Objects: {
        QJsonArray a;
        for (const QString &x : o.ids(id))
            a << toShared(x);
        return a.isEmpty() ? QJsonValue() : QJsonValue(a);
    }
    case FieldType::YesNo:
        return o.values.value(id).toBool() ? QJsonValue(true) : QJsonValue();
    case FieldType::LongText:
        return words(changeLinks(o.text(id), [this](const QString &x) { return toShared(x); }));
    default:
        return words(o.text(id));
    }
}

void World::valueOut(Object *o, const QString &key, FieldType type, const QJsonValue &v) const
{
    if (key == kName) {
        if (!v.toString().trimmed().isEmpty())
            o->name = v.toString();
        return;
    }
    if (key == kColor) {
        o->color = saysNothing(v) ? QColor() : QColor(v.toString());
        return;
    }
    const QString id = key.mid(2);
    if (saysNothing(v)) {
        o->values.remove(id);
        return;
    }
    switch (type) {
    case FieldType::Documents:
        break;
    case FieldType::Objects: {
        QStringList l;
        for (const QJsonValue &x : v.toArray())
            if (const QString s = toLocal(x.toString()); !s.isEmpty() && !l.contains(s))
                l << s;
        o->values.insert(id, l);
        break;
    }
    case FieldType::YesNo:
        o->values.insert(id, v.toBool());
        break;
    case FieldType::LongText:
        o->values.insert(id, changeLinks(v.toString(), [this](const QString &x) { return toLocal(x); }));
        break;
    default:
        o->values.insert(id, v.toString());
    }
}

QStringList World::keysOf(const Part &p, const Object *o) const
{
    QStringList keys{kName, kColor};
    for (auto it = p.entries.cbegin(); it != p.entries.cend(); ++it)
        if (const QString k = keyOfSlot(it.key()); isValueKey(k) && !keys.contains(k))
            keys << k;
    if (o)
        for (auto it = o->values.cbegin(); it != o->values.cend(); ++it)
            if (const QString k = fieldKey(it.key()); !keys.contains(k))
                keys << k;
    return keys;
}

// What the writer (or a program that knows no series) changed in the object becomes a new version in the sheet.
bool World::absorb(Part &p, bool fromDisk)
{
    const Object *o = m_store->object(p.local.value(QStringLiteral("object")).toString());
    if (!o)
        return false;
    bool any = false;
    for (const QString &key : keysOf(p, o)) {
        FieldType t;
        if (!sharedField(p.category, key, &t))
            continue;
        const QJsonValue cur = valueIn(*o, key, t);
        const Base base = baseOf(p, key);
        const QByteArray h = hashOf(cur);
        if (base.head.isNull() ? saysNothing(cur) : base.hash == h)
            continue;
        const QString slot = slotOf(p, key);
        const Entry e = p.entries.value(slot);
        if (std::any_of(e.versions.cbegin(), e.versions.cend(), [&](const Version &v) { return !fits(t, shownValue(p, slot, v)); }))
            continue;
        // the same as one of the versions: nothing new was written
        const Version *same = nullptr;
        for (const Version &v : e.versions)
            if (shownValue(p, slot, v) == cur)
                same = &v;
        if (same) {
            setBase(p, key, Base{same->head, h});
            continue;
        }
        // An object that is older than its sheet (a sync program brought an old file back, or has not brought the new one yet): what it says
        // was replaced before, so it is no news. (Typed again by hand in an open book it is.)
        const QJsonValue kept = slot == key ? cur : QJsonValue(QJsonObject{{QStringLiteral("v"), cur}});
        if (fromDisk && std::any_of(e.earlier.cbegin(), e.earlier.cend(), [&](const Earlier &x) { return x.value == kept; })) {
            setBase(p, key, Base{Mark(), QByteArray()});
            p.local.insert(QStringLiteral("old"), true); // (apply: may take the place of what is there)
            any = true;
            continue;
        }
        Seen seen;
        if (const Version *shown = withHead(e, base.head))
            seen = shown->seen;
        else if (!base.head.isNull())
            seen.insert(base.head.line, base.head.n);
        const Version &v = write(p, slot, kept, seen);
        setBase(p, key, Base{v.head, h});
        any = true;
    }
    return any;
}

// The object becomes what the sheet says. What it says itself is never written over unless the sheet knows it.
bool World::apply(Part &p)
{
    const Object *there = m_store->object(p.local.value(QStringLiteral("object")).toString());
    if (!there)
        return false;
    Object o = *there;
    bool any = false;
    const bool old = p.local.contains(QStringLiteral("old"));
    for (const QString &key : keysOf(p, nullptr)) {
        FieldType t;
        if (!sharedField(p.category, key, &t))
            continue;
        const QString slot = slotOf(p, key);
        const Entry e = p.entries.value(slot);
        if (e.versions.isEmpty())
            continue;
        const Base base = baseOf(p, key);
        const QJsonValue cur = valueIn(o, key, t);
        if (base.head.isNull() ? (!saysNothing(cur) && !old && !(key == kName)) : base.hash != hashOf(cur))
            continue;
        if (withHead(e, base.head))
            continue; // (shown already; of two versions the one that was here stays in view)
        const Version *pick = nullptr;
        for (const Version &v : e.versions) // the one that came from what was here, then the newest
            if (const bool better = !pick || (knows(v.seen, base.head) != knows(pick->seen, base.head) ? knows(v.seen, base.head) : v.at > pick->at || (v.at == pick->at && pick->head < v.head)); better)
                pick = &v;
        const QJsonValue v = shownValue(p, slot, *pick);
        if (!fits(t, v))
            continue;
        if (t == FieldType::Picture && !saysNothing(v) && (!isPlainFileName(v.toString()) || !QFileInfo::exists(m_store->picturePath(v.toString()))))
            continue; // (its file is not here yet: the old one stays until it is)
        if (v != cur) {
            valueOut(&o, key, t, v);
            any = true;
            if (pick->at > o.modified || !o.modified.isValid())
                o.modified = pick->at;
        }
        setBase(p, key, Base{pick->head, hashOf(valueIn(o, key, t))});
    }
    if (old) {
        p.local.remove(QStringLiteral("old"));
        touch(p.id);
    }
    if (any)
        m_store->putFromSeries(o);
    return any;
}

// Lists of links that were changed in two books become one list with the links of both: that needs no question
bool World::joinLists(Part &p)
{
    bool any = false;
    for (const QString &key : keysOf(p, nullptr)) {
        FieldType t;
        if (!sharedField(p.category, key, &t) || t != FieldType::Objects)
            continue;
        const Entry e = p.entries.value(key);
        if (e.versions.size() < 2)
            continue;
        QJsonArray all;
        for (const Version &v : e.versions)
            for (const QJsonValue &x : v.value.toArray())
                if (!all.contains(x))
                    all << x;
        write(p, key, all.isEmpty() ? QJsonValue() : QJsonValue(all), allSeen(e));
        any = true;
    }
    return any;
}

bool World::fetchPictures(const Part &p, const QString &from)
{
    bool any = false;
    for (const QString &key : keysOf(p, nullptr)) {
        FieldType t;
        if (!sharedField(p.category, key, &t) || t != FieldType::Picture)
            continue;
        QStringList names;
        for (const QString &slot : {key, ownSlot(book(), key)})
            for (const Version &v : p.entries.value(slot).versions)
                names << shownValue(p, slot, v).toString();
        for (const QString &n : std::as_const(names)) {
            if (!isPlainFileName(n) || QFileInfo::exists(m_store->picturePath(n)))
                continue;
            const QString source = from + QStringLiteral("/objects/images/") + n;
            QByteArray data;
            QString why;
            if (QFileInfo(source).isFile() && !QFileInfo(source).isSymLink() && vault::readFile(source, &data) && !data.isEmpty() && QDir().mkpath(m_store->pictureDir())
                && safesave::writeFile(m_store->picturePath(n), data, &why))
                any = true;
        }
    }
    return any;
}

// ---------------------------------------------------------------- the series

QString World::title() const
{
    const Version *v = newest(m_head.entries.value(QStringLiteral("title")));
    return v ? v->value.toString() : QString();
}

void World::setTitle(const QString &t)
{
    if (m_state != State::Active || t.trimmed().isEmpty() || t.trimmed() == title())
        return;
    write(m_head, QStringLiteral("title"), t.trimmed(), allSeen(m_head.entries.value(QStringLiteral("title"))));
    emit changed();
}

QString World::book() const { return m_head.local.value(QStringLiteral("book")).toString(); }

QList<Book> World::books() const
{
    QList<Book> out;
    for (auto it = m_head.entries.cbegin(); it != m_head.entries.cend(); ++it) {
        if (!it.key().startsWith(QLatin1String("book:")))
            continue;
        const Version *v = newest(*it);
        const QString id = it.key().mid(5);
        if (!v || (v->value.toObject().value(QStringLiteral("gone")).toBool() && id != book()))
            continue;
        out << Book{id, v->value.toObject().value(QStringLiteral("title")).toString(), v->value.toObject().value(QStringLiteral("number")).toInt(), id == book()};
    }
    std::sort(out.begin(), out.end(), [](const Book &a, const Book &b) { return a.number != b.number ? a.number < b.number : a.title != b.title ? a.title < b.title : a.id < b.id; });
    return out;
}

QString World::bookTitle(const QString &id) const
{
    const Version *v = newest(m_head.entries.value(bookSlot(id)));
    return v ? v->value.toObject().value(QStringLiteral("title")).toString() : QString();
}

void World::setBook(const QString &id, const QString &title, int number)
{
    if (m_state != State::Active || id.isEmpty())
        return;
    const QJsonObject o{{QStringLiteral("title"), title.trimmed()}, {QStringLiteral("number"), qBound(0, number, 9999)}};
    const Entry e = m_head.entries.value(bookSlot(id));
    if (const Version *v = newest(e); v && v->value.toObject() == o)
        return;
    write(m_head, bookSlot(id), o, allSeen(e));
    emit changed();
}

void World::removeBook(const QString &id)
{
    const Entry e = m_head.entries.value(bookSlot(id));
    const Version *v = newest(e);
    if (m_state != State::Active || id == book() || !v)
        return;
    QJsonObject o = v->value.toObject();
    o.insert(QStringLiteral("gone"), true);
    write(m_head, bookSlot(id), o, allSeen(e));
    emit changed();
}

bool World::newOnesShared() const { return !m_head.local.value(QStringLiteral("alone")).toBool(); }

void World::setNewOnesShared(bool on)
{
    if (on == newOnesShared())
        return;
    m_head.local.insert(QStringLiteral("alone"), !on);
    touchHead();
}

bool World::plainAllowed() const { return m_head.local.value(QStringLiteral("plain")).toBool(); }

void World::setPlainAllowed(bool on)
{
    if (on == plainAllowed())
        return;
    m_head.local.insert(QStringLiteral("plain"), on);
    touchHead();
    emit changed();
}

void World::start(const QString &title, const QString &bookTitle, int number, const QStringList &ids)
{
    if (m_state == State::Active || m_state == State::Paused || m_state == State::Closed)
        return;
    m_sheets.clear();
    m_dirty.clear();
    m_sheetOf.clear();
    m_last.clear();
    m_head = Part();
    m_head.id = objects::newId();
    m_head.local.insert(QStringLiteral("book"), objects::newId());
    m_state = State::Active;
    write(m_head, QStringLiteral("title"), title.trimmed(), {});
    setBook(book(), bookTitle, number);
    share(ids);
    emit changed();
}

static QString plainName(const QString &n) { return n.simplified().toCaseFolded(); }

JoinPlan World::planJoin(const Peer &peer) const
{
    JoinPlan plan;
    QSet<QString> used;
    QStringList ids = peer.sheets.keys();
    std::sort(ids.begin(), ids.end());
    const auto textIn = [](const Part &p, const QString &key) {
        const Version *v = newest(p.entries.value(key));
        return v ? v->value.toString() : QString();
    };
    const auto take = [&](const Part &p, const Object *o) {
        Same s{p.id, o->id, textIn(p, kName), p.category, 0};
        for (const QString &key : keysOf(p, o)) {
            FieldType t = FieldType::Text;
            FieldDef def;
            if (key != kName && key != kColor) {
                const FieldDef *f = defOf(p.category, key.mid(2), &def);
                if (!f) {
                    const Version *d = newest(peer.head.entries.value(defSlot(p.category, key.mid(2))));
                    if (!d)
                        continue;
                    def = FieldDef::fromJson(d->value.toObject());
                    f = &def;
                }
                t = f->type;
            }
            if (t == FieldType::Documents || t == FieldType::Objects)
                continue; // (links of both are put together)
            const Version *v = newest(p.entries.value(key));
            const QJsonValue mine = valueIn(*o, key, t);
            if (v && !saysNothing(v->value) && !saysNothing(mine) && v->value != mine)
                ++s.differs;
        }
        plan.same << s;
        used.insert(o->id);
    };
    QStringList open;
    for (const QString &id : std::as_const(ids)) { // the same object: this book began as a copy of another one
        const Part &p = peer.sheets[id];
        if (const Version *g = newest(p.entries.value(kGone)); g && !saysNothing(g->value))
            continue;
        const Object *o = m_store->object(id);
        if (o && o->category == p.category)
            take(p, o);
        else
            open << id;
    }
    for (const QString &id : std::as_const(open)) { // the same name
        const Part &p = peer.sheets[id];
        const Object *found = nullptr;
        for (const Object *o : m_store->objects(p.category))
            if (!used.contains(o->id) && !found && plainName(o->name) == plainName(textIn(p, kName)) && !plainName(o->name).isEmpty())
                found = o;
        if (found)
            take(p, found);
        else
            plan.fresh << id;
    }
    for (const Object *o : m_store->objects())
        if (!used.contains(o->id))
            plan.own << o->id;
    return plan;
}

News World::join(const Peer &peer, const QString &bookTitle, int number, const QHash<QString, QString> &same, const QStringList &shareIds, const QStringList &bring)
{
    News news;
    if ((m_state != State::None && m_state != State::Left) || peer.problem != Peer::Ok)
        return news;
    vault::Scope open(peer.folder);
    m_sheets.clear();
    m_dirty.clear();
    m_sheetOf.clear();
    m_last.clear();
    m_head = Part();
    m_head.id = peer.head.id;
    m_head.entries = peer.head.entries;
    m_head.local.insert(QStringLiteral("book"), objects::newId());
    m_state = State::Active;
    touchHead();
    setBook(book(), bookTitle, number);
    for (auto it = peer.sheets.cbegin(); it != peer.sheets.cend(); ++it) {
        Part p;
        p.id = it->id;
        p.category = it->category;
        p.entries = it->entries;
        if (const QString o = same.value(p.id); !o.isEmpty() && m_store->object(o))
            p.local.insert(QStringLiteral("object"), o);
        m_sheets.insert(p.id, p);
        m_dirty.insert(p.id);
    }
    remap(); // (before any value is compared: links name the sheets)
    QSet<QString> categories;
    for (const Part &p : std::as_const(m_sheets))
        if (bring.contains(p.id) || p.local.contains(QStringLiteral("object")))
            categories.insert(p.category);
    takeTemplates(categories);
    for (Part &p : m_sheets) {
        const Object *o = m_store->object(p.local.value(QStringLiteral("object")).toString());
        if (!o || isOut(p))
            continue;
        fetchPictures(p, peer.folder);
        for (const QString &key : keysOf(p, o)) {
            FieldType t;
            if (!sharedField(p.category, key, &t))
                continue;
            const QJsonValue mine = valueIn(*o, key, t);
            const Entry e = p.entries.value(key);
            const Version *v = newest(e);
            if (saysNothing(mine) || (v && !fits(t, v->value)))
                continue; // (the series fills it in)
            if (v && v->value == mine) {
                setBase(p, key, Base{v->head, hashOf(mine)});
            } else if (!v || saysNothing(v->value)) { // this book fills it in
                setBase(p, key, Base{write(p, key, mine, allSeen(e)).head, hashOf(mine)});
            } else if (t == FieldType::Objects) { // the links of both
                QJsonArray all = v->value.toArray();
                for (const QJsonValue &x : mine.toArray())
                    if (!all.contains(x))
                        all << x;
                const Mark head = all == v->value.toArray() ? v->head : write(p, key, all, allSeen(e)).head;
                Object n = *m_store->object(o->id);
                valueOut(&n, key, t, all);
                m_store->putFromSeries(n);
                o = m_store->object(n.id);
                setBase(p, key, Base{head, hashOf(all)});
            } else { // both say something: this book keeps its own
                const Version &w = write(p, ownSlot(book(), key), QJsonObject{{QStringLiteral("v"), mine}}, {});
                setBase(p, key, Base{w.head, hashOf(mine)});
            }
        }
        if (apply(p))
            news.changed << nameOf(p.id);
    }
    for (Part &p : m_sheets)
        if (!p.local.contains(QStringLiteral("object")) && bring.contains(p.id) && !isOut(p)) {
            fetchPictures(p, peer.folder);
            makeObject(p);
            news.added << nameOf(p.id);
        }
    share(shareIds);
    emit changed();
    emit dirtied();
    return news;
}

void World::leave()
{
    if (m_state != State::Active && m_state != State::Paused)
        return;
    m_head.local.insert(QStringLiteral("left"), true);
    m_state = State::Left;
    touchHead();
    emit changed();
}

void World::comeBack()
{
    if (m_state != State::Left)
        return;
    m_head.local.remove(QStringLiteral("left"));
    m_state = State::Active;
    touchHead();
    takeObjects(false);
    emit changed();
}

void World::becomeFurther()
{
    if (m_state != State::Active && m_state != State::Paused)
        return;
    m_state = State::Active;
    const QString was = book(), is = objects::newId();
    int most = 0;
    for (const Book &b : books())
        most = qMax(most, b.number);
    const QString title = bookTitle(was);
    m_head.local.insert(QStringLiteral("book"), is);
    setBook(is, title, most + 1);
    for (Part &p : m_sheets) {
        for (const QString &slot : p.entries.keys()) {
            const Version *v = newest(p.entries.value(slot));
            if (!v || saysNothing(v->value))
                continue;
            if (slot == stateSlot(was)) {
                write(p, stateSlot(is), v->value, {});
            } else if (slot.startsWith(QStringLiteral("own:%1:").arg(was))) {
                const QString key = keyOfSlot(slot);
                const QJsonValue value = v->value;
                const Mark m = write(p, ownSlot(is, key), value, {}).head;
                if (const Base b = baseOf(p, key); !b.head.isNull())
                    setBase(p, key, Base{m, hashOf(value.toObject().value(QStringLiteral("v")))});
            }
        }
    }
    takeObjects(false);
    emit changed();
}

// ---------------------------------------------------------------- sheets

Part *World::sheetFor(const QString &objectId)
{
    const auto it = m_sheetOf.constFind(objectId);
    if (it == m_sheetOf.constEnd())
        return nullptr;
    const auto p = m_sheets.find(*it);
    return p == m_sheets.end() ? nullptr : &*p;
}
const Part *World::sheetFor(const QString &objectId) const { return const_cast<World *>(this)->sheetFor(objectId); }

bool World::isOut(const Part &p) const
{
    const Version *v = newest(p.entries.value(kGone));
    return v && !saysNothing(v->value);
}

bool World::isShared(const QString &objectId) const
{
    if (m_state != State::Active && m_state != State::Paused)
        return false;
    const Part *p = sheetFor(objectId);
    return p && !isOut(*p) && m_store->object(objectId);
}

QString World::sheetOf(const QString &objectId) const { return isShared(objectId) ? m_sheetOf.value(objectId) : QString(); }

QString World::objectOf(const QString &sheetId) const
{
    const auto it = m_sheets.constFind(sheetId);
    const QString o = it == m_sheets.constEnd() ? QString() : it->local.value(QStringLiteral("object")).toString();
    return m_store->object(o) ? o : QString();
}

int World::sharedCount() const
{
    return int(std::count_if(m_sheets.cbegin(), m_sheets.cend(), [this](const Part &p) { return !isOut(p) && !objectOf(p.id).isEmpty(); }));
}

void World::share(const QStringList &ids)
{
    if (m_state != State::Active)
        return;
    QStringList done;
    // (all of them are known before the first value is read: they name each other)
    for (const QString &oid : ids) {
        const Object *o = m_store->object(oid);
        if (!o || isShared(oid) || !isSafeCategory(o->category))
            continue;
        if (Part *p = sheetFor(oid)) { // it was in the series before
            write(*p, kGone, QJsonValue(), allSeen(p->entries.value(kGone)));
        } else {
            Part n;
            n.id = m_sheets.contains(oid) || m_broken.contains(oid) ? objects::newId() : oid;
            n.category = o->category;
            n.local.insert(QStringLiteral("object"), oid);
            m_sheets.insert(n.id, n);
            m_sheetOf.insert(oid, n.id);
            touch(n.id);
        }
        shareTemplates(o->category);
        done << oid;
    }
    for (const QString &oid : std::as_const(done)) {
        if (Part *p = sheetFor(oid)) {
            absorb(*p, false);
            apply(*p);
        }
        emit sheetChanged(oid);
    }
    if (!done.isEmpty())
        emit changed();
}

void World::takeOut(const QString &oid, bool deletedForAll)
{
    Part *p = sheetFor(oid);
    if (!p || m_state != State::Active || isOut(*p))
        return;
    absorb(*p, false);
    write(*p, kGone, deletedForAll ? kDeleted : kOut, allSeen(p->entries.value(kGone)));
    emit sheetChanged(oid);
    emit changed();
}

QList<World::Missing> World::notHere() const
{
    QList<Missing> out;
    if (m_state != State::Active)
        return out;
    for (const Part &p : m_sheets)
        if (!isOut(p) && objectOf(p.id).isEmpty())
            out << Missing{p.id, nameOf(p.id), p.category};
    std::sort(out.begin(), out.end(), [](const Missing &a, const Missing &b) { return a.name != b.name ? QString::localeAwareCompare(a.name, b.name) < 0 : a.sheet < b.sheet; });
    return out;
}

// The object of a sheet that this book does not have
void World::makeObject(Part &p)
{
    Object o;
    const QString was = p.local.value(QStringLiteral("object")).toString();
    o.id = !was.isEmpty() && !m_store->object(was) ? was : !m_store->object(p.id) ? p.id : objects::newId();
    o.category = p.category;
    // (two devices that take over the same news write the same object: nothing here is of this moment)
    for (const Entry &e : std::as_const(p.entries))
        for (const Version &v : e.versions)
            if (!o.created.isValid() || v.at < o.created)
                o.created = v.at;
    o.modified = o.created;
    o.name = nameOf(p.id);
    p.local.insert(QStringLiteral("object"), o.id);
    p.local.remove(QStringLiteral("base"));
    m_sheetOf.insert(o.id, p.id);
    touch(p.id);
    m_store->putFromSeries(o);
    apply(p);
}

QString World::bringIn(const QString &sheetId)
{
    const auto it = m_sheets.find(sheetId);
    if (m_state != State::Active || it == m_sheets.end() || !objectOf(sheetId).isEmpty())
        return objectOf(sheetId);
    takeTemplates({it->category});
    makeObject(*it);
    emit changed();
    return objectOf(sheetId);
}

QList<World::Missing> World::deletedElsewhere() const
{
    QList<Missing> out;
    if (m_state != State::Active)
        return out;
    for (const Part &p : m_sheets) {
        const Version *v = newest(p.entries.value(kGone));
        if (!v || v->value.toString() != kDeleted || v->book == book() || p.local.value(QStringLiteral("told")).toString() == v->head.text())
            continue;
        if (const Object *o = m_store->object(objectOf(p.id)))
            out << Missing{o->id, o->name, p.category};
    }
    std::sort(out.begin(), out.end(), [](const Missing &a, const Missing &b) { return a.name < b.name; });
    return out;
}

void World::keepDeleted(const QString &oid)
{
    Part *p = sheetFor(oid);
    const Version *v = p ? newest(p->entries.value(kGone)) : nullptr;
    if (!v)
        return;
    p->local.insert(QStringLiteral("told"), v->head.text());
    touch(p->id);
    emit changed();
}

QString World::nameOf(const QString &id) const
{
    auto it = m_sheets.constFind(m_sheetOf.value(id, id));
    if (it == m_sheets.constEnd())
        return QString();
    const Version *v = newest(it->entries.value(kName));
    return v ? v->value.toString() : QString();
}

// ---------------------------------------------------------------- fields

FieldState World::stateOf(const QString &oid, const QString &key) const
{
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    if (!p || !sharedField(p->category, key, &t))
        return FieldState::None;
    if (p->entries.value(slotOf(*p, key)).versions.size() > 1)
        return FieldState::Two;
    return hasOwn(*p, key) ? FieldState::Own : FieldState::Shared;
}

bool World::isOwn(const QString &oid, const QString &key) const
{
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    return p && hasOwn(*p, key);
}

QString World::labelOf(const QString &oid, const QString &key) const
{
    if (key == kName)
        return tr("Name");
    if (key == kColor)
        return tr("Color");
    const Object *o = m_store->object(oid);
    FieldDef tmp;
    const FieldDef *f = o ? defOf(o->category, key.mid(2), &tmp) : nullptr;
    return f ? f->label : key.mid(2);
}

QString World::textOf(const QString &category, const QString &key, const QJsonValue &v) const
{
    FieldType t = FieldType::Text;
    sharedField(category, key, &t);
    if (v.isArray()) {
        QStringList names;
        for (const QJsonValue &x : v.toArray()) {
            const Object *o = m_store->object(toLocal(x.toString()));
            const QString n = o ? o->name : nameOf(x.toString());
            names << (n.isEmpty() ? tr("(a sheet of another book)") : n);
        }
        return names.join(QStringLiteral(", "));
    }
    if (v.isBool())
        return v.toBool() ? tr("yes") : tr("no");
    if (t == FieldType::Number && !v.toString().isEmpty()) {
        FieldDef tmp;
        if (const FieldDef *f = defOf(category, key.mid(2), &tmp); f && !f->unit.isEmpty())
            return v.toString() + QLatin1Char(' ') + f->unit;
    }
    return v.toString();
}

QList<Shown> World::valuesOf(const QString &oid, const QString &key) const
{
    QList<Shown> out;
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    if (!p)
        return out;
    const QString slot = slotOf(*p, key);
    const Entry e = p->entries.value(slot);
    const Base base = baseOf(*p, key);
    const Version *here = withHead(e, base.head);
    if (!here)
        here = newest(e);
    const auto add = [&](Shown::Kind kind, const Mark &m, const QJsonValue &v, const QString &bookId, const QDateTime &at) {
        out << Shown{kind, m, textOf(p->category, key, v), bookTitle(bookId), at, v};
    };
    QList<QJsonValue> told;
    if (here) {
        add(Shown::Here, here->head, shownValue(*p, slot, *here), here->book, here->at);
        told << here->value;
    }
    for (const Version &v : e.versions)
        if (&v != here && !(here && v.head == here->head)) {
            add(Shown::Other, v.head, shownValue(*p, slot, v), v.book, v.at);
            told << v.value;
        }
    for (const Earlier &x : e.earlier)
        if (!told.contains(x.value))
            add(Shown::Before, x.head, slot == key ? x.value : x.value.toObject().value(QStringLiteral("v")), x.book, x.at);
    return out;
}

void World::makeOwn(const QString &oid, const QString &key)
{
    Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    const Object *o = m_store->object(oid);
    if (!p || !o || !sharedField(p->category, key, &t) || hasOwn(*p, key) || m_state != State::Active)
        return;
    absorb(*p, false);
    const QJsonValue v = valueIn(*o, key, t);
    const QString slot = ownSlot(book(), key);
    const Mark m = write(*p, slot, QJsonObject{{QStringLiteral("v"), v}}, allSeen(p->entries.value(slot))).head;
    setBase(*p, key, Base{m, hashOf(v)});
    emit sheetChanged(oid);
}

void World::useShared(const QString &oid, const QString &key)
{
    Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    if (!p || !hasOwn(*p, key) || !sharedField(p->category, key, &t) || m_state != State::Active)
        return;
    absorb(*p, false);
    const QString slot = ownSlot(book(), key);
    write(*p, slot, QJsonValue(), allSeen(p->entries.value(slot)));
    // the own value is an earlier one of the field from now on
    if (const Entry own = p->entries.value(slot); !own.earlier.isEmpty() && t != FieldType::Picture) {
        const Earlier x = own.earlier.first();
        addEarlier(&p->entries[key], Earlier{x.head, x.value.toObject().value(QStringLiteral("v")), x.book, x.at});
        orderEarlier(&p->entries[key]);
    }
    // the object shows the series' value again (or nothing, when the series has none)
    Object o = *m_store->object(oid);
    const Version *v = newest(p->entries.value(key));
    const QJsonValue value = v ? v->value : QJsonValue();
    // (a picture whose file is not here yet: none until it comes)
    const bool waits = t == FieldType::Picture && !saysNothing(value) && !QFileInfo::exists(m_store->picturePath(value.toString()));
    valueOut(&o, key, t, waits ? QJsonValue() : value);
    setBase(*p, key, v && !waits ? Base{v->head, hashOf(valueIn(o, key, t))} : Base{});
    m_store->putFromSeries(o);
    emit sheetChanged(oid);
}

void World::giveOwn(const QString &oid, const QString &key)
{
    Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    const Object *o = m_store->object(oid);
    if (!p || !o || !hasOwn(*p, key) || !sharedField(p->category, key, &t) || m_state != State::Active)
        return;
    absorb(*p, false);
    const QJsonValue v = valueIn(*o, key, t);
    const QString slot = ownSlot(book(), key);
    write(*p, slot, QJsonValue(), allSeen(p->entries.value(slot)));
    const Mark m = write(*p, key, v, allSeen(p->entries.value(key))).head;
    setBase(*p, key, Base{m, hashOf(v)});
    emit sheetChanged(oid);
}

void World::choose(const QString &oid, const QString &key, const Mark &mark)
{
    Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    if (!p || !sharedField(p->category, key, &t) || m_state != State::Active)
        return;
    absorb(*p, false);
    const QString slot = slotOf(*p, key);
    const Entry e = p->entries.value(slot);
    QJsonValue value;
    bool found = false;
    for (const Version &v : e.versions)
        if (v.head == mark) {
            value = v.value;
            found = true;
        }
    for (const Earlier &x : e.earlier)
        if (!found && x.head == mark) {
            value = x.value;
            found = true;
        }
    if (!found)
        return;
    const Version w = write(*p, slot, value, allSeen(e));
    for (const Version &v : e.versions) // what was not chosen can be taken back
        if (v.value != value && t != FieldType::Picture)
            addEarlier(&p->entries[slot], Earlier{v.head, v.value, v.book, v.at});
    orderEarlier(&p->entries[slot]);
    Object o = *m_store->object(oid);
    valueOut(&o, key, t, shownValue(*p, slot, w));
    o.modified = w.at;
    setBase(*p, key, Base{w.head, hashOf(valueIn(o, key, t))});
    m_store->putFromSeries(o);
    emit sheetChanged(oid);
}

bool World::canJoinBoth(const QString &oid, const QString &key) const
{
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    FieldType t;
    return p && sharedField(p->category, key, &t) && key != kName && key != kColor && (t == FieldType::LongText || t == FieldType::Text || t == FieldType::Date)
           && p->entries.value(slotOf(*p, key)).versions.size() > 1;
}

void World::chooseBoth(const QString &oid, const QString &key, const QString &between)
{
    if (!canJoinBoth(oid, key) || m_state != State::Active)
        return;
    Part *p = sheetFor(oid);
    absorb(*p, false);
    FieldType t;
    sharedField(p->category, key, &t);
    const QString slot = slotOf(*p, key);
    const Entry e = p->entries.value(slot);
    QStringList parts;
    for (const Shown &s : valuesOf(oid, key))
        if (s.kind != Shown::Before && !s.value.toString().isEmpty())
            parts << s.value.toString();
    const QJsonValue both = parts.join(between);
    const Version w = write(*p, slot, slot == key ? both : QJsonValue(QJsonObject{{QStringLiteral("v"), both}}), allSeen(e));
    Object o = *m_store->object(oid);
    valueOut(&o, key, t, both);
    o.modified = w.at;
    setBase(*p, key, Base{w.head, hashOf(valueIn(o, key, t))});
    m_store->putFromSeries(o);
    emit sheetChanged(oid);
}

QStringList World::twoVersions(const QString &oid) const
{
    QStringList out;
    if (const Part *p = isShared(oid) ? sheetFor(oid) : nullptr)
        for (const QString &key : keysOf(*p, nullptr))
            if (stateOf(oid, key) == FieldState::Two)
                out << key;
    return out;
}

QStringList World::withTwoVersions() const
{
    QStringList out;
    for (const objects::Object *o : m_store->objects())
        if (!twoVersions(o->id).isEmpty())
            out << o->id;
    return out;
}

QString World::stateText(const QString &oid, const QString &bookId) const
{
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    if (!p)
        return QString();
    QStringList all; // (two devices of the same book that wrote apart: both)
    for (const Version &v : p->entries.value(stateSlot(bookId)).versions)
        if (!v.value.toString().isEmpty())
            all << v.value.toString();
    return all.join(QLatin1Char('\n'));
}

void World::setStateText(const QString &oid, const QString &text)
{
    Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    if (!p || m_state != State::Active || stateText(oid, book()) == text)
        return;
    write(*p, stateSlot(book()), text.isEmpty() ? QJsonValue() : QJsonValue(text), allSeen(p->entries.value(stateSlot(book()))));
}

QList<QPair<QString, QString>> World::ownOf(const QString &oid, const QString &bookId) const
{
    QList<QPair<QString, QString>> out;
    const Part *p = isShared(oid) ? sheetFor(oid) : nullptr;
    if (!p)
        return out;
    const QString prefix = QStringLiteral("own:%1:").arg(bookId);
    for (auto it = p->entries.cbegin(); it != p->entries.cend(); ++it) {
        const Version *v = it.key().startsWith(prefix) ? newest(*it) : nullptr;
        if (v && v->value.isObject())
            out << qMakePair(labelOf(oid, keyOfSlot(it.key())), textOf(p->category, keyOfSlot(it.key()), v->value.toObject().value(QStringLiteral("v"))));
    }
    return out;
}

// ---------------------------------------------------------------- templates

void World::shareTemplates(const QString &category)
{
    const objects::Category *c = m_store->category(category);
    if (!c)
        return;
    QJsonObject known = m_head.local.value(QStringLiteral("known")).toObject();
    QStringList ids;
    for (const QJsonValue &v : known.value(category).toArray())
        ids << v.toString();
    const QStringList were = ids;
    if (!m_head.entries.contains(categorySlot(category)))
        write(m_head, categorySlot(category), QJsonObject{{QStringLiteral("name"), c->name}, {QStringLiteral("color"), c->color.isValid() ? c->color.name() : QString()}}, {});
    for (int i = 0; i < c->fields.size(); ++i) {
        const FieldDef &f = c->fields.at(i);
        if (!m_head.entries.contains(defSlot(category, f.id))) {
            QJsonObject o = f.toJson();
            o.insert(QStringLiteral("after"), i > 0 ? c->fields.at(i - 1).id : QString());
            write(m_head, defSlot(category, f.id), o, {});
        }
        if (!ids.contains(f.id))
            ids << f.id;
    }
    if (ids != were) {
        known.insert(category, QJsonArray::fromStringList(ids));
        m_head.local.insert(QStringLiteral("known"), known);
        touchHead();
    }
}

void World::takeTemplates(const QSet<QString> &categories)
{
    objects::Schema s = m_store->schema();
    QJsonObject known = m_head.local.value(QStringLiteral("known")).toObject();
    bool any = false, knew = true;
    for (const QString &cid : categories) {
        if (!isSafeCategory(cid))
            continue;
        QStringList ids;
        for (const QJsonValue &v : known.value(cid).toArray())
            ids << v.toString();
        objects::Category *c = s.category(cid);
        if (!c) {
            objects::Category n;
            n.id = cid;
            const Version *v = newest(m_head.entries.value(categorySlot(cid)));
            n.name = v ? v->value.toObject().value(QStringLiteral("name")).toString() : cid;
            n.color = QColor(v ? v->value.toObject().value(QStringLiteral("color")).toString() : QString());
            s.categories << n;
            c = &s.categories.last();
            ids.clear();
            any = true;
        }
        // the fields that are new here, each behind the one that it stood behind
        QHash<QString, QPair<FieldDef, QString>> fresh;
        for (auto it = m_head.entries.cbegin(); it != m_head.entries.cend(); ++it) {
            const QString prefix = defSlot(cid, QString());
            const Version *v = it.key().startsWith(prefix) ? newest(*it) : nullptr;
            const QString fid = it.key().mid(prefix.size());
            if (!v || ids.contains(fid))
                continue;
            ids << fid;
            knew = false;
            const FieldDef f = FieldDef::fromJson(v->value.toObject());
            if (!f.id.isEmpty() && !c->field(f.id))
                fresh.insert(f.id, {f, v->value.toObject().value(QStringLiteral("after")).toString()});
        }
        while (!fresh.isEmpty()) {
            QStringList order = fresh.keys();
            std::sort(order.begin(), order.end());
            QString next;
            for (const QString &f : std::as_const(order))
                if (next.isEmpty() && (fresh.value(f).second.isEmpty() || c->field(fresh.value(f).second)))
                    next = f;
            if (next.isEmpty())
                next = order.first();
            const auto [def, after] = fresh.take(next);
            int at = after.isEmpty() ? 0 : int(c->fields.size());
            for (int i = 0; i < c->fields.size(); ++i)
                if (!after.isEmpty() && c->fields.at(i).id == after)
                    at = i + 1;
            c->fields.insert(at, def);
            any = true;
        }
        known.insert(cid, QJsonArray::fromStringList(ids));
    }
    if (!knew || any) {
        m_head.local.insert(QStringLiteral("known"), known);
        touchHead();
    }
    if (any) {
        const bool was = m_working;
        m_working = true;
        m_store->setSchema(s);
        m_working = was;
    }
}

void World::schemaEdited()
{
    if (m_working || m_state != State::Active)
        return;
    QSet<QString> cats;
    for (const Part &p : std::as_const(m_sheets))
        if (!isOut(p))
            cats.insert(p.category);
    for (const QString &c : std::as_const(cats))
        shareTemplates(c);
}

// ---------------------------------------------------------------- news from another book

News World::take(const Peer &peer)
{
    News news;
    if (m_working || m_state != State::Active || peer.problem != Peer::Ok || peer.series() != id() || peer.book() == book() || peer.book().isEmpty())
        return news;
    if (peer.encrypted && !plainAllowed() && !vault::seals(fileOf(QLatin1String(kHeadFile))))
        return news;
    if (!may(QStringLiteral("object:series_series"))) {
        news.again = true;
        return news;
    }
    m_working = true;
    vault::Scope open(peer.folder);
    edited(m_store->changedIds()); // (what is being written here comes first)
    if (merge(&m_head.entries, peer.head.entries))
        touchHead();
    QSet<QString> categories;
    for (auto it = peer.sheets.cbegin(); it != peer.sheets.cend(); ++it)
        categories.insert(it->category);
    takeTemplates(categories);
    // every sheet is known before the first value is put into an object: they name each other
    QStringList ids = peer.sheets.keys();
    std::sort(ids.begin(), ids.end());
    QStringList fresh;
    for (const QString &sid : std::as_const(ids)) {
        const Part &theirs = peer.sheets[sid];
        if (m_newer.contains(sid))
            continue;
        if (!may(QStringLiteral("object:series_") + sid)) {
            news.again = true;
            continue;
        }
        if (m_broken.contains(sid)) { // damaged here: whole again from there, and what the object says counts (two versions where they differ)
            if (!keepAside(sid))
                continue;
            Part p;
            p.id = theirs.id;
            p.category = theirs.category;
            p.entries = theirs.entries;
            const Object *mine = m_store->object(sid);
            if (!mine || mine->category != p.category || m_sheetOf.contains(sid)) {
                mine = nullptr;
                const Version *name = newest(p.entries.value(kName));
                for (const Object *o : m_store->objects(p.category))
                    if (!mine && name && !m_sheetOf.contains(o->id) && plainName(o->name) == plainName(name->value.toString()))
                        mine = o;
            }
            m_broken.remove(sid);
            if (m_broken.isEmpty())
                m_problem.clear();
            if (mine) {
                p.local.insert(QStringLiteral("object"), mine->id);
                m_sheetOf.insert(mine->id, sid);
            }
            m_sheets.insert(sid, p);
            touch(sid);
            if (mine && !isOut(m_sheets[sid])) {
                absorb(m_sheets[sid], false);
                apply(m_sheets[sid]);
                emit sheetChanged(mine->id);
            }
            continue;
        }
        auto it = m_sheets.find(sid);
        if (it == m_sheets.end()) {
            Part p;
            p.id = theirs.id;
            p.category = theirs.category;
            p.entries = theirs.entries;
            m_sheets.insert(sid, p);
            touch(sid);
            fresh << sid;
        }
    }
    for (const QString &sid : std::as_const(ids)) {
        auto it = m_sheets.find(sid);
        if (it == m_sheets.end() || !may(QStringLiteral("object:series_") + sid))
            continue;
        const Part &theirs = peer.sheets[sid];
        Part &p = *it;
        if (fresh.contains(sid)) {
            if (isOut(p))
                continue;
            joinLists(p);
            fetchPictures(p, peer.folder);
            makeObject(p);
            news.added << nameOf(sid);
            continue;
        }
        const QString oid = objectOf(sid);
        if (!oid.isEmpty() && !may(QStringLiteral("object:") + oid)) {
            news.again = true;
            continue;
        }
        const bool wasOut = isOut(p);
        const QStringList hadTwo = oid.isEmpty() ? QStringList() : twoVersions(oid);
        Entries both = p.entries;
        const bool more = merge(&both, theirs.entries);
        if (more) {
            if (wasOut && !oid.isEmpty()) { // (it comes back into the series: what was written here meanwhile counts as well)
                Part back = p;
                back.entries = both;
                if (!isOut(back)) {
                    absorb(p, false);
                    both = p.entries;
                    merge(&both, theirs.entries);
                }
            }
            p.entries = both;
            touch(sid);
        }
        if (isOut(p)) {
            if (!wasOut && !oid.isEmpty()) {
                const Version *v = newest(p.entries.value(kGone));
                if (v->value.toString() == kDeleted)
                    news.asked << m_store->object(oid)->name;
                emit sheetChanged(oid);
            }
            continue;
        }
        if (more)
            joinLists(p);
        const bool pictures = fetchPictures(p, peer.folder);
        if (oid.isEmpty() || (!more && !pictures))
            continue;
        const bool objectChanged = apply(p);
        const QStringList two = twoVersions(oid);
        if (std::any_of(two.cbegin(), two.cend(), [&](const QString &k) { return !hadTwo.contains(k); }))
            news.two << m_store->object(oid)->name;
        else if (objectChanged)
            news.changed << m_store->object(oid)->name;
        emit sheetChanged(oid);
    }
    m_working = false;
    emit changed();
    return news;
}

// ---------------------------------------------------------------- for the store

void World::edited(const QSet<QString> &ids)
{
    if (m_state != State::Active)
        return;
    for (const QString &id : ids)
        if (Part *p = sheetFor(id); p && !isOut(*p))
            if (absorb(*p, false))
                emit sheetChanged(id);
}

void World::added(const QString &objectId)
{
    if (m_state == State::Active && !m_working && newOnesShared())
        share({objectId});
}

void World::touch(const QString &sheetId)
{
    const bool was = isDirty();
    m_dirty.insert(sheetId);
    if (!was)
        emit dirtied();
}

void World::touchHead()
{
    const bool was = isDirty();
    m_headDirty = true;
    if (!was)
        emit dirtied();
}

bool World::save(QString *error)
{
    if (!isDirty() || m_state == State::Closed || m_state == State::None)
        return true;
    QDir().mkpath(m_dir);
    bool ok = true;
    const auto put = [&](const QString &id, const QByteArray &data, const QString &title, std::function<void()> done) {
        QString why;
        if (!savebatch::put(fileOf(id), data, &why, title, tr("Series"), std::move(done))) {
            ok = false;
            if (error)
                *error = why;
        }
    };
    if (m_headDirty)
        put(QLatin1String(kHeadFile), m_head.toFile(), title(), [this] { m_headDirty = false; });
    for (const QString &id : QSet<QString>(m_dirty)) {
        if (const auto it = m_sheets.constFind(id); it != m_sheets.constEnd() && !m_broken.contains(id))
            put(id, it->toFile(), nameOf(id), [this, id] { m_dirty.remove(id); });
        else
            m_dirty.remove(id);
    }
    return ok;
}

void World::writeUnsaved(const QString &dir, CopyTally *tally) const
{
    if (!tally || !isDirty() || m_state == State::Closed || m_state == State::None)
        return;
    const auto put = [&](const QString &id, const QByteArray &data) {
        const QString rel = folderName() + QLatin1Char('/') + id + QStringLiteral(".json"), target = QDir(dir).filePath(rel);
        QDir().mkpath(QFileInfo(target).absolutePath());
        QString why;
        tally->add(rel, safesave::writeFile(target, data, &why), why);
    };
    if (m_headDirty)
        put(QLatin1String(kHeadFile), m_head.toFile());
    for (const QString &id : m_dirty)
        if (const auto it = m_sheets.constFind(id); it != m_sheets.constEnd() && !m_broken.contains(id))
            put(id, it->toFile());
}

bool World::usesPicture(const QString &name) const
{
    for (const Part &p : m_sheets)
        for (auto it = p.entries.cbegin(); it != p.entries.cend(); ++it)
            for (const Version &v : it->versions)
                if (shownValue(p, it.key(), v).toString() == name)
                    return true;
    return false;
}

bool World::keepsLinks(const QString &objectId, const QString &removedId) const
{
    if (m_state != State::Active && m_state != State::Paused)
        return false;
    const Part *r = sheetFor(removedId);
    return r && !isOut(*r) && isShared(objectId);
}

} // namespace series
} // namespace qb
