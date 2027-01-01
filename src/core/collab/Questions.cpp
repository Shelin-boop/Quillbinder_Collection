#include "core/collab/Questions.h"

#include "core/BinderItem.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/Snapshots.h"
#include "core/StoryBoard.h"
#include "core/SyncSafety.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/crypto/Vault.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QUuid>

#include <algorithm>

namespace qb {
namespace collab {

namespace {

QString xmlOf(const QDomElement &e)
{
    QString out;
    QTextStream ts(&out);
    e.save(ts, -1);
    return out;
}

QString indexFileIn(const QString &folder)
{
    const QString n = syncsafe::projectFileIn(folder);
    return n.isEmpty() ? QString() : folder + QLatin1Char('/') + n;
}

void setInner(QDomDocument &d, QDomElement e, const QString &name, const QString &text)
{
    const QDomElement old = e.firstChildElement(name);
    QDomElement made = d.createElement(name);
    made.appendChild(d.createTextNode(text));
    if (old.isNull())
        e.appendChild(made);
    else
        e.replaceChild(made, old);
}

// an entry of its own made from an item: another id, another title ("" = as it is)
QString entryFrom(const QString &element, const QString &id, const QString &title)
{
    QDomDocument d;
    if (!d.setContent(element))
        return QString();
    QDomElement e = d.documentElement();
    e.setAttribute(QStringLiteral("id"), id);
    const QString type = e.attribute(QStringLiteral("type"));
    if (type == QLatin1String("Draft") || type == QLatin1String("Research") || type == QLatin1String("Trash"))
        e.setAttribute(QStringLiteral("type"), QStringLiteral("Folder"));
    if (!title.isEmpty())
        setInner(d, e, QStringLiteral("Title"), title);
    return xmlOf(e);
}
QString newEntry(const QString &id, const QString &title, const QString &synopsis, const QDateTime &now)
{
    QDomDocument d;
    QDomElement e = d.createElement(QStringLiteral("Item"));
    e.setAttribute(QStringLiteral("id"), id);
    e.setAttribute(QStringLiteral("type"), QStringLiteral("Text"));
    e.setAttribute(QStringLiteral("created"), now.toString(Qt::ISODate));
    d.appendChild(e);
    setInner(d, e, QStringLiteral("Title"), title);
    if (!synopsis.isEmpty())
        setInner(d, e, QStringLiteral("Synopsis"), synopsis);
    return xmlOf(e);
}

// the words of a JSON file or of an element, a line for each
void wordsOf(const QJsonValue &v, const QString &name, QStringList *out)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        for (auto it = o.constBegin(); it != o.constEnd(); ++it)
            wordsOf(it.value(), it.key(), out);
    } else if (v.isArray()) {
        for (const QJsonValue &x : v.toArray())
            wordsOf(x, name, out);
    } else if (v.isString() && !v.toString().trimmed().isEmpty() && name != QLatin1String("id") && name != QLatin1String("created") && name != QLatin1String("modified")) {
        *out << (name.isEmpty() ? v.toString() : name + QStringLiteral(": ") + v.toString());
    }
}
QString wordsOfFile(const QByteArray &bytes)
{
    const QJsonDocument d = QJsonDocument::fromJson(bytes);
    QStringList l;
    if (d.isObject())
        wordsOf(d.object(), QString(), &l);
    else if (d.isArray())
        wordsOf(d.array(), QString(), &l);
    return l.join(QLatin1Char('\n'));
}
void wordsOfElement(const QDomElement &e, QStringList *out)
{
    for (QDomNode n = e.firstChild(); !n.isNull(); n = n.nextSibling()) {
        if (n.isCharacterData() && !n.toCharacterData().data().trimmed().isEmpty())
            *out << n.toCharacterData().data().trimmed();
        else if (n.isElement())
            wordsOfElement(n.toElement(), out);
    }
}

// the key of an inner element as mergeParts() names it
QString keyOf(const QDomElement &c)
{
    return c.hasAttribute(QStringLiteral("id")) ? c.tagName() + QLatin1Char('#') + c.attribute(QStringLiteral("id")) : c.tagName();
}
QDomElement innerWith(const QDomElement &e, const QString &key)
{
    for (QDomElement c = e.firstChildElement(); !c.isNull(); c = c.nextSiblingElement())
        if (keyOf(c) == key)
            return c;
    return QDomElement();
}
// `now` with what is in dispute (Conflict::names) as `other` has it. *words: what is in dispute has words, not only settings.
QString withNamed(const QString &now, const QString &other, const QStringList &names, bool *words)
{
    QDomDocument a, b;
    if (!b.setContent(other) || !a.setContent(now))
        return other;
    QDomElement x = a.documentElement();
    const QDomElement y = b.documentElement();
    for (const QString &name : names) {
        const QString top = name.section(QLatin1Char('/'), 0, 0);
        if (top.isEmpty()) {
            *words = true;
            return other;
        }
        const QDomElement mine = innerWith(x, top), theirs = innerWith(y, top);
        if (mine.isNull() && theirs.isNull()) {
            if (y.hasAttribute(top))
                x.setAttribute(top, y.attribute(top));
            else
                x.removeAttribute(top);
            continue;
        }
        *words = true;
        if (theirs.isNull())
            x.removeChild(mine);
        else if (mine.isNull())
            x.appendChild(a.importNode(theirs, true));
        else
            x.replaceChild(a.importNode(theirs, true), mine);
    }
    return xmlOf(x);
}

} // namespace

