#include "android/Mobile.h"
#include "ui/MindMapOverview.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLineF>
#include <QLoggingCategory>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPointingDevice>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSplitter>
#include <QStyle>
#include <QTabletEvent>
#include <QTextCursor>
#include <QTextEdit>
#include <QThread>
#include <QTimer>
#include <QTouchEvent>
#include <QWheelEvent>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <vector>
#include <private/qdnd_p.h>
#include <private/qguiapplication_p.h>
#include <private/qmenu_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <qpa/qwindowsysteminterface_p.h>

// How a touch reaches the program (Qt 6.12, Widgets): Qt sends the touch to the window; no widget of the program takes
// touches, so Qt then makes a mouse event of the first finger (press, moves, release with the left button; the event
// names the touch screen as its device). Without this file a finger is a mouse: a drag over a text selects it and
// nothing scrolls.
//
// This filter stands before all widgets and looks at those mouse events of a finger only (a mouse, a touch pad and
// a pen stay as they are):
//  - A press inside something that scrolls waits. If the finger moves away at once, the view under it scrolls with
//    the finger and the widgets never hear of the press (no cursor set, nothing selected, no keyboard). If the finger
//    goes up where it came down, the widget gets the press and the release: a tap. If the finger rests for 300 ms,
//    the widget gets the press, and what follows is a mouse drag (it selects text, moves a card).
//  - Two fingers: the touches themselves are watched (the filter sees them on their way to the window); their
//    distance becomes Ctrl + wheel steps for the widget between them, which is what the program's zoom listens to.
//  - A press close to the line between two panes (a splitter's handle, a few pixels wide) waits as well: a finger
//    that then moves across the line takes the line along (the panes change their sizes); along the line, or with a
//    tap, the touch is for what is under the finger, as everywhere else.
//  - The right mouse button (a tablet has none): a finger that rests half a second without moving and then goes up
//    asks for the menu of what is under it, as a right click does (a document in the binder, a card, a toolbar).
//    Not in a text that can be typed in: there Android's own long press selects the word (with the handles), and
//    a tap on selected text opens the text's menu (the spelling's suggestions, the ways to paste, the styles). Where there is
//    no word to select (an empty page, a blank line), the finger that rested opens that menu itself (Android 0.109.2).
//    Buttons, sliders and the like keep their own press.
//  - Menus (Android 0.109.2): what a finger does in a menu is given to the menu under the finger, as a mouse that moved
//    there would do it. Qt gives a press to the menu it takes for the front one. On Android each touch of a window moves
//    that window to the front of Qt's list, so while the finger still rests on "Layout" in the View menu, View comes to
//    stand before the submenu that has just opened; the next tap, on an entry of the submenu, was then a press beside
//    View: all menus closed and nothing was done. A menu longer than the screen scrolls with the finger. A pen's press in a
//    menu goes the same way. (Qt's order itself is put right again after each such touch, for a mouse and for the pointer of a pen
//    that hovers.)
//  - A right click with a pen (its side button) or a mouse, and a pen on a color's field: the menu that opened as the button went
//    down stays open when it goes up a moment later.
//  - A choice (a box with a list): its list opens when the finger or the pen goes up again. Opened as it goes down, the list was
//    closed at once by a finger that rested for half a second.
//  - A pen's place (Android 0.109.2): Qt 6.12.1 for Android takes a window's own place away from the pen's place on the screen
//    instead of adding it (androidjniinput.cpp, tabletEvent: mapFromGlobalF where mapToGlobalF is meant), so that in every
//    window that does not begin at the screen's top left corner (a menu, a dialog) the program looked for the pen in the wrong
//    spot. PointerEvents puts it right before Qt itself looks at the event (and makes the pen's side button the right one).
// Android's own long press (a word selected, with the handles) does not come through here and works as before.

namespace qb {
namespace mobile {

namespace {

// one line per touch in the system's log (Android: logcat), to see what a finger's touch was taken for
Q_LOGGING_CATEGORY(lcFingers, "qb.fingers", QtInfoMsg)

constexpr int kHoldMs = 300;         // a finger that rests this long has pressed
constexpr int kSlop = 12;            // a finger that moved this far before that swipes (the window's pixels)
constexpr int kArrowMs = 350;        // a pen that rests this long on the arrow of a long list scrolls it
constexpr int kLineSlip = 8;         // a pen or a mouse that moved less than this on a line of a list is still on that line
constexpr double kFlingFrom = 250;   // px/s at the release: slower, and the view stops with the finger
constexpr double kFlingMost = 7000;  // px/s
constexpr double kFlingEnd = 40;     // px/s: the throw is over
constexpr double kFlingTime = 0.35;  // s in which the speed of a throw falls to about a third
constexpr double kZoomDouble = 7;    // steps of the zoom (10 % each) for fingers twice as far apart; half as far: as many back
constexpr int kDoubleTap = 30;       // px between the two taps of a double tap, at most
constexpr int kRestMs = 40;          // a finger that stood still this long before it went up throws nothing
constexpr int kDividerReach = 18;    // px on either side of the line between two panes where a finger still takes it
constexpr int kWordMs = 400;         // a finger that rests this long in a text that can be typed in is Android's own long press
constexpr int kNoWordMs = 200;       // Android's own long press has done its work this long after such a finger went up
constexpr int kMenuMs = 500;         // a finger that rested this long without moving asks for the menu when it goes up
constexpr int kNewMenu = 700;       // ms after a menu has come: its window may not have its place yet
constexpr int kShowing = 50;         // ms until it is asked again whether a window has been shown
constexpr int kPenLift = 14;         // a pen that has just tapped in a menu moves this far before it points at something else there
constexpr int kMenuMoves = 8;        // Qt's menus take no click before the mouse has moved more than six times in them
constexpr int kMenuAway = 700;       // ms that the pointer has to be away from a submenu and its entry before Qt's timer closes the submenu

bool fromFinger(const QMouseEvent *me)
{
    const QPointingDevice *d = me->pointingDevice();
    return d && d->type() == QInputDevice::DeviceType::TouchScreen;
}

bool fromPen(const QMouseEvent *me)
{
    const QPointingDevice *d = me->pointingDevice();
    return d && d->type() == QInputDevice::DeviceType::Stylus;
}

// The pen's place on the screen, put right as the event leaves Android's part of Qt for Qt's own (before Qt looks at it for the first
// time: what it does with a menu that is open, the mouse's press it makes of it and where it thinks the pointer is go by it).
// And its side button: Qt 6.12.1 for Android hands the number Android gives it on as the button of a mouse, which was right for the pens
// of old (2, the right button). Since Android 6 the button is a number of its own (32, a second one 64): the program heard of
// a button that no menu and no text knows, and the pen's side button did nothing at all.
// And the order of the open menus. Qt gives what comes from a mouse or a pen to the menu that stands last in its own list, and Android's
// word of which window has the keys changes that list: on a busy tablet the first menu stood last although its submenu was open before it.
// The press on the submenu's entry was then one beside the first menu, and both closed. The front one is put last before each press.
constexpr int kPenSideButtons = 0x20 | 0x40; // MotionEvent.BUTTON_STYLUS_PRIMARY, BUTTON_STYLUS_SECONDARY
// A submenu that has just opened under the resting pointer: its window fills the whole screen for Android until it is laid out, so a
// press at that very moment, on the entry it was opened from, was reckoned to be beside all menus, and everything closed (and a pen
// that was just being lifted seemed to have gone far away, and then pointed at the next entry).
// And the pen's way up, which can get lost: Qt throws it away when the window the pen went down in is gone or a dialog has come
// before it, and a touch that Android takes back never ends. Qt then took the next tap for a pen that was still down, and that one
// did nothing, too. The way up that Qt did not hear of is made up for, far beside everything, where it does nothing.
// And a press or a way there that is not through yet: whenever a window goes or comes, Qt for Android hands out all that waits, in the
// middle of what it is doing. The help text goes away at a press, so on a busy tablet the way up reached the program before the
// press: the button went down and stayed down. What comes in between waits here until the press has arrived.
// And a window that is closed while it is still being shown: Qt for Android 6.12.1 hands out what waits in the middle of showing a
// window, too, and goes on with that window afterwards. When a press that waited there closed it (the help text goes at every press),
// the window was gone, and the program ended on the spot. It is closed a moment later instead, when it is through.
// And what a hand or a key does in the middle of a window's coming (Android 0.110.0, A-X07). A submenu opens by a timer: a click or
// Escape that waited then closed the menus while the submenu was still being shown, and Qt went on with a submenu it no longer had: the
// program ended on the spot. All of it waits until the window is through; keys only while a menu comes (they are the menu's then), so
// that no letter of a text changes its place.
// And the keys of a window that floats beside the text (Styles, Find by Formatting): whenever a window comes or goes, a help text, too,
// Qt for Android gives the keys to the front one of its windows, and a floating one does not count for it: they went to the main window
// behind it. What was typed went into the text, and the Styles window, no longer in use, went back to the style at the cursor: the style
// that was chosen in it was not chosen any more. They stay where they are, unless the main window is put in front or is tapped.
// The menu that was opened last stands last in Qt's list; a menu that is closed keeps no keys.
void menusInOrder()
{
    if (QWidget *keys = QWidget::keyboardGrabber(); keys && keys->windowType() == Qt::Popup && !keys->isVisible())
        keys->releaseKeyboard();
    const QWindow *last = QGuiApplicationPrivate::activePopupWindow();
    if (!last)
        return;
    QMenu *front = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *m = qobject_cast<QMenu *>(w); m && m->isVisible() && m->windowHandle() == last)
            front = m;
    const QMenu *was = front;
    for (int depth = 0; front && depth < 20; ++depth) {
        QMenu *next = nullptr;
        for (const QAction *a : front->actions())
            if (QMenu *sub = a->menu(); sub && sub != front && sub->isVisible() && sub->windowType() == Qt::Popup)
                next = sub;
        if (!next)
            break;
        front = next;
    }
    if (front != was && front->windowHandle())
        QGuiApplicationPrivate::activatePopup(front->windowHandle());
}

class PointerEvents : public QWindowSystemEventHandler
{
public:
    bool sendEvent(QWindowSystemInterfacePrivate::WindowSystemEvent *event) override
    {
        using P = QWindowSystemInterfacePrivate;
        if (event->type == P::Close && closesTooSoon(static_cast<P::CloseEvent *>(event)->window)) {
            event->eventAccepted = false;
            return true;
        }
        if (event->type == P::FocusWindow)
            keysTo(static_cast<P::FocusWindowEvent *>(event));
        const QScopedValueRollback depth(m_depth, m_depth + 1);
        const int level = QThread::currentThread()->loopLevel();
        if (event->type == P::Key)
            return key(static_cast<P::KeyEvent *>(event), level);
        if (event->type != P::Tablet && event->type != P::Mouse && event->type != P::Touch)
            return QWindowSystemEventHandler::sendEvent(event);
        // (a menu or a dialog opened by the press has an event loop of its own: there everything goes on)
        if (level == m_busy || isComing(level)) {
            hold(event);
            return true;
        }
        waiting();
        menusInOrder();
        const bool through = pass(event, level);
        waiting();
        return through;
    }

