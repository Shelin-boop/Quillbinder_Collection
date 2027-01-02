// Android 0.92.0: what a tablet with an external keyboard and mouse needs from every window (see Mobile.h,
// installCare). Compiled into the Android program and into the preview tests on a desktop (QB_MOBILE_PREVIEW), never
// into the Linux or Windows program.
#include "android/Mobile.h"
#include "ui/ColorPickButton.h"
#include "ui/RevisionWindow.h"
#include "ui/WindowCare.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QBoxLayout>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDialog>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLayout>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPointingDevice>
#include <QProgressDialog>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolTip>
#include <QWheelEvent>
#include <QWindow>
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

#include <algorithm>

Q_LOGGING_CATEGORY(lcCare, "qb.tablet")

namespace qb {
namespace mobile {

namespace {

constexpr int kMouseReach = 9;     // a mouse pressed this close beside the line between two panes takes the line
constexpr int kSplitterWidth = 7;  // the line between two panes (Fusion: 3 px), with a grip in its middle
const char *kScrolled = "qbTabletScrolls";
const char *kClosable = "qbTabletClosable";

// Menus that scroll instead of wrapping into columns, and a wider line between panes with a visible grip (Qt for
// Android shows no mouse pointer shapes, so the line must be seen to be found).
class TabletStyle : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *ret) const override
    {
        if (hint == SH_Menu_Scrollable)
            return 1;
        return QProxyStyle::styleHint(hint, option, widget, ret);
    }

    int pixelMetric(PixelMetric m, const QStyleOption *option, const QWidget *widget) const override
    {
        if (m == PM_SplitterWidth)
            return qMax(kSplitterWidth, QProxyStyle::pixelMetric(m, option, widget));
        return QProxyStyle::pixelMetric(m, option, widget);
    }

    // Android 0.94.0: a menu of the menu bar that fits the screen but not the room below its title. Qt moves it up
    // over the bar without scrolling, and keepBelowBar() below puts it back under its title, as high as the room
    // there: its last entries were then out of reach (the View menu of 0.94.0 at 960 x 540, the preview test). Said
    // to be taller than the screen, it gets Qt's scrolling, and keepBelowBar() still puts it under its title.
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override
    {
        QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
        const auto *menu = type == CT_Menu ? qobject_cast<const QMenu *>(widget) : nullptr;
        const auto *bar = menu ? qobject_cast<const QMenuBar *>(menu->parentWidget()) : nullptr;
        if (!bar || !bar->isVisible())
            return s;
        const QRect at = bar->actionGeometry(menu->menuAction());
        const QRect area = windowcare::usableArea(bar);
        if (!at.isValid() || !area.isValid())
            return s;
        const int room = area.bottom() - bar->mapToGlobal(at.bottomLeft()).y();
        if (room >= 80 && s.height() > room && s.height() <= area.height())
            s.setHeight(area.height() + 1);
        return s;
    }

