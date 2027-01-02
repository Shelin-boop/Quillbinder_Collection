#include "core/collab/Reconcile.h"

#include "core/Series.h"
#include "core/StoryBoard.h"
#include "core/collab/PathClass.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDomDocument>
#include <QDomElement>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QUuid>

#include <algorithm>

namespace qb {
namespace collab {

// ---------------------------------------------------------------- the record of a conflict

namespace {

struct KindName {
    Conflict::Kind kind;
    const char *name;
};
constexpr KindName kKinds[] = {{Conflict::Text, "text"},       {Conflict::Notes, "notes"},   {Conflict::MindMap, "mindmap"},
                               {Conflict::File, "file"},       {Conflict::Fields, "fields"}, {Conflict::Section, "section"}};

QJsonObject sideJson(const Conflict::Side &s)
{
    return {{QStringLiteral("device"), s.device}, {QStringLiteral("name"), s.name}, {QStringLiteral("at"), double(s.at)}};
}

Conflict::Side sideOf(const QJsonValue &v)
{
    const QJsonObject o = v.toObject();
    Conflict::Side s;
    s.device = o.value(QStringLiteral("device")).toString().left(100);
    s.name = o.value(QStringLiteral("name")).toString().left(200);
    s.at = qint64(o.value(QStringLiteral("at")).toDouble());
    return s;
}

} // namespace

QByteArray Conflict::toFile() const
{
    QJsonObject o{{QStringLiteral("format"), 1},
                  {QStringLiteral("id"), id},
                  {QStringLiteral("key"), key},
                  {QStringLiteral("found"), double(found)},
                  {QStringLiteral("standing"), sideJson(standing)},
                  {QStringLiteral("other"), sideJson(other)}};
    for (const KindName &k : kKinds)
        if (k.kind == kind)
            o.insert(QStringLiteral("kind"), QLatin1String(k.name));
    if (!doc.isEmpty())
        o.insert(QStringLiteral("doc"), doc);
    if (!title.isEmpty())
        o.insert(QStringLiteral("title"), title);
    if (!path.isEmpty())
        o.insert(QStringLiteral("path"), path);
    if (kind == Fields || kind == Section) {
        o.insert(QStringLiteral("element"), element);
        o.insert(QStringLiteral("names"), QJsonArray::fromStringList(names));
    }
    return QJsonDocument(o).toJson();
}

bool Conflict::fromFile(const QByteArray &bytes, Conflict *out)
{
    const QJsonDocument d = QJsonDocument::fromJson(bytes);
    if (!d.isObject())
        return false;
    const QJsonObject o = d.object();
    Conflict c;
    const QString kindName = o.value(QStringLiteral("kind")).toString();
    bool known = false;
    for (const KindName &k : kKinds)
        if (kindName == QLatin1String(k.name)) {
            c.kind = k.kind;
            known = true;
        }
    c.id = o.value(QStringLiteral("id")).toString();
    c.key = o.value(QStringLiteral("key")).toString();
    if (!known || c.id.isEmpty() || c.key.isEmpty())
        return false;
    c.doc = o.value(QStringLiteral("doc")).toString();
    c.title = o.value(QStringLiteral("title")).toString();
    c.path = o.value(QStringLiteral("path")).toString();
    c.found = qint64(o.value(QStringLiteral("found")).toDouble());
    c.standing = sideOf(o.value(QStringLiteral("standing")));
    c.other = sideOf(o.value(QStringLiteral("other")));
    c.element = o.value(QStringLiteral("element")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("names")).toArray())
        c.names << v.toString();
    *out = c;
    return true;
}

// ---------------------------------------------------------------- putting two copies together

namespace {

using File = ReconcilePlan::File;
using Note = ReconcilePlan::Note;
using Read = ReconcileInput::Read;

QString sha256Of(const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()); }

// the item that a file belongs to, "" for a file of the project
QString itemOf(const PathInfo &i)
{
    switch (i.kind) {
    case PathKind::Text:
    case PathKind::Notes:
    case PathKind::MediaFile:
    case PathKind::DocPicture:
    case PathKind::MindMap:
    case PathKind::Snapshot: return i.id;
    default: return QString();
    }
}

QString titleIn(const QString &element)
{
    QDomDocument d;
    if (element.isEmpty() || !d.setContent(element))
        return QString();
    return d.documentElement().firstChildElement(QStringLiteral("Title")).text();
}

// the host's binder while the changes of this device go into it
class Tree
{
public:
    void put(const QString &id, const QString &parent, const QString &after)
    {
        take(id);
        QStringList &kids = m_kids[parent];
        const qsizetype at = after.isEmpty() ? -1 : kids.indexOf(after);
        kids.insert(after.isEmpty() || at < 0 ? 0 : at + 1, id);
        m_parent.insert(id, parent);
    }
    void append(const QString &id, const QString &parent)
    {
        m_kids[parent] << id;
        m_parent.insert(id, parent);
    }
    void take(const QString &id)
    {
        if (const auto it = m_parent.constFind(id); it != m_parent.constEnd()) {
            m_kids[*it].removeOne(id);
            m_parent.erase(it);
        }
    }
    bool has(const QString &id) const { return id.isEmpty() || m_parent.contains(id); }
    QString parentOf(const QString &id) const { return m_parent.value(id); }
    QStringList kidsOf(const QString &id) const { return m_kids.value(id); }
    bool isIn(QString id, const QString &top) const
    {
        for (; !id.isEmpty(); id = m_parent.value(id))
            if (id == top)
                return true;
        return false;
    }

private:
    QHash<QString, QString> m_parent; // "" = the top level
    QHash<QString, QStringList> m_kids;
};

class Work
{
public:
    explicit Work(const ReconcileInput &input) : in(input), a(input.host.index), b(input.here.index) {}
    ReconcilePlan run();

private:
    enum class Way { Host, Mine, Apart };
    // what goes to the host together
    struct Chunk {
        OpList ops;
        QList<File> files;
        QJsonObject versions;
        bool isEmpty() const { return ops.isEmpty() && files.isEmpty() && versions.isEmpty(); }
        qsizetype weight() const
        {
            qsizetype n = files.size() * 400;
            for (const Op &op : ops)
                n += 200 + op.element.size() * 2;
            for (auto it = versions.constBegin(); it != versions.constEnd(); ++it)
                n += 150 + it.key().size() + 40 * it.value().toObject().value(QStringLiteral("to")).toObject().value(QStringLiteral("v")).toObject().size();
            return n;
        }
    };

