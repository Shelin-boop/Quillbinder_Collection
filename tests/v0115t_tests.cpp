// 0.115.0: the table of contents of a Word file before the word processor has updated it (or after "No"): the names of the chapters,
// each a link to its place, without the indent of a paragraph (xvfb-run -a ./qb_v0115t_tests /tmp/shots; exit code = number of failed checks).
// Programs used, when they are installed: soffice lays the file out, pdftotext reads where the entries stand.
// QB_TEST_KEEP=<dir>: the files of this run are copied there.
#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/DocxWriter.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/Zip.h"
#include "text/Styles.h"
#include "text/TextProps.h"

#include <QApplication>
#include <QDir>
#include <QDomDocument>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <cstdio>

using namespace qb;
using namespace qb::compile;

#define QS(x) QStringLiteral(x)

static int failures = 0;
static QString work;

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

static bool have(const QString &prog) { return !QStandardPaths::findExecutable(prog).isEmpty(); }

static QString run(const QString &prog, const QStringList &args)
{
    QProcess pr;
    pr.start(prog, args);
    if (!pr.waitForFinished(180000)) {
        pr.kill();
        pr.waitForFinished(5000);
        return QString();
    }
    return QString::fromUtf8(pr.readAllStandardOutput());
}

// ---------------------------------------------------------------- what stands in the file

struct Entry {
    int level;
    QString text, leadsTo; // the words of the heading that the link leads to
};
struct Contents {
    QList<Entry> entries;
    QString field, between, wrong; // the field's instruction; what stands in the field beside the entries; what is out of order
    int bookmarks = 0;
    QStringList list() const
    {
        QStringList out;
        for (const Entry &e : entries)
            out << QS("%1 %2").arg(e.level).arg(e.text);
        return out;
    }
};

static QString words(const QDomElement &e)
{
    QString out;
    const QDomNodeList t = e.elementsByTagName(QS("w:t"));
    for (int i = 0; i < t.size(); ++i)
        out += t.at(i).toElement().text();
    return out;
}

static QDomDocument part(const QString &docx, const QString &name)
{
    ZipReader z(docx);
    QDomDocument d;
    d.setContent(z.fileData(name));
    return d;
}

static Contents contentsOf(const QString &docx)
{
    Contents c;
    const QDomDocument d = part(docx, QS("word/document.xml"));
    QHash<QString, QString> places; // bookmark -> the words between its beginning and its end
    const QDomNodeList marks = d.elementsByTagName(QS("w:bookmarkStart"));
    c.bookmarks = int(marks.size());
    for (int i = 0; i < marks.size(); ++i) {
        const QDomElement b = marks.at(i).toElement();
        QString text;
        QDomElement n = b.nextSiblingElement();
        for (; !n.isNull() && n.tagName() != QLatin1String("w:bookmarkEnd"); n = n.nextSiblingElement())
            text += words(n);
        if (n.isNull() || n.attribute(QS("w:id")) != b.attribute(QS("w:id")))
            c.wrong += QS("bookmark %1 has no end in its paragraph; ").arg(b.attribute(QS("w:name")));
        places.insert(b.attribute(QS("w:name")), text);
    }
    int depth = 0;
    bool result = false, over = false;
    for (QDomElement p = d.documentElement().firstChildElement(QS("w:body")).firstChildElement(); !p.isNull(); p = p.nextSiblingElement()) {
        if (p.tagName() != QLatin1String("w:p"))
            continue;
        const QString style = p.firstChildElement(QS("w:pPr")).firstChildElement(QS("w:pStyle")).attribute(QS("w:val"));
        for (QDomElement r = p.firstChildElement(); !r.isNull(); r = r.nextSiblingElement()) {
            const QString what = r.firstChildElement(QS("w:fldChar")).attribute(QS("w:fldCharType"));
            if (what == QLatin1String("begin"))
                ++depth;
            else if (what == QLatin1String("separate"))
                result = true;
            else if (what == QLatin1String("end")) {
                --depth;
                over = true;
            } else if (!r.firstChildElement(QS("w:instrText")).isNull())
                c.field += r.firstChildElement(QS("w:instrText")).text();
            else if (r.tagName() == QLatin1String("w:hyperlink") && !r.attribute(QS("w:anchor")).isEmpty()) {
                if (!result || over || !style.startsWith(QLatin1String("TOC")))
                    c.wrong += QS("an entry outside the field, or in the style \"%1\"; ").arg(style);
                c.entries.append({style.mid(3).toInt(), words(r), places.value(r.attribute(QS("w:anchor")), QS("(nowhere)"))});
            } else if (result && !over)
                c.between += words(r);
        }
        if (over)
            break;
    }
    if (depth != 0 || !result || !over)
        c.wrong += QS("the field is not closed; ");
    return c;
}