    void drawControl(ControlElement ce, const QStyleOption *option, QPainter *p, const QWidget *widget) const override
    {
        QProxyStyle::drawControl(ce, option, p, widget);
        if (ce != CE_Splitter || !option)
            return;
        // three dots across the middle of the line
        const QRect r = option->rect;
        const bool standing = option->state & State_Horizontal; // panes side by side: a standing line
        QColor dot = option->palette.color(QPalette::WindowText);
        dot.setAlpha(110);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(dot);
        const QPointF c = QRectF(r).center();
        for (int i = -1; i <= 1; ++i) {
            const QPointF at = standing ? QPointF(c.x(), c.y() + i * 7) : QPointF(c.x() + i * 7, c.y());
            p->drawEllipse(at, 1.6, 1.6);
        }
        p->restore();
    }
};

bool isMainWindow(const QWidget *w) { return w && w->inherits("qb::MainWindow"); }

// ---- the main window's panes upright: a pane's pages (text, corkboard, outliner ...; the inspector's parts) are
// stacked, and Qt gives the stack the least width of its widest page, also of the pages not shown. On a tablet only
// the page shown counts, so that an upright tablet (800 px and less) has room for the binder, the text and the
// inspector, and the line between the binder and the text can still be moved.
const char *kOwnPolicy = "qbTabletOwnPolicy";

void slimPages(QStackedWidget *stack)
{
    for (int i = 0; i < stack->count(); ++i) {
        QWidget *page = stack->widget(i);
        if (!page->property(kOwnPolicy).isValid())
            page->setProperty(kOwnPolicy, int(page->sizePolicy().horizontalPolicy()));
        QSizePolicy sp = page->sizePolicy();
        sp.setHorizontalPolicy(i == stack->currentIndex() ? QSizePolicy::Policy(page->property(kOwnPolicy).toInt())
                                                          : QSizePolicy::Ignored);
        page->setSizePolicy(sp);
    }
}

void slimStack(QStackedWidget *stack)
{
    if (!stack || stack->property(kOwnPolicy).toBool() || !isMainWindow(stack->window()))
        return;
    stack->setProperty(kOwnPolicy, true);
    QObject::connect(stack, &QStackedWidget::currentChanged, stack, [stack] { slimPages(stack); });
    QObject::connect(stack, &QStackedWidget::widgetAdded, stack, [stack] { slimPages(stack); });
    slimPages(stack);
}

// ---- a menu of the menu bar that does not fit below the bar: Qt moves it up, over the bar (the other titles are
// hidden then); it stays below its title instead, as high as the room there, and scrolls
void keepBelowBar(QMenu *menu)
{
    auto *bar = qobject_cast<QMenuBar *>(menu->parentWidget());
    if (!bar || !bar->isVisible())
        return;
    QAction *title = menu->menuAction();
    const QRect at = bar->actionGeometry(title);
    if (!at.isValid())
        return;
    const QPoint below = bar->mapToGlobal(at.bottomLeft() + QPoint(0, 1));
    const QRect area = windowcare::usableArea(bar);
    const QRect g = menu->geometry();
    if (g.top() >= below.y() - 1 && g.left() <= below.x() + 2)
        return;
    const int room = area.bottom() - below.y() + 1;
    if (room < 80)
        return;
    const int x = qBound(area.left(), below.x(), qMax(area.left(), area.right() - g.width() + 1));
    menu->setGeometry(x, below.y(), g.width(), qMin(g.height(), room));
    qCInfo(lcCare, "tablet: the menu %s below its title, %d px high", qPrintable(title->text()), menu->height());
}

// a window of the program's own, not one of Qt's ready-made ones (their layouts are their own business)
bool ownDialog(const QDialog *d)
{
    if (qobject_cast<const QMessageBox *>(d) || qobject_cast<const QFileDialog *>(d) || qobject_cast<const QColorDialog *>(d)
        || qobject_cast<const QFontDialog *>(d) || qobject_cast<const QInputDialog *>(d) || qobject_cast<const QProgressDialog *>(d))
        return false;
    const QByteArray cls = d->metaObject()->className();
    return cls == "QDialog" || cls.startsWith("qb::");
}

// (Android 0.109.2) A window that is no dialog (Quick Reference, a mind map, an add-on's window) and a small one that floats (Styles)
// have buttons that do something else, so only a row of buttons or one with the word Close counts there: they had none that closes
// them, and the Styles panel did not go with Android's Back either. What belongs to a window of its own (the help of a mind map, which
// is the board's child) is not asked.
bool hasClosingButton(const QWidget *w)
{
    const auto own = [w](const auto &all) {
        auto l = all;
        l.removeIf([w](const QWidget *x) { return x->window() != w; });
        return l;
    };
    if (!own(w->findChildren<QDialogButtonBox *>()).isEmpty())
        return true;
    const QList<QPushButton *> buttons = own(w->findChildren<QPushButton *>());
    if (w->windowType() != Qt::Tool && qobject_cast<const QDialog *>(w))
        return !buttons.isEmpty();
    const auto word = [](const QPushButton *b) { return b->text().remove(QLatin1Char('&')); };
    const QDialogButtonBox standard(QDialogButtonBox::Close);
    const QString close = word(standard.button(QDialogButtonBox::Close));
    return std::any_of(buttons.cbegin(), buttons.cend(), [&](const QPushButton *b) { return word(b) == close; });
}

// the windows this file looks after, the main window aside (a toolbar or a pane that floats is none)
bool isOurs(const QWidget *w)
{
    const Qt::WindowType t = w->windowType();
    return t == Qt::Dialog || t == Qt::Window || t == Qt::Sheet || (t == Qt::Tool && qobject_cast<const QDialog *>(w));
}

// the layout (inside `in`) that holds `w` directly
QLayout *holderOf(QLayout *in, QWidget *w)
{
    if (!in)
        return nullptr;
    for (int i = 0; i < in->count(); ++i) {
        QLayoutItem *it = in->itemAt(i);
        if (it->widget() == w)
            return in;
        if (QLayout *sub = it->layout())
            if (QLayout *found = holderOf(sub, w))
                return found;
    }
    return nullptr;
}

// A Close row for a window that has no button at all (on a computer its title bar closes it; Android has none).
void addClosing(QWidget *w)
{
    if (w->property(kClosable).toBool())
        return;
    w->setProperty(kClosable, true);
    if (auto *d = qobject_cast<QDialog *>(w)) {
        windowcare::addCloseButton(d);
        if (d->findChild<QDialogButtonBox *>(QStringLiteral("windowClose")))
            qCInfo(lcCare, "tablet: a Close row for %s", qPrintable(w->objectName()));
        return;
    }
    const auto closeBox = [w](QWidget *in) {
        auto *box = new QDialogButtonBox(QDialogButtonBox::Close, in);
        box->setObjectName(QStringLiteral("windowClose"));
        QObject::connect(box, &QDialogButtonBox::rejected, w, &QWidget::close);
        qCInfo(lcCare, "tablet: a Close row for %s", qPrintable(w->objectName()));
        return box;
    };
    if (auto *rows = qobject_cast<QBoxLayout *>(w->layout()); rows && rows->direction() == QBoxLayout::TopToBottom && !qobject_cast<QMainWindow *>(w)) {
        QDialogButtonBox *box = closeBox(w);
        box->setContentsMargins(8, 4, 8, 8);
        rows->addWidget(box);
        return;
    }
    if (auto *mw = qobject_cast<QMainWindow *>(w)) {
        auto *bar = new QToolBar(mw);
        bar->setObjectName(QStringLiteral("windowCloseBar"));
        bar->setMovable(false);
        bar->setFloatable(false);
        auto *spacer = new QWidget(bar);
        spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        bar->addWidget(spacer);
        bar->addWidget(closeBox(bar));
        mw->addToolBar(Qt::BottomToolBarArea, bar);
    }
}

// A dialog that cannot be made as small as the screen: its contents go into a part that scrolls, its button rows
// stay below it, in view.
bool scrollContents(QDialog *d)
{
    if (d->property(kScrolled).toBool() || !d->layout() || !ownDialog(d))
        return false;
    QLayout *old = d->layout();
    QList<QDialogButtonBox *> rows;
    for (QDialogButtonBox *b : d->findChildren<QDialogButtonBox *>())
        if (b->parentWidget() == d && holderOf(old, b))
            rows << b;
    for (QDialogButtonBox *b : rows)
        holderOf(old, b)->removeWidget(b);
    auto *inner = new QWidget;
    inner->setObjectName(QStringLiteral("tabletScrolledPart"));
    inner->setLayout(old); // (takes the layout and its widgets away from the dialog)
    auto *scroll = new QScrollArea(d);
    scroll->setObjectName(QStringLiteral("tabletScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(inner);
    auto *outer = new QVBoxLayout(d);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(scroll, 1);
    for (QDialogButtonBox *b : rows) {
        b->setContentsMargins(8, 4, 8, 8);
        outer->addWidget(b);
    }
    d->setProperty(kScrolled, true);
    // the least size the old layout gave the dialog goes with it: the new layout sets its own
    d->setMinimumSize(0, 0);
    outer->activate();
    qCInfo(lcCare, "tablet: %s scrolls (it needs %d x %d)", qPrintable(d->objectName()), inner->minimumSizeHint().width(),
           inner->minimumSizeHint().height());
    return true;
}

// whether the window can be as small as `area`
bool fitsAt(QWidget *w, const QRect &area)
{
    const QSize least = w->minimumSizeHint().expandedTo(w->minimumSize());
    return least.width() + 16 <= area.width() && least.height() + 34 <= area.height();
}

// (Android 0.109.2) a window that fills the screen (focus mode) keeps all of it, and with the on-screen keyboard open what is
// above the keyboard. It was fitted as every other window, with room for a title bar: the main window's menu bar showed over
// focus mode and answered no tap (reported on 2026-12-22 from a tablet). Asked of the QWindow, because a QWidget that is given
// a size is no longer in full screen.
void fillScreen(QWidget *w)
{
    const QScreen *s = w->screen();
    QWindow *window = w->windowHandle();
    if (!s || !window)
        return;
    QRect all = s->geometry();
    const QRect usable = s->availableGeometry();
    if (QGuiApplication::inputMethod()->isVisible() && usable.isValid() && usable.bottom() < all.bottom())
        all.setBottom(usable.bottom());
    if (all.isValid() && window->geometry() != all)
        window->setGeometry(all);
}

// (Android 0.109.2) the main window fills the screen, whatever asked for another size. Qt for Android gives a maximized window's
// view the screen's size, but not the window itself: one that had grown beyond the screen (its parts asked for more room for a
// moment while the tablet was turned) was drawn from the bottom up and lost its top: no menu bar, the toolbars cut off, until the
// tablet was turned back or the program started again (reported on 2026-12-22). One that is not maximized any more (a saved
// layout with a window's size) stayed as it was when the tablet was turned.
void fillMain(QWidget *w)
{
    QWindow *window = w->windowHandle();
    const QScreen *s = w->screen();
    if (!window || !s || !w->isVisible() || w->isMinimized())
        return;
    const bool full = w->isFullScreen();
    const bool filling = full || w->isMaximized();
    if (!filling)
        w->setWindowState(w->windowState() | Qt::WindowMaximized);
    const QRect all = full ? s->geometry() : s->availableGeometry();
    const QRect now = window->geometry();
    // (a pixel more or less comes from rounding on screens with, say, 1.75 pixels a unit)
    if (all.isValid() && (!filling || now.width() > all.width() + 1 || now.height() > all.height() + 1)) {
        qCInfo(lcCare, "windows: the main window was %d x %d on a screen with room for %d x %d", now.width(), now.height(), all.width(), all.height());
        window->setGeometry(all);
    }
}

// (Android 0.109.2) Qt for Android opens each window that is no dialog maximized (Objects, a mind map, a Quick Reference window), and
// the view of a maximized window always fills the screen. Made a little smaller, as a window with a frame is, it was drawn in one
// place and took its taps in another, some 5 mm beside: no button answered a finger. It keeps the whole screen instead (true); one
// that the program gave a size of its own (the mind map's help) is no longer maximized for Android either (false).
bool keepsFilling(QWidget *w, const QRect &area)
{
    QWindow *window = w->windowHandle();
    if (!window || !(window->windowStates() & Qt::WindowMaximized))
        return false;
    if (!w->isMaximized()) {
        window->setWindowStates(window->windowStates() & ~Qt::WindowMaximized);
        return false;
    }
    if (window->geometry() != area)
        window->setGeometry(area);
    return true;
}

QString nameOf(const QWidget *w)
{
    if (!w)
        return QStringLiteral("none");
    return w->objectName().isEmpty() ? QString::fromLatin1(w->metaObject()->className()) : w->objectName();
}

// (Android 0.115.0) Qt gives a new window two thirds of the screen's width at the most, but has reckoned its height for the width that the window asked for
// (QWidget::adjustSize). On a tablet held upright a text that wraps then needed a line more than there was room for, and lines were cut in half (the question about
// other locks of a server). Also when the tablet is turned and the window gets narrower.
void roomForTexts(QDialog *d, const QRect &area)
{
    const QLayout *l = d->layout();
    const int need = l && l->hasHeightForWidth() ? l->totalMinimumHeightForWidth(d->width()) : 0;
    if (d->height() >= need)
        return;
    qCInfo(lcCare, "windows: %s, %d wide, needs %d for its texts and had %d", qPrintable(nameOf(d)), d->width(), need, d->height());
    d->resize(d->width(), need);
    windowcare::fitInto(d, area);
}

void care(QWidget *w)
{
    if (!w || !w->isWindow() || isMainWindow(w) || !isOurs(w))
        return;
    if (w->isFullScreen()) {
        fillScreen(w);
        return;
    }
    auto *d = qobject_cast<QDialog *>(w);
    if (!d || ownDialog(d))
        if (!hasClosingButton(w))
            addClosing(w);
    const QRect area = windowcare::usableArea(w);
    if (!area.isValid())
        return;
    if (d && !fitsAt(d, area))
        scrollContents(d);
    if (keepsFilling(w, area))
        return;
    windowcare::fitInto(w, area);
    if (d)
        roomForTexts(d, area);
}

// ---- to-do item 62 (Android 0.94.0): a new window stood at the top left of the screen with a keyboard attached
// (Android places no window; run 45563156002, the "Backup saved" box) and did not get the keys: Enter and Esc went to
// the main window (known since 0.92.0). The first time a window is shown it is put in the middle of the usable area,
// and once it is on the screen it is made the active window, which is the one Qt sends the keys to.
const char *kPlaced = "qbTabletPlaced";

void bringForward(QWidget *w)
{
    QPointer<QWidget> p(w);
    QTimer::singleShot(0, w, [p] {
        if (!p || !p->isVisible() || isMainWindow(p))
            return;
        const QRect area = windowcare::usableArea(p);
        if (p->isFullScreen()) {
            fillScreen(p);
        } else if (area.isValid() && keepsFilling(p, area)) {
            p->setProperty(kPlaced, true);
        } else if (!p->property(kPlaced).toBool() && area.isValid()) {
            p->setProperty(kPlaced, true);
            if (auto *d = qobject_cast<QDialog *>(p.data())) // (a Close row that care() gave it is there only now)
                roomForTexts(d, area);
            const QRect frame = p->frameGeometry();
            QRect wanted = frame;
            wanted.moveCenter(area.center());
            p->move(p->pos() + (wanted.topLeft() - frame.topLeft()));
            windowcare::fitInto(p, area);
        }
        p->raise();
        p->activateWindow();
        qCInfo(lcCare, "windows: %s shown at %d,%d (%d x %d); the active window: %s", qPrintable(nameOf(p)), p->x(), p->y(),
               p->width(), p->height(), qPrintable(nameOf(QApplication::activeWindow())));
    });
}

// A window that floats beside the text (Styles, Find by Formatting) stays in front of the window it belongs to, as on a
// computer. Qt for Android knows no such order: whenever the program gives the text the keys back (after every style, every
// find), it puts the whole main window in front, and the floating window was behind it, unseen, after its first button.
void floatersInFront()
{
    if (QApplication::activePopupWidget())
        return;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        const QWidget *owner = w->parentWidget() ? w->parentWidget()->window() : nullptr;
        if (!owner || w->windowType() != Qt::Tool || !w->isVisible() || !owner->windowHandle())
            continue;
        if (QGuiApplication::topLevelAt(w->geometry().center()) != owner->windowHandle())
            continue; // (it is in front, or another window, a dialog say, has a right to be before it)
        qCInfo(lcCare, "windows: %s stays in front of %s", qPrintable(nameOf(w)), qPrintable(nameOf(owner)));
        w->raise(); // (which gives it no keys: they stay where they are)
    }
}

class Filter : public QObject
{
public:
    explicit Filter(QObject *parent) : QObject(parent) {}

    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::KeyRelease:
            followKeyboard(); // (before Qt's text widgets ask for the on-screen keyboard: item 34)
            [[fallthrough]];
        case QEvent::KeyPress:
            return key(o, static_cast<QKeyEvent *>(e));
        case QEvent::InputMethod:
            return keyboardWord(o, static_cast<QInputMethodEvent *>(e));
        case QEvent::MouseButtonRelease:
            followKeyboard();
            floatersSoon();
            [[fallthrough]];
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
            if (auto *box = qobject_cast<QComboBox *>(o))
                atChosen(box);
            [[fallthrough]];
        case QEvent::MouseMove:
            if (o->isWidgetType())
                return mouse(static_cast<QWidget *>(o), static_cast<QMouseEvent *>(e));
            break;
        case QEvent::Move: // (a list that is open already is put below its line again with each letter)
            if (o->isWidgetType() && static_cast<QWidget *>(o)->windowType() == Qt::Popup && static_cast<QWidget *>(o)->isVisible())
                suggestionList(static_cast<QWidget *>(o));
            break;
        case QEvent::Resize:
        case QEvent::WindowStateChange:
            if (o->isWidgetType() && static_cast<QWidget *>(o)->isWindow() && isMainWindow(static_cast<QWidget *>(o)))
                fillSoon(static_cast<QWidget *>(o));
            else if (o->isWidgetType() && static_cast<QWidget *>(o)->windowType() == Qt::Popup && static_cast<QWidget *>(o)->isVisible())
                suggestionList(static_cast<QWidget *>(o));
            break;
        case QEvent::Show:
            if (o->isWidgetType() && o->property("qbSecret").toBool())
                keepOutOfPictures(static_cast<QWidget *>(o));
            if (auto *stack = qobject_cast<QStackedWidget *>(o))
                slimStack(stack);
            if (o->isWidgetType())
                addedEnd(static_cast<QWidget *>(o));
            if (auto *menu = qobject_cast<QMenu *>(o)) {
                keepBelowBar(menu);
                // (Android 0.95.0, to-do item 107) the start check waits for this line before it sends keys to the menu,
                // and chooses a row by the name the second line gives (a key can be lost; a count of keys is not enough)
                if (qobject_cast<QMenuBar *>(menu->parentWidget())) {
                    qCInfo(lcCare, "tablet: menu open: %s", qPrintable(menu->menuAction()->text()));
                    if (!menu->property("qbRowsLogged").toBool()) {
                        menu->setProperty("qbRowsLogged", true);
                        QObject::connect(menu, &QMenu::hovered, menu, [](QAction *row) {
                            qCInfo(lcCare, "tablet: menu row: %s", qPrintable(row->text()));
                        });
                    }
                }
            }
            if (o->isWidgetType() && static_cast<QWidget *>(o)->isWindow()) {
                auto *w = static_cast<QWidget *>(o);
                suggestionList(w);
                care(w);
                if (!isMainWindow(w) && !w->inherits("QTipLabel")) // (a help text is hidden by a tap: PenActivity.java)
                    seeThatItShows(w);
                if (!isMainWindow(w) && isOurs(w)) {
                    noteShown(w);
                    if (w->windowType() != Qt::Tool) // (it stands beside the text and leaves the keys to it)
                        bringForward(w);
                }
            }
            break;
        default: break;
        }
        return false;
    }

