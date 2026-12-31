#pragma once
// Project > Check and Clean Up... (0.114.0), the part that puts files aside. What it goes by, in this order:
//
//   1. Every sentence that core/ProjectCheck.h found only in an old copy goes into the project's collection "Old Passages" (core/OldPassages.h), is read
//      again from the disk and compared. Only then may a copy go; and a copy that goes is never a proof for another one: only the project itself and the
//      collection count.
//   2. Nothing is deleted. A file goes into a folder beside the place where it was: "<backup folder>/Quillbinder put aside #<ID>/<time>/". Its list
//      (list.json) is written before the first file moves, and says "moving" until everything was counted again.
//   3. Then the project and everything that was put aside is read once more (projectcheck::look with Options::aside). If one sentence is neither in the
//      project nor in the collection, if a file that was put aside cannot be read, or if a file of the project is missing, everything goes back.
//   4. A cleanup that is "moving" when the project opens was cut off (a crash, a power failure): everything goes back.
//   5. putBack() is the way back at any time. Deleting for good is a step of its own that the writer asks for; before it, 1 and 3 are done again, because the
//      project may have lost a sentence since then.
//
// Files that belong to a shared project as a whole (texts, pictures, snapshots, fonts) stay when the project is shared: mayGo(). Were they put aside
// before it was shared, they do not come back while it is (waitsForSharing): the host gives each file out, and does not know what turns up in a folder.
//
// In an encrypted project the titles of the snapshots stand only in encrypted files; so they are encrypted in list.json, too. And the project may have been
// encrypted, decrypted, or given other keys since the cleanup: a file that comes back is written as the project's files are now.
#include "core/ProjectCheck.h"

#include <QSet>

