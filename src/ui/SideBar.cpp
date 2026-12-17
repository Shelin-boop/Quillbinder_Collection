#include "ui/SideBar.h"

#include "ui/BarPlaces.h"
#include "ui/GripBar.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QTimer>

namespace qb {

SideBar::SideBar(int edge, QWidget *parent) : QWidget(parent), m_edge(edge)
{
    setObjectName(QStringLiteral("sideBar_") + barplaces::edgeName(edge));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
    hide(); // (empty: no room)
}

bool SideBar::holds(const GripBar *bar) const
{
    for (const Column &c : m_columns)
        for (const auto &e : c)
            if (e.first == bar)
                return true;
    return false;
}

void SideBar::forget(GripBar *bar)
{
    for (Column &c : m_columns)
        for (int i = int(c.size()) - 1; i >= 0; --i)
            if (c[i].first == bar)
                c.removeAt(i);
    if (bar)
        bar->removeEventFilter(this);
    scheduleRelayout();
}

void SideBar::setColumns(const QList<Column> &columns)
{
    for (const Column &c : m_columns)
        for (const auto &e : c)
            if (e.first)
                e.first->removeEventFilter(this);
    m_columns = columns;
    for (const Column &c : m_columns)
        for (const auto &e : c)
            if (e.first)
                e.first->installEventFilter(this);
    relayout();
}

bool SideBar::hasShownBars() const
{
    for (const Column &c : m_columns)
        for (const auto &e : c)
            if (e.first && !e.first->isHidden() && e.first->parentWidget() == this)
                return true;
    return false;
}

int SideBar::columnWidth(int column) const
{
    if (column < 0 || column >= m_columns.size())
        return 0;
    int w = 0;
    for (const auto &e : m_columns[column])
        if (e.first && !e.first->isHidden() && e.first->parentWidget() == this)
            w = qMax(w, e.first->sizeHint().width());
    return w;
}

QRect SideBar::columnRect(int column) const
{
    const int w = columnWidth(column);
    if (w <= 0)
        return QRect();
    // the columns from the outer edge inward: a bar at a right side starts at its right edge
    const bool fromLeft = !barplaces::isRightSide(m_edge);
    int x = 0;
    for (int c = 0; c < column; ++c)
        x += columnWidth(c);
    return fromLeft ? QRect(x, 0, w, height()) : QRect(width() - x - w, 0, w, height());
}

QSize SideBar::sizeHint() const
{
    int w = 0;
    for (int c = 0; c < m_columns.size(); ++c)
        w += columnWidth(c);
    return QSize(w, 0);
}

QSize SideBar::minimumSizeHint() const { return sizeHint(); }

void SideBar::relayout()
{
    m_queued = false;
    if (m_laying)
        return;
    m_laying = true;
    const bool any = hasShownBars();
    for (int c = 0; c < m_columns.size(); ++c) {
        const QRect r = columnRect(c);
        QList<GripBar *> bars;
        QList<barplaces::Shown> shown;
        for (const auto &e : m_columns[c]) {
            GripBar *bar = e.first;
            if (!bar || bar->parentWidget() != this || bar->isHidden())
                continue;
            bars << bar;
            shown << barplaces::Shown{bar->objectName(), bar->sizeHint().height(), e.second};
        }
        if (bars.isEmpty())
            continue;
        const QList<int> tops = barplaces::columnTops(shown, height());
        for (int i = 0; i < bars.size(); ++i) {
            const int h = qMax(1, qMin(shown[i].width, height() - tops[i]));
            bars[i]->setGeometry(r.x(), tops[i], r.width(), h);
        }
    }
    updateGeometry();
    if (any != !isHidden())
        setVisible(any);
    m_laying = false;
}

void SideBar::scheduleRelayout()
{
    if (!m_queued) {
        m_queued = true;
        QTimer::singleShot(0, this, &SideBar::relayout);
    }
}

void SideBar::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    relayout();
}

bool SideBar::eventFilter(QObject *o, QEvent *e)
{
    // a toolbar of this bar shown, hidden, or with other buttons: the bar lays its columns out anew
    switch (e->type()) {
    case QEvent::ShowToParent:
    case QEvent::HideToParent:
    case QEvent::LayoutRequest:
    case QEvent::ParentChange:
        if (o->isWidgetType())
            scheduleRelayout();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(o, e);
}

// ---------------------------------------------------------------- PaneFrame

PaneFrame::PaneFrame(QWidget *pane, int paneIndex, QWidget *parent) : QWidget(parent), m_pane(pane), m_index(paneIndex)
{
    static const char *const names[3] = {"binderFrame", "editorFrame", "inspectorFrame"};
    setObjectName(QLatin1String(names[qBound(0, paneIndex, 2)]));
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    m_left = new SideBar(barplaces::paneEdge(paneIndex, false), this);
    m_right = new SideBar(barplaces::paneEdge(paneIndex, true), this);
    m_layout->addWidget(m_left);
    m_layout->addWidget(pane, 1);
    m_layout->addWidget(m_right);
    // the frame takes the pane's wish for its size (a splitter asks the frame)
    setSizePolicy(pane->sizePolicy());
    pane->installEventFilter(this);
    followPane();
}

bool PaneFrame::holdsPane() const { return m_pane && m_pane->parentWidget() == this; }

void PaneFrame::takePane()
{
    if (!m_pane || holdsPane())
        return;
    const bool hidden = m_pane->isHidden();
    m_layout->insertWidget(1, m_pane, 1);
    m_pane->setVisible(!hidden);
    followPane();
}

void PaneFrame::followPane()
{
    const bool show = holdsPane() && !m_pane->isHidden();
    if (show == isHidden())
        setVisible(show);
}

bool PaneFrame::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_pane) {
        switch (e->type()) {
        case QEvent::ShowToParent:
        case QEvent::HideToParent:
        case QEvent::ParentChange:
            followPane();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(o, e);
}

} // namespace qb
