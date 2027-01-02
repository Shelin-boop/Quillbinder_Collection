#include "core/StoryBoard.h"

#include "core/BinderItem.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/SyncSafety.h"
#include "core/crypto/Vault.h"
#include "core/PathSafety.h"

#include <QRandomGenerator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

#include <algorithm>

namespace qb {
namespace story {

namespace {

struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};

constexpr qint64 kMaxFile = 200 * 1024; // (Live Sync and the tools' data: 256 KiB)
constexpr int kMaxNote = 20000;
constexpr int kUndoSteps = 200;

const char *const kFolders[] = {"who-appears", "plot-grid", "story-timeline"};

// An id as part of a file's name: names in tooldata/ have at most 40 characters (the program's ids are UUIDs, 36; others are hashed)
QString shortId(const QString &id)
{
    if (id.size() <= 36 && pathsafety::isSafeId(id))
        return id;
    return QLatin1Char('x') + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

QString path(Part part, const QString &kind, const QString &id)
{
    return QStringLiteral("tooldata/%1/%2%3.json").arg(QLatin1String(kFolders[int(part)]), kind, id.isEmpty() ? QString() : shortId(id));
}
QString sceneFile(Part part, const QString &scene) { return path(part, QStringLiteral("s-"), scene); }
QString calendarFile() { return path(Part::Time, QStringLiteral("calendar"), QString()); }
QString lineFile(const QString &id) { return path(Part::Plot, QStringLiteral("l-"), id); }
QString namesFile(const QString &object) { return path(Part::Appears, QStringLiteral("n-"), object); }

QString markKey(Mark m) { return m == Mark::Here ? QStringLiteral("here") : m == Mark::Mentioned ? QStringLiteral("mentioned") : QStringLiteral("not"); }
QString unitKey(Unit u)
{
    return u == Unit::Minutes ? QStringLiteral("min") : u == Unit::Days ? QStringLiteral("d") : u == Unit::Weeks ? QStringLiteral("w") : QStringLiteral("h");
}

QStringList strings(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &x : v.toArray())
        if (!x.toString().isEmpty())
            out << x.toString();
    return out;
}

void setOrDrop(QJsonObject &o, const QString &key, const QJsonValue &v, bool drop)
{
    if (drop)
        o.remove(key);
    else
        o.insert(key, v);
}

// nothing in it but what names the file
bool isHollow(const QJsonObject &o)
{
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.key() != QLatin1String("format") && it.key() != QLatin1String("scene") && it.key() != QLatin1String("object"))
            return false;
    return true;
}

} // namespace

// ---------------------------------------------------------------- the book

static void addRows(const Project *p, const BinderItem *parent, int depth, const QString &chapter, int *number, QList<Row> *out)
{
    for (const BinderItem *it : parent->children) {
        if (!it->hasText() || p->isTemplate(it))
            continue;
        Row r;
        r.id = it->id;
        r.title = it->title;
        r.depth = depth;
        r.head = it->isFolder() || std::any_of(it->children.begin(), it->children.end(), [](const BinderItem *c) { return c->hasText(); });
        if (!it->isFolder() || it->wordCount > 0)
            r.number = ++*number;
        r.chapter = r.head || chapter.isEmpty() ? it->id : chapter;
        out->append(r);
        addRows(p, it, depth + 1, r.head ? it->id : chapter, number, out);
    }
}

QList<Row> bookRows(const Project *project)
{
    QList<Row> out;
    int number = 0;
    if (project && project->draft())
        addRows(project, project->draft(), 0, QString(), &number, &out);
    return out;
}

// ---------------------------------------------------------------- the board

Board::Board(Project *project) : QObject(project), m_project(project)
{
    setObjectName(QStringLiteral("storyBoard"));
    m_write.setSingleShot(true);
    m_write.setInterval(400);
    connect(&m_write, &QTimer::timeout, this, [this] { flush(); });
    // (a save, and the backup that follows it, has what was noted a moment ago)
    connect(project, &Project::saved, this, [this] {
        if (!m_dirty.isEmpty())
            flush();
    });
}

Project *Board::project() const { return m_project; }

Board *Board::existing(const Project *project)
{
    return project ? project->findChild<Board *>(QStringLiteral("storyBoard"), Qt::FindDirectChildrenOnly) : nullptr;
}

Board *Board::of(Project *project)
{
    if (!project)
        return nullptr;
    if (Board *b = existing(project))
        return b;
    return new Board(project);
}

QString Board::folderOf(Part part) { return QLatin1String(kFolders[int(part)]); }

bool Board::partOf(const QString &folder, Part *part)
{
    for (int i = 0; i < 3; ++i)
        if (folder == QLatin1String(kFolders[i])) {
            *part = Part(i);
            return true;
        }
    return false;
}

QString Board::partName(Part part)
{
    return part == Part::Plot ? S::tr("Plot Grid") : part == Part::Time ? S::tr("Story Timeline") : S::tr("Who Appears Where");
}

QStringList Board::filesOf(const QString &document)
{
    return {sceneFile(Part::Appears, document), sceneFile(Part::Plot, document), sceneFile(Part::Time, document)};
}

bool Board::canChange(Part part, const QString &scene) const
{
    if (!m_project || m_project->liveReadOnly())
        return false;
    const QString name = scene.isEmpty() ? QStringLiteral("x") : QStringLiteral("s-") + shortId(scene);
    return m_project->canChange(QStringLiteral("object:%1_%2").arg(folderOf(part), name));
}

void Board::need(Part part) const
{
    if (!m_loaded[int(part)])
        const_cast<Board *>(this)->load(part);
}

static bool readJson(const QString &file, QJsonObject *out)
{
    const QFileInfo fi(file);
    if (!fi.isFile() || fi.isSymLink() || fi.size() > 4 * kMaxFile)
        return false;
    QByteArray bytes;
    if (!vault::readFile(file, &bytes))
        return false;
    const QJsonDocument d = QJsonDocument::fromJson(bytes);
    if (!d.isObject())
        return false;
    *out = d.object();
    return true;
}

