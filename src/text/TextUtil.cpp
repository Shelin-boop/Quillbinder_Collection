#include "text/TextUtil.h"

#include <QDomImplementation>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QGuiApplication>
#include <QPalette>
#include <QTextDocument>
#include <QTextFragment>

#include <cmath>

namespace qb {
namespace text {

// Backgrounds are drawn translucent so that they work on light and dark
// editor backgrounds alike (the stored colours stay opaque).
static QColor tint(QColor c, int alpha)
{
    c.setAlpha(alpha);
    return c;
}

static double luminanceOf(const QColor &c)
{
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

static double contrastOf(const QColor &a, const QColor &b)
{
    const double la = luminanceOf(a), lb = luminanceOf(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

// 0.105.0 (item 248): the editor's paper as the theme shows it now (the open project's look); unset: the palette's Base
static QColor s_notePaper;
void setNotePaper(const QColor &paper) { s_notePaper = paper; }
QColor notePaper() { return s_notePaper; }

// 0.100.0 (U-29): the default red of an inline annotation, made lighter on a dark editor (darker on a light one) until its text
// reaches 4.8 : 1 (a margin over 4.5 : 1, because the painted mark differs a little from this blend) on the mark over the editor's background; a color the writer chose is shown as it is.
// 0.105.0 (item 248): the editor's background is its paper, not the window's palette: a project that keeps its light look in the dark
// program showed the red made lighter for a dark editor on its light paper (1.77 : 1)
static QColor readableAnnotation(const QColor &ink)
{
    QColor base = s_notePaper;
    if (!base.isValid()) {
        if (!qGuiApp) // (a program without a window system: no editor)
            return ink;
        base = QGuiApplication::palette().color(QPalette::Base);
    }
    if (!base.isValid())
        return ink;
    const double a = 28.0 / 255.0; // (the mark is drawn with this much of its color)
    const QColor behind = QColor::fromRgbF(base.redF() * (1 - a) + ink.redF() * a, base.greenF() * (1 - a) + ink.greenF() * a,
                                           base.blueF() * (1 - a) + ink.blueF() * a);
    QColor c = ink;
    for (int i = 0; i < 40 && contrastOf(c, behind) < 4.8; ++i)
        c = luminanceOf(base) < 0.5 ? c.lighter(108) : c.darker(108);
    return c;
}

void applyNoteDisplay(QTextCharFormat &cf)
{
    const auto kind = NoteKind(cf.property(props::NoteKind).toInt());
    QColor c = cf.property(props::NoteColor).value<QColor>();
    switch (kind) {
    case NoteKind::InlineAnnotation: {
        const bool own = c.isValid();
        if (!own)
            c = defaultAnnotationColor();
        cf.setForeground(own ? c : readableAnnotation(c));
        cf.setBackground(tint(c, 28));
        break;
    }
    case NoteKind::InlineFootnote:
        cf.setBackground(tint(footnoteBubbleColor(), 110));
        cf.clearForeground();
        break;
    case NoteKind::Comment:
        if (!c.isValid())
            c = defaultCommentColor();
        cf.setBackground(tint(c, 170));
        // a light mark (the default is yellow) stays light on a dark editor, so the text on it must be dark whatever the theme's
        // text color is (0.100.0: the light text of the dark theme on the yellow mark had a contrast of 1.8 : 1); the text color of a
        // note is never saved (DirectFormat::charSpec skips pieces with a note kind)
        if (c.lightnessF() > 0.6)
            cf.setForeground(QColor(20, 20, 20));
        else
            cf.clearForeground();
        break;
    case NoteKind::LinkedFootnote:
        cf.setBackground(tint(QColor(150, 150, 150), 90));
        cf.setUnderlineStyle(QTextCharFormat::DotLine);
        cf.clearForeground();
        break;
    case NoteKind::None:
        break;
    }
}

int convertNotes(QTextDocument *doc, bool commentsInline, bool footnotesInline, bool annotationsAreComments)
{
    struct Range {
        NoteKind kind;
        QString id, noteText;
        QColor color;
        int start, end;
    };
    QList<Range> ranges;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            const QTextCharFormat cf = fr.charFormat();
            const auto kind = NoteKind(cf.intProperty(props::NoteKind));
            if (kind == NoteKind::None)
                continue;
            const QString id = cf.stringProperty(props::NoteId);
            if (!ranges.isEmpty() && ranges.last().id == id && !id.isEmpty() && ranges.last().end == fr.position()) {
                ranges.last().end = fr.position() + fr.length();
                continue;
            }
            ranges.append({kind, id, cf.stringProperty(props::NoteText), cf.property(props::NoteColor).value<QColor>(), fr.position(),
                           fr.position() + fr.length()});
        }
    int changed = 0;
    QTextCursor all(doc);
    all.beginEditBlock();
    // from the end, so that the positions before stay right
    for (int i = int(ranges.size()) - 1; i >= 0; --i) {
        const Range &r = ranges.at(i);
        QTextCursor c(doc);
        c.setPosition(r.start);
        c.setPosition(r.end, QTextCursor::KeepAnchor);
        const bool toInline = (r.kind == NoteKind::Comment && commentsInline) || (r.kind == NoteKind::LinkedFootnote && footnotesInline);
        const bool toLinked = (r.kind == NoteKind::InlineFootnote && !footnotesInline)
                              || (r.kind == NoteKind::InlineAnnotation && !commentsInline && annotationsAreComments);
        if (toInline) {
            // the anchor text stays plain; the note's text follows it in the flow
            QTextCharFormat plain = c.charFormat();
            clearNoteProps(plain);
            c.setCharFormat(plain);
            if (!r.noteText.trimmed().isEmpty()) {
                QTextCharFormat nf = plain;
                nf.merge(noteFormat(r.kind == NoteKind::Comment ? NoteKind::InlineAnnotation : NoteKind::InlineFootnote, r.id, QString(),
                                    r.kind == NoteKind::Comment ? r.color : QColor()));
                QTextCursor at(doc);
                at.setPosition(r.end);
                at.insertText(r.noteText.trimmed(), nf);
            }
            ++changed;
        } else if (toLinked) {
            // the word before the note becomes the anchor of a linked note with its text
            const QString noteText = c.selectedText().trimmed();
            QTextCursor word(doc);
            word.setPosition(r.start);
            const int blockStart = word.block().position();
            int end = r.start;
            while (end > blockStart && doc->characterAt(end - 1).isSpace())
                --end;
            int start = end;
            while (start > blockStart && !doc->characterAt(start - 1).isSpace())
                --start;
            if (start == end || noteText.isEmpty())
                continue;   // no word to hang it on: it stays inline
            c.removeSelectedText();
            word.setPosition(start);
            word.setPosition(end, QTextCursor::KeepAnchor);
            QTextCharFormat cf = word.charFormat();
            clearNoteProps(cf);
            cf.merge(noteFormat(r.kind == NoteKind::InlineFootnote ? NoteKind::LinkedFootnote : NoteKind::Comment, r.id, noteText,
                                r.kind == NoteKind::InlineAnnotation ? r.color : QColor()));
            word.setCharFormat(cf);
            ++changed;
        }
    }
    all.endEditBlock();
    return changed;
}

QTextCharFormat noteFormat(NoteKind kind, const QString &id, const QString &noteText, const QColor &color)
{
    QTextCharFormat cf;
    cf.setProperty(props::NoteKind, int(kind));
    if (!id.isEmpty())
        cf.setProperty(props::NoteId, id);
    if (isLinkedNote(kind))
        cf.setProperty(props::NoteText, noteText);
    if (color.isValid())
        cf.setProperty(props::NoteColor, color);
    applyNoteDisplay(cf);
    return cf;
}

QTextCharFormat highlightFormat(const QColor &color)
{
    QTextCharFormat cf;
    cf.setProperty(props::Highlight, true);
    // 0.95.0: the picked color, drawn fully (it was drawn with alpha 160, so a light green over a dark field showed as a
    // different green); the text on it is made readable on screen only (SpellHighlighter)
    QColor c = color.isValid() ? color : QColor(255, 240, 80);
    c.setAlpha(255);
    cf.setBackground(c);
    return cf;
}

QTextCharFormat withoutPicture(const QTextCharFormat &cf)
{
    QTextCharFormat out = cf;
    if (!out.isImageFormat())
        return out;
    out.setObjectType(QTextFormat::NoObject);
    for (int p : {int(QTextFormat::ImageName), int(QTextFormat::ImageTitle), int(QTextFormat::ImageAltText),
                  int(QTextFormat::ImageWidth), int(QTextFormat::ImageHeight), int(QTextFormat::ImageQuality)})
        out.clearProperty(p);
    return out;
}

QList<QPair<QString, QTextCharFormat>> pictureSafePieces(const QString &text, const QTextCharFormat &cf)
{
    QList<QPair<QString, QTextCharFormat>> out;
    if (!cf.isImageFormat()) {
        out.append({text, cf});
        return out;
    }
    const QTextCharFormat plain = withoutPicture(cf);
    QString run;
    for (const QChar c : text) {
        if (c == QChar::ObjectReplacementCharacter) {
            if (!run.isEmpty()) {
                out.append({run, plain});
                run.clear();
            }
            out.append({QString(c), cf});
        } else {
            run += c;
        }
    }
    if (!run.isEmpty())
        out.append({run, plain});
    return out;
}

QTextCharFormat linkFormat(const QString &href)
{
    QTextCharFormat cf;
    cf.setAnchor(true);
    cf.setAnchorHref(href);
    cf.setFontUnderline(true);
    cf.setForeground(QColor(30, 90, 200));
    return cf;
}

namespace {
QList<QColor> &ownRevisionColors()
{
    static QList<QColor> c; // File > Options > Editing > Revisions (0.21); empty = the standard colors
    return c;
}
} // namespace

QList<QColor> standardRevisionColors()
{
    return {QColor(200, 0, 0), QColor(0, 90, 200), QColor(0, 140, 60), QColor(150, 0, 170), QColor(210, 110, 0)};
}

void setRevisionColors(const QList<QColor> &colors) { ownRevisionColors() = colors.size() == 5 ? colors : QList<QColor>(); }

QColor revisionColor(int level)
{
    if (level < 1)
        return QColor();
    const QList<QColor> &own = ownRevisionColors();
    return own.size() == 5 ? own[(level - 1) % 5] : standardRevisionColors()[(level - 1) % 5];
}

QTextCharFormat revisionFormat(int level)
{
    QTextCharFormat cf;
    cf.setProperty(props::Revision, level);
    cf.setForeground(revisionColor(level));
    return cf;
}

void clearNoteProps(QTextCharFormat &cf)
{
    const bool had = cf.hasProperty(props::NoteKind) || cf.hasProperty(props::Highlight);
    cf.clearProperty(props::NoteKind);
    cf.clearProperty(props::NoteId);
    cf.clearProperty(props::NoteText);
    cf.clearProperty(props::NoteColor);
    cf.clearProperty(props::Highlight);
    if (had) {
        cf.clearBackground();
        cf.clearForeground();
        if (cf.underlineStyle() == QTextCharFormat::DotLine)
            cf.setUnderlineStyle(QTextCharFormat::NoUnderline);
    }
}

static bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('\'') || c == QChar(0x2019) || c == QLatin1Char('-');
}

// 0.64.2: what belongs to the word at plain[i], beyond isWordChar: combining marks (an accent written as
// a character of its own, "e" + U+0301), letters outside the first Unicode plane (two UTF-16 units), and a
// comma, period or apostrophe between two digits ("3,500", "1.000.000" are one word, as in Unicode's word rules)
static bool belongsToWord(const QString &plain, int i, bool inWord, bool *letter)
{
    const QChar c = plain.at(i);
    *letter = false;
    if (c.isHighSurrogate() && i + 1 < plain.size() && plain.at(i + 1).isLowSurrogate()) {
        const char32_t u = QChar::surrogateToUcs4(c, plain.at(i + 1));
        *letter = QChar::isLetterOrNumber(u);
        return *letter || (inWord && QChar::isMark(u));
    }
    if (c.isLowSurrogate() && i > 0 && plain.at(i - 1).isHighSurrogate()) {
        const char32_t u = QChar::surrogateToUcs4(plain.at(i - 1), c);
        *letter = QChar::isLetterOrNumber(u);
        return *letter || (inWord && QChar::isMark(u));
    }
    if (c.isLetterOrNumber()) {
        *letter = true;
        return true;
    }
    if (isWordChar(c))
        return true;
    if (inWord && c.isMark())
        return true;
    if (inWord && (c == QLatin1Char(',') || c == QLatin1Char('.') || c == QChar(0x066B) || c == QChar(0x066C))
        && i > 0 && plain.at(i - 1).isDigit() && i + 1 < plain.size() && plain.at(i + 1).isDigit())
        return true;
    return false;
}

Counts count(const QString &plain)
{
    Counts r;
    bool inWord = false;
    bool wordHasAlnum = false;
    bool paraHasText = false;
    for (int i = 0; i < plain.size(); ++i) {
        const QChar c = plain.at(i);
        if (c == QChar(0xFFFC))
            continue; // object replacement (images)
        if (c == QLatin1Char('\n') || c == QChar::ParagraphSeparator) {
            if (paraHasText)
                ++r.paragraphs;
            paraHasText = false;
        } else {
            ++r.chars;
            if (!c.isSpace()) {
                ++r.charsNoSpaces;
                paraHasText = true;
            }
        }
        bool letter = false;
        if (belongsToWord(plain, i, inWord, &letter)) {
            if (!inWord) {
                inWord = true;
                wordHasAlnum = false;
            }
            if (letter)
                wordHasAlnum = true;
        } else {
            if (inWord && wordHasAlnum)
                ++r.words;
            inWord = false;
        }
    }
    if (inWord && wordHasAlnum)
        ++r.words;
    if (paraHasText)
        ++r.paragraphs;
    return r;
}

int countWords(const QString &plain) { return count(plain).words; }

QString plainText(const QTextDocument *doc, bool includeAnnotations)
{
    QString out;
    out.reserve(doc->characterCount());
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b != doc->begin())
            out += QLatin1Char('\n');
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.isValid())
                continue;
            if (!includeAnnotations
                && NoteKind(f.charFormat().property(props::NoteKind).toInt()) == NoteKind::InlineAnnotation)
                continue;
            out += f.text();
        }
    }
    out.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return out;
}

