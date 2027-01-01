#include "ui/StoryTables.h"

#include "core/Objects.h"
#include "core/Project.h"
#include "ui/Theme.h"
#include "ui/WindowCare.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QInputMethod>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QTextLayout>
#include <QTimer>
#include <QToolTip>

#include <algorithm>

namespace qb {
namespace story {

namespace {

struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};

QColor readable(const QColor &bg)
{
    const double l = 0.299 * bg.redF() + 0.587 * bg.greenF() + 0.114 * bg.blueF();
    return l > 0.6 ? QColor(Qt::black) : QColor(Qt::white);
}

QColor mixed(const QColor &a, const QColor &b, double share)
{
    return QColor::fromRgbF(float(a.redF() * (1 - share) + b.redF() * share), float(a.greenF() * (1 - share) + b.greenF() * share),
                            float(a.blueF() * (1 - share) + b.blueF() * share));
}

bool isDark(const QPalette &p) { return p.color(QPalette::Base).lightnessF() < 0.5; }

// a small warning sign (drawn: not every font has one)
void drawWarning(QPainter *p, const QRectF &r)
{
    QPainterPath t;
    t.moveTo(r.center().x(), r.top());
    t.lineTo(r.right(), r.bottom());
    t.lineTo(r.left(), r.bottom());
    t.closeSubpath();
    p->setPen(QPen(QColor(0x3a, 0x2c, 0x00), 1));
    p->setBrush(QColor(0xff, 0xcf, 0x4d));
    p->drawPath(t);
    p->setPen(QPen(QColor(0x3a, 0x2c, 0x00), qMax(1.2, r.width() / 8)));
    p->drawLine(QPointF(r.center().x(), r.top() + r.height() * 0.38), QPointF(r.center().x(), r.top() + r.height() * 0.66));
    p->drawPoint(QPointF(r.center().x(), r.top() + r.height() * 0.84));
}

void drawCheck(QPainter *p, const QRectF &r, const QColor &c)
{
    p->setPen(QPen(c, qMax(1.6, r.height() / 7), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    p->drawPolyline(QPolygonF{{r.left() + r.width() * 0.2, r.top() + r.height() * 0.55},
                              {r.left() + r.width() * 0.42, r.top() + r.height() * 0.78},
                              {r.left() + r.width() * 0.82, r.top() + r.height() * 0.25}});
}

// several lines of text in `r`, the last one cut with "..."
void drawLines(QPainter *p, const QRect &r, const QString &text, const QFontMetrics &fm)
{
    QTextLayout l(text, p->font(), p->device());
    QTextOption o;
    o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    l.setTextOption(o);
    const int most = qMax(1, r.height() / fm.lineSpacing());
    l.beginLayout();
    for (int i = 0; i < most; ++i) {
        QTextLine line = l.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(r.width());
        QString part = text.mid(line.textStart(), line.textLength());
        if (i == most - 1 && line.textStart() + line.textLength() < text.size())
            part = fm.elidedText(text.mid(line.textStart()).replace(QChar(QChar::LineSeparator), QLatin1Char(' ')), Qt::ElideRight, r.width());
        p->drawText(QPoint(r.left(), r.top() + i * fm.lineSpacing() + fm.ascent()), part.trimmed());
    }
    l.endLayout();
}

int linesNeeded(const QString &text, const QFont &f, int width)
{
    QTextLayout l(text, f);
    QTextOption o;
    o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    l.setTextOption(o);
    int n = 0;
    l.beginLayout();
    for (QTextLine line = l.createLine(); line.isValid() && n < 20; line = l.createLine()) {
        line.setLineWidth(width);
        ++n;
    }
    l.endLayout();
    return n;
}

} // namespace

QString sceneMime() { return QStringLiteral("application/x-quillbinder-story-scene"); }

void forFingers(QWidget *root)
{
    if (!windowcare::tabletMode())
        return;
    constexpr int kLeast = 32;
    for (QWidget *w : root->findChildren<QWidget *>())
        if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w)
            || (qobject_cast<QLineEdit *>(w) && !qobject_cast<QAbstractSpinBox *>(w->parentWidget()) && !qobject_cast<QComboBox *>(w->parentWidget()))) {
            if (qobject_cast<QAbstractItemView *>(w->parentWidget())) // (the corner of a table)
                continue;
            w->setMinimumHeight(qMax(w->minimumHeight(), kLeast));
            if (w->sizeHint().width() < kLeast) // (else its words say how wide it is at least)
                w->setMinimumWidth(qMax(w->minimumWidth(), kLeast));
        }
    for (QSplitter *s : root->findChildren<QSplitter *>())
        s->setHandleWidth(qMax(s->handleWidth(), 14));
}

QColor awayColor(const QPalette &pal, bool text)
{
    if (text)
        return isDark(pal) ? QColor(0xff, 0xd2, 0x77) : QColor(0x6b, 0x4a, 0x00);
    return isDark(pal) ? QColor(0x54, 0x41, 0x14) : QColor(0xff, 0xea, 0xb0);
}

Course courseOf(const QList<int> &rows, int awayFrom)
{
    Course c;
    c.state.fill(Course::Nothing, rows.size());
    int last = -1;
    for (int i = 0; i < rows.size(); ++i) {
        if (rows.at(i) != 1)
            continue;
        ++c.count;
        if (c.first < 0)
            c.first = i;
        if (last >= 0) {
            QList<int> between;
            for (int k = last + 1; k < i; ++k)
                if (rows.at(k) == 0)
                    between << k;
            const bool away = between.size() >= awayFrom;
            c.longest = qMax(c.longest, int(between.size()));
            for (int k : std::as_const(between))
                c.state[k] = away ? Course::Away : Course::Between;
            if (away)
                c.label.insert(between.at(int(between.size() - 1) / 2), int(between.size()));
        }
        last = i;
    }
    c.last = last;
    return c;
}

// ---------------------------------------------------------------- models

int BookModel::rowOf(const QString &scene) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).id == scene)
            return i;
    return -1;
}

QVariant BookModel::rowHeader(int section, int role) const
{
    if (section < 0 || section >= m_rows.size())
        return {};
    const Row &r = m_rows.at(section);
    switch (role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return r.title;
    case IdRole:
        return r.id;
    case NumberRole:
        return r.number;
    case HeadRole:
        return r.head;
    case DepthRole:
        return r.depth;
    default:
        return {};
    }
}

QVariant BookModel::headerData(int section, Qt::Orientation o, int role) const { return o == Qt::Vertical ? rowHeader(section, role) : QVariant(); }

Qt::ItemFlags BookModel::flags(const QModelIndex &i) const
{
    return i.isValid() && m_rows.at(i.row()).number > 0 ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemNeverHasChildren : Qt::ItemFlags(Qt::NoItemFlags);
}

QVariant BookModel::stateData(int row, int column, int role) const
{
    const Course &c = m_courses.at(column);
    if (role == StateRole)
        return int(c.state.value(row, Course::Nothing));
    if (role == AwayRole)
        return c.label.value(row);
    return {};
}

