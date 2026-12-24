// Long texts and large Combined Texts appear quickly (0.110.0), and nothing of the text is touched by it
// (xvfb-run -a ./qb_v1100a_tests /tmp/shots; exit code = number of failed checks):
//   - the spelling marks, zoomed sizes and link colors are what Qt's own QSyntaxHighlighter would show, through hundreds of edits,
//     undo and redo and a word that is being composed
//   - putting them on is no change of the text: no undo step, no "modified", no report to Live Sync, which gets exactly what is typed
//   - a text is laid out once for a pass, not once for each paragraph; not at all when nothing changes
//   - a Combined Text appears in one go: complete, in its order, each document in its place
// The checks count layouts and moves; they measure no time, so a slow computer cannot fail them.
#include "android/Mobile.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/SpellChecker.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QDir>
#include <QInputMethodEvent>
#include <QLabel>
#include <QRandomGenerator>
#include <QStyleFactory>
#include <QSyntaxHighlighter>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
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

static const QColor kStoredLink(30, 90, 200);

// paragraphs of one line each; every seventh has a name that no dictionary has
static QString dialogue(int paragraphs)
{
    QStringList l;
    for (int i = 0; i < paragraphs; ++i)
        l << (i % 7 == 3 ? QStringLiteral("The harbor was quiet when Kjeldorqx walked home, line %1.").arg(i)
                         : QStringLiteral("She counted the lanterns above the water, line %1.").arg(i));
    return l.join(QLatin1Char('\n'));
}

static int marks(const QTextDocument *doc)
{
    int n = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        for (const QTextLayout::FormatRange &r : b.layout()->formats())
            if (r.format.underlineStyle() != QTextCharFormat::NoUnderline)
                ++n;
    return n;
}

// Qt's own highlighter with the same formats: what the text would show with it
class QtHighlighter : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString &) override
    {
        for (const QTextLayout::FormatRange &r : SpellHighlighter::formatsOf(currentBlock()))
            setFormat(r.start, r.length, r.format);
    }
};

static QString firstDifference(const QTextDocument *a, const QTextDocument *b)
{
    QTextBlock x = a->begin(), y = b->begin();
    for (; x.isValid() && y.isValid(); x = x.next(), y = y.next()) {
        if (x.text() != y.text())
            return QStringLiteral("the text of paragraph %1").arg(x.blockNumber());
        if (x.layout()->formats() != y.layout()->formats())
            return QStringLiteral("paragraph %1 \"%2\": %3 and %4 ranges").arg(x.blockNumber()).arg(x.text().left(60)).arg(x.layout()->formats().size()).arg(y.layout()->formats().size());
    }
    return x.isValid() == y.isValid() ? QString() : QStringLiteral("the number of paragraphs");
}