static QJsonObject joined(const QJsonObject &base, const QJsonObject &mine, const QJsonObject &theirs, bool *clash, const QString &in = QString());

// Which file has this content: the one named after the scene, the plot line, or the object in it
static QString fileOfContent(Part part, const QJsonObject &o, const QString &path)
{
    const auto id = [&](const char *key) { return o.value(QLatin1String(key)).toString(); };
    if (part == Part::Time && path.section(QLatin1Char('/'), -1).startsWith(QLatin1String("calendar")))
        return calendarFile();
    if (const QString line = id("line"); part == Part::Plot && !line.isEmpty())
        return lineFile(line);
    if (const QString scene = id("scene"); !scene.isEmpty())
        return sceneFile(part, scene);
    if (const QString object = id("object"); part == Part::Appears && !object.isEmpty())
        return namesFile(object);
    return path;
}

void Board::load(Part part)
{
    m_loaded[int(part)] = true;
    if (!m_project)
        return;
    const QString below = QLatin1String("tooldata/") + folderOf(part) + QLatin1Char('/');
    const QDir dir(m_project->folderPath() + QLatin1Char('/') + below);
    QHash<QString, QJsonObject> copies; // what a sync program put beside a file when two computers had changed it ("s-...-LAPTOP.json")
    for (const QString &name : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QJsonObject o;
        if (m_dirty.contains(below + name) || !readJson(dir.filePath(name), &o)) // (a file that cannot be read stays as it is)
            continue;
        if (fileOfContent(part, o, below + name) != below + name) {
            copies.insert(below + name, o);
            continue;
        }
        m_files.insert(below + name, o);
        m_known.insert(below + name, o);
        parse(below + name);
    }
    if (copies.isEmpty() || m_project->isFollower() || m_project->liveReadOnly())
        return;
    // its notes come into the table; the copy itself goes into settings/conflicts (else a note deleted later would come back with it)
    for (auto it = copies.cbegin(); it != copies.cend(); ++it) {
        const QString file = fileOfContent(part, *it, it.key()), full = m_project->folderPath() + QLatin1Char('/') + it.key();
        bool clash = false;
        const QJsonObject mine = m_files.value(file), both = joined(QJsonObject(), *it, mine, &clash);
        if (syncsafe::keepCopy(full, m_project->settingsDir(), QFileInfo(file).completeBaseName()).isEmpty())
            continue;
        if (both != mine)
            apply(file, both);
        m_taken << full; // (it goes when what came from it is written)
    }
    QTimer::singleShot(0, this, [this] {
        noteDirty(); // (or, when the copies had nothing new, only they go)
        if (m_dirty.isEmpty())
            flush();
    });
}

QString noteOfBoth(const QString &before, const QString &mine, const QString &now)
{
    const QString b = before.trimmed(), m = mine.trimmed(), n = now.trimmed();
    if (n == b || m.contains(n))
        return m;
    if (m == b || n.contains(m))
        return n;
    return n + QLatin1Char('\n') + m;
}

// What two devices changed in one file since both had "base": everything of both; where both changed the same value, theirs (clash is told,
// but for what is one click and no words: a mark, a color, a place in the row).
static QJsonObject joined(const QJsonObject &base, const QJsonObject &mine, const QJsonObject &theirs, bool *clash, const QString &in)
{
    QJsonObject out = theirs;
    const bool notes = in == QLatin1String("notes"), marks = in == QLatin1String("marks");
    const QStringList here = mine.keys(), before = base.keys();
    QSet<QString> keys(here.begin(), here.end());
    keys.unite(QSet<QString>(before.begin(), before.end()));
    // (how long a scene lasts is a number and its unit: never the number of one and the unit of the other)
    const auto span = [](const QJsonObject &o) { return std::pair(o.value(QStringLiteral("lasts")), o.value(QStringLiteral("unit"))); };
    if (in.isEmpty() && span(mine) != span(base) && span(theirs) != span(base)) {
        keys.remove(QStringLiteral("lasts"));
        keys.remove(QStringLiteral("unit"));
        *clash = *clash || span(mine) != span(theirs);
    }
    for (const QString &k : std::as_const(keys)) {
        const QJsonValue b = base.value(k), m = mine.value(k), t = theirs.value(k);
        if (m == b || m == t)
            continue;
        const auto isInner = [&](const QJsonValue &v) { return k != QLatin1String("when") && (v.isObject() || v.isUndefined()); }; // (a date is one thing)
        const auto isList = [&](const QJsonValue &v) { return v.isArray() || v.isUndefined(); };
        if (t == b) {
            if (m.isUndefined())
                out.remove(k);
            else
                out.insert(k, m);
        } else if (isInner(m) && isInner(t) && isInner(b)) {
            const QJsonObject o = joined(b.toObject(), m.toObject(), t.toObject(), clash, k);
            if (o.isEmpty())
                out.remove(k);
            else
                out.insert(k, o);
        } else if ((k == QLatin1String("off") || k == QLatin1String("more") || k == QLatin1String("fine")) && isList(m) && isList(t) && isList(b)) {
            const QStringList lb = strings(b), lm = strings(m);
            QStringList l = strings(t);
            l.removeIf([&](const QString &x) { return lb.contains(x) && !lm.contains(x); });
            for (const QString &x : lm)
                if (!lb.contains(x) && !l.contains(x))
                    l << x;
            setOrDrop(out, k, QJsonArray::fromStringList(l), l.isEmpty());
        } else if (notes && m.isString() && t.isString()) {
            out.insert(k, noteOfBoth(b.toString(), m.toString(), t.toString()));
        } else if (notes) {
            if (t.isUndefined()) // (deleted there, changed here: the words stay)
                out.insert(k, m);
        } else if (!marks && k != QLatin1String("color") && k != QLatin1String("order") && k != QLatin1String("format")) {
            *clash = true;
        }
    }
    return out;
}