AppearsModel::AppearsModel(Appearances *who, Project *project, QObject *parent) : BookModel(parent), m_who(who), m_project(project) {}

void AppearsModel::setView(const QString &show, bool chapters, Order order, int awayFrom)
{
    m_show = show;
    m_chapters = chapters;
    m_order = order;
    m_away = qMax(1, awayFrom);
    refresh();
}

Cell AppearsModel::cellAt(int row, const QString &object) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    const Row &r = m_rows.at(row);
    return m_chapters ? m_who->cell(m_scenesOf.value(r.id), object) : r.number > 0 ? m_who->cell(r.id, object) : Cell();
}

void AppearsModel::refresh()
{
    if (!m_project)
        return;
    QList<Row> rows;
    m_scenesOf.clear();
    if (m_chapters) {
        for (const Row &r : m_who->rows()) {
            if (r.number == 0)
                continue;
            QStringList &scenes = m_scenesOf[r.chapter];
            if (scenes.isEmpty()) {
                Row c;
                c.id = r.chapter;
                c.title = r.title;
                for (const Row &x : m_who->rows())
                    if (x.id == r.chapter)
                        c.title = x.title;
                c.number = int(rows.size()) + 1;
                c.chapter = r.chapter;
                rows << c;
            }
            scenes << r.id;
        }
    } else {
        rows = m_who->rows();
    }
    const objects::Store *store = m_project->objects();
    struct Col {
        QString id, name;
        int count = 0, first = 0;
    };
    QList<Col> cols;
    for (const objects::Object *o : store->objects()) {
        const auto n = m_who->names().constFind(o->id);
        if (n == m_who->names().constEnd() || n->hidden)
            continue;
        if (m_show.isEmpty() ? n->kind == Kind::Thing : m_show != QLatin1String("*") && o->category != m_show)
            continue;
        Col c;
        c.id = o->id;
        c.name = o->name;
        cols << c;
    }
    QHash<QString, QList<Cell>> cells;
    const QList<Row> was = m_rows;
    m_rows = rows;
    for (Col &c : cols) {
        QList<Cell> l;
        l.reserve(rows.size());
        c.first = int(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            l << cellAt(i, c.id);
            if (l.last().isHere()) {
                ++c.count;
                c.first = qMin(c.first, i);
            }
        }
        cells.insert(c.id, l);
    }
    std::stable_sort(cols.begin(), cols.end(), [&](const Col &a, const Col &b) {
        return m_order == ByCount ? a.count > b.count : m_order == ByFirst ? a.first < b.first : false; // (the store gives them by name)
    });
    QStringList ids;
    for (const Col &c : std::as_const(cols))
        ids << c.id;
    const bool same = ids == m_columns && std::equal(was.begin(), was.end(), rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.id == b.id && a.number == b.number; });
    m_rows = was;
    if (!same)
        beginResetModel();
    m_rows = rows;
    m_columns = ids;
    m_cells.clear();
    m_courses.clear();
    for (const QString &id : std::as_const(ids)) {
        const QList<Cell> l = cells.value(id);
        QList<int> there;
        there.reserve(l.size());
        for (int i = 0; i < l.size(); ++i)
            there << (rows.at(i).number == 0 ? -1 : l.at(i).isHere() ? 1 : 0);
        m_cells << l;
        m_courses << courseOf(there, m_away);
    }
    if (!same) {
        endResetModel();
    } else if (!rows.isEmpty() && !ids.isEmpty()) {
        emit dataChanged(index(0, 0), index(int(rows.size()) - 1, int(ids.size()) - 1));
        emit headerDataChanged(Qt::Vertical, 0, int(rows.size()) - 1);
        emit headerDataChanged(Qt::Horizontal, 0, int(ids.size()) - 1);
    }
}

QVariant AppearsModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size() || i.column() >= m_columns.size())
        return {};
    const Cell c = m_cells.at(i.column()).value(i.row());
    switch (role) {
    case PresenceRole:
        return int(c.presence);
    case CountRole:
        return c.count;
    case ColorRole:
        return headerData(i.column(), Qt::Horizontal, ColorRole);
    case HeadRole:
        return m_rows.at(i.row()).number == 0;
    case StateRole:
    case AwayRole:
        return stateData(i.row(), i.column(), role);
    case Qt::ToolTipRole:
    case Qt::AccessibleTextRole: {
        if (m_rows.at(i.row()).number == 0)
            return {};
        const QString who = headerData(i.column(), Qt::Horizontal, Qt::DisplayRole).toString(), scene = m_rows.at(i.row()).title;
        switch (c.presence) {
        case Presence::Named:
            return S::tr("%1 in \"%2\": named %n time(s)", nullptr, c.count).arg(who, scene);
        case Presence::Linked:
            return S::tr("%1 in \"%2\": named on the object's sheet, not in the text").arg(who, scene);
        case Presence::Here:
            return S::tr("%1 in \"%2\": added by you").arg(who, scene);
        case Presence::Mentioned:
            return S::tr("%1 in \"%2\": only mentioned").arg(who, scene);
        case Presence::None:
            return role == Qt::ToolTipRole ? QVariant() : QVariant(S::tr("%1 in \"%2\": not there").arg(who, scene));
        }
        return {};
    }
    default:
        return {};
    }
}

QVariant AppearsModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o == Qt::Vertical)
        return rowHeader(section, role);
    const objects::Store *store = m_project ? m_project->objects() : nullptr;
    const objects::Object *x = store ? store->object(m_columns.value(section)) : nullptr;
    if (!x)
        return {};
    switch (role) {
    case Qt::DisplayRole:
        return x->name;
    case IdRole:
        return x->id;
    case ColorRole:
        return store->colorOf(*x);
    case DimRole:
        return m_courses.at(section).count == 0;
    case Qt::ToolTipRole: {
        const Course &c = m_courses.at(section);
        if (c.count == 0)
            return S::tr("%1: in no scene").arg(x->name);
        return m_chapters ? S::tr("%1: in %n chapter(s), the last one is \"%2\"", nullptr, c.count).arg(x->name, m_rows.at(c.last).title)
                          : S::tr("%1: in %n scene(s), the last one is \"%2\"", nullptr, c.count).arg(x->name, m_rows.at(c.last).title);
    }
    default:
        return {};
    }
}

PlotModel::PlotModel(Appearances *who, Board *board, QObject *parent) : BookModel(parent), m_who(who), m_board(board) {}

void PlotModel::setView(bool onlyNoted, int awayFrom)
{
    m_onlyNoted = onlyNoted;
    m_away = qMax(1, awayFrom);
    refresh();
}

