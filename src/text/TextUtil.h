#pragma once
#include "text/TextProps.h"

#include <QColor>
#include <QList>
#include <QLocale>
#include <QString>
#include <QTextCharFormat>

class QTextDocument;
class QTextCursor;

namespace qb {
namespace text {

// "1 theme" / "3 themes": English and German (the program's languages since 0.108.0) call only 1 singular. A translation of
// the plural word may carry "few|many" from the time of eleven languages: the last form is used.
inline QString pluralForm(int n, const QString &one, const QString &many)
{
    return n == 1 ? one : many.section(QLatin1Char('|'), -1);
}

inline QString plural(int n, const QString &one, const QString &many)
{
    return QLocale().toString(n) + QLatin1Char(' ') + pluralForm(n, one, many); // 0.90.1: digits grouped (UR-18)
}

// Visual + semantic format for a note run.
QTextCharFormat noteFormat(NoteKind kind, const QString &id = QString(), const QString &noteText = QString(),
                           const QColor &color = QColor());
// Update only the display properties of a format that carries a note.
void applyNoteDisplay(QTextCharFormat &cf);
// 0.105.0 (item 248): the editor's paper that the default red of an inline annotation is made readable on (theme::apply sets it from
// the look shown now); invalid: the application palette's Base
void setNotePaper(const QColor &paper);
QColor notePaper();
// Imported texts (File > Options > Sharing > Import, 0.21): comments become inline
// annotations (commentsInline) and linked footnotes inline footnotes (footnotesInline),
// or the other way round: an inline footnote (and, when annotationsAreComments, an
// inline annotation) becomes a linked one on the word before it. Returns how many
// notes were changed.
int convertNotes(QTextDocument *doc, bool commentsInline, bool footnotesInline, bool annotationsAreComments);
QTextCharFormat highlightFormat(const QColor &color = QColor());
QTextCharFormat linkFormat(const QString &href);
// 0.64.2: a picture's format on characters other than the object character (U+FFFC) is not a picture;
// such text (left with a picture's format after a paste) is written as text, with this format
QTextCharFormat withoutPicture(const QTextCharFormat &cf);
// a fragment's text split where pictures are: (text, format) pieces, a picture as one U+FFFC each
QList<QPair<QString, QTextCharFormat>> pictureSafePieces(const QString &text, const QTextCharFormat &cf);
QTextCharFormat revisionFormat(int level);
QColor revisionColor(int level);
// the five colors of the revisions: the standard ones, and those of File > Options > Editing (0.21)
QList<QColor> standardRevisionColors();
void setRevisionColors(const QList<QColor> &colors); // not five colors: back to the standard

// Remove every note / highlight / link property from a format.
void clearNoteProps(QTextCharFormat &cf);

struct Counts {
    int words = 0;
    int chars = 0;          // including spaces
    int charsNoSpaces = 0;
    int paragraphs = 0;
};

Counts count(const QString &plain);
int countWords(const QString &plain);

// Plain text of a document. Inline annotations are excluded unless asked.
QString plainText(const QTextDocument *doc, bool includeAnnotations = false);
Counts countDocument(const QTextDocument *doc);

// First few lines of text for index cards / outliner (no titles given).
QString previewText(const QString &plain, int maxChars = 300);

// A title from the first line of a text that has words (0.40.3): without inline annotations,
// inline footnotes and pictures, spaces simplified, at most maxChars, cut at a word
// boundary. Empty when the text has no words.
QString firstLineTitle(const QTextDocument *doc, int maxChars = 60);
// A document title that means "no name": empty or "Untitled".
bool isUntitled(const QString &title);

// Placeholder-safe file name from a title.
QString safeFileName(const QString &title);

// UTF-8 text of an XML file without the characters XML 1.0 does not allow (control
// characters other than tab, line feed and carriage return; U+FFFE, U+FFFF). A vertical
// tab or form feed (a line or page break pasted from a word processor) becomes a space,
// the others go. `removed` counts them. (0.20: such a character in a title made the
// project file unreadable.)
QByteArray xmlSafeBytes(const QByteArray &utf8, int *removed = nullptr);

// Enter (Windows 0.109.2). Qt's own Enter takes an empty paragraph for the end of a list or a quote: it gives the paragraph a blank
// format instead of adding one (line spacing, indents, alignment, style and font are gone, and what is typed from there on
// goes without them). With a selection whose cursor is in an empty paragraph it does so to everything selected: bold,
// links, and the comments and footnotes, whose texts are kept in the character format.
// insertParagraph: what Enter does here. A selection goes first; the new paragraph has the format of the paragraph at the
// cursor, without what belongs to that one alone (a page break before it, a ruler below it).
void insertParagraph(QTextCursor &c);
// Would Qt's Enter clear the format of ordinary text at this cursor? (For the editors that leave the rest to Qt: ending
// a list or a quote, normal text after a heading.)
bool enterClearsFormat(const QTextCursor &c);

} // namespace text
} // namespace qb
