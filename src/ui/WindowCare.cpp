#include "ui/WindowCare.h"

#include "ui/HintLabel.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHash>
#include <QSet>
#include <QKeyEvent>
#include <QLayout>
#include <QEvent>
#include <QHeaderView>
#include <QMouseEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScreen>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

namespace qb {
namespace windowcare {

namespace {

const char *kBusy = "qbCarePlaceholderBusy";

// room for a title bar and the frame when the window has none yet (no window manager has framed it)
constexpr int kTitleRoom = 34;
constexpr int kSideRoom = 8;
// (0.109.4, as Android 0.109.2) a mouse that is down on a line of a list and moved less than this is still on that line
constexpr int kLineSlip = 8;

// the lines of a list or a tree, also those of a choice's list (not the title of a column: its edge goes by the pixel)
bool hasLines(const QObject *o)
{
    const auto *w = qobject_cast<const QWidget *>(o);
    const auto *view = w ? qobject_cast<const QAbstractItemView *>(w->parentWidget()) : nullptr;
    return view && view->viewport() == w && !qobject_cast<const QHeaderView *>(view);
}

QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t));
}

bool isField(const QObject *o)
{
    return qobject_cast<const QLineEdit *>(o) || qobject_cast<const QTextEdit *>(o) || qobject_cast<const QPlainTextEdit *>(o);
}

bool isDialogWindow(const QWidget *w)
{
    if (!w || !w->isWindow())
        return false;
    const Qt::WindowType t = w->windowType();
    return (t == Qt::Dialog || t == Qt::Sheet) && qobject_cast<const QDialog *>(w);
}

void giveBack(QPointer<QWidget> owner, QPointer<QWidget> focus)
{
    if (!owner || !owner->isVisible() || QApplication::activeModalWidget() || QApplication::activePopupWidget())
        return;
    // a window of the program has the keyboard: the window manager (or the dialog's own action) placed it
    if (QWidget *f = QApplication::focusWidget(); f && f->window()->isVisible())
        return;
    QWidget *target = focus && focus->isVisible() && focus->isEnabled() && focus->window() == owner ? focus.data()
                                                                                                   : owner->focusWidget();
    owner->activateWindow();
    if (target)
        target->setFocus(Qt::ActiveWindowFocusReason);
}

// where the keyboard was when a dialog came, guarded: the window or the field may be deleted while the dialog is open
// (0.90.2: 0.90.1 kept them as plain pointers in properties of the dialog, and a hide after such a deletion read freed
// memory; seen as a rare crash of the ui suite when a dialog closed)
struct Before {
    QPointer<QWidget> owner, focus;
};

class Filter : public QObject
{
public:
    using QObject::QObject;

    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::Show:
            if (auto *w = qobject_cast<QWidget *>(o); w && isDialogWindow(w))
                shown(w);
            break;
        case QEvent::Hide:
            if (auto *w = qobject_cast<QWidget *>(o); w && isDialogWindow(w))
                hidden(w);
            break;
        case QEvent::Polish:
        case QEvent::PaletteChange:
            if (isField(o) && !o->property(kBusy).toBool())
                readablePlaceholder(static_cast<QWidget *>(o));
            break;
        case QEvent::KeyPress:
            // the keys that open a choice's list: F4, Alt+Down, Alt+Up, Space
            if (auto *box = qobject_cast<QComboBox *>(o)) {
                const auto *k = static_cast<QKeyEvent *>(e);
                const bool alt = k->modifiers() & Qt::AltModifier;
                if (k->key() == Qt::Key_F4 || (alt && (k->key() == Qt::Key_Down || k->key() == Qt::Key_Up))
                    || (k->key() == Qt::Key_Space && !box->isEditable()))
                    atChosen(box);
            }
            break;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
            if (auto *box = qobject_cast<QComboBox *>(o))
                atChosen(box);
            [[fallthrough]];
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            if (slipsOnLine(o, static_cast<QMouseEvent *>(e)))
                return true;
            break;
        default: break;
        }
        return QObject::eventFilter(o, e);
    }