void PlotModel::refresh()
{
    QList<Row> rows;
    if (m_onlyNoted) {
        for (const Row &r : m_who->rows())
            if (r.number > 0 && m_board->hasNotes(r.id))
                rows << r;
    } else {
        rows = m_who->rows();
    }
    const QList<PlotLine> lines = m_board->lines();
    const bool same = std::equal(m_rows.begin(), m_rows.end(), rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.id == b.id && a.number == b.number; })
        && std::equal(m_lines.begin(), m_lines.end(), lines.begin(), lines.end(), [](const PlotLine &a, const PlotLine &b) { return a.id == b.id; });
    if (!same)
        beginResetModel();
    m_rows = rows;
    m_lines = lines;
    m_courses.clear();
    for (const PlotLine &l : lines) {
        QList<int> there;
        // (also when only scenes with notes are shown, an absence is counted in the whole book)
        QHash<QString, int> rowOfScene;
        for (const Row &r : m_who->rows())
            there << (r.number == 0 ? -1 : m_board->note(r.id, l.id).isEmpty() ? 0 : 1);
        Course c = courseOf(there, m_away);
        if (m_onlyNoted) {
            Course short_;
            short_.count = c.count;
            short_.longest = c.longest;
            for (int i = 0; i < m_who->rows().size(); ++i)
                rowOfScene.insert(m_who->rows().at(i).id, i);
            for (int i = 0; i < rows.size(); ++i) {
                const int at = rowOfScene.value(rows.at(i).id);
                short_.state << c.state.at(at);
                if (at == c.first)
                    short_.first = i;
                if (at == c.last)
                    short_.last = i;
            }
            // the words stand in the middle of what is shown of an absence
            for (int i = 0; i < rows.size();) {
                if (short_.state.at(i) != Course::Away) {
                    ++i;
                    continue;
                }
                int to = i;
                while (to + 1 < rows.size() && short_.state.at(to + 1) == Course::Away)
                    ++to;
                int missing = 0;
                const int a = rowOfScene.value(rows.at(i).id);
                for (auto it = c.label.begin(); it != c.label.end(); ++it)
                    if (std::abs(it.key() - a) <= it.value() * 2 && (missing == 0 || std::abs(it.key() - a) < std::abs(missing - a)))
                        missing = it.key();
                short_.label.insert((i + to) / 2, c.label.value(missing));
                i = to + 1;
            }
            c = short_;
        }
        m_courses << c;
    }
    if (!same) {
        endResetModel();
    } else if (!rows.isEmpty() && !lines.isEmpty()) {
        emit dataChanged(index(0, 0), index(int(rows.size()) - 1, int(lines.size()) - 1));
        emit headerDataChanged(Qt::Vertical, 0, int(rows.size()) - 1);
        emit headerDataChanged(Qt::Horizontal, 0, int(lines.size()) - 1);
    }
}

QVariant PlotModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size() || i.column() >= m_lines.size())
        return {};
    const Row &r = m_rows.at(i.row());
    const PlotLine &l = m_lines.at(i.column());
    switch (role) {
    case Qt::DisplayRole:
    case Qt::EditRole:
        return r.number > 0 ? m_board->note(r.id, l.id) : QVariant();
    case Qt::ToolTipRole:
        return r.number > 0 && !m_board->note(r.id, l.id).isEmpty() ? QVariant(m_board->note(r.id, l.id)) : QVariant();
    case Qt::AccessibleTextRole:
        return r.number > 0 ? S::tr("%1 in \"%2\": %3", "a plot line, a scene, the note").arg(l.name, r.title, m_board->note(r.id, l.id)) : QVariant();
    case ColorRole:
        return l.color;
    case HeadRole:
        return r.number == 0;
    case StateRole:
    case AwayRole:
        return stateData(i.row(), i.column(), role);
    default:
        return {};
    }
}

QVariant PlotModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o == Qt::Vertical)
        return rowHeader(section, role);
    if (section < 0 || section >= m_lines.size())
        return {};
    const PlotLine &l = m_lines.at(section);
    switch (role) {
    case Qt::DisplayRole:
        return l.name;
    case IdRole:
        return l.id;
    case ColorRole:
        return l.color;
    case Qt::ToolTipRole: {
        const Course &c = m_courses.at(section);
        QString t = l.name;
        if (!l.about.isEmpty())
            t += QLatin1Char('\n') + l.about;
        if (c.count == 0)
            return t + QLatin1Char('\n') + S::tr("In no scene yet");
        return t + QLatin1Char('\n') + S::tr("In %n scene(s), the last one is \"%1\"", nullptr, c.count).arg(c.last >= 0 ? m_rows.at(c.last).title : QString());
    }
    default:
        return {};
    }
}

Qt::ItemFlags PlotModel::flags(const QModelIndex &i) const
{
    Qt::ItemFlags f = BookModel::flags(i);
    if (i.isValid() && m_rows.at(i.row()).number > 0 && m_board->canChange(Part::Plot, m_rows.at(i.row()).id))
        f |= Qt::ItemIsEditable;
    return f;
}

bool PlotModel::setData(const QModelIndex &i, const QVariant &v, int role)
{
    // (whether the cell may be changed was asked before the typing began: what was typed is never thrown away here. What a host does not take
    // is kept as a draft by Live Sync.)
    if (role != Qt::EditRole || !i.isValid() || m_rows.at(i.row()).number == 0)
        return false;
    m_board->setNote(m_rows.at(i.row()).id, m_lines.at(i.column()).id, v.toString());
    return true;
}

TimeModel::TimeModel(Appearances *who, Board *board, Project *project, QObject *parent)
    : QAbstractTableModel(parent), m_who(who), m_board(board), m_project(project)
{
}

void TimeModel::setView(Rows rows)
{
    m_rows = rows;
    refresh();
}

