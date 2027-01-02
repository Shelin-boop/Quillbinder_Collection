#pragma once
#include <QMap>
#include "core/BinderItem.h"
#include "core/ProjectTypes.h"
#include "core/Pronunciation.h"
#include "core/SyncSafety.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include "core/Timing.h"
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <memory>

class QDomElement;

namespace qb {

class BinderModel;
class DocumentStore;
namespace collab {
class Follower;
}
namespace savebatch {
class Batch;
}
namespace objects {
class Store;
}
namespace revision {
class Marks;
}
namespace script {
struct Format;
}

class Project : public QObject
{
    Q_OBJECT
public:
    ~Project() override;

    // Creates "<parentDir>/<name>.quillbinder/<name>.qbx" with the three
    // special folders. Templates add their own structure afterwards.
    static std::unique_ptr<Project> create(const QString &parentDir, const QString &name, QString *error);
    // path may be the project folder or the .qbx file inside it
    // 0.99.0 (Live Sync): with a follower the project opens in follower mode (see setFollower): nothing that only the
    // authority does is done at the opening (the recovery of a cut-off save, the spare copy, the removal of leftovers),
    // and the writes of the window are captured, not written
    static std::unique_ptr<Project> open(const QString &path, QString *error = nullptr, collab::Follower *follower = nullptr);
    static QString resolveProjectFile(const QString &path);
    // 0.112.0: what a project is called where only its file is known (the recent projects, the other devices of Live Sync): as its file is. The
    // file of an encrypted project is "project.qbx" (0.109.0), and its folder has the name that the writer gave it.
    static QString nameOf(const QString &projectFile);

