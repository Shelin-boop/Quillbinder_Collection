// SPDX-License-Identifier: GPL-3.0-or-later
// Small repairs of 0.112.0 that have no suite of their own (xvfb-run -a ./qb_v0112r_tests /tmp/shots; exit code = number of failed checks):
//   - an encrypted project ("project.qbx" since 0.109.0) has the name of its folder in the lists of recent projects, and stands there once
//   - a picture in a compiled PDF: a line spacing of more than one line leaves no empty space below it
//   - Android: a PDF has the measures of the manuscript, also on a screen that Qt counts with 72 pixels to an inch
#include "compile/ExporterApi.h"
#include "compile/PdfExporter.h"
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/StartDialog.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QListWidget>
#include <QMenu>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QScreen>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>

using namespace qb;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }

// a project whose file is called as that of an encrypted one; returns the file
static QString neutralProject(const QString &dir, const QString &name, QString *before = nullptr)
{
    QString err;
    auto p = Project::create(dir, name, &err);
    if (!p || !p->save())
        return QString();
    const QString file = p->indexPath(), neutral = QFileInfo(file).absolutePath() + QStringLiteral("/project.qbx");
    p.reset();
    if (before)
        *before = file;
    return QFile::rename(file, neutral) ? neutral : QString();
}

static void names()
{
    std::printf("== the name of an encrypted project in the lists\n");
    const auto name = [](const char *file) { return Project::nameOf(QLatin1String(file)); };
    check(name("/books/Harbor Lights/Harbor Lights.qbx") == QLatin1String("Harbor Lights"), QStringLiteral("a project is called as its file"));
    check(name("/books/Harbor Lights/project.qbx") == QLatin1String("Harbor Lights"), QStringLiteral("an encrypted one as its folder"), name("/books/Harbor Lights/project.qbx"));
    check(name("/books/Dr. Smith, vol. 2/project.qbx") == QLatin1String("Dr. Smith, vol. 2"), QStringLiteral("... with a period in the name, too"), name("/books/Dr. Smith, vol. 2/project.qbx"));
    check(name("/books/Dr. Smith.quillbinder/project.qbx") == QLatin1String("Dr. Smith"), QStringLiteral("... and without the ending that the program gives the folder"), name("/books/Dr. Smith.quillbinder/project.qbx"));
    check(name("/books/Harbor.scriv/project.scrivx") == QLatin1String("Harbor") && name("/books/Harbor.scriv/Harbor.scrivx") == QLatin1String("Harbor"), QStringLiteral("... the same with a .scriv folder"));

    QTemporaryDir tmp;
    QString before;
    const QString file = neutralProject(tmp.path(), QStringLiteral("Harbor Lights"), &before), other = neutralProject(tmp.path(), QStringLiteral("Dr. Smith"));
    check(!file.isEmpty() && !other.isEmpty(), QStringLiteral("(two projects as encrypted ones are named)"));
    const QString gone = QDir::tempPath() + QStringLiteral("/qb-not-there-drive/Gone/Gone.qbx");
    AppSettings &as = AppSettings::instance();
    as.recentProjects = {other, before, gone};
    as.addRecent(file); // (as after "Encrypted project" was switched on: the file has its new name)
    check(as.recentProjects == QStringList({file, other, gone}), QStringLiteral("the entry from before it was encrypted goes; a project whose drive is not there stays"), as.recentProjects.join(QLatin1Char('\n')));

    StartDialog d(nullptr, true);
    d.show();
    QTest::qWait(100);
    QStringList shown;
    for (QListWidget *l : d.findChildren<QListWidget *>())
        for (int i = 0; i < l->count(); ++i)
            if (l->item(i)->data(Qt::UserRole).toString().endsWith(QLatin1String(".qbx")))
                shown << l->item(i)->text();
    check(shown.size() == 3 && shown.value(0) == QLatin1String("Harbor Lights") && shown.value(1) == QLatin1String("Dr. Smith"), QStringLiteral("the start window shows the names of the folders"), shown.join(QLatin1Char('|')));
    shot(&d, QStringLiteral("start-recent"));
    d.close();

    MainWindow w;
    QMenu *recent = nullptr;
    for (QMenu *m : w.findChildren<QMenu *>())
        if (m->title().contains(QLatin1String("Recent")))
            recent = m;
    check(recent != nullptr, QStringLiteral("(the Open Recent menu)"));
    if (!recent)
        return;
    QMetaObject::invokeMethod(recent, "aboutToShow");
    QStringList l;
    for (QAction *a : recent->actions())
        l << a->text();
    check(l.contains(QLatin1String("Harbor Lights")) && l.contains(QLatin1String("Dr. Smith")) && !l.contains(QLatin1String("project")), QStringLiteral("File > Open Recent, too"), l.join(QLatin1Char('|')));
}

