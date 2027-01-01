#include "core/collab/TakeIn.h"

#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/Series.h"
#include "core/collab/Gate.h"
#include "core/collab/IndexDiff.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/proto/Messages.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QTextStream>
#include <functional>

namespace qb {
namespace collab {

namespace {

QMap<int, QDomElement> numbered(const QDomElement &section)
{
    QMap<int, QDomElement> m;
    for (QDomElement e = section.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
        if (e.hasAttribute(QStringLiteral("id")))
            m.insert(e.attribute(QStringLiteral("id")).toInt(), e);
    return m;
}

QString textOf(const QDomElement &e)
{
    QString out;
    QTextStream ts(&out);
    e.save(ts, -1);
    return out;
}

// Labels and statuses count up: two devices give a new one the same number. This window's gets a free one, also in the items that
// got it here.
bool renumber(Project *p, const IndexParts &known, const QString &name, const QString &base, const QString &theirs, QString *mine)
{
    int BinderItem::*field = name == QLatin1String("Labels") ? &BinderItem::label : name == QLatin1String("Statuses") ? &BinderItem::status : nullptr;
    if (!field)
        return false;
    const QString attribute = name == QLatin1String("Labels") ? QStringLiteral("label") : QStringLiteral("status");
    QDomDocument b, m, t;
    if ((!base.isEmpty() && !b.setContent(base)) || !m.setContent(*mine) || !t.setContent(theirs))
        return false;
    const QMap<int, QDomElement> ib = numbered(b.documentElement()), im = numbered(m.documentElement()), it = numbered(t.documentElement());
    int next = 0;
    for (const QMap<int, QDomElement> *l : {&ib, &im, &it})
        if (!l->isEmpty())
            next = qMax(next, l->lastKey());
    bool any = false;
    for (auto e = im.constBegin(); e != im.constEnd(); ++e) {
        if (ib.contains(e.key()) || !it.contains(e.key()) || textOf(e.value()) == textOf(it.value(e.key())))
            continue;
        QDomElement own = e.value();
        own.setAttribute(QStringLiteral("id"), ++next);
        any = true;
        p->root()->forEach([&](BinderItem *item) {
            if (item->*field != e.key())
                return;
            QDomDocument d;
            d.setContent(known.item(item->id));
            if (d.documentElement().attribute(attribute, QStringLiteral("-1")).toInt() != e.key())
                item->*field = next;
        });
    }
    if (any)
        *mine = textOf(m.documentElement());
    return any;
}

// A commit deletes a folder for good, and this window has something in it that was not there for the device that deleted it (moved or made
// there here, a moment ago): that goes back to where the others have it, and something new to where the folder was. (Before 0.111.0 it went
// with the folder, and the next save deleted it for everybody.)
bool rescue(Project *p, const QByteArray &knownIndex, const OpList &ops, int at)
{
    const BinderItem *folder = p->item(ops.at(at).id);
    if (!folder || folder->children.isEmpty())
        return false;
    QByteArray before = knownIndex;
    OpList there;
    if (at > 0)
        applyToIndex(&before, ops.mid(0, at), nullptr, &there);
    const IndexParts known(before);
    if (!known.isValid())
        return false;
    const QStringList l = known.below(folder->id);
    const QSet<QString> gone(l.begin(), l.end());
    QStringList out;
    const std::function<void(const BinderItem *)> look = [&](const BinderItem *in) {
        for (const BinderItem *i : in->children)
            if (gone.contains(i->id))
                look(i);
            else
                out << i->id;
    };
    look(folder);
    for (const QString &id : std::as_const(out)) {
        Op op;
        op.kind = Op::ItemMove;
        op.id = id;
        if (known.has(id)) {
            op.parent = known.parentOf(id);
            const QStringList beside = known.childrenOf(op.parent);
            for (qsizetype i = beside.indexOf(id) - 1; i >= 0 && op.after.isEmpty(); --i)
                if (const BinderItem *b = p->item(beside.at(i)); b && b->parent && b->parent->id == op.parent)
                    op.after = b->id;
        } else {
            op.parent = folder->parent && p->item(folder->parent->id) ? folder->parent->id : QString();
            op.after = folder->id;
        }
        if (!applyToProject(p, {op}) && p->draft()) {
            op.parent = p->draft()->id;
            op.after.clear();
            applyToProject(p, {op});
        }
    }
    return !out.isEmpty();
}

} // namespace

TakenIn takeIn(Project *p, ServiceClient *client, bool own, const QJsonArray &opsJson, const QStringList &paths, const TakeInHooks &hooks)
{
    TakenIn out;
    if (!p || !client)
        return out;
    WindowScope window;
    Capture &cap = client->follower()->capture();
    OpList ops;
    QHash<int, Op> together; // operations that also hold what this window changed in the same place
    QSet<QString> docs, touched; // (touched: also by a mind map, a picture, a snapshot)
    QStringList objects, maps;
    if (!own)
        for (const QJsonValue &v : opsJson) {
            Op op;
            if (proto::fromJson(v.toObject(), &op))
                ops << op;
        }
    QStringList news; // (of its own commit a window has all but the files of a recovery draft that was taken over)
    for (const QString &path : paths)
        if (client->isPutHere(path) || !own)
            news << path;
    if (!own || !news.isEmpty()) {
        for (const QString &path : std::as_const(news)) {
            const PathInfo info = classify(path);
            if (info.kind == PathKind::Text || info.kind == PathKind::Notes || info.kind == PathKind::MediaFile)
                docs.insert(info.id);
            else if (info.kind == PathKind::Object || info.kind == PathKind::ObjectSchema)
                objects << path;
            else if (series::isPart(path)) // 0.116.0: the sheets of a series belong to the objects (read after them)
                objects << path;
            else if (info.kind == PathKind::ToolData) { // item 170: the tool reads its data again
                out.tools.insert(info.id);
                out.toolFiles << path;
            } else if (info.kind == PathKind::MindMap)
                maps << info.id;
            if (info.kind == PathKind::Text || info.kind == PathKind::Notes || info.kind == PathKind::MediaFile || info.kind == PathKind::DocPicture
                || info.kind == PathKind::MindMap || info.kind == PathKind::Snapshot)
                touched.insert(info.id);
        }
        for (const Op &op : std::as_const(ops))
            if (op.kind == Op::ItemCreate)
                docs.insert(op.id);
        // ---- what this window changed and the commit changes, too
        bool first = !objects.isEmpty() && p->objects() && p->objects()->isDirty();
        for (const QString &id : std::as_const(docs))
            first = first || p->docs()->hasDirty(id);
        for (const Op &op : std::as_const(ops))
            first = first || (op.kind == Op::ItemDelete && p->docs()->hasDirty());
        if (p->hasUnsavedChanges() || client->indexOnItsWay()) {
            std::unique_ptr<IndexParts> known, now;
            // (a document that was deleted for good here, and that another device goes on writing in: the deletion is sent as one made
            // before that, so that the host refuses it and the document stays)
            for (const QString &id : std::as_const(touched))
                if (!first && !p->item(id)) {
                    if (!known)
                        known = std::make_unique<IndexParts>(client->knownIndex());
                    first = !known->item(id).isEmpty();
                }
            for (int i = 0; i < ops.size(); ++i) {
                const Op &op = ops.at(i);
                if (op.kind != Op::Section && op.kind != Op::ItemFields && op.kind != Op::ItemDelete)
                    continue;
                if (!known)
                    known = std::make_unique<IndexParts>(client->knownIndex());
                if (!now) {
                    now = std::make_unique<IndexParts>(p->indexBytes());
                }
                if (!known->isValid() || !now->isValid())
                    break;
                if (op.kind == Op::ItemDelete) { // (a title that was changed here goes with the item: it becomes a draft)
                    if (BinderItem *item = p->item(op.id))
                        item->forEach([&](BinderItem *b) { first = first || now->item(b->id) != known->item(b->id); });
                    continue;
                }
                const bool section = op.kind == Op::Section;
                const QString base = section ? known->section(op.name) : known->item(op.id);
                QString mine = section ? now->section(op.name) : now->item(op.id);
                if (mine == base || mine == op.element)
                    continue;
                Op both = op;
                if (mergeParts(base, mine, op.element, &both.element)
                    || (section && renumber(p, *known, op.name, base, op.element, &mine) && mergeParts(base, mine, op.element, &both.element)))
                    together.insert(i, both);
                else
                    first = true; // (changed in two ways: this window's becomes a draft)
            }
        }
        for (const QString &id : std::as_const(maps))
            if (hooks.saveMindMap)
                hooks.saveMindMap(id);
        if (first && !p->save(&out.notSaved) && out.notSaved.isEmpty())
            out.notSaved = QStringLiteral("?");
        cap.flush();
    }
    // ---- the commit
    const bool deletes = std::any_of(ops.begin(), ops.end(), [&](const Op &op) { return op.kind == Op::ItemDelete && p->item(op.id); });
    const QByteArray known = deletes ? client->knownIndex() : QByteArray();
    bool rescued = false;
    cap.setSuspended(true);
    p->beginRemoteApply();
    p->acknowledgeIndexOnDisk();
    for (int i = 0; i < ops.size(); ++i) {
        const Op &op = ops.at(i);
        if ((op.kind == Op::ItemCreate && p->item(op.id)) || (op.kind == Op::ItemDelete && !p->item(op.id)))
            continue; // (it was in the project file already when the project was opened)
        // It was made here, waited for what another device changed, and was deleted here since: the deletion comes after it. (An item that
        // comes back because another device wrote in it is not one of these: skipped, it was deleted once more, with that text.)
        if (op.kind == Op::ItemCreate && client->isMadeAndRemoved(op.id))
            continue;
        if (op.kind == Op::ItemDelete)
            rescued = rescue(p, known, ops, i) || rescued;
        QString err;
        if (!applyToProject(p, {together.value(i, op)}, &err)) {
            client->notTaken(op); // (the next save must not undo it for the others)
            if (!client->isRemoving()) // (else it is about something in what this window deletes: gone too, or takeBack() does it)
                out.problem = err;
        }
    }
    for (const QString &id : std::as_const(docs))
        if (p->item(id)) {
            // 0.105.0 (item 250): a document written live here is newer than its commit: it is read once the writing stops
            if (hooks.putOff && hooks.putOff(id))
                continue;
            p->docs()->reload(id);
            p->docs()->recount(id);
            if (hooks.readAgain)
                hooks.readAgain(id);
        }
    if (!objects.isEmpty() && p->objects())
        p->objects()->loadChanged(objects);
    for (const QString &id : std::as_const(maps))
        if (hooks.readMindMap)
            hooks.readMindMap(id);
    p->endRemoteApply();
    cap.setSuspended(false);
    if (!together.isEmpty() || rescued)
        p->markIndexDirty(); // (both together goes to the others with the next save)
    return out;
}

QStringList takeBack(Project *p, ServiceClient *client, const QStringList &items)
{
    QStringList titles;
    if (!p || !client)
        return titles;
    WindowScope window;
    QSet<QString> back(items.begin(), items.end());
    Capture &cap = client->follower()->capture();
    cap.setSuspended(true);
    p->beginRemoteApply();
    const OpList ops = diffIndex(p->indexBytes(), client->expectedIndex());
    for (const Op &op : ops) {
        const bool inside = op.kind == Op::ItemCreate && back.contains(op.parent);
        if ((op.kind != Op::ItemCreate && op.kind != Op::ItemMove && op.kind != Op::ItemTrash) || (!back.contains(op.id) && !inside))
            continue;
        if (!applyToProject(p, {op}))
            continue;
        back.insert(op.id);
        if (op.kind == Op::ItemCreate)
            p->docs()->recount(op.id);
        if (const BinderItem *item = p->item(op.id); item && !inside)
            titles << item->title;
    }
    const OpList missed = client->missed(); // (something new in a folder that is back)
    for (const Op &op : missed)
        if (applyToProject(p, {op}))
            client->nowTaken(op);
    p->endRemoteApply();
    cap.setSuspended(false);
    return titles;
}

bool putBack(Project *p, ServiceClient *client, const QJsonArray &opsJson, const QList<QPair<QString, QByteArray>> &files, const QString &title, QString *why)
{
    auto fail = [&](const QString &w) {
        if (why)
            *why = w;
        return false;
    };
    if (!p || !client || !p->model())
        return fail(QCoreApplication::translate("qb::collab", "the project is not open"));
    WindowScope window;
    bool any = false;
    const IndexParts now(p->indexBytes());
    for (const QJsonValue &v : opsJson) {
        Op op;
        if (!proto::fromJson(v.toObject(), &op) || op.kind == Op::ItemDelete) // (nothing is lost by what is still there)
            continue;
        const bool here = p->item(op.id) != nullptr;
        if (op.kind == Op::Section) {
            QString both;
            if (mergeParts(QString(), now.section(op.name), op.element, &both))
                op.element = both;
        } else if (op.kind == Op::ItemCreate && here) {
            op.kind = Op::ItemFields;
        } else if (op.kind == Op::ItemFields && !here) {
            op.kind = Op::ItemCreate;
        } else if (op.kind != Op::ItemCreate && op.kind != Op::ItemFields && (!here || !p->item(op.parent))) {
            continue;
        }
        if (op.kind == Op::ItemCreate && !p->item(op.parent)) {
            op.parent = p->draft() ? p->draft()->id : QString();
            op.after = p->draft() && !p->draft()->children.isEmpty() ? p->draft()->children.last()->id : QString();
        }
        QString err;
        p->beginRemoteApply();
        const bool ok = applyToProject(p, {op}, &err);
        p->endRemoteApply();
        if (!ok)
            return fail(err);
        any = true;
    }
    QHash<QString, QString> places; // a document that is gone: its files go to a new one
    QList<QPair<QString, QByteArray>> put;
    for (const auto &f : files) {
        const PathInfo info = classify(f.first);
        if (info.kind == PathKind::Snapshot || info.kind == PathKind::Index)
            continue;
        QString path = f.first;
        if (path.startsWith(QLatin1String("content/")) && !p->item(info.id)) {
            if (!places.contains(info.id)) {
                BinderItem *n = p->model()->createItem(p->draft(), -1, ItemType::Text, title);
                if (!n)
                    return fail(QCoreApplication::translate("qb::collab", "no document could be made for it"));
                places.insert(info.id, n->id);
                any = true;
            }
            path = QStringLiteral("content/") + places.value(info.id) + path.mid(int(8 + info.id.size()));
        }
        put << qMakePair(path, f.second);
    }
    if (any) {
        p->markIndexDirty();
        QString err;
        if (!p->save(&err))
            return fail(err);
    }
    client->putFiles(put);
    if (!any && put.isEmpty())
        return fail(QCoreApplication::translate("qb::collab", "it holds nothing that can be put into the project"));
    return true;
}

} // namespace collab
} // namespace qb
