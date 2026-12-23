// Enter and the format of the text (Android 0.109.2; xvfb-run -a ./qb_v1000a_tests /tmp/shots; exit code = number of failed checks).
// Reported by the writer on 2026-12-22: "No Style" text gets another spacing after some Enter, and of two Enters after a paragraph
// one is ignored. Both came from Qt's own Enter, which on an empty paragraph adds none and gives it a blank format.
//   - Enter on an empty line adds a line, and the text typed after it has the format of the text before, in a Markdown and in an
//     RTF project, also saved and opened again, in the single and the Combined Text view, with a font, a size and an alignment set
//     by hand; each Enter is one undo step
//   - Enter over a selection whose cursor is on an empty line replaces the selection; it left the text there and took bold, the
//     comment, the footnote and the paragraph styles from it; Undo brings the text back with all of them
//   - a style goes on over an empty line, a list ends at an empty item, a heading is followed by body text; a page break stays with
//     its own paragraph; Enter over a selection in a list keeps the spacing of the item left behind
//   - a read-only text is not changed by Enter
//   - all of this also when an on-screen keyboard hands Enter in as a text of one line break
//   - the long text fields of objects and the notes of a mind map: no Enter is ignored, the alignment stays
#include "android/Mobile.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "text/DirectFormat.h"
#include "text/DisplayFormat.h"
#include "text/TextProps.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/ObjectsUi.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QIcon>
#include <QImage>
#include <QInputMethodEvent>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextList>
#include <QUrl>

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

static void settle(int ms = 100)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

static BinderItem *textDoc(Project *p, const QString &title, const QString &text)
{
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, title);
    QTextCursor c(p->docs()->text(it->id));
    c.insertText(text);
    return it;
}

static TextEditor *showText(MainWindow &w, const QList<BinderItem *> &items, ViewMode mode)
{
    for (EditorPane *pane : w.findChildren<EditorPane *>())
        if (pane->isVisible()) {
            pane->showItems(items, false, int(mode));
            settle(250);
            TextEditor *e = pane->currentEditor();
            if (e) {
                w.activateWindow();
                e->setFocus();
            }
            return e;
        }
    return nullptr;
}

// what a reader sees of a paragraph's format
static QString look(const QTextBlock &b)
{
    const QTextBlockFormat f = b.blockFormat();
    return QStringLiteral("line %1/%2 before %3 after %4 first %5 left %6 align %7 style '%8'")
        .arg(f.lineHeight()).arg(f.lineHeightType()).arg(f.topMargin()).arg(f.bottomMargin()).arg(f.textIndent()).arg(f.leftMargin())
        .arg(int(f.alignment())).arg(f.stringProperty(props::Style));
}

static QString looks(const QTextDocument *d)
{
    QStringList l;
    for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
        l << QStringLiteral("'%1': %2").arg(b.text().left(20), look(b));
    return l.join(QStringLiteral("\n      "));
}

// all paragraphs look like the first one
static bool uniform(const QTextDocument *d)
{
    for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
        if (look(b) != look(d->begin()))
            return false;
    return true;
}

static QStringList paragraphs(const QTextDocument *d)
{
    QStringList l;
    for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
        l << b.text();
    return l;
}

// Enter as a key, or as many on-screen keyboards hand it in: a text of one line break (MobileCare.cpp makes a key of it)
static bool asText = false;
static void enter(QWidget *w, int times = 1)
{
    for (int i = 0; i < times; ++i) {
        if (!asText) {
            QTest::keyClick(w, Qt::Key_Return);
            continue;
        }
        QInputMethodEvent typed;
        typed.setCommitString(QStringLiteral("\n"));
        QCoreApplication::sendEvent(w, &typed);
    }
}

