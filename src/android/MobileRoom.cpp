// Quillbinder: the line one writes in stays above the on-screen keyboard (see Mobile.h, followKeyboardRoom). Android 0.109.2.
//
// Up to Android 14 the window shrank to the room above the keyboard. Since Android 15 (for programs made for it) the keyboard lies over
// the window, and a program sees to its text itself. Qt moves the window up for a small field; for one that is taller than the room above
// the keyboard it does nothing. The text of the editor is such a field: a line in its lower half was behind the keyboard while one wrote it.
// Here the view of the text ends where the keyboard begins, as long as it is open: whatever goes by the view's height (the line at the
// cursor is kept in sight, Page Down, typewriter scrolling) is right without knowing of a keyboard. The window keeps its size.
//
// (Android 0.113.0) The editor is as tall as its text, so with a text of about ten lines it was a "small field" for Qt: at the next tap the window
// went up for the lower end of the text, which nobody had asked to see, and took the menus and the toolbars off the screen. While the text's view ends
// above the keyboard, Qt is told of a tall field (fieldForQt), and the window stays. The other way round, nothing moved for a field in the lower half of
// the screen that Qt took for a tall one: a document's notes (307 units high on a screen of 800) and the lower one of two editors lay behind the
// keyboard while one wrote in them. Now the window goes up for as much of such a view as fits above the keyboard, and the view ends there.
//
// (Android 0.113.0) A window with a small field (the six words of a recovery sheet, a passphrase, a name) stands in the middle of the screen, and the
// keyboard of a tablet has about half of it: Qt keeps the field in sight, but the buttons below it, and the line that says which word is
// mistyped, were behind the keyboard. Such a window goes up as a whole. It stays there when the keyboard closes: the tap on its button is what closes
// it, and a button that moves away under the finger is not pressed. A window that is taller than the room and says of itself that its page scrolls (the
// property "qbShrinks": Decrypt a Project...) gets the room's height, and its own again a moment after the keyboard has closed.
//
// (Android 0.115.0) A small field in a window that stays where it is (the options, the main window) is left to Android, which moves all of the program up for
// it. But Android looked where the field was before the keyboard was there: a field in the lower half stood behind it until the first letter was typed. Now
// Qt is asked for the keyboard once more when it is open, and Android looks again (upFor).
#include "android/Mobile.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QInputMethod>
#include <QLoggingCategory>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QtMath>

#include <limits>

Q_LOGGING_CATEGORY(lcRoom, "qb.tablet")

namespace qb {
namespace mobile {
namespace {

constexpr int kNoKeyboard = std::numeric_limits<int>::max();
constexpr int kLeast = 24; // a view with less than a line of room above the keyboard is left as it is
constexpr int kAround = 4; // between the line and the keyboard

// How tall a field may be, for Qt to have Android move the window up for it: a third of the screen's height, held upright three fifths, or as much as was
// above the keyboard when Qt measured it (QtInputDelegate.updateSoftInputMode(), 6.12.1; it is not known which one counts). A bit less than the smallest.
int movedFor(const QWidget *w)
{
    const QSize s = w->screen()->geometry().size();
    return (s.width() >= s.height() ? s.height() / 3 : s.height() * 3 / 5) * 9 / 10;
}

std::function<int()> s_top; // (the tests' keyboard)

int lowerEnd(const QWidget *field) { return field->mapToGlobal(QPoint(0, field->height())).y(); }

// a field that Qt leaves to Android, as it stands without Android's move
bool isBehind(const QWidget *field, int top)
{
    return field && top != kNoKeyboard && field->isVisible() && field->testAttribute(Qt::WA_InputMethodEnabled) && field->height() <= movedFor(field) && lowerEnd(field) > top;
}

struct Margins : QAbstractScrollArea // (the setter is protected)
{
    static void set(QAbstractScrollArea *view, int bottom)
    {
        const QMargins now = (view->*(&Margins::viewportMargins))();
        (view->*static_cast<void (QAbstractScrollArea::*)(int, int, int, int)>(&Margins::setViewportMargins))(now.left(), now.top(), now.right(), bottom);
    }
};

class Room : public QObject
{
public:
    explicit Room(QObject *parent) : QObject(parent)
    {
        m_soon.setSingleShot(true);
        m_soon.setInterval(20);
        m_later.setSingleShot(true);
        m_later.setInterval(700); // (longer than the tap that closed the keyboard)
        connect(&m_later, &QTimer::timeout, this, [this] { growBack(); });
        connect(&m_soon, &QTimer::timeout, this, [this] { look(); });
        m_sure.setSingleShot(true);
        m_sure.setInterval(600);
        connect(&m_sure, &QTimer::timeout, this, [this] { look(); });
        const QInputMethod *im = QGuiApplication::inputMethod();
        connect(im, &QInputMethod::visibleChanged, this, [this, im] {
            qCInfo(lcRoom, "keyboard: %s%s", im->isVisible() ? "open" : "closed", QGuiApplication::mouseButtons() != Qt::NoButton ? ", a finger is down" : "");
            m_soon.start();
            m_sure.start(); // (its place comes in steps while it slides in, not always with a word of Qt's at the last one)
        });
        connect(im, &QInputMethod::keyboardRectangleChanged, this, [this] { m_soon.start(); });
        connect(qApp, &QApplication::focusChanged, this, [this] { m_soon.start(); });
    }

