#pragma once
// Live Sync, the project file as operations (0.99.0). A follower's save writes a whole new project file, which is never
// sent: the file is compared with the replica's, and what differs becomes operations by the items' stable ids and by
// section (labels, statuses, keywords ...). The comparison is generic over the XML, so a new item field needs no code
// here. Derived attributes (modified, words, chars of an item; the writing history; the session counts of the targets;
// the program's version stamp) are left out: the host computes them, a client's values are never taken.
#include <QByteArray>
#include <QDomDocument>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace collab {

struct Op {
    enum Kind {
        ItemCreate, // id, parent, after, element (the item's XML without children)
        ItemMove,   // id, parent, after
        ItemTrash,  // id, parent (the Trash folder), after: a move into the Trash
        ItemFields, // id, element
        ItemDelete, // id (the item with everything inside it)
        Section     // name (an element name of the project file, or "@root" for the root's own attributes), element ("" = removed)
    };
    Kind kind = ItemFields;
    QString id;
    QString parent; // "" = the top level of the binder
    QString after;  // the id of the previous sibling; "" = first
    QString name;
    QString element;
    bool operator==(const Op &o) const
    {
        return kind == o.kind && id == o.id && parent == o.parent && after == o.after && name == o.name && element == o.element;
    }
};
using OpList = QList<Op>;

// "item.create" ... "project.section" (the names of the protocol, section 3.3)
QString opName(Op::Kind kind);

// the operations that turn the project file `from` into `to`; empty with *error set when one is no project file
OpList diffIndex(const QByteArray &from, const QByteArray &to, QString *error = nullptr);

// the project file in a fixed form without the derived attributes, for comparing two files (tests, the host's check that
// a result equals what was meant)
QByteArray canonicalIndex(const QByteArray &index, QString *error = nullptr);

// (0.111.0) The parts of a project file as the operations carry them: an item without its children, a section, both without the
// derived attributes; "" for one that is not there.
class IndexParts
{
public:
    explicit IndexParts(const QByteArray &index);
    bool isValid() const { return !m_root.isNull(); }
    bool has(const QString &id) const { return m_items.contains(id); }
    QString item(const QString &id) const;
    QString section(const QString &name) const; // (also "@root")
    QStringList below(const QString &id) const; // the item and everything in it
    // 0.111.0: the binder: every item, a folder before what is in it, the items of a folder in their order
    QStringList order() const { return m_order; }
    QString parentOf(const QString &id) const { return m_parent.value(id); } // "" = the top level
    QStringList childrenOf(const QString &id) const { return m_children.value(id); }
    bool isTrash(const QString &id) const { return !id.isEmpty() && id == m_trash; }
    bool isInTrash(const QString &id) const;
    QStringList sections() const; // "@root" first

private:
    QDomDocument m_dom;
    QDomElement m_root;
    QHash<QString, QDomElement> m_items;
    QStringList m_order;
    QHash<QString, QString> m_parent;
    QHash<QString, QStringList> m_children;
    QString m_trash;
};

// (0.111.0) `mine` and `theirs` were both made from `base` (the same element each time, "" = not there): both changes in one.
// Attributes and inner elements are taken one by one (elements by their id, or by their name where it is there once). False when
// both changed the same thing in two ways.
bool mergeParts(const QString &base, const QString &mine, const QString &theirs, QString *out);
// 0.111.0: the same where both changed something in two ways: `take` says whose stands there, and *disputed names what it is (the
// attribute, "Title" the inner element, "Label#3/color" an attribute of one). False only when the two are not versions of the same thing.
enum class Prefer { Mine, Theirs };
bool mergeParts(const QString &base, const QString &mine, const QString &theirs, QString *out, Prefer take, QStringList *disputed = nullptr);

// the attributes of an item element that the host computes
QStringList derivedItemAttributes();

} // namespace collab
} // namespace qb
