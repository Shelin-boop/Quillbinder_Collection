#pragma once
// A save that lands as a whole (0.65.0, external audit of 2026-11-10, F19).
//
// Before 0.65 every file of a save (texts, notes, pictures, the Objects sheet, the project file) was
// replaced on its own: each file was safe, but a save cut off in the middle left some files of the new
// state beside others of the old one. Now a save first writes every new file under a temporary name
// beside its target ("<file>.qbstage", synced), then a journal that lists them (settings/journal.json:
// for each file its target, the SHA-256 of the new and of the replaced content, its title and its place
// in the binder), and only then renames them over their targets and removes the journal.
//
// At the next opening, `recover()` looks for a journal: its files are put in place (when the target is
// still the version the save replaced), or kept as copies in settings/conflicts (when something else
// changed the target meanwhile). Temporary files without a journal belong to a save that was cut off
// before it was complete: they are removed, and the project stays as it was at the save before.
//
// A save of one file needs no journal: the rename alone is all or nothing.
#include "core/collab/Capture.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace qb {
namespace collab {
class Follower;
}
namespace savebatch {

// Why a waiting file carries its target's name and a fixed ending: docs/design-decisions.md, entry 1.
constexpr const char *kStageSuffix = ".qbstage";

// A file name of a save in progress (never read as project data, never backed up)
bool isStaged(const QString &fileName);
// 0.93.0: the temporary files of earlier saves that Batch::stage moved into settings/conflicts since the last call (the
// save tells them once)
QStringList takeKeptAside();
// 0.70.0: a folder's entries (a new or renamed file in it) reach the disk (POSIX; nothing elsewhere)
void syncDir(const QString &dir);
// 0.93.0: false when the drive reported an error for the folder (not for a file system that cannot sync); number: errno
bool syncDirChecked(const QString &dir, int *number = nullptr);

class Batch
{
public:
    // folder: the project folder (journal paths are relative to it); journal: the journal's file
    Batch(const QString &folder, const QString &journal);
    ~Batch(); // a batch that was not committed is dropped: its temporary files go
    Batch(const Batch &) = delete;
    Batch &operator=(const Batch &) = delete;

    // The new content of `target`, written beside it and synced. False with a reason (nothing changed).
    bool stage(const QString &target, const QByteArray &data, const QString &title, const QString &place,
               QString *error);
    // 0.100.0 (AU-25): the same with the content of an existing file, copied in pieces (nothing big is held whole in memory)
    // asStored: the content already is what the file holds on disk (an encrypted project's file as its host stores it): it is
    // never sealed again
    bool stageFile(const QString &target, const QString &source, const QString &title, const QString &place, QString *error,
                   bool asStored = false);
    // Runs after the commit put every file in place (marks cleared, stamps taken)
    void after(std::function<void()> done);
    // 0.93.0: runs once every file is in place, also when the folders' sync then reports an error (stamps, what was read,
    // sha: they record what is on disk); `after` steps are the "counts as saved" ones and run only after a good sync
    void afterPlaced(std::function<void()> placed);
    // 0.93.0: every rename is done (the files are in place), whatever the sync said
    bool placed() const { return m_placedAll; }
    int size() const { return m_items.size() + int(m_captured.size()); }
    // 0.99.0 (Live Sync): how many of the files were captured for a follower (nothing of them is on disk)
    int capturedCount() const { return int(m_captured.size()); }
    QString folder() const { return m_folder; }
    bool contains(const QString &target) const;