    VersionVector va(const QString &key) const { return in.host.versions.vector(key); }
    VersionVector vb(const QString &key) const { return in.here.versions.vector(key); }
    // (0.111.0, found by the random test: without it, a device in doubt asked the same questions again after each answer of the host, without end)
    bool putTogetherSince(const QString &key, const VersionSite &since) const { return va(key).at(since.name()) > since.tick; }
    bool changed(const QString &key) const
    {
        const auto it = in.changedHere.constFind(key);
        return it != in.changedHere.constEnd() && !putTogetherSince(key, *it);
    }
    bool doubted(const QString &key) const { return changed(key) || (in.inDoubt && !putTogetherSince(key, in.doubtSince)); }
    // nothing about this key can differ
    bool settled(const QString &key) const { return !doubted(key) && va(key) == vb(key); }
    Way way(const QString &key) const
    {
        switch (vb(key).comparedTo(va(key))) {
        case VersionVector::Order::Newer:
            // (0.111.0) the host's drive was put back, and it was written in there afterwards under numbers that this device knows for something else:
            // the older one by its number is the later one by the clock
            if (in.inDoubt && doubted(key) && in.host.versions.of(key).at > in.here.versions.of(key).at)
                return Way::Apart;
            // (what is typed there goes on from the older text. Its title and its place have versions of their own: only the texts get a question)
            return !in.yield.isEmpty() && key.startsWith(QLatin1String("f:")) && in.yield.contains(docOf(key)) ? Way::Apart : Way::Mine;
        case VersionVector::Order::Apart: return Way::Apart;
        default: return doubted(key) ? Way::Apart : Way::Host;
        }
    }
    static QString docOf(const QString &key)
    {
        return key.startsWith(QLatin1String("f:")) ? itemOf(classify(key.mid(2))) : key.startsWith(QLatin1String("s:")) ? QString() : key.mid(2);
    }
    // another device writes in this document now: nothing of it is sent
    bool waits(const QString &doc)
    {
        if (doc.isEmpty() || !in.held.contains(doc))
            return false;
        if (!plan.waiting.contains(doc))
            plan.waiting << doc;
        return true;
    }
    bool hostIsNewer(const QString &key) const { return vb(key).comparedTo(va(key)) == VersionVector::Order::Older; }
    qint64 tick()
    {
        if (!m_ticked && in.site)
            ++in.site->tick;
        m_ticked = true;
        return in.site ? in.site->tick : 1;
    }
    Conflict::Side side(const Version &v, bool here) const
    {
        Conflict::Side s;
        s.device = v.by.isEmpty() && here ? in.device : v.by;
        s.name = !s.device.isEmpty() && in.nameOf ? in.nameOf(s.device) : QString();
        s.at = v.at;
        return s;
    }
    // the version of what this device sends: its own where that is newer than the host's, else one that is newer than both
    Version mine(const QString &key)
    {
        const Version here = in.here.versions.of(key);
        return here.v.comparedTo(va(key)) == VersionVector::Order::Newer ? here : decided(key, here);
    }
    Version decided(const QString &key, const Version &writer)
    {
        Version v = writer;
        if (v.by.isEmpty())
            v.by = in.device;
        if (v.at <= 0)
            v.at = in.now;
        v.v = va(key);
        v.v.merge(vb(key));
        if (in.site)
            v.v.set(in.site->name(), tick());
        return v;
    }
    void give(Chunk &c, const QString &key, const Version &to)
    {
        c.versions.insert(key, QJsonObject{{QStringLiteral("from"), va(key).toJson()}, {QStringLiteral("to"), to.toJson()}});
    }
    // both sides have the same: only the versions are put together
    void settle(Chunk &c, const QString &key)
    {
        const Version here = in.here.versions.of(key), there = in.host.versions.of(key);
        if (there.v.holds(here.v))
            return;
        Version v = here.at >= there.at ? here : there;
        v.v = there.v;
        v.v.merge(here.v);
        give(c, key, v);
    }
    // what the host has stands, though this device has something of its own
    void hostStands(Chunk &c, const QString &key)
    {
        if (!va(key).holds(vb(key)))
            give(c, key, decided(key, in.host.versions.of(key)));
    }
    void note(Note::What what, const QString &id)
    {
        for (const Note &n : std::as_const(plan.notes))
            if (n.what == what && n.id == id)
                return;
        const QString there = a.item(id);
        plan.notes << Note{what, id, titleIn(there.isEmpty() ? b.item(id) : there)};
    }
    bool readHere(const QString &path, QByteArray *out)
    {
        if (in.here.read && in.here.read(path, out) == Read::Ok)
            return true;
        if (plan.error.isEmpty())
            plan.error = QStringLiteral("%1 cannot be read").arg(path);
        return false;
    }
    bool readThere(const QString &path, QByteArray *out)
    {
        const Read r = in.host.read ? in.host.read(path, out) : Read::Missing;
        if (r == Read::Missing && !plan.need.contains(path))
            plan.need << path;
        if (r == Read::Failed && plan.error.isEmpty())
            plan.error = QStringLiteral("%1 of the host cannot be read").arg(path);
        return r == Read::Ok;
    }
    void putMade(Chunk &c, const QString &path, const QByteArray &bytes)
    {
        const QString hash = sha256Of(bytes);
        plan.contents.insert(hash, bytes);
        c.files << File{File::Put, path, QString(), hash};
    }
    void add(Chunk &&c, bool content = true)
    {
        if (c.isEmpty())
            return;
        m_sends = m_sends || (content && !(c.ops.isEmpty() && c.files.isEmpty()));
        chunks << std::move(c);
    }
    Conflict &newConflict(Chunk &c, Conflict::Kind kind, const QString &key, const QString &doc, bool hereStands);
    void store(Chunk &c, const Conflict &conflict); // its record, into the request

