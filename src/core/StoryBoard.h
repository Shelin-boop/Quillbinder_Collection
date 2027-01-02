#pragma once
// What the three planning views of a story know beyond the texts (0.116.0): who appears where (corrections of the names found), the plot grid
// (plot lines and a note for each scene), and the story timeline (when a scene happens, and the calendar). Nothing here ever changes a text.
//
// Where it is kept: small files in tooldata/, which every version since 0.100 carries with Live Sync, encryption, backups and the Scrivener
// format's working copy, and which an older program leaves alone (core/collab/PathClass.h, ToolData):
//   tooldata/who-appears/s-<document>.json   {"scene", "marks": {object: "here" | "mentioned" | "not"}}
//   tooldata/who-appears/n-<object>.json     {"object", "off": [names not to look for], "more": [further names], "hidden": bool, "exact": bool}
//   tooldata/plot-grid/l-<line>.json         {"line", "name", "color", "about", "order"}
//   tooldata/plot-grid/s-<document>.json     {"scene", "notes": {line: text}}
//   tooldata/story-timeline/s-<document>.json {"scene", "when": {...}, "lasts": n, "unit": "min|h|d|w", "fine": ["<document> <object>"]}
//   tooldata/story-timeline/calendar.json
// One file for each scene and each plot line, so that two devices that work on different ones never meet. A file holds what a later version
// may add: a change replaces only its own keys. A file without anything in it is removed. A note whose plot line is gone (another device deleted
// the line meanwhile) is shown in a line without a name; nothing is dropped without a word.
#include "core/StoryCalendar.h"

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

namespace qb {

class Project;
class BinderItem;
struct CopyTally;

namespace story {

// ---- the book: the documents of the Draft in their order

struct Row {
    QString id;
    QString title;
    int depth = 0;
    int number = 0;    // the scene's place in the book (1 ...); 0 = a folder without a text of its own
    bool head = false; // holds other documents
    QString chapter;   // the nearest folder (or document with documents in it) around it; itself when there is none
};
QList<Row> bookRows(const Project *project);

// ---- the data

enum class Part { Appears, Plot, Time };
enum class Mark { None, Here, Mentioned, Not };
enum class Unit { Minutes, Hours, Days, Weeks };

struct PlotLine {
    QString id;
    QString name;
    QColor color;
    QString about;
    double order = 0;
    bool lost = false; // only notes of it are left
    bool operator==(const PlotLine &o) const
    {
        return id == o.id && name == o.name && color == o.color && about == o.about && qFuzzyCompare(order + 1, o.order + 1);
    }
};

// the names to look for, as the writer changed them
struct NameRules {
    QStringList off, more; // (in both: added once, and switched off later)
    bool hidden = false;
    bool exact = false; // a place or a thing counts only with the capitals of its name
    bool isEmpty() const { return off.isEmpty() && more.isEmpty() && !hidden && !exact; }
    bool operator==(const NameRules &o) const { return off == o.off && more == o.more && hidden == o.hidden && exact == o.exact; }
};

struct SceneTime {
    When when;
    int lasts = 0; // 0 = not given
    Unit unit = Unit::Hours;
    QStringList fine; // "<other scene> <object>": two places at once, and the writer said that it is right
    bool operator==(const SceneTime &o) const { return when == o.when && lasts == o.lasts && (lasts == 0 || unit == o.unit) && fine == o.fine; }
};

// A note that was "before" when somebody began to type, is "mine" now, and became "now" meanwhile on another device: nobody's words go
QString noteOfBoth(const QString &before, const QString &mine, const QString &now);

// Live Sync, two devices that knew nothing of each other (Reconcile.cpp). A file of the board?
bool isPart(const QString &path);
// The one file with everything of both: both notes of a cell, the places and names of both; a mark, a color and a place in the row as `standing`
// has them. Empty: the writer is asked (two names of one plot line, two times of one scene), or one of the two is damaged.
// `before`: what both were made from, where that is known: then what only one of the two changed is what that one made of it.
QByteArray mergeFiles(const QByteArray &standing, const QByteArray &other, const QByteArray &before = {});
// ... and for that question: what the file says, a line for each thing (`folder`: the project's, for the calendar), and what it is called
QString wordsOfFile(const QString &folder, const QString &path, const QByteArray &bytes);
QString titleOfFile(const Project *project, const QString &path);

class Board : public QObject
{
    Q_OBJECT
public:
    // the board of a project (made on first use, goes with the project)
    static Board *of(Project *project);
    static Board *existing(const Project *project);

    Project *project() const;
    // may this device change the scene's (or the whole part's) data now? (a shared project: Live Sync off, the Reader role, another device writes in it)
    bool canChange(Part part, const QString &scene = QString()) const;

    // who appears where
    Mark mark(const QString &scene, const QString &object) const;
    void setMark(const QString &scene, const QString &object, Mark mark);
    NameRules rules(const QString &object) const;
    void setRules(const QString &object, const NameRules &rules);

    // the plot grid
    QList<PlotLine> lines() const; // in the order of the columns
    const PlotLine *line(const QString &id) const;
    QString addLine(const QString &name, const QColor &color = QColor());
    void setLine(const PlotLine &line);
    void moveLine(const QString &id, int to); // to: its new place among the lines
    void removeLine(const QString &id);       // with its notes
    QString note(const QString &scene, const QString &line) const;
    void setNote(const QString &scene, const QString &line, const QString &text);
    bool hasNotes(const QString &scene) const;
    int notesOf(const QString &line) const; // in how many scenes
    QColor nextColor() const;