bool isPart(const QString &path)
{
    Part part;
    return path.startsWith(QLatin1String("tooldata/")) && path.endsWith(QLatin1String(".json")) && path.count(QLatin1Char('/')) == 2
        && Board::partOf(path.section(QLatin1Char('/'), 1, 1), &part);
}

QByteArray mergeFiles(const QByteArray &standing, const QByteArray &other, const QByteArray &before)
{
    const QJsonDocument a = QJsonDocument::fromJson(standing), b = QJsonDocument::fromJson(other);
    if (!a.isObject() || !b.isObject())
        return QByteArray();
    bool clash = false;
    const QJsonObject both = joined(QJsonDocument::fromJson(before).object(), b.object(), a.object(), &clash);
    if (clash)
        return QByteArray();
    return both == a.object() ? standing : QJsonDocument(both).toJson(QJsonDocument::Compact);
}

void Board::readAgain(const QStringList &files, bool own)
{
    if (!m_project)
        return;
    QSet<int> parts;
    bool again = false;
    for (const QString &file : files) {
        Part part;
        if (!file.startsWith(QLatin1String("tooldata/")) || !partOf(file.section(QLatin1Char('/'), 1, 1), &part) || !m_loaded[int(part)])
            continue; // (not loaded: read when it is needed)
        const QString full = m_project->folderPath() + QLatin1Char('/') + file;
        QJsonObject theirs;
        if (QFileInfo::exists(full) && !readJson(full, &theirs))
            continue; // (a file that cannot be read leaves what is here)
        const QJsonObject base = m_known.value(file), mine = m_files.value(file);
        if (own) { // (what was changed here since is on its way)
            // The word of this window's own change can come when another device's, made from it, is in the folder already. What that one added
            // is told next; known is what this window wrote. (Else the addition looked like something that was removed here, and it was removed
            // on every device.)
            QList<QJsonObject> sent = m_sent.take(file);
            const qsizetype at = sent.indexOf(theirs);
            if (at >= 0 || theirs == mine)
                m_known.insert(file, theirs);
            else if (!sent.isEmpty())
                m_known.insert(file, sent.constFirst());
            if (sent.size() > qMax<qsizetype>(at, 0) + 1)
                m_sent.insert(file, sent.mid(qMax<qsizetype>(at, 0) + 1));
            continue;
        }
        bool clash = false;
        QJsonObject both = mine == base ? theirs : joined(base, mine, theirs, &clash);
        if (isHollow(both))
            both = QJsonObject();
        else // (removed there, changed here: it stays, and whose it is stays with it)
            for (const char *key : {"format", "scene", "object"})
                if (!both.contains(QLatin1String(key)) && mine.contains(QLatin1String(key)))
                    both.insert(QLatin1String(key), mine.value(QLatin1String(key)));
        // (this window's own words go to the host as a change of the state before this one: it refuses them, and they are kept as a draft)
        if (clash && m_dirty.contains(file))
            flush();
        m_known.insert(file, theirs);
        m_sent.remove(file); // (made before this one: the host brings both together, and tells it like a change of another device)
        if (both != mine) {
            apply(file, both);
            parts.insert(int(part));
        }
        if (both == theirs) {
            m_dirty.remove(file);
        } else {
            m_dirty.insert(file);
            again = true;
        }
    }
    if (again) {
        noteDirty();
        m_write.start(300 + QRandomGenerator::global()->bounded(500)); // (not in step with the answers of the host: a change that comes before one is refused)
    } else if (m_dirty.isEmpty())
        m_project->setUnsavedExtra(QStringLiteral("story"), QString(), false);
    for (int p : std::as_const(parts))
        emit changed(Part(p));
}

static SceneTime readTime(const QJsonObject &o)
{
    SceneTime t;
    t.when = When::fromJson(o.value(QStringLiteral("when")).toObject());
    t.lasts = qBound(0, o.value(QStringLiteral("lasts")).toInt(), 999999);
    const QString u = o.value(QStringLiteral("unit")).toString();
    t.unit = u == QLatin1String("min") ? Unit::Minutes : u == QLatin1String("d") ? Unit::Days : u == QLatin1String("w") ? Unit::Weeks : Unit::Hours;
    t.fine = strings(o.value(QStringLiteral("fine")));
    return t;
}

QString wordsOfFile(const QString &folder, const QString &path, const QByteArray &bytes)
{
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    QStringList l;
    const auto say = [&](const QString &name, const QString &value) {
        if (!value.isEmpty())
            l << name + QLatin1Char(' ') + value;
    };
    if (path == calendarFile()) {
        const Calendar c = Calendar::fromJson(o);
        l << (c.kind == Calendar::Own ? S::tr("A calendar of its own, for an invented world") : c.kind == Calendar::Real ? S::tr("Real dates: 4 March 1923") : S::tr("The days are counted: day 1, day 2, ..."));
        if (c.kind == Calendar::Own) {
            for (const Calendar::Month &m : c.months)
                say(m.name + QLatin1Char(':'), S::tr("%n day(s)", nullptr, m.days));
            say(S::tr("Days of the week:"), c.weekdays.join(QStringLiteral(", ")));
            say(S::tr("After the year:"), c.era);
        }
    } else if (path.startsWith(QLatin1String("tooldata/") + Board::folderOf(Part::Time) + QLatin1Char('/'))) {
        QJsonObject c;
        readJson(folder + QLatin1Char('/') + calendarFile(), &c);
        const Calendar calendar = Calendar::fromJson(c);
        const SceneTime t = readTime(o);
        if (t.when.set)
            l << QStringLiteral("%1 %2").arg(calendar.dateText(t.when, true), calendar.timeText(t.when)).trimmed();
        if (t.lasts > 0)
            say(S::tr("Lasts:"), t.unit == Unit::Minutes ? S::tr("%n minute(s)", nullptr, t.lasts)
                                : t.unit == Unit::Days  ? S::tr("%n day(s)", nullptr, t.lasts)
                                : t.unit == Unit::Weeks ? S::tr("%n week(s)", nullptr, t.lasts)
                                                        : S::tr("%n hour(s)", nullptr, t.lasts));
    } else {
        for (const char *key : {"name", "about"})
            if (const QString v = o.value(QLatin1String(key)).toString(); !v.isEmpty())
                l << v;
        const QJsonObject notes = o.value(QStringLiteral("notes")).toObject();
        for (const QJsonValue &n : notes)
            l << n.toString();
        l << strings(o.value(QStringLiteral("more"))) << strings(o.value(QStringLiteral("off")));
    }
    return l.join(QLatin1Char('\n'));
}