    bool save(QString *error = nullptr);
    // F1 (item 155, the Scrivener format): the same save, its files written by a thread of their own while this thread waits
    // with its events running (no input of the writer): the first save of a large project (a .scriv read again at its opening)
    // took more than 10 s on GitHub's Windows machines, and the window did not answer meanwhile. Outside the window's thread,
    // or when the save cannot be written elsewhere, it is save().
    bool saveInThread(QString *error = nullptr);
    // The save of the autosave timer (0.60.5): the same as save() for the texts and the
    // binder, but a project in Scrivener format gets only what changed (scrivener::sync,
    // quick), and a change of counts alone rewrites the project file at most once a minute.
    // Every other save (switching to another program, closing, File > Save) is a full save.
    bool autosave(QString *error = nullptr);
    // the binder or the project's settings changed since the .scrivx of a project in Scrivener
    // format was last written (0.60.5): set by markIndexDirty (not by a change of counts),
    // cleared by scrivener::write; a quick write leaves the .scrivx alone while it is false
    bool binderChangedSinceSync = true;
    bool saveIndex(QString *error = nullptr);
    // the project file as it is in memory (binder, titles, labels), as saveIndex writes it (0.93.0)
    QByteArray indexBytes();
    // 0.100.0 (item 132, Live Sync's host): writes the new counts and modified times of the given documents and today's line of the
    // writing history into the project file by changing those places of the bytes last read or written (no new build of the file,
    // no second read; an encrypted file is sealed as every write). False, with nothing written, when that is not safe (the binder
    // changed in memory, the file was changed elsewhere, ...): the caller saves in full then.
    bool patchIndexCounts(const QStringList &ids, QString *error = nullptr);
    // The same change, but only in memory (an encrypted project's file is sealed whole, which costs far more than the change): the
    // patched bytes become the staged state, the file on disk stays as it was until placeIndex puts a sealed copy of a staged state
    // there. stagedIndex() gives the state and the numbers placeIndex checks: a full save in between (another generation) or a newer
    // staged state (serial) make an older state lose.
    struct StagedIndex {
        QByteArray bytes;
        quint64 serial = 0;
        quint64 generation = 0;
    };
    bool stageIndexCounts(const QStringList &ids);
    bool hasStagedIndex() const { return m_indexStaged; }
    // keeps the project file's text in memory from now on (after every write too), so that the next patch needs no read and no
    // decryption; reads it once now. For the host's Project only (the bytes are as large as the file).
    bool primeIndexCache();
    StagedIndex stagedIndex() const;
    bool placeIndex(const StagedIndex &state, const QByteArray &sealed, const QByteArray &plainSha, QString *error = nullptr);
    QString indexFilePath() const;
    bool indexIsSealed() const;
    // Saves when no change came for the autosave delay, but at the latest
    // max(maxSaveWait, delay) after the first unsaved change (0.20: before, changes
    // that kept coming were never saved). 0.64: after max(gapAfter, delay) of changes that
    // keep coming, the first short gap (gapPause without a change, a breath between words)
    // saves too, so typing that goes on is saved about every 5 s without waiting for a pause.
    void scheduleSave();
    void setAutosaveDelay(int ms) { m_saveDelay = ms; m_saveTimer.setInterval(ms); }
    void setMaxSaveWait(int ms) { m_maxSaveWait = ms; }
    void setGapSave(int afterMs, int pauseMs) { m_gapSaveAfter = afterMs; m_gapTimer.setInterval(pauseMs); }
    int autosaveCount() const { return m_autosaves; }   // tests
    // (0.111.0) Whoever keeps this project decides when a save that came due by itself is written (the host of a shared project: every
    // write of the project file must be told to the other devices). Called in place of the save.
    void setTimedSave(std::function<void()> save) { m_timedSave = std::move(save); }
    // The automatic save writes in another thread (design decision 10; a window's own project, switched on by the window):
    // the changed documents and the project file are turned into bytes in the window's thread, and the writing (write, sync,
    // put in place) runs in a thread of its own, so a slow disk does not hold up typing. "Saved" comes when the files are on
    // the disk; a save due meanwhile waits and then takes the newest state. Every other save (File > Save, closing,
    // quitting, a backup, Save As) and every write outside a save wait for the write that runs first. Off for a shared
    // project and a project in Scrivener format.
    void setBackgroundWrites(bool on);
    bool backgroundWrites() const { return m_backgroundWrites; }
    bool writing() const { return m_write != nullptr || m_scrivWrite != nullptr; }   // a write of the automatic save runs now
    // Waits for the write that runs (if any) and finishes it here, as the save would have: "Saved" or the failure.
    void waitForWrite();
    // The editor layout, open documents, places ... (uiState) changed, nothing else (0.64): written
    // with the next save into this computer's own file, without touching the project file, so
    // opening and closing a project on two computers does not make two versions of it.
    void markUiStateDirty() { m_uiDirty = true; }
    // settings/ui-<computer key>.json (0.81.0; 0.64 to 0.80: ui-<computer name>.json, before 0.64: settings/ui.json,
    // both still read when the computer has no file of its own yet)
    QString uiStateFile() const;
    QString oldUiStateFile() const;
    // A message for the writer after opening (the project file was repaired ...); "" = none.
    QString openNotice;
    // The copy of the project file kept when the project last opened (settings/spare-copy.qbx).
    // 0.95.0 (item 98): the labels new projects start with (File > Options > Appearance > Standard Colors). The built-in six
    // are the starting values; a list set here (empty = the built-in ones) is used by every project made from now on;
    // existing projects keep theirs.
    static QList<Label> builtInLabels();
    static void setStandardLabels(const QList<Label> &labels);
    static QList<Label> standardLabels();
    static QString spareCopyOf(const QString &projectFile);
    // Puts the spare copy in place of a damaged project file, which is kept as
    // "<name>.qbx.damaged-<time>" (keptAs).
    static bool restoreSpareCopy(const QString &projectFile, QString *keptAs, QString *error);
    // Documents whose text is in content/ but that the binder does not list (written after
    // the spare copy was made): put into a folder "Recovered Documents" of Research.
    // Returns how many; the folder's title goes into folderTitle.
    int recoverUnlistedDocuments(QString *folderTitle = nullptr);
    bool hasUnsavedChanges() const;
    // 0.93.0 (File > Save As): what this project holds that is not saved (the texts and notes, the changed objects, the
    // binder as it is in memory) is written into the project folder `folder` (a copy of this project's folder, the
    // project file under this file's name), and nothing is written into this project's own folder. False with a
    // reason when something could not be written.
    bool writeUnsavedInto(const QString &folder, const QString &indexFileName, QString *error);
    // The window is about to leave this project for another one that holds its unsaved changes (File > Save As): save() and
    // autosave() write nothing from now on (the project is left as it was), until this is switched off again (a save is then
    // due again when something is unsaved).
    void setLeaving(bool leaving);
    bool isLeaving() const { return m_leaving; }
    // the content folder of an item in the project folder `folder`
    static QString contentDirIn(const QString &folder, const QString &id);
    // 0.81.0 (audit of 0.80.0, S-12): the last save failed while nothing the writer did was waiting (only new word
    // counts for the project file)
    bool lastFailureWithoutChanges() const { return m_failedWithoutChanges; }
    // 0.70.0 (audit A U-01, A S-01): things the window keeps that are not saved (a mind map board whose save
    // failed or is due): counted by hasUnsavedChanges(), named by unsavedTitles(), written into the emergency
    // copy through emergencyExtra
    void setUnsavedExtra(const QString &key, const QString &title, bool unsaved);
    bool hasUnsavedExtra() const { return !m_unsavedExtra.isEmpty(); }
    // the titles of the documents (and boards) not saved, at most `max`
    QStringList unsavedTitles(int max = 8) const;
    std::function<int(const QString &dir, QString *error, CopyTally *tally)> emergencyExtra;