    // (once the program has done what the click or the key was for)
    void floatersSoon()
    {
        if (m_floatersQueued)
            return;
        m_floatersQueued = true;
        QTimer::singleShot(0, this, [this] {
            m_floatersQueued = false;
            floatersInFront();
        });
    }

    // the usable area changed (the on-screen keyboard came or went, the tablet was turned)
    void areaChanged()
    {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isVisible())
                care(w);
    }

private:
    // (once the program has settled: a turn brings several sizes in a row)
    void fillSoon(QWidget *w)
    {
        if (m_fillQueued)
            return;
        m_fillQueued = true;
        QPointer<QWidget> p(w);
        QTimer::singleShot(0, this, [this, p] {
            m_fillQueued = false;
            if (p)
                fillMain(p);
        });
    }

    // ---- the keys (Android 0.93.0: Qt 6.12.1 for Android sends mouse and wheel events with Ctrl, Shift, Alt and Meta;
    // Qt 6.12.0 sent them without, and the program kept the keys for the mouse until then)
    bool key(QObject *o, QKeyEvent *k)
    {
        const bool down = k->type() == QEvent::KeyPress;
        if (down && k->spontaneous())
            keyboardKey();
        // item 62: which window Enter and Esc reach (once per key: the filter sees the key again for each parent)
        if (down && !k->isAutoRepeat() && (k->key() == Qt::Key_Escape || k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter)
            && k->timestamp() != m_loggedKey) {
            m_loggedKey = k->timestamp();
            // (the filter sees the key first for the window's QWindow, then for the widget that has the focus)
            const QWidget *focus = QApplication::focusWidget();
            const QWidget *to = o && o->isWidgetType() ? static_cast<QWidget *>(o)->window() : (focus ? focus->window() : nullptr);
            qCInfo(lcCare, "windows: %s for %s (the active window: %s)", k->key() == Qt::Key_Escape ? "Esc" : "Enter",
                   qPrintable(nameOf(to)), qPrintable(nameOf(QApplication::activeWindow())));
        }
        if (k->key() == Qt::Key_Back) {
            if (down && !k->isAutoRepeat()) {
                m_backTaken = closeTop();
                return m_backTaken;
            }
            if (!down && m_backTaken) {
                if (!k->isAutoRepeat())
                    m_backTaken = false;
                return true;
            }
        }
        return false;
    }

    // The list of a choice opens at the line that is chosen (Android 0.109.2). Qt opens it at the line that was lit last: after a look at the
    // list of the fonts that ended without a choice, the next one began somewhere else, with the chosen font out of sight.
    static void atChosen(QComboBox *box)
    {
        const QModelIndex chosen = box->model()->index(box->currentIndex(), box->modelColumn(), box->rootModelIndex());
        if (chosen.isValid() && !box->view()->isVisible() && box->view()->currentIndex() != chosen)
            box->view()->setCurrentIndex(chosen);
    }

    // ---- Android's Back closes what is in front (a menu, a tip, a window) instead of putting the app away; with only
    // the main window left it does what Android does
    // the program's windows (not the main window) in the order they were shown
    static QList<QPointer<QWidget>> &shown()
    {
        static QList<QPointer<QWidget>> list;
        return list;
    }

