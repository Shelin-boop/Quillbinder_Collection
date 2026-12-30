#pragma once
// Project > Check and Clean Up... (0.114.0), its first part: it only looks. What a project's folder holds and what of it nobody needs any more, whether the
// project is in order, and every text that stands only in an old copy: in a snapshot, in what a save or a sync program kept aside, in another copy of the
// project's folder, or in a backup. Nothing is written, moved or deleted here, neither in the project nor in the backups nor anywhere else; encrypted copies
// are opened in memory only. The window: ui/ProjectCheckDialog.h.
//
// How texts are compared: sentence by sentence, over the whole project. A sentence counts as still there wherever in the project it stands now (another
// scene, a note, the Trash). Spaces, the form of quotation marks and dashes, and formatting do not count; every letter and every other sign does. "Something
// like it is in the project" (Passage::similar) is a guess that only puts the list in order.
#include "core/crypto/OpenPgp.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace qb {
class Project;
namespace projectcheck {

// ---- the texts ------------------------------------------------------------------------------------------------------

enum class What { Text, Notes, Comment, Title, Synopsis, Object, MindMap, Names, Other };

// one sentence as it is compared: "" when it has no letter and no digit
QString compared(const QString &sentence);
// a text in its sentences; put together again they are the text
QStringList sentencesOf(const QString &text);

struct Piece {
    What what = What::Text;
    QString id;    // the document or the object
    QString title; // its name, where the file says it
    QString text;
};
// The texts in a file of a project. rel: its place in the project's folder; data: decrypted
QList<Piece> piecesOf(const QString &rel, const QByteArray &data);

// ---- the files of a project's folder --------------------------------------------------------------------------------

// What a file is for the cleaning
enum class Area {
    Texts,        // documents: texts, notes, mind maps
    Trash,        // ... of documents in the Trash
    Unlisted,     // ... that the binder does not list
    Media,        // Research: pictures, PDFs, sound, videos
    Pictures,     // pictures in texts and on cards
    PicturesUnused,
    Snapshots,
    Objects,
    ObjectsEmpty,
    Fonts,
    FontsUnused,
    KeptAside,    // settings/conflicts: other versions of a text, kept before a save
    SyncCopies,   // copies that a sync program made ("...-safeBackup-0001", "conflicted copy")
    SpareCopies,  // earlier versions of the project file
    Leftovers,    // damaged project files put aside, files of a save that was cut off
    Layouts,      // the window's layout, one file for each computer
    LayoutsOld,   // ... not used for a year
    LiveSyncKept, // livesync/protective: texts kept before another device took a document over
    LiveSync,     // the state of Live Sync: never touched
    Questions,    // "changed on two devices", waiting for an answer
    Project,      // the project file, settings, keys
    Unknown,      // not made by this program
    Count
};
struct AreaSum {
    Area area = Area::Unknown;
    int files = 0;
    int things = 0;       // documents, snapshots, pictures ...
    qint64 bytes = 0;
    QStringList examples; // up to five files, relative to the project's folder
};

// The file of the project that a sync program's copy was made of ("" when rel is no such copy): content/<id>/text-Laptop-safeBackup-0001.md -> content/<id>/text.md
QString originalOf(const QString &rel);
// A file's path below this folder. The folder may be the root of a drive ("Z:/"), which keeps its slash
QString relativeTo(const QString &folder, const QString &file);

struct Problem {
    enum Kind { Unreadable, TextMissing, Unlisted, PictureMissing, Unfinished };
    Kind kind = Unreadable;
    QString file;   // relative to the project's folder
    QString title;  // the document
    QString reason;
};

// ---- the old copies ------------------------------------------------------------------------------------------------

enum class From { Snapshot, KeptAside, SyncCopy, SpareCopy, LiveSync, ProjectCopy, Backup };

struct Copy { // a backup, or another folder with this project
    enum State { Compared, NoKey, Damaged, TooLarge, Other, NoProject };
    enum Rule { Stays, CouldGo, Unread };
    QString path, folder; // the file (or folder), and the folder that was looked into
    bool backup = true;
    QDateTime when;
    qint64 bytes = 0;
    qint64 fontBytes = -1; // of it fonts; -1: not known
    bool encrypted = false;
    bool ofOld = false;    // a name that no clean-up of the program counts: an earlier title, no ID, from before the encryption
    bool synced = false;   // a sync program's copy of a backup
    bool otherDevice = false; // made by another device
    QString device;        // its code in the name
    bool incomplete = false;
    bool otherId = false;  // not opened, and its name has another ID than the project's backups have: perhaps another project's (or this one's, from another device)
    State state = Compared;
    Rule rule = Unread;
    QString reason;        // why it was not compared
    int texts = 0;         // texts in it
    int differing = 0;     // sentences in it that the project does not have
};

struct Passage {
    QString text;
    int words = 0;
    bool similar = false; // a guess: most of its words stand in one sentence of the project, in their order
};

// One version of one text that has something the project does not have
struct Finding {
    What what = What::Text;
    QString id, title;
    bool documentGone = false; // the project does not have this document any more
    bool inTrash = false;
    From from = From::Backup;
    QString copy;              // the newest copy that has it: a path, or a file relative to the project's folder
    QDateTime when;            // when that copy was made: it was in the project then
    bool inSnapshot = false;   // a snapshot of the project has all of it
    QList<Passage> passages;
    int words = 0, newWords = 0; // newWords: in passages without anything like them in the project
};

struct LostFile { // a picture or a file that only an old copy has
    QString name, id, title;
    qint64 bytes = 0;
    QDateTime when;
    QString copy;
};

// ---- the look -------------------------------------------------------------------------------------------------------

struct Options {
    QString folder;      // the project's folder. An encrypted project is open (its keys are)
    QString projectId;   // the five characters in its backups' names
    QString nameStart;   // what they begin with now: "<title> #<ID>"
    QString deviceCode;  // the code of this device in them
    QString backupFolder;
    QStringList backups; // backups that lie elsewhere (waiting ones, the folder of 0.70 to 0.90)
    QStringList others;  // folders to look into as well, or single backups
    QDateTime now;       // (the suites)
    // Opens this device's key for one of these key ids, when it has one. It asks the key store, so it is called in the window's thread (look() may run in
    // another one, and waits). Not set: only keys that are open.
    std::function<bool(const QStringList &keyIds)> unlock;
    // more keys: what the six words or a key file opened
    QList<std::shared_ptr<crypto::KeyRing>> rings;
};
Options optionsFor(const Project *p, const QString &backupFolder);

enum class Step { Project, Copies, Compare };
// false: stop. what: the file that is read
using Progress = std::function<bool(Step step, int done, int total, const QString &what)>;

struct Result {
    bool ok = false, stopped = false;
    QString error;
    int files = 0, documents = 0, words = 0, snapshots = 0;
    qint64 bytes = 0;
    QList<AreaSum> areas; // those with files, in the order of Area
    int thinSnapshots = 0; // snapshots that "the newest three of each document, and those with a title of your own" leaves out, and their bytes
    qint64 thinBytes = 0;
    QList<Problem> problems;
    QList<Copy> copies;   // newest first
    qint64 backupFontFolders = 0; // the fonts beside the backups
    QList<Finding> findings; // what is new first, then the newest first
    QList<LostFile> lostFiles;
    bool syncFolder = false; // the project lies in a sync program's folder
    int seconds = 0;

    const AreaSum *area(Area a) const;
    qint64 freeInProject() const; // what could go of the project's folder
    qint64 freeInBackups() const;
};

// Reads everything. It may run in a thread of its own; nothing may write into the project meanwhile (its window is asked to save before).
Result look(const Options &options, const Progress &progress = {});

// Which backups the agreed rule keeps: the newest ten, the last one of each day for 30 days, of each month for a year, and of each year for good.
// when: their times, in any order; the result has true for each that stays.
QList<bool> keptByRule(const QList<QDateTime> &when, const QDate &today);

// Whether the area's files could go once their texts were kept
bool couldGo(Area a);

} // namespace projectcheck
} // namespace qb