QList<Conflict> questionsIn(const QString &folder)
{
    QList<Conflict> out;
    const QDir dir(folder + QStringLiteral("/conflicts"));
    if (!dir.exists())
        return out;
    for (const QString &name : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        QByteArray bytes;
        Conflict c;
        if (vault::readFile(dir.filePath(name), &bytes) && Conflict::fromFile(bytes, &c) && Conflict::recordPath(c.id) == QStringLiteral("conflicts/") + name)
            out << c;
    }
    std::stable_sort(out.begin(), out.end(), [](const Conflict &a, const Conflict &b) { return a.found < b.found; });
    return out;
}

bool findQuestion(const QString &folder, const QString &id, Conflict *out)
{
    for (const Conflict &c : questionsIn(folder))
        if (c.id == id) {
            *out = c;
            return true;
        }
    return false;
}

bool readOther(const QString &folder, const Conflict &q, QByteArray *out)
{
    if (q.kind == Conflict::Fields || q.kind == Conflict::Section) {
        *out = q.element.toUtf8();
        return true;
    }
    return vault::readFile(folder + QLatin1Char('/') + Conflict::contentPath(q.id), out);
}

bool canKeepBoth(const Conflict &q)
{
    if (q.kind == Conflict::Section)
        return false;
    if (q.kind != Conflict::File)
        return true;
    const PathKind k = classify(q.path).kind;
    return k == PathKind::Object || k == PathKind::MediaFile;
}

QList<Point> pointsOf(const QString &folder, const Conflict &q)
{
    QList<Point> out;
    if (q.kind == Conflict::Text || q.kind == Conflict::Notes)
        return out;
    if (q.kind == Conflict::MindMap || q.kind == Conflict::File) {
        QByteArray standing, other;
        vault::readFile(folder + QLatin1Char('/') + q.path, &standing);
        readOther(folder, q, &other);
        const auto words = [&](const QByteArray &bytes) {
            QStringList l;
            QDomDocument d;
            if (q.kind == Conflict::File)
                return classify(q.path).kind == PathKind::MediaFile ? QString() : story::isPart(q.path) ? story::wordsOfFile(folder, q.path, bytes) : wordsOfFile(bytes);
            if (d.setContent(bytes))
                wordsOfElement(d.documentElement(), &l);
            return l.join(QLatin1Char('\n'));
        };
        out << Point{QString(), words(standing), words(other)};
        return out;
    }
    QByteArray index;
    if (const QString file = indexFileIn(folder); !file.isEmpty())
        vault::readFile(file, &index);
    const IndexParts parts(index);
    QDomDocument a, b;
    a.setContent(q.kind == Conflict::Fields ? parts.item(q.doc) : parts.section(q.key.mid(2)));
    b.setContent(q.element);
    // the value under a name of mergeParts(): inner elements, and at the end one of them or an attribute
    const auto value = [](QDomElement e, const QString &name) {
        const QStringList steps = name.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (qsizetype i = 0; i < steps.size(); ++i) {
            const QDomElement inner = innerWith(e, steps.at(i));
            if (inner.isNull())
                return i == steps.size() - 1 ? e.attribute(steps.at(i)) : QString();
            e = inner;
        }
        QStringList l;
        wordsOfElement(e, &l);
        return l.join(QLatin1Char('\n'));
    };
    for (const QString &name : q.names)
        out << Point{name, value(a.documentElement(), name), value(b.documentElement(), name)};
    return out;
}