// Where words stand on the pages of a PDF, in points: the left end and the lower end of each, the pages one below the other. (Qt PDF reads the
// file, as in v0112h: Linux's form of this suite asks poppler's pdftotext -bbox, which a tablet does not have. Qt PDF gives whole points.)
static QHash<QString, QPointF> places(const QString &pdf, const QStringList &words)
{
    QPdfDocument d;
    QHash<QString, QPointF> out;
    if (d.load(pdf) != QPdfDocument::Error::None)
        return out;
    double before = 0;
    for (int i = 0; i < d.pageCount(); ++i) {
        const QString text = d.getAllText(i).text();
        for (const QString &word : words)
            if (const qsizetype at = text.indexOf(word); at >= 0 && !out.contains(word)) {
                const QRectF r = d.getSelectionAtIndex(i, int(at), int(word.size())).boundingRectangle();
                out.insert(word, QPointF(r.left(), before + r.bottom()));
            }
        before += d.pagePointSize(i).height();
    }
    return out;
}

// The distance in points between the two words around a picture of 200 x 200 pt, and between two lines of one paragraph without one
struct Distances {
    double picture = 0, lines = 0;
};
static Distances distances(const QString &pdf)
{
    const QHash<QString, QPointF> p = places(pdf, {QStringLiteral("First"), QStringLiteral("Second"), QStringLiteral("Above"), QStringLiteral("Below")});
    if (p.size() != 4)
        return {};
    return {p[QStringLiteral("Below")].y() - p[QStringLiteral("Above")].y(), p[QStringLiteral("Second")].y() - p[QStringLiteral("First")].y()};
}

// The size in points of the blue picture on the first page
static QSizeF pictureSize(const QString &pdf)
{
    QPdfDocument d;
    if (d.load(pdf) != QPdfDocument::Error::None)
        return {};
    const QImage page = d.render(0, (d.pagePointSize(0) * 2).toSize()).convertToFormat(QImage::Format_ARGB32);
    QRect r;
    for (int y = 0; y < page.height(); ++y)
        for (int x = 0; x < page.width(); ++x) {
            const QColor c = page.pixelColor(x, y);
            if (c.alpha() > 200 && qAbs(c.red() - 0x40) < 24 && qAbs(c.green() - 0x70) < 24 && qAbs(c.blue() - 0xA0) < 24)
                r |= QRect(x, y, 1, 1);
        }
    return QSizeF(r.size()) / 2.0;
}