void TimeModel::refresh()
{
    if (!m_project)
        return;
    const QList<Row> &rows = m_who->rows();
    const QList<Placed> order = storyOrder(rows, *m_board);
    const Calendar cal = m_board->calendar();
    QSet<QString> placed;
    QList<Column> columns;
    int group = 0;
    for (int i = 0; i < order.size(); ++i) {
        placed.insert(order.at(i).scene);
        if (i > 0 && order.at(i).day != order.at(i - 1).day) {
            ++group;
            if (const qint64 d = order.at(i).day - order.at(i - 1).day; d > 1) {
                Column pause;
                pause.pause = cal.gapText(d);
                pause.group = -1;
                columns << pause;
            }
        }
        Column c;
        c.placed = i;
        c.group = group;
        columns << c;
    }
    QList<Row> unplaced;
    QHash<QString, QString> titles;
    for (const Row &r : rows)
        if (r.number > 0) {
            titles.insert(r.id, r.title);
            if (!placed.contains(r.id))
                unplaced << r;
        }
    QHash<QString, QStringList> people, places;
    for (const Placed &p : order) {
        people.insert(p.scene, m_who->present(p.scene, Kind::Person));
        places.insert(p.scene, m_who->present(p.scene, Kind::Place));
    }
    QList<Entity> entities;
    Entity all;
    all.name = S::tr("All scenes");
    all.scenes = placed;
    entities << all;
    if (m_rows == Lines) {
        for (const PlotLine &l : m_board->lines()) {
            Entity e;
            e.id = l.id;
            e.name = l.name;
            e.color = l.color;
            for (const Placed &p : order)
                if (!m_board->note(p.scene, l.id).isEmpty())
                    e.scenes.insert(p.scene);
            entities << e;
        }
    } else {
        QHash<QString, Entity> found;
        for (const Placed &p : order)
            for (const QString &id : m_rows == Places ? places.value(p.scene) : people.value(p.scene))
                found[id].scenes.insert(p.scene);
        QList<Entity> l;
        const objects::Store *store = m_project->objects();
        for (auto it = found.begin(); it != found.end(); ++it)
            if (const objects::Object *o = store->object(it.key())) {
                it->id = o->id;
                it->name = o->name;
                it->color = store->colorOf(*o);
                l << *it;
            }
        std::sort(l.begin(), l.end(), [](const Entity &a, const Entity &b) {
            return a.scenes.size() != b.scenes.size() ? a.scenes.size() > b.scenes.size() : QString::localeAwareCompare(a.name, b.name) < 0;
        });
        entities << l;
    }
    const QList<Clash> clashing = clashes(
        order, *m_board, [&](const QString &s) { return people.value(s); }, [&](const QString &s) { return places.value(s); },
        [this](const QString &a, const QString &b) { return m_who->near(a, b); });
    const bool same = m_order.size() == order.size() && m_columns.size() == columns.size() && m_entities.size() == entities.size()
        && std::equal(order.begin(), order.end(), m_order.begin(), [](const Placed &a, const Placed &b) { return a.scene == b.scene; })
        && std::equal(entities.begin(), entities.end(), m_entities.begin(), [](const Entity &a, const Entity &b) { return a.id == b.id; });
    if (!same)
        beginResetModel();
    m_order = order;
    m_columns = columns;
    m_entities = entities;
    m_clashes = clashing;
    m_clashing.clear();
    for (const Clash &c : clashing)
        if (!c.fine)
            for (const QString &s : {c.a, c.b}) {
                m_clashing.insert(s + QLatin1Char(' ') + c.object);
                m_clashing.insert(s + QLatin1Char(' '));
            }
    m_unplaced = unplaced;
    m_titles = titles;
    if (!same) {
        endResetModel();
    } else if (!columns.isEmpty()) {
        emit dataChanged(index(0, 0), index(int(entities.size()) - 1, int(columns.size()) - 1));
        emit headerDataChanged(Qt::Horizontal, 0, int(columns.size()) - 1);
        emit headerDataChanged(Qt::Vertical, 0, int(entities.size()) - 1);
    }
}

int TimeModel::openClashes() const
{
    return int(std::count_if(m_clashes.begin(), m_clashes.end(), [](const Clash &c) { return !c.fine; }));
}

int TimeModel::columnOf(const QString &scene) const
{
    for (int i = 0; i < m_columns.size(); ++i)
        if (const Placed *p = placedAt(i); p && p->scene == scene)
            return i;
    return -1;
}

const Placed *TimeModel::placedAt(int column) const
{
    if (column < 0 || column >= m_columns.size() || m_columns.at(column).placed < 0)
        return nullptr;
    return &m_order.at(m_columns.at(column).placed);
}

QString TimeModel::dayText(int column) const
{
    const Placed *p = placedAt(column);
    return p ? m_board->calendar().dateText(m_board->time(p->scene).when) : QString();
}

QString TimeModel::timeText(int column) const
{
    const Placed *p = placedAt(column);
    return p ? m_board->calendar().timeText(m_board->time(p->scene).when) : QString();
}

QVariant TimeModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_entities.size() || i.column() >= m_columns.size())
        return {};
    const Placed *p = placedAt(i.column());
    const Entity &e = m_entities.at(i.row());
    if (!p) {
        if (role == HeadRole)
            return true;
        if (role == AwayRole)
            return i.row() == (m_entities.size() > 1 ? 1 : 0) ? m_columns.at(i.column()).pause : QString();
        return role == Qt::ToolTipRole ? QVariant(m_columns.at(i.column()).pause) : QVariant();
    }
    if (role == IdRole)
        return p->scene;
    if (!e.scenes.contains(p->scene))
        return {};
    switch (role) {
    case TitleRole:
        return m_titles.value(p->scene);
    case ColorRole:
        return e.color;
    case ClashRole:
        return m_rows == People && m_clashing.contains(p->scene + QLatin1Char(' ') + e.id) ? 1 : 0;
    case Qt::ToolTipRole:
    case Qt::AccessibleTextRole: {
        const SceneTime t = m_board->time(p->scene);
        const Calendar cal = m_board->calendar();
        QString when = cal.dateText(t.when, true);
        if (const QString time = cal.timeText(t.when); !time.isEmpty())
            when += QStringLiteral(", ") + time;
        return S::tr("%1: \"%2\", scene %3 of the book, %4", "a name, a scene, its number, its date").arg(e.name, m_titles.value(p->scene)).arg(p->number).arg(when);
    }
    default:
        return {};
    }
}

QVariant TimeModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o == Qt::Vertical) {
        if (section < 0 || section >= m_entities.size())
            return {};
        const Entity &e = m_entities.at(section);
        switch (role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole:
            return e.name;
        case IdRole:
            return e.id;
        case ColorRole:
            return e.color;
        case NumberRole:
            return -1;
        default:
            return {};
        }
    }
    const Placed *p = placedAt(section);
    if (!p)
        return role == HeadRole ? QVariant(true) : QVariant();
    switch (role) {
    case Qt::DisplayRole:
        return dayText(section);
    case IdRole:
        return p->scene;
    case NumberRole:
        return p->number;
    case StateRole:
        return int(p->told);
    case Qt::ToolTipRole: {
        QString t = S::tr("Scene %1 of the book: \"%2\"").arg(p->number).arg(m_titles.value(p->scene));
        if (p->told == Told::Back)
            t += QLatin1Char('\n') + S::tr("A look back: the book tells it later than it happens");
        else if (p->told == Told::Ahead)
            t += QLatin1Char('\n') + S::tr("A look ahead: the book tells it before its time");
        return t;
    }
    default:
        return {};
    }
}

// ---------------------------------------------------------------- headers

SideHeader::SideHeader(QWidget *parent) : QHeaderView(Qt::Vertical, parent)
{
    setObjectName(QStringLiteral("storySide"));
    setSectionsClickable(true);
    setHighlightSections(false);
    setSectionResizeMode(QHeaderView::Fixed);
}

