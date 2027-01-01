#pragma once
// The tables of the story window (0.116.0, ui/StoryWindow.h): who appears where, the plot grid, and the story timeline. All three are a
// QTableView with headers that stay in view and a delegate that paints the cells; what they show comes from core/NameFinder.h and
// core/StoryBoard.h.
#include "core/NameFinder.h"
#include "core/StoryBoard.h"

#include <QAbstractTableModel>
#include <QHeaderView>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QTableView>

namespace qb {
namespace story {

// Where in the book a column (a character, a plot line) is, and where it is away for long. rows: 1 = there, 0 = not, -1 = a row that does not count
struct Course {
    enum State : char { Nothing, Between, Away };
    QList<char> state;
    QHash<int, int> label; // the row in the middle of an absence -> how long it is
    int first = -1, last = -1, count = 0, longest = 0;
};
Course courseOf(const QList<int> &rows, int awayFrom);

enum StoryRole {
    IdRole = Qt::UserRole + 1, // of the scene, object, or plot line
    ColorRole,
    NumberRole,                // the scene's place in the book (0 = a folder)
    HeadRole,                  // a folder's row
    DepthRole,
    PresenceRole,
    CountRole,
    StateRole,                 // Course::State
    AwayRole,                  // the words in the middle of an absence
    TitleRole,                 // the timeline: the scene in a cell
    ClashRole,                 // 0 none, 1 to check
    DimRole
};

// The rows of the book with one column for each object or plot line
class BookModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    using QAbstractTableModel::QAbstractTableModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    const QList<Row> &rows() const { return m_rows; }
    int rowOf(const QString &scene) const;
    int awayFrom() const { return m_away; }
    const Course &course(int column) const { return m_courses.at(column); }
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override; // (a folder's row cannot be chosen: the arrow keys go past it)

protected:
    QVariant rowHeader(int section, int role) const;
    QVariant stateData(int row, int column, int role) const; // StateRole and AwayRole
    QList<Row> m_rows;
    QList<Course> m_courses;
    int m_away = 5;
};

class AppearsModel : public BookModel
{
    Q_OBJECT
public:
    enum Order { ByCount, ByFirst, ByName };
    AppearsModel(Appearances *who, Project *project, QObject *parent = nullptr);
    // show: "" = characters and places, "*" = every category, else a category's id
    void setView(const QString &show, bool chapters, Order order, int awayFrom);
    void refresh(); // reads rows, columns and cells again; keeps the table when only cells changed
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_columns.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    const QStringList &columns() const { return m_columns; }
    Cell cellAt(int row, const QString &object) const;
    bool chapters() const { return m_chapters; }

private:
    Appearances *m_who;
    QPointer<Project> m_project;
    QString m_show;
    bool m_chapters = false;
    Order m_order = ByCount;
    QStringList m_columns;
    QHash<QString, QStringList> m_scenesOf; // a chapter -> its scenes
    QList<QList<Cell>> m_cells;             // column, row
};

class PlotModel : public BookModel
{
    Q_OBJECT
public:
    PlotModel(Appearances *who, Board *board, QObject *parent = nullptr);
    void setView(bool onlyNoted, int awayFrom);
    void refresh();
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_lines.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override;
    bool setData(const QModelIndex &i, const QVariant &v, int role) override;
    const QList<PlotLine> &lines() const { return m_lines; }

private:
    Appearances *m_who;
    Board *m_board;
    bool m_onlyNoted = false;
    QList<PlotLine> m_lines;
};

class TimeModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Rows { People, Places, Lines };
    struct Column {
        int placed = -1;     // into order(); -1 = a pause
        QString pause;       // its words
        int group = 0;       // the columns of one day
    };
    TimeModel(Appearances *who, Board *board, Project *project, QObject *parent = nullptr);
    void setView(Rows rows);
    void refresh();
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_entities.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_columns.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;
    const QList<Column> &columns() const { return m_columns; }
    const QList<Placed> &order() const { return m_order; }
    const QList<Clash> &clashList() const { return m_clashes; }
    int openClashes() const;
    QList<Row> unplaced() const { return m_unplaced; }
    int columnOf(const QString &scene) const;
    const Placed *placedAt(int column) const;
    QString dayText(int column) const;
    QString timeText(int column) const;

private:
    struct Entity {
        QString id, name;
        QColor color;
        QSet<QString> scenes;
    };
    Appearances *m_who;
    Board *m_board;
    QPointer<Project> m_project;
    Rows m_rows = People;
    QList<Entity> m_entities; // the first one: all scenes
    QList<Column> m_columns;
    QList<Placed> m_order;
    QList<Clash> m_clashes;
    QSet<QString> m_clashing; // "<scene> <object>"
    QList<Row> m_unplaced;
    QHash<QString, QString> m_titles;
};

// ---- views

// The scenes at the left (number and title), or the names of the timeline
class SideHeader : public QHeaderView
{
    Q_OBJECT
public:
    explicit SideHeader(QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setShare(double share) { m_share = share; updateGeometry(); } // of the table's width, at most

protected:
    void paintSection(QPainter *p, const QRect &r, int section) const override;

private:
    double m_share = 0.4;
};

// The names at the top: turned (who appears where), lying (the plot grid), or the days (the timeline)
class TopHeader : public QHeaderView
{
    Q_OBJECT
public:
    enum Look { Turned, Lying, DaysLook };
    explicit TopHeader(Look look, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintSection(QPainter *p, const QRect &r, int section) const override;
    QSize sectionSizeFromContents(int section) const override;

private:
    void paintDays(QPainter *p, const QRect &r, int section) const;
    Look m_look;
};

class CellDelegate : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit CellDelegate(TopHeader::Look look, QObject *parent = nullptr) : QStyledItemDelegate(parent), m_look(look) {}
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
    void setEditorData(QWidget *w, const QModelIndex &i) const override;
    void setModelData(QWidget *w, QAbstractItemModel *m, const QModelIndex &i) const override;
    void updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &i) const override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void paintAppears(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const;
    void paintPlot(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const;
    void paintTime(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const;
    TopHeader::Look m_look;
};

class StoryTable : public QTableView
{
    Q_OBJECT
public:
    explicit StoryTable(TopHeader::Look look, QWidget *parent = nullptr);
    void fitSizes();              // rows and columns from the font and the contents
    void setHint(const QString &text) { m_hint = text; viewport()->update(); } // shown while there is nothing in the table
    TopHeader *top() const { return m_top; }
    SideHeader *side() const { return m_side; }

signals:
    void sceneDropped(const QString &scene, int column); // the timeline: a scene without a date was put on a column
    void columnMenu(int column, const QPoint &globalPos);

protected:
    bool event(QEvent *e) override;
    void changeEvent(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    TopHeader::Look m_look;
    TopHeader *m_top;
    SideHeader *m_side;
    QString m_hint;
    bool m_fitting = false;
};

// the kind of data a scene is dragged with
QString sceneMime();
// on a tablet: what is tapped in `root` is at least 32 units high and wide (elsewhere it stays as it is)
void forFingers(QWidget *root);
QColor awayColor(const QPalette &pal, bool text); // the yellow of an absence, and of its words

} // namespace story
} // namespace qb