    void soon() { m_soon.start(); }
    // the field, or as much of its view as is to stand above the keyboard
    QRectF fieldFor(const QWidget *field) const
    {
        const QRectF is(field->rect());
        if (!m_view || (m_view != field && !m_view->isAncestorOf(field)))
            return is;
        if (m_place == Above) // (nothing has to move)
            return is.united(QRectF(0, 0, is.width(), field->screen()->geometry().height()));
        // (its lower end counts for Android; not all of it, or it would be too tall)
        const int end = field->mapFromGlobal(QPoint(0, endOf(m_view) - m_room)).y(), high = qMin(heightOf(m_view) - m_room, movedFor(field));
        return QRectF(0, end - high, is.width(), high);
    }

protected:
    // (the view that ends at the keyboard: the tablet was turned, a toolbar came)
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if ((o == m_view && (e->type() == QEvent::Resize || e->type() == QEvent::Move)) || (o == m_lifted && e->type() == QEvent::Resize))
            m_soon.start();
        return false;
    }

private:
    // (without the margin at its end that look() gives it)
    static int barOf(const QAbstractScrollArea *view) { return view->horizontalScrollBar()->isVisible() ? view->horizontalScrollBar()->height() : 0; }
    static int heightOf(const QAbstractScrollArea *view) { return view->contentsRect().height() - barOf(view); }
    static int endOf(const QAbstractScrollArea *view) { return view->mapToGlobal(QPoint(0, view->contentsRect().bottom() + 1 - barOf(view))).y(); }

    // the view to shorten: the one that scrolls the editor's text, or a tall field that scrolls its own. (A small field is left to Qt, which
    // moves the window up; the measure is Qt's.)
    static QAbstractScrollArea *viewOf(QWidget *field, int top)
    {
        if (!field || !field->testAttribute(Qt::WA_InputMethodEnabled))
            return nullptr;
        if (qobject_cast<TextEditor *>(field))
            for (QWidget *w = field->parentWidget(); w && !w->isWindow(); w = w->parentWidget())
                if (auto *column = qobject_cast<TextColumnView *>(w))
                    return column;
        const bool scrolls = qobject_cast<QTextEdit *>(field) || qobject_cast<QPlainTextEdit *>(field) || qobject_cast<QGraphicsView *>(field);
        return scrolls && field->height() > qMin(top, movedFor(field)) ? static_cast<QAbstractScrollArea *>(field) : nullptr;
    }

    void look()
    {
        QWidget *field = QApplication::focusWidget();
        const int top = field ? keyboardTop(field) : kNoKeyboard;
        lift(field, top);
        if (top != kNoKeyboard)
            m_later.stop();
        else if (m_shrunk)
            m_later.start();
        QAbstractScrollArea *view = top == kNoKeyboard ? nullptr : viewOf(field, top);
        if (top != m_saidTop || field != m_saidField) {
            m_saidTop = top;
            m_saidField = field;
            if (top != kNoKeyboard)
                qCInfo(lcRoom, "keyboard: begins at %d; the field %s stands from %d to %d, %s", top, field->metaObject()->className(), field->mapToGlobal(QPoint(0, 0)).y(),
                       field->mapToGlobal(QPoint(0, field->height())).y(), view ? "in a view that ends there" : "as it is");
        }
        if (!m_view || m_view != view) {
            if (m_view) {
                m_view->removeEventFilter(this);
                Margins::set(m_view, 0);
            }
            m_view = nullptr;
            m_room = 0;
            m_place = Unknown;
        }
        if (!view) {
            tellField(field);
            return upFor(field, top);
        }
        m_upFor = nullptr;
        const int height = heightOf(view);
        int room = qMax(0, endOf(view) - top);
        Place place = Above;
        if (height - room < kLeast) { // nothing of it is left: the window has to go up, for as much of it as fits
            place = Behind;
            room = qMax(0, height - qMax(kLeast, top - kAround));
        }
        if (!m_view) {
            m_view = view;
            view->installEventFilter(this);
        }
        if (room == m_room && place == m_place)
            return tellField(field);
        const bool again = room > 0 || place == Behind || m_place == Behind || field->mapToGlobal(QPoint(0, field->height())).y() > top;
        m_room = room;
        m_place = place;
        Margins::set(view, room);
        qCInfo(lcRoom, "keyboard: the text ends %d above its view's end, %s", room, place == Above ? "at the keyboard" : "and the window goes up for it");
        if (room > 0)
            showLine(field, view);
        tellField(field); // (now: the editor has got another height with its view, and QWidget has told that one)
        // (Qt measured the field before: it may have moved the window up for it, which is not needed any more, or not have moved it)
        if (again && !s_top && QGuiApplication::inputMethod()->isVisible())
            QGuiApplication::inputMethod()->show();
    }