Counts countDocument(const QTextDocument *doc) { return count(plainText(doc)); }

QString previewText(const QString &plain, int maxChars)
{
    QString s = plain.left(maxChars * 2);
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    s = s.simplified();
    if (s.size() > maxChars) {
        s.truncate(maxChars);
        const int sp = s.lastIndexOf(QLatin1Char(' '));
        if (sp > maxChars / 2)
            s.truncate(sp);
        s += QChar(0x2026);
    }
    return s;
}

QString firstLineTitle(const QTextDocument *doc, int maxChars)
{
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QString line;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.isValid() || f.charFormat().isImageFormat())
                continue;
            const NoteKind k = NoteKind(f.charFormat().property(props::NoteKind).toInt());
            if (k == NoteKind::InlineAnnotation || k == NoteKind::InlineFootnote)
                continue;
            line += f.text();
        }
        line.remove(QChar::ObjectReplacementCharacter);
        line.replace(QChar::LineSeparator, QLatin1Char(' '));
        line = line.simplified();
        bool words = false;
        for (const QChar ch : std::as_const(line))
            if (ch.isLetterOrNumber()) {
                words = true;
                break;
            }
        if (!words)
            continue;
        if (line.size() > maxChars) {
            const int sp = line.lastIndexOf(QLatin1Char(' '), maxChars);
            line.truncate(sp > maxChars / 2 ? sp : maxChars);
            // no comma or colon left hanging at the end
            while (!line.isEmpty() && QStringLiteral(",;:-–—").contains(line.back()))
                line.chop(1);
            line = line.trimmed();
        }
        return line;
    }
    return QString();
}

