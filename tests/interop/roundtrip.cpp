// SPDX-License-Identifier: GPL-3.0-or-later
// Open only the bundled synthetic fixture, in a disposable directory. Export
// just the project index and document files, never application settings.
#include "core/DocumentStore.h"
#include "core/Project.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <cstdio>

using namespace qb;

static bool verify(Project &p, const QString &suffix)
{
    const auto &draft = p.draft()->children;
    const auto &notes = p.research()->children;
    if (draft.size() != 2 || notes.size() != 1 || draft[0]->title != QStringLiteral("Arrival")
        || draft[0]->synopsis != QStringLiteral("Round trip A") || draft[1]->title != QStringLiteral("Abfahrt")
        || notes[0]->title != QStringLiteral("Notes"))
        return false;
    QTextDocument *doc = p.docs()->text(draft[0]->id);
    if (!doc)
        return false;
    const QTextCursor bold = doc->find(QStringLiteral("Lighthouse"));
    return !bold.isNull() && bold.charFormat().fontWeight() >= QFont::Bold
        && doc->toPlainText().trimmed() == QStringLiteral("Harbor 41. The gull returned. The gull waited.\nLighthouse on the coast.") + suffix
        && p.docs()->plainText(draft[1]->id).trimmed() == QStringLiteral("Hafen 42. Grüße aus Köln.\n日本語 — Ελληνικά.")
        && p.docs()->plainText(notes[0]->id).trimmed() == QStringLiteral("Reference 43. Keep this line unchanged.");
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("QuillbinderFixture"));
    const QStringList args = app.arguments();
    if (args.size() != 4)
        return 2;
    const QString name = QStringLiteral("Harbor Test.quillbinder");
    const QString index = QStringLiteral("Harbor Test.qbx");
    const QString marker = QStringLiteral("\nWindows 44.");
    QTemporaryDir tmp;
    if (!tmp.isValid())
        return 3;
    const QString work = tmp.filePath(name);
    QStringList paths{index};
    for (const char *id : {"5611821A-6C0D-4654-8ECA-B0EBFBEE338F", "9DA2B434-B5F7-4E90-BF7E-06B03F05D0F5",
                           "C3FD23D9-DA1B-4BBF-9898-F67BB0E4D895"})
        paths << QStringLiteral("content/%1/text.md").arg(QLatin1String(id));
    auto copy = [&](const QString &from, const QString &to) {
        if (QFileInfo::exists(to))
            return false;
        for (const auto &path : paths) {
            const QString dest = QDir(to).filePath(path);
            if (!QDir().mkpath(QFileInfo(dest).absolutePath()) || !QFile::copy(QDir(from).filePath(path), dest))
                return false;
        }
        return true;
    };
    if (!copy(QDir(args[1]).filePath(name), work))
        return 4;
    const bool returning = args[3] == QStringLiteral("return");
    const bool finalEdit = args[3] == QStringLiteral("final");
    if (!returning && !finalEdit && args[3] != QStringLiteral("outbound"))
        return 5;
    const QString linuxEdit = QStringLiteral("\nLinux 45.");
    const QString before = finalEdit ? marker + linuxEdit : (returning ? marker : QString());
    QString error;
    auto project = Project::open(work, &error);
    if (!project || !verify(*project, before))
        return 6;
    std::puts("PASS  binder order, synopsis, bold text, multilingual content and research");
    const QString extra = finalEdit ? QStringLiteral("\nWindows 46.") : (returning ? linuxEdit : marker);
    QTextCursor cursor(project->docs()->text(project->draft()->children.first()->id));
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(extra);
    if (!project->save(&error))
        return 7;
    project.reset();
    const QString output = QDir(args[2]).filePath(name);
    if (!copy(work, output))
        return 8;
    const QString reopen = tmp.filePath(QStringLiteral("again/") + name);
    if (!copy(output, reopen))
        return 9;
    project = Project::open(reopen, &error);
    if (!project || !verify(*project, before + extra))
        return 10;
    std::puts("PASS  saved edit survives export and reopen");
    // On the disposable reopened copy, verify a second device can add and
    // remove research text without changing the saved draft contribution.
    if (project->history.isEmpty() || project->history.last().date != QDate::currentDate())
        return 11;
    const WritingDay saved = project->history.last();
    const auto size = project->history.size();
    BinderItem *note = project->research()->children.first();
    const int words = note->wordCount, chars = note->charCount;
    for (int added : {1, 2, 0}) {
        project->updateDocumentCounts(note, words + added, chars + 4 * added);
        const WritingDay actual = project->history.last();
        if (project->history.size() != size || actual.draftWords != saved.draftWords
            || actual.draftChars != saved.draftChars || actual.otherWords != saved.otherWords + added
            || actual.otherChars != saved.otherChars + 4 * added)
            return 12;
    }
    std::puts("PASS  reopened daily totals preserve draft across research additions and removal");
    return 0;
}
