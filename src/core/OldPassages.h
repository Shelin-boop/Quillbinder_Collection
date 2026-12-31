#pragma once
// "Old Passages" (0.114.0): the collection in the project that keeps every sentence that stood only in an old copy, before Project > Check and Clean Up puts
// that copy aside (core/ProjectCleanup.h). Each sentence is in it once, with its document and the time when it was last in the project.
//
// It lies in "tooldata/old-passages/<time>-<n>.json": files that Live Sync carries as a writing tool's data (also a program of 0.113 on the other device),
// that are encrypted with an encrypted project, and that are in every backup. A cleanup writes new files and never changes one that is there, so nothing that
// was kept once can be damaged by keeping more. A file stays below 200 KB, so that one of them is quickly sent.
//
// A passage that the writer deletes from the collection leaves a mark ("dropped": a checksum of each sentence, and the time): an old copy that still has the
// sentence does not bring it back. A copy that is newer than the mark does: the sentence was written once more.
#include "core/ProjectCheck.h"

#include <QHash>

namespace qb {
namespace oldpassages {

QString folderName();                // "tooldata/old-passages"
bool isPart(const QString &rel);     // one of its files, by its place in the project's folder
QString markOf(const QString &compared); // the checksum of a sentence (as projectcheck::compared gives it)

struct Content {
    QList<projectcheck::Finding> entries; // (kept is set)
    QHash<QString, QDateTime> dropped;    // checksum -> when
};
// One file of the collection. false: it is damaged (*why); what can be read of it is in *out
bool parse(const QByteArray &json, Content *out, QString *why);

struct Part {
    QString rel; // its place in the project's folder
    QByteArray json;
};
// The files that a cleanup of this time writes for these findings. taken: names that are there already
QList<Part> partsOf(const QList<projectcheck::Finding> &findings, const QDateTime &now, const QStringList &taken);

// Writes them into the project's folder (a shared project: they go to the device that hosts it, and come back). False: nothing may be put aside now
bool write(const QString &projectFolder, const QList<Part> &parts, QString *error);
// Whether each of them lies on the disk as it was written, read again and decrypted. *missing: one that does not
bool areThere(const QString &projectFolder, const QList<Part> &parts, QString *missing);
// the names that the collection has now
QStringList namesIn(const QString &projectFolder);

// Deletes one entry of the collection for good. Its sentences are marked, so that the next look does not bring them back
bool drop(const QString &projectFolder, const projectcheck::Finding &entry, const QDateTime &now, QString *error);

} // namespace oldpassages
} // namespace qb