static void sameAsQtTests()
{
    std::printf("== the same marks as Qt's own highlighter\n");
    QTextDocument ours, qts, bare; // (the last has no highlighter at all)
    for (QTextDocument *d : {&ours, &qts, &bare}) {
        d->setProperty("qbZoom", 1.5);
        d->setProperty("qbPaper", QColor(20, 20, 24)); // (a dark paper: links get another color)
        d->setPlainText(dialogue(60));
        d->documentLayout(); // (Qt reports edits, also to its own highlighter, only of a text that has a layout)
    }
    SpellChecker::attach(&ours);
    QtHighlighter reference(&qts);
    QCoreApplication::processEvents();
    check(marks(&ours) >= 8 && firstDifference(&ours, &qts).isEmpty(), QStringLiteral("a text of 60 paragraphs"), firstDifference(&ours, &qts));

    QStringList told[2]; // what Live Sync and a second view of the text hear about each edit
    for (int i = 0; i < 2; ++i)
        QObject::connect(i == 0 ? &ours : &bare, &QTextDocument::contentsChange, [&told, i](int pos, int removed, int added) { told[i] << QStringLiteral("%1 -%2 +%3").arg(pos).arg(removed).arg(added); });

    QRandomGenerator rnd(20261224);
    static const char *const pieces[] = {"word", " Sefarinqx", "\n", " and the tide\nwaited for Torvaldqx ", "'s", ". ", "x", "\n\n", "Route66 "};
    QString bad;
    int steps = 0, undone = 0;
    for (; steps < 600 && bad.isEmpty(); ++steps) {
        const int kind = rnd.bounded(10);
        const int len = ours.characterCount() - 1;
        const int from = rnd.bounded(len + 1), to = qMin(len, from + rnd.bounded(kind == 3 ? 120 : 12));
        const QString piece = QString::fromLatin1(pieces[rnd.bounded(int(std::size(pieces)))]);
        const int size = 8 + rnd.bounded(20);
        for (QTextDocument *d : {&ours, &qts, &bare}) {
            QTextCursor c(d);
            c.setPosition(from);
            if (kind == 8) {
                d->undo();
                continue;
            }
            if (kind == 9) {
                d->redo();
                continue;
            }
            if (kind >= 2 && kind <= 7)
                c.setPosition(to, QTextCursor::KeepAnchor);
            QTextCharFormat f;
            if (kind <= 2) {
                c.insertText(piece);
            } else if (kind <= 4) {
                c.removeSelectedText();
            } else if (kind == 5) {
                f.setFontPointSize(size); // (a size of its own: zoomed on screen only)
                c.mergeCharFormat(f);
            } else if (kind == 6) {
                f.setAnchor(true); // (no spell check in a link)
                f.setAnchorHref(QStringLiteral("https://example.org"));
                f.setForeground(kStoredLink);
                c.mergeCharFormat(f);
            } else {
                f.setFontWeight(QFont::Bold);
                c.mergeCharFormat(f);
            }
        }
        undone += kind == 8;
        bad = firstDifference(&ours, &qts);
    }
    check(bad.isEmpty() && undone > 20, QStringLiteral("... and after each of 600 edits, among them undo and redo"), QStringLiteral("after step %1: %2").arg(steps).arg(bad));
    check(told[0].size() > 300 && told[0] == told[1], QStringLiteral("... each reported exactly as in a text without spell check"), QStringLiteral("%1 and %2 reports").arg(told[0].size()).arg(told[1].size()));
    check(ours.toHtml() == bare.toHtml(), QStringLiteral("... and with the same text and formats at the end"));
    for (QTextDocument *d : {&ours, &qts})
        d->setProperty("qbZoom", 0.8);
    reference.rehighlight();
    QCoreApplication::processEvents();
    bad = firstDifference(&ours, &qts);
    check(bad.isEmpty(), QStringLiteral("... and at another zoom"), bad);

    // a word that is being composed (an input method, the on-screen keyboard of a tablet) stands in the layout only
    QTextEdit a, b;
    for (QTextEdit *e : {&a, &b}) {
        e->setPlainText(QStringLiteral("Kjeldorqx walked home with Kjeldorqx again."));
        e->resize(400, 200);
        e->show();
    }
    SpellChecker::attach(a.document());
    QtHighlighter reference2(b.document());
    QCoreApplication::processEvents();
    QTextCharFormat under;
    under.setUnderlineStyle(QTextCharFormat::DashUnderline);
    const auto compose = [&](const QString &preedit, const QString &commit) {
        for (QTextEdit *e : {&a, &b}) {
            QList<QInputMethodEvent::Attribute> attrs;
            if (!preedit.isEmpty())
                attrs << QInputMethodEvent::Attribute(QInputMethodEvent::TextFormat, 0, int(preedit.size()), under);
            QInputMethodEvent ev(preedit, attrs);
            ev.setCommitString(commit);
            QApplication::sendEvent(e, &ev);
        }
        const QString d = firstDifference(a.document(), b.document());
        if (bad.isEmpty())
            bad = d;
    };
    for (const int at : {0, 4, 9, 20, 27, 30, 36}) {
        for (QTextEdit *e : {&a, &b}) {
            QTextCursor c = e->textCursor();
            c.setPosition(at);
            e->setTextCursor(c);
        }
        compose(QStringLiteral("k"), QString());
        compose(QStringLiteral("kee"), QString());
        SpellChecker::rehighlightAll();
        reference2.rehighlight();
        compose(QStringLiteral("keep"), QString());
        compose(QString(), QStringLiteral("keepqx"));
    }
    check(bad.isEmpty() && a.toPlainText() == b.toPlainText(), QStringLiteral("... and while a word is being composed, at seven places"), bad);
}

// what a follower of the text (Live Sync, the second view of a document) makes of the reports of its changes
struct Follower : QObject
{
    QTextDocument *doc;
    QString text;
    int reports = 0, contents = 0;
    QList<int> last;
    explicit Follower(QTextDocument *d) : doc(d), text(plain())
    {
        connect(d, &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
            ++reports;
            last = {pos, removed, added};
            const QString now = plain();
            text = text.left(pos) + now.mid(pos, added) + text.mid(pos + removed);
        });
        connect(d, &QTextDocument::contentsChanged, this, [this] { ++contents; });
    }
    QString plain() const
    {
        QTextCursor c(doc);
        c.select(QTextCursor::Document);
        return c.selectedText() + QChar(0x2029);
    }
    bool exact() const { return text == plain(); }
};