QString titleOfFile(const Project *project, const QString &path)
{
    Part part;
    if (!Board::partOf(path.section(QLatin1Char('/'), 1, 1), &part))
        return QString();
    const QString name = path.section(QLatin1Char('/'), 2).chopped(5);
    QString of;
    if (path == calendarFile())
        of = S::tr("Calendar");
    else if (const BinderItem *item = project && name.startsWith(QLatin1String("s-")) ? project->item(name.mid(2)) : nullptr)
        of = item->title;
    return of.isEmpty() ? Board::partName(part) : QStringLiteral("%1: %2").arg(Board::partName(part), of);
}

// The lists of the board from the file's content (an absent file: what came from it goes)
void Board::parse(const QString &file)
{
    const QJsonObject o = m_files.value(file);
    const QString folder = file.section(QLatin1Char('/'), 1, 1), name = file.section(QLatin1Char('/'), 2).chopped(5);
    Part part;
    if (!partOf(folder, &part))
        return;
    // (the id of a scene or an object: from the file, or from its name when an id was too long for it)
    const auto idIn = [&](const char *key) {
        const QString id = o.value(QLatin1String(key)).toString();
        return !id.isEmpty() ? id : name.mid(2);
    };
    if (part == Part::Appears) {
        if (name.startsWith(QLatin1String("s-"))) {
            QHash<QString, Mark> marks;
            const QJsonObject ms = o.value(QStringLiteral("marks")).toObject();
            for (auto it = ms.begin(); it != ms.end(); ++it) {
                const QString v = it.value().toString();
                const Mark m = v == QLatin1String("here") ? Mark::Here : v == QLatin1String("mentioned") ? Mark::Mentioned : v == QLatin1String("not") ? Mark::Not : Mark::None;
                if (m != Mark::None)
                    marks.insert(it.key(), m);
            }
            const QString scene = idIn("scene");
            if (marks.isEmpty())
                m_marks.remove(scene);
            else
                m_marks.insert(scene, marks);
        } else if (name.startsWith(QLatin1String("n-"))) {
            NameRules r;
            r.off = strings(o.value(QStringLiteral("off")));
            r.more = strings(o.value(QStringLiteral("more")));
            r.hidden = o.value(QStringLiteral("hidden")).toBool();
            r.exact = o.value(QStringLiteral("exact")).toBool();
            const QString object = idIn("object");
            if (r.isEmpty())
                m_rules.remove(object);
            else
                m_rules.insert(object, r);
        }
    } else if (part == Part::Plot) {
        if (name.startsWith(QLatin1String("l-"))) {
            m_sortedValid = false;
            const QString id = o.value(QStringLiteral("line")).toString();
            if (o.isEmpty() || id.isEmpty()) {
                m_lines.remove(name.mid(2));
                return;
            }
            PlotLine l;
            l.id = id;
            l.name = o.value(QStringLiteral("name")).toString();
            l.color = QColor(o.value(QStringLiteral("color")).toString());
            l.about = o.value(QStringLiteral("about")).toString();
            l.order = o.value(QStringLiteral("order")).toDouble();
            m_lines.insert(id, l);
        } else if (name.startsWith(QLatin1String("s-"))) {
            m_sortedValid = false;
            QHash<QString, QString> notes;
            const QJsonObject ns = o.value(QStringLiteral("notes")).toObject();
            for (auto it = ns.begin(); it != ns.end(); ++it)
                if (!it.value().toString().isEmpty())
                    notes.insert(it.key(), it.value().toString());
            const QString scene = idIn("scene");
            if (notes.isEmpty())
                m_notes.remove(scene);
            else
                m_notes.insert(scene, notes);
        }
    } else if (name == QLatin1String("calendar")) {
        m_calendar = Calendar::fromJson(o);
    } else if (name.startsWith(QLatin1String("s-"))) {
        const SceneTime t = readTime(o);
        const QString scene = idIn("scene");
        if (t == SceneTime())
            m_times.remove(scene);
        else
            m_times.insert(scene, t);
    }
}

Board::Change Board::changeOf(const QString &file, const std::function<void(QJsonObject &)> &fn) const
{
    Change c{file, m_files.value(file), {}};
    c.after = c.before;
    fn(c.after);
    if (isHollow(c.after))
        c.after = QJsonObject();
    return c;
}

void Board::apply(const QString &file, const QJsonObject &o)
{
    if (o.isEmpty()) {
        // (the lists are found by the ids in the file: emptied first, then it goes)
        QJsonObject empty;
        for (const char *key : {"scene", "object"})
            if (const QJsonValue v = m_files.value(file).value(QLatin1String(key)); !v.isUndefined())
                empty.insert(QLatin1String(key), v);
        m_files.insert(file, empty);
        parse(file);
        m_files.remove(file);
    } else {
        m_files.insert(file, o);
        parse(file);
    }
    m_dirty.insert(file);
}

