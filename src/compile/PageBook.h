#pragma once
// 0.116.0 (the revision pass): the finished pages of a manuscript for the screen. The page maker is the one of the PDF output and of
// printing (PdfExporter.cpp), so a page looks here as it does in the compiled file; the object keeps the pages, paints any of them in
// any size, and knows where each letter stands and from which place of the writer's text it came.
//
// A "place" is a position in the text as it stands on the pages (0 .. length of text()). Measures are millimeters from the upper left
// corner of the sheet. The places of the writer's text are positions in a document's plain text (QTextDocument::toPlainText(), one
// character for each cursor position).
//
// The manuscript must come from a Compiler with setReading(): only then its paragraphs say which text they are.
#include "compile/ExporterApi.h"
#include "compile/PdfExporter.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <memory>

class QPainter;

namespace qb {
namespace compile {

// What Compiler::setReading() notes beside the manuscript: the texts as they were when the pages were made
struct ReadingSource {
    QHash<QString, QString> texts; // document -> its plain text
};

class PageBook
{
public:
    // Lays everything out (progress::tick() is called on the way; a long book takes a few seconds). Null with the reason in *error
    static std::unique_ptr<PageBook> make(const Manuscript &m, const ReadingSource &source, QString *error);
    ~PageBook();
    PageBook(const PageBook &) = delete;
    PageBook &operator=(const PageBook &) = delete;

    int pageCount() const;
    QSizeF sheetMm() const;
    QString pageLabel(int page) const;  // the number as the book prints it ("12", "iv")
    bool leftHand(int page) const;      // an even number: the left page of an open book
    bool isBlank(int page) const;       // left empty so that a chapter begins on the right
    void paint(QPainter *painter, int page, double pixelsPerMm) const; // (0, 0) is the corner of the sheet

    struct Chapter {
        int level;
        QString title;
        int page;
        QString document;
    };
    QList<Chapter> chapters() const;    // the headings, in their order

    // ---- the letters
    QString text() const;
    // The place at a point of a page: between two letters, the nearest line within `reachMm` of the point; -1 when there is none
    int placeAt(int page, const QPointF &mm, double reachMm = 6) const;
    // The lines of a page (their rectangles, the text only): what a pen stroke is compared with
    struct Line {
        QRectF box;
        int from, to;
    };
    QList<Line> lines(int page) const;
    // The places of a line between two heights and x values
    int placeInLine(int page, int line, double xMm) const;
    QList<QRectF> area(int page, int from, int to) const; // one rectangle for each line that the range touches
    int pageOf(int place) const;        // -1: the place is on no page (an empty line that fell on a page break)
    // The whole words that a range touches (an empty range: the word at the place); punctuation that clings to them stays outside
    QPair<int, int> words(int from, int to) const;

    // ---- the writer's text
    struct Spot {
        QString document;
        bool title = false;             // the title of the document, which is not in its text
        int start = 0, end = 0;         // in the document's text
        bool operator==(const Spot &o) const { return document == o.document && title == o.title && start == o.start && end == o.end; }
    };
    // Where a range of the pages comes from: one spot for each document that it touches (numbers, separators and synopses come from
    // none). The range of a spot is what was taken, also when the compile format left something out in the middle
    QList<Spot> spots(int from, int to) const;
    // The ranges of the pages that show a spot (none: it is not in the book, or left out by the compile format)
    QList<QPair<int, int>> places(const Spot &spot) const;
    QString sourceText(const QString &document) const; // as it was when the pages were made

private:
    PageBook();
    struct Private;
    std::unique_ptr<Private> d;
};

// For each character of `shown` its position in `source`, or -1 (something that the compile format put in); one more entry for the
// end. Quotation marks, dashes, and capitals may differ (exported for the checks)
QList<int> alignTexts(const QString &shown, const QString &source);

} // namespace compile
} // namespace qb
