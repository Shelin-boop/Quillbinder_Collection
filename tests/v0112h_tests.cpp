// 0.112.0: page numbers, headers and footers of Compile (xvfb-run -a ./qb_v0112h_tests /tmp/shots; exit code = number of failed checks).
//   numbers   page 1 is the first page of the text: front matter, title page and contents are not counted, or are numbered i, ii, iii, or
//             are counted as before, in the PDF and in the Word file; formats made before 0.112.0
//   margins   a header or footer stays inside its margin: in the Word file the text keeps its place, however small the margin
//   mirrored  inside and outside, like the margins
//   window    the Page page of the format editor, English and German
// Qt PDF reads the files; soffice, when it is installed, lays the Word files out.
// QB_TEST_KEEP=<dir>: the files of this run are copied there.
#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/DocxWriter.h"
#include "compile/Look.h"
#include "compile/PdfExporter.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/Zip.h"
#include "ui/AppSettings.h"
#include "ui/CompileDialog.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QProcess>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QTranslator>

#include <cstdio>

using namespace qb;
using namespace qb::compile;

static int failures = 0;
static QString work; // the files of this run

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

static QString run(const QString &prog, const QStringList &args)
{
    QProcess pr;
    pr.start(prog, args);
    if (!pr.waitForFinished(240000)) {
        pr.kill();
        pr.waitForFinished(5000);
        return QString();
    }
    return QString::fromUtf8(pr.readAllStandardOutput());
}

static bool have(const QString &prog) { return !QStandardPaths::findExecutable(prog).isEmpty(); }

static void keep(const QString &path)
{
    const QString dir = qEnvironmentVariable("QB_TEST_KEEP");
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    const QString to = QDir(dir).filePath(QFileInfo(path).fileName());
    QFile::remove(to);
    QFile::copy(path, to);
}

// ---------------------------------------------------------------- a page as the reader sees it

struct Word {
    QString text;
    double x0, y0, x1, y1; // mm from the upper left corner
};
struct Page {
    double w = 0, h = 0; // mm
    QList<Word> words;
    // the words of the header (footer): those that lie in the margin; as "text@left edge in mm"
    QStringList band(double from, double to) const
    {
        QStringList out;
        for (const Word &x : words)
            if ((x.y0 + x.y1) / 2 >= from && (x.y0 + x.y1) / 2 <= to)
                out << x.text;
        return out;
    }
    const Word *find(const QString &text, double from, double to) const
    {
        for (const Word &x : words)
            if (x.text == text && (x.y0 + x.y1) / 2 >= from && (x.y0 + x.y1) / 2 <= to)
                return &x;
        return nullptr;
    }
    QString all() const
    {
        QStringList out;
        for (const Word &x : words)
            out << x.text;
        return out.join(QLatin1Char(' '));
    }
};

// (Qt PDF reads the files, on every system in the same way: Linux's form of this suite asks poppler's pdftotext -bbox, which a tablet
// does not have, and the pdftotext that comes with Git for Windows does not know -bbox)
static QList<Page> pagesOf(const QString &pdf)
{
    QPdfDocument d;
    if (d.load(pdf) != QPdfDocument::Error::None)
        return {};
    // (every question for a place reads the page anew, so a line of the text is measured once; the words of a short line, as those of
    // headers and footers are, one by one)
    static const QRegularExpression lineRe(QStringLiteral("[^\\r\\n]*\\S")), wordRe(QStringLiteral("\\S+"));
    const double mm = 25.4 / 72.0;
    QList<Page> out;
    for (int i = 0; i < d.pageCount(); ++i) {
        Page pg;
        pg.w = d.pagePointSize(i).width() * mm;
        pg.h = d.pagePointSize(i).height() * mm;
        const QString text = d.getAllText(i).text();
        auto place = [&d, i](qsizetype at, qsizetype length) { return d.getSelectionAtIndex(i, int(at), int(length)).boundingRectangle(); };
        for (auto li = lineRe.globalMatch(text); li.hasNext();) {
            const auto line = li.next();
            QList<QRegularExpressionMatch> words;
            for (auto it = wordRe.globalMatch(line.captured()); it.hasNext();)
                words << it.next();
            const bool each = words.size() <= 4;
            const QRectF whole = each ? QRectF() : place(line.capturedStart(), line.capturedLength());
            for (const QRegularExpressionMatch &w : words) {
                const QRectF r = each ? place(line.capturedStart() + w.capturedStart(), w.capturedLength()) : whole;
                pg.words.append({w.captured(), r.left() * mm, r.top() * mm, r.right() * mm, r.bottom() * mm});
            }
        }
        out << pg;
    }
    return out;
}

// the footers of all pages, "|" between the pages ("-" = none)
static QString footers(const QList<Page> &pages, double marginMm)
{
    QStringList out;
    for (const Page &p : pages) {
        const QStringList b = p.band(p.h - marginMm, p.h);
        out << (b.isEmpty() ? QStringLiteral("-") : b.join(QLatin1Char(' ')));
    }
    return out.join(QLatin1Char('|'));
}

