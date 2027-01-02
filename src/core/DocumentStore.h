#pragma once
#include "core/PageSetup.h"
#include "core/ProjectTypes.h"
#include "core/SyncSafety.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <functional>

class QTextDocument;
class QImage;

namespace qb {

class BinderItem;
class Project;
namespace styles {
struct Changes;
}

// Owns the QTextDocuments of a project. Documents are loaded lazily and
// shared by every view that shows them (editors, combined text, quick
// reference panels), so edits appear everywhere at once.
class DocumentStore : public QObject
{
    Q_OBJECT
public:
    // 0.99.0 (audit AU-01): asks for the passphrase when a read finds the key locked (the window sets it; true = unlocked)
    static void setUnlockHandler(std::function<bool(const QString &folder)> handler);
    static QString lockedKeyText();
    explicit DocumentStore(Project *project);
    ~DocumentStore() override;

    QTextDocument *text(const QString &id);
    QTextDocument *notes(const QString &id);
    QTextDocument *projectNotes();
    QTextDocument *loadedText(const QString &id) const;
    QList<QTextDocument *> loadedDocuments() const; // 0.111.0: every text and notes in memory

    // 0.93.0 (to-do item 39): documents that are not shown are unloaded (their layout and memory go; the file is read again
    // when one is shown again). The window tells which documents are shown (an editor of any kind has them); without it
    // nothing is unloaded (Android, the tests that have no window). The probe returns false when it cannot say now
    // (a dialog is open).
    using ShownProbe = std::function<bool(QSet<const QTextDocument *> *shown)>;
    void setShownProbe(ShownProbe probe) { m_probe = std::move(probe); }
    // Unloads every text and notes that is not shown, has no unsaved change and no undo or redo step, except the `keep`
    // used last; how many were unloaded. Called by the store itself a moment after a document was read.
    int unloadUnused(int keep = kKeepLoaded);
    // arms the unloading (after a save that cleared the unsaved marks, when more than kKeepLoaded are held)
    void armUnloading();
    int comparesDone() const { return m_compares; } // how often an unsaved-looking document was compared with its file (tests)
    int loadedCount() const { return int(m_entries.size()); }
    static constexpr int kKeepLoaded = 8;
    static constexpr int kKeptMax = 512 * 1024; // a document whose file is larger is not unloaded
    // While one is alive nothing is unloaded (a long job that keeps documents in hand and runs the event loop)
    struct Hold {
        Hold() { ++s_hold; }
        ~Hold() { --s_hold; }
        Hold(const Hold &) = delete;
        Hold &operator=(const Hold &) = delete;
    };

    bool hasDirty() const;
    bool hasDirty(const QString &id) const; // (0.111.0) the text or the notes of this document
    // the titles of the documents with changes not saved, at most `max` (0.70.0, for the failed-save notice)
    QStringList dirtyTitles(int max = 8) const;
    // 0.70.0 (audit A U-03): the pictures named by the text of `namesIn`, looked up in `from` (its resources or its
    // folder), become resources of `to` under the names `to` looks them up by, so that its next save writes them
    // into its own folder (text moved between documents: Merge, Split, templates)
    static void carryPictures(const QTextDocument *namesIn, const QTextDocument *from, QTextDocument *to);
    // 0.65.0: every text and notes not saved yet, as RTF files (pictures inside) into `dir`; how many were written
    // 0.93.0: every file counted in `tally` (wanted, written, missing with the reason); returns how many were written
    int writeUnsaved(const QString &dir, QString *error = nullptr, CopyTally *tally = nullptr);
    bool saveDirty(QString *error);
    // 0.93.0 (File > Save As): every text and notes not saved yet is written into the project folder `folder` (a copy of
    // the project's folder) in the project's storage format; nothing is written into the project's own folder. The
    // entries stay unsaved.
    bool writeDirtyInto(const QString &folder, QString *error);
    bool saveDocument(const QString &id, QString *error = nullptr);