    QStringList ownKeys(const QString &id, bool here) const;
    bool staysHere(const QString &id) const;
    void items();
    void fields();
    void sections();
    void oneFile(const QString &path);
    void files();
    void snapshotTitles(const QString &path, Chunk &c);
    bool fileOfBoth(const QString &path, Chunk &c, const std::function<QByteArray(const QByteArray &, const QByteArray &, const QByteArray &)> &merge);
    QString commonOf(const QString &key) const;
    bool inSeries(const QString &path, const QString &id);
    bool ownTitle(const QString &path);
    bool putParts(Chunk &c, Conflict::Kind kind, const QString &key, const QString &doc, const QString &there, const QString &here, QString *result);
    void deletions();
    void pack();

    const ReconcileInput &in;
    ReconcilePlan plan;
    const IndexParts a, b; // the host's project file and this device's
    Tree tree;
    QHash<QString, const ManifestEntry *> fa, fb;
    QHash<QString, QStringList> filesOfA, filesOfB; // an item's files: those that are there, and those that have a version
    QSet<QString> created, dead, textConflicts;
    QSet<QString> puts; // the paths that this device sends
    QHash<QString, QString> renamed; // a snapshot of this device under another name
    QList<Chunk> chunks;
    bool m_ticked = false, m_sends = false, m_hostNewer = false;
};

QStringList Work::ownKeys(const QString &id, bool here) const
{
    QStringList out{itemKey(id), placeKey(id)};
    for (const QString &p : (here ? filesOfB : filesOfA).value(id))
        out << fileKey(p);
    return out;
}

// an item that only this device has: new here, or changed here after what the host knew when it was deleted there
bool Work::staysHere(const QString &id) const
{
    const VersionVector gone = va(itemKey(id));
    if (in.inDoubt && doubted(itemKey(id)))
        return true;
    for (const QString &key : ownKeys(id, true)) {
        if (key == placeKey(id))
            continue;
        if (changed(key) || !gone.holds(vb(key)))
            return true;
    }
    return !b.isInTrash(id) && !gone.holds(vb(placeKey(id)));
}

Conflict &Work::newConflict(Chunk &, Conflict::Kind kind, const QString &key, const QString &doc, bool hereStands)
{
    Conflict c;
    c.id = in.newId ? in.newId() : QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.kind = kind;
    c.key = key;
    c.doc = doc;
    if (!doc.isEmpty())
        c.title = titleIn(a.has(doc) ? a.item(doc) : b.item(doc));
    c.found = in.now;
    const Conflict::Side here = side(in.here.versions.of(key), true), there = side(in.host.versions.of(key), false);
    c.standing = hereStands ? here : there;
    c.other = hereStands ? there : here;
    plan.conflicts << c;
    return plan.conflicts.last();
}

void Work::store(Chunk &c, const Conflict &conflict)
{
    const QString path = Conflict::recordPath(conflict.id);
    putMade(c, path, conflict.toFile());
    give(c, fileKey(path), decided(fileKey(path), Version()));
}

// ---------------------------------------------------------------- the binder

void Work::items()
{
    for (const QString &id : a.order())
        tree.append(id, a.parentOf(id));

    // the items that only this device has and that stay, each with the folders it is in
    const auto keepUp = [&](QString id) {
        for (; !id.isEmpty() && !a.has(id) && !created.contains(id); id = b.parentOf(id))
            created.insert(id);
    };
    const auto placeOfMine = [&](const QString &id) { // this device's place of an item that both have
        const QString key = placeKey(id);
        if (settled(key))
            return false;
        if (b.isInTrash(id) && !a.isInTrash(id) && !in.yield.isEmpty())
            for (const QString &one : QStringList(id) + a.below(id))
                if (in.yield.contains(one)) // (it is being written in there: no device puts it into the Trash)
                    return false;
        const Way w = way(key);
        return w == Way::Mine || (w == Way::Apart && a.isInTrash(id) && !b.isInTrash(id));
    };
    const QStringList orderB = b.order();
    for (const QString &id : orderB) {
        if (a.has(id) ? placeOfMine(id) : false)
            keepUp(b.parentOf(id));
        else if (!a.has(id) && staysHere(id))
            keepUp(id);
    }

    for (const QString &id : orderB) {
        const QString parent = b.parentOf(id);
        // the sibling it stands after: the nearest one before it that is in that folder there as well
        const auto after = [&]() {
            const QStringList kids = b.childrenOf(parent);
            for (qsizetype i = kids.indexOf(id) - 1; i >= 0; --i)
                if (tree.has(kids.at(i)) && tree.parentOf(kids.at(i)) == parent)
                    return kids.at(i);
            return QString();
        };
        if (!a.has(id)) {
            if (!created.contains(id))
                continue;
            Op op;
            op.kind = Op::ItemCreate;
            op.id = id;
            op.parent = parent;
            op.after = after();
            op.element = b.item(id);
            tree.put(id, parent, op.after);
            Chunk c;
            c.ops << op;
            give(c, itemKey(id), mine(itemKey(id)));
            give(c, placeKey(id), mine(placeKey(id)));
            QList<Chunk> more;
            for (const QString &p : filesOfB.value(id)) {
                if (!fb.contains(p))
                    continue;
                const PathKind kind = classify(p).kind;
                const bool with = kind == PathKind::Text || kind == PathKind::Notes || kind == PathKind::MindMap;
                Chunk one;
                Chunk &to = with ? c : one;
                to.files << File{File::Put, p, p, QString()};
                give(to, fileKey(p), mine(fileKey(p)));
                puts.insert(p);
                if (!with)
                    more << one;
            }
            add(std::move(c));
            for (Chunk &m : more)
                add(std::move(m));
            if (!va(itemKey(id)).isEmpty())
                note(Note::Kept, id);
            continue;
        }
        const QString key = placeKey(id);
        if (settled(key))
            continue;
        const Way w = way(key);
        if (w == Way::Host) {
            m_hostNewer = m_hostNewer || hostIsNewer(key);
            continue;
        }
        if (b.isInTrash(id) && !a.isInTrash(id) && !in.held.isEmpty()) {
            const QStringList with = QStringList(id) + a.below(id);
            if (std::count_if(with.begin(), with.end(), [this](const QString &one) { return waits(one); }) > 0)
                continue;
        }
        Chunk c;
        const QString previous = after();
        bool same = tree.parentOf(id) == parent;
        if (same) { // (what stands between them there is not in this folder here)
            const QStringList here = b.childrenOf(parent), there = tree.kidsOf(parent);
            const QSet<QString> known(here.begin(), here.end());
            QString before;
            for (qsizetype i = there.indexOf(id) - 1; i >= 0 && before.isEmpty(); --i)
                if (known.contains(there.at(i)))
                    before = there.at(i);
            same = before == previous;
        }
        if (same) {
            settle(c, key);
        } else if (!placeOfMine(id) || !tree.has(parent) || tree.isIn(parent, id)) {
            // moved to two places, or into something that is in it there: the host's place stands
            if (tree.parentOf(id) != parent)
                note(Note::PlaceOfHost, id);
            hostStands(c, key);
        } else {
            Op op;
            op.id = id;
            op.parent = parent;
            op.after = previous;
            op.kind = b.isTrash(parent) && !a.isInTrash(id) ? Op::ItemTrash : Op::ItemMove;
            tree.put(id, parent, previous);
            c.ops << op;
            give(c, key, mine(key));
        }
        add(std::move(c));
    }
}

// what both sides were made from, as far as it was written down ("": not known)
QString Work::commonOf(const QString &key) const
{
    if (in.earlier)
        for (const auto &[v, element] : in.earlier(key))
            if (va(key).holds(v) && vb(key).holds(v))
                return element;
    return QString();
}

// two versions of an element, both made from an earlier one: false when there is nothing to say (the host's stands and is all)
bool Work::putParts(Chunk &c, Conflict::Kind kind, const QString &key, const QString &doc, const QString &there, const QString &here, QString *result)
{
    if (there.isEmpty() || here.isEmpty()) { // removed on one side, changed on the other
        *result = there.isEmpty() ? here : there;
        return true;
    }
    const QString base = commonOf(key);
    const bool hereStands = !doc.isEmpty() && in.writing.contains(doc) && !in.yield.contains(doc);
    QStringList names;
    QString standing, other;
    if (!mergeParts(base, here, there, &standing, hereStands ? Prefer::Mine : Prefer::Theirs, &names)
        || !mergeParts(base, here, there, &other, hereStands ? Prefer::Theirs : Prefer::Mine)) {
        standing = hereStands ? here : there;
        other = hereStands ? there : here;
    }
    *result = standing;
    if (standing != other) {
        Conflict &conflict = newConflict(c, kind, key, doc, hereStands);
        conflict.element = other;
        conflict.names = names;
        store(c, conflict);
    }
    return true;
}

void Work::fields()
{
    for (const QString &id : b.order()) {
        const QString key = itemKey(id);
        if (!a.has(id) || settled(key))
            continue;
        const QString there = a.item(id), here = b.item(id);
        const Way w = way(key);
        Chunk c;
        if (there == here) {
            settle(c, key);
        } else if (w == Way::Host) {
            m_hostNewer = m_hostNewer || hostIsNewer(key);
        } else if (waits(id)) {
            continue;
        } else {
            QString result = here;
            if (w == Way::Apart)
                putParts(c, Conflict::Fields, key, id, there, here, &result);
            if (result != there) {
                Op op;
                op.kind = Op::ItemFields;
                op.id = id;
                op.element = result;
                c.ops << op;
            }
            give(c, key, w == Way::Mine ? mine(key) : decided(key, in.here.versions.of(key)));
        }
        add(std::move(c));
    }
}

void Work::sections()
{
    QStringList names = a.sections();
    for (const QString &n : b.sections())
        if (!names.contains(n))
            names << n;
    for (const QString &name : std::as_const(names)) {
        const QString key = sectionKey(name);
        if (settled(key))
            continue;
        const QString there = a.section(name), here = b.section(name);
        const Way w = way(key);
        Chunk c;
        if (there == here) {
            settle(c, key);
        } else if (w == Way::Host) {
            m_hostNewer = m_hostNewer || hostIsNewer(key);
        } else {
            QString result = here;
            if (w == Way::Apart)
                putParts(c, Conflict::Section, key, QString(), there, here, &result);
            if (result != there) {
                Op op;
                op.kind = Op::Section;
                op.name = name;
                op.element = result;
                c.ops << op;
            }
            give(c, key, w == Way::Mine ? mine(key) : decided(key, in.here.versions.of(key)));
        }
        add(std::move(c));
    }
}

// the items that this device deleted for good and that nobody changed since what it knew of them
void Work::deletions()
{
    const QStringList order = a.order();
    for (const QString &id : order) {
        if (b.has(id))
            continue;
        const VersionVector gone = vb(itemKey(id));
        if (gone.isEmpty()) { // new there (or deleted here before the project knew versions: it comes back)
            m_hostNewer = m_hostNewer || !va(itemKey(id)).isEmpty();
            if (changed(itemKey(id)))
                note(Note::Kept, id);
            continue;
        }
        bool all = !in.inDoubt;
        for (const QString &key : ownKeys(id, false))
            if (!(key == placeKey(id) && a.isInTrash(id)))
                all = all && gone.holds(va(key));
        if (all && !in.yield.contains(id) && !waits(id))
            dead.insert(id);
    }
    // a folder stays with what stays in it
    for (auto it = order.crbegin(); it != order.crend(); ++it)
        if (dead.contains(*it))
            for (const QString &kid : tree.kidsOf(*it))
                if (!dead.contains(kid)) {
                    dead.remove(*it);
                    break;
                }
    for (const QString &id : order)
        if (!b.has(id) && !dead.contains(id) && !vb(itemKey(id)).isEmpty() && !plan.waiting.contains(id)) {
            Chunk c;
            for (const QString &key : ownKeys(id, false))
                hostStands(c, key);
            if (!c.isEmpty() || !va(itemKey(id)).holds(vb(itemKey(id))))
                note(Note::Kept, id);
            add(std::move(c));
        }
}

// ---------------------------------------------------------------- the files

// the titles of a document's snapshots: those of both sides
void Work::snapshotTitles(const QString &path, Chunk &c)
{
    const QString key = fileKey(path);
    QByteArray here, there;
    if (!readHere(path, &here) || !readThere(path, &there))
        return;
    const QJsonDocument mineDoc = QJsonDocument::fromJson(here), theirsDoc = QJsonDocument::fromJson(there);
    QJsonObject all = theirsDoc.object();
    const QJsonObject own = mineDoc.object();
    const QString folder = path.left(path.lastIndexOf(QLatin1Char('/')) + 1);
    const bool later = in.here.versions.of(key).at > in.host.versions.of(key).at;
    for (auto it = own.constBegin(); it != own.constEnd(); ++it) {
        const QString file = renamed.value(folder + it.key(), folder + it.key());
        const QString name = file.mid(folder.size());
        if (!fa.contains(file) && !puts.contains(file))
            continue;
        if (!all.contains(name) || (later && file == folder + it.key()))
            all.insert(name, it.value());
    }
    if (all != theirsDoc.object())
        putMade(c, path, QJsonDocument(all).toJson());
    give(c, key, decided(key, in.here.versions.of(key)));
}

// 0.116.0: a file of the series or of the story's tables, changed on both sides: one that has everything of both. False: one of them is damaged,
// or the two do not fit together (a question as for any file)
bool Work::fileOfBoth(const QString &path, Chunk &c, const std::function<QByteArray(const QByteArray &, const QByteArray &, const QByteArray &)> &merge)
{
    QByteArray here, there;
    if (!readHere(path, &here) || !readThere(path, &there))
        return true; // (it is asked for, or the whole plan has an error)
    const QString key = fileKey(path);
    const QByteArray both = merge(there, here, commonOf(key).toUtf8());
    if (both.isEmpty())
        return false;
    if (both != there)
        putMade(c, path, both);
    give(c, key, decided(key, in.here.versions.of(key)));
    return true;
}

// ... and an object of the series, changed on both sides: whether the sheet of the series has all that it says here
bool Work::inSeries(const QString &path, const QString &id)
{
    const QString sheet = series::folderName() + QLatin1Char('/') + id + QStringLiteral(".json");
    QByteArray here, there, a, b;
    if (!fa.contains(sheet) || !fb.contains(sheet))
        return false;
    const bool ok = readHere(sheet, &here), okThere = readThere(sheet, &there), okA = readHere(path, &a), okB = readThere(path, &b);
    if (!ok || !okThere || !okA || !okB)
        return true; // (it is asked for, or the whole plan has an error)
    const Way w = way(fileKey(sheet));
    return series::holdsObject(w == Way::Host ? there : w == Way::Mine ? here : series::mergeFiles(there, here), b, a);
}

// Two snapshots of the same second with the same text are one file. They are still two snapshots when each side gave its
// own title (0.115.0): one file has one title, so the title of one of the two was gone.
bool Work::ownTitle(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    const QString list = path.left(slash + 1) + QLatin1String("index.json"), name = path.mid(slash + 1);
    if (way(fileKey(list)) != Way::Apart)
        return false;
    QByteArray here, there;
    if (!readHere(list, &here) || !readThere(list, &there))
        return false;
    const QJsonValue mine = QJsonDocument::fromJson(here).object().value(name), theirs = QJsonDocument::fromJson(there).object().value(name);
    return !mine.isUndefined() && !theirs.isUndefined() && mine != theirs;
}

void Work::oneFile(const QString &path)
{
    const PathInfo info = classify(path);
    if (!info.capturable() || info.kind == PathKind::Index || info.kind == PathKind::Marker)
        return;
    const QString doc = itemOf(info), key = fileKey(path);
    if (dead.contains(doc) || created.contains(doc)) // (goes with its item, was sent with its item)
        return;
    if (settled(key))
        return;
    if (!doc.isEmpty() && !tree.has(doc) && va(itemKey(doc)).holds(vb(key)) && !changed(key)) // (deleted there with this file in it)
        return;
    const ManifestEntry *there = fa.value(path), *here = fb.value(path);
    if (!there && !here)
        return;
    const Way w = way(key);
    bool same = there && here && there->sha256 == here->sha256;
    if (!same && there && here && in.encrypted && w == Way::Apart) {
        QByteArray x, y;
        const bool ok = readHere(path, &x), okThere = readThere(path, &y);
        if (!ok || !okThere)
            return;
        same = x == y;
    }
    if (same && w == Way::Apart && info.kind == PathKind::Snapshot && !path.endsWith(QLatin1String("/index.json")) && ownTitle(path))
        same = false;
    Chunk c;
    const auto put = [&](const Version &v) {
        c.files << File{File::Put, path, path, QString()};
        puts.insert(path);
        give(c, key, v);
    };
    if (same) {
        settle(c, key);
        add(std::move(c));
        return;
    }
    if (w != Way::Host && waits(doc))
        return;
    // (both versions of a text keep their pictures)
    const bool keepPicture = info.kind == PathKind::DocPicture && textConflicts.contains(doc);
    if (w == Way::Host) {
        m_hostNewer = m_hostNewer || hostIsNewer(key);
        if (!there && keepPicture)
            put(decided(key, in.here.versions.of(key)));
    } else if (!there) {
        put(mine(key));
    } else if (!here) {
        if (w == Way::Mine && !keepPicture) {
            c.files << File{File::Remove, path, QString(), QString()};
            give(c, key, mine(key));
        } else {
            hostStands(c, key);
        }
    } else if (w == Way::Mine) {
        put(mine(key));
    } else if (info.kind == PathKind::Snapshot && path.endsWith(QLatin1String("/index.json"))) {
        snapshotTitles(path, c);
    } else if (story::isPart(path) && fileOfBoth(path, c, &story::mergeFiles)) {
        // (who appears where, the plot grid, the timeline: both notes of a cell, and what each side alone has)
    } else if (series::isPart(path) && fileOfBoth(path, c, [](const QByteArray &there, const QByteArray &here, const QByteArray &) { return series::mergeFiles(there, here); })) {
        // (0.116.0: every value in it knows where it comes from, so the two files become one; two versions of a value are a question of the
        // series, beside the field)
    } else if (info.kind == PathKind::Object && inSeries(path, info.id)) {
        give(c, key, decided(key, in.host.versions.of(key))); // (the host's stands; what this one says is in the sheet of the series)
    } else if (info.kind == PathKind::Snapshot) { // two snapshots of the same second (0.115.0: also with the same text)
        const qsizetype slash = path.lastIndexOf(QLatin1Char('/')), dot = path.lastIndexOf(QLatin1Char('.'));
        const QString stem = path.mid(slash + 1, dot - slash - 1);
        QDateTime t = QDateTime::fromString(stem, QStringLiteral("yyyyMMdd-HHmmss"));
        QString other;
        for (int i = 2; other.isEmpty() || fa.contains(other) || fb.contains(other) || puts.contains(other); ++i) {
            t = t.isValid() ? t.addSecs(1) : t;
            other = path.left(slash + 1) + (t.isValid() ? t.toString(QStringLiteral("yyyyMMdd-HHmmss")) : stem + QLatin1Char('-') + QString::number(i))
                + path.mid(dot);
        }
        renamed.insert(path, other);
        puts.insert(other);
        c.files << File{File::Put, other, path, QString()};
        give(c, fileKey(other), decided(fileKey(other), in.here.versions.of(key)));
        hostStands(c, key);
        if (va(key).holds(vb(key)))
            give(c, key, decided(key, in.host.versions.of(key)));
    } else {
        const Conflict::Kind kind = info.kind == PathKind::Text ? Conflict::Text
            : info.kind == PathKind::Notes                      ? Conflict::Notes
            : info.kind == PathKind::MindMap                    ? Conflict::MindMap
                                                                : Conflict::File;
        const bool hereStands = !doc.isEmpty() && in.writing.contains(doc) && !in.yield.contains(doc);
        QByteArray theirs;
        if (hereStands && !readThere(path, &theirs))
            return;
        Conflict &conflict = newConflict(c, kind, key, doc, hereStands);
        conflict.path = path;
        const QString kept = Conflict::contentPath(conflict.id);
        if (hereStands) {
            putMade(c, kept, theirs);
            c.files << File{File::Put, path, path, QString()};
        } else {
            c.files << File{File::Put, kept, path, QString()};
        }
        give(c, fileKey(kept), decided(fileKey(kept), Version()));
        store(c, conflict);
        give(c, key, decided(key, hereStands ? in.here.versions.of(key) : in.host.versions.of(key)));
        if (kind == Conflict::Text)
            textConflicts.insert(doc);
    }
    if ((info.kind == PathKind::Text || info.kind == PathKind::Notes) && !c.files.isEmpty() && a.isInTrash(doc) && !b.isInTrash(doc))
        note(Note::InTrash, doc);
    add(std::move(c));
}

void Work::files()
{
    // the texts first (their pictures go by them), a document's list of snapshots after the snapshots
    QMap<QString, QString> sorted;
    for (const auto *side : {&fa, &fb})
        for (auto it = side->constBegin(); it != side->constEnd(); ++it) {
            const PathKind kind = classify(it.key()).kind;
            const char *when = kind == PathKind::Text ? "1" : kind == PathKind::Snapshot && it.key().endsWith(QLatin1String("/index.json")) ? "3" : "2";
            sorted.insert(QLatin1String(when) + it.key(), it.key());
        }
    for (const QString &path : std::as_const(sorted))
        oneFile(path);
}

// ---------------------------------------------------------------- the requests

void Work::pack()
{
    // Each part is right by itself, so the split between two requests may be anywhere (the host takes 512 KB at most in one)
    constexpr qsizetype kMost = 150 * 1024;
    qsizetype weight = 0;
    for (const Chunk &c : std::as_const(chunks)) {
        const qsizetype w = c.weight();
        if (plan.requests.isEmpty() || (weight > 0 && weight + w > kMost)) {
            plan.requests << ReconcilePlan::Request();
            weight = 0;
        }
        ReconcilePlan::Request &r = plan.requests.last();
        r.ops << c.ops;
        r.files << c.files;
        for (auto it = c.versions.constBegin(); it != c.versions.constEnd(); ++it)
            r.versions.insert(it.key(), it.value());
        weight += w;
    }
}

ReconcilePlan Work::run()
{
    if (!a.isValid() || !b.isValid()) {
        plan.error = a.isValid() ? QStringLiteral("the project file of this device cannot be read") : QStringLiteral("the project file of the host cannot be read");
        return plan;
    }
    const auto index = [](const ReconcileInput::Side &s, QHash<QString, const ManifestEntry *> *files, QHash<QString, QStringList> *ofItem) {
        for (const ManifestEntry &e : s.files.entries) {
            files->insert(e.path, &e);
            if (const QString id = itemOf(classify(e.path)); !id.isEmpty())
                (*ofItem)[id] << e.path;
        }
        for (const QString &key : s.versions.keys())
            if (key.startsWith(QLatin1String("f:")) && !files->contains(key.mid(2)))
                if (const QString id = itemOf(classify(key.mid(2))); !id.isEmpty())
                    (*ofItem)[id] << key.mid(2);
        for (QStringList &l : *ofItem)
            l.sort();
    };
    index(in.host, &fa, &filesOfA);
    index(in.here, &fb, &filesOfB);

    items();
    fields();
    deletions();
    sections();
    files();
    // the deletions at the end, the innermost first
    const QStringList order = a.order();
    for (auto it = order.crbegin(); it != order.crend(); ++it) {
        if (!dead.contains(*it))
            continue;
        Chunk c;
        Op op;
        op.kind = Op::ItemDelete;
        op.id = *it;
        c.ops << op;
        Version gone = in.here.versions.of(itemKey(*it));
        for (const QString &key : ownKeys(*it, false) + ownKeys(*it, true)) { // (also the files that the host never had)
            Version v = gone;
            v.v.merge(va(key));
            // (0.111.0) a drive was put back, and a number was given twice: what goes has to get another version than it has, or the host refuses all of it
            if (v.v == va(key) && in.site && (!key.startsWith(QLatin1String("f:")) || fa.contains(key.mid(2))))
                v.v.set(in.site->name(), tick());
            if (v.v != va(key))
                give(c, key, v);
        }
        add(std::move(c));
    }
    if (!plan.need.isEmpty() || !plan.error.isEmpty()) {
        ReconcilePlan only;
        only.need = plan.need;
        only.error = plan.error;
        return only;
    }
    pack();
    plan.waiting.removeDuplicates();
    plan.bothChanged = m_sends && m_hostNewer;
    return plan;
}

} // namespace

ReconcilePlan reconcile(const ReconcileInput &in)
{
    return Work(in).run();
}

} // namespace collab
} // namespace qb