    QString folderPath() const { return m_folder; }

    // ---- Live Sync (0.99.0, core/collab) -------------------------------------
    // The window of a shared project is a follower: it never writes the shared files (collab/Gate.h). Attached to the
    // gate with the project's folder; the follower must outlive the project.
    void setFollower(collab::Follower *follower);
    collab::Follower *follower() const { return m_follower; }
    bool isFollower() const { return m_follower != nullptr; }
    // The replica's project file was replaced by the service (a remote commit): what this window knows of the file on disk
    // is read again, so that its next save compares with it
    void acknowledgeIndexOnDisk();
    // May this device change the resource now ("doc:<id>", "structure", "settings", "object:<oid>", "mindmap:<id>",
    // "project")? Always true for a project that is no follower's.
    bool canChange(const QString &resource) const;
    // 0.100.0 (S-F06): a shared project this device may not change at all (Live Sync off, the Reader role, no connection): its
    // fields take no input (the gate would refuse the write and the input would be lost without a word)
    bool liveReadOnly() const;
    // The authority's save adds files to its batch (livesync/state.json and the log of the commit): called inside the
    // save, after the texts, the objects and the project file, with the batch of the save; false stops the save (the
    // reason in *error)
    std::function<bool(savebatch::Batch &batch, QString *error)> extraBatchFiles;
    // While a remote commit is applied to this project (collab/OpApply.h) nothing it does counts as a change of the
    // writer's: the binder is not marked unsaved, and a follower's capture drops what the program writes meanwhile
    void beginRemoteApply();
    void endRemoteApply();
    bool applyingRemote() const { return m_remoteApply > 0; }
    // Reads every part of the project file that is no item (labels, statuses, keywords, custom fields, section types,
    // formatting, targets, collections, compile settings, writing history) from `indexXml` into this project; the
    // binder is left as it is. False with a reason when the bytes are not a project file.
    bool applySectionsFromIndex(const QByteArray &indexXml, QString *error = nullptr);
    // One item of the project file as XML (an <Item> element without its children), and the other way: an item made from
    // such an element (no parent, no children); `fields` copies every field the project file holds from `from` into
    // `to` (not id, parent or children)
    static QString itemToXml(const BinderItem *item);
    static BinderItem *itemFromXml(const QString &xml);
    static void copyItemFields(BinderItem *to, const BinderItem &from);
    // 0.99.0 (item 113): the project's files are encrypted (core/crypto/ProjectCrypto.h); every read and write goes
    // through the vault (core/crypto/Vault.h)
    bool isEncrypted() const { return !m_vaultFolder.isEmpty(); }
    QString indexPath() const { return m_indexFile; }
    QString title() const { return m_title; }
    void setTitle(const QString &t);
    QString contentDir(const QString &id) const;
    QString snapshotsDir(const QString &id) const;
    QString settingsDir() const;
    // the journal of a save in progress (settings/journal.json, 0.65.0, audit F19)
    QString journalFile() const;
    // A save that was cut off is finished first (savebatch::recover, when a journal is there). 0.81.1 (audit of 0.81.0,
    // F-03): false with a reason while another computer's save may still be running or arriving (its journal is
    // younger than savebatch::kOtherSaveWait): nothing may be saved over it meanwhile.
    bool finishInterruptedSave(QString *error = nullptr);
    // what the opening found of a save that was cut off ("" = nothing), for a notice
    QString saveRecoveryText() const { return m_saveRecovery; }
    void clearSaveRecoveryText() { m_saveRecovery.clear(); }
    // 0.65.0 (audit F07, F26): the texts and notes not yet saved, as RTF files in a new folder under `parent`
    // (default: <data folder>/Emergency); the folder, or "" when nothing could be written (or nothing was unsaved)
    // 0.93.0: also when only the binder or the objects changed; the copy holds the project file as it is in memory and the
    // objects not saved; the error text names what could not be written ("n of m files")
    QString writeEmergencyCopy(const QString &parent = QString(), QString *error = nullptr);
    // the same, with the whole report (what should have been written, what was, what is missing and why)
    EmergencyReport makeEmergencyCopy(const QString &parent = QString());
    // the words for a report: where the copy is, "n of m" and the files missing (complete or incomplete)
    static QString emergencyText(const EmergencyReport &r);
    // 0.93.0: something an emergency copy would hold (texts, boards, binder, objects)
    bool needsEmergencyCopy() const;
    // the plain list of the documents with their titles and files (contents-by-title.txt, 0.65.0)
    QString titleListFile() const;
    QString titleListText() const;
    QString mediaFilePath(const BinderItem *item) const;