// ---------------------------------------------------------------- the project and the files

static QString longText(int n, const QString &what)
{
    QStringList s;
    for (int i = 0; i < n; ++i)
        s << QStringLiteral("%1 line %2 tells how the keeper climbed the stairs again, counting each step as his father had taught him, "
                            "while the lamp turned its slow white eye over the water.")
                 .arg(what)
                 .arg(i + 1);
    return s.join(QLatin1Char(' '));
}

static void write(Project *p, BinderItem *it, const QStringList &paras)
{
    QTextCursor c(p->docs()->text(it->id));
    for (int i = 0; i < paras.size(); ++i) {
        if (i > 0)
            c.insertBlock();
        c.insertText(paras[i], QTextCharFormat());
    }
}

struct Sample {
    std::unique_ptr<Project> p;
    BinderItem *front = nullptr;
};

// a novel of three chapters; front matter: a title page and a dedication
static Sample makeSample(const QString &name)
{
    Sample s;
    QString err;
    s.p = Project::create(work + QLatin1Char('/') + name, QStringLiteral("The Lighthouse"), &err);
    Project *p = s.p.get();
    const QString chapter = newId(), scene = newId(), title = newId();
    p->sectionTypes = {{chapter, QStringLiteral("Chapter")}, {scene, QStringLiteral("Scene")}, {title, QStringLiteral("Title Page")}};
    p->structureDefaults.folders = {chapter};
    p->structureDefaults.files = {scene};
    p->structureDefaults.fileGroups = {scene};
    for (int c = 0; c < 3; ++c) {
        BinderItem *ch = p->model()->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Chapter"));
        BinderItem *sc = p->model()->createItem(ch, -1, ItemType::Text, QStringLiteral("Scene"));
        QStringList paras;
        for (int i = 0; i < 8; ++i)
            paras << longText(6, QStringLiteral("Body%1").arg(c + 1));
        write(p, sc, paras);
    }
    s.front = p->model()->createItem(p->root(), -1, ItemType::Folder, QStringLiteral("Front Matter"));
    BinderItem *tp = p->model()->createItem(s.front, -1, ItemType::Text, QStringLiteral("Title Page"));
    tp->sectionType = title;
    write(p, tp, {QStringLiteral("THELIGHTHOUSE"), QStringLiteral("Ann Keeper")});
    BinderItem *de = p->model()->createItem(s.front, -1, ItemType::Text, QStringLiteral("Dedication"));
    de->sectionType = title;
    write(p, de, {QStringLiteral("DEDICATION for all who keep a light")});
    p->compile.frontMatterId = s.front->id;
    p->save(&err);
    return s;
}

static Format plainFormat()
{
    Format f = formatByName(QStringLiteral("Manuscript (Times)"));
    f.name = QStringLiteral("Test");
    f.builtin = false;
    f.fontFamily = QStringLiteral("Liberation Serif");
    f.fontSize = 12;
    f.lineSpacing = 1.5;
    f.page = PageSettings();
    f.page.widthMm = 148;
    f.page.heightMm = 210;
    f.page.marginTopMm = f.page.marginBottomMm = f.page.marginLeftMm = f.page.marginRightMm = 20;
    f.page.footerCenter = QStringLiteral("<$p>");
    return f;
}

static Manuscript build(Project *p, const Format &f)
{
    AuthorInfo a;
    a.forename = QStringLiteral("Ann");
    a.surname = QStringLiteral("Keeper");
    Compiler c(p, f, p->compile, a);
    return c.build();
}

static QList<Page> pdf(Project *p, const Format &f, const QString &name)
{
    const QString path = work + QLatin1Char('/') + name + QStringLiteral(".pdf");
    QString err;
    if (!writePdf(build(p, f), path, &err))
        std::printf("      %s\n", qPrintable(err));
    keep(path);
    return pagesOf(path);
}

struct Docx {
    QString path, doc, styles, settings, header1, header2, footer1, footer2;
    QStringList bad;           // parts that are not well-formed
    QList<QDomElement> sects;  // the sections, in their order
    QDomDocument dom;
};

static Docx docx(Project *p, const Format &f, const QString &name)
{
    Docx d;
    d.path = work + QLatin1Char('/') + name + QStringLiteral(".docx");
    QString err;
    DocxExporter x;
    if (!x.exportManuscript(build(p, f), d.path, &err))
        std::printf("      %s\n", qPrintable(err));
    keep(d.path);
    ZipReader z(d.path);
    for (const QString &n : z.fileNames()) {
        QDomDocument t;
        if ((n.endsWith(QLatin1String(".xml")) || n.endsWith(QLatin1String(".rels"))) && !t.setContent(z.fileData(n)))
            d.bad << n;
    }
    auto part = [&z](const char *n) {
        const QString name = QStringLiteral("word/") + QLatin1String(n);
        return z.fileNames().contains(name) ? QString::fromUtf8(z.fileData(name)) : QString();
    };
    d.doc = part("document.xml");
    d.styles = part("styles.xml");
    d.settings = part("settings.xml");
    d.header1 = part("header1.xml");
    d.header2 = part("header2.xml");
    d.footer1 = part("footer1.xml");
    d.footer2 = part("footer2.xml");
    d.dom.setContent(d.doc);
    const QDomNodeList l = d.dom.elementsByTagName(QStringLiteral("w:sectPr"));
    for (int i = 0; i < l.size(); ++i)
        d.sects << l.at(i).toElement();
    return d;
}

