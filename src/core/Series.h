#pragma once
// The world of a series (0.116.0): characters, places and things that the books of a series have in common.
//
// There is no common file. Every book holds ALL of it: its objects (core/Objects.h), complete and in the format of before, and beside them
// its own copy of the series (tooldata/series/). An open book reads the other books of the series that lie on this device and writes only
// into itself. So a series that is missing, old, locked or damaged changes nothing in a book, and no project is ever written that is not
// open. The news travel with the books themselves (a server, a sync program, a backup).
//
//   tooldata/series/series.json     the title, the books, the categories and fields that are shared, and which of the books this one is
//   tooldata/series/<sheet>.json    one shared sheet: the values of every field with their history, earlier values, what each book adds
//                                   of its own, and which object of this book it is
//
// Who is newer is never told by a clock. Every value has a mark that is used once (the line of a program run and a count), and knows the
// marks of the values that it came from. A value takes the place of another one only when it knows that one's mark; else both stay, and the
// writer chooses. docs/dev-notes/saving-and-safety.md has the reasons and the cases.
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

namespace qb {
struct CopyTally;
namespace objects {
class Store;
struct Object;
struct Category;
struct FieldDef;
enum class FieldType;
} // namespace objects

namespace series {

QString folderName();                          // "tooldata/series"
bool isPart(const QString &relativePath);      // a file of it

// ---------------------------------------------------------------- values that know where they come from

struct Mark {
    QString line; // a run of the program (16 hex digits: the time it began, and chance), never used by another one
    int n = 0;    // counts up in it
    bool isNull() const { return line.isEmpty(); }
    bool operator==(const Mark &o) const { return n == o.n && line == o.line; }
    bool operator!=(const Mark &o) const { return !(*this == o); }
    bool operator<(const Mark &o) const { return line != o.line ? line < o.line : n < o.n; }
    QString text() const { return line + QLatin1Char(':') + QString::number(n); }
    static Mark fromText(const QString &t);
};

using Seen = QMap<QString, int>; // line -> the highest count known of it
bool knows(const Seen &seen, const Mark &m);

struct Version {
    Mark head;
    Seen seen; // with head
    QJsonValue value;
    QString book;     // the book that it was written in
    QDateTime at;     // when: for the eyes only
};

struct Earlier { // a value that was replaced
    Mark head;
    QJsonValue value;
    QString book;
    QDateTime at;
};

struct Entry {
    QList<Version> versions; // one; several when they do not know of each other (sorted by head)
    QList<Earlier> earlier;  // the newest first
};

using Entries = QMap<QString, Entry>;

// What `other` has and `into` has not comes into it. The same result in any order and as often as one likes. True when `into` changed.
bool merge(Entry *into, const Entry &other);
bool merge(Entries *into, const Entries &other);
QByteArray hashOf(const QJsonValue &v); // (16 hex digits)

// One file: entries that are merged, and what is only about this book ("local").
struct Part {
    QString id;
    QString category; // of a sheet
    Entries entries;
    QJsonObject local;
    QByteArray toFile() const;
    // false: damaged, or written by a newer program (*newer)
    static bool fromFile(const QByteArray &data, Part *out, bool *newer = nullptr);
};

// Live Sync: two devices of one book changed the same file of the series while they knew nothing of each other. The one file that has
// everything of both; empty when one of them is none. (`standing` is the one whose object stands: what it says about this book goes on.)
QByteArray mergeFiles(const QByteArray &standing, const QByteArray &other);
// ... and the object's file as well: whether everything in which `other` differs from `standing` is a value of the sheet, so that nothing of it
// is lost when `standing` stands (the two versions are then a question of the series, beside the field)
bool holdsObject(const QByteArray &sheet, const QByteArray &standing, const QByteArray &other);

// ---------------------------------------------------------------- another book

struct Peer {
    enum Problem {
        Ok,
        NotThere, // the folder is not reachable
        Locked,   // an encrypted book that this device cannot open now
        NoSeries, // it belongs to no series (any more)
        Damaged   // its file cannot be read, or is of a newer program
    };
    Problem problem = NotThere;
    QString folder;
    bool encrypted = false;
    Part head;
    QHash<QString, Part> sheets;
    QStringList unreadable; // sheets that could not be read
    QString series() const { return head.id; }
    QString book() const;
};
// Reads the copy of the series in the project folder `folder` (any thread; an encrypted one must be unlocked before, see accessOf).
// `known`: the files that were read before, with their size and time; what did not change is left out of `sheets`.
using Stamps = QHash<QString, QString>;
Peer readBook(const QString &folder, Stamps *known = nullptr);
// What keeps the book in `folder` from being read now: Ok, NotThere or Locked (this thread may ask the key store)
Peer::Problem accessOf(const QString &folder);

// ---------------------------------------------------------------- the series as the open book knows it

struct Book {
    QString id;
    QString title;
    int number = 0;
    bool here = false; // the open one
};

// A value as the windows show it
struct Shown {
    enum Kind { Here, Other, Before } kind = Here;
    Mark mark;
    QString text;      // in words (a list: the names, a picture: its file's name)
    QString book;      // the title of the book that it was written in ("" = not known)
    QDateTime at;
    QJsonValue value;
};

enum class FieldState {
    None,   // the sheet belongs to no series, or the field is this book's alone (links to documents)
    Shared, // as in the series
    Own,    // only in this book
    Two     // two versions: the writer has to choose
};

// What came from another book
struct News {
    QStringList added;   // the names of sheets that are new here
    QStringList changed; // ... that changed
    QStringList two;     // ... with two versions of something, new
    QStringList asked;   // ... that another book deleted for all books
    bool again = false;  // something had to wait (another device is changing it): to be read once more
    bool isEmpty() const { return added.isEmpty() && changed.isEmpty() && two.isEmpty() && asked.isEmpty(); }
    void add(const News &o);
};

// The start of a series, and joining one
struct Same { // a sheet of the series and an object of this book that are the same
    QString sheet, object, name, category;
    int differs = 0; // fields in which they say different things
};
struct JoinPlan {
    QList<Same> same;     // found: the same object, or the same name in the same category
    QStringList fresh;    // sheets that this book does not have (ids)
    QStringList own;      // objects that the series does not have (ids)
};

class World : public QObject
{
    Q_OBJECT
public:
    enum class State {
        None,    // no series
        Active,
        Left,    // the book left its series: its files are still there
        Paused,  // the same book lies in another folder, too: nothing is exchanged until the writer says which one counts
        Closed   // the file of the series cannot be read (problem()); nothing is written
    };