    // A window is being shown; the program gets back to its events when that is through.
    void shows(QWindow *window)
    {
        m_shown.push_back({window, m_depth, QThread::currentThread()->loopLevel(), false});
        QMetaObject::invokeMethod(qApp, [this] { shown(); }, Qt::QueuedConnection);
    }

    // an event that came in the middle of showing this window is on its way
    bool isShowing(const QWindow *window) const
    {
        return std::any_of(m_shown.begin(), m_shown.end(), [&](const Shown &s) { return window && s.window == window && m_depth > s.depth; });
    }

    // the menu that came last, and when
    QPointer<QWindow> newest;
    QElapsedTimer since;

private:
    using Event = QWindowSystemInterfacePrivate::WindowSystemEvent;
    struct Shown
    {
        QPointer<QWindow> window;
        int depth; // so many events were on their way when it was shown: one more, and it came in the middle of that
        int level; // of the event loop it was shown in (a dialog that comes in the middle has a loop of its own, and gets everything)
        bool closes; // it is to be closed when that is through
    };

    // (an event loop that began in the middle of showing a window is no sign that this is through)
    void shown()
    {
        std::vector<QPointer<QWindow>> close;
        m_shown.erase(std::remove_if(m_shown.begin(), m_shown.end(), [&](const Shown &s) {
            const bool through = !s.window || m_depth <= s.depth;
            if (through && s.window && s.closes)
                close.push_back(s.window);
            return through;
        }), m_shown.end());
        if (!m_shown.empty())
            QTimer::singleShot(kShowing, qApp, [this] { shown(); });
        for (const QPointer<QWindow> &window : close)
            if (window)
                window->close();
        waiting();
    }

    // Is a window (a menu) in the middle of being shown, as this event comes?
    bool isComing(int level, bool menu = false) const
    {
        return std::any_of(m_shown.begin(), m_shown.end(), [&](const Shown &s) {
            return s.window && m_depth > s.depth && s.level == level && (!menu || isMenu(s.window));
        });
    }
    static bool isMenu(const QWindow *window)
    {
        const QWidgetList all = QApplication::topLevelWidgets();
        return std::any_of(all.begin(), all.end(), [&](const QWidget *w) { return w->windowHandle() == window && qobject_cast<const QMenu *>(w); });
    }

    // (Android's Back and its menu key are asked for an answer at once: they never wait)
    bool key(QWindowSystemInterfacePrivate::KeyEvent *event, int level)
    {
        const bool now = level != m_busy && !isComing(level);
        const bool others = std::any_of(m_waiting.begin(), m_waiting.end(), [](const auto &e) { return e->type == QWindowSystemInterfacePrivate::Key; });
        if (event->key != Qt::Key_Back && event->key != Qt::Key_Menu && !now && (others || isComing(level, true))) {
            hold(event);
            return true;
        }
        if (now && others)
            waiting();
        return QWindowSystemEventHandler::sendEvent(event);
    }

    bool closesTooSoon(QWindow *window)
    {
        const auto it = window ? std::find_if(m_shown.begin(), m_shown.end(), [&](const Shown &s) { return s.window == window && m_depth > s.depth; }) : m_shown.end();
        if (it == m_shown.end())
            return false;
        if (!it->closes)
            qCInfo(lcFingers, "fingers: %s is closed when it has been shown", qPrintable(window->objectName()));
        it->closes = true;
        return true;
    }

    // (what Qt for Android says itself has this reason; a tap on a window has another one. A window that the program puts in front is in front)
    void keysTo(QWindowSystemInterfacePrivate::FocusWindowEvent *event)
    {
        const QWindow *owner = m_floating ? m_floating->transientParent() : nullptr;
        if (owner && event->focused == owner && event->reason == Qt::ActiveWindowFocusReason && m_floating->isVisible()
            && QGuiApplication::topLevelAt(m_floating->geometry().center()) != owner)
            event->focused = m_floating;
        if (event->focused && event->focused->type() == Qt::Tool)
            m_floating = event->focused;
        else if (event->focused && event->focused == owner)
            m_floating = nullptr;
    }

    bool pass(Event *event, int level)
    {
        using P = QWindowSystemInterfacePrivate;
        if (event->type == P::Key)
            return QWindowSystemEventHandler::sendEvent(event);
        bool ends = false; // (what lets go starts things, long ones, too: nothing waits for that)
        if (event->type == P::Tablet) {
            auto *pen = static_cast<P::TabletEvent *>(event);
            ends = pen->buttons == Qt::NoButton;
            const QScopedValueRollback busy(m_busy, level);
            put(pen);
        } else if (event->type == P::Mouse) {
            auto *mouse = static_cast<P::MouseEvent *>(event);
            ends = mouse->buttonType == QEvent::MouseButtonRelease;
            meant(mouse->window, mouse->localPos, mouse->globalPos,
                  mouse->buttonType == QEvent::MouseButtonPress ? Way::Press : ends ? Way::Up : mouse->buttons ? Way::On : Way::Hover);
        } else {
            const QEvent::Type t = static_cast<P::TouchEvent *>(event)->touchType;
            ends = t == QEvent::TouchEnd || t == QEvent::TouchCancel;
        }
        const QScopedValueRollback busy(m_busy, ends ? m_busy : level);
        return QWindowSystemEventHandler::sendEvent(event);
    }

    void hold(const Event *event)
    {
        using P = QWindowSystemInterfacePrivate;
        if (event->type == P::Tablet)
            m_waiting.push_back(std::make_unique<P::TabletEvent>(*static_cast<const P::TabletEvent *>(event)));
        else if (event->type == P::Mouse)
            m_waiting.push_back(std::make_unique<P::MouseEvent>(*static_cast<const P::MouseEvent *>(event)));
        else if (event->type == P::Key)
            m_waiting.push_back(std::make_unique<P::KeyEvent>(*static_cast<const P::KeyEvent *>(event)));
        else
            m_waiting.push_back(std::make_unique<P::TouchEvent>(*static_cast<const P::TouchEvent *>(event)));
        // (the press may open a menu with an event loop of its own, in which nothing else happens)
        QMetaObject::invokeMethod(qApp, [this] { waiting(); }, Qt::QueuedConnection);
    }
    void waiting()
    {
        const int level = QThread::currentThread()->loopLevel();
        while (!m_waiting.empty() && level != m_busy && !isComing(level)) {
            const std::unique_ptr<Event> next = std::move(m_waiting.front());
            m_waiting.pop_front();
            pass(next.get(), level);
        }
    }

    // the pen's place, its side button, and the way up that Qt did not hear of
    void put(QWindowSystemInterfacePrivate::TabletEvent *pen)
    {
        if (pen->window)
            pen->global = pen->window->mapToGlobal(pen->local);
        const bool down = pen->buttons != Qt::NoButton;
        // (Android says when the pen came down: another time than the last one is another touch, also when nobody heard of its way up)
        const bool again = down && m_down && pen->timestamp != m_downSince && pen->timestamp == penCameDown();
        meant(pen->window, pen->local, pen->global, down ? (!m_down || again ? Way::Press : Way::On) : m_down ? Way::Up : Way::Hover);
        if (pen->buttons.toInt() & kPenSideButtons)
            pen->buttons = Qt::RightButton;
        if (down != m_down || again) {
            const bool heldForQt = down && heldFor(pen), waits = blocked(pen->window);
            const QString line = QStringLiteral("fingers: the pen goes %1 at %2,%3 in %4%5%6")
                                     .arg(down ? QStringLiteral("down") : QStringLiteral("up")).arg(qRound(pen->global.x())).arg(qRound(pen->global.y()))
                                     .arg(pen->window ? pen->window->objectName() : QStringLiteral("no window"),
                                          waits ? QStringLiteral(", which waits for a dialog") : QString(),
                                          heldForQt ? QStringLiteral(" (Qt did not hear of the last way up)") : QString());
            // (every stroke of a handwriting pen comes by here: only what is out of the ordinary goes into the log)
            if (heldForQt || waits || !pen->window)
                qCInfo(lcFingers).noquote() << line;
            else
                qCDebug(lcFingers).noquote() << line;
            if (heldForQt)
                up(pen);
            m_downSince = pen->timestamp;
        }
        m_down = down;
    }

    enum class Way { Hover, Press, On, Up };
    // The window that a press (or a pointer above it) is meant for, and its place there; the rest of a touch goes to the same one.
    void meant(QPointer<QWindow> &window, QPointF &local, QPointF &global, Way what)
    {
        const bool first = what == Way::Press || what == Way::Hover;
        if (first) {
            // (what is beside a menu is in another window; here the menu's window still began at the screen's corner. The same when the
            // pointer seems to have jumped far into a menu that came a moment ago, and has not moved at all if the corner is the
            // screen's; a menu close to the corner, as File, is left out: there a quick hand looks the same)
            const auto way = [](const QPointF &at) { return QLineF(at, QGuiApplicationPrivate::lastCursorPosition).length(); };
            const bool corner = window && window == newest && since.isValid()
                                && ((since.elapsed() < 3 * kNewMenu && !QRectF(QPointF(-2, -2), window->size() + QSize(4, 4)).contains(local))
                                    || (since.elapsed() < kNewMenu && way(local) < 4 && way(global) > 60));
            m_below = corner ? QGuiApplication::topLevelAt(local.toPoint()) : nullptr;
            if (m_below && what == Way::Press)
                qCInfo(lcFingers, "fingers: a press on a menu that has only just opened goes to %s", qPrintable(m_below->objectName()));
        }
        if (m_below) {
            // (the menu's window may have come to its own place in the meantime: the place nearer to the last one is the right one)
            if (first || QLineF(local, m_at).length() < QLineF(global, m_at).length())
                global = local;
            window = m_below;
            local = m_below->mapFromGlobal(global);
            m_at = global;
        }
        if (what == Way::Up || what == Way::Hover)
            m_below = nullptr;
    }