static void untouchedTests()
{
    std::printf("== the text itself is not touched\n");
    QTextDocument d;
    d.setPlainText(dialogue(300));
    QTextCursor c(&d);
    c.insertText(QStringLiteral("First. "));
    d.setModified(false);
    const QString html = d.toHtml();
    const int undo = d.availableUndoSteps(), revision = d.revision();
    d.documentLayout(); // (Qt reports the whole text once when a text gets its layout)
    Follower f(&d);
    SpellChecker::attach(&d);
    check(marks(&d) == 43, QStringLiteral("the marks are there at once (43 names)"), QString::number(marks(&d)));
    QCoreApplication::processEvents();
    SpellChecker::rehighlightAll();
    d.setProperty("qbZoom", 1.3);
    QCoreApplication::processEvents();
    SpellChecker::instance().ignore(QStringLiteral("Kjeldorqx"));
    check(marks(&d) == 0, QStringLiteral("Ignore takes them away"), QString::number(marks(&d)));
    check(!d.isModified() && d.toHtml() == html && d.availableUndoSteps() == undo && d.revision() == revision,
          QStringLiteral("text, formats, undo steps and \"modified\" are as before"));
    check(f.contents == 0 && f.reports == 0, QStringLiteral("... and nobody was told of a change"), QStringLiteral("%1 and %2").arg(f.contents).arg(f.reports));
    c.setPosition(100);
    c.insertText(QStringLiteral("k"));
    check(f.reports == 1 && f.last == QList<int>{100, 0, 1} && f.exact(), QStringLiteral("the next key is reported as this one letter"),
          QStringLiteral("%1 reports, the last %2 %3 %4").arg(f.reports).arg(f.last.value(0)).arg(f.last.value(1)).arg(f.last.value(2)));
    d.undo();
    check(d.toHtml() == html && f.exact(), QStringLiteral("... and one Undo takes back just that"));

    std::printf("== in the middle of an edit\n");
    SpellChecker::setEnabled(false);
    c.beginEditBlock();
    c.setPosition(10);
    c.insertText(QStringLiteral("Sefarinqx "));
    SpellChecker::setEnabled(true); // (a pass over all texts)
    d.setProperty("qbZoom", 1.1);
    QCoreApplication::processEvents(); // (the window goes on while the edit is open: this has to come back)
    check(marks(&d) == 0, QStringLiteral("no pass in the middle of an edit"), QString::number(marks(&d)));
    c.setPosition(d.findBlockByNumber(40).position());
    c.insertText(QStringLiteral("Torvaldqx "));
    c.setPosition(d.findBlockByNumber(100).position());
    c.setPosition(d.findBlockByNumber(110).position(), QTextCursor::KeepAnchor);
    c.removeSelectedText();
    c.endEditBlock();
    check(f.exact(), QStringLiteral("a pass during an edit: the edit is still reported completely"));
    QCoreApplication::processEvents();
    check(marks(&d) == 2, QStringLiteral("... and the marks come right after it"), QString::number(marks(&d)));
    d.undo();
    check(d.toHtml() == html && f.exact(), QStringLiteral("... and one Undo takes it back"));
}

struct Layouts : QObject
{
    int n = 0;
    explicit Layouts(QTextDocument *d) { connect(d->documentLayout(), &QAbstractTextDocumentLayout::update, this, [this] { ++n; }); }
    int take()
    {
        QCoreApplication::processEvents();
        return std::exchange(n, 0);
    }
};

static void onceTests()
{
    std::printf("== laid out once\n");
    QTextDocument d;
    d.setPlainText(dialogue(700));
    d.setTextWidth(500);
    Layouts l(&d);
    SpellChecker::attach(&d);
    int n = l.take();
    check(marks(&d) == 100 && n <= 2, QStringLiteral("700 paragraphs with 100 marks: one layout"), QStringLiteral("%1 marks, %2 layouts").arg(marks(&d)).arg(n));
    SpellChecker::rehighlightAll();
    n = l.take();
    check(n == 0, QStringLiteral("a pass that changes nothing: none"), QString::number(n));
    SpellChecker::instance().addToPersonal(QStringLiteral("Kjeldorqx"));
    n = l.take();
    check(marks(&d) == 0 && n <= 2, QStringLiteral("Add to Dictionary: one"), QStringLiteral("%1 marks, %2 layouts").arg(marks(&d)).arg(n));
    SpellChecker::instance().removePersonalWords({QStringLiteral("Kjeldorqx")});
    n = l.take();
    check(marks(&d) == 100 && n <= 2, QStringLiteral("removed from it: one"), QStringLiteral("%1 marks, %2 layouts").arg(marks(&d)).arg(n));
    d.setProperty("qbZoom", 1.4);
    d.setProperty("qbPaper", QColor(20, 20, 24));
    n = l.take();
    check(n <= 1, QStringLiteral("another zoom and paper: at most one"), QString::number(n));
}