    QString plainText(const QString &id);
    QString notesPlainText(const QString &id);
    // 0.106.0 (item 253, Co-Op): a document that a watcher sees written live is counted from the live text, at most once a
    // second (kLiveCountMs). The counts are shown (the editor's foot and its target, Composition Mode) but not kept: the item's
    // own counts come with the writer's commit; reading the document from its file or counting it anew here drops them.
    int wordsShown(const BinderItem *item) const;
    int charsShown(const BinderItem *item) const;
    bool hasLiveCounts(const QString &id) const { return m_live.contains(id); }
    static constexpr int kLiveCountMs = 1000;
    void invalidatePlain(const QString &id) { dropPlain(id); }
    // 0.93.1 (to-do item 45): the plain texts kept for search and the counts are bounded by their characters (about
    // 8 MB at the default); past the bound a plain text is read from its file each time it is asked for and not kept.
    void setPlainCacheBudget(qint64 characters) { m_plainBudget = characters; }
    qint64 plainCacheCharacters() const { return m_plainChars; }
    int plainCacheCount() const { return int(m_plainCache.size()); }
    static constexpr qint64 kPlainCacheBudget = 4000000;

    // file level operations
    QString textPath(const QString &id) const;
    QString notesPath(const QString &id) const;
    QString extension() const;
    void removeDocument(const QString &id);
    // 0.81.0: the two halves of removeDocument: out of the memory (nothing written for it any more), and its files
    void forgetDocument(const QString &id);
    void removeDocumentFiles(const QString &id);
    // 0.65.0 (audit F06): false with a reason when the source could not be saved or its files not copied
    bool copyDocument(const QString &fromId, const QString &toId, QString *error = nullptr);
    // Replace the content of a document (import, templates, split/merge).
    void setContent(const QString &id, const QTextDocument *source);
    void setNotesContent(const QString &id, const QTextDocument *source);

    // Serialize / deserialize in the project storage format (snapshots). 0.81.1 (audit of 0.81.0, F-02): `notes` says
    // whose pictures `doc` holds (the text's or the notes'), so that a picture written once is found again
    QByteArray serialize(const QString &id, const QTextDocument *doc, bool notes = false);
    // 0.65.0 (audit F04): why the last serialize could not write a picture of the text ("" when it could)
    QString serializeError() const { return m_serializeError; }
    // the document's title and its place in the binder ("Draft / Part One"), for the save journal (0.65.0)
    QString titleOf(const QString &id) const;
    QString placeOf(const QString &id) const;
    void deserialize(const QString &id, const QByteArray &data, QTextDocument *doc, bool rtf);

    QString importImage(const QString &id, const QString &filePath);
    QString importImage(const QString &id, const QImage &img);

    double zoom() const { return m_zoom; }
    void setZoom(double z);
    // Notes (document notes and project notes) have a zoom of their own since
    // 0.21: they are shown in the inspector, whose zoom is set apart from the
    // editors' (Ctrl+mouse wheel over the inspector). The text documents keep zoom().
    double notesZoom() const { return m_notesZoom; }
    void setNotesZoom(double z);
    // Page view: all texts of the project are shown on pages (not notes, not
    // composition mode, which suspends it while it is open).
    bool pageView() const { return m_pageView && m_pageViewSuspended == 0; }
    bool pageViewSetting() const { return m_pageView; }
    void setPageView(bool on);
    void suspendPageView(bool on);
    PageSetup pageSetup() const { return m_pageSetup; }
    void setPageSetup(const PageSetup &s);
    PageMetrics pageMetrics() const { return PageMetrics::from(m_pageSetup, m_zoom); }
    void applyFormatting();
    bool convertStorage(StorageFormat to, QString *error);
    // The project's styles change from those of oldF to those of newF: give
    // every text of the project the new formatting and style names. Leaves
    // the project with newF.
    bool restyleAll(const Formatting &oldF, const Formatting &newF, const styles::Changes &changes,
                    const std::function<bool(int, int)> &progress, QString *error);

