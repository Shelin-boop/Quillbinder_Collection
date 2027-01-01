#pragma once
// Live Sync: a commit is in the folder, and a window's open project takes it in (0.111.0; before, the program's window did it by
// itself). What the window changed and has not handed over goes first: the change is one of the state before, so the host finds
// what both changed and keeps it as a draft, instead of one of the two going without a word. Then the operations go into the
// project in memory; a section (the labels ...) or an item's fields that this window changed too are put together. Then the texts,
// notes and objects of the commit are read again.
#include "core/collab/Capture.h"

#include <QJsonArray>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

namespace qb {

class Project;

namespace collab {

class ServiceClient;

struct TakeInHooks {
    // true: the text is shown as it is written on the other device, it is read when the writing stops
    std::function<bool(const QString &docId)> putOff;
    std::function<void(const QString &docId)> readAgain;
    // a mind map that is open here: saved when it has changes (before), read again (after)
    std::function<void(const QString &docId)> saveMindMap, readMindMap;
};

struct TakenIn {
    QString problem;       // an operation could not be taken in: the window shows an older state until the project is opened again
    QString notSaved;      // the window's own changes could not be saved: what they concern was not read again
    QSet<QString> tools;   // the writing tools whose data changed
    QStringList toolFiles; // ... and the files of it (0.116.0)
};

// Called for ServiceClient::eventApplied (while it is told). `own`: this window made the commit, it has all of it.
TakenIn takeIn(Project *project, ServiceClient *client, bool own, const QJsonArray &ops, const QStringList &paths, const TakeInHooks &hooks = {});

// Called for ServiceClient::notRemoved: the items that were deleted here, or put into the Trash, and that the host kept are in the
// project again, at their places. Returns the titles of those that were gone.
QStringList takeBack(Project *project, ServiceClient *client, const QStringList &items);

// What a recovery draft holds goes into the project as this window's change: the operations on the binder and the lists of the project,
// then the files (they are in the project when their commit came back). A document that is not in the project any more is put into the
// Draft folder as `title`. False with the reason when nothing was changed or the change could not be saved.
bool putBack(Project *project, ServiceClient *client, const QJsonArray &ops, const QList<QPair<QString, QByteArray>> &files, const QString &title,
             QString *why);

} // namespace collab
} // namespace qb
