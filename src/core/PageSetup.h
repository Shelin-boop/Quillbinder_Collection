#pragma once
// A paper with its margins: that of the page view (View > Text Editing > Page
// View), of compiled files, and of the printer (core/ProjectPapers.h).

#include <QList>
#include <QSizeF>
#include <QString>
#include <QVariantMap>

namespace qb {

struct PageSetup {
    QString paper = QStringLiteral("A4"); // name of a preset, or "Custom"
    double width = 210, height = 297;     // mm, portrait
    bool landscape = false;
    double left = 25, right = 25, top = 25, bottom = 25; // mm

    QSizeF sizeMm() const { return landscape ? QSizeF(height, width) : QSizeF(width, height); }
    // Brings every value into a range a page can be drawn with.
    PageSetup normalized() const;
    bool operator==(const PageSetup &o) const;
    bool operator!=(const PageSetup &o) const { return !(*this == o); }
    // The same sheet, whatever its name, and (looksLike) the same margins; what the fields of the windows round away (up
    // to 0.005 in) counts as the same.
    bool sameSize(const PageSetup &o) const;
    bool looksLike(const PageSetup &o) const;

    QVariantMap toVariant() const;
    static PageSetup fromVariant(const QVariantMap &m, const PageSetup &fallback);

    struct Paper {
        QString name;
        double w, h; // mm, portrait
    };
    static QList<Paper> papers();
    // A4 with 25 mm margins, or US Letter with 1 inch where that is the usual paper.
    static PageSetup forLocale();
    // The page of new projects (File > Paper Size and Margins).
    static PageSetup standard();
    static void setStandard(const PageSetup &s);
    // This page on another paper: a name of papers(), portrait; or the paper of s. The margins stay.
    PageSetup onPaper(const QString &name) const;
    PageSetup withSizeOf(const PageSetup &s) const;
};

// How many pixels Qt counts to an inch: 96 on a PC, 72 on Android (its plugin's logicalDotsPerInch; the screen's own scale is not in it).
// The letters of a text get their size by it, and all that a QTextDocument scales to a page by itself (pictures, fixed line heights, tab
// stops, the lines of tables). The program's own measures (sheets, indents, pictures in a text) have 96 pixels to an inch everywhere.
double screenDpi();

// A page in pixels at a zoom factor. Pages follow one another in the text
// layout every step() pixels; gap is the space between two sheets.
struct PageMetrics {
    int paperW = 794, paperH = 1123;
    int left = 94, right = 94, top = 94, bottom = 94;
    int gap = 20;
    int step() const { return paperH + gap; }
    int gapAbove() const { return gap / 2; }          // above a sheet
    int gapBelow() const { return gap - gap / 2; }    // below a sheet
    bool operator==(const PageMetrics &o) const
    {
        return paperW == o.paperW && paperH == o.paperH && left == o.left && right == o.right && top == o.top
               && bottom == o.bottom && gap == o.gap;
    }
    static PageMetrics from(const PageSetup &s, double zoom);
};

} // namespace qb