    // Android looks once more where a small field is, now that the keyboard is open; and once more a moment later (it slides in)
    void upFor(QWidget *field, int top)
    {
        if (field != m_upFor || top == kNoKeyboard) {
            m_upFor = top == kNoKeyboard ? nullptr : field;
            m_upAsked = 0;
        }
        if (m_upAsked >= 2 || !isBehind(field, top) || (m_upAsked > 0 && m_upSince.elapsed() < 500))
            return;
        if (s_top || !QGuiApplication::inputMethod()->isVisible())
            return;
        m_sure.start();
        if (QGuiApplication::mouseButtons() != Qt::NoButton)
            return;
        ++m_upAsked;
        m_upSince.start();
        qCInfo(lcRoom, "keyboard: over the field %s, %d below where it begins: the window goes up for it", field->metaObject()->className(), lowerEnd(field) - top);
        QGuiApplication::inputMethod()->show();
    }

    static void tellField(const QWidget *field)
    {
        if (field && field == QGuiApplication::focusObject())
            QGuiApplication::inputMethod()->setInputItemRectangle(fieldForQt(field));
    }

    // the window of the field stands wholly above the keyboard, when there is room for it (a window that is taller stays: Qt shows its field)
    void lift(QWidget *field, int top)
    {
        auto *window = field && top != kNoKeyboard ? qobject_cast<QDialog *>(field->window()) : nullptr;
        if (m_lifted && m_lifted != window) {
            m_lifted->removeEventFilter(this);
            m_lifted = nullptr;
        }
        if (!window || !window->isVisible() || window->isMaximized() || window->isFullScreen())
            return;
        if (!m_lifted) {
            m_lifted = window;
            window->installEventFilter(this);
        }
        const QRect frame = window->frameGeometry(), all = window->screen()->availableGeometry();
        const int decoration = frame.height() - window->height(), room = top - all.top() - kAround;
        const bool shrinks = frame.height() > room && window->property("qbShrinks").toBool() && window->minimumSizeHint().height() + decoration <= room;
        if (frame.bottom() < top || (frame.height() > room && !shrinks))
            return;
        // (a finger is on something in the window: first its tap, then the move. Not for ever: a tap whose end gets lost holds nothing up)
        if (QGuiApplication::mouseButtons() != Qt::NoButton && ++m_waited <= 10) {
            QTimer::singleShot(150, this, [this] { look(); });
            return;
        }
        m_waited = 0;
        if (shrinks) {
            if (m_shrunk != window) {
                m_shrunk = window;
                m_full = window->size();
            }
            qCInfo(lcRoom, "keyboard: the window %s, %d high, gets the room above the keyboard, %d", qPrintable(window->objectName()), frame.height(), room);
            window->resize(window->width(), room - decoration);
            window->move(window->x(), window->y() + all.top() - window->frameGeometry().top());
            for (QWidget *w = field->parentWidget(); w && w != window; w = w->parentWidget())
                if (auto *page = qobject_cast<QScrollArea *>(w)) {
                    QTimer::singleShot(0, page, [page, f = QPointer<QWidget>(field)] {
                        if (f)
                            page->ensureWidgetVisible(f, 0, 12);
                    });
                    break;
                }
            if (!s_top && QGuiApplication::inputMethod()->isVisible())
                QGuiApplication::inputMethod()->show();
            return;
        }
        qCInfo(lcRoom, "keyboard: the window %s goes up by %d, above the keyboard", qPrintable(window->objectName()), frame.bottom() + 1 + kAround - top);
        window->move(window->x(), window->y() - (frame.bottom() + 1 + kAround - top));
        // (Qt may have moved all of the program's windows up for the field where it was before)
        if (!s_top && QGuiApplication::inputMethod()->isVisible())
            QGuiApplication::inputMethod()->show();
    }