QSize SideHeader::sizeHint() const
{
    const QFontMetrics fm(font());
    int w = fm.height() * 7;
    if (model())
        for (int i = 0; i < qMin(model()->rowCount(), 3000); ++i) {
            const int depth = model()->headerData(i, Qt::Vertical, DepthRole).toInt();
            w = qMax(w, fm.horizontalAdvance(model()->headerData(i, Qt::Vertical, Qt::DisplayRole).toString()) + fm.height() * 3 + qMin(depth, 4) * fm.height() / 2);
        }
    const int most = parentWidget() ? int(parentWidget()->width() * m_share) : 300;
    return QSize(qBound(fm.height() * 5, w, qMax(fm.height() * 5, qMin(most, fm.height() * 17))), QHeaderView::sizeHint().height());
}

void SideHeader::paintSection(QPainter *p, const QRect &r, int section) const
{
    if (!r.isValid() || !model())
        return;
    p->save();
    const QPalette pal = palette();
    const int number = model()->headerData(section, Qt::Vertical, NumberRole).toInt();
    const bool head = model()->headerData(section, Qt::Vertical, HeadRole).toBool();
    const int depth = model()->headerData(section, Qt::Vertical, DepthRole).toInt();
    const QColor color = model()->headerData(section, Qt::Vertical, ColorRole).value<QColor>();
    const auto *table = qobject_cast<const QTableView *>(parentWidget());
    const bool chosen = number != 0 && table && table->currentIndex().isValid() && table->currentIndex().row() == section && number > 0;
    QColor bg = number == 0 ? pal.color(QPalette::AlternateBase) : pal.color(QPalette::Base);
    if (chosen)
        bg = mixed(bg, pal.color(QPalette::Highlight), 0.35);
    p->fillRect(r, bg);
    p->setPen(pal.color(QPalette::Mid));
    p->drawLine(r.bottomLeft(), r.bottomRight());
    p->drawLine(r.topRight(), r.bottomRight());
    QFont f = font();
    f.setBold(head || number < 0);
    p->setFont(f);
    const QFontMetrics fm(f);
    int x = r.left() + fm.height() / 2;
    if (number > 0) {
        p->setPen(mixed(pal.color(QPalette::Text), bg, 0.45));
        p->drawText(QRect(x, r.top(), fm.height() * 2, r.height()), Qt::AlignVCenter | Qt::AlignLeft, QString::number(number));
        x += fm.horizontalAdvance(QStringLiteral("000")) + fm.height() / 3;
    } else if (number < 0) {
        if (color.isValid()) {
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(color);
            const int d = fm.height() * 6 / 10;
            p->drawEllipse(QRect(x, r.center().y() - d / 2, d, d));
        }
        x += fm.height();
    } else {
        x += qMin(depth, 4) * fm.height() / 2;
    }
    p->setPen(pal.color(QPalette::Text));
    const QRect t(x, r.top(), r.right() - x - 4, r.height());
    p->drawText(t, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(model()->headerData(section, Qt::Vertical, Qt::DisplayRole).toString(), Qt::ElideRight, t.width()));
    p->restore();
}

TopHeader::TopHeader(Look look, QWidget *parent) : QHeaderView(Qt::Horizontal, parent), m_look(look)
{
    setObjectName(QStringLiteral("storyTop"));
    setSectionsClickable(true);
    setHighlightSections(false);
    setSectionResizeMode(look == Lying ? QHeaderView::Interactive : QHeaderView::Fixed);
    setMinimumSectionSize(16);
}

QSize TopHeader::sizeHint() const
{
    const QFontMetrics fm(font());
    int h = fm.height() * 2 + 8;
    if (m_look == Turned) {
        QFont b = font();
        b.setBold(true);
        const QFontMetrics bm(b);
        h = bm.height() * 4;
        if (model())
            for (int i = 0; i < model()->columnCount(); ++i)
                h = qMax(h, bm.horizontalAdvance(model()->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString()) + 22);
        h = qMin(h, bm.height() * 9);
    } else if (m_look == DaysLook) {
        h = fm.height() * 4 + 22;
    }
    return QSize(QHeaderView::sizeHint().width(), h);
}

QSize TopHeader::sectionSizeFromContents(int section) const { return QSize(sectionSize(section), sizeHint().height()); }

void TopHeader::paintDays(QPainter *p, const QRect &r, int section) const
{
    const auto *m = qobject_cast<const TimeModel *>(model());
    if (!m || section >= m->columns().size())
        return;
    const QPalette pal = palette();
    const QFontMetrics fm(font());
    const QColor base = pal.color(QPalette::Base);
    p->fillRect(r, base);
    const TimeModel::Column &c = m->columns().at(section);
    if (c.placed < 0) {
        p->fillRect(r, QBrush(pal.color(QPalette::Mid), Qt::BDiagPattern));
        return;
    }
    // the day stands once above all of its scenes, and stays in view while they are
    int from = section, to = section;
    while (from > 0 && m->columns().at(from - 1).group == c.group)
        --from;
    while (to + 1 < m->columns().size() && m->columns().at(to + 1).group == c.group)
        ++to;
    const int dayHeight = fm.height() + 10, left = sectionViewportPosition(from), right = sectionViewportPosition(to) + sectionSize(to);
    const QRect day(r.left(), r.top(), r.width(), dayHeight);
    p->fillRect(day, pal.color(QPalette::Button));
    p->save();
    p->setClipRect(day);
    QFont b = font();
    b.setBold(true);
    p->setFont(b);
    p->setPen(pal.color(QPalette::ButtonText));
    const int x = qMax(0, left) + 8;
    p->drawText(QRect(x, r.top(), right - x - 4, dayHeight), Qt::AlignVCenter | Qt::AlignLeft,
                QFontMetrics(b).elidedText(m->dayText(from), Qt::ElideRight, right - x - 4));
    p->restore();
    p->setPen(pal.color(QPalette::Mid));
    p->drawLine(r.left(), r.top() + (section == from ? 0 : dayHeight), r.left(), r.bottom());
    p->drawLine(r.bottomLeft(), r.bottomRight());
    p->setFont(font());
    p->setPen(mixed(pal.color(QPalette::Text), base, 0.35));
    const QRect time(r.left() + 8, r.top() + dayHeight + 2, r.width() - 10, fm.height() + 2);
    p->drawText(time, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(m->timeText(section), Qt::ElideRight, time.width()));
    // the place in the book
    const Placed *placed = m->placedAt(section);
    const QString n = QString::number(placed->number);
    const int ph = fm.height() + 4, arrow = placed->told == Told::InOrder ? 0 : fm.height() * 7 / 10;
    const QRect pill(r.left() + 7, time.bottom() + 3, qMax(ph, fm.horizontalAdvance(n) + 14 + (arrow ? arrow + 3 : 0)), ph);
    p->setRenderHint(QPainter::Antialiasing);
    const QColor bg = placed->told == Told::InOrder ? mixed(base, pal.color(QPalette::Text), 0.2) : QColor(0x8a, 0x5a, 0x00);
    p->setPen(Qt::NoPen);
    p->setBrush(bg);
    p->drawRoundedRect(pill, ph / 2.0, ph / 2.0);
    p->setPen(placed->told == Told::InOrder ? pal.color(QPalette::Text) : QColor(Qt::white));
    if (arrow) {
        const QRectF a(pill.left() + 7, pill.center().y() - arrow / 2.0 + 0.5, arrow, arrow);
        QPainterPath t;
        const bool back = placed->told == Told::Back;
        t.moveTo(back ? a.left() : a.right(), a.center().y());
        t.lineTo(back ? a.right() : a.left(), a.top());
        t.lineTo(back ? a.right() : a.left(), a.bottom());
        t.closeSubpath();
        p->fillPath(t, QColor(Qt::white));
    }
    p->drawText(pill.adjusted(arrow ? arrow + 8 : 0, 0, arrow ? -4 : 0, 0), Qt::AlignCenter, n);
}