static QString attr(const QDomElement &sect, const char *child, const char *name)
{
    return sect.firstChildElement(QLatin1String(child)).attribute(QLatin1String(name));
}

// the Word file as LibreOffice lays it out (empty when it is not installed)
static QList<Page> laidOut(const Docx &d)
{
    if (!have(QStringLiteral("soffice")))
        return {};
    const QString out = work + QStringLiteral("/laid-out");
    QDir().mkpath(out);
    run(QStringLiteral("soffice"), {QStringLiteral("-env:UserInstallation=file://") + work + QStringLiteral("/lo-profile"), QStringLiteral("--headless"),
                                    QStringLiteral("--convert-to"), QStringLiteral("pdf"), QStringLiteral("--outdir"), out, d.path});
    const QString pdf = out + QLatin1Char('/') + QFileInfo(d.path).completeBaseName() + QStringLiteral(".pdf");
    if (!qEnvironmentVariable("QB_TEST_KEEP").isEmpty()) {
        const QString named = out + QLatin1Char('/') + QFileInfo(d.path).completeBaseName() + QStringLiteral("-word.pdf");
        QFile::copy(pdf, named);
        keep(named);
    }
    return pagesOf(pdf);
}

static void skipped(const char *what) { std::printf("      (skipped, soffice is not installed: %s)\n", what); }

// ---------------------------------------------------------------- page numbers

