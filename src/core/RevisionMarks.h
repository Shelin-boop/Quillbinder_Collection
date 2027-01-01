#pragma once
// 0.116.0 (the revision pass): the marks a writer makes on the finished pages. Each mark is an item of a to-do list: a passage of a
// document (or its title), a kind, a note, perhaps a few lines written by hand. A mark never changes the text.
//
// Stored in the project folder, one small file for each mark: tooldata/revision/<id>.json. Live Sync, the encryption, backups, Save As
// and the Scrivener format carry that folder since 0.113.0, also where a program does not know the marks. Nothing is written before the
// first mark.
//
// How a mark stays at its passage: while the document is in memory its two ends move with every change of the text. In the file stand
// the passage, a few words before and after it, and its position; from them it is found again after a change that was made elsewhere
// (another device, another program, a snapshot). A mark whose passage is not found stays in the list and says so.
//
// The file of a mark is written again only after the text was changed HERE, and only when the file would not lead to the right place any
// more: a device that merely receives a changed text never writes, so two devices cannot answer each other for ever.
#include "core/ProjectTypes.h"

#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <optional>

class QTextDocument;

namespace qb {
class Project;

namespace revision {

enum class Kind { Mark, Rewrite, Cut, Check, Idea };
QList<Kind> allKinds();
QString kindKey(Kind k);              // the word in the file
Kind kindFromKey(const QString &key); // (a kind of a later version: Mark)
QString kindName(Kind k);
QColor kindColor(Kind k, bool dark = false); // behind the text
QColor kindLine(Kind k);              // the mark's line and its sign in the list

// Where a passage is, as it stands in the file
struct Anchor {
    QString passage;
    QString before, after;            // up to kContext characters around it
    int start = 0, end = 0;           // in the document's plain text
};
constexpr int kContext = 48;
constexpr int kLongestPassage = 20000;
Anchor anchorAt(const QString &text, int start, int end);

struct Place {
    enum How {
        Exact,   // the same words
        Changed, // the passage was rewritten, its place is known
        Gone     // not there any more; start: about where it stood, -1 when that is not known either
    };
    How how = Gone;
    int start = -1, end = -1;
};
// Finds a passage in a text that may have changed in the meantime. `strict`: only the same words, and only when they are surely the
// ones (for the search in other documents)
Place find(const QString &text, const Anchor &a, bool strict = false);

struct Mark {
    QString id;
    Kind kind = Kind::Mark;
    QString note;
    QJsonObject ink;                  // {"w", "h", "strokes"}: a note written by hand
    QString document;
    bool title = false;               // the document's title, not its text
    Anchor at;                        // as it is now
    QString original;                 // the passage as it was when the mark was made
    QDateTime created;
    bool done = false;
    QDateTime doneAt;
    QJsonObject other;                // what a later version wrote; kept

    // not in the file
    bool gone = false;                // the passage was not found (see `find`)
    bool rewritten() const { return !title && at.passage != original; }
    QByteArray toJson() const;
    static std::optional<Mark> fromJson(const QByteArray &json);
};

class Marks : public QObject
{
    Q_OBJECT
public:
    explicit Marks(Project *project);
    ~Marks() override;
    static QString folderOf(const QString &projectFolder); // ".../tooldata/revision"
    static bool anyIn(const QString &projectFolder);       // whether the project has marks (without reading them)

    QList<Mark> all() const;
    const Mark *mark(const QString &id) const;
    int count() const { return int(m_marks.size()); }
    int openCount() const;
    QStringList unreadable() const { return m_unreadable; } // files that are damaged: they stay as they are
    // The ids in the order of the book: the Draft as it stands in the binder, then the other documents, then what lies in the Trash
    // or is not in the project any more. In a document the title first, then by place
    QStringList inOrder() const;
    enum class Home { Draft, Elsewhere, Trash, Nowhere };
    Home homeOf(const Mark &m) const;

    // "" when marks can be made and changed now, else why not (a shared project this device may only read)
    QString whyNot() const;