Answer answerFor(const QString &folder, const Conflict &q, Keep keep, const AnswerTexts &texts, const QDateTime &now, const std::function<QString()> &newIdFrom)
{
    Answer out;
    const auto fail = [&](const QString &why) {
        out = Answer();
        out.error = why;
        return out;
    };
    const auto newId = [&] { return newIdFrom ? newIdFrom() : QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper(); };
    QByteArray index;
    if (const QString file = indexFileIn(folder); file.isEmpty() || !vault::readFile(file, &index))
        return fail(QCoreApplication::translate("qb::collab", "the project file cannot be read"));
    const IndexParts parts(index);
    if (!parts.isValid())
        return fail(QCoreApplication::translate("qb::collab", "the project file cannot be read"));
    QByteArray other;
    if (!readOther(folder, q, &other))
        return fail(QCoreApplication::translate("qb::collab", "the other version cannot be read"));
    out.remove << Conflict::recordPath(q.id);
    if (QFileInfo::exists(folder + QLatin1Char('/') + Conflict::contentPath(q.id)))
        out.remove << Conflict::contentPath(q.id);
    if (keep == Keep::Both && !canKeepBoth(q))
        keep = Keep::Standing;

    const bool there = !q.doc.isEmpty() && parts.has(q.doc);
    QString trash;
    for (const QString &id : parts.order())
        if (parts.isTrash(id))
            trash = id;
    const auto add = [&](const QString &element, bool beside) { // an entry beside the document (or at the end of the binder's first folder), or in the Trash
        Op op;
        op.kind = Op::ItemCreate;
        op.element = element;
        QDomDocument d;
        d.setContent(element);
        op.id = d.documentElement().attribute(QStringLiteral("id"));
        if (beside && there) {
            op.parent = parts.parentOf(q.doc);
            op.after = q.doc;
        } else {
            op.parent = beside ? parts.order().value(0) : trash;
            op.after = parts.childrenOf(op.parent).isEmpty() ? QString() : parts.childrenOf(op.parent).last();
        }
        out.ops << op;
        out.made = op.id;
    };
    // the files of a text's pictures go with a copy of the text
    const auto picturesTo = [&](const QString &id) {
        const QString from = folder + QStringLiteral("/content/") + q.doc;
        QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next(), tail = path.mid(from.size() + 1);
            QByteArray bytes;
            if (classify(QStringLiteral("content/") + q.doc + QLatin1Char('/') + tail).kind == PathKind::DocPicture && vault::readFile(path, &bytes))
                out.put << std::make_pair(QStringLiteral("content/") + id + QLatin1Char('/') + tail, bytes);
        }
    };
    const QString suffix = QFileInfo(q.path).suffix();
    const auto snapshot = [&](const QByteArray &bytes) {
        const QString dir = QStringLiteral("snapshots/") + q.doc + QLatin1Char('/');
        QDateTime t = now;
        QString name;
        do {
            name = t.toString(QStringLiteral("yyyyMMdd-HHmmss")) + QLatin1Char('.') + suffix;
            t = t.addSecs(1);
        } while (QFileInfo::exists(folder + QLatin1Char('/') + dir + name));
        QJsonObject titles = QJsonDocument::fromJson(vault::readOrEmpty(folder + QLatin1Char('/') + dir + QStringLiteral("index.json"))).object();
        titles.insert(name, texts.kept);
        out.put << std::make_pair(dir + name, bytes) << std::make_pair(dir + QStringLiteral("index.json"), QJsonDocument(titles).toJson());
    };
    const auto entryWith = [&](const QString &title, const QString &synopsis, bool beside) {
        const QString id = newId();
        add(newEntry(id, title, synopsis, now), beside);
        return id;
    };

    if (q.kind == Conflict::Fields || q.kind == Conflict::Section) {
        const QString present = q.kind == Conflict::Fields ? parts.item(q.doc) : parts.section(q.key.mid(2));
        if (q.kind == Conflict::Fields && !there) { // (its item is gone: the other version is all there is)
            if (keep != Keep::Standing)
                add(entryFrom(q.element, newId(), QString()), true);
            return out;
        }
        bool words = false;
        const QString chosen = withNamed(present, q.element, q.names, &words);
        if (keep == Keep::Both) {
            add(entryFrom(q.element, newId(), q.names.contains(QStringLiteral("Title")) ? QString() : texts.copy), true);
            return out;
        }
        const QString lost = keep == Keep::Other ? present : q.element;
        if (words && present != chosen) {
            if (q.kind == Conflict::Fields) {
                add(entryFrom(lost, newId(), q.names.contains(QStringLiteral("Title")) ? QString() : texts.kept), false);
            } else {
                QDomDocument d;
                QStringList l;
                if (d.setContent(lost))
                    for (const QString &name : q.names)
                        if (const QDomElement e = innerWith(d.documentElement(), name.section(QLatin1Char('/'), 0, 0)); !e.isNull())
                            wordsOfElement(e, &l);
                if (!l.isEmpty())
                    entryWith(texts.kept, l.join(QLatin1Char('\n')), false);
            }
        }
        if (keep == Keep::Other && present != chosen) {
            Op op;
            op.kind = q.kind == Conflict::Fields ? Op::ItemFields : Op::Section;
            (q.kind == Conflict::Fields ? op.id : op.name) = q.kind == Conflict::Fields ? q.doc : q.key.mid(2);
            op.element = chosen;
            out.ops << op;
        }
        return out;
    }

    QByteArray present;
    const bool standing = vault::readFile(folder + QLatin1Char('/') + q.path, &present);
    const PathKind kind = classify(q.path).kind;
    if (standing && present == other)
        return out;
    if (!q.doc.isEmpty() && !there) { // the document is gone: the other version is kept as an entry of its own, or in the Trash
        if (other.isEmpty())
            return out;
        const QString id = entryWith(keep == Keep::Standing ? texts.kept : texts.copy, QString(), keep != Keep::Standing);
        const QString tail = q.kind == Conflict::Notes ? QStringLiteral("text.") + suffix : q.path.section(QLatin1Char('/'), 2);
        out.put << std::make_pair(QStringLiteral("content/") + id + QLatin1Char('/') + tail, other);
        return out;
    }
    const auto keepAway = [&](const QByteArray &bytes) { // the version that was not chosen
        if (bytes.trimmed().isEmpty())
            return;
        if (q.kind == Conflict::Text || q.kind == Conflict::Notes) {
            snapshot(bytes);
        } else if (q.kind == Conflict::MindMap) {
            out.put << std::make_pair(QStringLiteral("content/") + entryWith(texts.kept, QString(), false) + QStringLiteral("/mindmap.scap"), bytes);
        } else if (kind == PathKind::MediaFile) {
            const QString id = newId();
            add(entryFrom(parts.item(q.doc), id, texts.kept), false);
            out.put << std::make_pair(QStringLiteral("content/") + id + QLatin1Char('/') + q.path.section(QLatin1Char('/'), 2), bytes);
        } else if (const QString words = wordsOfFile(bytes); !words.isEmpty()) {
            entryWith(texts.kept, words, false);
        }
    };
    if (keep == Keep::Standing) {
        keepAway(other);
    } else if (keep == Keep::Other) {
        if (standing)
            keepAway(present);
        out.put << std::make_pair(q.path, other);
    } else if (kind == PathKind::Object) {
        QJsonObject o = QJsonDocument::fromJson(other).object();
        const QString id = QUuid::fromString(newId()).toString(QUuid::WithoutBraces);
        o.insert(QStringLiteral("id"), id);
        o.insert(QStringLiteral("name"), texts.copy);
        out.put << std::make_pair(q.path.section(QLatin1Char('/'), 0, 1) + QLatin1Char('/') + id + QStringLiteral(".json"), QJsonDocument(o).toJson());
    } else {
        const QString id = newId();
        QString tail = q.path.section(QLatin1Char('/'), 2);
        if (kind == PathKind::MediaFile || q.kind == Conflict::Text) {
            add(entryFrom(parts.item(q.doc), id, texts.copy), true);
            if (q.kind == Conflict::Text)
                picturesTo(id);
        } else {
            add(newEntry(id, texts.copy, QString(), now), true);
            if (q.kind == Conflict::Notes) // (the other notes are the text of the new document: nobody looks for them in the inspector)
                tail = QStringLiteral("text.") + suffix;
        }
        out.put << std::make_pair(QStringLiteral("content/") + id + QLatin1Char('/') + tail, other);
    }
    return out;
}