void Board::change(const QString &text, const QList<Change> &changes)
{
    Step s;
    s.text = text;
    for (const Change &c : changes)
        if (c.before != c.after)
            s.changes << c;
    if (s.changes.isEmpty())
        return;
    m_undo.resize(m_undoAt);
    m_undo << s;
    if (m_undo.size() > kUndoSteps)
        m_undo.removeFirst();
    m_undoAt = int(m_undo.size());
    step(s, false);
}

void Board::step(const Step &s, bool back)
{
    QSet<int> parts;
    for (const Change &c : s.changes) {
        const QJsonObject &from = back ? c.after : c.before, &to = back ? c.before : c.after;
        if (m_files.value(c.file) != from)
            continue; // (another device changed it since: its version stays)
        apply(c.file, to);
        Part part;
        if (partOf(c.file.section(QLatin1Char('/'), 1, 1), &part))
            parts.insert(int(part));
    }
    noteDirty();
    for (int p : std::as_const(parts))
        emit changed(Part(p));
    emit undoChanged();
}

void Board::undo()
{
    if (!canUndo())
        return;
    const Step s = m_undo.at(--m_undoAt);
    step(s, true);
}

void Board::redo()
{
    if (!canRedo())
        return;
    const Step s = m_undo.at(m_undoAt++);
    step(s, false);
}

void Board::noteDirty()
{
    if (m_dirty.isEmpty())
        return;
    m_write.setInterval(400);
    m_write.start();
    if (m_project)
        m_project->setUnsavedExtra(QStringLiteral("story"), S::tr("Story (plot grid, timeline, who appears where)"), true);
}

bool Board::flush(QString *error)
{
    m_write.stop();
    if (!m_project)
        return true;
    if (m_project->isLeaving()) { // (File > Save As is asking: nothing more is written into the original)
        if (!m_dirty.isEmpty())
            m_write.start();
        return true;
    }
    QString why;
    QSet<int> parts;
    for (const QString &file : QSet<QString>(m_dirty)) {
        const QString full = m_project->folderPath() + QLatin1Char('/') + file;
        bool ok = m_project->isFollower() || takeOther(file, &parts); // (shared: the host sees to it)
        const QJsonObject o = m_files.value(file);
        if (!ok) {
            if (why.isEmpty())
                why = S::tr("%1 was changed by another computer, and that version could not be kept.").arg(QDir::toNativeSeparators(full));
        } else if (o.isEmpty()) {
            ok = !QFileInfo::exists(full) || safesave::removeFile(full);
            if (!ok && why.isEmpty())
                why = S::tr("%1 could not be removed.").arg(QDir::toNativeSeparators(full));
        } else {
            const QByteArray bytes = QJsonDocument(o).toJson(QJsonDocument::Compact);
            QString e;
            QDir().mkpath(QFileInfo(full).absolutePath());
            ok = bytes.size() <= kMaxFile && safesave::writeFile(full, bytes, &e);
            if (!ok && why.isEmpty())
                why = e.isEmpty() ? S::tr("The notes of one scene are longer than 200 KB.") : e;
        }
        if (ok) {
            m_dirty.remove(file);
            QJsonObject there; // (in a shared project the file comes into the folder with the host's answer)
            if (!o.isEmpty() ? readJson(full, &there) && there == o : !QFileInfo::exists(full))
                m_known.insert(file, o);
            if (m_project->isFollower())
                m_sent[file] << o;
        }
    }
    m_project->setUnsavedExtra(QStringLiteral("story"), S::tr("Story (plot grid, timeline, who appears where)"), !m_dirty.isEmpty());
    for (int p : std::as_const(parts))
        emit changed(Part(p));
    if (m_dirty.isEmpty()) {
        for (const QString &copy : std::as_const(m_taken)) // (each one is in settings/conflicts)
            safesave::removeFile(copy);
        m_taken.clear();
        m_told = false;
        return true;
    }
    if (error)
        *error = why;
    m_write.setInterval(10000); // tried again by itself
    m_write.start();
    if (!m_told) {
        m_told = true;
        emit saveFailed(why);
    }
    return false;
}

// A project in the folder of a sync program: another computer wrote this file since it was read here. Everything of both goes into what is
// written now; where both changed the same value, this one's stands, and the other file is kept in settings/conflicts first. False: it could
// not be kept, so it is not written over.
bool Board::takeOther(const QString &file, QSet<int> *parts)
{
    const QString full = m_project->folderPath() + QLatin1Char('/') + file;
    if (!QFileInfo::exists(full))
        return true;
    Part part;
    if (!partOf(file.section(QLatin1Char('/'), 1, 1), &part))
        return true;
    const auto keep = [&] { return !syncsafe::keepCopy(full, m_project->settingsDir(), QFileInfo(file).completeBaseName()).isEmpty(); };
    QJsonObject there;
    if (!readJson(full, &there)) // (damaged, or not all of it has arrived)
        return keep();
    const QJsonObject base = m_known.value(file), mine = m_files.value(file);
    if (there == base || there == mine)
        return true;
    bool clash = false;
    const QJsonObject both = joined(base, there, mine, &clash);
    if (clash && !keep())
        return false;
    m_known.insert(file, there);
    if (both != mine) {
        apply(file, isHollow(both) ? QJsonObject() : both);
        parts->insert(int(part));
    }
    return true;
}

void Board::forget(const QString &document)
{
    for (const QString &file : filesOf(document)) {
        if (!m_files.contains(file))
            continue;
        apply(file, QJsonObject());
        m_known.remove(file);
        m_sent.remove(file);
        m_dirty.remove(file);
    }
    if (m_project && m_dirty.isEmpty())
        m_project->setUnsavedExtra(QStringLiteral("story"), QString(), false);
}