static void numberChecks(Project *p)
{
    Format f = plainFormat();

    // the PDF: a title page, a dedication, then the text
    QList<Page> pg = pdf(p, f, QStringLiteral("numbers"));
    check(pg.size() > 6 && pg[0].all().contains(QLatin1String("THELIGHTHOUSE")) && pg[2].all().contains(QLatin1String("Body1")),
          QStringLiteral("PDF: the title page and the dedication stand before the text"), QString::number(pg.size()));
    check(footers(pg, 20).startsWith(QLatin1String("-|-|1|2|3|")), QStringLiteral("PDF: the first page of the text is page 1, the pages before it have no number"),
          footers(pg, 20));

    // with a table of contents
    f.toc = true;
    pg = pdf(p, f, QStringLiteral("numbers-contents"));
    check(footers(pg, 20).startsWith(QLatin1String("-|-|-|1|2|3|")), QStringLiteral("PDF: the contents are not counted either"), footers(pg, 20));
    {
        // what the contents say is the number that stands on the page
        const QString contents = pg.value(2).all();
        int second = -1;
        for (int i = 4; i < pg.size() && second < 0; ++i)
            if (pg[i].all().contains(QLatin1String("Chapter Two")) || pg[i].all().contains(QLatin1String("CHAPTER TWO")))
                second = i - 2; // (the number of that page)
        check(contents.contains(QRegularExpression(QStringLiteral("One[ .]+1 "))) && contents.contains(QRegularExpression(QStringLiteral("Two[ .]+%1 ").arg(second))),
              QStringLiteral("PDF: the contents name the same numbers"), contents + QStringLiteral(" / ") + QString::number(second));
    }

    f.page.frontPages = PageSettings::Roman;
    pg = pdf(p, f, QStringLiteral("numbers-roman"));
    check(footers(pg, 20).startsWith(QLatin1String("-|ii|iii|1|2|")), QStringLiteral("PDF: i, ii, iii before the text, then 1 (none on the first page of the file)"), footers(pg, 20));
    f.page.headerOnFirstPage = true;
    pg = pdf(p, f, QStringLiteral("numbers-roman-first"));
    check(footers(pg, 20).startsWith(QLatin1String("i|ii|iii|1|2|")), QStringLiteral("PDF: \"on the first page\" is the first page of the file"), footers(pg, 20));
    f.page.headerOnFirstPage = false;

    f.page.frontPages = PageSettings::Counted;
    f.toc = false;
    pg = pdf(p, f, QStringLiteral("numbers-counted"));
    check(footers(pg, 20).startsWith(QLatin1String("-|2|3|4|")), QStringLiteral("PDF: counted like the text, as before 0.112.0"), footers(pg, 20));

    f.page.frontPages = PageSettings::NotCounted;
    f.page.footerCenter = QStringLiteral("<$p>/<$pages>");
    f.page.firstPageNumber = 1;
    pg = pdf(p, f, QStringLiteral("numbers-of"));
    check(footers(pg, 20).endsWith(QStringLiteral("|%1/%1").arg(pg.size() - 2)) && footers(pg, 20).startsWith(QStringLiteral("-|-|1/%1|").arg(pg.size() - 2)),
          QStringLiteral("PDF: the number of pages is the text's"), footers(pg, 20));
    f.page.footerCenter = QStringLiteral("<$p>");
    f.page.firstPageNumber = 31;
    pg = pdf(p, f, QStringLiteral("numbers-31"));
    check(footers(pg, 20).startsWith(QLatin1String("-|-|31|32|")), QStringLiteral("PDF: another first number is the text's first number"), footers(pg, 20));
    f.page.firstPageNumber = 1;

    // facing pages: page 1 is a right-hand page
    f.page.mirrorMargins = true;
    f.toc = true;
    pg = pdf(p, f, QStringLiteral("numbers-facing"));
    check(footers(pg, 20).startsWith(QLatin1String("-|-|-|-|1|2|")) && pg.value(3).words.isEmpty(),
          QStringLiteral("PDF: facing pages: three pages before the text get an empty one, so that page 1 is a right-hand page"), footers(pg, 20));
    f.toc = false;
    pg = pdf(p, f, QStringLiteral("numbers-facing-even"));
    check(footers(pg, 20).startsWith(QLatin1String("-|-|1|2|")), QStringLiteral("PDF: facing pages: two pages before the text need none"), footers(pg, 20));
    f.page.mirrorMargins = false;

    // the Word file: a section of its own for the pages before the text
    Docx d = docx(p, f, QStringLiteral("w-numbers"));
    check(d.bad.isEmpty() && d.sects.size() == 2, QStringLiteral("Word: two sections, every part is well-formed"),
          d.bad.join(QLatin1Char(' ')) + QStringLiteral(" %1").arg(d.sects.size()));
    if (d.sects.size() == 2) {
        const QDomElement a = d.sects[0], b = d.sects[1];
        check(a.firstChildElement(QStringLiteral("w:footerReference")).isNull() && attr(b, "w:footerReference", "r:id") == QLatin1String("rIdFooter"),
              QStringLiteral("Word: only the text has the footer"));
        check(attr(b, "w:pgNumType", "w:start") == QLatin1String("1") && attr(b, "w:type", "w:val") == QLatin1String("nextPage")
                  && b.firstChildElement(QStringLiteral("w:titlePg")).isNull(),
              QStringLiteral("Word: the text begins with page 1 on a new page, and the number shows there"));
        const QDomElement para = a.parentNode().parentNode().toElement();
        check(a.parentNode().nodeName() == QLatin1String("w:pPr") && a.parentNode().lastChild() == a && para.text().contains(QLatin1String("DEDICATION")),
              QStringLiteral("Word: the first section ends in the last paragraph before the text"), para.text());
        const QDomElement next = para.nextSiblingElement();
        check(next.elementsByTagName(QStringLiteral("w:pageBreakBefore")).isEmpty(), QStringLiteral("Word: no second page break after the section"));
        // the order of the elements is fixed by the file format
        QStringList order;
        for (QDomElement e = b.firstChildElement(); !e.isNull(); e = e.nextSiblingElement())
            order << e.nodeName();
        check(order == QStringList({QStringLiteral("w:footerReference"), QStringLiteral("w:type"), QStringLiteral("w:pgSz"), QStringLiteral("w:pgMar"),
                                    QStringLiteral("w:pgNumType")}),
              QStringLiteral("Word: the parts of a section are in the order of the file format"), order.join(QLatin1Char(' ')));
    }
    QList<Page> lo = laidOut(d);
    if (lo.isEmpty())
        skipped("page numbers of the Word file");
    else
        check(footers(lo, 20).startsWith(QLatin1String("-|-|1|2|3|")), QStringLiteral("Word, laid out: the first page of the text is page 1"), footers(lo, 20));

    f.toc = true;
    f.page.frontPages = PageSettings::Roman;
    d = docx(p, f, QStringLiteral("w-roman"));
    check(d.sects.size() == 2 && attr(d.sects[0], "w:pgNumType", "w:fmt") == QLatin1String("lowerRoman") && attr(d.sects[0], "w:footerReference", "r:id") == QLatin1String("rIdFooter")
              && !d.sects[0].firstChildElement(QStringLiteral("w:titlePg")).isNull(),
          QStringLiteral("Word: i, ii, iii with the footer before the text, none on the first page"));
    {
        const qsizetype toc = d.doc.indexOf(QLatin1String("TOCHeading")), at = d.doc.indexOf(QLatin1String("<w:pageBreakBefore/>"), toc);
        check(toc > 0 && at > toc && at < toc + 60 && d.doc.indexOf(QLatin1String("<w:sectPr>")) > toc && d.doc.indexOf(QLatin1String("Heading1")) > d.doc.indexOf(QLatin1String("<w:sectPr>")),
              QStringLiteral("Word: the contents have a page of their own before the text"));
    }
    lo = laidOut(d);
    if (!lo.isEmpty())
        check(footers(lo, 20).startsWith(QLatin1String("-|ii|iii|1|2|")), QStringLiteral("Word, laid out: ii, iii, then 1"), footers(lo, 20));

    f.page.frontPages = PageSettings::NotCounted;
    f.page.mirrorMargins = true;
    d = docx(p, f, QStringLiteral("w-facing"));
    check(d.sects.size() == 2 && attr(d.sects[1], "w:type", "w:val") == QLatin1String("oddPage"), QStringLiteral("Word: facing pages: the text begins on a right-hand page"));
    f.page.firstPageNumber = 8;
    d = docx(p, f, QStringLiteral("w-facing-8"));
    check(d.sects.size() == 2 && attr(d.sects[1], "w:type", "w:val") == QLatin1String("evenPage") && attr(d.sects[1], "w:pgNumType", "w:start") == QLatin1String("8"),
          QStringLiteral("Word: facing pages: a text that begins with page 8 begins on a left-hand page"));
    f.page.firstPageNumber = 1;
    f.page.mirrorMargins = false;

    f.page.frontPages = PageSettings::Counted;
    d = docx(p, f, QStringLiteral("w-counted"));
    check(d.sects.size() == 1 && d.sects[0].firstChildElement(QStringLiteral("w:pgNumType")).isNull() && !d.sects[0].firstChildElement(QStringLiteral("w:titlePg")).isNull(),
          QStringLiteral("Word: counted like the text: one section, as before 0.112.0"));
    lo = laidOut(d);
    if (!lo.isEmpty())
        check(footers(lo, 20).startsWith(QLatin1String("-|2|3|4|")), QStringLiteral("Word, laid out: counted like the text"), footers(lo, 20));

    // no pages before the text
    f = plainFormat();
    p->compile.frontMatterId.clear();
    pg = pdf(p, f, QStringLiteral("no-front"));
    check(footers(pg, 20).startsWith(QLatin1String("-|2|3|")), QStringLiteral("PDF: without front matter the text's first page is the file's first page (no footer there), as before"), footers(pg, 20));
    d = docx(p, f, QStringLiteral("w-no-front"));
    check(d.sects.size() == 1 && !d.sects[0].firstChildElement(QStringLiteral("w:titlePg")).isNull(), QStringLiteral("Word: without front matter there is one section"));
    f.toc = true;
    pg = pdf(p, f, QStringLiteral("contents-only"));
    check(footers(pg, 20).startsWith(QLatin1String("-|1|2|")), QStringLiteral("PDF: the contents alone before the text"), footers(pg, 20));
    d = docx(p, f, QStringLiteral("w-contents-only"));
    check(d.sects.size() == 2 && d.sects[0].parentNode().parentNode().toElement().text().isEmpty(), QStringLiteral("Word: the contents alone before the text"));
    lo = laidOut(d);
    if (!lo.isEmpty())
        check(footers(lo, 20).startsWith(QLatin1String("-|1|2|")), QStringLiteral("Word, laid out: the contents alone before the text"), footers(lo, 20));
}

