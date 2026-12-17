#include "ui/GripBar.h"

#include "ui/TurnedBox.h"

#include <QToolButton>
#include <QActionEvent>
#include <QApplication>
#include <QHoverEvent>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionToolBar>
#include <QTimer>
#include <QWidgetAction>

namespace qb {

GripBar::GripBar(const QString &title, QWidget *parent) : QToolBar(title, parent)
{
    m_gapWidget = new QWidget;
    m_gapWidget->setObjectName(QStringLiteral("barGap"));
    m_gapWidget->setFixedWidth(0);
    m_gapWidget->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_gapAction = new QWidgetAction(this);
    m_gapAction->setDefaultWidget(m_gapWidget);
    // 0.106.0 (item 254): the grip of the bar's own, for a bar outside the QMainWindow (a side bar)
    m_gripWidget = new QWidget;
    m_gripWidget->setObjectName(QStringLiteral("barOwnGrip"));
    m_gripWidget->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_gripAction = new QWidgetAction(this);
    m_gripAction->setDefaultWidget(m_gripWidget);
    setAttribute(Qt::WA_Hover); // the pointer over the grip shows that the bar can be moved
    connect(this, &QToolBar::orientationChanged, this, [this](Qt::Orientation o) {
        turn(o);
        if (m_ownGrip)
            updateOwnGrip(); // (the strip lies across the bar's start)
    });
}

QRect GripBar::gripRect() const
{
    if (m_ownGrip) {
        if (!isMovable() || !m_gripWidget->isVisible())
            return QRect();
        const QRect g = m_gripWidget->geometry();
        return orientation() == Qt::Vertical ? QRect(0, g.top(), width(), g.height()) : QRect(g.left(), 0, g.width(), height());
    }
    if (!isMovable())
        return QRect();
    QStyleOptionToolBar opt;
    initStyleOption(&opt);
    return style()->subElementRect(QStyle::SE_ToolBarHandle, &opt, this);
}

int GripBar::smallestGap() const { return qMax(0, style()->pixelMetric(QStyle::PM_ToolBarItemSpacing, nullptr, this)); }

int GripBar::naturalWidth() const
{
    // (with a gap, the bar's size hint counts the layout's space before the gap widget and the widget: m_gap in all)
    const bool there = m_gap > 0 && actions().contains(m_gapAction);
    return sizeHint().width() - (there ? m_gap : 0);
}

void GripBar::setGap(int px)
{
    // The gap is a widget after the last button, and the bar's layout puts its usual space between the two: the
    // widget is that much narrower, and a gap no wider than that space is no gap.
    const int spacing = smallestGap();
    px = px <= spacing ? 0 : px;
    if (px == m_gap)
        return;
    m_gap = px;
    m_gapWidget->setFixedWidth(qMax(0, px - spacing));
    keepGapLast();
}

// The gap is a widget of the bar after its last button, and on the bar only while there is a gap (a bar's list of
// actions is its buttons otherwise).
void GripBar::keepGapLast()
{
    m_queued = false;
    const QList<QAction *> all = actions();
    const bool there = all.contains(m_gapAction);
    if (m_gap <= 0 || all.size() == (there ? 1 : 0)) { // no gap, or nothing on the bar to stand after
        if (there) {
            m_fixing = true;
            removeAction(m_gapAction);
            m_fixing = false;
        }
        return;
    }
    if (there && all.last() == m_gapAction)
        return;
    m_fixing = true;
    if (there)
        removeAction(m_gapAction);
    addAction(m_gapAction);
    m_fixing = false;
}

// 0.106.0 (item 254): outside the QMainWindow the bar shows its own grip, a strip at its start
void GripBar::updateOwnGrip()
{
    const bool own = parentWidget() && !qobject_cast<QMainWindow *>(parentWidget()) && isMovable();
    const int extent = qMax(12, style()->pixelMetric(QStyle::PM_ToolBarHandleExtent, nullptr, this));
    if (orientation() == Qt::Vertical) {
        m_gripWidget->setMinimumSize(0, 0);
        m_gripWidget->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        m_gripWidget->setFixedHeight(extent);
        m_gripWidget->setMinimumWidth(16);
    } else {
        m_gripWidget->setMinimumSize(0, 0);
        m_gripWidget->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        m_gripWidget->setFixedWidth(extent);
        m_gripWidget->setMinimumHeight(16);
    }
    if (own == m_ownGrip)
        return;
    m_ownGrip = own;
    keepGripFirst();
    update();
}

void GripBar::keepGripFirst()
{
    const QList<QAction *> all = actions();
    const bool there = all.contains(m_gripAction);
    if (!m_ownGrip) {
        if (there) {
            m_fixing = true;
            removeAction(m_gripAction);
            m_fixing = false;
        }
        return;
    }
    if (there && all.first() == m_gripAction)
        return;
    m_fixing = true;
    if (there)
        removeAction(m_gripAction);
    const QList<QAction *> rest = actions();
    insertAction(rest.isEmpty() ? nullptr : rest.first(), m_gripAction);
    m_fixing = false;
}

QList<QWidget *> GripBar::standIns() const
{
    QList<QWidget *> out;
    for (QWidgetAction *si : m_standIns)
        if (QWidget *w = widgetForAction(si))
            out << w;
    return out;
}

void GripBar::refreshStandIns()
{
    for (QWidget *w : standIns())
        if (auto *tb = qobject_cast<TurnedButton *>(w))
            tb->refresh();
}

// a stand-in after each marked wide box (and none for a box that left the bar)
void GripBar::ensureStandIns()
{
    m_fixing = true;
    for (auto it = m_standIns.begin(); it != m_standIns.end();) {
        if (!actions().contains(it.key())) {
            removeAction(it.value());
            it.value()->deleteLater();
            it = m_standIns.erase(it);
        } else {
            ++it;
        }
    }
    const QList<QAction *> all = actions();
    for (int i = 0; i < all.size(); ++i) {
        auto *wa = qobject_cast<QWidgetAction *>(all[i]);
        if (!wa || m_standIns.contains(wa) || wa == m_gapAction || wa == m_gripAction)
            continue;
        QWidget *box = wa->defaultWidget();
        if (turned::kindOf(box) == turned::Kind::None)
            continue;
        auto *si = new QWidgetAction(this);
        si->setObjectName(QStringLiteral("standIn"));
        QWidget *standIn = turned::makeStandIn(box);
        if (auto *tb = qobject_cast<QToolButton *>(standIn)) { // the toolbar size, also when it is made after the size was set
            tb->setIconSize(iconSize());
            connect(this, &QToolBar::iconSizeChanged, tb, &QToolButton::setIconSize);
        }
        si->setDefaultWidget(standIn);
        const QList<QAction *> now = actions();
        const int at = int(now.indexOf(wa));
        insertAction(at + 1 < now.size() ? now[at + 1] : nullptr, si);
        m_standIns.insert(wa, si);
    }
    m_fixing = false;
    turn(orientation());
}

void GripBar::turn(Qt::Orientation o)
{
    const bool upright = o == Qt::Vertical;
    for (auto it = m_standIns.begin(); it != m_standIns.end(); ++it) {
        // (a QWidgetAction shown or hidden enables or disables its widget: the box keeps what the program set, so that
        // its turned button is grayed only when the box would be)
        auto *wide = qobject_cast<QWidgetAction *>(it.key());
        QWidget *box = wide ? wide->defaultWidget() : nullptr;
        const bool enabled = box && !box->testAttribute(Qt::WA_ForceDisabled);
        it.key()->setVisible(!upright);
        it.value()->setVisible(upright);
        if (box)
            box->setEnabled(enabled);
    }
    if (upright)
        refreshStandIns();
}

void GripBar::queueFix()
{
    if (m_fixQueued)
        return;
    m_fixQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_fixQueued = false;
        ensureStandIns();
        keepGripFirst();
        keepGapLast();
    });
}