bool answerHere(Project *p, const Conflict &q, Keep keep, const AnswerTexts &texts, QString *error)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QString why;
    if (!p || !p->save(&why)) // (the answer goes by what is in the files)
        return fail(why);
    const Answer a = answerFor(p->folderPath(), q, keep, texts, QDateTime::currentDateTime());
    if (!a.error.isEmpty())
        return fail(a.error);
    const auto place = [&](const QString &path) { return p->folderPath() + QLatin1Char('/') + path; };
    for (const auto &f : a.put) {
        QDir().mkpath(QFileInfo(place(f.first)).path());
        if (!safesave::writeFile(place(f.first), f.second, &why))
            return fail(why);
    }
    if (!a.ops.isEmpty() && !applyToProject(p, a.ops, &why))
        return fail(why);
    for (const auto &f : a.put) {
        const PathInfo info = classify(f.first);
        if (info.kind == PathKind::Text || info.kind == PathKind::Notes)
            p->docs()->reload(info.id);
        if (BinderItem *i = info.kind == PathKind::Snapshot ? p->item(info.id) : nullptr) {
            i->hasSnapshots = true;
            p->notifyItemChanged(i, false);
        }
    }
    if (!a.ops.isEmpty()) {
        p->markIndexDirty();
        if (!p->save(&why))
            return fail(why);
    }
    // (the question goes last: whatever stops this before, it is still there)
    for (const QString &path : a.remove)
        safesave::removeFile(place(path));
    return true;
}

} // namespace collab
} // namespace qb