    // Change a text of the project where it is: in the shared document if it
    // is open somewhere (the change can be undone there), otherwise in a copy
    // read from its file, which is written back if op changed it. Returns what
    // op returned (the number of changes), -1 if the file could not be written.
    int editStored(const QString &id, bool notes, const std::function<int(QTextDocument *)> &op, QString *error = nullptr);

    // typed: a text typed or pasted (not a replacement as a whole); a rise of more than 200 words by one recount is
    // a paste or an insertion and is not counted as written in the session (0.94.0, item 73)
    void recount(const QString &id, bool typed = false);
    void flushCounts(); // the counts that are pending now
    void recountAll();

    // The text (or notes) of this document could not be read: it must not be edited. Also a text
    // whose file has not arrived yet (0.64: the project file says the document has text, but its
    // file is missing: most likely the sync program is not finished).
    bool isUnreadable(const QString &id, bool notes = false) const { return m_unreadable.contains(keyFor(id, notes)); }
    bool isMissing(const QString &id) const { return m_missing.contains(id); }
    // 0.70.0: the file is there and was read, but it is damaged or in another character encoding: shown as read,
    // read-only, never written
    bool isDamaged(const QString &id, bool notes = false) const { return m_damaged.contains(keyFor(id, notes)); }
    // 0.81.1 (audit of 0.81.0, F-01): why a command must not change the text (or notes) of this document, as a part
    // of a sentence ("its file cannot be read"); "" when it may. Only documents read so far are known.
    // 0.99.0 (Live Sync): also the follower's reasons ("it is being edited on <device>", "this device has read-only access
    // to the project"; collab::Follower::whyNotEditable), checked first, for every document, read or not
    QString whyNotEditable(const QString &id, bool notes = false) const;
    // 0.99.0 (Live Sync): the text and the notes of a document whose files were changed elsewhere are read again into the
    // documents already loaded (the same QTextDocument objects, so every editor keeps showing them); a document that is
    // not loaded just forgets what it kept. A document with unsaved changes here is never overwritten: it is skipped and
    // false is returned for it. aboutToReload / reloaded surround the change, so that an editor can note its cursor and
    // scroll position and put them back (clamped to the new length). True when nothing was skipped.
    bool reload(const QString &id);
    // 0.105.0 (item 250, Co-Op): a watcher's copy of a document takes the writer's live edits (positions in its raw text: one
    // character per cursor position) without becoming a change of its own: nothing is saved, no undo step is made, and the next
    // reload() is not held up by it. False when the text is not loaded or has unsaved changes here, or an edit does not fit.
    bool applyLive(const QString &id, const QList<QPair<int, QPair<int, QString>>> &edits);
    // the raw text of a loaded document as the live edits count it ("" when it is not loaded)
    static QString rawText(const QTextDocument *doc);
    // 0.81.1 (F-01, Roll Back): a damaged text becomes editable again; its damaged file is kept as a copy in
    // settings/conflicts first (*copy). False with a reason when the copy could not be made, or when the file was
    // not read at all (cannot be read, has not arrived): such a text stays read-only.
    bool releaseDamaged(const QString &id, bool notes, QString *copy, QString *error);
    // 0.81.1 (F-01): the titles of the documents editStored and restyleAll left as they were because their file
    // cannot be read, since the last call
    QStringList takeSkippedUnreadable();
    // Documents the project file lists with text whose text file is not there (0.64; a project in
    // Scrivener format: none, its working copy is on this computer).
    QStringList textsNotArrived() const;

signals:
    // Emitted right before a shared document is deleted (project closed,
    // document removed): editors showing it must let go of it.
    void aboutToDeleteDocument(QTextDocument *doc);
    void textEdited(const QString &id);
    // 0.116.0 (the revision pass): a text was read into memory; a text was replaced as a whole by a command (Split, Merge, a template)
    void textLoaded(const QString &id);
    void contentSet(const QString &id);
    void countsUpdated(const QString &id);
    void zoomChanged(double zoom);
    void notesZoomChanged(double zoom);
    // page view switched on or off, or other paper / margins
    void pageViewChanged();
    // A text file that is there but cannot be read (permissions, a drive that went
    // away): the document is shown empty and is never saved over the file (0.20).
    void unreadableFile(const QString &id, bool notes, const QString &path, const QString &error);
    // 0.64: the project file lists text for this document, but its file is not there (yet): shown
    // empty, cannot be edited, never written, until the project is opened again.
    void missingFile(const QString &id, const QString &path);
    // 0.70.0 (audit A F-04, F-05): the file is damaged (RTF) or not in UTF-8 (Markdown): shown as well as it
    // could be read, read-only, and never written over
    void damagedFile(const QString &id, bool notes, const QString &path, const QString &why);
    // 0.70.0 (audit B F-4): the text holds control characters, which are left out when it is stored (once per document)
    void charactersLeftOut(const QString &id, bool notes, int count);
    // 0.81.1 (audit of 0.81.0, F-01): a text that was read-only because its file was damaged can be edited again
    void editableAgain(const QString &id, bool notes);
    // 0.99.0 (Live Sync): around reload()
    void aboutToReload(const QString &id, bool notes);
    void reloaded(const QString &id, bool notes);
    // 0.81.1 (F-01): a document whose file cannot be read was changed in memory all the same (by a command that does
    // not ask first). Its file is not written over; the changed text was kept as an RTF file `copy` in
    // settings/conflicts ("" when that failed too: then it stays unsaved).
    void changeKeptAside(const QString &id, bool notes, const QString &copy);

private:
    static QString decodeStored(const QByteArray &data, QString *damage);
    struct Entry {
        QTextDocument *doc = nullptr;
        bool dirty = false;
        bool isNotes = false;
        QHash<QString, QString> savedImages; // resource name -> relative path
        syncsafe::Stamp stamp; // the file as read or last written here (0.64)
        // 0.64.1: the bytes as read or last written here, and whether they are RTF: tells a text
        // only shown here (marked as changed by showing it) from one the writer edited
        QByteArray read;
        bool readRtf = false;
        quint64 used = 0; // 0.93.0: the order the documents were asked for (the unloading keeps the last ones)
        quint64 changes = 0;           // 0.93.0: how often the document changed since it was read here
        quint64 comparedAt = ~quint64(0); // 0.93.0: `changes` when the unloading found it really changed (no new compare until it moves)
    };
    // the file of this entry was written by someone else: keep that version (0.64); false when
    // neither a copy nor a snapshot could be kept (0.64.1: then this one must not replace it)
    bool keepOtherVersion(const QString &id, bool notes, const QString &path);
    // what would be written is what was read (or last written) here: nothing was edited (0.64.1)
    bool sameAsRead(const QString &key, const Entry &e) const;
    mutable int m_compares = 0;
    bool m_unloadAgain = false;
    bool m_unloadRefused = false; // the last run could not say (a window is open, a nested event loop): again later
    // 0.93.0: what an unloaded document was read from, kept (up to kKeptMax bytes) for the case that its file cannot be
    // read when it is shown again and still looks as it did (a sync program or a scanner holds it for a moment)
    struct Kept {
        QByteArray bytes;
        bool rtf = false;
        syncsafe::Stamp stamp;
    };
    QHash<QString, Kept> m_kept;
    bool unchangedSinceRead(const QString &id, const Entry &e, const QByteArray &data);
    QTextDocument *load(const QString &id, bool notes);
    void readFile(const QString &id, bool notes, QTextDocument *doc, QByteArray *bytes = nullptr, bool *rtf = nullptr);
    bool writeEntry(const QString &key, Entry &e, QString *error);
    QString keyFor(const QString &id, bool notes) const { return notes ? QStringLiteral("n:") + id : id; }
    void preloadImages(QTextDocument *doc, const QString &dir);