public:
    static void noteShown(QWidget *w)
    {
        QList<QPointer<QWidget>> &l = shown();
        l.removeIf([w](const QPointer<QWidget> &p) { return !p || p == w || !p->isVisible(); });
        l << w;
    }

private:
    static bool closeTop()
    {
        if (QWidget *p = QApplication::activePopupWidget()) {
            p->close();
            return true;
        }
        // (Android 0.115.0) the colors of the format bar's buttons: a window like a help text, no popup for Qt. They go together with the help
        // text that a pen has brought up over them
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *colors = qobject_cast<ColorPickPopup *>(w); colors && colors->isVisible()) {
                qCInfo(lcCare, "tablet: Back closes %s", qPrintable(colors->objectName()));
                QToolTip::hideText();
                colors->hide();
                return true;
            }
        if (QToolTip::isVisible()) {
            QToolTip::hideText();
            return true;
        }
        QWidget *front = QApplication::activeModalWidget();
        if (!front) {
            QWidget *a = QApplication::activeWindow();
            if (a && a->isVisible() && !isMainWindow(a) && isOurs(a))
                front = a;
        }
        // a window in front of the main window that did not get the keyboard (a window that is not modal: Targets,
        // the manual): the one shown last
        for (int i = shown().size() - 1; !front && i >= 0; --i)
            if (QWidget *w = shown().at(i); w && w->isVisible())
                front = w;
        if (!front)
            return false;
        // (Android 0.116.0) first what is open beside a mark on the pages, then the window with the pages
        if (auto *r = qobject_cast<RevisionWindow *>(front); r && r->bubble()->isVisible()) {
            qCInfo(lcCare, "tablet: Back closes %s", qPrintable(r->bubble()->objectName()));
            r->bubble()->done();
            return true;
        }
        qCInfo(lcCare, "tablet: Back closes %s", qPrintable(front->objectName()));
        if (auto *d = qobject_cast<QDialog *>(front))
            d->reject();
        else
            front->close();
        return true;
    }

    // ---- a mouse pressed close beside the line between two panes takes the line along (the line is a few pixels
    // wide, and Qt for Android shows no pointer shape that says where it is)
    static bool realMouse(const QMouseEvent *m)
    {
        return m->source() == Qt::MouseEventNotSynthesized && m->pointingDevice()
               && m->pointingDevice()->type() == QInputDevice::DeviceType::Mouse;
    }

    // What a click works itself keeps it, also at its very edge: with the editor split, the upper third of the lower header's icon,
    // of its title and of its buttons lay within the line's reach, and a mouse that pressed there got the line and nothing else.
    static bool takesClicks(const QWidget *w)
    {
        return qobject_cast<const QAbstractButton *>(w) || qobject_cast<const QAbstractSlider *>(w) || qobject_cast<const QLineEdit *>(w)
               || qobject_cast<const QComboBox *>(w) || qobject_cast<const QAbstractSpinBox *>(w) || qobject_cast<const QTabBar *>(w)
               || (w && qobject_cast<const QHeaderView *>(w->parentWidget()));
    }

    static QSplitterHandle *lineNear(const QPoint &global, const QWidget *under)
    {
        const QWidget *top = under->window();
        QSplitterHandle *best = nullptr;
        int bestAway = kMouseReach + 1;
        for (QSplitterHandle *h : top->findChildren<QSplitterHandle *>()) {
            if (!h->isVisible() || !h->isEnabled() || h->window() != top)
                continue;
            const QRect r(h->mapToGlobal(QPoint(0, 0)), h->size());
            const bool standing = h->orientation() == Qt::Horizontal;
            const int along = standing ? global.y() : global.x();
            if (along < (standing ? r.top() : r.left()) || along > (standing ? r.bottom() : r.right()))
                continue;
            const int at = standing ? global.x() : global.y();
            const int from = standing ? r.left() : r.top(), to = standing ? r.right() : r.bottom();
            const int away = at < from ? from - at : (at > to ? at - to : 0);
            if (away < bestAway) {
                best = h;
                bestAway = away;
            }
        }
        return best;
    }

    void toLine(QEvent::Type type, const QMouseEvent *m, Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        const QPointer<QSplitterHandle> h = m_line;
        if (!h)
            return;
        const QPointF global = m->globalPosition();
        QMouseEvent event(type, h->mapFromGlobal(global), h->window()->mapFromGlobal(global), global, button, buttons,
                          m->modifiers(), m->pointingDevice());
        m_delivering = true;
        QApplication::sendEvent(h, &event);
        m_delivering = false;
    }

    bool mouse(QWidget *w, QMouseEvent *m)
    {
        if (m_delivering)
            return false;
        if (m_line) {
            if (m->type() == QEvent::MouseMove) {
                toLine(QEvent::MouseMove, m, Qt::NoButton, m->buttons());
                return true;
            }
            if (m->type() == QEvent::MouseButtonRelease && m->button() == Qt::LeftButton) {
                toLine(QEvent::MouseButtonRelease, m, Qt::LeftButton, m->buttons());
                m_line = nullptr;
                return true;
            }
            return true;
        }
        if (m->type() != QEvent::MouseButtonPress || m->button() != Qt::LeftButton || !realMouse(m)
            || qobject_cast<QSplitterHandle *>(w) || QApplication::activePopupWidget() || takesClicks(w))
            return false;
        QSplitterHandle *h = lineNear(m->globalPosition().toPoint(), w);
        if (!h)
            return false;
        m_line = h;
        toLine(QEvent::MouseButtonPress, m, Qt::LeftButton, m->buttons());
        return true;
    }

    bool m_fillQueued = false;
    bool m_floatersQueued = false;
    bool m_backTaken = false;
    quint64 m_loggedKey = 0;
    QPointer<QSplitterHandle> m_line;
    bool m_delivering = false;
};