static QString written(const Manuscript &m, const QString &name)
{
    const QString file = QDir(work).filePath(name);
    QString err;
    DocxExporter dx;
    if (!dx.exportManuscript(m, file, &err))
        check(false, QS("(%1 is written)").arg(name), err);
    const QString keep = qEnvironmentVariable("QB_TEST_KEEP");
    if (!keep.isEmpty()) {
        QDir().mkpath(keep);
        QFile::remove(QDir(keep).filePath(name));
        QFile::copy(file, QDir(keep).filePath(name));
    }
    return file;
}

// ---------------------------------------------------------------- a book as a writer has it

static void para(QTextCursor &c, const QString &text, const QString &style, bool first)
{
    if (!first)
        c.insertBlock();
    QTextBlockFormat bf;
    if (!style.isEmpty())
        bf.setProperty(props::Style, style);
    c.setBlockFormat(bf);
    c.insertText(text, QTextCharFormat());
}

struct Book {
    std::unique_ptr<Project> p;
    Format f;
    QString front;
};

// a title page, two parts, three chapters, a heading inside a text in a style of the writer's own
static Book makeBook()
{
    Book b;
    QString err;
    b.p = Project::create(QDir(work).filePath(QS("book")), QS("The Lighthouse"), &err);
    Project *p = b.p.get();
    const QString part = newId(), chapter = newId(), scene = newId(), title = newId();
    p->sectionTypes = {{title, QS("Title Page")}, {part, QS("Part")}, {chapter, QS("Chapter")}, {scene, QS("Scene")}};
    p->structureDefaults.folders = {part, chapter};
    p->structureDefaults.files = {scene};
    p->structureDefaults.fileGroups = {scene};
    StyleSheet sh = styles::sheet(p->formatting);
    Style logbook;
    logbook.name = QS("Logbook Day");
    logbook.headingLevel = 1;
    sh.styles << logbook;
    p->formatting = styles::withSheet(p->formatting, sh);

    BinderItem *front = p->model()->createItem(p->research(), -1, ItemType::Folder, QS("Front Matter"));
    BinderItem *page = p->model()->createItem(front, -1, ItemType::Text, QS("Title Page"));
    page->sectionType = title;
    {
        QTextCursor c(p->docs()->text(page->id));
        para(c, QS("The Lighthouse"), QS("Title"), true);
        para(c, QS("by Ann Keeper"), QString(), false);
    }
    b.front = front->id;
    int n = 0;
    for (const QStringList &t : {QStringList{QS("Out & About"), QS("The \"Mary <1>\""), QS("A 100%1 Storm")}, QStringList{QS("Home"), QS("Morning")}}) {
        BinderItem *pt = p->model()->createItem(p->draft(), -1, ItemType::Folder, t.first());
        pt->sectionType = part;
        for (int i = 1; i < t.size(); ++i) {
            BinderItem *ch = p->model()->createItem(pt, -1, ItemType::Folder, t[i]);
            BinderItem *sc = p->model()->createItem(ch, -1, ItemType::Text, QS("Scene %1").arg(++n));
            QTextCursor c(p->docs()->text(sc->id));
            para(c, QS("The keeper climbed the stairs for the %1. time and counted each step.").arg(n), QString(), true);
            if (n == 2) {
                para(c, QS("The third of May"), QS("Logbook Day"), false);
                para(c, QS("Wind from the west, the lamp was lit at eight."), QString(), false);
            }
        }
    }
    b.f = formatByName(QS("Novel"));
    b.f.defaultAssignments[QS("part")] = QS("Part Title");
    b.f.defaultAssignments[QS("chapter")] = QS("Chapter with Title");
    b.f.toc = true;
    b.f.tocTitle = QS("Contents");
    b.f.tocLevels = 3;
    return b;
}

static Manuscript build(Book &b)
{
    AuthorInfo a;
    a.forename = QS("Ann");
    a.surname = QS("Keeper");
    b.p->compile.frontMatterId = b.front;
    Compiler c(b.p.get(), b.f, b.p->compile, a);
    return c.build();
}