static EditorPane *visiblePane(MainWindow *w)
{
    for (EditorPane *p : w->findChildren<EditorPane *>())
        if (p->isVisible())
            return p;
    return nullptr;
}

struct Moves : QObject
{
    int n = 0;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Move && (qobject_cast<TextEditor *>(o) || qobject_cast<QLabel *>(o)))
            ++n;
        return false;
    }
};

static void windowTests()
{
    std::printf("== in the program\n");
    const int documents = 150;
    QTemporaryDir work;
    QString err;
    std::shared_ptr<Project> made = Project::create(work.path(), QStringLiteral("Quick"), &err);
    check(made != nullptr, QStringLiteral("(a project)"), err);
    if (!made)
        return;
    const auto add = [&](BinderItem *parent, const QString &title, const QString &text) {
        BinderItem *it = made->model()->createItem(parent, -1, ItemType::Text, title);
        QTextCursor(made->docs()->text(it->id)).insertText(text);
        return it->id;
    };
    const QString shortId = add(made->draft(), QStringLiteral("Short"), dialogue(5));
    const QString longId = add(made->draft(), QStringLiteral("Dialogue"), dialogue(1500));
    BinderItem *folder = made->model()->createItem(made->draft(), -1, ItemType::Folder, QStringLiteral("Notes"));
    const QString folderId = folder->id;
    for (int i = 0; i < documents; ++i)
        add(folder, QStringLiteral("Note %1").arg(i), i % 5 == 4 ? QString() : QStringLiteral("Note %1 begins. ").arg(i) + dialogue(1 + i % 4));
    check(made->save(&err), QStringLiteral("(saved)"), err);
    const QString dir = made->folderPath();
    made.reset();

    MainWindow w;
    w.resize(1300, 850);
    w.show();
    (void)QTest::qWaitForWindowExposed(&w);
    std::unique_ptr<Project> opened(Project::open(dir, &err).release());
    check(opened && w.adoptProject(std::move(opened)), QStringLiteral("(opened)"), err);
    Project *p = w.project();
    EditorPane *pane = visiblePane(&w);
    if (!p || !pane) {
        check(false, QStringLiteral("(an editor)"));
        return;
    }
    const auto show = [&](const QString &id, ViewMode mode) {
        pane->showItems({p->item(id)}, false, int(mode));
        QTest::qWait(150);
        return pane->currentEditor();
    };

    show(shortId, ViewMode::Single);
    QTextDocument *doc = p->docs()->text(longId);
    Layouts l(doc);
    TextEditor *e = show(longId, ViewMode::Single);
    int n = l.take();
    check(e && e->document() == doc && marks(doc) == 214, QStringLiteral("a text of 1,500 paragraphs opens with its 214 marks"), QString::number(marks(doc)));
    check(n > 0 && n < 40, QStringLiteral("... laid out a few times, not once for each paragraph"), QStringLiteral("%1 layouts").arg(n));
    const double height = doc->size().height();
    p->docs()->setZoom(1.5);
    QTest::qWait(150);
    n = l.take();
    check(n > 0 && n < 40 && doc->size().height() > height * 1.2, QStringLiteral("a zoom step too"), QStringLiteral("%1 layouts, %2 and %3 px high").arg(n).arg(height).arg(doc->size().height()));
    p->docs()->setZoom(1.0);
    QTest::qWait(150);
    check(qAbs(doc->size().height() - height) < 1 && marks(doc) == 214, QStringLiteral("... and back: the same height and marks"), QStringLiteral("%1 and %2").arg(height).arg(doc->size().height()));
    check(!p->docs()->hasDirty(), QStringLiteral("nothing of it is to be saved"));

    std::printf("== Combined Text\n");
    show(shortId, ViewMode::Single);
    AppSettings::instance().showTitlesInCombined = true;
    Moves moves;
    qApp->installEventFilter(&moves);
    show(folderId, ViewMode::Combined);
    qApp->removeEventFilter(&moves);
    TextColumnView *view = nullptr;
    const auto findView = [&] {
        view = nullptr;
        for (TextColumnView *v : w.findChildren<TextColumnView *>())
            if (v->isVisible() && v->editors().size() > 10)
                view = v;
        return view != nullptr;
    };
    check(findView(), QStringLiteral("the Combined Text of the folder is shown"));
    if (!view)
        return;
    // (one by one, each of the documents was moved again for each that came after it: about 150 x 150 / 2 times)
    check(moves.n < documents * 12, QStringLiteral("its documents take their places together"), QStringLiteral("%1 moves for %2 documents").arg(moves.n).arg(view->editors().size()));
    const auto complete = [&](const QString &what) {
        const QList<TextEditor *> editors = view->editors();
        QString bad;
        int bottom = 0, texts = 0, titles = 0;
        for (int i = 0; i < editors.size() && bad.isEmpty(); ++i) {
            TextEditor *t = editors.at(i);
            const QString title = t->item() ? t->item()->title : QString(), text = t->toPlainText();
            const bool note = title.startsWith(QLatin1String("Note "));
            const int at = t->mapTo(view->widget(), QPoint(0, 0)).y();
            const int need = int(std::ceil(t->document()->size().height()));
            if (!t->isVisible())
                bad = QStringLiteral("\"%1\" is not visible").arg(title);
            else if (at < bottom)
                bad = QStringLiteral("\"%1\" begins at %2, the one before ends at %3").arg(title).arg(at).arg(bottom);
            else if (t->height() < need || t->height() > need + 80)
                bad = QStringLiteral("\"%1\" is %2 px high, its text %3").arg(title).arg(t->height()).arg(need);
            else if (note && (title != QStringLiteral("Note %1").arg(texts) || (texts % 5 != 4 && !text.startsWith(title + QStringLiteral(" begins.")))))
                bad = QStringLiteral("\"%1\" is number %2, with the text \"%3\"").arg(title).arg(texts).arg(text.left(30));
            bottom = at + t->height();
            texts += note;
        }
        for (const QLabel *t : view->widget()->findChildren<QLabel *>())
            titles += t->isVisible() && t->height() > 5;
        check(bad.isEmpty() && texts == documents && titles == editors.size(), what, QStringLiteral("%1 of %2 documents, %3 titles; %4").arg(texts).arg(documents).arg(titles).arg(bad));
    };
    complete(QStringLiteral("all of them, in their order, with their titles, each below the one before, as high as its text"));
    w.grab().save(outDir + QStringLiteral("/combined.png"));

    TextEditor *third = view->editors().value(view->editors().size() / 2);
    third->setFocus();
    QTextCursor c = third->textCursor();
    c.movePosition(QTextCursor::End);
    third->setTextCursor(c);
    const QString before = third->toPlainText();
    QTest::keyClicks(third, QStringLiteral(" Sefarinqx"));
    QTest::qWait(100);
    check(third->hasFocus() && third->toPlainText() == before + QStringLiteral(" Sefarinqx") && p->docs()->hasDirty(), QStringLiteral("typing in the middle of it goes into that document"));
    check(p->docs()->text(third->item()->id)->toPlainText().endsWith(QLatin1String(" Sefarinqx")) && view->viewport()->rect().contains(third->mapTo(view->viewport(), third->cursorRect().center())), QStringLiteral("... which is in sight"));
    w.grab().save(outDir + QStringLiteral("/combined-typed.png"));
    show(shortId, ViewMode::Single);
    show(folderId, ViewMode::Combined);
    if (findView())
        complete(QStringLiteral("away and back: complete again"));
    check(view && view->editors().value(view->editors().size() / 2)->toPlainText().endsWith(QLatin1String(" Sefarinqx")), QStringLiteral("... with what was typed"));
    p->docs()->setZoom(1.3);
    QTest::qWait(150);
    if (view)
        complete(QStringLiteral("at another zoom, too"));
    p->docs()->setZoom(1.0);
    check(p->save(&err) && !p->docs()->hasDirty(), QStringLiteral("(saved)"), err);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_DATA_DIR", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV1100aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV1100aTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    // the app's own dictionaries, out of the APK, as the program's start does it (android/MobileStart.cpp): a suite has no such start
    const int copied = mobile::copyDictionaries(QStringLiteral("assets:/dictionaries"), dataDir() + QStringLiteral("/dictionaries"));
    check(SpellChecker::instance().setLanguage(QStringLiteral("en_US")), QStringLiteral("(the American English dictionary is there)"),
          QStringLiteral("%1 file(s) copied").arg(copied));
    SpellChecker::setEnabled(true);
    sameAsQtTests();
    onceTests();
    windowTests();
    untouchedTests(); // (last: it lets the spell check ignore the name)
    std::printf("%d failure(s)\n", failures);
    return failures;
}