    static bool blocked(QWindow *w) { return w && QGuiApplicationPrivate::instance()->isWindowBlocked(w); }
    // what Qt believes of this pen
    static bool heldFor(const QWindowSystemInterfacePrivate::TabletEvent *pen)
    {
        const auto *device = static_cast<const QPointingDevice *>(pen->device);
        return device && QGuiApplicationPrivate::tabletDevicePoint(device->uniqueId().numericId()).state != Qt::NoButton;
    }
    void up(const QWindowSystemInterfacePrivate::TabletEvent *pen)
    {
        QWindow *front = !blocked(pen->window) ? pen->window.data() : QGuiApplication::modalWindow();
        if (!front)
            return;
        QWindowSystemInterfacePrivate::TabletEvent gone(front, pen->timestamp, QPointF(-20000, -20000), QPointF(-20000, -20000),
                                                        static_cast<const QPointingDevice *>(pen->device), Qt::NoButton, 0, 0, 0, 0, 0, 0, pen->modifiers);
        QWindowSystemEventHandler::sendEvent(&gone);
    }

    bool m_down = false;
    ulong m_downSince = 0;
    std::vector<Shown> m_shown;
    QPointer<QWindow> m_floating; // the floating window that has the keys, also while a menu or a dialog has them for a moment
    int m_depth = 0; // the events that are on their way to the program at this moment, one within the other
    int m_busy = -1; // the level of the event loop in which a press (or a way) is on its way to the program
    std::deque<std::unique_ptr<Event>> m_waiting;
    QPointer<QWindow> m_below; // the window a press was meant for, until it goes up, when that is another one than Android's
    QPointF m_at;
};

bool hasRange(const QScrollBar *bar) { return bar && bar->maximum() > bar->minimum(); }

// is w the area's viewport or something on it? (not its scroll bars, not its header)
bool holds(const QAbstractScrollArea *area, const QWidget *w)
{
    const QWidget *vp = area->viewport();
    return vp && (vp == w || vp->isAncestorOf(w));
}

// (Android 0.116.0) What takes the touches themselves, also those of two fingers: the finished pages of the revision pass, a note written by hand
bool takesTouches(const QWidget *w)
{
    for (const QWidget *x = w; x; x = x->isWindow() ? nullptr : x->parentWidget())
        if (qobject_cast<const RevisionPages *>(x) || qobject_cast<const InkNote *>(x))
            return true;
    return false;
}

// In a text, a list or a tree a swipe never does what a mouse drag does there (select, take a line along): when
// nothing scrolls the way the finger goes, it does nothing. A finger that rests first drags.
bool inText(const QWidget *w)
{
    for (const QWidget *x = w; x; x = x->parentWidget()) {
        if (qobject_cast<const QTextEdit *>(x) || qobject_cast<const QPlainTextEdit *>(x)
            || qobject_cast<const QAbstractItemView *>(x))
            return true;
        if (x->isWindow())
            break;
    }
    return false;
}

// how many pixels one step of a scroll bar is
double unitOf(QAbstractScrollArea *area, Qt::Orientation o)
{
    if (o == Qt::Vertical && qobject_cast<QPlainTextEdit *>(area))
        return qMax(1, QFontMetrics(area->font()).lineSpacing()); // (it scrolls by lines)
    if (auto *view = qobject_cast<QAbstractItemView *>(area)) {
        const bool perItem = (o == Qt::Vertical ? view->verticalScrollMode() : view->horizontalScrollMode())
                             == QAbstractItemView::ScrollPerItem;
        if (perItem)
            return o == Qt::Vertical ? qMax(16, view->sizeHintForRow(0)) : qMax(40, view->sizeHintForColumn(0));
    }
    return 1;
}

// A text that can be typed in (it, or the scroll area whose viewport was touched, takes the keyboard's input):
// a long press there is Android's own (the word selected, with its handles).
bool typedInto(const QWidget *w)
{
    // (a list or tree also takes the keyboard's input while its current line can be renamed: that is no text)
    for (int level = 0; w && level < 2; ++level, w = w->parentWidget()) {
        if (w->testAttribute(Qt::WA_InputMethodEnabled) && !qobject_cast<const QAbstractItemView *>(w))
            return true;
    }
    return false;
}

// May a finger that rested and went up open the menu of this widget? Not where a press means something of its own.
bool takesMenu(const QWidget *w)
{
    if (!w || typedInto(w))
        return false;
    for (const QWidget *x = w; x; x = x->parentWidget()) {
        if (qobject_cast<const QAbstractButton *>(x) || qobject_cast<const QComboBox *>(x)
            || qobject_cast<const QAbstractSlider *>(x) || qobject_cast<const QAbstractSpinBox *>(x)
            || qobject_cast<const QMenu *>(x) || qobject_cast<const QMenuBar *>(x)
            || qobject_cast<const QSplitterHandle *>(x))
            return false;
        if (x->isWindow() || qobject_cast<const QAbstractScrollArea *>(x))
            break;
    }
    return true;
}

// The open menu whose entry opened this one.
QMenu *openerOf(const QMenu *menu, const QWidgetList &windows)
{
    for (QWidget *x : windows)
        if (auto *m = qobject_cast<QMenu *>(x); m && m != menu && m->isVisible() && m->actions().contains(menu->menuAction()))
            return m;
    return nullptr;
}

// The box with a list to choose from that was touched. (One that can be typed in has a field for its text, which takes its own taps:
// what falls on the box itself is meant for its arrow.)
QComboBox *choiceOf(QWidget *w)
{
    auto *box = qobject_cast<QComboBox *>(w);
    return box && box->isEnabled() ? box : nullptr;
}

// The open menu at this place of the screen; where two lie over each other, the one that was opened from the other.
QMenu *menuAt(const QPoint &global)
{
    const QWidgetList windows = QApplication::topLevelWidgets();
    QMenu *best = nullptr;
    int bestDepth = -1;
    for (QWidget *x : windows) {
        auto *menu = qobject_cast<QMenu *>(x);
        if (!menu || !menu->isVisible() || menu->windowType() != Qt::Popup || !menu->geometry().contains(global))
            continue;
        int depth = 0;
        for (const QMenu *m = openerOf(menu, windows); m && depth < 20; m = openerOf(m, windows))
            ++depth;
        if (depth > bestDepth) {
            best = menu;
            bestDepth = depth;
        }
    }
    return best;
}

// Was this menu opened from the other one, or from one that was?
bool isBelow(const QMenu *menu, const QMenu *top)
{
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (int i = 0; menu && i < 20; ++i) {
        menu = openerOf(menu, windows);
        if (menu && menu == top)
            return true;
    }
    return false;
}

// Does a part of this menu lie beyond its edge? (then Qt shows an arrow there and scrolls)
bool moreAbove(const QMenu *menu)
{
    for (QAction *a : menu->actions())
        if (a->isVisible())
            return menu->actionGeometry(a).top() < 0;
    return false;
}

bool moreBelow(const QMenu *menu)
{
    const QList<QAction *> all = menu->actions();
    for (auto it = all.crbegin(); it != all.crend(); ++it)
        if ((*it)->isVisible())
            return menu->actionGeometry(*it).bottom() > menu->height();
    return false;
}

// Is p (in the viewport's coordinates) on the selected part of the text edit whose viewport was touched?
template <class Edit> bool onSelectionOf(const Edit *edit, const QWidget *viewport, const QPoint &p)
{
    if (!edit || edit->viewport() != viewport)
        return false;
    const QTextCursor selected = edit->textCursor();
    if (!selected.hasSelection())
        return false;
    const QTextCursor at = edit->cursorForPosition(p);
    if (at.position() < selected.selectionStart() || at.position() > selected.selectionEnd())
        return false;
    // (the nearest place in the text may be far from the finger: beside a short line, below the last one)
    return edit->cursorRect(at).adjusted(-24, -6, 24, 6).contains(p);
}

// a text's viewport, and nothing selected in that text
template <class Edit> bool nothingSelectedIn(const Edit *edit, const QWidget *viewport)
{
    return edit && edit->viewport() == viewport && !edit->textCursor().hasSelection();
}

class Fingers : public QObject
{
public:
    explicit Fingers(QObject *parent)
        : QObject(parent)
    {
        m_hold.setSingleShot(true);
        m_hold.setInterval(kHoldMs);
        // The finger rests: from here on it is a mouse. Not at once when the time is over: the program may have been
        // busy meanwhile, and moves of the finger may wait to be handled (timers come before input in Qt's loop;
        // on the emulated tablet a swipe was taken for a rest that way, run 12). One more turn of the loop handles
        // them first; a move that is a swipe by its own time then decides.
        m_holdCheck.setSingleShot(true);
        m_holdCheck.setInterval(20);
        connect(&m_hold, &QTimer::timeout, &m_holdCheck, qOverload<>(&QTimer::start));
        connect(&m_holdCheck, &QTimer::timeout, this, [this] {
            if (m_mode != Mode::Pending)
                return;
            // (beside a line between panes: the finger's first move says what the touch is for. On selected text: a slow tap is a tap;
            // pressed, the text would give its selection up)
            if (m_divider || onSelection()) {
                m_rested = true;
                return;
            }
            m_mode = Mode::Pass;
            qCInfo(lcFingers, "fingers: rested %lld ms, pressed", static_cast<long long>(m_clock.elapsed() - m_pressWall));
            deliverPress();
        });
        connect(qApp, &QGuiApplication::focusWindowChanged, this, [](const QWindow *now) {
            if (now && now->type() == Qt::Popup) // (Qt puts the menu that a touch falls on last, before the one opened from it)
                menusInOrder();
        });
        QWindowSystemInterfacePrivate::installWindowSystemEventHandler(&m_pointer);
        m_fling.setInterval(16);
        connect(&m_fling, &QTimer::timeout, this, [this] { flingStep(); });
        m_clock.start();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            if (o->isWindowType())
                watchTouch(static_cast<QTouchEvent *>(e));
            return false;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease: {
            auto *me = static_cast<QMouseEvent *>(e);
            if (!o->isWidgetType() || isOwn(me))
                return false;
            if (me->buttons() && e->type() != QEvent::MouseMove && e->type() != QEvent::MouseButtonRelease)
                m_dragBefore = dragNow(); // (a new press: the hand has left that drag, whatever has become of it)
            if (e->type() == QEvent::MouseMove && isDragging())
                return true;
            if (e->type() != QEvent::MouseMove && me->buttons() && !fromFinger(me))
                m_pen = fromPen(me);
            if (e->type() == QEvent::MouseMove && qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                if (inPlace(me->globalPosition().toPoint()))
                    m_away.invalidate();
                else if (!m_away.isValid())
                    m_away.start();
            }
            if (stillAsking(static_cast<QWidget *>(o), me) || justLifted(me) || passesOver(me) || slipsOnLine(static_cast<QWidget *>(o), me)
                || overCutLine(static_cast<QWidget *>(o), me) || whileListComes(me))
                return true;
            if (fromPen(me) && (m_mode == Mode::Idle || m_mode == Mode::Menu)) {
                const bool press = e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick;
                m_mods = me->modifiers();
                return inMenus(static_cast<QWidget *>(o), me, press) || penOnChoice(static_cast<QWidget *>(o), me, press);
            }
            if (fromFinger(me) && mouse(static_cast<QWidget *>(o), me))
                return true;
            return e->type() == QEvent::MouseButtonRelease && isDragging() && keptForLater(static_cast<QWidget *>(o), me);
        }
        case QEvent::DragMove:
        case QEvent::Drop:
            if (o->isWindowType())
                m_dragAt = static_cast<QWindow *>(o)->mapToGlobal(static_cast<QDropEvent *>(e)->position());
            return false;
        case QEvent::Enter:
            if (o->inherits("QComboBoxPrivateScroller"))
                m_onArrow.start();
            return false;
        case QEvent::Timer:
            // (the arrow above or below a long list of a choice scrolls it while the pointer is on it, from a tenth of a second on. A pen that
            // passed it on its way down to the first line moved the list on just before its tap and took the line above, A-P02: it rests there first)
            if (m_pen && o->inherits("QComboBoxPrivateScroller"))
                return m_onArrow.isValid() && m_onArrow.elapsed() < kArrowMs;
            // (a menu whose submenu the pointer has left closes it after a second. It hears of the pointer being in a menu of that
            // submenu only when a mouse comes in from one to the other, not when a pen or a finger comes down there: the menus
            // from the second one on went away under the hand. And a pen that only passes over the first menu at the end of that second closed
            // the others just before its tap. Nor does a pen beside all menus close anything, it only comes from there or is taken away)
            if (auto *menu = qobject_cast<QMenu *>(o); menu && menu->isVisible()) {
                auto &sloppy = QMenuPrivate::get(menu)->sloppyState;
                if (!sloppy.isTimerId(static_cast<QTimerEvent *>(e)->timerId()))
                    return false;
                const QPoint at = QGuiApplicationPrivate::lastCursorPosition.toPoint();
                const QMenu *here = menuAt(at);
                if (isBelow(here, menu) || passesAt(at) || (m_pen && !here)) {
                    sloppy.stopTimer();
                    return true;
                }
                // (Android 0.113.0, A-P24 and A-P01 of 2026-12-30, A-X07 before) Qt's second runs from the tap that opened the submenu, and on and on
                // while the pointer rests on its entry. Where it ended just as the pointer was on its way over the next entry, the submenu closed, or that
                // entry's came in its place, and the tap chose from the wrong one. It has to end with the pointer away for a while
                if (!inPlace(at) && (!m_away.isValid() || m_away.elapsed() < kMenuAway)) {
                    if (!m_away.isValid())
                        m_away.start();
                    sloppy.startTimer();
                    return true;
                }
            }
            return false;
        case QEvent::Show:
            if (o->isWindowType()) {
                m_pointer.shows(static_cast<QWindow *>(o));
                return false;
            }
            // The small help text that comes while a pen or a mouse rests over a button is a window of its own for Android, close
            // beside the pointer: a tap that came down on it went to the text and did nothing (on a computer it goes through).
            // PenActivity.java takes it away before a tap looks for what lies below.
            if (o->inherits("QTipLabel"))
                helpTextShows(static_cast<QWidget *>(o));
            if (o->isWidgetType() && static_cast<QWidget *>(o)->windowType() == Qt::Popup) {
                m_pointer.newest = static_cast<QWidget *>(o)->windowHandle();
                m_pointer.since.start();
                m_away.invalidate();
            }
            // (Android 0.109.0, A-I01) Qt leaves selecting with the mouse off in the text edits of an Android program (so
            // that a finger scrolls rather than selects); here this filter takes the fingers, and a mouse drag selects, as on
            // a computer (before, a drag with a mouse in the text selected nothing)
            if (auto *te = qobject_cast<QTextEdit *>(o)) {
                const Qt::TextInteractionFlags fl = te->textInteractionFlags();
                if ((fl & (Qt::TextEditable | Qt::TextSelectableByKeyboard)) && !(fl & Qt::TextSelectableByMouse))
                    te->setTextInteractionFlags(fl | Qt::TextSelectableByMouse);
            } else if (auto *pe = qobject_cast<QPlainTextEdit *>(o)) {
                const Qt::TextInteractionFlags fl = pe->textInteractionFlags();
                if ((fl & (Qt::TextEditable | Qt::TextSelectableByKeyboard)) && !(fl & Qt::TextSelectableByMouse))
                    pe->setTextInteractionFlags(fl | Qt::TextSelectableByMouse);
            }
            // lists and trees scroll by pixels (Qt's standard is a line at a time, which jumps under a finger)
            if (auto *view = qobject_cast<QAbstractItemView *>(o); view && !qobject_cast<QHeaderView *>(view)) {
                if (view->verticalScrollMode() != QAbstractItemView::ScrollPerPixel)
                    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
                if (view->horizontalScrollMode() != QAbstractItemView::ScrollPerPixel)
                    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
            }
            return false;
        default:
            return false;
        }
    }

private:
    enum class Mode {
        Idle,
        Pending, // the press waits: a swipe, a tap or a rest?
        Scroll,  // the view follows the finger
        Swallow, // a swipe over a text or list that cannot scroll that way: nothing
        Pass,    // as a mouse
        Divider, // the line between two panes follows the finger
        Pinch,   // two fingers
        Menu     // in a menu
    };
    struct Axis
    {
        QPointer<QScrollBar> bar;
        double unit = 1;  // pixels per step of the bar
        double value = 0; // where the bar stands, with the part of a step
        double speed = 0; // steps of pixels per second while thrown
    };