    // the keyboard has closed: the window that got smaller for it is as tall as before, in the middle of the screen
    void growBack()
    {
        const QPointer<QDialog> window = m_shrunk;
        QWidget *field = QApplication::focusWidget();
        if (!window || (field && keyboardTop(field) != kNoKeyboard))
            return;
        if (QGuiApplication::mouseButtons() != Qt::NoButton && ++m_waited <= 10)
            return m_later.start();
        m_waited = 0;
        m_shrunk = nullptr;
        const QRect all = window->screen()->availableGeometry();
        window->resize(m_full.boundedTo(all.size()));
        window->move(window->x(), qMax(all.top(), all.center().y() - window->frameGeometry().height() / 2));
    }

    static void showLine(QWidget *field, QAbstractScrollArea *view)
    {
        if (auto *column = qobject_cast<TextColumnView *>(view))
            column->ensureCursorVisible(qobject_cast<TextEditor *>(field));
        else if (auto *text = qobject_cast<QTextEdit *>(view))
            text->ensureCursorVisible();
        else if (auto *plain = qobject_cast<QPlainTextEdit *>(view))
            return plain->ensureCursorVisible(); // (it scrolls by lines)
        const QRect line = field->inputMethodQuery(Qt::ImCursorRectangle).toRect();
        const int above = view->viewport()->mapFromGlobal(field->mapToGlobal(line.topLeft())).y(), below = above + line.height();
        const int height = view->viewport()->height();
        QScrollBar *bar = view->verticalScrollBar();
        if (below + kAround > height)
            bar->setValue(bar->value() + below + kAround - height);
        else if (above < 0)
            bar->setValue(bar->value() + above - kAround);
    }

    QTimer m_soon, m_sure, m_later;
    QPointer<QAbstractScrollArea> m_view;
    QPointer<QDialog> m_lifted; // the window that was looked at for the keyboard that is open
    QPointer<QDialog> m_shrunk; // the window that is less tall for as long as the keyboard is open
    QSize m_full;               // ... and its size without the keyboard
    int m_waited = 0; // for the end of a tap
    QPointer<QWidget> m_upFor; // the small field behind the keyboard, and how often Android was asked to look
    int m_upAsked = 0;
    QElapsedTimer m_upSince;
    int m_saidTop = kNoKeyboard; // (for the log)
    const QWidget *m_saidField = nullptr; // (compared only, it may be gone)
    int m_room = 0; // how much of the view's lower end the keyboard has
    enum Place { Unknown, Above, Behind } m_place = Unknown; // what is left of the view, before the window goes up
};

QPointer<Room> s_room;

struct Seen // where the keyboard that is open began, in a window of this size
{
    QSize window;
    int height = 0, top = 0;
    bool open = false; // (not known from a time when it was open before)
} s_seen;

} // namespace

int keyboardTop(const QWidget *w)
{
    if (s_top)
        return s_top();
    const QScreen *screen = w ? w->screen() : nullptr;
    const QInputMethod *im = QGuiApplication::inputMethod();
    if (!screen || !im->isVisible()) {
        s_seen.open = false;
        return kNoKeyboard;
    }
    // (Qt gives the keyboard in pixels, its place in Qt's own coordinates, which start below the status bar. Android 0.113.0: its height taken from the
    // screen's, which counts the status bar, gave a place that much too low, about 24 units: the last line of a text, or the buttons of a window, stood
    // behind the keyboard.)
    const QRectF keys = im->keyboardRectangle();
    const qreal ratio = qMax(1.0, w->devicePixelRatioF());
    if (keys.height() <= 0)
        return kNoKeyboard;
    const int height = qRound(keys.height() / ratio), byHeight = screen->geometry().bottom() + 1 - height;
    if (keys.top() <= 0)
        return byHeight;
    // While Android has the window moved up for a field in the lower half of the screen (a document's notes), the keyboard begins that much lower in it, and
    // Qt goes on saying so when the window is back in its place: then it is where it was before.
    const Seen now{w->window()->size(), height, qFloor(keys.top() / ratio), true};
    const bool same = s_seen.height == now.height && s_seen.window == now.window;
    if (now.top <= byHeight && (!same || !s_seen.open || now.top < s_seen.top))
        s_seen = now;
    else if (!same)
        return byHeight;
    return s_seen.top;
}

QRectF fieldForQt(const QWidget *field)
{
    return s_room ? s_room->fieldFor(field) : QRectF(field->rect());
}

bool goesUpFor(const QWidget *field) { return isBehind(field, field ? keyboardTop(field) : kNoKeyboard); }

void followKeyboardRoom()
{
    if (!s_room && qApp)
        s_room = new Room(qApp);
}

void setKeyboardTopForTest(std::function<int()> top)
{
    s_top = std::move(top);
    if (s_room)
        s_room->soon();
}

} // namespace mobile
} // namespace qb
