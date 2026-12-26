#pragma once
// Live Sync, the questions to the writer (0.111.0): two devices changed the same thing while they knew nothing of each other. The files
// conflicts/<id>.json and .dat of the project (Reconcile.h, Conflict) hold each question with the version that does not stand in the
// project; this file lists them and works out what an answer changes. The answer is one commit like any other change, so every device
// gets it, and it can be given on a device that is not connected.
//
// Nothing is thrown away by an answer: of a text and of notes the version that was not chosen becomes a snapshot of the document; anything
// else that holds words becomes an entry in the Trash.
#include "core/collab/IndexDiff.h"
#include "core/collab/Reconcile.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <utility>

namespace qb {
class Project;
namespace collab {

enum class Keep {
    Standing, // what is in the project now
    Other,    // the version that the question keeps
    Both      // what is in the project now, and the other version as an entry of its own
};

// the questions of the project in this folder, the oldest first
QList<Conflict> questionsIn(const QString &projectFolder);
bool findQuestion(const QString &projectFolder, const QString &id, Conflict *out);
// the content that the question keeps (Text ... File; an element for Fields and Section); false when it cannot be read
bool readOther(const QString &projectFolder, const Conflict &q, QByteArray *out);
// whether "both" is a possible answer
bool canKeepBoth(const Conflict &q);
// What is in dispute, in words, for a question that is not about a text or notes. A field or a part of a section each (name as in
// Conflict::names; the value as the project file holds it: the id of a label, for example); of a mind map or a file its words, a line for
// each, with an empty name.
struct Point {
    QString name, standing, other;
};
QList<Point> pointsOf(const QString &projectFolder, const Conflict &q);

struct AnswerTexts {     // (in the language of the writer who answers)
    QString kept;        // the title of the snapshot, or of the entry in the Trash, with the version that was not chosen
    QString copy;        // the title of the other version as an entry of its own
};
struct Answer {
    OpList ops;
    QList<std::pair<QString, QByteArray>> put;
    QStringList remove;
    QString made;        // the new entry of the binder ("" = none)
    QString error;       // not empty: nothing can be done
};
// what the project in this folder has to change. The folder is only read.
Answer answerFor(const QString &projectFolder, const Conflict &q, Keep keep, const AnswerTexts &texts, const QDateTime &now,
                 const std::function<QString()> &newId = {});

// the answer in a project that no device shares (any more): done at once, in the open project
bool answerHere(Project *project, const Conflict &q, Keep keep, const AnswerTexts &texts, QString *error);

} // namespace collab
} // namespace qb