    // ---- something is dragged (0.116.0)
    // Since Qt 6.12 Android itself leads a drag: a moment after it began, it takes the finger or the pen away from the window. What came until then
    // went to the widgets: each move began a drag once more, and the release that Qt makes of a finger that was taken away was a tap for a text. Nothing was
    // chosen there any more, so a word that was dragged within the text stayed where it was and came a second time where it was dropped. On a computer no
    // widget hears any of it, and the release comes when the drag is over, where it ended. So here, too.
    static QPointer<QDrag> dragNow()
    {
        const QDragManager *m = QDragManager::self();
        return m ? m->object() : nullptr;
    }
    bool isDragging() const
    {
        const QPointer<QDrag> drag = dragNow();
        return drag && drag != m_dragBefore;
    }
    bool keptForLater(QWidget *w, const QMouseEvent *me)
    {
        m_dragAt = me->globalPosition();
        connect(dragNow(), &QObject::destroyed, this, [this, w = QPointer<QWidget>(w), was = std::shared_ptr<QMouseEvent>(me->clone())] {
            if (!w)
                return;
            QPointF at = m_dragAt;
            const bool text = qobject_cast<QTextEdit *>(w->parentWidget()) || qobject_cast<QPlainTextEdit *>(w->parentWidget());
            if (text && !w->rect().contains(w->mapFromGlobal(at).toPoint()))
                at = was->globalPosition(); // (it went elsewhere: the cursor stays where the words are)
            QMouseEvent up(QEvent::MouseButtonRelease, w->mapFromGlobal(at), w->window()->mapFromGlobal(at), at, was->button(), was->buttons(), was->modifiers(),
                           was->pointingDevice() ? was->pointingDevice() : QPointingDevice::primaryPointingDevice());
            up.setTimestamp(was->timestamp());
            give(w, &up);
        }, Qt::QueuedConnection);
        return true;
    }

    // ---- a pen on a choice: the press waits until the pen goes up, then both go to it
    bool penOnChoice(QWidget *w, QMouseEvent *me, bool press)
    {
        if (press) {
            m_penChoice = me->button() == Qt::LeftButton ? choiceOf(w) : nullptr;
            m_menuFrom = me->globalPosition();
            return m_penChoice;
        }
        if (!m_penChoice)
            return false;
        if (me->type() == QEvent::MouseButtonRelease) {
            const QPointer<QComboBox> box = m_penChoice;
            m_penChoice = nullptr;
            const QPointF way = me->globalPosition() - m_menuFrom;
            if (qMax(qAbs(way.x()), qAbs(way.y())) < kSlop) {
                sendMenu(box, QEvent::MouseButtonPress, m_menuFrom, Qt::LeftButton, Qt::LeftButton);
                sendMenu(box, QEvent::MouseButtonRelease, m_menuFrom, Qt::LeftButton, Qt::NoButton);
            }
        }
        return true;
    }

