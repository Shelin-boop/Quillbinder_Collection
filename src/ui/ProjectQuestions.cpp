#include "ui/ProjectQuestions.h"

#include "core/BinderItem.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/StoryBoard.h"
#include "core/collab/PathClass.h"
#include "core/collab/ServiceClient.h"
#include "ui/LiveSyncControl.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QScopeGuard>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <utility>

namespace qb {

using collab::Conflict;
using collab::Keep;

namespace {
QString timeText(qint64 at) { return QLocale().toString(QDateTime::fromMSecsSinceEpoch(at), QLocale::ShortFormat); }
} // namespace

ProjectQuestions::ProjectQuestions(Project *project, collab::ServiceClient *client, QObject *parent)
    : QObject(parent), m_project(project), m_client(client), m_shared(client)
{
    setObjectName(QStringLiteral("projectQuestions"));
    if (client) {
        connect(client, &collab::ServiceClient::metOthers, this, &ProjectQuestions::takeMet);
        connect(client, &collab::ServiceClient::answerLost, this, &ProjectQuestions::lost);
        connect(client, &collab::ServiceClient::replicaReplaced, this, &ProjectQuestions::look);
        takeMet();
    }
    look();
}

QString ProjectQuestions::folder() const { return m_project ? m_project->folderPath() : QString(); }

void ProjectQuestions::look()
{
    const QList<Conflict> now = m_project ? collab::questionsIn(folder()) : QList<Conflict>();
    const auto ids = [](const QList<Conflict> &l) {
        QStringList out;
        for (const Conflict &c : l)
            out << c.id;
        return out;
    };
    const QStringList was = ids(list());
    const bool same = ids(m_list) == ids(now) && std::equal(m_list.cbegin(), m_list.cend(), now.cbegin(), now.cend(), [](const Conflict &a, const Conflict &b) { return a.toFile() == b.toFile(); });
    m_list = now;
    const QStringList there = ids(now);
    m_answered.removeIf([&](const QString &id) { return !there.contains(id); });
    if (!same || ids(list()) != was)
        emit changed();
}

void ProjectQuestions::applied(const QStringList &paths)
{
    if (std::any_of(paths.cbegin(), paths.cend(), [](const QString &p) { return p.startsWith(QLatin1String("conflicts/")); }))
        look();
}

QList<Conflict> ProjectQuestions::list() const
{
    QList<Conflict> out;
    for (const Conflict &c : m_list)
        if (!m_answered.contains(c.id))
            out << c;
    return out;
}

QList<Conflict> ProjectQuestions::ofDocument(const QString &docId) const
{
    QList<Conflict> out;
    if (!docId.isEmpty())
        for (const Conflict &c : list())
            if (c.doc == docId)
                out << c;
    return out;
}

bool ProjectQuestions::find(const QString &id, Conflict *out) const
{
    for (const Conflict &c : list())
        if (c.id == id) {
            if (out)
                *out = c;
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- the words

QString ProjectQuestions::titleOf(const Conflict &q) const
{
    const BinderItem *item = m_project && !q.doc.isEmpty() ? m_project->item(q.doc) : nullptr;
    return item ? item->title : q.title;
}

QString ProjectQuestions::pointText(const Conflict &q, const QString &name) const
{
    const QString top = name.section(QLatin1Char('/'), 0, 0);
    if (q.kind == Conflict::Fields) {
        if (top == QLatin1String("Title"))
            return tr("Title");
        if (top == QLatin1String("Synopsis") || top == QLatin1String("synopsisImage"))
            return tr("Synopsis");
        if (top == QLatin1String("Keywords"))
            return tr("Keywords");
        if (top == QLatin1String("Custom")) {
            const QString id = name.section(QLatin1Char('#'), 1);
            if (m_project)
                for (const CustomField &f : std::as_const(m_project->customFields))
                    if (f.id == id)
                        return f.title;
            return tr("Custom metadata");
        }
        if (top == QLatin1String("Bookmarks"))
            return tr("Bookmarks");
        if (top == QLatin1String("label"))
            return m_project && !m_project->labelTitle.isEmpty() ? m_project->labelTitle : tr("Label");
        if (top == QLatin1String("status"))
            return m_project && !m_project->statusTitle.isEmpty() ? m_project->statusTitle : tr("Status");
        if (top == QLatin1String("compile"))
            return tr("Include in Compile");
        if (top == QLatin1String("section"))
            return tr("Section type");
        if (top == QLatin1String("icon"))
            return tr("Icon");
        if (top == QLatin1String("target") || top == QLatin1String("targetChars"))
            return tr("Target");
        if (top == QLatin1String("cork") || top == QLatin1String("corkArrangement"))
            return tr("Place on the corkboard");
        return tr("Other settings");
    }
    if (q.kind == Conflict::Section) {
        const QString section = q.key.mid(2);
        if (section == QLatin1String("Labels"))
            return tr("Labels");
        if (section == QLatin1String("Statuses"))
            return tr("Status list");
        if (section == QLatin1String("Keywords"))
            return tr("Keywords");
        if (section == QLatin1String("CustomFields"))
            return tr("Custom metadata");
        if (section == QLatin1String("SectionTypes"))
            return tr("Section types");
        if (section == QLatin1String("Formatting") || section == QLatin1String("StyleList") || section == QLatin1String("ScriptFormat"))
            return tr("Formatting");
        if (section == QLatin1String("Targets"))
            return tr("Targets");
        if (section == QLatin1String("Pronunciations"))
            return tr("Pronunciations");
        if (section == QLatin1String("Collections"))
            return tr("Collections");
        if (section == QLatin1String("Bookmarks"))
            return tr("Bookmarks");
        if (section == QLatin1String("Compile"))
            return tr("Compile");
        return tr("Settings");
    }
    return QString();
}

QString ProjectQuestions::valueText(const Conflict &q, const QString &name, const QString &value) const
{
    if (q.kind == Conflict::Fields && m_project) {
        if (name == QLatin1String("label"))
            for (const Label &l : std::as_const(m_project->labels))
                if (QString::number(l.id) == value)
                    return l.name;
        if (name == QLatin1String("status"))
            for (const Status &s : std::as_const(m_project->statuses))
                if (QString::number(s.id) == value)
                    return s.name;
        if (name == QLatin1String("section"))
            for (const SectionType &s : std::as_const(m_project->sectionTypes))
                if (s.id == value)
                    return s.name;
        if (name == QLatin1String("compile"))
            return value == QLatin1String("0") ? tr("No") : tr("Yes");
    }
    return value;
}

QString ProjectQuestions::whatText(const Conflict &q) const
{
    switch (q.kind) {
    case Conflict::Text:
        return tr("Text");
    case Conflict::Notes:
        return tr("Notes");
    case Conflict::MindMap:
        return tr("Mind map");
    case Conflict::File:
        switch (collab::classify(q.path).kind) {
        case collab::PathKind::MediaFile:
            return tr("File");
        case collab::PathKind::Object:
        case collab::PathKind::ObjectSchema:
        case collab::PathKind::ObjectImage:
            return tr("Object");
        case collab::PathKind::DocPicture:
            return tr("Picture");
        case collab::PathKind::ToolData:
            return story::isPart(q.path) ? story::titleOfFile(m_project, q.path) : tr("A tool's data");
        default:
            return tr("Settings");
        }
    case Conflict::Fields:
    case Conflict::Section:
        break;
    }
    QStringList l;
    for (const QString &name : q.names)
        if (const QString t = pointText(q, name); !l.contains(t))
            l << t;
    return l.isEmpty() ? tr("Settings") : l.join(QStringLiteral(", "));
}

QString ProjectQuestions::ownDevice() const
{
    if (!m_client)
        return QString();
    const collab::ProjectStatus p = livesync::liveSyncControl().model()->project(m_client->uuid());
    for (const collab::ParticipantStatus &x : p.participants)
        if (x.thisDevice)
            return x.deviceId;
    return QString();
}

QString ProjectQuestions::sideText(const Conflict::Side &s) const
{
    const QString own = ownDevice();
    const QString name = !own.isEmpty() && s.device == own ? (s.name.isEmpty() ? tr("this device") : tr("%1 (this device)").arg(s.name))
                         : s.name.isEmpty()                ? tr("another device")
                                                           : s.name;
    return s.at > 0 ? tr("%1, %2").arg(name, timeText(s.at)) : name;
}

QString ProjectQuestions::versionText(const Conflict &q, Keep side) const
{
    const Conflict::Side &s = side == Keep::Other ? q.other : q.standing;
    if (s.name.isEmpty() || q.standing.name == q.other.name) // (two devices can have one name)
        return s.at > 0 ? tr("Version of %1").arg(timeText(s.at)) : side == Keep::Other ? tr("Kept Version") : tr("Version in the Project");
    return tr("Version of %1").arg(s.name);
}

QString ProjectQuestions::sentence(const Conflict &q) const
{
    const QString title = titleOf(q);
    QString what;
    switch (q.kind) {
    case Conflict::Text:
        what = tr("\"%1\" was changed on two devices.").arg(title);
        break;
    case Conflict::Notes:
        what = tr("The notes of \"%1\" were changed on two devices.").arg(title);
        break;
    case Conflict::MindMap:
        what = tr("The mind map of \"%1\" was changed on two devices.").arg(title);
        break;
    default:
        what = title.isEmpty() ? tr("The project's settings were changed on two devices (%1).").arg(whatText(q))
                               : tr("\"%1\" was changed on two devices (%2).").arg(title, whatText(q));
    }
    return what + QLatin1Char(' ') + tr("In the project now: %1. Kept until you decide: %2.").arg(sideText(q.standing), sideText(q.other));
}

Keep ProjectQuestions::mine(const Conflict &q) const
{
    const QString own = ownDevice();
    if (own.isEmpty() || q.standing.device == q.other.device)
        return Keep::Both;
    return q.other.device == own ? Keep::Other : q.standing.device == own ? Keep::Standing : Keep::Both;
}

QString ProjectQuestions::buttonText(const Conflict &q, Keep k) const
{
    if (k == Keep::Both)
        return tr("Keep Both");
    const Keep own = mine(q);
    return own == Keep::Both ? versionText(q, k) : own == k ? tr("My Version") : tr("Other Version");
}

QList<Keep> ProjectQuestions::answers(const Conflict &q) const
{
    QList<Keep> l = mine(q) == Keep::Other ? QList<Keep>{Keep::Other, Keep::Standing} : QList<Keep>{Keep::Standing, Keep::Other};
    if (collab::canKeepBoth(q))
        l << Keep::Both;
    return l;
}

bool ProjectQuestions::texts(const Conflict &q, QTextDocument *standing, QTextDocument *other) const
{
    QByteArray bytes;
    if (!m_project || (q.kind != Conflict::Text && q.kind != Conflict::Notes) || !collab::readOther(folder(), q, &bytes))
        return false;
    m_project->docs()->deserialize(q.doc, bytes, other, q.path.endsWith(QLatin1String(".rtf"), Qt::CaseInsensitive));
    if (!m_project->item(q.doc))
        return true; // (the document is gone: there is only the other version)
    const QTextDocument *now = q.kind == Conflict::Notes ? m_project->docs()->notes(q.doc) : m_project->docs()->text(q.doc);
    if (!now)
        return false;
    const std::unique_ptr<QTextDocument> copy(now->clone());
    QTextCursor(standing).insertFragment(QTextDocumentFragment(copy.get()));
    return true;
}

QList<collab::Point> ProjectQuestions::points(const Conflict &q) const { return m_project ? collab::pointsOf(folder(), q) : QList<collab::Point>(); }

// ---------------------------------------------------------------- the answer

QString ProjectQuestions::whyNot() const
{
    if (!m_project)
        return tr("the project is closed");
    if (m_client && m_client->readOnly())
        return m_client->readOnlyReason().isEmpty() ? tr("the project cannot be changed here now") : m_client->readOnlyReason();
    if (!m_client && m_shared)
        return tr("Live Sync is not running");
    return QString();
}

bool ProjectQuestions::answer(const QString &id, Keep keep, QString *whyOut)
{
    const auto fail = [&](const QString &why) {
        if (whyOut)
            *whyOut = why;
        return false;
    };
    Conflict q;
    if (m_busy)
        return fail(tr("The last answer is still being saved."));
    if (!find(id, &q))
        return fail(tr("This question is answered already."));
    if (const QString no = whyNot(); !no.isEmpty())
        return fail(tr("The project cannot be changed here now: %1.").arg(no));
    m_busy = true;
    const QPointer<ProjectQuestions> self(this); // (the project can be closed while this waits)
    const auto done = qScopeGuard([self] {
        if (self)
            self->m_busy = false;
    });

    const Conflict::Side &lost = keep == Keep::Other ? q.standing : q.other;
    const QString title = titleOf(q), whose = lost.name.isEmpty() ? timeText(lost.at) : tr("%1, %2").arg(lost.name, timeText(lost.at));
    collab::AnswerTexts texts;
    texts.kept = q.kind == Conflict::Text    ? tr("Version of %1").arg(whose)
                 : q.kind == Conflict::Notes ? tr("Notes, version of %1").arg(whose)
                                             : tr("%1 (version of %2)").arg(title.isEmpty() ? whatText(q) : title, whose);
    texts.copy = q.kind == Conflict::Notes ? tr("Notes of \"%1\" (version of %2)").arg(title, whose)
                                           : tr("%1 (version of %2)").arg(title.isEmpty() ? whatText(q) : title, whose);
    QString why;
    bool ok = false;
    if (!m_client) {
        ok = collab::answerHere(m_project, q, keep, texts, &why);
    } else {
        // what is typed and not saved yet comes first: the answer goes by what is in the project
        if (!m_project->save(&why) || !self || !m_client || !m_client->handOver(&why))
            return fail(why);
        QElapsedTimer t;
        t.start();
        QString code;
        do {
            if (!code.isEmpty()) { // (a change of this device was still on its way)
                QEventLoop l;
                QTimer::singleShot(150, &l, &QEventLoop::quit);
                l.exec();
            }
            if (!self || !m_client)
                return false;
            code.clear();
            ok = m_client->snapshotJob({{QStringLiteral("op"), QStringLiteral("answer")},
                                        {QStringLiteral("question"), id},
                                        {QStringLiteral("keep"), keep == Keep::Other ? QStringLiteral("other") : keep == Keep::Both ? QStringLiteral("both") : QStringLiteral("standing")},
                                        {QStringLiteral("kept"), texts.kept},
                                        {QStringLiteral("copy"), texts.copy}},
                                       &code, &why);
        } while (!ok && self && code == QLatin1String("LATER") && t.elapsed() < 10000);
        if (!self)
            return false;
        if (!ok && why.isEmpty())
            why = tr("Live Sync did not answer. Try it again in a moment.");
    }
    if (!ok)
        return fail(why);
    m_answered.insert(id);
    m_busy = false; // (what shows the next question looks at it)
    look();
    emit changed();
    const bool words = q.kind == Conflict::Text || q.kind == Conflict::Notes;
    emit note(keep == Keep::Both ? tr("Both versions are in the project: \"%1\" is new.").arg(texts.copy)
              : words            ? tr("The version that was not chosen is kept as a snapshot of \"%1\".").arg(title)
                                 : tr("What the version that was not chosen had to say is in the Trash."),
              8000);
    return true;
}

void ProjectQuestions::lost(const QString &question, const QString &text)
{
    if (!m_answered.remove(question))
        return; // (another window's answer)
    look();
    Conflict q;
    emit note(find(question, &q) && !titleOf(q).isEmpty() ? tr("\"%1\": %2").arg(titleOf(q), text) : text, 0);
    emit changed();
}

// ---------------------------------------------------------------- what the writer has to know of a meeting

void ProjectQuestions::takeMet()
{
    if (!m_client)
        return;
    const QJsonObject met = m_client->takeMet();
    const auto titles = [&](const char *name) {
        QStringList l;
        const QJsonArray all = met.value(QLatin1String(name)).toArray();
        for (const QJsonValue &v : all)
            if (l.size() < 5)
                l << QStringLiteral("\"%1\"").arg(v.toString());
        if (all.size() > l.size())
            l << tr("%n more", nullptr, int(all.size() - l.size()));
        return l.join(QStringLiteral(", "));
    };
    const QStringList before = m_told;
    const auto tell = [&](const QString &list, const QString &text) {
        if (!list.isEmpty() && !m_told.contains(text.arg(list)))
            m_told << text.arg(list);
    };
    tell(titles("kept"), tr("Deleted on one device and changed on another one, so it stays in the project: %1."));
    tell(titles("place"), tr("Moved on two devices, so it is where the other device put it: %1."));
    tell(titles("trash"), tr("Changed here, but another device put it into the Trash, where it is now with your changes: %1."));
    if (m_told != before)
        emit changed();
}

void ProjectQuestions::toldSeen()
{
    if (m_told.isEmpty())
        return;
    m_told.clear();
    emit changed();
}

} // namespace qb