    BinderItem *root() const { return m_root; }
    BinderItem *draft() const { return m_draft; }
    BinderItem *research() const { return m_research; }
    BinderItem *trash() const { return m_trash; }
    BinderItem *item(const QString &id) const { return m_items.value(id, nullptr); }
    QList<BinderItem *> allItems() const;
    void registerItem(BinderItem *it);
    void unregisterItem(BinderItem *it);

    BinderModel *model() const { return m_model; }
    DocumentStore *docs() const { return m_docs; }
    // The objects of the project (0.20; core/Objects.h): read from objects/ on first use.
    objects::Store *objects();
    bool objectsLoaded() const { return m_objects != nullptr; }
    // 0.116.0: the marks of the revision pass (core/RevisionMarks.h), read when they are first asked for
    revision::Marks *revisionMarks();
    bool revisionMarksLoaded() const { return m_revision != nullptr; }

    // ---- settings --------------------------------------------------------
    StorageFormat storage = StorageFormat::Markdown;
    // The oldest program version that understands everything in this project
    // ("needs" in the project file; empty = any). Read when the project is
    // opened; a program older than this would lose content when it saves.
    QString needsVersion;
    QString labelTitle = QStringLiteral("Label");
    QString statusTitle = QStringLiteral("Status");
    QList<Label> labels;
    QList<Status> statuses;
    QList<Keyword> keywords;
    QList<CustomField> customFields;
    QList<SectionType> sectionTypes;
    StructureDefaults structureDefaults;
    Formatting formatting;
    // the style list of the format bar and of the right-click menus (0.40.3): the order chosen
    // ("-" = No Style) and the entries left out; styles not named follow in the order of the
    // style sheet. Empty: all styles in the order of the sheet.
    QStringList styleListOrder;
    QStringList styleListHidden;
    Targets targets;
    QList<Bookmark> projectBookmarks;
    // 0.100.0 (item 136): the pronunciation list of Read Aloud (core/Pronunciation.h); in the project file, so that backups,
    // an encrypted project and Live Sync carry it. A project that has entries needs version 0.100.0 (an older program would
    // drop the section when it saves).
    pronunciation::List pronunciations;
    // Replaces the list (normalized: empty entries dropped, a word once, sorted); marks the project changed when it differs.
    void setPronunciations(const pronunciation::List &list);
    QList<Collection> collections;
    QString templatesFolderId;
    QString notesFolderId;            // where "new bookmark note" documents go
    CompileProjectSettings compile;
    QList<WritingDay> history;
    QVariantMap uiState;              // editor layout etc. (settings/ui.xml)
    QString compositionBackground;    // image path (optional)
    // Scrivener format: the .scriv folder this project is the working copy of
    // ("" = an ordinary project). Every save writes it (import/ScrivenerFormat.h).
    QString scrivenerPath;
    // Scrivener's lock (scrivener::scrivenerLockStamp) found when the .scriv was opened here, and
    // the one that stopped the last write into it ("" = written), with "user on host" (0.64.1).
    QString scrivenerLockAtOpen;
    QString scrivenerLockRefused;
    // 0.65.0 (audit F10): the stamp of the .scrivx whose documents made elsewhere were last told (once per change)
    QString scrivenerBinderTold;
    QString scrivenerLockWho;
    // The file the writer knows the project by: the .scrivx of a project in
    // Scrivener format, the project file otherwise.
    QString displayFile() const;
    QString displayFolder() const;

    const Label *labelById(int id) const;
    const Status *statusById(int id) const;
    const Keyword *keywordById(const QString &id) const;
    const CustomField *customFieldById(const QString &id) const;
    const SectionType *sectionTypeById(const QString &id) const;
    int nextLabelId() const;
    int nextStatusId() const;