    World(objects::Store *store, const QString &projectFolder);
    ~World() override;

    // reads tooldata/series (none: State::None). Called by Store::load.
    void load();
    void loadChanged(const QStringList &relativePaths); // Live Sync: another device of this book wrote them
    State state() const { return m_state; }
    bool active() const { return m_state == State::Active; }
    QString problem() const { return m_problem; }
    // The head file is damaged (not of a newer program): it is made anew from another book of the series; the sheets go on where they were.
    // `bookId`: which of its books this one is. The damaged file is kept in settings/conflicts.
    bool canRepair() const { return m_state == State::Closed && m_repairable; }
    bool repair(const Peer &peer, const QString &bookId);
    void setPaused(bool on);
    // May this device change the thing now (Project::canChange)? Nothing is taken over while it may not.
    std::function<bool(const QString &resource)> mayChange;

    // ---- the series
    QString id() const { return m_head.id; }
    QString title() const;
    void setTitle(const QString &title);
    QString book() const; // this one's id
    QList<Book> books() const;
    QString bookTitle(const QString &bookId) const;
    void setBook(const QString &bookId, const QString &title, int number);
    void removeBook(const QString &bookId); // from the list (its sheets and what it added stay)
    bool newOnesShared() const;             // new objects are shared
    void setNewOnesShared(bool on);
    bool plainAllowed() const;              // sheets of an encrypted book may come into this one although it is not encrypted
    void setPlainAllowed(bool on);

    void start(const QString &title, const QString &bookTitle, int number, const QStringList &objectIds);
    JoinPlan planJoin(const Peer &peer) const;
    // `same`: sheet -> object; `share`: objects of this book that go into the series; `bring`: sheets that come into this book
    News join(const Peer &peer, const QString &bookTitle, int number, const QHash<QString, QString> &same, const QStringList &share,
              const QStringList &bring);
    void leave();
    void comeBack();      // after leave()
    void becomeFurther(); // a copy of a book that is a book of its own from now on

    // ---- sheets
    bool isShared(const QString &objectId) const;
    QString sheetOf(const QString &objectId) const; // "" = not in the series
    QString objectOf(const QString &sheetId) const; // "" = not in this book
    int sharedCount() const;
    void share(const QStringList &objectIds);
    void takeOut(const QString &objectId, bool deletedForAll = false); // the sheet of every book is its own from now on
    struct Missing {
        QString sheet, name, category;
    };
    QList<Missing> notHere() const;             // sheets of the series that this book does not have
    QString bringIn(const QString &sheetId);    // ... comes (back) into it; the object's id
    QList<Missing> deletedElsewhere() const;    // (sheet: the object's id) deleted for all books in another one: a question
    void keepDeleted(const QString &objectId);  // "keep it here"
    QString nameOf(const QString &id) const;    // of a sheet or an object that is not in this book ("" = unknown)

