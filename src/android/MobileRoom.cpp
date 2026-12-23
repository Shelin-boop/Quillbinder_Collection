// Quillbinder: the line one writes in stays above the on-screen keyboard (see Mobile.h, followKeyboardRoom). Android 0.109.2.
//
// Up to Android 14 the window shrank to the room above the keyboard. Since Android 15 (for programs made for it) the keyboard lies over
// the window, and a program sees to its text itself. Qt moves the window up for a small field; for one that is taller than the room above
// the keyboard it does nothing. The text of the editor is such a field: a line in its lower half was behind the keyboard while one wrote it.
// Here the view of the text ends where the keyboard begins, as long as it is open: whatever goes by the view's height (the line at the
// cursor is kept in sight, Page Down, typewriter scrolling) is right without knowing of a keyboard. The window keeps its size.
#include "android/Mobile.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QInputMethod>
#include <QLoggingCategory>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>

#include <limits>

Q_LOGGING_CATEGORY(lcRoom, "qb.tablet")

namespace qb {
namespace mobile {
namespace {

constexpr int kNoKeyboard = std::numeric_limits<int>::max();
constexpr int kLeast = 24; // a view with less than a line of room above the keyboard is left as it is
constexpr int kAround = 4; // between the line and the keyboard

std::function<int()> s_top; // (the tests' keyboard)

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
        connect(&m_soon, &QTimer::timeout, this, [this] { look(); });
        const QInputMethod *im = QGuiApplication::inputMethod();
        connect(im, &QInputMethod::visibleChanged, this, [this] { m_soon.start(); });
        connect(im, &QInputMethod::keyboardRectangleChanged, this, [this] { m_soon.start(); });
        connect(qApp, &QApplication::focusChanged, this, [this] { m_soon.start(); });
    }

    void soon() { m_soon.start(); }

protected:
    // (the view that ends at the keyboard: the tablet was turned, a toolbar came)
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_view && (e->type() == QEvent::Resize || e->type() == QEvent::Move))
            m_soon.start();
        return false;
    }

private:
    // the view to shorten: the one that scrolls the editor's text, or a tall field that scrolls its own. (A small field is left to Qt, which
    // moves the window up; the measure is Qt's: taller than the room above the keyboard.)
    static QAbstractScrollArea *viewOf(QWidget *field, int top)
    {
        if (!field || !field->testAttribute(Qt::WA_InputMethodEnabled))
            return nullptr;
        if (qobject_cast<TextEditor *>(field))
            for (QWidget *w = field->parentWidget(); w && !w->isWindow(); w = w->parentWidget())
                if (auto *column = qobject_cast<TextColumnView *>(w))
                    return column;
        const bool scrolls = qobject_cast<QTextEdit *>(field) || qobject_cast<QPlainTextEdit *>(field) || qobject_cast<QGraphicsView *>(field);
        return scrolls && field->height() > top ? static_cast<QAbstractScrollArea *>(field) : nullptr;
    }

    void look()
    {
        QWidget *field = QApplication::focusWidget();
        const int top = field ? keyboardTop(field) : kNoKeyboard;
        QAbstractScrollArea *view = top == kNoKeyboard ? nullptr : viewOf(field, top);
        if (!m_view || m_view != view) {
            if (m_view) {
                m_view->removeEventFilter(this);
                Margins::set(m_view, 0);
            }
            m_view = nullptr;
            m_room = 0;
        }
        if (!view)
            return;
        const QRect inside = view->contentsRect();
        const int bar = view->horizontalScrollBar()->isVisible() ? view->horizontalScrollBar()->height() : 0;
        const int bottom = view->mapToGlobal(QPoint(0, inside.bottom() + 1 - bar)).y();
        int room = qMax(0, bottom - top);
        if (inside.height() - bar - room < kLeast)
            room = 0;
        if (!m_view) {
            m_view = view;
            view->installEventFilter(this);
        }
        if (room == m_room)
            return;
        m_room = room;
        Margins::set(view, room);
        qCInfo(lcRoom, "keyboard: the text ends %d above its view's end, at the keyboard", room);
        if (room > 0)
            showLine(field, view);
        // (Qt measured the field before: it may have moved the window up for it, which is not needed any more)
        if (room > 0 && !s_top && QGuiApplication::inputMethod()->isVisible())
            QGuiApplication::inputMethod()->show();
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

    QTimer m_soon;
    QPointer<QAbstractScrollArea> m_view;
    int m_room = 0; // how much of the view's lower end the keyboard has
};

QPointer<Room> s_room;

} // namespace

int keyboardTop(const QWidget *w)
{
    if (s_top)
        return s_top();
    const QScreen *screen = w ? w->screen() : nullptr;
    const QInputMethod *im = QGuiApplication::inputMethod();
    if (!screen || !im->isVisible())
        return kNoKeyboard;
    // (Qt gives the keyboard in the screen's pixels)
    const int height = qRound(im->keyboardRectangle().height() / qMax(1.0, w->devicePixelRatioF()));
    return height > 0 ? screen->geometry().bottom() + 1 - height : kNoKeyboard;
}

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