void GripBar::actionEvent(QActionEvent *e)
{
    QToolBar::actionEvent(e);
    if (!m_fixing && e->action() != m_gapAction && e->action() != m_gripAction
        && (e->type() == QEvent::ActionAdded || e->type() == QEvent::ActionRemoved)) {
        // (0.106.0: a wide box added or taken away, or a button before the grip: the stand-ins and the grip follow)
        if (!m_standIns.isEmpty() || m_ownGrip || qobject_cast<QWidgetAction *>(e->action()))
            queueFix();
    }
    if (!m_fixing && e->action() != m_gapAction && (e->type() == QEvent::ActionAdded || e->type() == QEvent::ActionRemoved))
        emit contentsChanged();
    // a button added or the bar filled anew: the gap goes behind the last button again
    if (!m_fixing && e->action() != m_gapAction && m_gap > 0 && !m_queued
        && (e->type() == QEvent::ActionAdded || e->type() == QEvent::ActionRemoved)) {
        m_queued = true;
        QTimer::singleShot(0, this, &GripBar::keepGapLast);
    }
}

bool GripBar::event(QEvent *e)
{
    switch (e->type()) {
    case QEvent::ParentChange: // (0.106.0: into a side bar or back into the window: the grip of its own or Qt's)
        updateOwnGrip();
        break;
    // The grip is this class's own: Qt's toolbar never sees a press on it, so its own drag (see GripBar.h) cannot begin.
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        auto *me = static_cast<QMouseEvent *>(e);
        if (me->button() == Qt::LeftButton && gripRect().contains(me->position().toPoint())) {
            m_onGrip = true;
            update(gripRect()); // (the grip shows that it is held)
            emit gripPressed(me->position().toPoint());
            return true;
        }
        break;
    }
    case QEvent::MouseMove:
        if (m_onGrip) {
            emit gripMoved(static_cast<QMouseEvent *>(e)->position().toPoint());
            return true;
        }
        break;
    case QEvent::MouseButtonRelease:
        if (m_onGrip && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
            m_onGrip = false;
            update(gripRect());
            emit gripReleased(static_cast<QMouseEvent *>(e)->position().toPoint());
            return true;
        }
        break;
    case QEvent::HoverMove: {
        const bool grip = gripRect().contains(static_cast<QHoverEvent *>(e)->position().toPoint());
        if (grip && cursor().shape() != Qt::SizeAllCursor)
            setCursor(Qt::SizeAllCursor);
        else if (!grip && testAttribute(Qt::WA_SetCursor))
            unsetCursor();
        break;
    }
    case QEvent::HoverLeave:
        if (testAttribute(Qt::WA_SetCursor))
            unsetCursor();
        break;
    default:
        break;
    }
    return QToolBar::event(e);
}

