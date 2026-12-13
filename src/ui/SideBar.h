#pragma once
// 0.106.0 (item 254): the side bars, where toolbars stand upright: at the window's left and right edges (249's places, which
// stood in Qt's left and right toolbar areas until 0.105.0) and at the left and the right side of each pane (the binder,
// the editor and the inspector: six bars, each tied to its pane: it goes where the pane goes and hides with it).
//
// A side bar has columns, listed from its outer edge inward, and in a column each toolbar stands where it was put: its top
// is kept (barplaces: a column's Slot::lead), so the gaps stay when another toolbar moves. Toolbars that would cover each
// other are pushed down, and a toolbar that would reach past the bar's end moves up as far as needed
// (barplaces::columnTops). A bar without a toolbar that shows takes no room: it hides itself. BarDock (ui/BarDock.*) says
// which toolbar stands where; a toolbar here is a child of the bar, not of the QMainWindow, so GripBar draws its own grip
// (ui/GripBar.h).
//
// PaneFrame holds a pane between its two side bars, in the window's splitters in the pane's place. It shows while the pane
// is in it and not hidden: a pane switched off (View > Binder, Inspector) hides its frame with its side bars and their
// toolbars, and they come back with it; the small interface takes the binder and the inspector into its panels, and their
// frames stay hidden until the panes come back (takePane()).
#include <QList>
#include <QPair>
#include <QPointer>
#include <QWidget>

class QHBoxLayout;

namespace qb {

class GripBar;

class SideBar : public QWidget
{
    Q_OBJECT
public:
    using Column = QList<QPair<GripBar *, int>>; // the toolbars of a column with their tops, from the top down

    SideBar(int edge, QWidget *parent = nullptr); // edge: a barplaces::Edge that stands upright
    int edge() const { return m_edge; }
    // the columns from the outer edge inward (a bar at a left side lists them from the left, at a right side from the right)
    void setColumns(const QList<Column> &columns);
    const QList<Column> &columns() const { return m_columns; }
    bool holds(const GripBar *bar) const;
    void forget(GripBar *bar); // the toolbar went elsewhere (it is no longer a child of this bar)
    // a toolbar here that would show (not switched off); the bar hides itself when there is none
    bool hasShownBars() const;
    // where a column stands, in this bar's coordinates (-1 for a column without a toolbar that shows: none)
    QRect columnRect(int column) const;
    int columnWidth(int column) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    void relayout();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    void scheduleRelayout();
    int m_edge;
    QList<Column> m_columns;
    bool m_queued = false, m_laying = false;
};

class PaneFrame : public QWidget
{
    Q_OBJECT
public:
    // pane: 0 the binder, 1 the editor's area, 2 the inspector
    PaneFrame(QWidget *pane, int paneIndex, QWidget *parent = nullptr);
    QWidget *pane() const { return m_pane; }
    int paneIndex() const { return m_index; }
    SideBar *leftBar() const { return m_left; }
    SideBar *rightBar() const { return m_right; }
    bool holdsPane() const;
    // the pane back into the frame (after the small interface had it in its panel); then the frame follows it
    void takePane();
    // the frame shows while the pane is in it and not hidden
    void followPane();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QPointer<QWidget> m_pane;
    int m_index;
    QHBoxLayout *m_layout;
    SideBar *m_left, *m_right;
};

} // namespace qb