// pages before the text that are kept in the draft itself
static void draftChecks()
{
    Sample s = makeSample(QStringLiteral("draft.qbproj"));
    Project *p = s.p.get();
    p->compile.frontMatterId.clear();
    BinderItem *tp = p->model()->createItem(p->draft(), 0, ItemType::Text, QStringLiteral("Title"));
    write(p, tp, {QStringLiteral("THELIGHTHOUSE"), QStringLiteral("Ann Keeper")});
    Format f = plainFormat();
    tp->sectionType = p->sectionTypes[2].id;
    check(footers(pdf(p, f, QStringLiteral("draft-title")), 20).startsWith(QLatin1String("-|1|2|")), QStringLiteral("a title page in the draft is not counted"));
    // no layout says that this is a title page, but the contents stand after it
    tp->sectionType = p->sectionTypes[1].id;
    check(footers(pdf(p, f, QStringLiteral("draft-page")), 20).startsWith(QLatin1String("-|2|")), QStringLiteral("a document like any other in the draft is text"));
    f.toc = true;
    check(footers(pdf(p, f, QStringLiteral("draft-page-contents")), 20).startsWith(QLatin1String("-|-|1|2|")),
          QStringLiteral("a short page before the contents is not counted"));
    check(docx(p, f, QStringLiteral("w-draft-page-contents")).sects.size() == 2, QStringLiteral("Word: the same"));
    // a long text before the first heading is the text
    QStringList paras;
    for (int i = 0; i < 8; ++i)
        paras << longText(6, QStringLiteral("Prologue"));
    write(p, tp, paras);
    const QString foot = footers(pdf(p, f, QStringLiteral("draft-prologue")), 20);
    check(foot.startsWith(QLatin1String("-|2|3|")), QStringLiteral("a long text before the first heading is text: its pages are numbered"), foot);
}