    // Section type used when compiling (resolves "structure based").
    QString effectiveSectionType(const BinderItem *item, const BinderItem *compileRoot = nullptr) const;
    bool isInDraft(const BinderItem *item) const;
    bool isInTrash(const BinderItem *item) const;
    bool isTemplate(const BinderItem *item) const;

    // statistics
    int draftWordCount() const;
    int draftCharCount() const;
    int totalWordCount() const;
    int totalCharCount() const;
    void startSession(bool force);
    // 0.94.0 (item 73): words that came in by import, by a paste of more than 200 words or at the first opening of a
    // project are not words written in the session: the session's start counts move up by what came in
    struct CountSnapshot { int draftW = 0, totalW = 0, draftC = 0, totalC = 0; };
    CountSnapshot countSnapshot() const;
    void excludeFromSession(const CountSnapshot &before);
    // the counts of one document that changed by `dWords` / `dChars` (a paste past the limit)
    void excludeFromSession(const BinderItem *item, int dWords, int dChars);
    CountSnapshot beginSessionExclusion();
    void endSessionExclusion(const CountSnapshot &before);
    int m_sessionExcludeDepth = 0;
    int sessionWords() const;
    int sessionChars() const;
    int sessionTargetToday() const; // may be derived from the deadline
    // The new counts of a document that changed, and today's line of the writing history. 0.109.2 (as Windows 0.109.0): the
    // day's baseline is set before the first change of the day counts (that change was lost), and from today's saved totals
    // where the project has them (the baseline is kept on this computer only: a second computer started the day at zero
    // and overwrote what the first one had written that day)
    void updateDocumentCounts(BinderItem *item, int words, int chars);

    // Replace the project's styles and bring all text up to date (the whole
    // project: open documents at once, the others in their files). renamed:
    // old name -> new name. progress(done, total) may return false to ask for
    // nothing; the update always runs to the end. Returns false if a file
    // could not be written (error says which).
    bool setStyleSheet(const StyleSheet &sheet, const QHash<QString, QString> &renamed = {},
                       const std::function<bool(int, int)> &progress = {}, QString *error = nullptr);

    // The script format of the project changes (Format > Scriptwriting). Script
    // text follows: elements keep their names (renamedElements: old -> new
    // name), elements the new format does not have go to the element with the
    // same role, or keep their look as formatting set by hand.
    bool setScriptFormat(const script::Format &format, const QHash<QString, QString> &renamedElements = {},
                         const std::function<bool(int, int)> &progress = {}, QString *error = nullptr);
    // Switch script mode on or off for a document. Switching it on in an
    // empty document gives the first paragraph the first element.
    void setScriptMode(BinderItem *item, bool on);
    static int compareVersionText(const QString &a, const QString &b);
    // "needs" of a project file, read without opening the project ("" = any version)
    static QString neededVersion(const QString &projectFile);

    void notifyItemChanged(BinderItem *item, bool touchModified = true);
    // the counts of an item's text changed while it was edited (0.60.5): like
    // notifyItemChanged, but the project file waits for the next full save or a minute
    void notifyItemCounted(BinderItem *item);
    void notifySettingsChanged();
    // project bookmarks or the bookmarks of a document were changed
    void notifyBookmarksChanged();
    void markIndexDirty();

signals:
    void itemChanged(qb::BinderItem *item);
    void settingsChanged();
    void bookmarksChanged();
    void stylesChanged();
    void scriptFormatChanged();
    void titleChanged();
    void countsChanged();
    void saved();
    void saveFailed(const QString &error);
    // A file of the project changed on disk after this program read it (another computer through
    // a sync program, or another program), and this program was about to write its own version
    // over it (0.64): the other version was kept first. itemId: the document ("" = the project
    // file); what: readable ("text", "notes", "project file" ...); copy: the kept copy in
    // settings/conflicts; snapshot: the text also became a snapshot of the document.
    void conflictKept(const QString &itemId, const QString &what, const QString &copy, bool snapshot);

private:
    explicit Project(QObject *parent = nullptr);
    bool loadIndex(QString *error);
    void readSections(const QDomElement &rootEl);
    collab::Follower *m_follower = nullptr; // 0.99.0 (Live Sync)
    int m_remoteApply = 0;
    void setupDefaults();
    void ensureSpecialFolders();

