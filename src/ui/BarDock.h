#pragma once
// The toolbars' places in the window, and the drag that changes them (0.91.1). The report of 2026-11-13 on
// 0.91.0 (Kubuntu, Wayland): the toolbars could not change their order, a toolbar could not go from one row into the
// other (nothing moved), and with the Search toolbar pulled to the far right the row was stuck (no toolbar to the
// left of it could be moved: 0.91.0 took room only from the row's last toolbar, never from the free space after the
// dragged one).
//
// The rules are in ui/BarPlaces.* (no widgets). This class keeps the places (settings: window/barRows), puts the
// toolbars into the QMainWindow in that order, shows the free space between them (GripBar::setGap) and turns a drag
// of a grip into a new place. Qt's own toolbar drag is not used at all (see GripBar.h).
//
// A drag by the grip has two kinds of result, decided by where the mouse is:
//  - Shift: the mouse is in the toolbar's own row and between the middles of its two neighbors. The toolbar follows
//    the mouse along the row at once; free space after it is used up first, then the toolbars after it are pushed, as
//    far as they can stand together at the row's end.
//  - Place: the mouse is past a neighbor's middle, in another row, just under the top rows or at the bottom edge. The
//    toolbar stays where it was and a marker (a line in the highlight color) shows where it will stand; it moves when
//    the button is released. Nothing in the window's layout changes while the button is down, so the drag does not
//    depend on how a desktop treats windows that change under a pressed mouse.
// Esc ends a drag without a change.
//
// 0.105.0 (item 249): a toolbar may stand upright at the left or right edge (Qt's left and right toolbar areas): dragged to
// a column there, or just inside the window's left or right edge for a column of its own, or by the toolbar's menu
// (Place: Top, Left Edge, Right Edge, Bottom). A column has no free space and no shift along it. The places are kept per
// computer (window/barPlacesOf/<computer id>/rows, a key of the profile), so one profile on two computers keeps two
// layouts; window/barRows holds the last ones written, what a computer without its own takes at first.
//
// 0.106.0 (item 254): every upright place is a side bar of the program's own (ui/SideBar.h): the window's two edges and the
// six sides of the panes. In a column each toolbar stands where it is dropped (its top is kept, the gaps stay); the drag
// shows a line where its top will be. A pane side without a toolbar takes no room; while a toolbar is dragged, the strip
// just inside each side of a pane that shows takes it (a column of its own there), and the strip just inside the window's
// middle part makes a column at the window's edge. Without side bars (a window that has none, as in some checks) the left
// and right edges are Qt's toolbar areas, as in 0.105.0.
#include "ui/BarPlaces.h"

#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QSet>

class QMainWindow;
class QTimer;
class QWidget;

namespace qb {

class GripBar;
class SideBar;

class BarDock : public QObject
{
    Q_OBJECT
public:
    // the window's grip bars and their standard places: rows of object names at the top edge
    BarDock(QMainWindow *window, const QList<GripBar *> &bars, const QList<QStringList> &standardTopRows);

    // 0.106.0 (item 254): the side bars of the upright places (by barplaces::Edge; missing ones: nullptr), before load()
    void setSideBars(const QList<SideBar *> &bars);
    SideBar *sideBar(int edge) const;
    // At the program's start, after the window's state was restored: the places the settings keep. A program that has
    // none yet (it ran 0.91.0 before) takes the rows the window shows and the free space 0.91.0 kept (window/barGaps).
    void load();
    // the standard places, without free space
    void reset();
    barplaces::Places places() const { return m_places; }
    // 0.106.2 (item 268): the rows as they show now: a top or bottom row too long for the window goes on in a row of its own
    // (barplaces::wrapped); a drag works on what shows, and a toolbar dragged keeps the rows as they show
    barplaces::Places shownPlaces() const { return m_shown; }
    barplaces::Places standardPlaces() const { return m_standard; }
    void setPlaces(const barplaces::Places &p);
    // 0.105.0 (item 249): the edge a toolbar stands at (barplaces::Edge; -1: unknown), and a toolbar put at an edge: at the end of
    // its last row or column, or into one of its own when the edge has none
    int edgeOf(const QString &name) const;
    void putAt(const QString &name, int edge);
    // the settings key of this computer's places
    static QString computerKey();
    // the rows as the QMainWindow has them (what load() starts from after 0.91.0; the tests compare it with places())
    barplaces::Places placesOfWindow() const;
    // The free space as it fits the window now. Runs by itself after a resize, when a toolbar is switched on or off or
    // gets other buttons.
    void refit();