void TopHeader::paintSection(QPainter *p, const QRect &r, int section) const
{
    if (!r.isValid() || !model())
        return;
    p->save();
    if (m_look == DaysLook) {
        paintDays(p, r, section);
        p->restore();
        return;
    }
    const QPalette pal = palette();
    const QColor color = model()->headerData(section, Qt::Horizontal, ColorRole).value<QColor>();
    const QString name = model()->headerData(section, Qt::Horizontal, Qt::DisplayRole).toString();
    const auto *table = qobject_cast<const QTableView *>(parentWidget());
    const bool chosen = table && table->currentIndex().isValid() && table->currentIndex().column() == section;
    QColor bg = pal.color(QPalette::Base);
    if (chosen)
        bg = mixed(bg, pal.color(QPalette::Highlight), 0.35);
    p->fillRect(r, bg);
    p->setPen(pal.color(QPalette::Mid));
    p->drawLine(r.topRight(), r.bottomRight());
    p->drawLine(r.bottomLeft(), r.bottomRight());
    if (color.isValid())
        p->fillRect(QRect(r.left(), r.top(), r.width() - 1, 4), color);
    QFont f = font();
    const bool dim = model()->headerData(section, Qt::Horizontal, DimRole).toBool();
    f.setBold(!dim);
    p->setFont(f);
    const QFontMetrics fm(f);
    p->setPen(dim ? mixed(pal.color(QPalette::Text), bg, 0.45) : pal.color(QPalette::Text));
    if (m_look == Turned) {
        p->translate(r.left() + r.width() / 2, r.bottom() - 7);
        p->rotate(-90);
        const int room = r.height() - 18;
        p->drawText(QRect(0, -fm.height() / 2, room, fm.height()), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(name, Qt::ElideRight, room));
    } else {
        // the small arrow: a click opens the column's menu
        const int a = fm.height() / 2;
        QPainterPath t;
        const QPointF c(r.right() - a - 6, r.top() + r.height() / 2.0 + 2);
        t.moveTo(c.x() - a / 2.0, c.y() - a / 4.0);
        t.lineTo(c.x() + a / 2.0, c.y() - a / 4.0);
        t.lineTo(c.x(), c.y() + a / 3.0);
        t.closeSubpath();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillPath(t, mixed(pal.color(QPalette::Text), bg, 0.35));
        drawLines(p, r.adjusted(10, r.height() > 2 * fm.lineSpacing() + 6 ? (r.height() - qMin(2, linesNeeded(name, f, r.width() - 26 - a)) * fm.lineSpacing()) / 2 + 2 : 4,
                                -(16 + a), 0),
                  name, fm);
    }
    p->restore();
}

// ---------------------------------------------------------------- cells

static void paintAway(QPainter *p, const QRect &r, const QPalette &pal, const QString &words)
{
    p->fillRect(r, awayColor(pal, false));
    if (words.isEmpty())
        return;
    p->setPen(awayColor(pal, true));
    const QFontMetrics fm(p->font());
    if (fm.horizontalAdvance(words) <= r.width() - 2)
        p->drawText(r, Qt::AlignCenter, words);
    else
        p->drawText(r, Qt::AlignCenter, words.section(QLatin1Char(' '), 0, 0));
}

static void paintGround(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i)
{
    const auto *table = qobject_cast<const QTableView *>(o.widget);
    const QModelIndex cur = table ? table->currentIndex() : QModelIndex();
    QColor bg = o.palette.color(QPalette::Base);
    if (i.data(HeadRole).toBool())
        bg = o.palette.color(QPalette::AlternateBase);
    else if (cur.isValid() && cur.row() == i.row() && !qobject_cast<const TimeModel *>(i.model()))
        bg = mixed(bg, o.palette.color(QPalette::Highlight), 0.18);
    p->fillRect(o.rect, bg);
}

static void paintFrame(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i)
{
    const auto *table = qobject_cast<const QTableView *>(o.widget);
    p->setRenderHint(QPainter::Antialiasing, false);
    if (!i.data(HeadRole).toBool()) {
        p->setPen(mixed(o.palette.color(QPalette::Base), o.palette.color(QPalette::Mid), 0.6));
        p->drawLine(o.rect.topRight(), o.rect.bottomRight());
        p->drawLine(o.rect.bottomLeft(), o.rect.bottomRight());
    }
    if (table && table->currentIndex() == i) {
        p->setPen(QPen(o.palette.color(QPalette::Highlight), 2));
        p->setBrush(Qt::NoBrush);
        p->drawRect(o.rect.adjusted(1, 1, -2, -2));
    }
}