std::function<KeyboardState()> &keyboardSource()
{
    static std::function<KeyboardState()> source;
    return source;
}

} // namespace

KeyboardState keyboardState(bool withSetting)
{
    Q_UNUSED(withSetting) // (Android only)
    if (keyboardSource())
        return keyboardSource()();
    KeyboardState k;
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return k;
    const QJniObject resources = context.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    const QJniObject config = resources.isValid()
                                  ? resources.callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;")
                                  : QJniObject();
    if (!config.isValid())
        return k;
    k.known = true;
    k.keyboard = config.getField<jint>("keyboard");
    k.hidden = config.getField<jint>("hardKeyboardHidden");
    // (a hidden setting: newer Androids may refuse it to an app; then it stays "not known")
    const QJniObject resolver = withSetting ? context.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;")
                                            : QJniObject();
    if (resolver.isValid()) {
        const QJniObject value = QJniObject::callStaticObjectMethod(
            "android/provider/Settings$Secure", "getString",
            "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;", resolver.object(),
            QJniObject::fromString(QStringLiteral("show_ime_with_hard_keyboard")).object<jstring>());
        QJniEnvironment env;
        env.checkAndClearExceptions(QJniEnvironment::OutputMode::Silent);
        if (value.isValid())
            k.showWithKeyboard = value.toString().trimmed() == QLatin1String("1") ? 1 : 0;
    }
    return k;
}