static void book()
{
    std::printf("== A book\n");
    Book b = makeBook();
    const Manuscript m = build(b);
    QStringList expect; // what the PDF and the e-book name
    int titles = 0;
    for (const Paragraph &p : m.paragraphs) {
        if (p.outlineLevel > 0 && p.outlineLevel <= 3)
            expect << QS("%1 %2").arg(p.outlineLevel).arg((p.tocText.isEmpty() ? p.plainText() : p.tocText).simplified());
        titles += p.style == Paragraph::Title && !p.outlineLevel;
    }
    const QString all = expect.join(QLatin1Char('|'));
    check(expect.size() == 6 && all.contains(QS("Part One: Out & About")) && all.contains(QS("The \"Mary <1>\"")) && all.contains(QS("The third of May")),
          QS("(the book has two parts, three chapters, and a day of the logbook)"), all);
    const QString file = written(m, QS("book.docx"));
    const Contents c = contentsOf(file);
    check(c.list() == expect, QS("The contents name every chapter before Word has updated them, as the PDF and the e-book do"), c.list().join(QLatin1Char('|')) + QS("\n      ") + all);
    check(c.wrong.isEmpty() && c.between.isEmpty(), QS("The names stand inside Word's field, and nothing else does, no note either"), c.wrong + c.between);
    check(c.field.contains(QS("TOC \\o \"1-3\" \\h \\z \\u")), QS("It is still Word's own table of contents, which an update fills with page numbers"), c.field);
    QStringList astray;
    for (const Entry &e : c.entries)
        if (e.leadsTo.isEmpty() || !e.text.startsWith(e.leadsTo))
            astray << QS("%1 -> %2").arg(e.text, e.leadsTo);
    check(!c.entries.isEmpty() && astray.isEmpty() && c.bookmarks == c.entries.size(), QS("Each name is a link to its own heading"), astray.join(QS("; ")));

    // the styles: no indent of a paragraph, the page numbers of a later update at the right edge
    const QDomNodeList st = part(file, QS("word/styles.xml")).elementsByTagName(QS("w:style"));
    int seen = 0;
    QString bad;
    double left = -1;
    for (int i = 0; i < st.size(); ++i) {
        const QDomElement s = st.at(i).toElement();
        if (!s.attribute(QS("w:styleId")).startsWith(QLatin1String("TOC")) || s.attribute(QS("w:styleId")) == QLatin1String("TOCHeading"))
            continue;
        ++seen;
        const QDomElement pr = s.firstChildElement(QS("w:pPr")), ind = pr.firstChildElement(QS("w:ind")),
                          tab = pr.firstChildElement(QS("w:tabs")).firstChildElement(QS("w:tab"));
        if (s.firstChildElement(QS("w:name")).attribute(QS("w:val")) != QS("toc %1").arg(seen) || ind.attribute(QS("w:firstLine")) != QLatin1String("0")
            || ind.attribute(QS("w:left")).toDouble() <= left || pr.firstChildElement(QS("w:jc")).attribute(QS("w:val")) != QLatin1String("left")
            || tab.attribute(QS("w:val")) != QLatin1String("right") || tab.attribute(QS("w:leader")) != QLatin1String("dot") || tab.attribute(QS("w:pos")).toInt() < 2000)
            bad += s.attribute(QS("w:styleId")) + QLatin1Char(' ');
        left = ind.attribute(QS("w:left")).toDouble();
    }
    check(seen == 6 && bad.isEmpty(), QS("The styles of the entries have the indent of their level, not that of a paragraph, and dots up to the page number"), QS("%1: %2").arg(seen).arg(bad));

    // what Word counts as a heading in an update
    const QDomNodeList ps = part(file, QS("word/document.xml")).elementsByTagName(QS("w:p"));
    QString onTitlePage, day, partName;
    for (int i = 0; i < ps.size(); ++i) {
        const QDomElement p = ps.at(i).toElement(), pr = p.firstChildElement(QS("w:pPr"));
        if (pr.firstChildElement(QS("w:pStyle")).attribute(QS("w:val")).startsWith(QLatin1String("TOC")))
            continue;
        const QDomElement lvl = pr.firstChildElement(QS("w:outlineLvl"));
        const QString level = lvl.isNull() ? QS("of its style") : lvl.attribute(QS("w:val"));
        if (words(p) == QLatin1String("The Lighthouse"))
            onTitlePage = level;
        else if (words(p) == QLatin1String("The third of May"))
            day = level;
        else if (words(p).compare(QLatin1String("Out & About"), Qt::CaseInsensitive) == 0)
            partName = level;
    }
    check(titles >= 1 && onTitlePage == QLatin1String("9"), QS("The name of the book on its title page is no chapter for Word"), onTitlePage);
    check(day.toInt() >= 1 && day.toInt() <= 2, QS("A heading in a style of the writer's own is one for Word, too"), day);
    check(partName == QLatin1String("of its style"), QS("The second line of a part's title stays with it"), partName);

    b.f.tocLevels = 1;
    const Contents one = contentsOf(written(build(b), QS("one-level.docx")));
    check(one.entries.size() == 2 && one.bookmarks == 2 && one.wrong.isEmpty(), QS("With one level only the parts are named"), one.list().join(QLatin1Char('|')) + one.wrong);
    b.f.toc = false;
    const QString none = written(build(b), QS("without.docx"));
    ZipReader z(none);
    check(!z.fileData(QS("word/document.xml")).contains("bookmarkStart") && !z.fileData(QS("word/styles.xml")).contains("\"TOC1\""),
          QS("A file without a table of contents has no trace of one"));

    if (!have(QS("soffice")) || !have(QS("pdftotext"))) {
        std::printf("      (skipped, program missing: soffice or pdftotext)\n");
        return;
    }
    run(QS("soffice"), {QS("-env:UserInstallation=file://") + QDir(work).filePath(QS("lo")), QS("--headless"), QS("--convert-to"), QS("pdf"), QS("--outdir"), work, file});
    const QString html = run(QS("pdftotext"), {QS("-enc"), QS("UTF-8"), QS("-bbox"), QDir(work).filePath(QS("book.pdf")), QS("-")});
    static const QRegularExpression pageRe(QS("<page [^>]*>(.*?)</page>"), QRegularExpression::DotMatchesEverythingOption),
        wordRe(QS("<word xMin=\"([\\d.-]+)\" yMin=\"([\\d.-]+)\"[^>]*>(.*?)</word>"));
    QStringList lines; // the first word of each line of the page with the contents, and where it begins
    QList<double> starts;
    for (auto it = pageRe.globalMatch(html); it.hasNext();) {
        const QString page = it.next().captured(1);
        if (!page.contains(QS(">Contents<"), Qt::CaseInsensitive))
            continue;
        double y = -1;
        for (auto w = wordRe.globalMatch(page); w.hasNext();) {
            const auto x = w.next();
            if (qAbs(x.captured(2).toDouble() - y) > 4) {
                y = x.captured(2).toDouble();
                lines << x.captured(3);
                starts << x.captured(1).toDouble();
            }
        }
        break;
    }
    check(lines.size() == 7, QS("A word processor that does not ask (LibreOffice) shows the six names on the page of the contents"), lines.join(QLatin1Char('|')) + html.left(300));
    if (lines.size() == 7) {
        const double edge = b.f.page.marginLeftMm / 25.4 * 72.0;
        check(qAbs(starts[1] - edge) < 2.0 && starts[2] > starts[1] + 10 && qAbs(starts[2] - starts[3]) < 1 && qAbs(starts[5] - starts[1]) < 1,
              QS("The first level begins at the edge of the text, the next one a step further in"),
              QS("edge %1, lines at %2, %3, %4, %5, %6, %7").arg(edge).arg(starts[1]).arg(starts[2]).arg(starts[3]).arg(starts[4]).arg(starts[5]).arg(starts[6]));
    }
}