bool Board::writeInto(const QString &folder, QString *error) const
{
    bool ok = true;
    for (const QString &file : m_dirty) {
        const QJsonObject o = m_files.value(file);
        const QString target = folder + QLatin1Char('/') + file;
        QString why;
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (o.isEmpty() ? !QFileInfo::exists(target) || safesave::removeFile(target) : safesave::writeFile(target, QJsonDocument(o).toJson(QJsonDocument::Compact), &why))
            continue;
        ok = false;
        if (error && error->isEmpty())
            *error = S::tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(target), why);
    }
    return ok;
}

void Board::forgetUnsaved()
{
    m_write.stop();
    m_dirty.clear();
    if (m_project)
        m_project->setUnsavedExtra(QStringLiteral("story"), QString(), false);
}

int Board::writeUnsaved(const QString &dir, CopyTally *tally) const
{
    int n = 0;
    for (const QString &file : m_dirty) {
        const QJsonObject o = m_files.value(file);
        if (o.isEmpty())
            continue;
        const QString target = QDir(dir).filePath(file);
        QDir().mkpath(QFileInfo(target).absolutePath());
        QString why;
        const bool ok = safesave::writeFile(target, QJsonDocument(o).toJson(), &why);
        if (tally)
            tally->add(file, ok, why);
        n += ok ? 1 : 0;
    }
    return n;
}

// ---- who appears where

Mark Board::mark(const QString &scene, const QString &object) const
{
    need(Part::Appears);
    const auto it = m_marks.constFind(scene);
    return it == m_marks.constEnd() ? Mark::None : it->value(object, Mark::None);
}

void Board::setMark(const QString &scene, const QString &object, Mark mark)
{
    need(Part::Appears);
    change(S::tr("Who Is in the Scene"), {changeOf(sceneFile(Part::Appears, scene), [&](QJsonObject &o) {
               QJsonObject marks = o.value(QStringLiteral("marks")).toObject();
               setOrDrop(marks, object, markKey(mark), mark == Mark::None);
               o.insert(QStringLiteral("scene"), scene);
               setOrDrop(o, QStringLiteral("marks"), marks, marks.isEmpty());
           })});
}

NameRules Board::rules(const QString &object) const
{
    need(Part::Appears);
    return m_rules.value(object);
}

void Board::setRules(const QString &object, const NameRules &rules)
{
    need(Part::Appears);
    change(S::tr("Names to Look For"), {changeOf(namesFile(object), [&](QJsonObject &o) {
               o.insert(QStringLiteral("object"), object);
               setOrDrop(o, QStringLiteral("off"), QJsonArray::fromStringList(rules.off), rules.off.isEmpty());
               setOrDrop(o, QStringLiteral("more"), QJsonArray::fromStringList(rules.more), rules.more.isEmpty());
               setOrDrop(o, QStringLiteral("hidden"), true, !rules.hidden);
               setOrDrop(o, QStringLiteral("exact"), true, !rules.exact);
           })});
}

// ---- the plot grid

void Board::sortLines() const
{
    if (m_sortedValid)
        return;
    m_sortedValid = true;
    m_sorted = m_lines.values();
    QSet<QString> lost;
    for (const auto &notes : m_notes)
        for (auto it = notes.begin(); it != notes.end(); ++it)
            if (!m_lines.contains(it.key()))
                lost.insert(it.key());
    for (const QString &id : std::as_const(lost)) {
        PlotLine l;
        l.id = id;
        l.name = S::tr("(Plot line without a name)");
        l.order = 1e12;
        l.lost = true;
        m_sorted << l;
    }
    std::sort(m_sorted.begin(), m_sorted.end(), [](const PlotLine &a, const PlotLine &b) { return a.order != b.order ? a.order < b.order : a.id < b.id; });
}

QList<PlotLine> Board::lines() const
{
    need(Part::Plot);
    sortLines();
    return m_sorted;
}

const PlotLine *Board::line(const QString &id) const
{
    need(Part::Plot);
    sortLines();
    for (const PlotLine &l : std::as_const(m_sorted))
        if (l.id == id)
            return &l;
    return nullptr;
}

QColor Board::nextColor() const
{
    static const char *const colors[] = {"#3f8fd2", "#c0577f", "#d08a2a", "#4ea72e", "#7d6bd1", "#2a9d8f", "#c94f3d", "#8a7a5c"};
    int best = 0, least = INT_MAX;
    const QList<PlotLine> all = lines();
    for (int i = 0; i < 8; ++i) {
        const QColor c{QLatin1String(colors[i])};
        const int n = int(std::count_if(all.begin(), all.end(), [&](const PlotLine &l) { return l.color == c; }));
        if (n < least) {
            least = n;
            best = i;
        }
    }
    return QColor(QLatin1String(colors[best]));
}

static void writeLine(QJsonObject &o, const PlotLine &l)
{
    o.insert(QStringLiteral("format"), 1);
    o.insert(QStringLiteral("line"), l.id);
    o.insert(QStringLiteral("name"), l.name);
    o.insert(QStringLiteral("color"), l.color.isValid() ? l.color.name() : QString());
    setOrDrop(o, QStringLiteral("about"), l.about, l.about.isEmpty());
    o.insert(QStringLiteral("order"), l.order);
}

QString Board::addLine(const QString &name, const QColor &color)
{
    const QList<PlotLine> all = lines();
    PlotLine l;
    l.id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(13); // (two devices never make the same one)
    l.name = name.trimmed().isEmpty() ? S::tr("New Plot Line") : name.trimmed();
    l.color = color.isValid() ? color : nextColor();
    for (const PlotLine &x : all)
        if (!x.lost)
            l.order = qMax(l.order, x.order + 1);
    change(S::tr("New Plot Line"), {changeOf(lineFile(l.id), [&](QJsonObject &o) { writeLine(o, l); })});
    return l.id;
}