void setKeyboardStateSource(std::function<KeyboardState()> source) { keyboardSource() = std::move(source); }

void followKeyboard()
{
    if (!qApp)
        return;
    const KeyboardState k = keyboardState();
    if (!k.known)
        return; // (nothing to go by: Qt's own way stays)
    const bool ask = !k.physical();
    if (qApp->autoSipEnabled() == ask)
        return;
    qApp->setAutoSipEnabled(ask);
    qCInfo(lcCare).noquote() << QStringLiteral("keyboard: %1").arg(keyboardText(k));
}

QString keyboardText(const KeyboardState &k)
{
    if (!k.known)
        return QStringLiteral("not known");
    static const char *const kinds[] = {"undefined", "no keys", "qwerty", "twelve keys"};
    static const char *const hidden[] = {"undefined", "no", "yes"};
    const QString kind = k.keyboard >= 0 && k.keyboard <= 3 ? QString::fromLatin1(kinds[k.keyboard]) : QString::number(k.keyboard);
    const QString hid = k.hidden >= 0 && k.hidden <= 2 ? QString::fromLatin1(hidden[k.hidden]) : QString::number(k.hidden);
    const QString setting = k.showWithKeyboard < 0 ? QStringLiteral("not known")
                                                   : (k.showWithKeyboard ? QStringLiteral("on") : QStringLiteral("off"));
    return QStringLiteral("%1 (Android: keyboard %2, hardKeyboardHidden %3; Android's setting for the on-screen keyboard "
                          "while a physical keyboard is in use: %4)")
        .arg(k.physical() ? QStringLiteral("physical keyboard in use, the program does not ask for the on-screen keyboard")
                          : QStringLiteral("no physical keyboard in use"),
             kind, hid, setting);
}

void installCare()
{
    static bool done = false;
    if (done || !qApp)
        return;
    done = true;
    windowcare::setTabletMode(true);
    QStyle *base = QStyleFactory::create(QApplication::style() ? QApplication::style()->name() : QStringLiteral("Fusion"));
    if (base)
        QApplication::setStyle(new TabletStyle(base));
    auto *filter = new Filter(qApp);
    qApp->installEventFilter(filter);
    followKeyboardRoom();
    auto watch = [filter](QScreen *s) {
        QObject::connect(s, &QScreen::availableGeometryChanged, filter, [filter] {
            QTimer::singleShot(0, filter, [filter] { filter->areaChanged(); });
        });
    };
    for (QScreen *s : QGuiApplication::screens())
        watch(s);
    QObject::connect(qApp, &QGuiApplication::screenAdded, filter, watch);
    QObject::connect(qApp, &QGuiApplication::focusWindowChanged, filter, [filter] { filter->floatersSoon(); });
}

} // namespace mobile
} // namespace qb