namespace qb {
namespace cleanup {

constexpr int kDays = 30; // how long everything stays aside before the program asks

struct Wanted {
    enum Snapshots { All, Thin, None }; // which snapshots stay: all, the newest three of each document and those with a title of the writer's own, none
    QSet<projectcheck::Area> areas;     // of the project's folder: all of their files
    Snapshots snapshots = All;
    QStringList backups;                // their paths
};

// Which areas can go, for this project now. A shared project, and the working copy of a .scriv: only what belongs to this device
QSet<projectcheck::Area> areasThatMayGo(const Project *p);
bool snapshotsMayGo(const Project *p);
// the safe answers: the areas that may go, the snapshots when that gains more than a tenth of the project, the backups that the rule does not keep, except
// the newest one that has a picture or a file that is nowhere else (*keeps: path -> how many such files)
Wanted suggested(const Project *p, const projectcheck::Result &r, QHash<QString, int> *keeps = nullptr);
// which of these backups are the newest ones that have a file which neither the project nor a backup that stays has
QHash<QString, int> onlyPlaceOfFiles(const projectcheck::Result &r, const QStringList &going);
int lostWith(const projectcheck::Result &r, const QStringList &going, qint64 *bytes = nullptr); // how many files are in no copy that stays

struct Thing {
    QString path;       // where it is
    bool project = true; // of the project's folder; else a backup
    QString folder;     // the folder that was looked into (of a file of the project: its folder)
    QString rel;        // its place below that
    qint64 bytes = 0;
    QDateTime changed;
    bool snapshot = false;
    QString title;      // of a snapshot
};
// What goes. A file that could not be read is not among them, nor one of a shared project as a whole
QList<Thing> thingsOf(const Project *p, const projectcheck::Result &r, const Wanted &w);

// ---- one cleanup, as it lies on the disk

struct Aside {
    enum State { Moving, Done, Deleting };
    QString place;      // ".../Quillbinder put aside #K7T2M/2026-12-30 20-30-15"
    QString projectId, device, project; // the project's ID, this device's code, the project's folder
    QDateTime when, until;
    State state = Moving;
    QStringList others; // the places of the same cleanup in other folders (only the first one has them)
    QString main;       // ... and in those: the first one
    struct File {
        bool project = true;
        QString rel;
        qint64 bytes = 0;
        bool snapshot = false;
        QString title;  // (of an encrypted project: only in `titles`)
    };
    QList<File> files;
    bool encrypted = false; // the project was encrypted
    QByteArray titles;  // ... and then these are the titles of its snapshots, encrypted with its keys
    int lost = 0;       // pictures and other files in the backups among them that no other copy of the project had
    qint64 bytes() const;
    bool isValid() const { return !place.isEmpty(); }
};
// Reads a place's list.json. An invalid one with *why when it cannot be read
Aside readPlace(const QString &place, QString *why = nullptr);

struct Report {
    bool ok = false;
    QString error;        // why nothing (or not everything) was done
    QStringList left;     // "<file>: <why>": what stayed where it was
    int waiting = 0;      // (putBack) files of all devices, which stay aside while the project is shared: no fault
    int files = 0;
    qint64 bytes = 0;
};
// done of total files; false: stop (what was moved goes back)
using Progress = std::function<bool(int done, int total, const QString &file)>;

// Puts the files aside. main: the folder for backups; the files of the project's folder go there. It may run in a thread of its own; the titles of
// snapshots are taken out of their lists afterward (forgetSnapshots), in the window's thread. *first: the place in the main folder ("" when nothing moved)
Report putAside(const QString &projectFolder, const QString &projectId, const QString &main, const QList<Thing> &things, const QDateTime &now, QString *first, const Progress &progress = {});
// After everything was counted again: from "moving" to "put aside until <time>"
bool settle(const QString &first, int lost, QString *error);
// Everything back to where it was, as far as its place is free. When all of it is back, the folder goes. Files that are not back are in `left`, and stay aside
// shared: ... and what belongs to all devices of the shared project stays aside, too (Report::waiting)
Report putBack(const QString &first, const QString &projectFolder, const Progress &progress = {}, bool shared = false);
// How many files of this cleanup do not come back as long as the project is shared
int waitsForSharing(const Project *p, const QString &first);
// Deletes for good what one cleanup put aside: only the files in its lists, and only with the size they had. checked: a look with this cleanup among its
// Options::aside, which found nothing that is not kept and could read every file; nothing is deleted without it
Report deleteForGood(const QString &first, const projectcheck::Result &checked, const Progress &progress = {});
// another 30 days
bool keepLonger(const QString &first, const QDateTime &now, QString *error);

void forgetSnapshots(Project *p, const QList<Thing> &things);    // their titles leave the lists
void rememberSnapshots(Project *p, const QList<Aside::File> &files); // ... and come back, with the marks in the binder

// What is wrong after the look that follows; "" when everything is as it has to be. Findings are no fault here: the caller keeps them and looks again
QString faultAfter(const projectcheck::Result &before, const projectcheck::Result &after, const QList<Thing> &things, const Report &moved, bool shared);

// ---- the whole of it: what the window's buttons do

enum class Stage { Backup, ReadBackup, Keep, Move, Count, Back, Delete };
struct Steps {
    // Runs work in a thread of its own and returns when it is done; the window goes on meanwhile. Not set: here and now
    std::function<void(const std::function<void()> &work)> aside;
    // false: stop. Called from that thread, too
    std::function<bool(Stage stage, int done, int total, const QString &what)> progress;
    // Waits for this (a shared project: the collection's new files go to the device that hosts it, and come back). Not set: up to a minute
    std::function<bool(const std::function<bool()> &there)> wait;
};
struct Outcome {
    bool ok = false;
    bool back = false;   // everything was put back: this is not "ok"
    QString error;       // why
    QString first;       // where it is put aside
    QString backup;      // the backup that was made before
    int passages = 0;    // new entries of the collection
    Report moved;        // ... what went, and what stayed where it was
    projectcheck::Result after; // the look at the end
};
// Why a project cannot be cleaned up now ("" when it can): it is not in order, or it is shared and not connected. The folder of a sync program is no reason (0.115.0)
QString whyNot(const Project *p, const projectcheck::Result &r);
// A backup, the collection, the files, and everything read once more. before: a look with these options, just now
Outcome cleanUp(Project *p, const projectcheck::Options &o, const projectcheck::Result &before, const Wanted &w, const Steps &s = {});
// Looks a cleanup through once more, keeps what the project lost meanwhile, and deletes it for good
Outcome deleteAside(Project *p, const projectcheck::Options &o, const QString &first, const Steps &s = {});
// The way back, with the titles of the snapshots
Report undo(Project *p, const QString &first, const Steps &s = {});
QStringList placesOf(const QString &first); // it, and the places of the same cleanup in other folders

// ---- which cleanups there are

// Of this project in this folder (and in no other): the newest first
QList<Aside> asidesIn(const QString &folder, const QString &projectId);
// ... in all of these folders, and wherever this device put something of this project. Each cleanup once: its first place, or another one when that is gone
QList<Aside> asidesOf(const QString &projectFolder, const QString &projectId, const QStringList &folders);
// How many files of these cleanups are in their old places again while they still lie aside: a sync program (OneDrive ...) that was away, or has another
// computer's files, brings back what is gone. No harm: every sentence of them is kept, the next cleanup offers them again, and undo() takes them as they are
int cameBack(const QList<Aside> &asides, const QString &projectFolder);
// This device's own list (<data>/cleanups.json): so that a cleanup that was cut off is found when the project opens, and the question after 30 days is
// asked, without looking into a folder that may lie on a network drive
struct Noted {
    QString first, projectId, project;
    QDateTime until;
    bool moving = false;
};
QList<Noted> noted(const QString &projectFolder);
// The first cleanup of this project that was cut off / whose 30 days are over
Noted cutOff(const QString &projectFolder);
Noted overdue(const QString &projectFolder, const QDateTime &now);
bool forget(const Noted &n, QString *error); // it is not asked about any more (the files stay where they are)

} // namespace cleanup
} // namespace qb