static void formatChecks()
{
    Format f = plainFormat();
    f.page.mirrorSides = true;
    f.page.frontPages = PageSettings::Roman;
    Format g = Format::fromJson(f.toJson());
    check(g.page.mirrorSides && !g.page.mirrorHeaders && g.page.frontPages == PageSettings::Roman, QStringLiteral("a format keeps both new settings"));
    auto old = [](const Format &x) { // as 0.111.0 wrote it
        QJsonObject o = x.toJson();
        for (const QString &k : o.keys())
            if (o.value(k).isObject() && o.value(k).toObject().contains(QStringLiteral("frontPages"))) {
                QJsonObject page = o.value(k).toObject();
                page.remove(QStringLiteral("frontPages"));
                page.remove(QStringLiteral("mirrorSides"));
                o[k] = page;
            }
        return Format::fromJson(o);
    };
    check(old(f).page.frontPages == PageSettings::NotCounted && !old(f).page.mirrorSides, QStringLiteral("a format made before 0.112.0: page 1 is the first page of the text"));
    f.page.firstPageNumber = 0;
    check(old(f).page.frontPages == PageSettings::Counted, QStringLiteral("a format made before 0.112.0 with another first number counts as it did"));
    f.page.mirrorHeaders = true;
    check(old(f).page.mirrorHeaders && !Format::fromJson(f.toJson()).page.mirrorSides, QStringLiteral("texts on left-hand and right-hand pages stay as they were"));
    for (const Format &b : builtinFormats())
        if (b.page.frontPages != PageSettings::NotCounted)
            check(false, QStringLiteral("built-in format %1").arg(b.name));
}

// ---------------------------------------------------------------- inside the margins

static void marginChecks(Project *p)
{
    // the distance: every margin and size of the page settings
    QStringList bad;
    for (double margin = 5; margin <= 60; margin += 0.5)
        for (double pt = 6; pt <= 14; pt += 1) {
            const double line = pt * 1.2 / 72 * 25.4, d = look::headerDistanceMm(margin, line);
            if (d < 0 || (margin >= line && d + line > margin + 1e-6))
                bad << QStringLiteral("%1/%2").arg(margin).arg(pt);
        }
    check(bad.isEmpty(), QStringLiteral("a header's line fits into every margin that has room for it"), bad.join(QLatin1Char(' ')));

    for (double margin : {8.0, 12.0, 15.0, 19.0, 25.4}) {
        Format f = plainFormat();
        f.page.marginTopMm = f.page.marginBottomMm = margin;
        f.page.headerCenter = QStringLiteral("HEADLINE");
        f.page.headerOnFirstPage = true;
        const QString name = QStringLiteral("margin-%1").arg(int(margin));
        // the PDF
        const QList<Page> pg = pdf(p, f, name);
        bool inside = pg.size() > 3;
        for (int i = 1; i < pg.size() && inside; ++i) {
            const Word *h = pg[i].find(QStringLiteral("HEADLINE"), 0, margin);
            inside = h && h->y0 > 0 && h->y1 < margin + 0.8 && pg[i].band(pg[i].h - margin, pg[i].h) == QStringList(QString::number(i + 1));
        }
        check(inside, QStringLiteral("PDF, margin %1 mm: header and footer stand in the margins").arg(margin));
        // the Word file: the line and its distance from the edge fit into the margin
        const Docx d = docx(p, f, QStringLiteral("w-") + name);
        const double line = 10 * 1.15 * 20; // twips: 12 pt text, so 10 pt here; Liberation Serif's line
        const double m = margin / 25.4 * 1440;
        const double head = attr(d.sects.value(0), "w:pgMar", "w:header").toDouble(), foot = attr(d.sects.value(0), "w:pgMar", "w:footer").toDouble();
        check(head > 0 && foot > 0 && head + line <= m && foot + line <= m && d.header1.contains(QLatin1String("HEADLINE")),
              QStringLiteral("Word, margin %1 mm: header and footer fit into the margins").arg(margin), QStringLiteral("%1 %2 of %3").arg(head).arg(foot).arg(m));
        // laid out, the text stands where it stands without header and footer
        Format none = f;
        none.page.headerCenter.clear();
        none.page.footerCenter.clear();
        const QList<Page> with = laidOut(d), without = laidOut(docx(p, none, QStringLiteral("w-none-%1").arg(int(margin))));
        if (with.isEmpty() || without.isEmpty()) {
            skipped("the text's place in the Word file");
            continue;
        }
        bool same = with.size() == without.size() && with.size() > 3;
        QString detail = QStringLiteral("%1 and %2 pages").arg(with.size()).arg(without.size());
        for (int i = 0; i < with.size() && same; ++i) {
            QList<Word> body;
            for (const Word &w : with[i].words)
                if (w.text != QLatin1String("HEADLINE") && !(w.text == QString::number(i + 1) && w.y0 > with[i].h - margin - 1))
                    body << w;
            same = body.size() == without[i].words.size();
            for (int k = 0; k < body.size() && same; ++k)
                same = body[k].text == without[i].words[k].text && qAbs(body[k].y0 - without[i].words[k].y0) < 0.1;
            if (!same)
                detail += QStringLiteral("; page %1").arg(i + 1);
        }
        check(same, QStringLiteral("Word, laid out, margin %1 mm: header and footer do not move the text").arg(margin), detail);
    }

    // the size of headers and footers counts in the Word file, too
    Format f = plainFormat();
    f.page.headerFontSize = 7.5;
    const Docx d = docx(p, f, QStringLiteral("w-size"));
    const QRegularExpression sz(QStringLiteral("w:styleId=\"Footer\">.*?<w:sz w:val=\"(\\d+)\"/>"));
    check(sz.match(d.styles).captured(1) == QLatin1String("15") && d.footer1.contains(QLatin1String("w:val=\"Footer\"")), QStringLiteral("Word: header and footer have the size of the page settings"),
          sz.match(d.styles).captured(1));

    // placeholders in all six fields
    f = plainFormat();
    f.page.headerOnFirstPage = true;
    f.page.footerCenter.clear();
    f.page.footerLeft = QStringLiteral("<$surname>");
    f.page.footerRight = QStringLiteral("<$projecttitle>");
    const QString foot = pdf(p, f, QStringLiteral("placeholders")).value(0).band(190, 210).join(QLatin1Char(' '));
    check(foot == QLatin1String("Keeper The Lighthouse"), QStringLiteral("placeholders in the left and right footer are filled in"), foot);
}