void CellDelegate::paintAppears(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const
{
    paintGround(p, o, i);
    if (!i.data(HeadRole).toBool()) {
        const QColor color = i.data(ColorRole).value<QColor>();
        const auto presence = Presence(i.data(PresenceRole).toInt());
        const int state = i.data(StateRole).toInt();
        const QFontMetrics fm(p->font());
        const int h = qMin(o.rect.height() - 6, fm.height() + 4);
        const QRectF pill(o.rect.center().x() - qMin(o.rect.width() - 8, h * 2) / 2.0 + 0.5, o.rect.center().y() - h / 2.0 + 0.5, qMin(o.rect.width() - 8, h * 2), h);
        if (state == Course::Away)
            paintAway(p, o.rect, o.palette, i.data(AwayRole).toInt() > 0 ? QString::number(i.data(AwayRole).toInt()) : QString());
        p->setRenderHint(QPainter::Antialiasing);
        if (presence == Presence::Named || presence == Presence::Here || presence == Presence::Linked) {
            p->setPen(Qt::NoPen);
            p->setBrush(color);
            p->drawRoundedRect(pill, h / 2.0, h / 2.0);
            if (presence == Presence::Named) {
                QFont f = p->font();
                f.setBold(true);
                p->setFont(f);
                p->setPen(readable(color));
                p->drawText(pill, Qt::AlignCenter, QString::number(i.data(CountRole).toInt()));
            } else {
                drawCheck(p, QRectF(pill.center().x() - h / 2.0, pill.top() + 1, h, h - 2), readable(color));
            }
        } else if (presence == Presence::Mentioned) {
            const double d = h * 0.6;
            p->setPen(QPen(mixed(color, o.palette.color(QPalette::Text), 0.25), 2));
            p->setBrush(Qt::NoBrush);
            p->drawEllipse(QRectF(pill.center().x() - d / 2, pill.center().y() - d / 2, d, d));
        } else if (state == Course::Between) {
            p->fillRect(QRectF(o.rect.center().x(), o.rect.top(), 2, o.rect.height()), mixed(o.palette.color(QPalette::Base), color, 0.6));
        }
    }
    paintFrame(p, o, i);
}

void CellDelegate::paintPlot(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const
{
    paintGround(p, o, i);
    if (!i.data(HeadRole).toBool()) {
        const QColor color = i.data(ColorRole).value<QColor>();
        const QString note = i.data(Qt::DisplayRole).toString();
        const int state = i.data(StateRole).toInt();
        const QFontMetrics fm(p->font());
        const int bar = 4;
        if (!note.isEmpty()) {
            const QColor bg = mixed(o.palette.color(QPalette::Base), color, 0.24);
            p->fillRect(o.rect, bg);
            p->fillRect(QRect(o.rect.left(), o.rect.top(), bar, o.rect.height()), color);
            p->setPen(o.palette.color(QPalette::Text));
            const QRect r = o.rect.adjusted(bar + 6, 3, -5, -3);
            const int lines = qMin(linesNeeded(note, p->font(), r.width()), qMax(1, r.height() / fm.lineSpacing()));
            drawLines(p, r.adjusted(0, (r.height() - lines * fm.lineSpacing()) / 2, 0, 0), note, fm);
        } else if (state == Course::Away) {
            const int n = i.data(AwayRole).toInt();
            paintAway(p, o.rect, o.palette, n > 0 ? S::tr("dropped for %n scene(s)", nullptr, n) : QString());
        } else if (state == Course::Between) {
            p->fillRect(QRect(o.rect.left(), o.rect.top(), 3, o.rect.height()), mixed(o.palette.color(QPalette::Base), color, 0.6));
        }
    }
    paintFrame(p, o, i);
}

void CellDelegate::paintTime(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const
{
    const QFontMetrics fm(p->font());
    if (i.data(HeadRole).toBool()) { // a pause
        p->fillRect(o.rect, o.palette.color(QPalette::Base));
        p->fillRect(o.rect, QBrush(mixed(o.palette.color(QPalette::Base), o.palette.color(QPalette::Mid), 0.7), Qt::BDiagPattern));
        if (const QString t = i.data(AwayRole).toString(); !t.isEmpty()) {
            p->setPen(awayColor(o.palette, true));
            const QRect words = o.rect.adjusted(1, 0, -1, 0);
            const QRect need = fm.boundingRect(words, Qt::AlignCenter | Qt::TextWordWrap, t);
            p->fillRect(need.adjusted(-2, -1, 2, 1), o.palette.color(QPalette::Base));
            p->drawText(words, Qt::AlignCenter | Qt::TextWordWrap, t);
        }
        return;
    }
    p->fillRect(o.rect, o.palette.color(QPalette::Base));
    const auto *table = qobject_cast<const QTableView *>(o.widget);
    const bool inColumn = table && table->currentIndex().isValid() && table->currentIndex().column() == i.column();
    if (inColumn)
        p->fillRect(o.rect, mixed(o.palette.color(QPalette::Base), o.palette.color(QPalette::Highlight), 0.18));
    p->setPen(mixed(o.palette.color(QPalette::Base), o.palette.color(QPalette::Mid), 0.6));
    p->drawLine(o.rect.topLeft(), o.rect.bottomLeft());
    p->drawLine(o.rect.bottomLeft(), o.rect.bottomRight());
    const QString title = i.data(TitleRole).toString();
    if (title.isNull())
        return;
    QColor color = i.data(ColorRole).value<QColor>();
    if (!color.isValid())
        color = mixed(o.palette.color(QPalette::Base), o.palette.color(QPalette::Text), 0.22);
    const QRect box = o.rect.adjusted(4, 4, -3, -4);
    const bool clash = i.data(ClashRole).toInt() > 0, current = table && table->currentIndex() == i;
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(current ? QPen(o.palette.color(QPalette::Highlight), 3) : clash ? QPen(QColor(0xff, 0xcf, 0x4d), 2.5) : QPen(Qt::NoPen));
    p->setBrush(color);
    p->drawRoundedRect(box, 5, 5);
    p->setPen(readable(color));
    QRect text = box.adjusted(6, 4, -5, -3);
    if (clash) {
        const int s = fm.height() * 8 / 10;
        drawWarning(p, QRectF(box.right() - s - 4, box.bottom() - s - 4, s, s));
        p->setPen(readable(color));
    }
    drawLines(p, text, title, fm);
}

void CellDelegate::paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const
{
    p->save();
    p->setClipRect(o.rect);
    p->setFont(o.font);
    if (m_look == TopHeader::Turned)
        paintAppears(p, o, i);
    else if (m_look == TopHeader::Lying)
        paintPlot(p, o, i);
    else
        paintTime(p, o, i);
    p->restore();
}

QWidget *CellDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const
{
    auto *e = new QPlainTextEdit(parent);
    e->setObjectName(QStringLiteral("plotCellEditor"));
    e->setTabChangesFocus(false);
    e->setFrameShape(QFrame::Box);
    e->setPlaceholderText(S::tr("What happens here for this plot line"));
#ifdef Q_OS_ANDROID
    // (Qt brings the on-screen keyboard for a tap into a field. This one opens when the tap is over; off: a real keyboard is in use)
    QTimer::singleShot(0, e, [e] {
        if (e->hasFocus() && qApp->autoSipEnabled())
            QGuiApplication::inputMethod()->show();
    });
#endif
    return e;
}

void CellDelegate::setEditorData(QWidget *w, const QModelIndex &i) const
{
    if (auto *e = qobject_cast<QPlainTextEdit *>(w); e && e->toPlainText().isEmpty()) { // (a change from elsewhere never replaces what is being typed)
        e->setPlainText(i.data(Qt::EditRole).toString());
        e->setProperty("before", i.data(Qt::EditRole));
        e->moveCursor(QTextCursor::End);
    }
}

void CellDelegate::setModelData(QWidget *w, QAbstractItemModel *m, const QModelIndex &i) const
{
    if (auto *e = qobject_cast<QPlainTextEdit *>(w))
        m->setData(i, noteOfBoth(e->property("before").toString(), e->toPlainText(), i.data(Qt::EditRole).toString()), Qt::EditRole);
}

void CellDelegate::updateEditorGeometry(QWidget *w, const QStyleOptionViewItem &o, const QModelIndex &) const
{
    QRect r = o.rect;
    r.setHeight(qMax(r.height(), QFontMetrics(w->font()).lineSpacing() * 4 + 12));
    if (const QWidget *view = w->parentWidget()) { // (all of it stays in view)
        r.moveBottom(qMin(r.bottom(), view->height() - 1));
        r.moveTop(qMax(0, r.top()));
        r.moveRight(qMin(r.right(), view->width() - 1));
        r.moveLeft(qMax(0, r.left()));
    }
    w->setGeometry(r);
}

bool CellDelegate::eventFilter(QObject *o, QEvent *e)
{
    // Enter ends the note, Shift+Enter begins a new line in it
    if (e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        auto *w = qobject_cast<QPlainTextEdit *>(o);
        if (w && (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter)) {
            if (k->modifiers() & Qt::ShiftModifier) {
                w->insertPlainText(QStringLiteral("\n"));
            } else {
                emit commitData(w);
                emit closeEditor(w, QAbstractItemDelegate::SubmitModelCache);
            }
            return true;
        }
        if (w && (k->key() == Qt::Key_Tab || k->key() == Qt::Key_Backtab)) { // (on to the next cell, as in any table)
            emit commitData(w);
            emit closeEditor(w, k->key() == Qt::Key_Tab ? QAbstractItemDelegate::EditNextItem : QAbstractItemDelegate::EditPreviousItem);
            return true;
        }
    }
    return QStyledItemDelegate::eventFilter(o, e);
}

// ---------------------------------------------------------------- the table

StoryTable::StoryTable(TopHeader::Look look, QWidget *parent) : QTableView(parent), m_look(look)
{
    m_top = new TopHeader(look, this);
    m_side = new SideHeader(this);
    setHorizontalHeader(m_top);
    setVerticalHeader(m_side);
    setItemDelegate(new CellDelegate(look, this));
    setShowGrid(false);
    setCornerButtonEnabled(false);
    if (auto *corner = findChild<QAbstractButton *>(QString(), Qt::FindDirectChildrenOnly))
        corner->setStyleSheet(QStringLiteral("QAbstractButton { border: none; background: transparent; }")); // (it stands for nothing here)
    setSelectionMode(QAbstractItemView::SingleSelection);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setEditTriggers(look == TopHeader::Lying ? QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed
                                             : QAbstractItemView::NoEditTriggers);
    setTabKeyNavigation(false);
    setContextMenuPolicy(Qt::CustomContextMenu);
    if (look == TopHeader::DaysLook)
        setAcceptDrops(true);
    if (look == TopHeader::Lying)
        connect(m_top, &QHeaderView::sectionClicked, this, [this](int column) {
            emit columnMenu(column, m_top->viewport()->mapToGlobal(QPoint(m_top->sectionViewportPosition(column) + 8, m_top->height())));
        });
    connect(&theme::Notifier::instance(), &theme::Notifier::changed, this, [this] {
        viewport()->update();
        m_top->viewport()->update();
        m_side->viewport()->update();
    });
}

void StoryTable::fitSizes()
{
    if (!model() || m_fitting)
        return;
    m_fitting = true;
    const QFontMetrics fm(font());
    const int columns = model()->columnCount(), rows = model()->rowCount();
    if (m_look == TopHeader::Turned) {
        m_top->setDefaultSectionSize(qMax(36, fm.height() * 5 / 2));
        m_side->setDefaultSectionSize(qMax(windowcare::tabletMode() ? 32 : 26, fm.height() + 12));
    } else if (m_look == TopHeader::DaysLook) {
        m_side->setDefaultSectionSize(fm.lineSpacing() * 3 + 18);
        // (a day with one scene is as wide as its date, "28 Frostmoon 412")
        QFont bold = font();
        bold.setBold(true);
        const QFontMetrics fb(bold);
        const auto *days = qobject_cast<const TimeModel *>(model());
        for (int i = 0; i < columns; ++i) {
            int width = model()->headerData(i, Qt::Horizontal, HeadRole).toBool() ? fm.height() * 3 : fm.height() * 7;
            if (days && days->columns().at(i).placed >= 0) {
                const int group = days->columns().at(i).group;
                const bool alone = (i == 0 || days->columns().at(i - 1).group != group) && (i + 1 == columns || days->columns().at(i + 1).group != group);
                if (alone)
                    width = qBound(width, fb.horizontalAdvance(days->dayText(i)) + 16, fm.height() * 12);
            }
            m_top->resizeSection(i, width);
        }
    } else {
        // the columns share the room, when there is any; a note shows up to six lines
        const int room = viewport()->width(), least = fm.height() * 11;
        const int width = columns > 0 ? qBound(least, room / columns, fm.height() * 22) : least;
        for (int i = 0; i < columns; ++i)
            m_top->resizeSection(i, width);
        for (int r = 0; r < rows; ++r) {
            int lines = 1;
            for (int c = 0; c < columns; ++c)
                if (const QString t = model()->index(r, c).data(Qt::DisplayRole).toString(); !t.isEmpty())
                    lines = qMax(lines, linesNeeded(t, font(), width - 15));
            m_side->resizeSection(r, qMax(windowcare::tabletMode() ? 32 : 26, qMin(6, lines) * fm.lineSpacing() + 12));
        }
    }
    updateGeometries();
    m_fitting = false;
}

void StoryTable::changeEvent(QEvent *e)
{
    QTableView::changeEvent(e);
    if (e->type() == QEvent::FontChange)
        fitSizes();
}

void StoryTable::resizeEvent(QResizeEvent *e)
{
    QTableView::resizeEvent(e);
    if (m_look == TopHeader::Lying && e->size().width() != e->oldSize().width())
        fitSizes();
}

void StoryTable::paintEvent(QPaintEvent *e)
{
    QTableView::paintEvent(e);
    if (m_hint.isEmpty() || (model() && model()->rowCount() > 0 && model()->columnCount() > 0))
        return;
    QPainter p(viewport());
    p.setPen(palette().color(QPalette::Text));
    p.drawText(viewport()->rect().adjusted(24, 24, -24, -24), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, m_hint);
}

bool StoryTable::event(QEvent *e)
{
    // F2 opens a note here; it is never "Rename" of the main window, also where the system does not say which window is the active one
    if (e->type() == QEvent::ShortcutOverride && m_look == TopHeader::Lying && static_cast<QKeyEvent *>(e)->key() == Qt::Key_F2 && static_cast<QKeyEvent *>(e)->modifiers() == Qt::NoModifier) {
        e->accept();
        return true;
    }
    return QTableView::event(e);
}

void StoryTable::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasFormat(sceneMime()))
        e->acceptProposedAction();
}

void StoryTable::dragMoveEvent(QDragMoveEvent *e)
{
    if (e->mimeData()->hasFormat(sceneMime()))
        e->acceptProposedAction();
}

void StoryTable::dropEvent(QDropEvent *e)
{
    if (!e->mimeData()->hasFormat(sceneMime()))
        return;
    e->acceptProposedAction();
    emit sceneDropped(QString::fromUtf8(e->mimeData()->data(sceneMime())), columnAt(int(e->position().x())));
}

} // namespace story
} // namespace qb