    // ---- changes, each one step that can be taken back
    QStringList add(const QList<Mark> &marks); // document, title, at (from the text the pages were made of), kind; the ids
    bool change(const QString &id, const std::function<void(Mark &)> &how, const QString &what);
    bool setDone(const QString &id, bool done);
    int remove(const QStringList &ids, const QString &what = QString());
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString undoText() const { return m_undo.isEmpty() ? QString() : m_undo.last().what; }
    QString redoText() const { return m_redo.isEmpty() ? QString() : m_redo.last().what; }
    void undo();
    void redo();

    // Writes what waits (the places that moved). False with the reason when a file could not be written; it is tried again
    bool flush(QString *error = nullptr);
    bool isDirty() const { return !m_unwritten.isEmpty() || !m_unremoved.isEmpty(); }
    // What is not in the project's files yet, as the files they would be, under `dir` (the emergency copy, Save As)
    void writeUnsaved(const QString &dir, CopyTally *tally) const;
    // Files written or removed in the project's folder (Live Sync): read again. names: only these ("<id>.json"), empty: all
    void readAgain(const QStringList &names = {});
    // Looks for passages that are gone in all documents of the project, one document at a time beside the window's work
    void lookEverywhere();
    void setWriteDelay(int ms) { m_writeTimer.setInterval(ms); } // (the checks)

signals:
    void changed();                     // marks were made, changed, removed, or found somewhere else
    void moved(const QString &document); // the places in this document are new
    void failed(const QString &error);  // a file could not be written (once until one is written again)

private:
    struct Live {                       // a document in memory that has marks
        QPointer<QTextDocument> doc;
        QMetaObject::Connection changes, changed;
        int characters = 0;             // its length after the last change
        bool told = false;              // onChange() has seen the change that contentsChanged() tells next
        bool paused = false;            // reload() fills it
    };
    struct Extra {                      // beside a mark, never in the file
        QByteArray written;             // the file's content as read or written last
        // In a project that is shared, a file written here is in the folder only when the host has taken it (collab/Gate.h). Until then the
        // folder shows an older state, which must not take the place of what the writer sees. Nothing (a null array) stands for "no file".
        QByteArray folder;              // the file in the folder as it was seen last
        QList<QByteArray> sent;         // what was written or removed here since, and is not seen in the folder yet
        bool touched = false;           // the text around it changed
        bool retype = false;            // the passage was replaced: what is typed here now belongs to it
        QString lost;                   // the passage before it was deleted
    };
    struct Step {
        struct One {
            QString id;
            std::optional<Mark> before, after;
        };
        QString what;
        QList<One> marks;
    };

    void load(bool again, const QStringList &names = {});
    static bool isNews(Extra &x, const QByteArray &inFolder);
    bool isShared() const;
    void forget(const QString &id);     // the mark goes; what is known of its file is kept
    bool write(const QString &id, QString *error = nullptr);
    bool removeFile(const QString &id, QString *error = nullptr);
    void noteFailure(const QString &error);
    void follow(const QString &document);
    void onLoaded(const QString &document);
    void onEdited(const QString &document);
    void onChange(const QString &document, int pos, int removed, int added);
    void locate(const QString &document);
    bool locate(Mark &m, const QString &text);
    void tellMoved(const QString &document);
    void lookIn(const QSet<QString> &documents);
    bool isHomeless(const Mark &m) const;
    void apply(const Step &s, bool forward);
    void push(const Step &s);
    QString pathOf(const QString &id) const;
    Anchor anchorNow(const Mark &m, const QString &text) const;

    Project *m_project;
    QHash<QString, Mark> m_marks;
    QHash<QString, Extra> m_extra;
    QHash<QString, Extra> m_removed;    // the marks removed here in this session
    QHash<QString, Live> m_live;
    QSet<QString> m_local;              // documents whose text was changed here, in this session
    QSet<QString> m_lookIn;             // documents that got text a moment ago
    QStringList m_everywhere;           // lookEverywhere(): the documents still to look at
    QSet<QString> m_unwritten;          // marks whose file is not as it should be
    QSet<QString> m_unremoved;
    QSet<QString> m_toldMoved;
    QStringList m_unreadable;
    QList<Step> m_undo, m_redo;
    QTimer m_writeTimer, m_lookTimer, m_everywhereTimer, m_movedTimer;
    bool m_toldFailure = false;
    bool m_newlyGone = false;           // a passage has gone since the last look for it
};

} // namespace revision
} // namespace qb