// ---------------------------------------------------------------- mirrored

static void mirrorChecks(Project *p)
{
    Format f = plainFormat();
    f.page.marginLeftMm = 25; // inside
    f.page.marginRightMm = 15;
    f.page.mirrorMargins = true;
    f.page.mirrorSides = true;
    f.page.headerOnFirstPage = true;
    f.page.footerCenter.clear();
    f.page.headerLeft = QStringLiteral("INSIDE");
    f.page.headerCenter = QStringLiteral("MIDDLE");
    f.page.footerRight = QStringLiteral("<$p>");
    f.page.headerRight = QStringLiteral("OUTSIDE");
    auto look = [&](const QList<Page> &pg, const QString &what) {
        QString detail;
        bool ok = pg.size() > 4;
        for (int i = 0; i < pg.size() && ok; ++i) {
            const bool right = i % 2 == 0; // page 1 is a right-hand page
            const Word *in = pg[i].find(QStringLiteral("INSIDE"), 0, 20), *out = pg[i].find(QStringLiteral("OUTSIDE"), 0, 20),
                       *mid = pg[i].find(QStringLiteral("MIDDLE"), 0, 20), *no = pg[i].find(QString::number(i + 1), 190, 210);
            const double w = pg[i].w, l = right ? 25 : 15, r = right ? w - 15 : w - 25;
            ok = in && out && no && mid;
            if (ok && right)
                ok = qAbs(in->x0 - l) < 1 && qAbs(out->x1 - r) < 1 && qAbs(no->x1 - r) < 1;
            else if (ok)
                ok = qAbs(in->x1 - r) < 1 && qAbs(out->x0 - l) < 1 && qAbs(no->x0 - l) < 1;
            ok = ok && qAbs((mid->x0 + mid->x1) / 2 - (l + r) / 2) < 1;
            if (!ok)
                detail = QStringLiteral("page %1: %2").arg(i + 1).arg(pg[i].band(0, 20).join(QLatin1Char(' ')) + QLatin1Char('/') + pg[i].band(190, 210).join(QLatin1Char(' ')));
        }
        check(ok, what, detail);
    };
    look(pdf(p, f, QStringLiteral("mirrored")), QStringLiteral("PDF: inside and outside change sides with the pages, the page number stands outside"));
    const Docx d = docx(p, f, QStringLiteral("w-mirrored"));
    auto order = [](const QString &x) {
        const QDomDocument doc = [&] { QDomDocument t; t.setContent(x); return t; }();
        return doc.documentElement().text();
    };
    check(order(d.header1) == QLatin1String("INSIDEMIDDLEOUTSIDE") && order(d.header2) == QLatin1String("OUTSIDEMIDDLEINSIDE") && d.settings.contains(QLatin1String("evenAndOddHeaders")),
          QStringLiteral("Word: left-hand pages have a header of their own, the other way round"), order(d.header1) + QLatin1Char(' ') + order(d.header2));
    check(d.footer1.count(QLatin1String("<w:r><w:tab/></w:r>")) == 2 && !d.footer2.contains(QLatin1String("<w:r><w:tab/></w:r>")) && d.footer2.contains(QLatin1String("PAGE")),
          QStringLiteral("Word: the page number stands on the right of page 1 and on the left of page 2"));
    const QList<Page> lo = laidOut(d);
    if (lo.isEmpty())
        skipped("mirrored headers of the Word file");
    else
        look(lo, QStringLiteral("Word, laid out: inside and outside change sides with the pages"));

    // the way before 0.112.0
    f.page.mirrorSides = false;
    f.page.mirrorHeaders = true;
    const QList<Page> pg = pdf(p, f, QStringLiteral("left-and-right"));
    check(pg.value(0).band(0, 20).join(QLatin1Char(' ')) == QLatin1String("MIDDLE OUTSIDE") && pg.value(1).band(0, 20).join(QLatin1Char(' ')) == QLatin1String("INSIDE MIDDLE"),
          QStringLiteral("PDF: left texts on left-hand pages and right texts on right-hand pages, as before"),
          pg.value(0).band(0, 20).join(QLatin1Char(' ')) + QLatin1Char('/') + pg.value(1).band(0, 20).join(QLatin1Char(' ')));
}

// ---------------------------------------------------------------- the window

