#include "NoteModel.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QVariantMap>

namespace qb {
namespace stickynotes {

QString scopeKey(Scope s)
{
    switch (s) {
    case Scope::File: return QStringLiteral("file");
    case Scope::Project: return QStringLiteral("project");
    case Scope::Program: return QStringLiteral("program");
    case Scope::Text: return QStringLiteral("text");
    }
    return QStringLiteral("file");
}

Scope scopeFromKey(const QString &key, bool *ok)
{
    if (ok)
        *ok = true;
    if (key == QLatin1String("file"))
        return Scope::File;
    if (key == QLatin1String("project"))
        return Scope::Project;
    if (key == QLatin1String("program"))
        return Scope::Program;
    if (key == QLatin1String("text"))
        return Scope::Text;
    if (ok)
        *ok = false;
    return Scope::File;
}

QJsonObject Note::toJson() const
{
    QJsonObject o{{QStringLiteral("format"), QStringLiteral("quillbinder-sticky-note")},
                  {QStringLiteral("version"), 1},
                  {QStringLiteral("id"), id},
                  {QStringLiteral("text"), text},
                  {QStringLiteral("scope"), scopeKey(scope)},
                  {QStringLiteral("color"), color},
                  {QStringLiteral("side"), right ? QStringLiteral("right") : QStringLiteral("left")},
                  {QStringLiteral("modified"), modified.toUTC().toString(Qt::ISODate)}};
    if (scope == Scope::File || scope == Scope::Text)
        o.insert(QStringLiteral("document"), document);
    if (scope == Scope::Text) {
        o.insert(QStringLiteral("position"), position);
        o.insert(QStringLiteral("before"), before);
        o.insert(QStringLiteral("after"), after);
    } else {
        o.insert(QStringLiteral("height"), height);
    }
    return o;
}

Note Note::fromJson(const QJsonObject &o, bool *ok)
{
    Note n;
    bool scopeOk = false;
    n.id = o.value(QStringLiteral("id")).toString();
    n.scope = scopeFromKey(o.value(QStringLiteral("scope")).toString(), &scopeOk);
    const bool good = o.value(QStringLiteral("format")).toString() == QLatin1String("quillbinder-sticky-note") && !n.id.isEmpty()
                      && scopeOk;
    if (ok)
        *ok = good;
    if (!good)
        return Note();
    n.text = o.value(QStringLiteral("text")).toString();
    n.color = qBound(0, o.value(QStringLiteral("color")).toInt(), kColors - 1);
    n.right = o.value(QStringLiteral("side")).toString() != QLatin1String("left");
    n.height = qBound(0.0, o.value(QStringLiteral("height")).toDouble(20), 100.0);
    n.document = o.value(QStringLiteral("document")).toString();
    n.position = qMax(0, o.value(QStringLiteral("position")).toInt());
    n.before = o.value(QStringLiteral("before")).toString().right(kContext);
    n.after = o.value(QStringLiteral("after")).toString().left(kContext);
    n.modified = QDateTime::fromString(o.value(QStringLiteral("modified")).toString(), Qt::ISODate);
    return n;
}

bool Note::sameContent(const Note &o) const
{
    return id == o.id && text == o.text && scope == o.scope && document == o.document && color == o.color && right == o.right
           && qFuzzyCompare(height + 1, o.height + 1) && position == o.position && before == o.before && after == o.after;
}

int findAnchor(const Note &note, const QString &text)
{
    const QString context = note.before + note.after;
    const int start = note.position - int(note.before.size());
    if (context.isEmpty())
        return qBound(0, note.position, int(text.size()));
    if (start >= 0 && text.mid(start, context.size()) == context)
        return note.position;
    const qsizetype found = text.indexOf(context);
    if (found < 0 || text.indexOf(context, found + 1) >= 0)
        return -1;
    return int(found + note.before.size());
}

void recordAnchor(Note &note, const QString &text, int position)
{
    note.position = qBound(0, position, int(text.size()));
    const int start = qMax(0, note.position - kContext);
    note.before = text.mid(start, note.position - start);
    note.after = text.mid(note.position, kContext);
}

QString oneLine(const QString &text, int max)
{
    const QString t = text.simplified();
    return t.size() > max ? t.left(max - 3) + QStringLiteral("...") : t;
}

QString oldNotesFile(const QString &ownDataDir)
{
    return QDir::cleanPath(ownDataDir + QLatin1String("/../private-sticky-notes/notes.ini"));
}

QList<OldNote> readOldNotes(const QString &iniPath)
{
    QList<OldNote> out;
    if (!QFileInfo(iniPath).isFile())
        return out;
    QSettings s(iniPath, QSettings::IniFormat);
    for (const QString &key : s.childKeys()) {
        const QVariantMap m = s.value(key).toMap();
        if (m.isEmpty() || key.size() > 40)
            continue;
        OldNote o;
        o.key = key;
        Note &n = o.note;
        n.id = key;
        n.text = m.value(QStringLiteral("text")).toString();
        // the add-on's scopes: 0 file, 1 project, 2 program, 3 attached to text
        switch (m.value(QStringLiteral("scope")).toInt()) {
        case 1: n.scope = Scope::Project; break;
        case 2: n.scope = Scope::Program; break;
        case 3: n.scope = Scope::Text; break;
        default: n.scope = Scope::File; break;
        }
        n.color = qBound(0, m.value(QStringLiteral("color")).toInt(), kColors - 1);
        n.right = m.value(QStringLiteral("right")).toBool();
        n.height = qBound(0.0, m.value(QStringLiteral("height")).toDouble(), 100.0);
        n.position = qMax(0, m.value(QStringLiteral("position")).toInt());
        n.before = m.value(QStringLiteral("before")).toString().right(kContext);
        n.after = m.value(QStringLiteral("after")).toString().left(kContext);
        n.document = m.value(QStringLiteral("file")).toString();
        n.modified = QDateTime::currentDateTimeUtc();
        const QString project = m.value(QStringLiteral("project")).toString();
        o.projectFile = n.scope == Scope::Program || project.isEmpty() ? QString() : QDir::cleanPath(project);
        if (n.scope != Scope::Program && o.projectFile.isEmpty())
            continue; // a note of a project the add-on could not name
        if ((n.scope == Scope::File || n.scope == Scope::Text) && n.document.isEmpty())
            continue;
        out << o;
    }
    return out;
}

} // namespace stickynotes
} // namespace qb
