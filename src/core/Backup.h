#pragma once
#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <functional>

#include "core/crypto/OpenPgp.h"

namespace qb {
class Project;
namespace backup {
QString defaultDirectory();
// Where a window that asks for a backup file begins: the folder for backups (chosen, or the program's own), or the writer's documents while
// it is not there yet, as on a device that has made no backup; a folder that is missing would stand in such a window as the name of a file.
QString folderToLookIn(const QString &chosen);

// 0.91.0 (the writer's decision of 2026-11-13: a backup folder is chosen so that all the backups go in
// there): the backups of every project are straight in the backup folder, named "<title> bak <date time>.zip" as
// always. A project's backups are the files that carry its title: two projects with the same title (a folder copied
// by hand, a backup unpacked by hand) share their backups and the number kept, as before 0.70.0. Restore From Backup
// renames what it restores, so it does not mix.
// 0.70.0 to 0.90.4 kept each project's backups in a folder of their own inside the backup folder, "<title> <key>" (the
// key made from the project folder's place on this computer). Such a folder is left as it is (the writer's choice):
// nothing is written, counted or deleted there any more; Restore From Backup still offers its backups.
QString projectKey(const Project *p);

// 0.92.0: an ID in the backups' names, so that two projects with the same title keep their own backups (before, they
// shared them and the number kept: the backups of one pushed the other's out). A backup is named
// "<title> #<ID> bak <date time>.zip"; only the backups with this project's title and ID are counted and deleted.
// The ID is five characters out of 31 (capital letters and digits without 0, O, 1, I and L, which are easily mixed up;
// capitals only, since Windows and OneDrive take upper and lower case in names for the same). It belongs to the
// project, not to its place: it is derived from what the project holds on every computer (a project in Scrivener
// format: its Identifier; Quillbinder's own format: the id of its Draft folder), so two computers that share a
// project through a sync program get the same ID without writing anything. A project folder copied by hand carries
// the same ID. Backups without an ID (of versions before) are no longer counted or deleted; Restore From Backup
// still offers them, and those of the same title with another ID.
// A copy the program makes itself (File > Save As, Export > Quillbinder Project, a project restored from a backup, a project made from
// a template file, which all carry their original's Draft id) gets an ID of its own: giveNewId writes a seed into
// settings/backup-id.txt, which comes before the Draft's id (a file of the project, so it travels with it; a
// version without this function leaves it alone).
QString projectId(const Project *p);
bool giveNewId(const QString &projectFolder);
// 0.109.0 (the audit of 2026-12-18, item 377): a project folder copied by hand carries its original's ID, so the two would
// share (and push out) the newest backups. The program keeps, on this computer, which folder each ID belongs to; a second
// folder with the same ID while the first is still there with that ID gets an ID of its own (giveNewId). Returns the note for
// the writer ("" when nothing changed); a folder that was moved or renamed (the first is gone) takes the ID over.
QString claimId(Project *p);
// The ID that a seed gives (the characters above).
QString idFromSeed(const QString &seed);
// The start of this project's backup names: "<title> #<ID>" (the title in its safe file name form).
QString nameStart(const Project *p);
// 0.111.0: a short code of this device in the backups' names, since several devices can save into one backup folder (a network
// drive, a synced folder) and every device may hold text the others do not have: each device counts and deletes only its own
// backups. It stands behind the time: "<title> #<ID> bak <date time>[ (n)] @<CODE>[ (incomplete)].zip", four of the characters of
// the ID, made once and kept in <data>/backup-device.txt. Behind the time and not beside the ID, because the versions 0.90.3 to
// 0.110.0 then list such a backup under Restore From Backup (it begins with the title and " bak "), but do not take it for one of
// their own, so they neither count nor delete it. Backups without a code (made by the versions before) count as this device's
// own, as they did. "" when the code cannot be kept: such a backup gets no code.
QString deviceCode();
// That folder of 0.70.0 to 0.90.4; "" when the backup folder holds none for this project.
QString formerProjectFolder(const Project *p, const QString &dir);

enum class Where {
    BackupFolder, // the backup folder of the options; which of this project's backups stay there: namesToDelete
    AsChosen      // a folder chosen for this one backup (Back Up To...); nothing is deleted
};

// 0.90.3: a backup is packed and checked outside the backup folder, in a folder of the program's own
// (<data>/backup-work/<a key of the backup folder>), and only the finished file is put into the backup folder, in one
// step and under its final name: renamed there when both folders are on one drive, else copied straight to the final
// name and compared with the original. So a backup folder that a sync program watches (or that is on a drive of its
// own) never sees a file that is still being written, and no temporary name. A finished backup that cannot be put
// into the backup folder (not there, not writable, full) waits in the work folder, and the next backup into the same
// folder puts it in place.
QString workDirectory();
// The work folder of one backup folder (it holds target.txt with that folder's place).
QString workFolderFor(const QString &backupFolder);

// 0.90.3: only files named as this program names its backups count for the clean-up and can be deleted by it:
// "<title> bak <yyyy-MM-dd HH-mm-ss>[ (n)][ (incomplete[ n])].zip" (n from 2). Any other file in a project's backup
// folder is left alone, such as the copies a sync program makes of a backup ("...-<computer>-safeBackup-0001.zip",
// "... (conflicted copy).zip"): counted as backups of that moment, they pushed the real older backups out.
bool isOwnBackupName(const QString &fileName);

// 0.111.0: which backups stay: the newest `keep` complete ones, and beside them the newest one of each day, for kDailyDays days back
// from `today`. `names`: the file names of one project's backups on this device; the result: those to delete, oldest first.
// Only the names count (the date and time in them, local time). keep 0: nothing is ever deleted. An incomplete backup, a name in
// another form, and a name whose date is no date are neither counted nor returned; a date in the future is kept.
constexpr int kDailyDays = 30;
QStringList namesToDelete(const QStringList &names, int keep, const QDate &today);
// The same rule in words, for the tooltips of the number to keep.
QString keptText();

// 0.111.0: the free space of a drive. The writer's texts go first: a backup never takes the last room of a drive. Of a drive with a
// backup folder (or with backups that wait in the work folder) spaceReserve stays free: 2 GB, or a tenth of the drive when that is
// less. -1: the system does not say (the backup is then tried, as before).
struct Space {
    qint64 free = -1, total = -1;
    QString drive; // which drive it is, to tell whether two folders are on one
};
Space spaceAt(const QString &folder);
qint64 spaceReserve(qint64 driveTotal);
// the suites: the answer in place of the system's (it is asked in the thread that packs, too). nullptr: the system's again.
void setSpaceProbe(std::function<Space(const QString &folder)> probe);

// 0.111.0: a backup that was not made, or waits in the work folder, because it would take the reserve of a drive. No older backup is
// deleted for it. `tell`: say it to the writer (*error of backupProject holds the text): once for a folder, and again only after a
// backup of the same project had room there, or in a new start of the program.
struct FullDrive {
    bool full = false;
    bool tell = false;
    QString folder; // the folder whose drive is nearly full
};
// That warning for a backup the program makes by itself while the writer works (collab/HostBackup.h): the window shows it.
void setFullDriveHandler(std::function<void(const QString &text)> handler);
void tellFullDrive(const QString &text);

// 0.111.0: a backup is being made by this program now (a backup that starts by itself waits for it to end)
bool isBusy();

// 0.99.0 (Live Sync): the host of a shared project backs up from a consistent copy made at one commit (collab/HostBackup.h):
// backupProject packs `folder` (the frozen view) in place of the project's own folder, under the project's title and
// identity, and does not save the project first (the view is the state at the commit). `keepAlive` is called every 50 ms
// while the copy is packed (the host keeps answering its devices); `skipped` of the view's making is told by the caller.
// 0.111.0: `quiet`: without the progress window (a backup the writer of this device did not ask for must not take the keyboard).
struct FrozenView {
    QString folder;
    std::function<void()> keepAlive;
    bool quiet = false;
};

// Zips the whole project folder. True with *error set: written, but files could not be read; such a backup is
// named "... (incomplete).zip" and no older backup is deleted for it (0.65.0). The settings/lock file is left
// out (0.70.0, audit A U-09).
// 0.90.3: false with *waiting true: the backup was made and checked but could not be put into the backup folder;
// it is kept in the work folder (*outPath names it there) and *error says so (Where::BackupFolder only: a backup
// to a chosen folder that cannot be put there is removed).
// 0.93.0: *cleanupNotes: older backups that the clean-up could not delete ("<file>: <reason>"), each told once per
// session (the backup itself is made: this is no failure)
// 0.111.0: *full: see FullDrive. The free space is looked at before anything is packed (with the size of the project) and again
// before the finished file goes into the backup folder. When that folder's drive is nearly full and the work folder's is not, the
// backup is made and waits there (*waiting), as for a folder out of reach; else none is made. Where::AsChosen: only whether it fits.
// 0.114.0: `unchanged` given: a backup that the program makes by itself. None is made when the project is as it was at the last complete one of this
// device, that one is still in the folder, and it is whole; then *unchanged is true, *outPath is that one, and the result is true. How the project is shown
// (settings/ui-*.json) and the copies of the project file from each opening count as no change.
// 0.114.0: the fonts of the project lie once beside the backups of the backup folder (BackupFonts.h).
bool backupProject(Project *p, const QString &dir, int keep, QString *outPath, QString *error,
                   Where where = Where::BackupFolder, bool *waiting = nullptr, QStringList *cleanupNotes = nullptr,
                   const FrozenView *frozen = nullptr, FullDrive *full = nullptr, bool *unchanged = nullptr);
// The backups in dir that carry this project's title, oldest first: those in the program's own name form, and other
// files that begin "<title> bak " (a sync program's copy of a backup), which Restore From Backup offers too.
QStringList backupsFor(const Project *p, const QString &dir);
// The backups in this project's folder of 0.70.0 to 0.90.4 (see formerProjectFolder), oldest first.
QStringList formerBackupsFor(const Project *p, const QString &dir);
// 0.93.0: this project's backups that wait in the work folder (they were made while the backup folder was out of
// reach, see backupProject), picked as backupsFor picks them; Restore From Backup offers them, marked as waiting.
// 0.111.0: those too that wait for another backup folder, the one chosen before (the next backup puts them into this one).
QStringList waitingBackupsFor(const Project *p, const QString &dir);

// 0.93.0: File > Back Up > Move Old Backups Into the Backup Folder: the backups of the project's own folder of
// 0.70.0 to 0.90.4 go into the backup folder under their names. A name that is already there stays where it is (never
// overwritten) and is told in `left` ("<name>: <reason>"); the folder of the old backups is removed when it is empty.
struct MoveReport {
    QString from;          // the old folder ("" when there is none)
    QStringList moved;     // file names
    QStringList left;      // "<name>: <reason>"
    bool folderRemoved = false;
};
MoveReport moveFormerBackups(const Project *p, const QString &dir);

// 0.70.0 (audit A U-06): while a backup is packed and checked (in a thread of its own) the calling thread hands
// over to this handler every 50 ms: what is done (a title; "" when it is over), bytes done, bytes in all, and
// *stop to cancel. The window shows a progress window with it.
void setProgressHandler(std::function<void(const QString &what, qint64 done, qint64 total, bool *stop)> handler);

// 0.102.0 (item 193): what a crash left of a backup or a restore in the work folder goes at the start of the program
// (a file of another window that is still working stays). The handler is told the unencrypted work files of an encrypted
// backup that could not be removed.
void sweepLeftovers();
void setPlainLeftHandler(std::function<void(const QStringList &files)> handler);

// 0.81.0 (audit of 0.80.0, S-03): a backup that the closing would have made but the program was ended by a signal
// (a kill command, a shutdown that does not wait): the project is noted in <data>/backups-due.txt, and the next
// opening makes the backup and says so. takeDue: true when the project was noted (the note goes).
// 0.93.0: the opening looks (isDue) and removes the note (clearDue) only when its backup was made (in the folder, or
// waiting in the work folder); a backup that fails leaves the note for the next opening. markDue: false when the note
// could not be written.
bool markDue(const QString &projectFile);
bool isDue(const QString &projectFile);
bool clearDue(const QString &projectFile);
bool takeDue(const QString &projectFile);

// 0.70.0 (audit A U-05): unpacks a backup into a new folder "<name> (restored <date time>)" inside intoParent;
// that folder, or "" on failure. *projectFile: what to open (the .qbx, or the .scriv folder).
// 0.99.0: an encrypted backup ("<name>.zip.gpg") is decrypted first: a recipient's secret key must be unlocked here
// (*kind Locked, NoSecretKey, Damaged ... when it cannot be decrypted; nothing is written then)
// 0.113.0: the backup of a project with a key of its own is an ordinary ZIP file: a README, the locked recovery key and the locked backup
// (lockedBackup()). words: the six words of the project's recovery sheet, for a device that has no access; it has from then on.
// 0.114.0: the fonts that lie beside the backup come back with it (BackupFonts.h), also from `alsoIn`, the backup folder of the options, when the
// backup was copied to another place alone. *fontNote: which ones are nowhere ("" when all are there). No text depends on them.
QString restore(const QString &zipFile, const QString &intoParent, QString *projectFile, QString *error,
                crypto::Error *kind = nullptr, const QString &words = QString(), QString *fontNote = nullptr, const QString &alsoIn = QString());
struct Locked {
    bool is = false;
    QStringList keyIds;     // of the keys that open it
    QByteArray recoveryKey; // its secret part, locked by the words
    QString sheet, id;      // "3F7A-21C0", "K7T2M"
};
Locked lockedBackup(const QString &zipFile);
} // namespace backup
} // namespace qb
