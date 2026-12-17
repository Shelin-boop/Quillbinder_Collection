#pragma once
// Sticky Notes (item 170): the notes and how they are kept. Data only (no widgets), so the suite can check it alone.
//
// A note of a document, of the project or of a place in the text is one file of the project
// (ToolHost::setProjectData("sticky-notes", <id>), tooldata/sticky-notes/<id>.json): it moves, is copied and backed up with
// the project, is encrypted with an encrypted project and goes to the other devices of Live Sync, one note at a time. The
// notes of the program (every project) are one setting of the program (tools/sticky-notes/programNotes), on this device only.
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace qb {
namespace stickynotes {

enum class Scope { File, Project, Program, Text };
QString scopeKey(Scope s);                                  // "file", "project", "program", "text"
Scope scopeFromKey(const QString &key, bool *ok = nullptr); // an unknown key: File, *ok false

constexpr int kColors = 5;          // the five backgrounds
constexpr int kContext = 24;        // characters kept on each side of a text note's place

struct Note {
    QString id;               // a UUID without braces: the note's file in the project, its key among the program's notes
    QString text;
    Scope scope = Scope::File;
    QString document;         // File and Text: the binder document
    int color = 0;            // 0 .. kColors - 1
    bool right = true;        // the right edge of the text (else the left one)
    double height = 20;       // File, Project, Program: the place from the top of the text's view, 0 .. 100 %
    int position = 0;         // Text: the place in the document's text
    QString before, after;    // Text: the text just before and after it (kContext characters at most)
    QDateTime modified;       // UTC

    QJsonObject toJson() const;
    // false (and an empty note) for something that is no note
    static Note fromJson(const QJsonObject &o, bool *ok = nullptr);
    bool sameContent(const Note &o) const; // everything but `modified`
};

// Text: where the note's place is in `text` now: the stored position while the text around it is still there, else the one
// place where that text stands (-1 when it is gone or stands more than once)
int findAnchor(const Note &note, const QString &text);
// Text: records the place `position` of `text` (the position and the text around it)
void recordAnchor(Note &note, const QString &text, int position);
// the text of a note in one line for lists and tool tips (empty: "")
QString oneLine(const QString &text, int max);

// The notes of the add-on Sticky Notes 1.2.1 (its notes.ini): taken over once by this part (item 170, the user's choice of
// 2026-12-06). The add-on kept every note in one file outside the project; a note of a document, the project or a place in
// the text names its project by the project's file (`projectFile`, cleaned).
struct OldNote {
    QString key;          // the add-on's key: also the note's id here
    QString projectFile;  // "" for a note of the program
    Note note;
};
QList<OldNote> readOldNotes(const QString &iniPath);
// the add-on's notes.ini beside this part's data folder (`ownDataDir`: ToolHost::dataDir("sticky-notes"))
QString oldNotesFile(const QString &ownDataDir);

} // namespace stickynotes
} // namespace qb