static void pictureInPdf()
{
    std::printf("== a picture in a PDF, with more than one line of spacing\n");
    compile::Manuscript m;
    m.fontFamily = QStringLiteral("Noto Serif");
    m.fontSize = 30; // (Qt PDF gives whole points, so the lines are far apart)
    m.firstLineIndentMm = 0;
    const auto text = [](const char *s) {
        compile::Run r;
        r.text = QLatin1String(s);
        return r;
    };
    compile::Run picture, wrap;
    picture.kind = compile::Run::Image;
    picture.image = QImage(400, 400, QImage::Format_RGB32);
    picture.image.fill(QColor(0x40, 0x70, 0xA0));
    picture.imageSize = QSizeF(200, 200);
    wrap.kind = compile::Run::LineBreak;
    compile::Paragraph lines, above, middle, below;
    lines.runs = {text("First"), wrap, text("Second")};
    above.runs = {text("Above")};
    middle.runs = {picture};
    below.runs = {text("Below")};
    QTemporaryDir tmp;
    const auto measured = [&](double spacing, const char *file) {
        m.lineSpacing = spacing;
        m.paragraphs = {lines, above, middle, below};
        const QString pdf = outDir + QLatin1Char('/') + QLatin1String(file);
        QString err;
        check(compile::writePdf(m, pdf, &err), QStringLiteral("(a PDF with %1 lines of spacing)").arg(spacing), err);
        return distances(pdf);
    };
    const Distances single = measured(1.0, "picture-1.00.pdf"), more = measured(1.25, "picture-1.25.pdf"), twice = measured(2.0, "picture-2.00.pdf");
    const QString seen = QStringLiteral("words around the picture %1, %2, %3 pt; lines %4, %5, %6 pt").arg(single.picture).arg(more.picture).arg(twice.picture).arg(single.lines).arg(more.lines).arg(twice.lines);
    std::printf("      %s\n", qPrintable(seen));
    check(single.lines > 30 && qAbs(more.lines - single.lines * 1.25) < 2.0 && qAbs(twice.lines - single.lines * 2.0) < 2.5, QStringLiteral("the lines of the text have their spacing"), seen);
    // (two lines more than with single spacing: that of the word above, and that of the picture)
    check(single.picture > 205 && qAbs((more.picture - single.picture) - 2 * (more.lines - single.lines)) < 3.1 && qAbs((twice.picture - single.picture) - 2 * (twice.lines - single.lines)) < 3.1,
          QStringLiteral("the picture's line gets the same space as a line of text, not a part of the picture's height"), seen);
    // text and a picture in one paragraph: the lines without the picture keep their distance
    lines.runs = {text("First"), wrap, text("Second"), wrap, picture};
    const Distances mixed = measured(1.25, "picture-in-text.pdf");
    check(mixed.lines > 30 && qAbs(mixed.lines - more.lines) < 1.6, QStringLiteral("a paragraph with text and a picture: the text keeps its spacing"), QStringLiteral("%1 and %2 pt").arg(mixed.lines).arg(more.lines));

    // Android 0.112.0: what Qt scales to the page itself (pictures, fixed line heights, tab stops) was a third too large in a tablet's PDFs
    const QSizeF size = pictureSize(outDir + QStringLiteral("/picture-1.00.pdf"));
    const QScreen *screen = QGuiApplication::primaryScreen();
    const QString dpi = QStringLiteral("(a screen of %1 pixels to an inch)").arg(screen ? screen->logicalDotsPerInchY() : 0);
    check(qAbs(size.width() - 200) < 2 && qAbs(size.height() - 200) < 2, QStringLiteral("a picture of 200 x 200 points has this size in the PDF ") + dpi,
          QStringLiteral("%1 x %2 pt").arg(size.width()).arg(size.height()));
    compile::Run tab;
    tab.kind = compile::Run::Tab;
    compile::Paragraph fixed, tabbed;
    // (words without a letter that goes below the line: Qt PDF gives the box of the letters themselves)
    fixed.runs = {text("Fixed"), wrap, text("Lower"), wrap, text("Last")};
    fixed.direct = compile::Paragraph::DLine;
    fixed.lineHeightPt = 60;
    tabbed.runs = {text("Tab"), tab, text("Stop")};
    tabbed.direct = compile::Paragraph::DTabs;
    tabbed.tabs = {{90, compile::TabStop::Left}};
    m.lineSpacing = 1.0;
    m.paragraphs = {fixed, tabbed};
    const QString pdf = outDir + QStringLiteral("/measures.pdf");
    QString err;
    check(compile::writePdf(m, pdf, &err), QStringLiteral("(a PDF with a fixed line height and a tab stop)"), err);
    const QHash<QString, QPointF> at = places(pdf, {QStringLiteral("Fixed"), QStringLiteral("Lower"), QStringLiteral("Last"), QStringLiteral("Tab"), QStringLiteral("Stop")});
    const double line1 = at[QStringLiteral("Lower")].y() - at[QStringLiteral("Fixed")].y(), stop = (at[QStringLiteral("Stop")].x() - at[QStringLiteral("Tab")].x()) * 25.4 / 72;
    check(at.size() == 5 && qAbs(line1 - 60) < 1.6, QStringLiteral("a line height of 60 points is one"), QStringLiteral("%1 pt").arg(line1));
    check(at.size() == 5 && qAbs(stop - 90) < 1.5, QStringLiteral("a tab stop at 90 mm stands there"), QStringLiteral("%1 mm").arg(stop));
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0112rTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0112rTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    names();
    pictureInPdf();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