    // ---- one finger

    // a press here waits when a swipe could scroll something, or when it is in a text, a list or a tree (where a
    // swipe never selects or drags)
    bool waits(const QWidget *w) const
    {
        // (Android 0.93.0) the mind map's overview lies on the board's view: a finger on it is a mouse (a tap moves the
        // view there, a drag takes the rectangle of the part shown along, the grip changes its size), never a swipe of
        // the board under it (which went the other way)
        for (const QWidget *x = w; x && !x->isWindow(); x = x->parentWidget())
            if (qobject_cast<const MindMapOverview *>(x))
                return false;
        bool inside = false;
        for (const QWidget *x = w; x; x = x->parentWidget()) {
            if (auto *area = qobject_cast<const QAbstractScrollArea *>(x); area && holds(area, w)) {
                inside = true;
                if (hasRange(area->verticalScrollBar()) || hasRange(area->horizontalScrollBar()))
                    return true;
            }
            if (x->isWindow())
                break;
        }
        return inside && inText(w);
    }

    // when the touch happened (the event's own time; the program may get to it later)
    qint64 timeOf(const QMouseEvent *me) const { return me->timestamp() ? qint64(me->timestamp()) : m_clock.elapsed(); }

    void stopHold()
    {
        m_hold.stop();
        m_holdCheck.stop();
    }

    bool mouse(QWidget *w, QMouseEvent *me)
    {
        const QEvent::Type t = me->type();
        const bool press = t == QEvent::MouseButtonPress || t == QEvent::MouseButtonDblClick;
        if (m_mode == Mode::Pinch) {
            if (!press || m_down > 1)
                return true; // (two fingers: none of it is a click or a drag, also what Qt makes of the last finger)
            m_mode = Mode::Idle;
        }
        if (inMenus(w, me, press))
            return true;
        if (press) {
            stopHold();
            const bool thrown = stopFling();
            // The second tap of a double tap goes on as it is. Qt takes every press of a finger within 400 ms of
            // the one before for it, wherever it is (it compares the place with the new touch's own): only one
            // close to a tap that reached a widget is the second tap; after a swipe, or elsewhere, it is a first.
            const QPointF away = me->globalPosition() - m_clickAt;
            const bool second = t == QEvent::MouseButtonDblClick && m_clicked && qMax(qAbs(away.x()), qAbs(away.y())) <= kDoubleTap;
            m_mode = Mode::Pass;
            // (what takes no press, a picture or a card, leaves it to what it stands in: the same press once more, and still the one's menu)
            const QPointer<QWidget> first = m_downWidget && m_downAt == timeOf(me) && w->isAncestorOf(m_downWidget) ? m_downWidget : nullptr;
            const QPointF firstLocal = m_downLocal;
            m_downWidget = nullptr;
            if (second && !choiceOf(w))
                return false;
            m_clickAt = me->globalPosition();
            if (me->button() != Qt::LeftButton)
                return false;
            // (for the menu of a finger that rests and goes up)
            m_downWidget = first ? first.data() : w;
            m_downLocal = first ? firstLocal : me->position();
            m_downGlobal = me->globalPosition();
            m_downAt = timeOf(me);
            m_strayed = false;
            m_mods = me->modifiers();
            m_divider = dividerNear(me->globalPosition().toPoint(), w);
            m_rested = false;
            m_plain = !waits(w); // (it waits only because of the line beside it)
            m_choice = choiceOf(w);
            if (!m_divider && m_plain && !m_choice) {
                m_clicked = true;
                return false;
            }
            m_widget = w;
            m_local = me->position();
            m_scene = me->scenePosition();
            m_global = me->globalPosition();
            m_mods = me->modifiers();
            m_device = me->pointingDevice();
            m_stamp = me->timestamp();
            m_pressAt = timeOf(me);
            m_pressWall = m_clock.elapsed();
            m_noTap = thrown; // (a finger put on a moving view stops it and chooses nothing)
            m_mode = Mode::Pending;
            if (!m_choice)
                m_hold.start();
            return true;
        }
        if (t == QEvent::MouseMove) {
            if (!m_strayed) {
                const QPointF from = me->globalPosition() - m_downGlobal;
                m_strayed = qMax(qAbs(from.x()), qAbs(from.y())) >= kSlop;
            }
            switch (m_mode) {
            case Mode::Pending: {
                const QPointF d = me->globalPosition() - m_global;
                if (qMax(qAbs(d.x()), qAbs(d.y())) < kSlop)
                    return true;
                stopHold();
                if (m_divider && across(m_divider, d)) {
                    m_mode = Mode::Divider;
                    m_clicked = false;
                    m_dividerFrom = dividerPlace();
                    toDivider(QEvent::MouseButtonPress, m_global, Qt::LeftButton, Qt::LeftButton);
                    toDivider(QEvent::MouseMove, me->globalPosition(), Qt::NoButton, Qt::LeftButton);
                    return true;
                }
                if (m_choice) { // a swipe that began on a choice: the page under it scrolls, or nothing
                    m_mode = !m_plain && beginScroll(d, me->globalPosition(), timeOf(me)) ? Mode::Scroll : Mode::Swallow;
                    m_clicked = false;
                    return true;
                }
                if (m_plain) { // not across the line, and nothing here waits otherwise: as a mouse (a scroll bar, a button)
                    m_mode = Mode::Pass;
                    deliverPress();
                    return false;
                }
                if (m_rested || timeOf(me) - m_pressAt > kHoldMs) { // it rested first (the program only got to it now)
                    m_mode = Mode::Pass;
                    qCInfo(lcFingers, "fingers: rested %lld ms, then moved: a drag", static_cast<long long>(timeOf(me) - m_pressAt));
                    deliverPress();
                    return false;
                }
                if (beginScroll(d, me->globalPosition(), timeOf(me))) {
                    m_mode = Mode::Scroll;
                    m_clicked = false;
                    return true;
                }
                if (m_widget && inText(m_widget)) {
                    m_mode = Mode::Swallow;
                    m_clicked = false;
                    qCInfo(lcFingers, "fingers: a swipe over a text or list that does not scroll that way: nothing");
                    return true;
                }
                m_mode = Mode::Pass; // nothing scrolls that way: a mouse drag (a slider, a card)
                qCInfo(lcFingers, "fingers: nothing scrolls that way: a drag");
                deliverPress();
                return false;
            }
            case Mode::Scroll:
                scrollTo(me->globalPosition(), timeOf(me));
                return true;
            case Mode::Divider:
                toDivider(QEvent::MouseMove, me->globalPosition(), Qt::NoButton, Qt::LeftButton);
                return true;
            case Mode::Swallow:
                return true;
            case Mode::Pass:
                // (a fingertip rolls a little as it lifts: a button hit near its edge stays pressed)
                // (and on a line of a list it is no drag yet: slipsOnLine())
                return !m_strayed && (qobject_cast<QAbstractButton *>(m_downWidget.data()) || hasLines(m_downWidget));
            default:
                return false;
            }
        }
        // the release
        const Mode was = m_mode;
        m_mode = Mode::Idle;
        stopHold();
        // rested without moving, then up: the menu of what is under the finger (a right click)
        const bool rested = m_downWidget && !m_strayed && timeOf(me) - m_downAt >= kMenuMs;
        const bool held = rested && takesMenu(m_downWidget);
        const bool inPage = rested && !held && typedInto(m_downWidget);
        switch (was) {
        case Mode::Pending:
            if (m_noTap) {
                m_clicked = false;
                qCInfo(lcFingers, "fingers: a touch that stopped the running view");
                return true;
            }
            if (onSelection()) { // a tap on selected text: the text's menu; the selection stays
                m_clicked = false;
                if (timeOf(me) - m_pressAt >= kWordMs && !takesMenu(m_widget)) {
                    qCInfo(lcFingers, "fingers: rested on selected text: Android's own long press");
                    return true;
                }
                qCInfo(lcFingers, "fingers: tap on selected text: its menu");
                menuLater(m_widget, m_local, m_global);
                return true;
            }
            qCInfo(lcFingers, "fingers: tap after %lld ms (handled %lld ms after the press)",
                   static_cast<long long>(timeOf(me) - m_pressAt), static_cast<long long>(m_clock.elapsed() - m_pressWall));
            deliverPress(); // a tap: the press that waited, then this release
            if (rolledOff(me))
                return true;
            if (held) // (it rested beside a line between panes and never moved)
                menuAfterHold(timeOf(me));
            else if (inPage)
                menuWithoutWord();
            return false;
        case Mode::Scroll:
            if (me->globalPosition() != m_last)
                scrollTo(me->globalPosition(), timeOf(me));
            throwOn(timeOf(me));
            qCInfo(lcFingers, "fingers: swipe, scrolled %d x %d px in %lld ms, thrown on at %d x %d px/s", qRound(m_scrolled.x()),
                   qRound(m_scrolled.y()), static_cast<long long>(timeOf(me) - m_pressAt), qRound(m_h.speed), qRound(m_v.speed));
            return true;
        case Mode::Divider:
            endDivider(me->globalPosition());
            return true;
        case Mode::Swallow:
            return true;
        case Mode::Pass:
            if (rolledOff(me))
                return true;
            if (held)
                menuAfterHold(timeOf(me));
            else if (inPage)
                menuWithoutWord();
            return false;
        default:
            return false;
        }
    }

    // A pen that has just tapped in a menu still hovers there and slips a little as it is lifted. On the lower half of an entry that
    // was enough to light the next one: the submenu that the tap had opened went, and the next entry's came.
    bool justLifted(const QMouseEvent *me)
    {
        if (!m_penLifted)
            return false;
        const QPointF away = me->globalPosition() - m_penLiftedAt;
        m_penLifted = me->type() == QEvent::MouseMove && !me->buttons() && qMax(qAbs(away.x()), qAbs(away.y())) < kPenLift
                      && qobject_cast<const QMenu *>(QApplication::activePopupWidget());
        return m_penLifted;
    }