// The grip as a pattern that shows in every theme: two columns of dots over the style's own (in Fusion, faint) marks; on an
// upright toolbar (0.105.0, item 249: at the left or right edge) two rows of dots across its top.
void GripBar::paintEvent(QPaintEvent *e)
{
    QToolBar::paintEvent(e);
    const QRect r = gripRect();
    const bool upright = orientation() == Qt::Vertical;
    if (!r.isValid() || (upright ? r.width() : r.height()) < 12)
        return;
    QPainter p(this);
    QColor dot = palette().color(m_onGrip ? QPalette::Highlight : QPalette::WindowText);
    dot.setAlpha(m_onGrip ? 255 : 150);
    if (upright) {
        const int y = r.center().y() - 2;
        for (int x = r.left() + 6; x + 2 <= r.right() - 5; x += 4) {
            p.fillRect(QRect(x, y, 2, 2), dot);
            p.fillRect(QRect(x, y + 4, 2, 2), dot);
        }
        return;
    }
    const int x = r.center().x() - 2;
    for (int y = r.top() + 6; y + 2 <= r.bottom() - 5; y += 4) {
        p.fillRect(QRect(x, y, 2, 2), dot);
        p.fillRect(QRect(x + 4, y, 2, 2), dot);
    }
}

} // namespace qb