    // the story timeline
    SceneTime time(const QString &scene) const;
    void setTime(const QString &scene, const SceneTime &time);
    Calendar calendar() const { need(Part::Time); return m_calendar; }
    // dates: what each scene's date becomes in the new calendar (empty: they stay as they are)
    void setCalendar(const Calendar &calendar, const QHash<QString, When> &dates = {});
    QStringList timedScenes() const; // every scene with a date

    // takes the last change back (in this window; a file that another device changed since is left as it is)
    bool canUndo() const { return m_undoAt > 0; }
    bool canRedo() const { return m_undoAt < m_undo.size(); }
    QString undoText() const { return canUndo() ? m_undo.at(m_undoAt - 1).text : QString(); }
    QString redoText() const { return canRedo() ? m_undo.at(m_undoAt).text : QString(); }
    void undo();
    void redo();

    // writes what waits now; false = something could not be written (it stays, and is tried again)
    bool flush(QString *error = nullptr);
    bool isDirty() const { return !m_dirty.isEmpty(); }
    // File > Save As: what waits goes into the new project's folder only
    bool writeInto(const QString &folder, QString *error) const;
    void forgetUnsaved();
    // Live Sync: another device changed these files of the project (own = they are changes of this window that are in the folder now; in a
    // shared project what is written gets there only when the host has it). What was changed here meanwhile in other places of the same
    // file stays and is written again; a note that both changed keeps both texts; of another value (a date) the other device's stands, and
    // Live Sync keeps this one as a draft.
    void readAgain(const QStringList &files, bool own = false);
    // a copy of what is not written yet, for an emergency copy
    int writeUnsaved(const QString &dir, CopyTally *tally) const;

    // a document was deleted for good: nothing is written for it any more
    void forget(const QString &document);

    // "who-appears", "plot-grid", "story-timeline": the folder's name in tooldata/; false for another tool's
    static QString folderOf(Part part);
    static bool partOf(const QString &folder, Part *part);
    static QString partName(Part part); // for a message: "Plot Grid"
    // the files of these documents, relative to the project (a document deleted for good takes them along)
    static QStringList filesOf(const QString &document);

signals:
    void changed(qb::story::Part part);
    void undoChanged();
    void saveFailed(const QString &error);

private:
    explicit Board(Project *project);
    struct Change {
        QString file;
        QJsonObject before, after;
    };
    struct Step {
        QString text;
        QList<Change> changes;
    };
    void need(Part part) const;
    void load(Part part);
    void parse(const QString &file);      // the lists below, from m_files
    void sortLines() const;
    void apply(const QString &file, const QJsonObject &o);
    bool takeOther(const QString &file, QSet<int> *parts);
    void change(const QString &text, const QList<Change> &changes);
    Change changeOf(const QString &file, const std::function<void(QJsonObject &)> &fn) const;
    void step(const Step &s, bool back);
    void noteDirty();
    QPointer<Project> m_project;
    bool m_loaded[3] = {false, false, false};
    QHash<QString, QJsonObject> m_files; // path below the project -> its content
    QHash<QString, QJsonObject> m_known; // ... as it lies in the folder, as far as this window knows
    QHash<QString, QList<QJsonObject>> m_sent; // ... and what it wrote that the host has not told of yet, the oldest first (shared projects)
    QSet<QString> m_dirty;
    QStringList m_taken; // copies of a sync program whose notes are in the board now
    QHash<QString, QHash<QString, Mark>> m_marks; // scene -> object -> mark
    QHash<QString, NameRules> m_rules;
    QHash<QString, PlotLine> m_lines;
    mutable QList<PlotLine> m_sorted;
    mutable bool m_sortedValid = false;
    QHash<QString, QHash<QString, QString>> m_notes; // scene -> line -> text
    QHash<QString, SceneTime> m_times;
    Calendar m_calendar;
    QList<Step> m_undo;
    int m_undoAt = 0;
    QTimer m_write;
    bool m_told = false;
};

// ---- the order of the story

enum class Told { InOrder, Back, Ahead }; // Back: told later than it happens (a flashback); Ahead: told before its time

struct Placed {
    QString scene;
    int number = 0;
    qint64 day = 0;
    int minute = -1;      // for the order; -1 = no time is known
    bool exact = false;   // a time of the clock, or a span of whole days
    bool spans = false;   // `from` and `to` can be compared with others
    qint64 from = 0, to = 0; // minutes since day 0
    Told told = Told::InOrder;
};
// the scenes with a date, in the order in which they happen
QList<Placed> storyOrder(const QList<Row> &rows, const Board &board);

struct Clash {
    QString object, a, b;  // a: the scene that comes first in the book
    bool exact = false;    // the times overlap by the clock; else: the same part of the day
    bool fine = false;     // the writer said that it is right
    QStringList placesA, placesB;
};
// Who is in two places at the same time. who: the characters of a scene; where: its places; near: whether two places belong together (one lies
// in the other). Two scenes of which one names no place count, too: the writer decides.
QList<Clash> clashes(const QList<Placed> &order, const Board &board, const std::function<QStringList(const QString &)> &who,
                     const std::function<QStringList(const QString &)> &where, const std::function<bool(const QString &, const QString &)> &near);

} // namespace story
} // namespace qb