bool isUntitled(const QString &title)
{
    const QString t = title.trimmed();
    // 0.70.0: also the German name, whatever language the program speaks now (a project made in either)
    return t.isEmpty() || t == QLatin1String("Untitled") || t == QStringLiteral("Unbenannt") || t == QObject::tr("Untitled");
}

QString safeFileName(const QString &title)
{
    QString s = title.trimmed();
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1F]"));
    s.replace(bad, QStringLiteral("_"));
    if (s.isEmpty())
        s = QStringLiteral("Untitled");
    if (s.size() > 80)
        s.truncate(80);
    return s;
}

// Qt 6.12 (0.80.0): QDom's default policy for characters XML does not allow became ReturnNullNode, so a text node
// with a control character (a synopsis or note pasted from another program) was left out of the project file
// without a word. As with Qt 6.4: QDom accepts them, and xmlSafeBytes takes them out of what is written. Set here,
// in the file every XML writer of the program uses, before main() runs.
[[maybe_unused]] static const bool s_domAcceptsAllText = [] {
    QDomImplementation::setInvalidDataPolicy(QDomImplementation::AcceptInvalidChars);
    return true;
}();

QByteArray xmlSafeBytes(const QByteArray &utf8, int *removed)
{
    int n = 0;
    QByteArray out;
    out.reserve(utf8.size());
    const int size = int(utf8.size());
    for (int i = 0; i < size; ++i) {
        const uchar c = uchar(utf8.at(i));
        if (c < 0x20 && c != 0x09 && c != 0x0A && c != 0x0D) {
            ++n;
            if (c == 0x0B || c == 0x0C)
                out.append(' ');
            continue;
        }
        // U+FFFE and U+FFFF: EF BF BE / EF BF BF
        if (c == 0xEF && i + 2 < size && uchar(utf8.at(i + 1)) == 0xBF
            && (uchar(utf8.at(i + 2)) == 0xBE || uchar(utf8.at(i + 2)) == 0xBF)) {
            ++n;
            i += 2;
            continue;
        }
        out.append(char(c));
    }
    if (removed)
        *removed = n;
    return n ? out : utf8;
}

void insertParagraph(QTextCursor &c)
{
    QTextBlockFormat bf = c.blockFormat();
    const QTextCharFormat cf = c.charFormat();
    bf.clearProperty(QTextFormat::PageBreakPolicy);
    bf.clearProperty(props::PageBreak);
    bf.clearProperty(QTextFormat::BlockTrailingHorizontalRulerWidth);
    c.beginEditBlock();
    c.insertBlock(bf, cf); // (takes the selection out first)
    c.endEditBlock();
}

bool enterClearsFormat(const QTextCursor &c)
{
    if (!c.block().text().isEmpty())
        return false;
    if (c.hasSelection())
        return true;
    const QTextBlockFormat bf = c.blockFormat();
    return !c.currentList() && bf.headingLevel() == 0 && !bf.hasProperty(QTextFormat::BlockQuoteLevel)
           && !bf.hasProperty(QTextFormat::BlockCodeFence) && !bf.hasProperty(QTextFormat::BlockCodeLanguage);
}

} // namespace text
} // namespace qb