static void toEnd(QTextEdit *e)
{
    QTextCursor c = e->textCursor();
    c.movePosition(QTextCursor::End);
    e->setTextCursor(c);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV1000aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV1000aTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    mobile::installCare();
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;

    // ================================================================ the editor, in both storage formats, and with an on-screen keyboard
    for (const int way : {0, 1, 2}) {
        const bool rtf = way == 1;
        asText = way == 2;
        const QString in = asText ? QStringLiteral("On-screen keyboard: ") : rtf ? QStringLiteral("RTF project: ") : QStringLiteral("Markdown project: ");
        QTemporaryDir td;
        QString err;
        auto p = templates::createProject(blank, td.path(), QStringLiteral("Enter"), &err);
        p->formatting.lineSpacing = 1.5;
        p->formatting.paragraphSpacing = 12;
        p->formatting.firstLineIndent = 24;
        const QString plainId = textDoc(p.get(), QStringLiteral("Plain"), QStringLiteral("The first paragraph."))->id;
        const QString workId = textDoc(p.get(), QStringLiteral("Work"), QStringLiteral("x"))->id;
        const QString lastId = textDoc(p.get(), QStringLiteral("Last"), QStringLiteral("The last document."))->id;
        if (rtf)
            p->docs()->convertStorage(StorageFormat::Rtf, &err);
        p->save(&err);
        const QString path = p->indexPath();
        p.reset();
        QStringList typed;
        {
            MainWindow w;
            w.resize(1100, 760);
            w.show();
            settle(200);
            w.openProject(path);
            settle(400);
            Project *wp = w.project();
            TextEditor *e = wp ? showText(w, {wp->item(plainId)}, ViewMode::Single) : nullptr;
            check(e != nullptr, in + QStringLiteral("(the text is open)"), err);
            if (!e)
                return failures;
            const Formatting f = wp->formatting;

            // the writer's case: all text set to "No Style", then two Enters after a paragraph
            e->selectAll();
            e->applyStyle(QString());
            toEnd(e);
            enter(e, 2);
            check(e->document()->blockCount() == 3, in + QStringLiteral("two Enters after a paragraph give two new lines (the second one was ignored)"),
                  looks(e->document()));
            QTest::keyClicks(e, QStringLiteral("Text after the empty line, long enough to go over more than one line of the editor, so that its line "
                                               "spacing can be seen in the picture as well."));
            enter(e);
            QTest::keyClicks(e, QStringLiteral("One more."));
            typed = paragraphs(e->document());
            check(typed.size() == 4 && uniform(e->document())
                      && look(e->document()->begin()) == look([&] {
                             static QTextDocument d;
                             QTextCursor(&d).setBlockFormat(display::normalBlockFormat(f));
                             return d.begin();
                         }()),
                  in + QStringLiteral("the text after an empty line has the spacing and the indent of the text before it, \"No Style\" as the project sets it"),
                  looks(e->document()));
            settle(100);
            e->grab().save(outDir + (rtf ? QLatin1String("/rtf") : QLatin1String("/markdown")) + QLatin1String("-after-empty-line.png"));

            // the other text of the checks: paragraphs of one style, the cursor in one of them
            e = showText(w, {wp->item(workId)}, ViewMode::Single);
            QTextDocument *d = e->document();
            const auto fill = [&](const QStringList &paras, const QString &style = QString()) {
                QTextCursor c(d);
                c.select(QTextCursor::Document);
                c.removeSelectedText();
                if (c.currentList())
                    c.currentList()->remove(c.block());
                const QTextBlockFormat bf = display::blockFormatFor(f, style);
                const QTextCharFormat cf = display::charFormatFor(f, style);
                c.setBlockFormat(bf);
                c.setBlockCharFormat(cf);
                c.setCharFormat(cf);
                for (int i = 0; i < paras.size(); ++i) {
                    if (i)
                        c.insertBlock(bf, cf);
                    c.insertText(paras[i], cf);
                }
                d->clearUndoRedoStacks();
            };
            const auto at = [&](int block, int offset) { return d->findBlockByNumber(block).position() + offset; };
            const auto put = [&](int block, int offset) {
                QTextCursor c(d);
                c.setPosition(at(block, offset));
                e->setTextCursor(c);
            };
            const auto select = [&](int fromBlock, int from, int toBlock, int to) {
                QTextCursor c(d);
                c.setPosition(at(fromBlock, from));
                c.setPosition(at(toBlock, to), QTextCursor::KeepAnchor);
                e->setTextCursor(c);
            };

            // a font, a size and an alignment set by hand
            fill({QStringLiteral("By hand")});
            e->selectAll();
            e->setFontFamily(QStringLiteral("DejaVu Sans"));
            e->setFontSize(18);
            e->setAlignment(Qt::AlignJustify);
            toEnd(e);
            enter(e, 3);
            QTest::keyClicks(e, QStringLiteral("after"));
            {
                const QTextCharFormat cf = e->textCursor().charFormat();
                check(d->blockCount() == 4 && uniform(d) && (d->lastBlock().blockFormat().alignment() & Qt::AlignJustify)
                          && cf.fontFamilies().toStringList() == QStringList{QStringLiteral("DejaVu Sans")} && qAbs(cf.fontPointSize() - 18) < 0.01,
                      in + QStringLiteral("a font, a size and an alignment set by hand go on over empty lines"),
                      looks(d) + QStringLiteral("; %1 %2").arg(cf.fontFamilies().toStringList().join(QLatin1Char(','))).arg(cf.fontPointSize()));
            }

            // one undo step per Enter
            fill({QStringLiteral("Undo")});
            const QString before = look(d->begin());
            toEnd(e);
            enter(e, 3);
            QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
            const int afterOne = d->blockCount();
            QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
            const int afterTwo = d->blockCount();
            QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
            check(afterOne == 3 && afterTwo == 2 && d->blockCount() == 1 && look(d->begin()) == before,
                  in + QStringLiteral("Undo takes back one Enter after the other"), QStringLiteral("%1, %2, %3").arg(afterOne).arg(afterTwo).arg(d->blockCount()));

            // a selection whose cursor is on an empty line: bold, a comment and a footnote inside it
            for (const bool upward : {false, true}) {
                const QString how = upward ? QStringLiteral("selected upward to an empty line: ") : QStringLiteral("selected down to an empty line: ");
                fill({QString(), QStringLiteral("Some bold words and notes here"), QStringLiteral("Second"), QString(), QStringLiteral("End")});
                QTextCursor c(d);
                c.setPosition(at(1, 5));
                c.setPosition(at(1, 9), QTextCursor::KeepAnchor);
                QTextCharFormat bold;
                bold.setFontWeight(QFont::Bold);
                c.mergeCharFormat(bold);
                select(1, 5, 1, 9);
                const QString comment = e->addLinkedNote(NoteKind::Comment, QStringLiteral("The words of the comment."));
                select(1, 20, 1, 25);
                const QString footnote = e->addLinkedNote(NoteKind::LinkedFootnote, QStringLiteral("The words of the footnote."));
                {
                    QTextCursor s(d->findBlockByNumber(2));
                    s.setBlockFormat(display::blockFormatFor(f, QStringLiteral("Block Quote")));
                }
                d->clearUndoRedoStacks();
                const auto state = [&] {
                    QStringList l;
                    for (QTextBlock b = d->begin(); b.isValid(); b = b.next())
                        for (auto it = b.begin(); !it.atEnd(); ++it) {
                            const QTextCharFormat cf = it.fragment().charFormat();
                            l << it.fragment().text() + QStringLiteral("|%1|").arg(cf.fontWeight() >= QFont::Bold) + cf.stringProperty(props::NoteText);
                        }
                    return l.join(QLatin1Char('\n')) + looks(d);
                };
                const QString was = state();
                if (upward)
                    select(3, 0, 0, 0);
                else
                    select(1, 0, 3, 0);
                enter(e);
                check(!d->toPlainText().contains(QLatin1String("bold")) && d->toPlainText().contains(QLatin1String("End"))
                          && paragraphs(d) == (upward ? QStringList{QString(), QString(), QStringLiteral("End")}
                                                      : QStringList{QString(), QString(), QString(), QStringLiteral("End")})
                          && uniform(d),
                      in + how + QStringLiteral("Enter replaces the selection (it left the text there without its bold, comment, footnote and styles)"),
                      state());
                QTest::keyClick(e, Qt::Key_Z, Qt::ControlModifier);
                check(!comment.isEmpty() && !footnote.isEmpty() && state() == was && was.contains(QLatin1String("The words of the comment."))
                          && was.contains(QLatin1String("The words of the footnote.")),
                      in + how + QStringLiteral("one Undo brings back the text with bold, comment, footnote and styles"), state());
            }

            // styles, headings, lists
            fill({QStringLiteral("Quoted"), QString()}, QStringLiteral("Block Quote"));
            put(1, 0);
            enter(e);
            QTest::keyClicks(e, QStringLiteral("on"));
            check(d->blockCount() == 3 && uniform(d) && d->lastBlock().blockFormat().stringProperty(props::Style) == QLatin1String("Block Quote"),
                  in + QStringLiteral("a paragraph style goes on over an empty line"), looks(d));
            fill({QStringLiteral("Heading")}, QStringLiteral("Heading 1"));
            toEnd(e);
            enter(e, 2);
            check(d->blockCount() == 3 && look(d->findBlockByNumber(1)) == look(d->lastBlock())
                      && d->lastBlock().blockFormat().stringProperty(props::Style).isEmpty() && d->lastBlock().blockFormat().lineHeight() == 150,
                  in + QStringLiteral("after a heading comes body text, also over an empty line"), looks(d));
            fill({QStringLiteral("One big heading")}, QStringLiteral("Heading 1"));
            put(0, 7);
            enter(e);
            check(d->blockCount() == 2 && uniform(d) && d->lastBlock().blockFormat().headingLevel() == 1,
                  in + QStringLiteral("Enter in the middle of a heading: both halves are headings"), looks(d));
            fill({QStringLiteral("item")});
            e->toggleList(false);
            toEnd(e);
            enter(e);
            const bool second = d->blockCount() == 2 && d->lastBlock().textList();
            enter(e);
            const bool ended = d->blockCount() == 2 && !d->lastBlock().textList();
            enter(e);
            check(second && ended && d->blockCount() == 3 && look(d->lastBlock()) == look(d->findBlockByNumber(1)) && d->lastBlock().blockFormat().lineHeight() == 150,
                  in + QStringLiteral("an empty item ends the list, and the next Enter adds a line of body text"), looks(d));
            fill({QStringLiteral("item one"), QStringLiteral("item two")});
            e->selectAll();
            e->toggleList(false);
            select(0, 4, 0, 6);
            const double spacing = d->begin().blockFormat().bottomMargin();
            enter(e);
            check(paragraphs(d) == QStringList{QStringLiteral("item"), QStringLiteral("ne"), QStringLiteral("item two")} && spacing > 1
                      && qAbs(d->begin().blockFormat().bottomMargin() - spacing) < 0.01 && d->findBlockByNumber(1).textList() == d->begin().textList(),
                  in + QStringLiteral("Enter over a selection in a list: a new item, and the item left behind keeps its spacing"), looks(d));

            // a page break before a paragraph belongs to that paragraph
            fill({QStringLiteral("Page"), QStringLiteral("New page")});
            {
                QTextCursor c(d->findBlockByNumber(1));
                QTextBlockFormat bf = c.blockFormat();
                bf.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
                bf.setProperty(props::PageBreak, true);
                c.setBlockFormat(bf);
            }
            toEnd(e);
            enter(e);
            check(d->blockCount() == 3 && d->findBlockByNumber(1).blockFormat().boolProperty(props::PageBreak)
                      && !d->lastBlock().blockFormat().boolProperty(props::PageBreak)
                      && !(d->lastBlock().blockFormat().pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore),
                  in + QStringLiteral("the paragraph after one with a page break has no page break of its own"));

            // letters typed below a picture are letters (a picture's format on them would save each one as a picture)
            fill({QStringLiteral("Picture: ")});
            toEnd(e);
            {
                QImage img(20, 20, QImage::Format_RGB32);
                img.fill(Qt::green);
                const QString rel = wp->docs()->importImage(workId, img);
                d->addResource(QTextDocument::ImageResource, QUrl(rel), img);
                QTextImageFormat pic;
                pic.setName(rel);
                QTextCursor c = e->textCursor();
                c.insertImage(pic);
                e->setTextCursor(c);
            }
            enter(e, 2);
            QTest::keyClicks(e, QStringLiteral("below"));
            check(d->blockCount() == 3 && d->lastBlock().text() == QLatin1String("below") && !e->textCursor().charFormat().isImageFormat(),
                  in + QStringLiteral("text typed two lines below a picture is text"), looks(d));

            // read-only texts
            fill({QStringLiteral("Heading")}, QStringLiteral("Heading 1"));
            toEnd(e);
            e->setReadOnly(true);
            enter(e);
            const int heading = d->blockCount();
            e->setReadOnly(false);
            fill({QStringLiteral("item")});
            e->toggleList(false);
            toEnd(e);
            e->setReadOnly(true);
            enter(e);
            e->setReadOnly(false);
            check(heading == 1 && d->blockCount() == 1, in + QStringLiteral("Enter changes nothing in a read-only text (after a heading, in a list)"), looks(d));

            // Combined Text: the end of the last document
            fill({QStringLiteral("Work")});
            TextEditor *ce = showText(w, {wp->item(workId), wp->item(lastId)}, ViewMode::Combined);
            if (ce) {
                toEnd(ce);
                const int had = ce->document()->blockCount();
                enter(ce, 2);
                QTest::keyClicks(ce, QStringLiteral("combined"));
                check(ce->document()->blockCount() == had + 2 && look(ce->textCursor().block()) == look(ce->textCursor().block().previous().previous()),
                      in + QStringLiteral("Combined Text: the same"), looks(ce->document()));
            } else {
                check(false, in + QStringLiteral("Combined Text: the same"), QStringLiteral("no editor"));
            }
            check(wp->save(&err), in + QStringLiteral("(saved)"), err);
            settle(100);
            w.closeProject();
            settle(200);
        }
        auto again = Project::open(path, &err);
        check(again && paragraphs(again->docs()->text(plainId)) == typed && uniform(again->docs()->text(plainId))
                  && again->docs()->text(plainId)->begin().blockFormat().lineHeight() == 150,
              in + QStringLiteral("saved and opened again: the same paragraphs with the same spacing"),
              again ? looks(again->docs()->text(plainId)) : err);
    }

    // ================================================================ the long text fields of objects
    for (const bool text : {false, true}) {
        asText = text;
        const QString in = asText ? QStringLiteral("On-screen keyboard: ") : QString();
        ObjectTextEdit o;
        o.setMarkdownText(QStringLiteral("First\n\nSecond"));
        o.show();
        settle(50);
        toEnd(&o);
        const QString was = look(o.document()->lastBlock());
        enter(&o, 2);
        QTest::keyClicks(&o, QStringLiteral("Third"));
        check(paragraphs(o.document()) == QStringList{QStringLiteral("First"), QStringLiteral("Second"), QString(), QStringLiteral("Third")}
                  && look(o.document()->lastBlock()) == was,
              in + QStringLiteral("a long text field of an object: no Enter is ignored, the format stays"), looks(o.document()));
        o.setMarkdownText(QStringLiteral("# Heading\n\n- item"));
        toEnd(&o);
        enter(&o, 2);
        const bool listEnded = !o.document()->lastBlock().textList();
        QTextCursor c(o.document()->begin());
        c.movePosition(QTextCursor::EndOfBlock);
        o.setTextCursor(c);
        enter(&o);
        check(listEnded && o.document()->begin().blockFormat().headingLevel() == 1 && o.document()->begin().next().blockFormat().headingLevel() == 0,
              in + QStringLiteral("... an empty item still ends its list, normal text still follows a heading"), looks(o.document()));
    }

    // ================================================================ the notes of a mind map
    for (const bool text : {false, true}) {
        asText = text;
        MindMapPrefs::instance().enterEndsEditing = false;
        QGraphicsScene scene;
        QGraphicsView view(&scene);
        auto *note = new NoteTextItem(QStringLiteral("Note"));
        scene.addItem(note);
        note->setTextInteractionFlags(Qt::TextEditorInteraction);
        QTextCursor c(note->document());
        QTextBlockFormat centered;
        centered.setAlignment(Qt::AlignHCenter);
        c.setBlockFormat(centered);
        c.movePosition(QTextCursor::End);
        view.show();
        view.activateWindow();
        view.setFocus();
        settle(150);
        note->setFocus();
        note->setTextCursor(c);
        enter(asText ? static_cast<QWidget *>(&view) : view.viewport(), 2); // (Android's keyboard writes to what has the focus)
        check(note->document()->blockCount() == 3 && uniform(note->document()) && (note->document()->lastBlock().blockFormat().alignment() & Qt::AlignHCenter),
              (asText ? QStringLiteral("On-screen keyboard: ") : QString()) + QStringLiteral("a note of a mind map: no Enter is ignored, the text stays centered"), looks(note->document()));
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
