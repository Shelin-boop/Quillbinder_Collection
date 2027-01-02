// 0.115.0: the two color buttons of the format bar show the color of the text at the cursor or of the selection (before: the color that the next click
// would apply), and a click on them opens the colors, the one used last in front. In the editor, in the text of an object, in the notes of a mind map,
// and where there is no text.
//
//   xvfb-run -a ./qb_v0115b_tests /tmp/shots
#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/BinderModel.h"
#include "core/ProjectTemplates.h"
#include "text/TextUtil.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/ColorPickButton.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/MindMapController.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/ObjectsUi.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QIcon>
#include <QInputMethodEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QPointingDevice>
#include <QStyleFactory>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QToolBar>
#include <cstdio>

using namespace qb;
using Shown = ColorPickButton::Shown;
#define QS QStringLiteral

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

static void settle(int ms = 80)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

static QString state(const ColorPickButton *b)
{
    return b->shown() == Shown::One ? b->shownColor().name() : b->shown() == Shown::Several ? QS("several") : QS("nothing");
}

// the color in the middle of the bar as it is painted
static QColor painted(const ColorPickButton *b)
{
    const QImage i = b->icon().pixmap(32, 32).toImage();
    const double r = i.devicePixelRatio();
    return i.pixelColor(int(i.width() / 2 + 1 * r), i.height() - int(3 * r));
}

static void put(TextEditor *e, const QString &from, const QString &to = QString())
{
    const int a = e->document()->find(from).selectionStart();
    QTextCursor c(e->document());
    c.setPosition(a);
    c.setPosition(to.isEmpty() ? a + int(from.size()) : e->document()->find(to).selectionEnd(), QTextCursor::KeepAnchor);
    e->setTextCursor(c);
    settle();
}