    Project *m_project;
    QHash<QString, Entry> m_entries;
    ShownProbe m_probe;
    QTimer m_unloadTimer;
    quint64 m_useTick = 0;
    static int s_hold; // (defined once in DocumentStore.cpp: an inline member was each library's own on Android, where the suites are libraries)
    QSet<QString> m_unreadable; // keys of files that are there but could not be read
    QString m_serializeFolder;  // writeDirtyInto: pictures of a text go into this project folder
    QString m_serializeError;   // set by serialize when a picture could not be written (0.65.0)
    QSet<QString> m_missing;    // ids of texts whose file has not arrived (0.64)
    QSet<QString> m_toldControl; // keys told about control characters left out (0.70.0)
    QSet<QString> m_damaged;    // keys of files read but damaged or in another encoding (0.70.0)
    // 0.81.1 (audit of 0.81.0, F-01): an unreadable entry as it was read (written the way the store writes, with the
    // formatting and storage of that moment): a text only shown is told from one a command changed
    struct Shown {
        QByteArray bytes;
        Formatting formatting;
        StorageFormat storage = StorageFormat::Markdown;
    };
    QByteArray shownBytes(const QTextDocument *doc, const Formatting &f, StorageFormat storage) const;
    void noteSkipped(const QString &id, bool notes);
    QHash<QString, Shown> m_shown;
    QSet<QString> m_toldNotKept; // keys whose changed text could not be kept either (told once)
    QStringList m_skippedUnreadable;
    // 0.99.0: what a document's file holds now (writeEntry's comparisons)
    bool unsealAsking(const QString &path, QByteArray &data, QString *why);
    bool m_unlockDeclined = false;
    enum class DiskText { Read, Unreadable, Undecryptable };
    static DiskText diskText(const QString &path, QByteArray *bytes);
    QString m_reloadingKey; // 0.99.0: the document reload() is filling (its changes are no edits)
    QHash<QString, QString> m_plainCache;
    qint64 m_plainChars = 0;
    qint64 m_plainBudget = kPlainCacheBudget;
    void keepPlain(const QString &key, const QString &plain);
    void dropPlain(const QString &key);
    void clearPlain();
    QSet<QString> m_countPending;
    QTimer m_countTimer;
    QHash<QString, QPair<int, int>> m_live; // 0.106.0 (item 253): words and characters of the live text
    QSet<QString> m_livePending;
    QTimer m_liveTimer;
    qint64 m_liveLast = -1;
    void countLive();
    bool dropLive(const QString &id);
    double m_zoom = 1.0;
    double m_notesZoom = 1.0;
    // Android 0.112.0: in page view the letters have their size on the paper. A sheet, an indent and a picture have 96 pixels to an inch on every
    // system, the letters those that Qt counts (screenDpi, core/PageSetup.h), 72 on Android: there a page held a third more lines than on a PC.
    double textZoom() const { return pageView() ? m_zoom * 96.0 / screenDpi() : m_zoom; }
    double zoomFor(bool notes) const { return notes ? m_notesZoom : textZoom(); }
    void showTextZoom(); // the texts that are loaded get the size of textZoom()
    bool m_pageView = false;
    int m_pageViewSuspended = 0;
    PageSetup m_pageSetup;
};

// Convert a single file between Markdown and RTF (Tools menu).
// Converts between Markdown and RTF (decided by the file endings). With
// standardMarkdown, Markdown output separates paragraphs by blank lines
// (for other programs) instead of using the one-line-per-paragraph dialect.
bool convertFile(const QString &inPath, const QString &outPath, const Formatting &f, QString *error,
                 bool standardMarkdown = false);

} // namespace qb