    QString m_folder;
    QString m_indexFile;
    QString m_vaultFolder;          // 0.99.0: this encrypted project's folder in the vault ("" = plain)
    QStringList m_vaultRecipients;  // its recipients (the emergency copy is encrypted to them)
    bool m_leaving = false;
    QString m_title;
    BinderItem *m_root = nullptr;
    BinderItem *m_draft = nullptr;
    BinderItem *m_research = nullptr;
    BinderItem *m_trash = nullptr;
    QHash<QString, BinderItem *> m_items;
    BinderModel *m_model = nullptr;
    DocumentStore *m_docs = nullptr;
    objects::Store *m_objects = nullptr;
    revision::Marks *m_revision = nullptr;
    QTimer m_saveTimer;
    QElapsedTimer m_dirtySince; // the first change not saved yet
    bool m_forcedSave = false;
    bool m_failedWithoutChanges = false;
    bool m_lastSaveFailed = false;
    int m_maxSaveWait = 10000; // 0.81.0 (audit of 0.80.0, S-04): 10 s (30 s before)
    int m_saveDelay = 2000;
    QMap<QString, QString> m_unsavedExtra; // key -> title (0.70.0)
    QTimer m_gapTimer;          // a short gap in changes that keep coming (0.64)
    int m_gapSaveAfter = 5000;
    int m_autosaves = 0;
    bool m_uiDirty = false;
    QString m_saveRecovery; // 0.65.0
    QByteArray m_indexSha;  // SHA-256 of the project file as read or last written here (0.65.0, audit F14)
    syncsafe::Stamp m_indexMark; // the project file as read or last written here (0.64)
    bool writeUiState();
    bool buildPatchedIndex(const QStringList &ids, QByteArray *out);
    bool m_keepIndexBytes = false;
    bool m_indexStaged = false;       // m_patchBytes is newer than the file (see stageIndexCounts)
    quint64 m_stageSerial = 0, m_indexGeneration = 0; // staged states made; full writes of the project file made
    bool m_indexShaLazy = false; // m_indexSha is of the bytes before the last patchIndexCounts (resolveIndexSha makes it)
    void resolveIndexSha();
    QByteArray m_patchBytes, m_patchSha; // the project file's text as last read or written by patchIndexCounts (valid while its SHA-256 is m_indexSha)
    QByteArray m_loadedIndex;   // the project file as it was read (for the spare copy)
    bool m_indexDirty = false;
    bool m_keptFailedTold = false; // an unreadable journal that could not be set aside was told (0.93.0)
    bool m_countsDirty = false;     // counts and modification times only (0.60.5)
    QElapsedTimer m_lastIndexWrite; // the last write of the project file
    bool saveImpl(QString *error, bool quick, bool background = false);
    // the steps after a save's commit (in the window's thread): kept-aside files told, this computer's file, the .scriv,
    // the result
    // deferScriv (the automatic save's write): a quick .scriv sync writes in a thread of its own (finishScrivWrite ends it)
    bool afterCommit(bool ok, bool quick, bool writersChanges, timing::Laps &laps, QString *error, bool deferScriv = false);
    // the automatic save of the timers: in the writer thread when it can, else as before
    void autosaveFromTimer();
    std::function<void()> m_timedSave;
    struct WriteJob;
    std::unique_ptr<WriteJob> m_write;    // the write of the automatic save that runs now
    void finishWrite();
    // F1 (item 155): the .scriv's files of that save (a project in Scrivener format), written after the working copy's
    struct ScrivWriteJob;
    std::unique_ptr<ScrivWriteJob> m_scrivWrite;
    void finishScrivWrite();
    bool m_backgroundWrites = false;
    bool m_saveAgain = false;   // a save came due while a write ran
    quint64 m_changeSerial = 0; // counts every change that schedules a save (a write's marks go only when none came)

    friend class ProjectIO;
};

// While one exists (outermost one counts), what comes into the project is not counted as written in this session.
class SessionExclusion
{
public:
    explicit SessionExclusion(Project *p) : m_p(p)
    {
        if (m_p)
            m_before = m_p->beginSessionExclusion();
    }
    ~SessionExclusion()
    {
        if (m_p)
            m_p->endSessionExclusion(m_before);
    }
    SessionExclusion(const SessionExclusion &) = delete;
    SessionExclusion &operator=(const SessionExclusion &) = delete;

private:
    QPointer<Project> m_p;
    Project::CountSnapshot m_before;
};

} // namespace qb