    // ---- fields. key: "name", "color", or "f:<field id>"
    FieldState stateOf(const QString &objectId, const QString &key) const;
    bool isOwn(const QString &objectId, const QString &key) const; // (also while there are two versions of it)
    QList<Shown> valuesOf(const QString &objectId, const QString &key) const; // here, the other versions, earlier ones
    void makeOwn(const QString &objectId, const QString &key);
    void useShared(const QString &objectId, const QString &key);  // the series' value again
    void giveOwn(const QString &objectId, const QString &key);    // the own value becomes the series'
    void choose(const QString &objectId, const QString &key, const Mark &mark); // one of valuesOf: it stands, in every book
    void chooseBoth(const QString &objectId, const QString &key, const QString &between); // texts: one after the other
    bool canJoinBoth(const QString &objectId, const QString &key) const;
    QStringList twoVersions(const QString &objectId) const; // the keys
    QStringList withTwoVersions() const;                    // the objects
    QString labelOf(const QString &objectId, const QString &key) const;

    // ---- what a book adds
    QString stateText(const QString &objectId, const QString &bookId) const;
    void setStateText(const QString &objectId, const QString &text); // of this book
    QList<QPair<QString, QString>> ownOf(const QString &objectId, const QString &bookId) const; // field, value in words

    // ---- the other books
    News take(const Peer &peer); // what it has and this book has not

    // ---- for the store
    void edited(const QSet<QString> &objectIds); // before a save: what the writer changed in them goes into the series
    void added(const QString &objectId);
    bool isDirty() const { return m_headDirty || !m_dirty.isEmpty(); }
    bool save(QString *error);
    void writeUnsaved(const QString &dir, CopyTally *tally) const;
    bool usesPicture(const QString &name) const;
    bool keepsLinks(const QString &objectId, const QString &removedId) const; // a shared sheet keeps its link to a shared one
    void schemaEdited();

signals:
    void changed();                               // the series, its books, or which sheets are shared
    void sheetChanged(const QString &objectId);   // marks, versions, what the books add
    void dirtied();

private:
    struct Base {
        Mark head;
        QByteArray hash;
    };
    Part *sheetFor(const QString &objectId);
    const Part *sheetFor(const QString &objectId) const;
    bool isOut(const Part &p) const;
    Mark next(const QString &slot, const Seen &seen);
    const Version &write(Part &p, const QString &key, const QJsonValue &v, const Seen &onTop); // replaces what `onTop` knows
    void keepEarlier(Entry &e, const Version &v);
    Base baseOf(const Part &p, const QString &key) const;
    void setBase(Part &p, const QString &key, const Base &b);
    bool hasOwn(const Part &p, const QString &key) const;
    QString slotOf(const Part &p, const QString &key) const; // the entry that this book shows for the key
    QJsonValue shownValue(const Part &p, const QString &slot, const Version &v) const;
    const objects::FieldDef *defOf(const QString &category, const QString &fieldId, objects::FieldDef *store) const;
    bool sharedField(const QString &category, const QString &key, objects::FieldType *type) const;
    QJsonValue valueIn(const objects::Object &o, const QString &key, objects::FieldType type) const;
    void valueOut(objects::Object *o, const QString &key, objects::FieldType type, const QJsonValue &v) const;
    QString toShared(const QString &objectId) const;
    QString toLocal(const QString &sheetId) const;
    QString textOf(const QString &category, const QString &key, const QJsonValue &v) const;
    QStringList keysOf(const Part &p, const objects::Object *o) const;
    bool absorb(Part &p, bool fromDisk);
    bool apply(Part &p); // the object becomes what the sheet says; true when it changed
    bool joinLists(Part &p);
    bool fetchPictures(const Part &p, const QString &fromFolder);
    void shareTemplates(const QString &category);
    void takeTemplates(const QSet<QString> &categories);
    void makeObject(Part &p);
    void touch(const QString &sheetId);
    void touchHead();
    void remap();
    void loadSheets();
    void takeObjects(bool fromDisk);
    bool keepAside(const QString &id);
    QString fileOf(const QString &id) const;
    bool may(const QString &resource) const { return !mayChange || mayChange(resource); }

    objects::Store *m_store;
    QString m_dir;
    State m_state = State::None;
    QString m_problem;
    Part m_head;
    bool m_headDirty = false;
    QHash<QString, Part> m_sheets;
    QSet<QString> m_dirty;
    QSet<QString> m_broken; // files that are there and cannot be read: not written over before a copy is kept
    QSet<QString> m_newer;  // ... because a newer program wrote them: never written
    bool m_repairable = false;
    QHash<QString, QString> m_sheetOf; // object -> sheet
    bool m_working = false;
    // the marks of this run
    QString m_line;
    int m_n = 0;
    QHash<QString, Mark> m_last;
};

} // namespace series
} // namespace qb