    // Journal (2 files or more), renames, journal removed, the `after` steps. False: nothing was renamed when
    // the journal could not be written; when a rename failed, the journal stays for the next opening.
    bool commit(QString *error);
    void drop();

private:
    bool stageImpl(const QString &target, const QByteArray &data, const QString &source, const QString &title, const QString &place, QString *error,
                   bool asStored, bool sealFromFile = false);
    struct Item {
        QString target, staged, title, place;
        QByteArray sha, before;
        qint64 size = 0;
    };
    QString m_folder, m_journal;
    QVector<Item> m_items;
    // 0.99.0 (Live Sync): the files of a follower's folder: kept (plain) until the commit hands them to its capture
    collab::Follower *m_follower = nullptr;
    QList<collab::FileChange> m_captured;
    QVector<std::function<void()>> m_after;
    QVector<std::function<void()>> m_placedSteps;
    bool m_placedAll = false;
    bool m_done = false;
    bool m_journalWritten = false; // its temporary files belong to the journal now: recover() handles them
};

// The batch of the save that runs now (nullptr outside a save; one at a time, main thread only)
Batch *current();

class Scope
{
public:
    explicit Scope(Batch *b);
    ~Scope();

private:
    Batch *m_prev;
};

// Writes `data` to `path`: into the running batch when there is one, else at once (QSaveFile, checked).
// `done` runs once the file is in place (at once, or after the batch's commit).
bool put(const QString &path, const QByteArray &data, QString *error, const QString &title = QString(),
         const QString &place = QString(), std::function<void()> done = nullptr,
         std::function<void()> placed = nullptr);
// 0.93.0: before the first save of a project: one checked sync of its folder. A file system that answers it with an
// error is remembered (by device) as "cannot sync folders": no later sync of a folder on it is checked (a FUSE file
// system that does not implement it). True: it works (or cannot be told).
bool probeFolderSync(const QString &folder);

// Replaces `to` with `from` in one step (POSIX rename; MoveFileEx on Windows)
bool replace(const QString &from, const QString &to);

// 0.93.0: removes the temporary files of Qt's QSaveFile ("<file>.XXXXXX", six letters or digits after a name that ends in a
// file type this program writes) that a crash or a power failure left in `folder` and below, when they are older than
// `minAge` seconds (a younger one may be a write that is running, on another computer too). Returns how many went.
// Nothing else is touched: a file counts only when the name before the six characters is a file's own (".json",
// ".md", ".rtf" ...).
int removeSaveLeftovers(const QString &folder, int minAge = 600);

struct Recovery {
    QStringList finished; // put in place now: "title (file)"
    QStringList kept;     // the target had changed: the new version kept as a copy
    QStringList lost;     // listed in the journal, but the temporary file was not there
    int dropped = 0;      // temporary files of a save cut off before its journal
    // 0.81.1 (audit of 0.81.0, F-03): the journal could not be read (why): it is not known which files of its save
    // were in place, so nothing was put in place or deleted; the journal and the files its save had staged were moved
    // into keptIn (keptFiles of them), or left where they were (keptFailed)
    QString unreadable;
    QString keptIn;
    int keptFiles = 0;
    bool keptFailed = false;
    // 0.81.1 (F-03): the journal of another computer's save that began less than kOtherSaveWait ago (it may still be
    // running there, or its files still arriving through a sync folder): nothing was touched, and the project is not
    // saved here until it is gone or old enough
    QString otherDevice;
    QString otherSince; // when it began, local time
    bool waiting() const { return !otherSince.isEmpty(); }
    // 0.93.0: every file of the journal is in place, but the drive still reports an error for a folder: the journal stays
    QString syncFailed;
    bool any() const
    {
        return !finished.isEmpty() || !kept.isEmpty() || !lost.isEmpty() || dropped > 0 || !unreadable.isEmpty() || waiting() || !syncFailed.isEmpty();
    }
    QString text() const; // for the writer
};

// 0.81.1 (F-03): how long the save journal of another computer is left alone (seconds; as a lock counts as fresh)
constexpr qint64 kOtherSaveWait = 15 * 60;

// At opening, before anything is read (also after a failed commit in this session). 0.81.1 (audit of 0.81.0, F-03):
// a journal that cannot be read is kept with the files of its save (before, the journal and those files were deleted
// and the notice said the project was as at the save before); a journal of another computer (its "key") is acted on
// only once it is kOtherSaveWait old.
Recovery recover(const QString &folder, const QString &journal, const QString &settingsDir);

} // namespace savebatch
} // namespace qb