static void windowChecks(Project *p, const QString &shots, bool german)
{
    const QString lang = german ? QStringLiteral("German") : QStringLiteral("English");
    Format f = plainFormat();
    f.page.footerCenter.clear();
    f.page.footerRight = QStringLiteral("<$p>");
    FormatEditorDialog d(f, p);
    d.showSection(5);
    d.show();
    auto *sides = d.findChild<QComboBox *>(QStringLiteral("fmt_headerSides"));
    auto *front = d.findChild<QComboBox *>(QStringLiteral("fmt_frontPages"));
    auto *fr = d.findChild<QLineEdit *>(QStringLiteral("fmt_footerRight"));
    auto *hl = d.findChild<QLineEdit *>(QStringLiteral("fmt_headerLeft"));
    if (!sides || !front || !fr || !hl) {
        check(false, lang + QStringLiteral(": the lists are on the Page page"));
        return;
    }
    for (int i = 0; i < d.sectionCount() && !sides->isVisible(); ++i)
        d.showSection(i);
    QTest::qWait(150);
    auto *form = qobject_cast<QFormLayout *>(sides->parentWidget()->layout());
    auto name = [form](QWidget *w) {
        auto *l = qobject_cast<QLabel *>(form->labelForField(w));
        return l ? l->text() : QString();
    };
    check(sides->currentIndex() == 0 && front->currentIndex() == 0 && name(fr) == (german ? QStringLiteral("Fußzeile rechts:") : QStringLiteral("Footer right:")),
          lang + QStringLiteral(": the same on every page, page 1 is the first page of the text"), name(fr));
    sides->setCurrentIndex(1);
    front->setCurrentIndex(1);
    QTest::qWait(100);
    check(name(fr) == (german ? QStringLiteral("Fußzeile außen:") : QStringLiteral("Footer outside:")) && name(hl) == (german ? QStringLiteral("Kopfzeile innen:") : QStringLiteral("Header inside:")),
          lang + QStringLiteral(": mirrored: the fields are called inside and outside"), name(fr) + name(hl));
    auto *list = d.findChild<QListWidget *>(QStringLiteral("formatSections"));
    auto *pages = d.findChild<QStackedWidget *>();
    const int gap = list && pages ? pages->x() - list->geometry().right() : -1;
    check(gap > 0 && gap < 20, lang + QStringLiteral(": no empty strip between the list of pages and the page"), QString::number(gap));
    QStringList cut;
    for (int i = 0; i < form->rowCount(); ++i)
        if (auto *it = form->itemAt(i, QFormLayout::LabelRole))
            if (auto *l = qobject_cast<QLabel *>(it->widget()); l && l->width() + 1 < l->sizeHint().width())
                cut << l->text();
    for (QComboBox *c : {sides, front})
        if (c->width() + 1 < c->sizeHint().width())
            cut << c->currentText();
    check(cut.isEmpty(), lang + QStringLiteral(": no text is cut off"), cut.join(QStringLiteral(" | ")));
    d.grab().save(shots + QStringLiteral("/page-settings-%1.png").arg(german ? QStringLiteral("de") : QStringLiteral("en")));
    d.accept();
    const Format r = d.format();
    check(r.page.mirrorSides && !r.page.mirrorHeaders && r.page.frontPages == PageSettings::Roman && r.page.footerRight == QLatin1String("<$p>"),
          lang + QStringLiteral(": OK keeps the choices"));
    Format g = r;
    g.page.mirrorSides = false;
    g.page.mirrorHeaders = true;
    FormatEditorDialog e(g, p);
    check(e.findChild<QComboBox *>(QStringLiteral("fmt_headerSides"))->currentIndex() == 2, lang + QStringLiteral(": a format with texts for left-hand and right-hand pages shows it"));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const QString H = home.path();
    qputenv("HOME", H.toUtf8());
    qputenv("XDG_CONFIG_HOME", (H + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (H + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_SKIP_FIRST_START", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    const QString shots = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(shots);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    AppSettings::instance().load();
    work = H + QStringLiteral("/files");
    QDir().mkpath(work);

    Sample s = makeSample(QStringLiteral("novel.qbproj"));
    formatChecks();
    numberChecks(s.p.get()); // (takes the front matter out at its end)
    draftChecks();
    marginChecks(s.p.get());
    mirrorChecks(s.p.get());
    windowChecks(s.p.get(), shots, false);
    {
        QTranslator de;
        check(de.load(QStringLiteral(":/translations/quillbinder_de.qm")), QStringLiteral("the German texts are there"));
        app.installTranslator(&de);
        windowChecks(s.p.get(), shots, true);
        app.removeTranslator(&de);
    }
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/../docs/");
    auto text = [&src](const char *n) {
        QFile t(src + QLatin1String(n));
        return t.open(QIODevice::ReadOnly) ? QString::fromUtf8(t.readAll()) : QString();
    };
    check(text("manual.md").contains(QLatin1String("Pages before the text")) && text("i18n/de/manual.md").contains(QLatin1String("Seiten vor dem Text")),
          QStringLiteral("both manuals describe the pages before the text"));

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