void Board::setLine(const PlotLine &line)
{
    need(Part::Plot);
    PlotLine l = line;
    if (l.order >= 1e12) { // (a line of which only notes were left gets its name again)
        l.order = 0;
        for (const PlotLine &x : lines())
            if (!x.lost)
                l.order = qMax(l.order, x.order + 1);
    }
    change(S::tr("Plot Line"), {changeOf(lineFile(l.id), [&](QJsonObject &o) { writeLine(o, l); })});
}

void Board::moveLine(const QString &id, int to)
{
    QList<PlotLine> all = lines();
    const auto it = std::find_if(all.begin(), all.end(), [&](const PlotLine &l) { return l.id == id; });
    if (it == all.end() || it->lost)
        return;
    PlotLine l = *it;
    all.erase(it);
    all.erase(std::remove_if(all.begin(), all.end(), [](const PlotLine &x) { return x.lost; }), all.end());
    to = qBound(0, to, int(all.size()));
    if (all.isEmpty())
        return;
    // between its new neighbors: only this line's file changes
    l.order = to == 0 ? all.first().order - 1 : to == all.size() ? all.last().order + 1 : (all.at(to - 1).order + all.at(to).order) / 2;
    const bool tight = to > 0 && to < all.size() && !(all.at(to - 1).order < l.order && l.order < all.at(to).order);
    if (!tight) {
        change(S::tr("Move Plot Line"), {changeOf(lineFile(l.id), [&](QJsonObject &o) { writeLine(o, l); })});
        return;
    }
    // (two lines with the same number, made on two devices at the same time: numbered anew)
    all.insert(to, l);
    QList<Change> changes;
    for (int i = 0; i < all.size(); ++i) {
        PlotLine x = all.at(i);
        x.order = i + 1;
        changes << changeOf(lineFile(x.id), [&](QJsonObject &o) { writeLine(o, x); });
    }
    change(S::tr("Move Plot Line"), changes);
}

void Board::removeLine(const QString &id)
{
    need(Part::Plot);
    QList<Change> changes;
    if (m_files.contains(lineFile(id)))
        changes << Change{lineFile(id), m_files.value(lineFile(id)), {}};
    for (auto it = m_notes.constBegin(); it != m_notes.constEnd(); ++it)
        if (it->contains(id))
            changes << changeOf(sceneFile(Part::Plot, it.key()), [&](QJsonObject &o) {
                QJsonObject notes = o.value(QStringLiteral("notes")).toObject();
                notes.remove(id);
                setOrDrop(o, QStringLiteral("notes"), notes, notes.isEmpty());
            });
    change(S::tr("Delete Plot Line"), changes);
}

QString Board::note(const QString &scene, const QString &line) const
{
    need(Part::Plot);
    const auto it = m_notes.constFind(scene);
    return it == m_notes.constEnd() ? QString() : it->value(line);
}

int Board::notesOf(const QString &line) const
{
    need(Part::Plot);
    return int(std::count_if(m_notes.constBegin(), m_notes.constEnd(), [&](const QHash<QString, QString> &notes) { return notes.contains(line); }));
}

bool Board::hasNotes(const QString &scene) const
{
    need(Part::Plot);
    return m_notes.contains(scene);
}

void Board::setNote(const QString &scene, const QString &line, const QString &text)
{
    need(Part::Plot);
    const QString t = text.trimmed().left(kMaxNote);
    if (t == note(scene, line))
        return;
    change(S::tr("Plot Note"), {changeOf(sceneFile(Part::Plot, scene), [&](QJsonObject &o) {
               QJsonObject notes = o.value(QStringLiteral("notes")).toObject();
               setOrDrop(notes, line, t, t.isEmpty());
               o.insert(QStringLiteral("scene"), scene);
               setOrDrop(o, QStringLiteral("notes"), notes, notes.isEmpty());
           })});
}

// ---- the story timeline

SceneTime Board::time(const QString &scene) const
{
    need(Part::Time);
    return m_times.value(scene);
}

QStringList Board::timedScenes() const
{
    need(Part::Time);
    QStringList out;
    for (auto it = m_times.constBegin(); it != m_times.constEnd(); ++it)
        if (it->when.set)
            out << it.key();
    return out;
}

static void writeTime(QJsonObject &o, const QString &scene, const SceneTime &t)
{
    o.insert(QStringLiteral("scene"), scene);
    setOrDrop(o, QStringLiteral("when"), t.when.toJson(), !t.when.set);
    setOrDrop(o, QStringLiteral("lasts"), t.lasts, t.lasts <= 0);
    setOrDrop(o, QStringLiteral("unit"), unitKey(t.unit), t.lasts <= 0);
    setOrDrop(o, QStringLiteral("fine"), QJsonArray::fromStringList(t.fine), t.fine.isEmpty());
}

void Board::setTime(const QString &scene, const SceneTime &time)
{
    need(Part::Time);
    if (time == m_times.value(scene))
        return;
    change(S::tr("When It Happens"), {changeOf(sceneFile(Part::Time, scene), [&](QJsonObject &o) { writeTime(o, scene, time); })});
}

void Board::setCalendar(const Calendar &calendar, const QHash<QString, When> &dates)
{
    need(Part::Time);
    QList<Change> changes;
    changes << changeOf(calendarFile(), [&](QJsonObject &o) {
        const QJsonObject c = calendar.toJson();
        for (auto it = c.begin(); it != c.end(); ++it)
            o.insert(it.key(), it.value());
    });
    for (auto it = dates.constBegin(); it != dates.constEnd(); ++it) {
        SceneTime t = m_times.value(it.key());
        t.when = it.value();
        changes << changeOf(sceneFile(Part::Time, it.key()), [&](QJsonObject &o) { writeTime(o, it.key(), t); });
    }
    change(S::tr("Calendar"), changes);
}

// ---------------------------------------------------------------- the order of the story