    // the menu that was opened from this one
    static QMenu *openedFrom(const QMenu *menu)
    {
        for (const QAction *a : menu->actions())
            if (QMenu *sub = a->menu(); sub && sub != menu && sub->isVisible() && sub->windowType() == Qt::Popup)
                return sub;
        return nullptr;
    }

    // A pen comes back to the glass from any side. (A mouse goes into a submenu from the menu beside it.) When it passed over the first menu
    // on its way to an entry of the third one, Qt closed the third at once, and the tap went to what lay below it: "Folder (Cyan)" of More
    // Icons made a duplicate. Above a menu whose submenu has one open, too, the pen only passes by; a tap there counts as ever.
    bool passesOver(const QMouseEvent *me) const
    {
        return me->type() == QEvent::MouseMove && !me->buttons() && passesAt(me->globalPosition().toPoint());
    }
    bool passesAt(const QPoint &global) const
    {
        if (!m_pen || !qobject_cast<const QMenu *>(QApplication::activePopupWidget()))
            return false;
        const QMenu *menu = menuAt(global), *next = menu ? openedFrom(menu) : nullptr;
        return next && openedFrom(next);
    }

    // Is the pointer where an open submenu stays open: in the front one of the menus, or on the entry that the next one was opened from?
    static bool inPlace(const QPoint &global)
    {
        const QMenu *menu = menuAt(global), *next = menu ? openedFrom(menu) : nullptr;
        return menu && (!next || menu->actionAt(menu->mapFromGlobal(global)) == next->menuAction());
    }

    // the list of a box, or a menu
    static bool isList(const QWidget *popup)
    {
        return popup && (qobject_cast<const QMenu *>(popup) || qobject_cast<const QComboBox *>(popup->parentWidget()));
    }

    // the lines of a list or a tree, also those of a choice (not the title of a column: its edge is drawn along by the pixel)
    static bool hasLines(const QWidget *w)
    {
        const auto *view = w ? qobject_cast<const QAbstractItemView *>(w->parentWidget()) : nullptr;
        return view && view->viewport() == w && !qobject_cast<const QHeaderView *>(view);
    }

    // A pen or a mouse that is down on a line of a list and has not gone far: a click, and a pen is never quite still. For Qt the
    // smallest move was a drag, and on the first line in sight a drag makes the list scroll: a pen that lay there for a quarter of a
    // second chose the line above, after half a second one six lines up (fonts in Print Settings, A-P01).
    bool slipsOnLine(const QWidget *w, const QMouseEvent *me)
    {
        if (me->type() == QEvent::MouseButtonPress || me->type() == QEvent::MouseButtonDblClick) {
            m_onLine = me->button() == Qt::LeftButton && !fromFinger(me) && hasLines(w);
            m_onLineAt = me->globalPosition();
            return false;
        }
        if (me->type() != QEvent::MouseMove || !me->buttons())
            m_onLine = false;
        const QPointF moved = me->globalPosition() - m_onLineAt;
        m_onLine = m_onLine && qMax(qAbs(moved.x()), qAbs(moved.y())) < kLineSlip;
        return m_onLine;
    }

    // A pen above a line of a choice that is only partly in sight, at the upper or lower edge of its list. Qt lights the line below the pointer and
    // brings it into sight as a whole: on its way down to the line beside it the pen moved the list, and took this one. (Lines go by the
    // pixel here, so the edge often cuts one.) A tap on such a line takes it as ever.
    bool overCutLine(const QWidget *w, const QMouseEvent *me) const
    {
        const QWidget *popup = QApplication::activePopupWidget();
        if (!m_pen || me->type() != QEvent::MouseMove || me->buttons() || !popup || !qobject_cast<const QComboBox *>(popup->parentWidget()) || !hasLines(w))
            return false;
        const auto *view = static_cast<const QAbstractItemView *>(w->parentWidget());
        const QRect line = view->visualRect(view->indexAt(me->position().toPoint()));
        return line.isValid() && (line.top() < 0 || line.bottom() >= w->height());
    }

    // A pen that still moves while the list of a choice comes, just after the tap that opened it. Android hands on what waits in the middle of
    // showing the list, and there it does not stand at its place yet: the line below the pen was lit, and a long list opened at that one,
    // often at its top, and not at the line that is chosen (A-P15).
    bool whileListComes(const QMouseEvent *me) const
    {
        const QWidget *popup = QApplication::activePopupWidget();
        return me->type() == QEvent::MouseMove && popup && qobject_cast<const QComboBox *>(popup->parentWidget()) && m_pointer.isShowing(popup->windowHandle());
    }

    // A right click (a mouse, a pen with its side button), or a pen on a button that opens a menu as it goes down (a color's
    // field), whose menu has just opened under it: until the button is up, only a move away from there is for the menu. Qt counts
    // the pointer's moves, and a pen is never quite still: the menu closed again as the button went up. (The titles of the menu
    // bar do this for themselves.) A mouse on a box with a list: Qt lets the click pass that opened the list, but only for 0.3 s, and
    // where a slow tablet took longer to show the list, the end of the click chose a line of it and closed it again.
    bool stillAsking(const QWidget *w, const QMouseEvent *me)
    {
        if (me->type() == QEvent::MouseButtonPress || me->type() == QEvent::MouseButtonDblClick) {
            m_asking = !QApplication::activePopupWidget()
                       && (me->button() == Qt::RightButton || (me->button() == Qt::LeftButton && fromPen(me) && !qobject_cast<const QMenuBar *>(w))
                           || (me->button() == Qt::LeftButton && !fromFinger(me) && qobject_cast<const QComboBox *>(w)));
            m_askedAt = me->globalPosition();
            return false;
        }
        if (!m_asking)
            return false;
        const QPointF moved = me->globalPosition() - m_askedAt;
        if (qMax(qAbs(moved.x()), qAbs(moved.y())) >= kSlop)
            m_asking = false;
        const bool still = m_asking && isList(QApplication::activePopupWidget());
        if (me->type() == QEvent::MouseButtonRelease || !me->buttons())
            m_asking = false;
        return still;
    }

    // ---- a finger in the program's menus

    // Takes what a finger does in a menu, from its press in a menu until it goes up. False: not for a menu (also a press
    // beside all menus, which closes them, and a finger that came down on a title of the menu bar: Qt's own).
    bool inMenus(QWidget *w, QMouseEvent *me, bool press)
    {
        const QPoint global = me->globalPosition().toPoint();
        if (press) {
            if (m_mode == Mode::Menu)
                m_mode = Mode::Idle;
            const QWidget *front = QApplication::activePopupWidget();
            QMenu *menu = qobject_cast<const QMenu *>(front) && me->button() == Qt::LeftButton ? menuAt(global) : nullptr;
            if (!menu)
                return false;
            // something of its own in the menu (the volume's slider): the press is for that
            QWidget *part = menu->childAt(menu->mapFromGlobal(global));
            if (part && part == w)
                return false;
            stopHold();
            stopFling();
            m_mode = Mode::Menu;
            m_clicked = false;
            m_downWidget = nullptr;
            m_menu = menu;
            m_menuPart = part;
            m_menuFrom = m_last = me->globalPosition();
            m_menuStrayed = m_menuCancelled = m_menuScrolls = false;
            m_menuWaits = !part && (moreAbove(menu) || moreBelow(menu));
            m_menuRest = 0;
            m_mods = me->modifiers();
            QAction *row = menu->actionAt(menu->mapFromGlobal(global));
            qCInfo(lcFingers, "fingers: pressed in the menu %s, on %s%s%s", qPrintable(nameOf(menu)),
                   row ? qPrintable(row->text()) : "no entry", front == menu ? "" : "; Qt's front menu is another one: ",
                   front == menu ? "" : qPrintable(nameOf(qobject_cast<const QMenu *>(front))));
            if (!m_menuWaits)
                pressMenu();
            return true;
        }
        if (m_mode != Mode::Menu)
            // (Qt lets the mouse move to a finger's place before it presses: not told to a menu, which may be the wrong one)
            return me->type() == QEvent::MouseMove && !me->buttons() && qobject_cast<const QMenu *>(w);
        const QPointF moved = me->globalPosition() - m_menuFrom;
        if (!m_menuStrayed)
            m_menuStrayed = qMax(qAbs(moved.x()), qAbs(moved.y())) >= kSlop;
        if (me->type() == QEvent::MouseMove) {
            if (m_menuCancelled || !m_menuStrayed)
                return true; // (a finger is never quite still)
            if (m_menuWaits)
                scrollMenu(me->globalPosition());
            else
                toMenu(QEvent::MouseMove, me->globalPosition());
            m_last = me->globalPosition();
            return true;
        }
        // the finger goes up: on the entry it came down on, or, after a way through the menus, on the one under it
        m_mode = Mode::Idle;
        m_penLifted = fromPen(me);
        m_penLiftedAt = me->globalPosition();
        if (m_menuCancelled || m_menuScrolls || !m_menu)
            return true;
        if (m_menuWaits) {
            if (m_menuStrayed || turnPage())
                return true;
            pressMenu();
        }
        toMenu(QEvent::MouseButtonRelease, m_menuStrayed ? me->globalPosition() : m_menuFrom);
        return true;
    }

    static QString nameOf(const QMenu *menu) { return !menu ? QString() : menu->title().isEmpty() ? QStringLiteral("(no title)") : menu->title(); }

    void pressMenu()
    {
        if (!m_menuPart)
            for (int i = 0; i < kMenuMoves && m_menu; ++i)
                sendMenu(m_menu, QEvent::MouseMove, m_menuFrom, Qt::NoButton, Qt::NoButton);
        toMenu(QEvent::MouseButtonPress, m_menuFrom);
    }