private:
    // (0.109.4, as Android 0.109.2's slipsOnLine(), A-P01) a mouse that is down on a line of a list and has not gone far: a click.
    // For Qt the smallest move with the button down was a drag, and near the edge of a list a drag makes it scroll by itself: a
    // slow click on the first line in sight with a slip of a pixel chose a line three lines up after 0.4 s (in a list and in a
    // choice's list, such as a font list). Such moves are not given to the list; from the eighth pixel on a drag goes on as ever
    // (Qt starts dragging lines at 10, startDragDistance).
    bool slipsOnLine(const QObject *o, const QMouseEvent *me)
    {
        if (me->type() == QEvent::MouseButtonPress || me->type() == QEvent::MouseButtonDblClick) {
            m_onLine = me->button() == Qt::LeftButton && hasLines(o);
            m_onLineAt = me->globalPosition();
            m_lineView = o;
            return false;
        }
        if (me->type() != QEvent::MouseMove || !(me->buttons() & Qt::LeftButton))
            m_onLine = false;
        if (!m_onLine || o != m_lineView)
            return false;
        const QPointF moved = me->globalPosition() - m_onLineAt;
        m_onLine = qMax(qAbs(moved.x()), qAbs(moved.y())) < kLineSlip;
        return m_onLine;
    }

    // (0.109.4, as Android 0.109.2's atChosen()) the list of a choice opens at the line that is chosen. Qt opens it at the line lit last
    // (`QComboBox::showPopup` scrolls to the view's current line, which the pointer and the keys move): after a look at the list of
    // the fonts that ended without a choice, the next one began there, with the chosen font out of sight. Before the box opens it
    // (a press on it, a key on it), its list's current line is the chosen one again.
    static void atChosen(QComboBox *box)
    {
        if (!box->model() || box->view()->isVisible())
            return;
        const QModelIndex chosen = box->model()->index(box->currentIndex(), box->modelColumn(), box->rootModelIndex());
        if (chosen.isValid() && box->view()->currentIndex() != chosen)
            box->view()->setCurrentIndex(chosen);
    }

    bool m_onLine = false;
    QPointF m_onLineAt;
    const QObject *m_lineView = nullptr;   // (only compared, never used: it may be gone)
    void shown(QWidget *d)
    {
        // UR-02: never taller or wider than the screen can show
        const QRect area = usableArea(d);
        if (area.isValid() && (d->width() + 2 * kSideRoom > area.width() || d->height() + kTitleRoom > area.height()))
            fitInto(d, area);
        // UR-01: where the keyboard was before
        QWidget *owner = d->parentWidget() ? d->parentWidget()->window() : QApplication::activeWindow();
        if (!owner || owner == d)
            return;
        QWidget *focus = QApplication::focusWidget();
        if (!focus || focus->window() != owner)
            focus = owner->focusWidget();
        m_before.insert(d, Before{owner, focus});
        if (!m_watched.contains(d)) { // a dialog deleted without being hidden leaves no entry behind
            m_watched.insert(d);
            connect(d, &QObject::destroyed, this, [this, d] {
                m_before.remove(d);
                m_watched.remove(d);
            });
        }
    }

    void hidden(QWidget *d)
    {
        const Before b = m_before.take(d);
        QPointer<QWidget> owner = b.owner;
        QPointer<QWidget> focus = b.focus;
        if (!owner)
            return;
        // after the dialog's own clean-up and whatever its result started; again a little later: without a window
        // manager the display server takes the keyboard from the program after the dialog's window is gone, and Qt
        // learns of it only then (a non-modal dialog such as Project Targets)
        QTimer::singleShot(0, owner, [owner, focus] { giveBack(owner, focus); });
        QTimer::singleShot(250, owner, [owner, focus] { giveBack(owner, focus); });
    }

    QHash<const QWidget *, Before> m_before;
    QSet<const QWidget *> m_watched;
};

} // namespace

void install()
{
    static bool done = false;
    if (done || !qApp)
        return;
    done = true;
    qApp->installEventFilter(new Filter(qApp));
    // fields made before the filter came
    for (QWidget *w : QApplication::allWidgets())
        if (isField(w))
            readablePlaceholder(w);
}

QRect usableArea(const QWidget *w)
{
    QScreen *s = w ? w->screen() : nullptr;
    if (!s)
        s = QGuiApplication::primaryScreen();
    return s ? s->availableGeometry() : QRect();
}

bool fitInto(QWidget *window, const QRect &area)
{
    if (!window || !area.isValid())
        return false;
    // the frame a window manager adds (known once the window was framed), else room for one
    int top = kTitleRoom, side = kSideRoom;
    if (window->isVisible()) {
        const QRect fr = window->frameGeometry(), g = window->geometry();
        if (fr != g) {
            top = (g.top() - fr.top()) + (fr.bottom() - g.bottom());
            side = qMax(g.left() - fr.left(), fr.right() - g.right());
        }
    }
    const QSize least = window->minimumSizeHint().expandedTo(window->minimumSize());
    const int maxW = area.width() - 2 * side, maxH = area.height() - top;
    const int width = qMax(least.width(), qMin(window->width(), maxW));
    const int height = qMax(least.height(), qMin(window->height(), maxH));
    if (width != window->width() || height != window->height())
        window->resize(width, height);
    // inside the area, the title bar first
    QPoint pos = window->pos();
    pos.setX(qBound(area.left() + side, pos.x(), qMax(area.left() + side, area.right() - side - width)));
    pos.setY(qBound(area.top() + top - side, pos.y(), qMax(area.top() + top - side, area.bottom() - height)));
    if (pos != window->pos())
        window->move(pos);
    return width + 2 * side <= area.width() && height + top <= area.height();
}

void readablePlaceholder(QWidget *field)
{
    if (!field)
        return;
    QPalette p = field->palette();
    bool changed = false;
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive}) {
        const QColor text = p.color(g, QPalette::Text);
        const QColor back = p.color(g, QPalette::Base);
        if (hintlabel::contrast(p.color(g, QPalette::PlaceholderText), back) >= 4.5)
            continue;
        QColor shown = text;
        // toward the background as far as the contrast allows (at most 45 % of the way, so it still looks like a hint)
        for (double t = 0.45; t > 0.0; t -= 0.05) {
            const QColor c = mix(text, back, t);
            if (hintlabel::contrast(c, back) >= 4.5) {
                shown = c;
                break;
            }
        }
        p.setColor(g, QPalette::PlaceholderText, shown);
        changed = true;
    }
    if (!changed)
        return;
    field->setProperty(kBusy, true);
    field->setPalette(p);
    field->setProperty(kBusy, false);
}

namespace {
bool g_tablet = false;
}

void setTabletMode(bool on) { g_tablet = on; }
bool tabletMode() { return g_tablet; }

void addCloseButton(QDialog *dialog)
{
    if (!dialog || !dialog->layout() || dialog->findChild<QDialogButtonBox *>(QStringLiteral("windowClose")))
        return;
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    box->setObjectName(QStringLiteral("windowClose"));
    box->setContentsMargins(8, 4, 8, 8);
    QObject::connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    dialog->layout()->addWidget(box);
}

} // namespace windowcare
} // namespace qb