static void odd()
{
    std::printf("== Without a heading, and with odd ones\n");
    Manuscript m;
    m.title = QS("Odd");
    m.options.toc = true;
    m.options.tocTitle = QS("Contents %2");
    m.options.tocLevels = 2;
    auto add = [&](const QString &t, Paragraph::Style style, int level) {
        Paragraph p;
        p.style = style;
        p.outlineLevel = level;
        Run r;
        r.text = t;
        p.runs << r;
        m.paragraphs << p;
    };
    add(QS("Only text."), Paragraph::Normal, 0);
    Contents c = contentsOf(written(m, QS("no-heading.docx")));
    check(c.entries.isEmpty() && !c.between.isEmpty() && c.wrong.isEmpty(), QS("A text without a heading has the note in the place of the contents"), c.wrong);
    add(QS("  "), Paragraph::Heading1, 1);
    add(QS("Percent %1 %2 %5"), Paragraph::Heading1, 1);
    add(QS("Too deep"), Paragraph::Heading3, 3);
    add(QS("Percent %1 %2 %5"), Paragraph::Heading2, 2);
    c = contentsOf(written(m, QS("odd.docx")));
    check(c.list() == QStringList({QS("1 Percent %1 %2 %5"), QS("2 Percent %1 %2 %5")}) && c.bookmarks == 2 && c.wrong.isEmpty(),
          QS("An empty heading and one of a deeper level are left out, a name with percent signs stays as written"), c.list().join(QLatin1Char('|')) + c.wrong);
}

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    work = tmp.path();
    book();
    odd();
    std::printf("%d failure(s)\n", failures);
    return failures;
}