    // to the menu (or the thing in it) that the finger is on; beside all of them, to the one it came down in
    void toMenu(QEvent::Type type, const QPointF &global)
    {
        QWidget *to = m_menuPart;
        if (!to) {
            QMenu *menu = menuAt(global.toPoint());
            if (!menu && type == QEvent::MouseButtonRelease)
                return; // (lifted beside the menus after a way through them: nothing is chosen, they stay open)
            to = menu ? menu : m_menu.data();
            if (menu && type == QEvent::MouseButtonRelease) {
                const QAction *row = menu->actionAt(menu->mapFromGlobal(global.toPoint())), *lit = menu->activeAction();
                qCInfo(lcFingers, "fingers: lifted in the menu %s, on %s%s%s", qPrintable(nameOf(menu)), row ? qPrintable(row->text()) : "no entry",
                       row == lit ? "" : "; the entry lit is ", row == lit ? "" : lit ? qPrintable(lit->text()) : "none");
                // (Qt takes only the entry that is lit, and may have put its light out while the finger rested: after a second tap
                // on the entry that opened this menu)
                if (row && row != lit)
                    sendMenu(menu, QEvent::MouseMove, global, Qt::NoButton, Qt::LeftButton);
            }
        }
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        sendMenu(to, type, global, button, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton);
    }

    void sendMenu(QWidget *to, QEvent::Type type, const QPointF &global, Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        if (!to)
            return;
        QMouseEvent event(type, to->mapFromGlobal(global), to->window()->mapFromGlobal(global), global, button, buttons, m_mods,
                          QPointingDevice::primaryPointingDevice());
        give(to, &event);
    }

    // An event of this filter's own to a widget. What it does there may take long: a command that opens a window holds the program
    // in here until that window closes, and the finger is used in the window too. So only this very event passes the filter
    // unlooked at (with the copies of it that Qt gives to what the widget stands in), not every event of the time.
    void give(QWidget *to, QMouseEvent *event)
    {
        const Own before = m_own;
        m_own = {event->timestamp(), event->type(), event->globalPosition()};
        QApplication::sendEvent(to, event);
        m_own = before;
    }

    bool isOwn(const QMouseEvent *me) const
    {
        return me->type() == m_own.type && me->timestamp() == m_own.stamp && me->globalPosition() == m_own.at;
    }

    // one entry on or back, as a notch of a wheel does
    void menuStep(bool down)
    {
        if (!m_menu)
            return;
        const QPointF middle = QRectF(m_menu->rect()).center();
        QWheelEvent wheel(middle, m_menu->mapToGlobal(middle), QPoint(), QPoint(0, down ? -120 : 120), Qt::NoButton, m_mods,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_menu, &wheel);
    }

    // a menu longer than the room for it goes with the finger, an entry at a time
    void scrollMenu(const QPointF &now)
    {
        m_menuScrolls = true;
        m_menuRest += now.y() - m_last.y();
        const int row = qMax(12, m_menu ? QFontMetrics(m_menu->font()).height() + 6 : 0);
        while (qAbs(m_menuRest) >= row) {
            menuStep(m_menuRest < 0);
            m_menuRest += m_menuRest < 0 ? row : -row;
        }
    }

    // a tap on the arrow at the menu's end: half a page
    bool turnPage()
    {
        const int arrow = m_menu->style()->pixelMetric(QStyle::PM_MenuScrollerHeight, nullptr, m_menu) + 4;
        const int y = m_menu->mapFromGlobal(m_menuFrom.toPoint()).y();
        const bool up = moreAbove(m_menu) && y < arrow, down = moreBelow(m_menu) && y >= m_menu->height() - arrow;
        if (!up && !down)
            return false;
        const int row = qMax(12, QFontMetrics(m_menu->font()).height() + 6);
        for (int i = qMax(1, m_menu->height() / row / 2); i > 0; --i)
            menuStep(down);
        return true;
    }

    // ---- the menu of what is under the finger

    bool onSelection() const
    {
        const QWidget *w = m_widget;
        if (!w || !w->parentWidget())
            return false;
        const QPoint p = m_local.toPoint();
        return onSelectionOf(qobject_cast<const QTextEdit *>(w->parentWidget()), w, p)
               || onSelectionOf(qobject_cast<const QPlainTextEdit *>(w->parentWidget()), w, p);
    }

    void menuAfterHold(qint64 now)
    {
        qCInfo(lcFingers, "fingers: rested %lld ms without moving, then up: the menu of what is under the finger",
               static_cast<long long>(now - m_downAt));
        menuLater(m_downWidget, m_downLocal, m_downGlobal);
    }

    // A finger rested in a text and went up. Android's own long press (it comes from Android's own thread) selects the word there;
    // when it found none, the text's menu opens: on an empty page there was no other way to it with a finger.
    void menuWithoutWord()
    {
        const QPointer<QWidget> w = m_downWidget;
        const QPointF local = m_downLocal, global = m_downGlobal;
        const qint64 of = m_downAt;
        QTimer::singleShot(kNoWordMs, this, [this, w, local, global, of] {
            if (!w || !w->isVisible() || m_down > 0 || m_downAt != of) // (the next touch is on its way)
                return;
            const QWidget *text = w->parentWidget();
            if (!nothingSelectedIn(qobject_cast<const QTextEdit *>(text), w) && !nothingSelectedIn(qobject_cast<const QPlainTextEdit *>(text), w))
                return;
            qCInfo(lcFingers, "fingers: rested in a text where there is no word: its menu");
            handlesAway();
            menuLater(w, local, global);
        });
    }

    // The menu a right click would open there. After this release has reached its widget, and not while another
    // menu is open (a button that opened its own).
    void menuLater(QWidget *widget, const QPointF &local, const QPointF &global)
    {
        const QPointer<QWidget> w = widget;
        const Qt::KeyboardModifiers mods = m_mods;
        QTimer::singleShot(0, this, [w, local, global, mods] {
            if (!w || !w->isVisible() || QApplication::activePopupWidget())
                return;
            QContextMenuEvent menu(QContextMenuEvent::Mouse, local.toPoint(), global.toPoint(), mods);
            QApplication::sendEvent(w, &menu);
        });
    }

    // ---- the line between two panes

