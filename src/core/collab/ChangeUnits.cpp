#include "core/collab/ChangeUnits.h"

#include "core/collab/IndexDiff.h"
#include "core/collab/PathClass.h"
#include "core/crypto/Vault.h"

#include <QSet>

namespace qb {
namespace collab {

namespace {
struct Items {
    QStringList resources;
    QList<Op> ops;
    QList<proto::FileOp> files;
};

QString find(QHash<QString, QString> &parent, const QString &x)
{
    QString r = x;
    while (parent.value(r, r) != r)
        r = parent.value(r);
    // path compression
    QString c = x;
    while (parent.value(c, c) != c) {
        const QString n = parent.value(c);
        parent[c] = r;
        c = n;
    }
    return r;
}
} // namespace

bool changeFromSet(const ChangeSet &set, const QByteArray &base, WindowChange *out, QStringList *skipped, QString *error)
{
    bool ok = true;
    for (const FileChange &c : set.files) {
        const PathInfo info = c.info;
        if (info.kind == PathKind::Index) {
            if (c.kind != FileChange::Put) {
                *skipped << c.path;
                continue;
            }
            QString err;
            const OpList ops = diffIndex(base, c.data, &err);
            if (!err.isEmpty()) { // (the files of the set go all the same)
                *error = err;
                ok = false;
                continue;
            }
            out->ops << ops;
            out->index = c.data;
            continue;
        }
        if (!info.capturable() || info.hostOnly()) {
            *skipped << c.path;
            continue;
        }
        proto::FileOp f;
        f.path = c.path;
        f.kind = c.kind == FileChange::Put ? proto::FileOp::Put : c.kind == FileChange::Remove ? proto::FileOp::Remove : proto::FileOp::RemoveTree;
        bool refused = false;
        proto::resourcesOfFile(f, &refused);
        if (refused) {
            *skipped << c.path;
            continue;
        }
        if (c.kind == FileChange::Put) {
            f.hash = QString::fromLatin1(c.sha256);
            f.size = c.data.size();
            out->blobs.insert(f.hash, c.data);
        }
        out->files << f;
    }
    return ok;
}

void WindowChange::append(const WindowChange &later)
{
    for (const Op &op : later.ops) {
        if (op.kind == Op::ItemFields || op.kind == Op::Section)
            ops.removeIf([&](const Op &o) { return o.kind == op.kind && o.id == op.id && o.name == op.name; });
        ops << op;
    }
    for (const proto::FileOp &f : later.files) {
        files.removeIf([&](const proto::FileOp &o) {
            return o.path == f.path || (f.kind == proto::FileOp::RemoveTree && o.path.startsWith(f.path + QLatin1Char('/')));
        });
        files << f;
    }
    blobs.insert(later.blobs);
    QSet<QString> used;
    for (const proto::FileOp &f : std::as_const(files))
        if (f.kind == proto::FileOp::Put)
            used.insert(f.hash);
    blobs.removeIf([&](const std::pair<const QString &, QByteArray &> &b) { return !used.contains(b.first); });
    if (!later.index.isEmpty())
        index = later.index;
    inside.insert(later.inside);
}

void divideDeletions(WindowChange *c, const QByteArray &before, const QByteArray &after, int most)
{
    if (std::none_of(c->ops.begin(), c->ops.end(), [](const Op &op) { return op.kind == Op::ItemDelete; }))
        return;
    const IndexParts old(before), now(after);
    QSet<QString> named;
    for (const proto::FileOp &f : std::as_const(c->files))
        named.insert(f.path);
    OpList ops;
    for (const Op &op : std::as_const(c->ops)) {
        if (op.kind != Op::ItemDelete) {
            ops << op;
            continue;
        }
        QStringList gone = old.below(op.id); // (an item stands before those in it)
        gone.removeIf([&](const QString &id) { return now.has(id); }); // (it was moved out of the folder first)
        // every item in it that this window knows is named: the host refuses the deletion when there is another one now, or when one
        // was changed meanwhile
        for (const QString &id : std::as_const(gone)) {
            proto::FileOp f;
            f.kind = proto::FileOp::RemoveTree;
            f.path = QStringLiteral("content/") + id;
            if (!named.contains(f.path)) {
                named.insert(f.path);
                c->files << f;
            }
        }
        for (qsizetype end = gone.size(); end > 0; end -= most) {
            const qsizetype start = qMax<qsizetype>(0, end - most);
            for (qsizetype i = start; i < end;) { // (the items of this part that no other one of it holds)
                Op part = op;
                part.id = gone.at(i);
                const QStringList in = old.below(part.id);
                const QSet<QString> held(in.begin(), in.end());
                QStringList with;
                for (; i < end && held.contains(gone.at(i)); ++i)
                    with << gone.at(i);
                c->inside.insert(part.id, with);
                ops << part;
            }
        }
    }
    c->ops = ops;
}

QList<WindowChange> dividedChange(const WindowChange &c, int mostResources, qint64 mostBytes)
{
    struct Piece {
        OpList ops;
        QList<proto::FileOp> files;
        int resources = 0;
        qint64 bytes = 0;
    };
    QList<Piece> pieces;
    QHash<QString, int> pieceOf; // the item -> the first operation on it
    auto add = [](Piece &p, const QJsonObject &o, int resources) {
        // (every resource is named with its revision, too, and a deleted item stands for three of them)
        const qint64 n = QJsonDocument(o).toJson(QJsonDocument::Compact).size() + 60 * resources;
        p.resources += resources;
        p.bytes += n;
    };
    for (const Op &op : c.ops) {
        Piece p;
        p.ops << op;
        add(p, proto::toJson(op), 1);
        for (const QString &id : op.kind == Op::ItemDelete ? c.inside.value(op.id, {op.id}) : op.id.isEmpty() ? QStringList() : QStringList{op.id})
            if (!pieceOf.contains(id))
                pieceOf.insert(id, int(pieces.size()));
        pieces << p;
    }
    for (const proto::FileOp &f : c.files) {
        const bool tree = f.kind == proto::FileOp::RemoveTree;
        const QString id = tree ? classifyTree(f.path).id : classify(f.path).id;
        int at = id.isEmpty() ? -1 : pieceOf.value(id, -1);
        if (at < 0) {
            at = int(pieces.size());
            pieces << Piece();
            if (!id.isEmpty())
                pieceOf.insert(id, at);
        }
        Piece &p = pieces[at];
        p.files << f;
        add(p, proto::toJson(f), tree ? 3 : 1);
    }
    QList<WindowChange> out;
    int resources = 0;
    qint64 bytes = 0;
    for (const Piece &p : std::as_const(pieces)) {
        if (out.isEmpty() || resources + p.resources > mostResources || bytes + p.bytes > mostBytes) {
            out << WindowChange();
            resources = 0;
            bytes = 0;
        }
        resources += p.resources;
        bytes += p.bytes;
        WindowChange &x = out.last();
        x.ops << p.ops;
        x.files << p.files;
        for (const Op &op : p.ops)
            if (c.inside.contains(op.id))
                x.inside.insert(op.id, c.inside.value(op.id));
        for (const proto::FileOp &f : p.files)
            if (f.kind == proto::FileOp::Put)
                x.blobs.insert(f.hash, c.blobs.value(f.hash));
    }
    if (out.size() <= 1)
        return {c};
    out.last().index = c.index;
    return out;
}

QList<proto::Unit> unitsOf(const WindowChange &h)
{
    QList<proto::Unit> units;
    QList<Items> items;
    for (const Op &op : h.ops) {
        Items it;
        it.resources = proto::resourcesOfOp(op);
        it.ops << op;
        items << it;
    }
    for (const proto::FileOp &f : h.files) {
        Items it;
        it.resources = proto::resourcesOfFile(f);
        it.files << f;
        items << it;
    }
    // resources joined by one operation or file are one unit
    QHash<QString, QString> parent;
    for (const Items &it : items)
        for (const QString &r : it.resources) {
            if (!parent.contains(r))
                parent.insert(r, r);
            if (r != it.resources.first())
                parent[find(parent, r)] = find(parent, it.resources.first());
        }
    QHash<QString, int> unitOf;
    for (const Items &it : items) {
        if (it.resources.isEmpty())
            continue;
        const QString root = find(parent, it.resources.first());
        int idx = unitOf.value(root, -1);
        if (idx < 0) {
            idx = int(units.size());
            unitOf.insert(root, idx);
            proto::Unit u;
            u.name = root;
            units << u;
        }
        proto::Unit &u = units[idx];
        u.ops << it.ops;
        u.files << it.files;
    }
    return units;
}

bool withoutRemovals(const QJsonArray &units, const QJsonArray &rejects, QJsonArray *rest, QStringList *items)
{
    WindowChange h;
    QHash<QString, qint64> bases;
    QSet<QString> removed, made;
    for (const QJsonValue &v : units) {
        proto::Unit u;
        if (!proto::fromJson(v.toObject(), &u))
            return false;
        h.ops << u.ops;
        h.files << u.files;
        bases.insert(u.bases);
        for (const Op &op : std::as_const(u.ops)) {
            if (op.kind == Op::ItemDelete || op.kind == Op::ItemTrash)
                removed.insert(op.id);
            else if (op.kind == Op::ItemCreate)
                made.insert(op.id);
        }
    }
    if (removed.isEmpty())
        return false;
    bool forThem = false, all = false;
    QSet<QString> kept; // (a host of 0.110.1 says which of them it is about: the others are deleted all the same)
    for (const QJsonValue &v : rejects) {
        const QJsonObject r = v.toObject();
        const QString code = r.value(QStringLiteral("code")).toString(), what = r.value(QStringLiteral("detail")).toString();
        if ((!what.startsWith(QLatin1String("doc:")) && !what.startsWith(QLatin1String("mindmap:")) && !what.startsWith(QLatin1String("snapshots:")))
            || (code != QLatin1String("LOCK_HELD") && code != QLatin1String("LOCK_STALE") && code != QLatin1String("BASE_MISMATCH")))
            continue;
        // (one of the items itself, or a document inside one; that is no part of the request then, or its files go with the item)
        const QString id = what.section(QLatin1Char(':'), 1);
        const bool elsewhere = std::any_of(h.ops.begin(), h.ops.end(), [&](const Op &op) { return op.id == id; })
                               || std::any_of(h.files.begin(), h.files.end(), [&](const proto::FileOp &f) {
                                      return f.kind != proto::FileOp::RemoveTree && proto::resourcesOfFile(f).contains(what);
                                  });
        if (!removed.contains(id) && (elsewhere || made.contains(id)))
            continue;
        forThem = true;
        const QString item = r.value(QStringLiteral("item")).toString();
        if (removed.contains(item))
            kept.insert(item);
        else
            all = true;
    }
    if (!forThem)
        return false;
    if (all)
        kept = removed;
    h.ops.removeIf([&](const Op &op) { return (op.kind == Op::ItemDelete || op.kind == Op::ItemTrash) && kept.contains(op.id); });
    if (kept.size() == removed.size()) // (else the host leaves out those of the items that stay)
        h.files.removeIf([](const proto::FileOp &f) { return f.kind == proto::FileOp::RemoveTree; });
    *rest = QJsonArray();
    for (proto::Unit u : unitsOf(h)) {
        QStringList l;
        auto alsoGone = [&](const QString &id) { l << QStringLiteral("mindmap:") + id << QStringLiteral("snapshots:") + id; };
        for (const Op &op : std::as_const(u.ops)) {
            l << proto::resourcesOfOp(op);
            if (op.kind == Op::ItemDelete)
                alsoGone(op.id);
        }
        for (const proto::FileOp &f : std::as_const(u.files)) {
            l << proto::resourcesOfFile(f);
            if (f.kind == proto::FileOp::RemoveTree)
                alsoGone(classifyTree(f.path).id);
        }
        for (const QString &r : std::as_const(l))
            if (bases.contains(r))
                u.bases.insert(r, bases.value(r));
        rest->append(proto::toJson(u));
    }
    *items = kept.values();
    return true;
}

UnitsResult unitsFromChanges(const ChangeSet &set, const QString &folder)
{
    UnitsResult out;
    QByteArray base;
    for (const FileChange &c : set.files)
        if (c.info.kind == PathKind::Index && c.kind == FileChange::Put && !vault::readFile(folder + QLatin1Char('/') + c.path, &base, &out.error)) {
            out.ok = false;
            return out;
        }
    WindowChange h;
    if (!changeFromSet(set, base, &h, &out.skipped, &out.error)) {
        out.ok = false;
        return out;
    }
    out.units = unitsOf(h);
    out.blobs = h.blobs;
    return out;
}

} // namespace collab
} // namespace qb