QList<Placed> storyOrder(const QList<Row> &rows, const Board &board)
{
    const Calendar cal = board.calendar();
    const qint64 dayLength = cal.minutesOfDay();
    const qint64 week = cal.kind == Calendar::Own && cal.weekdays.size() > 1 ? cal.weekdays.size() : 7;
    QHash<QString, QPair<int, int>> spans; // of the parts of the day
    for (const DayPart &p : dayParts()) {
        int from = 0, to = 0;
        cal.partSpan(QLatin1String(p.key), &from, &to);
        spans.insert(QLatin1String(p.key), {from, to});
    }
    QList<Placed> out;
    qint64 lastDay = 0;
    int lastMinute = -1;
    for (const Row &r : rows) {
        if (r.number == 0)
            continue;
        const SceneTime t = board.time(r.id);
        if (!t.when.set)
            continue;
        Placed p;
        p.scene = r.id;
        p.number = r.number;
        p.day = cal.toDay(t.when);
        const qint64 lasts = t.lasts <= 0 ? 0
            : t.lasts * (t.unit == Unit::Minutes ? 1 : t.unit == Unit::Hours ? 60 : t.unit == Unit::Days ? dayLength : week * dayLength);
        const qint64 midnight = p.day * dayLength;
        if (t.when.minute >= 0) {
            p.minute = t.when.minute;
            p.exact = p.spans = true;
            p.from = midnight + p.minute;
            p.to = p.from + qMax<qint64>(1, lasts);
        } else if (const auto s = spans.constFind(t.when.part); s != spans.constEnd()) {
            p.minute = s->first;
            p.spans = true;
            p.from = midnight + s->first;
            p.to = lasts > 0 ? p.from + qMax<qint64>(s->second - s->first, lasts) : midnight + s->second;
        } else {
            // a scene without a time stands behind the scene before it in the book, when that is on the same day
            p.minute = !out.isEmpty() && lastDay == p.day ? lastMinute : -1;
            if (lasts >= dayLength) {
                p.exact = p.spans = true;
                p.from = midnight;
                p.to = midnight + lasts;
            }
        }
        lastDay = p.day;
        lastMinute = p.minute;
        out << p;
    }
    // The longest row of scenes that is told in the order of the story is the story's own course; the others look back or ahead.
    const auto less = [](const Placed &a, const Placed &b) { return a.day != b.day ? a.day < b.day : a.minute < b.minute; };
    QList<int> tails, before(out.size(), -1);
    for (int i = 0; i < out.size(); ++i) {
        const auto it = std::upper_bound(tails.begin(), tails.end(), i, [&](int x, int y) { return less(out.at(x), out.at(y)); });
        before[i] = it == tails.begin() ? -1 : *(it - 1);
        if (it == tails.end())
            tails << i;
        else
            *it = i;
    }
    QSet<int> course;
    for (int i = tails.isEmpty() ? -1 : tails.last(); i >= 0; i = before.at(i))
        course.insert(i);
    int last = -1;
    for (int i = 0; i < out.size(); ++i) {
        if (course.contains(i))
            last = i;
        else
            out[i].told = last >= 0 && less(out.at(i), out.at(last)) ? Told::Back : Told::Ahead;
    }
    std::stable_sort(out.begin(), out.end(), less);
    return out;
}

QList<Clash> clashes(const QList<Placed> &order, const Board &board, const std::function<QStringList(const QString &)> &who,
                     const std::function<QStringList(const QString &)> &where, const std::function<bool(const QString &, const QString &)> &near)
{
    QList<Placed> all;
    for (const Placed &p : order)
        if (p.spans)
            all << p;
    std::sort(all.begin(), all.end(), [](const Placed &a, const Placed &b) { return a.from != b.from ? a.from < b.from : a.number < b.number; });
    QHash<QString, QStringList> people, places;
    for (const Placed &p : std::as_const(all)) {
        people.insert(p.scene, who(p.scene));
        places.insert(p.scene, where(p.scene));
    }
    // Two scenes of the same "morning" that the book tells one after the other are one way through that morning, not two places at once: a part
    // of the day counts only when the book told something of another time in between.
    QList<Placed> book = order;
    std::sort(book.begin(), book.end(), [](const Placed &a, const Placed &b) { return a.number < b.number; });
    const auto apart = [&](const Placed &a, const Placed &b) {
        for (const Placed &x : std::as_const(book))
            if (x.number > a.number && x.number < b.number && (x.day != a.day || x.minute != a.minute))
                return true;
        return false;
    };
    QList<Clash> out;
    for (int i = 0; i < all.size(); ++i)
        for (int j = i + 1; j < all.size() && all.at(j).from < all.at(i).to && out.size() < 2000; ++j) {
            const Placed &a = all.at(i).number < all.at(j).number ? all.at(i) : all.at(j), &b = all.at(i).number < all.at(j).number ? all.at(j) : all.at(i);
            const QStringList pa = places.value(a.scene), pb = places.value(b.scene);
            bool same = false;
            for (const QString &x : pa)
                for (const QString &y : pb)
                    same = same || x == y || near(x, y);
            if (same)
                continue;
            const bool exact = a.exact && b.exact;
            if (!exact && (pa.isEmpty() || pb.isEmpty() || !apart(a, b)))
                continue;
            const QStringList inB = people.value(b.scene);
            for (const QString &object : people.value(a.scene))
                if (inB.contains(object)) {
                    Clash c;
                    c.object = object;
                    c.a = a.scene;
                    c.b = b.scene;
                    c.exact = exact;
                    c.placesA = pa;
                    c.placesB = pb;
                    c.fine = board.time(a.scene).fine.contains(b.scene + QLatin1Char(' ') + object)
                        || board.time(b.scene).fine.contains(a.scene + QLatin1Char(' ') + object);
                    out << c;
                }
        }
    return out;
}

} // namespace story
} // namespace qb