    // The splitter handle of the touched window that the finger is on or close beside (the nearest one).
    static QSplitterHandle *dividerNear(const QPoint &global, const QWidget *under)
    {
        const QWidget *top = under->window();
        QSplitterHandle *best = nullptr;
        int bestAway = kDividerReach + 1;
        const QList<QSplitterHandle *> all = top->findChildren<QSplitterHandle *>();
        for (QSplitterHandle *h : all) {
            if (!h->isVisible() || !h->isEnabled() || h->window() != top)
                continue;
            const QRect r(h->mapToGlobal(QPoint(0, 0)), h->size());
            const bool standing = h->orientation() == Qt::Horizontal; // (between panes side by side)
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

    // does the finger go across the line (and not along it)?
    static bool across(const QSplitterHandle *h, const QPointF &d)
    {
        return h->orientation() == Qt::Horizontal ? qAbs(d.x()) > qAbs(d.y()) : qAbs(d.y()) > qAbs(d.x());
    }

    int dividerPlace() const
    {
        if (!m_divider)
            return 0;
        const QPoint at = m_divider->mapToGlobal(QPoint(0, 0));
        return m_divider->orientation() == Qt::Horizontal ? at.x() : at.y();
    }

    // The finger's place as a mouse event for the handle (QSplitterHandle goes by the place on the screen; the
    // place inside the handle may lie beside it, which keeps the line from jumping under the finger).
    void toDivider(QEvent::Type type, const QPointF &global, Qt::MouseButton button, Qt::MouseButtons buttons)
    {
        const QPointer<QSplitterHandle> h = m_divider;
        if (!h)
            return;
        QMouseEvent event(type, h->mapFromGlobal(global), h->window()->mapFromGlobal(global), global, button, buttons, m_mods,
                          m_device ? m_device.data() : QPointingDevice::primaryPointingDevice());
        m_last = global;
        give(h, &event);
    }

    void endDivider(const QPointF &global)
    {
        toDivider(QEvent::MouseButtonRelease, global, Qt::LeftButton, Qt::NoButton);
        qCInfo(lcFingers, "fingers: the line between two panes moved by %d px", dividerPlace() - m_dividerFrom);
        m_divider = nullptr;
    }

    // a fingertip that rolled over the edge of a button as it lifted: the button hears of a way up where it was pressed
    bool rolledOff(const QMouseEvent *me)
    {
        if (m_strayed || !qobject_cast<QAbstractButton *>(m_downWidget.data()) || m_downWidget->rect().contains(me->position().toPoint()))
            return false;
        sendMenu(m_downWidget, QEvent::MouseButtonRelease, m_downGlobal, Qt::LeftButton, Qt::NoButton);
        return true;
    }

    // The press that waited, to the widget it was for. Qt gave the keyboard focus already when the press came.
    void deliverPress()
    {
        m_clicked = true;
        const QPointer<QWidget> w = m_widget;
        if (!w)
            return;
        QMouseEvent press(QEvent::MouseButtonPress, m_local, m_scene, m_global, Qt::LeftButton, Qt::LeftButton, m_mods,
                          m_device ? m_device.data() : QPointingDevice::primaryPointingDevice());
        press.setTimestamp(m_stamp);
        give(w, &press);
    }

    // The nearest view around the pressed widget that can scroll the way the finger went.
    bool beginScroll(const QPointF &d, const QPointF &now, qint64 ms)
    {
        const bool vertical = qAbs(d.y()) >= qAbs(d.x());
        for (QWidget *x = m_widget; x; x = x->parentWidget()) {
            auto *area = qobject_cast<QAbstractScrollArea *>(x);
            if (area && holds(area, m_widget)
                && hasRange(vertical ? area->verticalScrollBar() : area->horizontalScrollBar())) {
                // a list goes one way at a time; a picture or a board follows the finger both ways
                const bool oneWay = qobject_cast<QAbstractItemView *>(area) != nullptr;
                m_v = Axis();
                m_h = Axis();
                if (QScrollBar *bar = area->verticalScrollBar(); hasRange(bar) && (vertical || !oneWay))
                    m_v = Axis{bar, unitOf(area, Qt::Vertical), double(bar->value()), 0};
                if (QScrollBar *bar = area->horizontalScrollBar(); hasRange(bar) && (!vertical || !oneWay))
                    m_h = Axis{bar, unitOf(area, Qt::Horizontal), double(bar->value()), 0};
                m_last = now;
                m_scrolled = QPointF();
                m_samples.clear();
                m_samples.append(Sample{ms, now});
                handlesAway(); // (the drop under the cursor does not ride along)
                return true;
            }
            if (x->isWindow())
                break;
        }
        return false;
    }

    static void moveBy(Axis &axis, double px)
    {
        if (!axis.bar)
            return;
        axis.value = qBound(double(axis.bar->minimum()), axis.value + px / axis.unit, double(axis.bar->maximum()));
        axis.bar->setValue(qRound(axis.value));
    }

    void scrollTo(const QPointF &now, qint64 ms)
    {
        const QPointF d = now - m_last;
        m_last = now;
        m_scrolled -= d;
        moveBy(m_v, -d.y());
        moveBy(m_h, -d.x());
        m_samples.append(Sample{ms, now});
        while (m_samples.size() > 2 && m_samples.last().ms - m_samples.first().ms > 150)
            m_samples.removeFirst();
    }

    // The finger went up while it moved: the view goes on and slows down. The speed is the finger's over the last
    // 100 ms it moved; a finger that stood still before it went up throws nothing.
    void throwOn(qint64 releasedAt)
    {
        m_v.speed = m_h.speed = 0;
        if (m_samples.size() < 2)
            return;
        const Sample newest = m_samples.last();
        if (releasedAt - newest.ms > kRestMs)
            return;
        Sample from = newest;
        for (const Sample &s : std::as_const(m_samples))
            if (newest.ms - s.ms <= 100) {
                from = s;
                break;
            }
        const double dt = (newest.ms - from.ms) / 1000.0;
        if (dt < 0.01)
            return;
        const QPointF v = (newest.pos - from.pos) / dt;
        m_v.speed = m_v.bar ? qBound(-kFlingMost, -v.y(), kFlingMost) : 0;
        m_h.speed = m_h.bar ? qBound(-kFlingMost, -v.x(), kFlingMost) : 0;
        if (qMax(qAbs(m_v.speed), qAbs(m_h.speed)) < kFlingFrom) {
            m_v.speed = m_h.speed = 0;
            return;
        }
        m_flingClock.start();
        m_fling.start();
    }

    void flingStep()
    {
        const double dt = qMin(0.05, m_flingClock.restart() / 1000.0);
        bool moving = false;
        for (Axis *axis : {&m_v, &m_h}) {
            if (!axis->bar || axis->speed == 0)
                continue;
            const double before = axis->value;
            moveBy(*axis, axis->speed * dt);
            axis->speed *= std::exp(-dt / kFlingTime);
            if (axis->value == before || qAbs(axis->speed) < kFlingEnd)
                axis->speed = 0; // (the end of the view, or slow enough)
            else
                moving = true;
        }
        if (!moving)
            m_fling.stop();
    }

    bool stopFling()
    {
        const bool was = m_fling.isActive();
        m_fling.stop();
        return was;
    }

    // ---- two fingers

    void watchTouch(const QTouchEvent *te)
    {
        const QPointingDevice *device = te->pointingDevice();
        if (!device || device->type() != QInputDevice::DeviceType::TouchScreen)
            return;
        if (te->type() == QEvent::TouchCancel) {
            m_down = 0;
            m_pinching = false;
            m_menuCancelled = true; // (Android took the touch away: a finger in a menu chooses nothing)
            if (m_mode == Mode::Divider) { // (Android took the touch away: the line stays where it is now)
                m_mode = Mode::Idle;
                endDivider(m_last);
            }
            return;
        }
        QList<const QEventPoint *> down;
        for (const QEventPoint &p : te->points())
            if (p.state() != QEventPoint::Released)
                down << &p;
        m_down = down.size();
        if (m_mode == Mode::Pinch) {
            if (te->type() == QEvent::TouchBegin && m_down < 2) {
                m_mode = Mode::Idle; // a new touch with one finger
                return;
            }
            const QEventPoint *a = nullptr, *b = nullptr;
            for (const QEventPoint *p : std::as_const(down)) {
                if (p->id() == m_a)
                    a = p;
                else if (p->id() == m_b)
                    b = p;
            }
            if (!a || !b) {
                if (m_pinching)
                    qCInfo(lcFingers, "fingers: two fingers, %d steps of zoom", m_sent);
                m_pinching = false; // one of the two went up: over (what the other does until it goes up is nothing)
            } else if (m_pinching)
                pinchTo(QLineF(a->globalPosition(), b->globalPosition()).length());
            return;
        }
        // a second finger beside one that swipes or still waits; not beside one that drags as a mouse or moves a line
        if (m_down >= 2 && m_mode != Mode::Pass && m_mode != Mode::Divider && m_mode != Mode::Menu)
            beginPinch(*down[0], *down[1]);
    }

    void beginPinch(const QEventPoint &a, const QEventPoint &b)
    {
        if (takesTouches(QApplication::widgetAt(((a.globalPosition() + b.globalPosition()) / 2).toPoint())))
            return; // (the zoom came twice, from there and from here)
        stopHold();
        stopFling();
        handlesAway();
        m_mode = Mode::Pinch;
        m_pinching = true;
        m_clicked = false;
        m_a = a.id();
        m_b = b.id();
        m_span = qMax(24.0, QLineF(a.globalPosition(), b.globalPosition()).length());
        m_sent = 0;
        m_center = (a.globalPosition() + b.globalPosition()) / 2;
        m_target = QApplication::widgetAt(m_center.toPoint());
    }

    // The fingers' distance against the one they began with, in steps of the zoom; each step is one notch of
    // Ctrl + wheel for the widget that was between the fingers (ui/Zoom.cpp; a mind map board zooms itself). Counted
    // by the ratio, so that fingers moved together take back exactly what the same fingers moved apart gave.
    void pinchTo(double span)
    {
        const int want = qRound(kZoomDouble * std::log2(qMax(span, 1.0) / m_span));
        const int steps = want - m_sent;
        if (steps == 0 || !m_target)
            return;
        m_sent = want;
        const QPointer<QWidget> target = m_target;
        QWheelEvent wheel(target->mapFromGlobal(m_center), m_center, QPoint(), QPoint(0, 120 * steps), Qt::NoButton,
                          Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(target, &wheel);
    }

    struct Sample
    {
        qint64 ms;
        QPointF pos;
    };

    Mode m_mode = Mode::Idle;
    struct Own
    {
        quint64 stamp = 0;
        QEvent::Type type = QEvent::None;
        QPointF at;
    };
    PointerEvents m_pointer;
    Own m_own; // the event of this filter's own that is on its way
    QPointer<QDrag> m_dragBefore; // a drag that was there at the last press
    QPointF m_dragAt;             // where what is dragged was last
    bool m_choice = false;    // the finger is on a box with a list to choose from
    QPointer<QComboBox> m_penChoice;
    QElapsedTimer m_onArrow; // since the pointer came to the arrow of a long list
    QElapsedTimer m_away;    // since the pointer left the front one of the open menus and the entry it was opened from; not valid while it is there
    bool m_onLine = false; // a pen or a mouse is down on a line of a list and has not gone far
    QPointF m_onLineAt;
    bool m_asking = false;    // the right button is down since before its menu opened
    QPointF m_askedAt;
    bool m_pen = true;        // the pointer above the glass is a pen's (Android tells it as a mouse's): until a mouse presses
    bool m_penLifted = false; // the pen has just gone up in a menu
    QPointF m_penLiftedAt;
    bool m_clicked = false; // the last touch reached a widget as a click (so a double tap may follow)
    bool m_noTap = false;
    // the finger's press, whatever became of it (for the menu of a finger that rests and goes up)
    QPointer<QWidget> m_downWidget;
    QPointF m_downLocal, m_downGlobal;
    qint64 m_downAt = 0;
    bool m_strayed = false; // it moved away from where it came down
    // a finger in a menu
    QPointer<QMenu> m_menu;        // the one it came down in
    QPointer<QWidget> m_menuPart;  // the thing in it that it came down on (a slider), if not an entry
    QPointF m_menuFrom;            // where
    double m_menuRest = 0;         // what the menu has not scrolled yet
    bool m_menuStrayed = false;    // it moved away from there
    bool m_menuWaits = false;      // the menu can scroll: the press waits for the finger to go up
    bool m_menuScrolls = false;    // it scrolls the menu
    bool m_menuCancelled = false;  // Android took the touch away
    QTimer m_hold, m_holdCheck;
    qint64 m_pressAt = 0;   // when the finger came down (the event's time)
    qint64 m_pressWall = 0; // when the program handled that (m_clock)
    // the press that waits
    QPointer<QWidget> m_widget;
    QPointF m_local, m_scene, m_global;
    QPointF m_clickAt; // where the last press of a finger was
    Qt::KeyboardModifiers m_mods;
    QPointer<const QPointingDevice> m_device;
    quint64 m_stamp = 0;
    // the line between two panes the press is close to (none: nullptr)
    QPointer<QSplitterHandle> m_divider;
    bool m_rested = false; // the finger beside such a line rested before it moved
    bool m_plain = false;  // the pressed widget would have got the press at once, were it not for the line
    int m_dividerFrom = 0; // where the line stood (px on the screen, across it), for the log
    // the scroll
    Axis m_v, m_h;
    QPointF m_last;
    QPointF m_scrolled; // how far this swipe has scrolled (px), for the log
    QList<Sample> m_samples;
    QElapsedTimer m_clock, m_flingClock;
    QTimer m_fling;
    // the touches
    int m_down = 0;
    bool m_pinching = false;
    int m_a = -1, m_b = -1;
    double m_span = 1;
    int m_sent = 0;
    QPointF m_center;
    QPointer<QWidget> m_target;
};

} // namespace

void installTouch()
{
    if (!qApp)
        return;
    const QString name = QStringLiteral("mobileFingers");
    QObject *fingers = qApp->findChild<QObject *>(name, Qt::FindDirectChildrenOnly);
    if (!fingers) {
        fingers = new Fingers(qApp);
        fingers->setObjectName(name);
        installHandles(); // the cursor's and the selection's handles (android/MobileHandles.cpp)
    }
    // the filter installed last is asked first: a later call puts this one before the filters made since
    qApp->removeEventFilter(fingers);
    qApp->installEventFilter(fingers);
}

} // namespace mobile
} // namespace qb
