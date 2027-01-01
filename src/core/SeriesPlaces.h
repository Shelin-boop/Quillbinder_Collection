#pragma once
// Where the books of a series lie on this device, and the comparing with them (0.116.0; core/Series.h has the rest).
//
// The list is this device's own (series-books.json in the program's data folder), never a part of a project: it holds paths. A book comes into
// it when it is opened here. Comparing reads the other books in a thread of its own and writes only into the open one: after the opening, and
// when the writer comes back to the window. There is no timer, and nothing watches the folders.
#include "core/Series.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>

class QThread;

namespace qb {
class Project;

namespace series {

struct Place {
    QString series, book; // ids
    QString seriesTitle, title;
    QString folder;       // the project's folder (of a project in Scrivener format: its working copy)
    QString file;         // what the writer knows it by
    bool replaced = false; // a copy of the book in another folder counts in its place
};

namespace places {
QList<Place> all();
void note(const Place &p); // opened here: a place of this book whose folder is gone goes
void setReplaced(const QString &folder, bool on);
void forget(const QString &folder);
bool same(const QString &folderA, const QString &folderB);
// The folder is on another computer (Windows: \\nas\books, or a drive letter that stands for it). A look at it can take many seconds when that computer is
// off or this one is somewhere else, so the window never looks there: the thread does. Asks neither a disk nor the network.
bool onNetwork(const QString &folder);
struct Hooks { // (for the tests: a computer that does not answer)
    std::function<bool(const QString &)> there, onNetwork;
};
Hooks &hooks();
} // namespace places

struct BookState {
    QString book;
    QString folder; // "" = not known on this device
    Peer::Problem problem = Peer::NotThere;
    bool asksPlain = false; // it is encrypted, this book is not, and the writer has not said yes
    QDateTime compared;     // the last time it was read (invalid: not yet)
};

class Exchange : public QObject
{
    Q_OBJECT
public:
    explicit Exchange(Project *project, QObject *parent = nullptr);
    ~Exchange() override;
    World *world() const;
    // the project is open: notes its place, looks for a copy of the same book, and compares after a moment
    void begin(int delayMs = 1500);
    void soon();       // the writer came back to the window: compares unless it was done just now
    void compareNow(); // at once
    bool busy() const { return m_thread != nullptr; }
    BookState stateOf(const QString &book) const;
    // another folder with the same book ("" = none)
    QString copyAt() const { return m_copy; }
    enum class Copy { ThisOne, Further, Neither };
    void decideCopy(Copy what);
    // the writer shows where a book lies. False with the reason.
    bool setPlace(const QString &book, const QString &folder, QString *error);
    void noteHere(); // (a title that changed, a series that began)

signals:
    void news(const qb::series::News &news);
    void compared();
    void copyFound(const QString &folder);

private:
    struct Work;
    void look();
    void start(const std::shared_ptr<Work> &work);
    void finish();
    QPointer<Project> m_project;
    QTimer m_timer;
    QThread *m_thread = nullptr;
    std::shared_ptr<Work> m_work;
    News m_news;
    bool m_again = false;
    QElapsedTimer m_last;
    QString m_copy;
    QStringList m_far;     // other folders with this same book, on another computer: looked at with the first comparison
    bool m_notHere = false; // one of them counted in this one's place when the book was open last
    QHash<QString, Stamps> m_known;      // folder -> the files read there
    QHash<QString, BookState> m_states;  // book -> how it went
    QSet<QString> m_asked;               // folders whose key was asked for in this run
};

} // namespace series
} // namespace qb
