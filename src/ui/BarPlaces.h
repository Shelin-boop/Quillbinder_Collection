#pragma once
#include <functional>
// Where the toolbars stand (0.91.1, the writer's request of 2026-11-13: they can be rearranged freely
// within the toolbar and format bar rows, also in sequence). The arithmetic only; no widgets here, so the rules can
// be checked one by one (tests/v0911_tests.cpp). BarDock (ui/BarDock.*) applies them to the window.
//
// The places are rows of toolbars at the window's top edge and at its bottom edge, each row in its order from the
// left. A toolbar can have free space in front of it (its lead; the adjustable separators of 0.91.0). A
// row's first toolbar has none: it starts at the window's edge.
//
// 0.105.0 (item 249): a toolbar may also stand upright at the window's left or right edge. Those edges have columns
// (listed from the window's edge inward), each in its order from the top.
//
// 0.106.0 (item 254): six more upright places, at the left and the right side of each pane (the binder, the editor, the
// inspector); they belong to the pane, wherever it stands. In every column (the window's edges too) each toolbar stands
// where it was put: a column's Slot::lead is the toolbar's top, counted from the column's top (no longer the free space in
// front of it), so the gaps stay when another toolbar moves. columnTops() says where they show.
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace qb {
namespace barplaces {

struct Slot
{
    QString name; // the toolbar's object name
    int lead = 0; // free space in front of it, in pixels (0.106.0: in a column its top, from the column's top)
    bool operator==(const Slot &o) const { return name == o.name && lead == o.lead; }
};
using Row = QList<Slot>;

// the window's edges (0.105.0: left and right) and the panes' sides (0.106.0, item 254)
enum Edge {
    Top = 0,
    Bottom = 1,
    Left = 2,
    Right = 3,
    BinderLeft = 4,
    BinderRight = 5,
    EditorLeft = 6,
    EditorRight = 7,
    InspectorLeft = 8,
    InspectorRight = 9
};
constexpr int kEdges = 10;
constexpr int kPaneEdges = 6;
inline bool isUpright(int edge) { return edge >= Left && edge < kEdges; }
inline bool isPaneEdge(int edge) { return edge >= BinderLeft && edge < kEdges; }
// a pane side's pane (0 the binder, 1 the editor, 2 the inspector) and whether it is the right side
inline int paneOf(int edge) { return (edge - BinderLeft) / 2; }
inline bool isRightSide(int edge) { return edge == Right || (isPaneEdge(edge) && (edge - BinderLeft) % 2 == 1); }
inline int paneEdge(int pane, bool right) { return BinderLeft + pane * 2 + (right ? 1 : 0); }
// the name in the settings' text and in the tests ("top", "left", "binderLeft", ...)
QString edgeName(int edge);

struct Places
{
    QList<Row> top, bottom; // the rows as they show, from the top down
    QList<Row> left, right; // 0.105.0 (item 249): the columns, from the window's edge inward, each from the top down
    QList<Row> pane[kPaneEdges]; // 0.106.0 (item 254): the panes' sides (Edge - BinderLeft), from the side's outer edge inward
    bool operator==(const Places &o) const
    {
        for (int i = 0; i < kPaneEdges; ++i)
            if (pane[i] != o.pane[i])
                return false;
        return top == o.top && bottom == o.bottom && left == o.left && right == o.right;
    }
    bool operator!=(const Places &o) const { return !(*this == o); }
};
QList<Row> &rowsAt(Places &p, int edge);
const QList<Row> &rowsAt(const Places &p, int edge);

constexpr int kMaxLead = 4000;

// Rows of names without free space (the standard places are given this way).
Places fromRows(const QList<QStringList> &topRows, const QList<QStringList> &bottomRows = {});
// One line per row: "top|mainToolbar:0 themesBar:0 searchBar:120" (what the settings keep); a column: "left|..." or
// "right|..." (0.105.0; an older version leaves such a line out and puts its toolbars back by the standard places); a
// pane's side: "binderLeft|...", "editorRight|..." (0.106.0, the same for an older version).
QStringList toText(const Places &p);
Places fromText(const QStringList &lines);
// The same for a person: "top: mainToolbar themesBar +120 searchBar / formatBar; bottom: paragraphBar".
QString describe(const Places &p);

// Whatever the text said: every toolbar of the standard places stands exactly once, none that is unknown, no empty
// row, leads between 0 and kMaxLead and none for a row's first toolbar; a column in the order of its tops. A toolbar the places do not name (one a newer
// version added) goes behind the toolbar that stands before it in the standard places.
Places normalized(const Places &p, const Places &standard);

struct Where
{
    bool found = false;
    bool bottom = false;
    int row = -1, index = -1;
    int edge = Top; // (0.105.0: an Edge; bottom is edge == Bottom)
};
Where find(const Places &p, const QString &name);

// Where a toolbar is put: into the row `row` of the top or bottom edge, in front of the toolbar `before` (at the row's
// end when that is empty or not in the row); or, with newRow, into a row of its own that becomes row number `row`.
// 0.105.0: `edge` names the left or right edge too (its columns, as rows).
struct Target
{
    bool valid = false;
    bool bottom = false;
    int row = 0;
    bool newRow = false;
    QString before;
    int edge = -1; // an Edge; -1: the top or the bottom edge as `bottom` says
    int top = -1;  // 0.106.0 (item 254): in a column, the toolbar's top (from the column's top); -1: after the column's last
    int edgeOf() const { return edge >= 0 ? edge : (bottom ? Bottom : Top); }
};
// The toolbar `name` taken out of its place and put where the target says. The toolbars after its old place close up
// by its width, and free space that was in front of it stays there (the next toolbar that shows takes it over: bars in
// `hidden` do not show). At its new place it stands straight after the toolbar before it. Rows are counted as in `p`.
Places moved(const Places &p, const QString &name, const Target &to, const QSet<QString> &hidden = {});

// 0.106.2 (item 268): the rows of the top and bottom edges as they show in a window whose rows are `rowWidth` wide: a row whose
// visible toolbars need more than that goes on in a row of its own right after it (as many as it takes), so that no toolbar is folded
// behind Qt's "»" button (at 1280 px the second row did that). `widthOf` gives what a toolbar needs (0: it does not show; it stays
// with the toolbar before it). The first toolbar of a row that goes on has no free space in front of it; the names of those toolbars
// are put into `starts`. Columns are not changed. The places kept are not changed either: only what shows.
Places wrapped(const Places &p, const std::function<int(const QString &)> &widthOf, int rowWidth, QSet<QString> *starts = nullptr);

// ---- one row as it shows: the toolbars that are visible, in order
struct Shown
{
    QString name;
    int width = 0; // what the toolbar needs for its buttons
    int lead = 0;
};

// The free space each toolbar can have in a row that is `rowWidth` wide: none for the first; when the toolbars and
// their free space need more than the row has, the free space shrinks in proportion (the toolbars keep their buttons
// as long as they can). Free space of `minLead` pixels or less is none (a toolbar cannot show so little).
QList<int> fitted(const QList<Shown> &row, int rowWidth, int minLead = 0);
// The left edges that follow from the leads (the first toolbar at 0).
QList<int> lefts(const QList<Shown> &row);

// The toolbar number `index` of the row is dragged along the row so that its left edge comes to `left` (0 = the row's
// start). It goes left as far as the toolbar before it ends, and right as far as the toolbars after it can be pushed
// together at the row's end. The others stay where they are until it touches them: free space after it is used up
// first, then they are pushed. The row's first toolbar stays. Returns the new leads of all toolbars of the row.
QList<int> shifted(const QList<Shown> &row, int rowWidth, int index, int left, int minLead = 0);

// ---- 0.106.0 (item 254): one column as it shows (Shown::width is the toolbar's height, Shown::lead its top)
// Where the toolbars stand, from the column's top: each at its own top unless the one above reaches further (then just
// below it); then, from the last one up, none past the column's end: a toolbar that would reach past it moves up as far as
// needed, and the ones above it only when it reaches them. In a column too short for all of them they start at 0.
QList<int> columnTops(const QList<Shown> &column, int columnHeight);

} // namespace barplaces
} // namespace qb
