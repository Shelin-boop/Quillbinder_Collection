#pragma once
// Finds the names of the characters, places and things in the texts of the book (0.116.0, "who appears where"). It only reads.
//
// Which names: the object's name, and of a character also "Full name", the names under "Also known as", and the single parts of the name
// ("Mara" of "Mara Holt"). A part that two characters have (a family name), or that is a title ("Captain"), is left out at first. The writer
// can switch each one on or off and add others (story::NameRules).
//
// How a name is compared: word by word, with capitals as written ("Rose" is not "rose"; a name given in small letters, "the captain", is found
// with and without a capital). A place or a thing is also found in small letters ("the harbor" for "Harbor"), unless the writer says no; in a German
// text only when its name has several words ("am alten Hafen"), because nouns have capitals there and "weg" is no "Weg". Also in capitals ("MARA"), with the endings of English and German ("Mara's", "Maras", "des Alten Hafens").
// The longest name wins: in "Edda's Inn" the inn is found, not Edda.
#include "core/StoryBoard.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace qb {

class Project;
namespace objects {
struct Object;
struct Category;
class Store;
}

namespace story {

// What an object is for the story: a character, a place, or something else
enum class Kind { Person, Place, Thing };
Kind kindOf(const objects::Category *category);

// A name of an object, as the window "Names to Look For" lists it
struct Name {
    QString text;
    bool on = true;
    bool part = false;     // a part of the name, made by the program
    bool added = false;    // added by the writer there
    QStringList alsoOf;    // the names of other objects that have it, too
};

struct ObjectNames {
    QString object;
    Kind kind = Kind::Thing;
    bool hidden = false;   // not looked for
    bool exact = false;    // only with the capitals of the name
    QList<Name> names;
};
QHash<QString, ObjectNames> namesOf(const objects::Store *store, const Board &board);

class Finder
{
public:
    struct Hit {
        QString object;
        qsizetype at = 0;
        qsizetype length = 0;
    };
    void setNames(const QHash<QString, ObjectNames> &names);
    bool isEmpty() const { return m_patterns.isEmpty(); }
    QList<Hit> find(const QString &text) const;

private:
    struct Pattern {
        QStringList words;
        QString whole;      // of a script without spaces between the words
        QStringList objects;
        bool person = false;
        bool small = false; // the same name in small letters
    };
    static quint64 keyOf(QStringView word);
    bool sameWord(const QString &name, QStringView word, bool last, bool person, bool afterArticle) const;
    QList<Pattern> m_patterns;
    QHash<quint64, QList<int>> m_byStart;
    QList<int> m_wholes;
};

// ---- the table: who is in which scene

enum class Presence { None, Named, Linked, Here, Mentioned }; // Named: the text names them; Linked: the object's sheet names the scene; Here: by hand

struct Cell {
    Presence presence = Presence::None;
    int count = 0; // how often the text names them
    bool isHere() const { return presence == Presence::Named || presence == Presence::Linked || presence == Presence::Here; }
};

struct Passage {
    QString before, hit, after;
    qsizetype at = 0;
};

// Reads the texts beside the window, a little at a time, and keeps what it found until a text or a name changes.
class Appearances : public QObject
{
    Q_OBJECT
public:
    explicit Appearances(Project *project, QObject *parent = nullptr);
    // works only while it is switched on (a window shows it)
    void setActive(bool on);
    bool isActive() const { return m_active; }

    const QList<Row> &rows() const { return m_rows; }
    const QHash<QString, ObjectNames> &names() const { return m_names; }
    Cell cell(const QString &scene, const QString &object) const;
    // several scenes together (a chapter)
    Cell cell(const QStringList &scenes, const QString &object) const;
    int total(const QString &object) const;
    QHash<QString, int> wordsIn(const QString &scene, const QString &object) const; // how the text names them, and how often
    QList<Passage> passages(const QString &scene, const QString &object, int max) const;
    // characters or places that are in the scene, in the order of how often they are named
    QStringList present(const QString &scene, Kind kind) const;
    bool near(const QString &placeA, const QString &placeB) const; // one lies in the other, or both are one

    int pending() const { return int(m_queue.size()); } // scenes that are still to be read
    void finishNow();                                    // reads the rest at once (tests)
    int scans() const { return m_scans; }                // texts looked through so far (tests)

    // the writer's correction (kept in the board; the object's own sheet is not changed)
    void setPresence(const QString &scene, const QString &object, Presence presence);

signals:
    void rowsChanged();
    void namesChanged();
    void progress(int done, int total);
    void cellsChanged(const QString &scene); // "" = several or all

private:
    void bookChanged();
    void objectsChanged();
    void readRows();
    void readNames();
    void textChanged(const QString &id);
    void queue(const QString &scene);
    void work();
    void scan(const QString &scene);
    void readLinks();
    QPointer<Project> m_project;
    Board *m_board;
    bool m_active = false, m_rowsOld = true, m_namesOld = true;
    QList<Row> m_rows;
    QHash<QString, ObjectNames> m_names;
    Finder m_finder;
    struct Found {
        QHash<QString, QHash<QString, int>> words; // object -> how it was named -> how often
    };
    QHash<QString, Found> m_found;
    QHash<QString, QSet<QString>> m_links; // object -> the scenes its sheet names
    QStringList m_queue;
    QSet<QString> m_queued;
    QSet<QString> m_edited;
    int m_queueTotal = 0;
    int m_scans = 0;
    QTimer m_work, m_later, m_editTimer;
};

} // namespace story
} // namespace qb
