#pragma once
// The look of a compiled paragraph: what the style says (as in the DOCX
// writer's style sheet), with the formatting set by hand on top. One place for
// the built-in PDF and EPUB writers, so that they match the Word file.
#include "compile/ExporterApi.h"

#include <QFont>
#include <QString>

namespace qb {
namespace compile {
namespace look {

struct Para {
    QString family;
    double size = 12;               // points
    bool bold = false, italic = false;
    Qt::Alignment align = Qt::AlignLeft;
    double leftMm = 0, rightMm = 0, firstMm = 0;
    double beforePt = 0, afterPt = 0;
    double lineSpacing = 1;         // multiple (0 = see lineHeightPt)
    double lineHeightPt = 0;
    bool lineAtLeast = false;
    bool keepWithNext = false;
    QList<TabStop> tabs;
};

Para paragraph(const Manuscript &m, const Paragraph &p);
// The font of a run in a paragraph of this look.
QFont runFont(const Para &para, const Run &r);
double footnoteSize(const Manuscript &m);
double headerSize(const Manuscript &m);
// "i", "IV", "12" for page numbers
QString pageNumberText(int n, int style);
// 0.112.0: how far a header's line stands from the upper edge of the paper (a footer's from the lower edge): in the middle of
// the margin, 4 mm from the edge at least, and never into the text while the margin has room for the line
double headerDistanceMm(double marginMm, double lineMm);
// the paragraph that begins the section of paragraph i: the empty lines before a heading belong to it
int sectionStart(const Manuscript &m, int i);
// the paragraph the contents go before: the first chapter, or the first heading that the contents name; -1 = no contents
int contentsAt(const Manuscript &m);
// the paragraph with which the text begins when pages stand before it (front matter, title page, contents) and are numbered by
// themselves; -1 = the whole file is numbered as one. tocAt: the paragraph the contents go before (-1 = none)
int textStart(const Manuscript &m, int tocAt);
// facing pages: a right-hand page has an odd number, a left-hand page an even one
bool facingPages(const PageSettings &p);

} // namespace look
} // namespace compile
} // namespace qb
