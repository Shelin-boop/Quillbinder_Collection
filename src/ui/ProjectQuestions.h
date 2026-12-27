#pragma once
// What was changed on two devices while they knew nothing of each other (0.111.0): the questions to the writer that are in the open project
// (conflicts/, core/collab/Questions.h). One object per open project, shared or not any more.
//
//  - which questions there are, and the words for them: what it is about, whose version is in the project, whose is kept;
//  - the answer: through Live Sync, which makes one change of the project of it, or in the open project itself when nobody shares it;
//  - what else the writer has to know after the devices met (a document that was deleted on one of them and stayed ...).
// The bar above the editor (ui/LiveSyncTab.h), the window "Changed on Two Devices" (ui/QuestionsDialog.h) and the marks in the binder
// show it. Nothing has to be answered at once: one goes on writing, and every device of the project has the question.
#include "core/collab/Questions.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>

class QTextDocument;

namespace qb {

class Project;
namespace collab {
class ServiceClient;
}

class ProjectQuestions : public QObject
{
    Q_OBJECT
public:
    // client: null for a project that is not shared
    ProjectQuestions(Project *project, collab::ServiceClient *client, QObject *parent);

    // reads the project's folder again
    void look();
    // a change is in the folder: look() when it is about a question
    void applied(const QStringList &paths);

    QList<collab::Conflict> list() const; // the oldest first; without those that were answered here a moment ago
    QList<collab::Conflict> ofDocument(const QString &docId) const;
    bool find(const QString &id, collab::Conflict *out) const;
    bool isShared() const { return m_shared; }

    // ---- the words
    QString titleOf(const collab::Conflict &q) const;    // of the document as it is called now; "" for the project's settings
    QString whatText(const collab::Conflict &q) const;   // "Text", "Notes", "Title, Synopsis" ...
    QString pointText(const collab::Conflict &q, const QString &name) const;                       // a name of collab::Point
    QString valueText(const collab::Conflict &q, const QString &name, const QString &value) const; // its value
    QString sideText(const collab::Conflict::Side &s) const;    // "Tablet, 2026-12-26 14:05"
    QString versionText(const collab::Conflict &q, collab::Keep side) const; // "Version of Tablet" (with the time when both have one name)
    QString sentence(const collab::Conflict &q) const;   // for the bar
    // whose version is this device's: Standing, Other, or Both for "neither of them, or nobody knows"
    collab::Keep mine(const collab::Conflict &q) const;
    QString buttonText(const collab::Conflict &q, collab::Keep k) const; // "My Version", "Other Version", "Keep Both"
    // the answers in the order of the buttons: this device's version first
    QList<collab::Keep> answers(const collab::Conflict &q) const;

    // Text and Notes: both versions as texts; false when one cannot be read
    bool texts(const collab::Conflict &q, QTextDocument *standing, QTextDocument *other) const;
    // anything else: what is in dispute, in words
    QList<collab::Point> points(const collab::Conflict &q) const;

    // ---- the answer
    // "" when the project can be changed here now
    QString whyNot() const;
    // Waits (running the event loop) until the answer is taken. False with the reason: the question stays.
    bool answer(const QString &id, collab::Keep keep, QString *why = nullptr);
    bool isBusy() const { return m_busy; }

    // ---- what the writer has to know of the last meetings, a sentence each; until toldSeen()
    QStringList told() const { return m_told; }
    void toldSeen();

signals:
    void changed();                         // the questions, or told()
    void note(const QString &text, int ms); // for the status line
    // the window that shows the project does this: the other text of the question beside the present one, change by change; a document
    void mergeWanted(const QString &question);
    void showDocumentWanted(const QString &docId);

private:
    void takeMet();
    void lost(const QString &question, const QString &text);
    QString folder() const;
    QString ownDevice() const;

    QPointer<Project> m_project;
    QPointer<collab::ServiceClient> m_client;
    bool m_shared = false, m_busy = false;
    QList<collab::Conflict> m_list;
    QSet<QString> m_answered; // here; their files go with the change that the answer makes
    QStringList m_told;
};

} // namespace qb
