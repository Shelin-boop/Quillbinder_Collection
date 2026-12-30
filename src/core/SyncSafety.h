#pragma once
// A project in a folder that a sync program keeps the same on several computers (OneDrive,
// Dropbox, Nextcloud, Syncthing ...): what the program does so that two computers do not
// overwrite each other's work (0.64). It works on the level of files only, so it needs to know
// nothing about the sync program:
//  - the lock: a small file in the project names the computer that has it open and is renewed
//    every few minutes; another computer sees it once the sync program has brought it there;
//  - stamps: the size and time of every file the program read or wrote; a file whose stamp
//    changed meanwhile was written by someone else (another computer, another program), and the
//    program keeps that version before it writes its own (a copy in settings/conflicts, and a
//    snapshot for the text of a document).
// Qt Core only (every system).
#include <QDateTime>
#include <QString>

#include <functional>

namespace qb {
namespace syncsafe {

// (Android 0.114.0) The name that this device has without one of the writer's own. Android calls every device "localhost" and tells an app no better
// name, so it is "Android Device" there. An "localhost" that earlier versions kept in their settings is no name of the writer's (givenName: "" then).
QString systemName();
QString givenName(const QString &kept);
// The name of this computer in lock files and in the names of kept copies.
QString deviceName();
// A name of the writer's own for this computer (File > Options > Saving, 0.64.1, audit D-3); "" = the
// computer's host name. With a name of their own the system's user name is not written either.
void setDeviceName(const QString &name);
// This computer in a lock without its name (0.64.1): a hash of the system's machine id, so that two
// computers the writer gave the same name are still told apart; it says nothing about the computer.
QString machineKey();
// (Android 0.114.0) Up to 0.113.0 every tablet had the same code, made from "localhost": Android has no machine id where Qt looks for it. Now it is the
// tablet's own (Settings.Secure.ANDROID_ID, which Android makes for this app on this device).
QString sharedMachineKey();
// Is what carries this code and was written at this time from this device? The code of before is, when it was written before this tablet got the version
// that it runs: it may be this tablet's, as it was taken to be then. What was written with it later is from a tablet that still has 0.113 or older.
bool fromHere(const QString &key, const QDateTime &when);
QString userName();
// One per running program (a new one at every start).
QString instanceId();

// ---------------------------------------------------------------- stamps

struct Stamp {
    bool known = false;   // false: nothing was recorded (no check)
    bool exists = false;
    qint64 size = -1;
    qint64 modifiedMs = 0;
    bool sameAs(const Stamp &o) const { return exists == o.exists && size == o.size && modifiedMs == o.modifiedMs; }
};
Stamp stampOf(const QString &path);
// The file was written by someone else since `before` was taken.
bool changedSince(const Stamp &before, const QString &path);

// Copies a file another computer or program wrote into <settingsDir>/conflicts as
// "<what> (<device or 'other'> yyyy-mm-dd hh-mm-ss).<ext>"; returns the copy's path ("" if it
// could not be made). what: a readable name ("Chapter 3 text", "project file").
QString keepCopy(const QString &file, const QString &settingsDir, const QString &what);

// 0.114.0: `name` is what a sync program calls another computer's version of `of` when it puts it beside it ("text-LAPTOP.rtf", "Novel (Desk's conflicted
// copy).qbx"): the same beginning, then no letter or digit (both names without a folder).
bool isCopyNameOf(const QString &name, const QString &of);
// The names without those that are such copies of another one in the list.
QStringList withoutCopies(const QStringList &names);
// The name of the project file in a folder ("" when there is none): the one named like the folder, else the first that is no copy of another one.
// "Novel-LAPTOP.qbx" stands before "Novel.qbx" in every sorted list, and was taken for the project's file wherever the first one was taken.
QString projectFileIn(const QString &folder);

// ---------------------------------------------------------------- the lock

// The first line stays "<host> <pid>" as versions before 0.64 wrote and read it (they see the
// other lines as part of the pid, which then counts as not running).
struct LockInfo {
    bool exists = false;
    QString device;
    QString user;
    QString instance;
    QString program;
    QString key;        // which computer, as a hash (0.64.1; "" in older locks): machineKey()
    qint64 pid = 0;
    QDateTime opened;   // UTC
    QDateTime alive;    // UTC: the last renewal (old lock files: the file's time)
};
LockInfo readLock(const QString &file);
// Writes the lock of this program (opened: when the project was opened here; alive = now).
bool writeLock(const QString &file, const QDateTime &opened);
// Removes the lock only when it is this program's (another computer may have taken it).
void removeOwnLock(const QString &file);

enum class LockState {
    None,             // no lock, or an empty / unreadable one
    Ours,             // this program wrote it
    OtherWindow,      // this computer, another program that is still running
    LeftOverHere,     // this computer, a program that is no longer running (crash, power cut)
    OtherDevice,      // another computer, renewed within staleAfter
    OtherDeviceStale  // another computer, not renewed for longer (not closed there, or switched off)
};
// staleAfterSecs: how long a lock of another computer counts as active without renewal.
LockState judge(const LockInfo &l, qint64 staleAfterSecs, const std::function<bool(qint64)> &processAlive);

// The renewal interval and the time after which a lock of another computer counts as left
// over (QB_LOCK_RENEW_MS and QB_LOCK_STALE_S change them, for the tests).
int renewIntervalMs();
qint64 staleAfterSeconds();

} // namespace syncsafe
} // namespace qb