static void cursorIn(TextEditor *e, const QString &word)
{
    QTextCursor c(e->document());
    c.setPosition(e->document()->find(word).selectionStart() + 2);
    e->setTextCursor(c);
    settle();
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QS("QuillbinderV0115bTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0115bTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QS(":/icons"));
    QIcon::setThemeName(QS("qbicons"));
    QIcon::setFallbackThemeName(QS("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QS("light");
    as.spellCheck = false;
    as.backupOnClose = as.backupOnOpen = false;
    // as on the PC where it was seen: both buttons were used with a light green last
    const QColor green(0xb7, 0xf2, 0xb2);
    as.barTextColor = as.barHighlightColor = green;
    as.save();
    theme::apply();

    QTemporaryDir work;
    templates::Info novel;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            novel = t;
    QString err;
    auto proj = templates::createProject(novel, work.path(), QS("The Weir"), &err);
    check(proj != nullptr, QS("(project made)"), err);
    if (!proj)
        return 1;
    Project *p = proj.get();
    BinderItem *folder = p->model()->createItem(p->draft(), -1, ItemType::Folder, QS("Part One"));
    BinderItem *a = p->model()->createItem(folder, -1, ItemType::Text, QS("Water"));
    {
        QTextDocument *d = p->docs()->text(a->id);
        QTextCursor c(d);
        c.insertText(QS("The plain water ran under a crimson bridge, past a marked stone and a bluebell field."));
        const auto color = [&](const QString &word, const QColor &fg, const QColor &bg) {
            QTextCursor w = d->find(word);
            QTextCharFormat f;
            if (bg.isValid())
                f = text::highlightFormat(bg);
            if (fg.isValid())
                f.setForeground(fg);
            w.mergeCharFormat(f);
        };
        color(QS("crimson"), QColor(180, 20, 40), QColor());
        color(QS("marked"), QColor(), QColor(255, 230, 0));
        color(QS("bluebell"), QColor(20, 40, 200), QColor(200, 255, 200));
        p->save(&err);
    }
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1500, 900);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QS("(project open)"));
    settle(500);
    auto *binder = w.findChild<BinderPanel *>();
    binder->select({a}, true);
    settle(400);
    auto *bar = w.findChild<QToolBar *>(QS("characterBar"));
    auto *text = w.findChild<ColorPickButton *>(QS("textColorButton"));
    auto *high = w.findChild<ColorPickButton *>(QS("highlightButton"));
    TextEditor *e = nullptr;
    for (TextEditor *x : w.findChildren<TextEditor *>())
        if (x->isVisible() && x->toPlainText().contains(QLatin1String("plain water")))
            e = x;
    check(bar && text && high && e && text->isVisible() && high->isVisible(), QS("(the format bar, its two color buttons and the editor)"));
    if (!bar || !text || !high || !e)
        return 1;
    e->setFocus();

    // ---- what the bars show
    cursorIn(e, QS("plain"));
    const QColor ink = e->palette().color(QPalette::Text);
    check(text->shown() == Shown::One && text->shownColor() == ink && ink.lightness() < 60 && high->shown() == Shown::Nothing,
          QS("Ordinary text: the text color button shows the dark color of the text, the highlight button shows none (it was the light green of the last use)"),
          state(text) + QLatin1Char(' ') + state(high));
    check(painted(text).lightness() < 60 && painted(high).alpha() < 40, QS("... and the bars are painted that way"),
          painted(text).name(QColor::HexArgb) + QLatin1Char(' ') + painted(high).name(QColor::HexArgb));
    bar->grab().save(outDir + QS("/v0115b-01-ordinary-text.png"));
    cursorIn(e, QS("crimson"));
    check(text->shownColor() == QColor(180, 20, 40) && high->shown() == Shown::Nothing && painted(text).red() > 150 && painted(text).green() < 60,
          QS("In a word with a color of its own: the button shows that color"), state(text) + QLatin1Char(' ') + state(high));
    cursorIn(e, QS("marked"));
    check(text->shownColor() == ink && high->shown() == Shown::One && high->shownColor() == QColor(255, 230, 0),
          QS("In highlighted text: the highlight button shows the highlight, the text color stays the ordinary one"), state(text) + QLatin1Char(' ') + state(high));
    bar->grab().save(outDir + QS("/v0115b-02-highlighted-text.png"));
    put(e, QS("bluebell"));
    check(text->shownColor() == QColor(20, 40, 200) && high->shownColor() == QColor(200, 255, 200), QS("A selected word: both colors of it"),
          state(text) + QLatin1Char(' ') + state(high));
    put(e, QS("crimson"), QS("marked"));
    check(text->shown() == Shown::Several && high->shown() == Shown::Several, QS("A selection with several colors: both buttons are neutral"),
          state(text) + QLatin1Char(' ') + state(high));
    bar->grab().save(outDir + QS("/v0115b-03-several-colors.png"));
    put(e, QS("The plain"), QS("under"));
    check(text->shownColor() == ink && high->shown() == Shown::Nothing, QS("... and a selection of ordinary text shows the ordinary colors again"),
          state(text) + QLatin1Char(' ') + state(high));
    QTest::keyClick(e, Qt::Key_End, Qt::ControlModifier);
    settle();
    check(text->shownColor() == ink && high->shown() == Shown::Nothing, QS("Typing keys that move the cursor are followed, too"));

    // ---- a click opens the colors, the last one in front, and changes no text
    const QString before = e->document()->toHtml();
    put(e, QS("water"));
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    ColorPickPopup *pop = text->popup();
    check(pop && pop->isVisible() && e->document()->toHtml() == before, QS("A click on the button opens the colors and changes no text"));
    if (!pop)
        return 1;
    check(pop->lastUsed() && pop->lastUsed()->isVisible() && pop->lastUsed()->geometry().right() < pop->swatches().first()->geometry().left()
              && pop->lastUsed()->icon().pixmap(18, 18).toImage().pixelColor(9, 9) == green,
          QS("... with the color used last in front of the others"));
    pop->grab().save(outDir + QS("/v0115b-04-the-colors.png"));
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    check(!pop->isVisible(), QS("... a second click on the button closes them"));
    // a mouse that comes to the button and clicks at once, and a finger always: the button's own wait for a resting mouse ends after the click
    {
        const QPointF in = QRectF(text->rect()).center();
        QEnterEvent enter(in, text->mapTo(&w, in), text->mapToGlobal(in));
        QCoreApplication::sendEvent(text, &enter);
        QTest::mouseClick(text, Qt::LeftButton);
        settle(700);
        check(text->popup() && text->popup()->isVisible(), QS("A click before the mouse has rested on the button opens the colors"));
        QTest::mouseClick(text, Qt::LeftButton);
        settle();
        check(!text->popup()->isVisible(), QS("... and the next click closes them, too"));
        settle(700);
        check(!text->popup()->isVisible(), QS("... for good"));
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(text, &leave);
    }
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::mouseClick(text->popup()->lastUsed(), Qt::LeftButton);
    settle();
    const auto fg = [&](const QString &word) { QTextCursor c = e->document()->find(word); return c.charFormat().foreground().color(); };
    const auto bg = [&](const QString &word) { QTextCursor c = e->document()->find(word); return c.charFormat().background(); };
    check(!text->popup()->isVisible() && fg(QS("water")) == green && text->shownColor() == green, QS("One click on it applies the color again, and the button shows it"),
          fg(QS("water")).name() + QLatin1Char(' ') + state(text));
    put(e, QS("stone"));
    QTest::mouseClick(high, Qt::LeftButton);
    settle();
    QTest::mouseClick(high->popup()->lastUsed(), Qt::LeftButton);
    settle();
    check(bg(QS("stone")).color() == green && high->shownColor() == green && text->shownColor() == ink, QS("The same for the highlight"),
          state(text) + QLatin1Char(' ') + state(high));
    // "No Highlight" and "Automatic" take the color away, and the one used last stays in front
    QTest::mouseClick(high, Qt::LeftButton);
    settle();
    QTest::mouseClick(high->popup()->swatches().at(6), Qt::LeftButton);
    settle();
    check(bg(QS("stone")).style() == Qt::NoBrush && high->shown() == Shown::Nothing && high->color() == green && AppSettings::instance().barHighlightColor == green,
          QS("\"No Highlight\" takes it away: the button shows none, and the color used last stays for the next time"), state(high));
    put(e, QS("water"));
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::mouseClick(text->popup()->swatches().at(6), Qt::LeftButton);
    settle();
    check(text->shownColor() == ink && text->color() == green, QS("\"Automatic\" the same for the text color"), state(text));
    check(e->document()->find(QS("water")).charFormat().foreground().style() == Qt::NoBrush, QS("... and the text has no color of its own any more"));
    // what is typed next
    QTest::keyClick(e, Qt::Key_End, Qt::ControlModifier);
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::mouseClick(text->popup()->swatches().at(1), Qt::LeftButton); // blue
    settle();
    const QColor blue = ColorPickButton::palette().at(1).second;
    check(text->shownColor() == blue, QS("Without a selection: the button shows the color of what is typed next"), state(text));
    QTest::keyClicks(e, QS(" Sky"));
    settle();
    check(fg(QS("Sky")) == blue && text->shownColor() == blue && text->color() == blue, QS("... and it is typed in it"), fg(QS("Sky")).name());
    // closing the colors without choosing one
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::keyClick(e, Qt::Key_Escape);
    check(!text->popup()->isVisible(), QS("Escape closes the colors"));
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::mouseClick(e->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(60, 200));
    check(!text->popup()->isVisible(), QS("A click into the text closes them, too (a finger never \"leaves\" the button)"));
    const QString len = e->toPlainText();
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QTest::keyClicks(e, QS("x"));
    check(!text->popup()->isVisible() && e->toPlainText().size() == len.size() + 1, QS("... and so does writing on; the letter is typed"));
    e->undo();
    // the words of an on-screen keyboard come without keys; an empty message of the input method is no writing
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    QInputMethodEvent nothing;
    QCoreApplication::sendEvent(e, &nothing);
    check(text->popup()->isVisible(), QS("An empty message of the input method leaves the colors open"));
    QInputMethodEvent word;
    word.setCommitString(QS(" rain"));
    QCoreApplication::sendEvent(e, &word);
    check(!text->popup()->isVisible() && e->toPlainText().endsWith(QLatin1String(" rain")), QS("... and a word from an on-screen keyboard closes them; it is written"));
    e->undo();
    // a pen: its press goes to the button, then to the bar behind it, and only then becomes the click
    const auto pen = [&](QWidget *at) {
        static const QPointingDevice stylus(QS("pen"), 77, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                            QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
        const QPointF p = QRectF(at->rect()).center();
        QTabletEvent down(QEvent::TabletPress, &stylus, p, at->mapToGlobal(p), 0.5, 0, 0, 0, 0, 0, Qt::NoModifier, Qt::LeftButton, Qt::LeftButton);
        QCoreApplication::sendEvent(at, &down);
        // (the mouse's events that Qt makes of it name the pen)
        QMouseEvent press(QEvent::MouseButtonPress, p, at->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier, &stylus);
        QMouseEvent release(QEvent::MouseButtonRelease, p, at->mapToGlobal(p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier, &stylus);
        const QPointer<QWidget> there(at);
        QCoreApplication::sendEvent(at, &press);
        if (there)
            QCoreApplication::sendEvent(at, &release);
        settle();
    };
    // the pointer goes away from the button and is on neither of them any more
    const auto away = [&] {
        QCursor::setPos(e->viewport()->mapToGlobal(e->viewport()->rect().bottomLeft() - QPoint(-5, 5)));
        settle();
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(text, &leave);
        settle(800);
    };
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    away();
    check(!text->popup()->isVisible(), QS("A mouse that goes away from the button closes the colors after a moment"));
    pen(text);
    check(text->popup()->isVisible(), QS("A tap with a pen opens the colors"));
    away();
    check(text->popup()->isVisible(), QS("... and they stay open when the pen lifts beside the button"));
    pen(text);
    check(!text->popup()->isVisible(), QS("... a second one closes them"));
    pen(text);
    put(e, QS("stone"));
    check(text->popup()->isVisible(), QS("(open once more)"));
    pen(text->popup()->swatches().at(1));
    check(!text->popup()->isVisible() && fg(QS("stone")) == blue, QS("... and a tap on a color applies it"), fg(QS("stone")).name());
    QTest::mouseClick(text, Qt::LeftButton);
    settle();
    pen(e->viewport());
    check(!text->popup()->isVisible(), QS("... and a tap with the pen into the text closes them"));

    // ---- a dark paper: the ordinary color is the light one that is seen
    as.theme = QS("dark");
    theme::apply();
    settle(300);
    cursorIn(e, QS("plain"));
    w.updateFormatBar();
    check(text->shownColor() == e->palette().color(QPalette::Text) && high->shown() == Shown::Nothing, QS("With a dark theme the button shows the ordinary color that is seen there"),
          state(text) + QLatin1Char(' ') + e->palette().color(QPalette::Text).name() + QLatin1Char(' ') + e->palette().color(QPalette::Base).name());
    const auto strongest = [](const ColorPickButton *b) { // the lightest pixel of the symbol
        const QImage i = b->icon().pixmap(32, 32).toImage();
        int most = 0;
        for (int y = 0; y < i.height() * 2 / 3; ++y)
            for (int x = 0; x < i.width(); ++x)
                if (i.pixelColor(x, y).alpha() > 200)
                    most = qMax(most, i.pixelColor(x, y).lightness());
        return most;
    };
    check(strongest(text) > 150 && strongest(high) > 150, QS("... and the symbols are light on the dark bar at once, not only after the next start"),
          QString::number(strongest(text)) + QLatin1Char(' ') + QString::number(strongest(high)));
    bar->grab().save(outDir + QS("/v0115b-05-dark-theme.png"));
    as.theme = QS("light");
    theme::apply();
    settle(200);

    // ---- the text of an object
    const QString mira = p->objects()->create(QS("characters"), QString(), QS("Mira"));
    if (QAction *si = w.findChild<QAction *>(QS("showInspector")); si && !si->isChecked())
        si->trigger();
    auto *insp = w.findChild<Inspector *>();
    insp->showTab(Inspector::Objects);
    settle(150);
    insp->objectsPanel()->showObject(mira);
    settle(200);
    auto *field = qobject_cast<ObjectTextEdit *>(insp->objectsPanel()->form()->fieldWidget(QS("background")));
    check(field != nullptr, QS("(a text field of an object)"));
    if (field) {
        w.activateWindow();
        field->setFocus();
        QTest::keyClicks(field, QS("Born near the weir"));
        const auto select = [&](const QString &word) {
            field->setTextCursor(field->document()->find(word));
            settle();
        };
        select(QS("near"));
        field->applyTextColor(QColor(10, 120, 60));
        field->applyHighlight(QColor(255, 200, 200));
        select(QS("Born"));
        check(text->shownColor() == field->palette().color(QPalette::Text) && high->shown() == Shown::Nothing && text->isEnabled() && high->isEnabled(),
              QS("The text of an object: ordinary text"), state(text) + QLatin1Char(' ') + state(high));
        select(QS("near"));
        check(text->shownColor() == QColor(10, 120, 60) && high->shownColor() == QColor(255, 200, 200), QS("... the buttons follow the cursor there, too"),
              state(text) + QLatin1Char(' ') + state(high));
        field->selectAll();
        settle();
        check(text->shown() == Shown::Several && high->shown() == Shown::Several, QS("... several colors are neutral"), state(text) + QLatin1Char(' ') + state(high));
    }

    // ---- the notes of a mind map: the text color button shows and sets the color of the notes, a highlight they do not have
    {
        BinderItem *m = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Map"));
        MindMapDoc *doc = mindmaps::docFor(p, m->id);
        doc->change(QS("notes"), [doc] {
            for (int i = 0; i < 2; ++i) {
                mindmap::Note n;
                n.id = i + 1;
                n.text = QS("Note %1").arg(i + 1);
                n.pos = QPointF(40 + i * 220, 60);
                n.width = 160;
                if (i == 1)
                    n.look.textColor = QColor(200, 0, 100);
                doc->board.notes << n;
            }
        });
        MindMapWindow *win = MindMapWindow::open(doc, &w);
        win->show();
        win->activateWindow();
        (void)QTest::qWaitForWindowActive(win, 2000);
        win->view()->setFocus();
        settle(300);
        MindMapScene *scene = win->view()->boardScene();
        const auto notes = [&](const QList<int> &ids) {
            scene->selectIds(ids);
            settle();
            w.updateFormatBar();
        };
        notes({1});
        check(text->shown() == Shown::One && text->shownColor() == scene->textColor(doc->board.note(1)->look) && text->isEnabled() && !high->isEnabled(),
              QS("A note of a mind map without a color of its own: the color it is drawn in; no highlight there"), state(text));
        notes({2});
        check(text->shownColor() == QColor(200, 0, 100), QS("... a note with a color of its own"), state(text));
        notes({1, 2});
        check(text->shown() == Shown::Several, QS("... two notes with different colors: neutral"), state(text));
        notes({1});
        emit text->applyColor(QColor(0, 90, 160));
        settle();
        check(doc->board.note(1)->look.textColor == QColor(0, 90, 160) && text->shownColor() == QColor(0, 90, 160), QS("... and the button colors the note (it did nothing there)"), state(text));
        emit text->applyColor(QColor());
        settle();
        check(!doc->board.note(1)->look.textColor.isValid(), QS("... \"Automatic\" takes the color away again"));
        win->close();
        w.activateWindow();
        settle(200);
    }

    // ---- no text at all: a folder on the corkboard
    binder->tree()->setFocus();
    if (QAction *cork = w.findChild<QAction *>(QS("viewCork")))
        cork->trigger();
    binder->select({folder}, true);
    settle(300);
    w.updateFormatBar();
    check(!text->isEnabled() && !high->isEnabled() && text->shown() == Shown::Nothing && high->shown() == Shown::Nothing,
          QS("Where no text is open, the buttons show nothing and cannot be pressed"), state(text) + QLatin1Char(' ') + state(high) + (text->isEnabled() ? QS(" on") : QS(" off")));
    binder->select({a}, true);
    settle(300);
    check(text->isEnabled() && high->isEnabled(), QS("... and with a text they can again"));

    w.closeProject();
    delete wp;
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