    enum class Mode { None, Shift, Place };
    bool dragging() const { return m_drag.started; }
    Mode dragMode() const { return m_drag.started ? m_drag.mode : Mode::None; }
    // where the marker shows (the window's coordinates); empty while there is none
    QRect markerRect() const;
    void cancelDrag();

signals:
    // rc8 (item 266): the writer moved a toolbar (dropped it, Place This Toolbar, Reset Toolbar Places, or switched one on or off in
    // View > Toolbars); not when the places are loaded or a profile sets them
    void movedByWriter();
    void placesChanged();
    // 0.106.1 (item 260): while a toolbar is dragged, the edge it would go to now (a barplaces::Edge); -1: none, or the drag ended
    void placeChanged(int edge);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct BandBar
    {
        GripBar *bar = nullptr;
        int x = 0, natural = 0; // left edge in the window and the width its buttons need, as the drag began (a column: the
                                // top edge and the height)
    };
    struct Band // one row as it shows (0.105.0: or one column)
    {
        bool bottom = false;
        int edge = 0; // barplaces::Edge
        int row = 0;  // its number in m_places
        QRect rect;   // in the window, over the window's whole width (a column: its whole height; 0.106.0: its side bar's)
        QList<BandBar> bars;
        bool upright() const { return barplaces::isUpright(edge); }
    };
    struct Drag
    {
        GripBar *bar = nullptr;
        bool started = false;
        QPoint press; // in the window
        int grab = 0; // from the bar's left edge to the mouse
        Mode mode = Mode::Shift;
        QList<Band> bands;
        int own = -1;   // the bar's band
        int index = -1; // its number among the band's bars
        QList<barplaces::Shown> shown;
        QList<int> startLeads, leads;
        barplaces::Target target;
        QRect marker;
    };

    GripBar *barNamed(const QString &name) const;
    QSet<QString> hiddenBars() const;
    int smallestLead() const;
    void arrange();
    void save();
    void scheduleRefit();
    QList<Band> bandsNow() const;
    void pressed(GripBar *bar, const QPoint &pos);
    void movedTo(GripBar *bar, const QPoint &pos);
    void released(GripBar *bar, const QPoint &pos);
    void beginDrag();
    void follow(const QPoint &p);
    void endDrag();
    void showLeads(const QList<int> &leads);
    barplaces::Target targetAt(const QPoint &p, QRect *marker) const;

    void putInto(GripBar *bar, SideBar *side);
    void takeOut(GripBar *bar);
    // 0.106.0: a column of its own at a pane's side or just inside the window's middle part (the drag's strips)
    barplaces::Target sideStripAt(const QPoint &p, QRect *marker) const;

    QMainWindow *m_window;
    QList<GripBar *> m_bars;
    QList<SideBar *> m_sides; // by barplaces::Edge (0.106.0)
    barplaces::Places m_standard, m_places;
    barplaces::Places m_shown;       // 0.106.2 (item 268)
    QSet<QString> m_wrapStarts;      // the toolbars that begin a row that goes on (no row of their own in m_places)
    bool m_loaded = false;           // (load() has put the toolbars in: before it nothing is arranged by a refit)
    barplaces::Places wrappedNow(QSet<QString> *starts = nullptr) const;
    QWidget *m_marker;
    QTimer *m_refitTimer;
    Drag m_drag;
    bool m_cursorSet = false, m_arranging = false, m_hinted = false;
    int m_placeEdge = -1; // 0.106.1: the edge placeChanged() last named
    QString m_hintText;
};

} // namespace qb
