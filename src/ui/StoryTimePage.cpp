// The story timeline (0.116.0): the scenes in the order in which they happen.
#include "core/BinderModel.h"
#include "core/ItemIcons.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "ui/FlowLayout.h"
#include "ui/HintLabel.h"
#include "ui/MenuGuard.h"
#include "ui/ObjectsUi.h"
#include "ui/StoryDialogs.h"
#include "ui/StoryPages.h"
#include "ui/WindowCare.h"

#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {
namespace story {

namespace {
struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};
} // namespace

// ---------------------------------------------------------------- the fields of a date

WhenFields::WhenFields(bool withTime, QWidget *parent) : QWidget(parent)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(5);
    auto *row = new QWidget(this);
    auto *flow = new FlowLayout(row, 5, 5);
    QSizePolicy sp(QSizePolicy::Preferred, QSizePolicy::Fixed);
    sp.setHeightForWidth(true);
    row->setSizePolicy(sp);
    m_day = new QSpinBox(row);
    m_day->setObjectName(QStringLiteral("whenDay"));
    m_day->setKeyboardTracking(false);
    flow->addWidget(m_day);
    m_month = new QComboBox(row);
    m_month->setObjectName(QStringLiteral("whenMonth"));
    flow->addWidget(m_month);
    m_year = new QSpinBox(row);
    m_year->setObjectName(QStringLiteral("whenYear"));
    m_year->setKeyboardTracking(false);
    m_year->setRange(-4000, 99999);
    flow->addWidget(m_year);
    outer->addWidget(row);
    m_weekday = new QLabel(this);
    m_weekday->setObjectName(QStringLiteral("whenWeekday"));
    hintlabel::style(m_weekday);
    outer->addWidget(m_weekday);
    if (withTime) {
        auto *line = new QHBoxLayout;
        line->setSpacing(5);
        auto *label = new QLabel(S::tr("Time:"), this);
        line->addWidget(label);
        m_time = new QComboBox(this);
        m_time->setObjectName(QStringLiteral("whenTime"));
        m_time->setEditable(true);
        m_time->setInsertPolicy(QComboBox::NoInsert);
        m_time->addItem(S::tr("not given"), QString());
        for (const DayPart &p : dayParts())
            m_time->addItem(p.name, QString::fromLatin1(p.key));
        m_time->lineEdit()->setPlaceholderText(S::tr("14:30"));
        m_time->setToolTip(S::tr("Choose a part of the day, or type a time such as 14:30"));
        label->setBuddy(m_time);
        line->addWidget(m_time, 1);
        outer->addLayout(line);
        m_wrong = new QLabel(this);
        m_wrong->setObjectName(QStringLiteral("whenWrong"));
        m_wrong->setWordWrap(true);
        m_wrong->hide();
        outer->addWidget(m_wrong);
        connect(m_time, &QComboBox::activated, this, [this] { commitTime(); });
        connect(m_time->lineEdit(), &QLineEdit::editingFinished, this, [this] { commitTime(); });
    }
    const auto date = [this] {
        if (m_filling)
            return;
        showDaysOfMonth();
        m_last = when();
        emit edited();
    };
    connect(m_day, &QSpinBox::valueChanged, this, date);
    connect(m_year, &QSpinBox::valueChanged, this, date);
    connect(m_month, &QComboBox::activated, this, date);
}

void WhenFields::setCalendar(const Calendar &c)
{
    const QScopedValueRollback<bool> f(m_filling, true);
    m_calendar = c;
    const bool months = c.hasMonths();
    m_month->setVisible(months);
    m_year->setVisible(months);
    m_day->setPrefix(months ? QString() : S::tr("Day "));
    if (!months) {
        m_day->setRange(-999999, 999999);
        return;
    }
    QStringList names;
    for (int i = 1; i <= c.monthCount(); ++i)
        names << c.monthName(i);
    QStringList had;
    for (int i = 0; i < m_month->count(); ++i)
        had << m_month->itemText(i);
    if (had != names) {
        const int at = m_month->currentIndex();
        m_month->clear();
        m_month->addItems(names);
        m_month->setCurrentIndex(qBound(0, at, int(names.size()) - 1));
    }
    m_year->setSuffix(c.kind == Calendar::Own && !c.era.isEmpty() ? QLatin1Char(' ') + c.era : QString());
    showDaysOfMonth();
}

void WhenFields::showDaysOfMonth()
{
    const QScopedValueRollback<bool> f(m_filling, true);
    if (m_calendar.hasMonths())
        m_day->setRange(1, qMax(1, m_calendar.daysInMonth(m_year->value(), m_month->currentIndex() + 1)));
    When w = when();
    const QString day = m_calendar.hasMonths() ? m_calendar.weekdayName(m_calendar.weekday(m_calendar.toDay(w))) : QString();
    m_weekday->setText(day);
    m_weekday->setVisible(!day.isEmpty());
}

void WhenFields::setWhen(const When &w)
{
    const QScopedValueRollback<bool> f(m_filling, true);
    m_last = w;
    if (m_calendar.hasMonths()) {
        m_year->setValue(w.year);
        m_month->setCurrentIndex(qBound(0, w.month - 1, qMax(0, m_month->count() - 1)));
        m_day->setRange(1, qMax(1, m_calendar.daysInMonth(w.year, w.month)));
    }
    m_day->setValue(w.day);
    if (m_time && !m_time->lineEdit()->hasFocus()) {
        m_time->setCurrentIndex(w.part.isEmpty() && w.minute < 0 ? 0 : m_time->findData(w.part));
        if (w.minute >= 0 || (!w.part.isEmpty() && m_time->currentIndex() < 0))
            m_time->setEditText(m_calendar.timeText(w));
        if (w.minute < 0 && w.part.isEmpty())
            m_time->setEditText(QString());
        m_wrong->hide();
    }
    showDaysOfMonth();
}

When WhenFields::when() const
{
    When w = m_last;
    w.set = true;
    w.day = m_day->value();
    w.month = m_calendar.hasMonths() ? m_month->currentIndex() + 1 : 0;
    w.year = m_calendar.hasMonths() ? m_year->value() : 0;
    return w;
}

bool WhenFields::commitTime()
{
    if (!m_time || m_filling)
        return true;
    const QString text = m_time->currentText().trimmed();
    When w = when();
    const QString none = m_time->itemText(0);
    if (text.isEmpty() || text == none) {
        w.minute = -1;
        w.part.clear();
    } else if (!m_calendar.readTime(text, &w)) {
        m_wrong->setText(S::tr("\"%1\" is no time. Type it as 14:30, or choose a part of the day.").arg(text));
        m_wrong->show();
        return false;
    }
    m_wrong->hide();
    const bool other = w != m_last;
    m_last = w;
    {
        const QScopedValueRollback<bool> f(m_filling, true);
        if (w.minute >= 0)
            m_time->setEditText(m_calendar.timeText(w));
        else if (w.part.isEmpty())
            m_time->setEditText(QString());
    }
    if (other)
        emit edited();
    return true;
}

// ---------------------------------------------------------------- the scenes without a date

class UndatedList : public QListWidget
{
public:
    explicit UndatedList(QWidget *parent) : QListWidget(parent)
    {
        setObjectName(QStringLiteral("timeUndated"));
        setSelectionMode(QAbstractItemView::SingleSelection);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setSpacing(3);
        setUniformItemSizes(false);
    }

protected:
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override
    {
        auto *m = new QMimeData;
        if (!items.isEmpty())
            m->setData(sceneMime(), items.first()->data(Qt::UserRole).toString().toUtf8());
        return m;
    }
};

// ---------------------------------------------------------------- the page

TimePage::TimePage(Project *project, Appearances *who, QWidget *parent) : StoryPage(TopHeader::DaysLook, Part::Time, project, who, parent)
{
    setObjectName(QStringLiteral("storyTime"));
    m_model = new TimeModel(who, m_board, project, this);
    m_table->setModel(m_model);
    m_table->setObjectName(QStringLiteral("timeTable"));
    m_table->setAccessibleName(S::tr("Story timeline"));

    // the list of the scenes without a date is below the table
    m_tall = new QSplitter(Qt::Vertical);
    m_tall->setChildrenCollapsible(false);
    m_split->insertWidget(0, m_tall);
    m_tall->addWidget(m_table); // (out of the other splitter)
    m_undatedBox = new QWidget(m_tall);
    auto *ul = new QVBoxLayout(m_undatedBox);
    ul->setContentsMargins(0, 2, 0, 0);
    ul->setSpacing(3);
    m_undatedLabel = words(m_undatedBox, true);
    m_undatedLabel->setObjectName(QStringLiteral("timeUndatedLabel"));
    ul->addWidget(m_undatedLabel);
    m_undated = new UndatedList(m_undatedBox);
    ul->addWidget(m_undated, 1);
    m_tall->addWidget(m_undatedBox);
    m_tall->setStretchFactor(0, 3);
    m_tall->setStretchFactor(1, 1);
    m_split->setStretchFactor(0, 1);

    m_rowsBox = new QComboBox(m_barBox);
    m_rowsBox->setObjectName(QStringLiteral("timeRows"));
    m_rowsBox->addItems({S::tr("Characters"), S::tr("Places"), S::tr("Plot lines")});
    m_bar->addWidget(barPair(S::tr("Rows:"), m_rowsBox));
    m_calendar = new QToolButton(m_barBox);
    m_calendar->setObjectName(QStringLiteral("timeCalendar"));
    m_calendar->setText(S::tr("Calendar..."));
    m_calendar->setToolTip(S::tr("Counted days, real dates, or a calendar of the story's own"));
    m_bar->addWidget(m_calendar);
    m_check = new QToolButton(m_barBox);
    m_check->setObjectName(QStringLiteral("timeCheck"));
    m_check->setToolTip(S::tr("Somebody is in two scenes at the same time: shows the next one"));
    m_bar->addWidget(m_check);

    // the panel
    m_set = new QPushButton(S::tr("Set a Date"), m_body);
    m_set->setObjectName(QStringLiteral("timeSet"));
    m_bodyLayout->addWidget(m_set, 0, Qt::AlignLeft);
    m_when = new WhenFields(true, m_body);
    m_bodyLayout->addWidget(m_when);
    m_lastsBox = new QWidget(m_body);
    auto *ll = new QHBoxLayout(m_lastsBox);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(5);
    auto *lastsLabel = new QLabel(S::tr("Lasts:"), m_lastsBox);
    ll->addWidget(lastsLabel);
    m_lasts = new QSpinBox(m_lastsBox);
    m_lasts->setObjectName(QStringLiteral("timeLasts"));
    m_lasts->setRange(0, 9999);
    m_lasts->setSpecialValueText(S::tr("not given"));
    m_lasts->setKeyboardTracking(false);
    lastsLabel->setBuddy(m_lasts);
    ll->addWidget(m_lasts, 1);
    m_unit = new QComboBox(m_lastsBox);
    m_unit->setObjectName(QStringLiteral("timeUnit"));
    m_unit->addItems({S::tr("minutes"), S::tr("hours"), S::tr("days"), S::tr("weeks")});
    m_unit->setCurrentIndex(1);
    ll->addWidget(m_unit, 1);
    m_bodyLayout->addWidget(m_lastsBox);
    m_order = words(m_body);
    m_order->setObjectName(QStringLiteral("timeOrder"));
    m_bodyLayout->addWidget(m_order);
    m_clashBox = new QWidget(m_body);
    m_clashLayout = new QVBoxLayout(m_clashBox);
    m_clashLayout->setContentsMargins(0, 0, 0, 0);
    m_clashLayout->setSpacing(4);
    m_bodyLayout->addWidget(m_clashBox);
    auto *quick = new QWidget(m_body);
    auto *ql = new FlowLayout(quick, 5, 5);
    QSizePolicy sp(QSizePolicy::Preferred, QSizePolicy::Fixed);
    sp.setHeightForWidth(true);
    quick->setSizePolicy(sp);
    const auto button = [&](const QString &text, const char *name, const QString &tip) {
        auto *b = new QPushButton(text, quick);
        b->setObjectName(QLatin1String(name));
        b->setToolTip(tip);
        ql->addWidget(b);
        return b;
    };
    m_like = button(S::tr("Like the Scene Before"), "timeLike", S::tr("The same day and time as the scene before it in the book"));
    m_later = button(S::tr("One Day Later"), "timeLater", S::tr("The day after the scene before it in the book"));
    m_remove = button(S::tr("Remove the Date"), "timeRemove", S::tr("The scene goes back to those without a date"));
    m_bodyLayout->addWidget(quick);
    auto *steps = new QWidget(m_body);
    auto *stl = new FlowLayout(steps, 5, 5);
    steps->setSizePolicy(sp);
    m_previous = new QPushButton(icons::action(QStringLiteral("go-previous")), S::tr("Previous Scene"), steps);
    m_previous->setObjectName(QStringLiteral("timePrevious"));
    m_next = new QPushButton(icons::action(QStringLiteral("go-next")), S::tr("Next Scene"), steps);
    m_next->setObjectName(QStringLiteral("timeNext"));
    m_previous->setToolTip(S::tr("In the order of the book"));
    m_next->setToolTip(S::tr("In the order of the book"));
    stl->addWidget(m_previous);
    stl->addWidget(m_next);
    m_bodyLayout->addWidget(steps);
    m_peopleLabel = words(m_body, true);
    m_peopleLabel->setText(S::tr("In this scene:"));
    m_bodyLayout->addWidget(m_peopleLabel);
    m_people = new ChipList(false, m_body);
    m_people->setObjectName(QStringLiteral("timePeople"));
    m_people->setWords(S::tr("Open the Sheet"), QString(), QString());
    m_bodyLayout->addWidget(m_people);
    m_notes = words(m_body);
    m_notes->setObjectName(QStringLiteral("timeNotes"));
    m_bodyLayout->addWidget(m_notes);

    connect(m_rowsBox, &QComboBox::activated, this, &TimePage::applyView);
    connect(m_calendar, &QToolButton::clicked, this, [this] { CalendarDialog::run(m_project, m_board, m_model->order(), this); });
    connect(m_check, &QToolButton::clicked, this, &TimePage::nextClash);
    connect(m_set, &QPushButton::clicked, this, [this] {
        // (begins with the date of the nearest scene before it that has one)
        const QString before = sceneBefore(true);
        When w = m_board->time(before).when;
        if (!w.set) {
            w = When();
            w.set = true;
            w.day = 1;
            if (const Calendar c = m_board->calendar(); c.hasMonths()) {
                w.month = 1;
                w.year = c.kind == Calendar::Real ? QDate::currentDate().year() : 1;
                if (!m_model->order().isEmpty())
                    c.fromDay(m_model->order().first().day, &w);
            }
        }
        w.minute = -1;
        w.part.clear();
        setWhen(w);
        m_when->dayField()->setFocus();
        m_when->dayField()->selectAll();
    });
    connect(m_when, &WhenFields::edited, this, [this] { setWhen(m_when->when()); });
    connect(m_lasts, &QSpinBox::valueChanged, this, &TimePage::setLasts);
    connect(m_unit, &QComboBox::activated, this, &TimePage::setLasts);
    connect(m_like, &QPushButton::clicked, this, [this] { like(0); });
    connect(m_later, &QPushButton::clicked, this, [this] { like(1); });
    connect(m_remove, &QPushButton::clicked, this, [this] { setWhen(When()); });
    connect(m_previous, &QPushButton::clicked, this, [this] { step(-1); });
    connect(m_next, &QPushButton::clicked, this, [this] { step(1); });
    connect(m_people, &ChipList::activated, this, &StoryPage::openObjectRequested);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &i) {
        if (m_filling || !i.isValid())
            return;
        if (const Placed *p = m_model->placedAt(i.column())) {
            commit();
            m_scene = p->scene;
            const QScopedValueRollback<bool> f(m_filling, true);
            m_undated->setCurrentRow(-1);
            fillPanel();
            m_table->top()->viewport()->update();
            m_table->viewport()->update();
        }
    });
    connect(m_table->top(), &QHeaderView::sectionClicked, this, [this](int column) {
        if (const Placed *p = m_model->placedAt(column))
            showScene(p->scene);
    });
    connect(m_table, &QTableView::doubleClicked, this, [this](const QModelIndex &i) {
        if (const Placed *p = m_model->placedAt(i.column()); p && !i.data(TitleRole).isNull())
            emit openDocumentRequested(p->scene);
    });
    connect(m_table, &QWidget::customContextMenuRequested, this, &TimePage::cellMenu);
    connect(m_table, &StoryTable::sceneDropped, this, &TimePage::dropped);
    connect(m_undated, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *it) {
        if (m_filling || !it)
            return;
        commit();
        m_scene = it->data(Qt::UserRole).toString();
        const QScopedValueRollback<bool> f(m_filling, true);
        m_table->setCurrentIndex(QModelIndex());
        fillPanel();
    });
    connect(m_undated, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) { emit openDocumentRequested(it->data(Qt::UserRole).toString()); });
    m_empty->setText(S::tr("Click a scene to see and change when it happens. Scenes without a date are in the list below the timeline."));
    forFingers(this);
}

QListWidget *TimePage::undated() const { return m_undated; }

void TimePage::applyView()
{
    if (!m_filling)
        reload();
}

void TimePage::commit()
{
    if (m_when->isVisible())
        m_when->commitTime();
    for (QSpinBox *s : {m_when->dayField(), m_when->yearField(), m_lasts}) // (a number that was typed and not ended with Enter)
        if (s->isVisible())
            s->interpretText();
}

void TimePage::refresh()
{
    const QScopedValueRollback<bool> f(m_filling, true);
    const int row = m_table->currentIndex().row();
    m_model->setView(TimeModel::Rows(m_rowsBox->currentIndex()));
    if (!m_project->item(m_scene))
        m_scene.clear();
    const int column = m_model->columnOf(m_scene);
    if (column >= 0)
        m_table->setCurrentIndex(m_model->index(qBound(0, row, m_model->rowCount() - 1), column));
    else
        m_table->setCurrentIndex(QModelIndex());
    // the scenes without a date
    const QList<Row> left = m_model->unplaced();
    const int at = m_undated->verticalScrollBar()->value();
    bool same = m_undated->count() == left.size();
    for (int i = 0; same && i < left.size(); ++i)
        same = m_undated->item(i)->data(Qt::UserRole).toString() == left.at(i).id && m_undated->item(i)->text() == QStringLiteral("%1  %2").arg(left.at(i).number).arg(left.at(i).title);
    if (!same) {
        m_undated->clear();
        for (const Row &r : left) {
            auto *it = new QListWidgetItem(QStringLiteral("%1  %2").arg(r.number).arg(r.title), m_undated);
            it->setData(Qt::UserRole, r.id);
            if (windowcare::tabletMode()) // (wide enough for a finger)
                it->setSizeHint(QSize(m_undated->fontMetrics().horizontalAdvance(it->text()) + 22, qMax(32, m_undated->fontMetrics().height() + 14)));
            it->setToolTip(S::tr("Click to give it a date, or drag it onto a scene that happens at the same time"));
        }
        m_undated->verticalScrollBar()->setValue(at);
    }
    for (int i = 0; i < m_undated->count(); ++i)
        if (m_undated->item(i)->data(Qt::UserRole).toString() == m_scene)
            m_undated->setCurrentRow(i);
    if (column >= 0)
        m_undated->setCurrentRow(-1);
    m_undated->setDragEnabled(canChange());
    m_undatedLabel->setText(S::tr("Without a date: %n scene(s). Click one to give it a date, or drag it onto a scene that happens at the same time.", nullptr, int(left.size())));
    m_undatedBox->setVisible(!left.isEmpty());
    if (!left.isEmpty() && !m_sized && m_tall->height() > 50) { // (at first as high as its lines need, at most a third)
        m_sized = true;
        const int line = fontMetrics().height() + 9, lines = qBound(1, 1 + int(left.size()) * fontMetrics().height() * 9 / qMax(1, m_tall->width()), 12);
        const int need = qMin(m_undatedLabel->sizeHint().height() + lines * line + 22, m_tall->height() * 36 / 100);
        m_tall->setSizes({m_tall->height() - need, need});
    }
    const int open = m_model->openClashes();
    m_check->setVisible(open > 0);
    m_check->setText(S::tr("%n to check", "scenes at the same time", open));
    m_table->setHint(m_model->order().isEmpty() ? (left.isEmpty() ? S::tr("There is no scene in the draft yet.")
                                                                 : S::tr("No scene has a date yet. Choose the first one in the list below and press \"Set a Date\"; \"Next Scene\" and \"One Day Later\" make the rest quick."))
                                                : QString());
    m_legend->setText(S::tr("The number is the scene's place in the book; an arrow to the left: a look back, to the right: a look ahead. Yellow frame: somebody is in two places at the same time."));
    m_calendar->setEnabled(canChange());
}

QString TimePage::sceneBefore(bool dated) const
{
    QString before;
    for (const Row &r : m_who->rows()) {
        if (r.id == m_scene)
            break;
        if (r.number > 0 && (!dated || m_board->time(r.id).when.set))
            before = r.id;
    }
    return before;
}

void TimePage::setWhen(const When &w)
{
    if (m_scene.isEmpty() || !canChange(m_scene)) {
        fillPanel();
        return;
    }
    SceneTime t = m_board->time(m_scene);
    t.when = w;
    m_board->setTime(m_scene, t);
    reload();
    if (const int c = m_model->columnOf(m_scene); c >= 0)
        m_table->scrollTo(m_model->index(qMax(0, m_table->currentIndex().row()), c));
}

void TimePage::setLasts()
{
    if (m_filling || m_scene.isEmpty())
        return;
    SceneTime t = m_board->time(m_scene);
    t.lasts = m_lasts->value();
    t.unit = Unit(m_unit->currentIndex());
    if (canChange(m_scene))
        m_board->setTime(m_scene, t);
    reload();
}

void TimePage::like(int daysLater)
{
    const QString before = sceneBefore(true);
    When w = m_board->time(before).when;
    if (!w.set)
        return;
    if (daysLater != 0) {
        const Calendar c = m_board->calendar();
        c.fromDay(c.toDay(w) + daysLater, &w);
        w.minute = -1;
        w.part.clear();
    }
    setWhen(w);
}

void TimePage::step(int by)
{
    commit();
    QStringList l;
    for (const Row &r : m_who->rows())
        if (r.number > 0)
            l << r.id;
    const int at = int(l.indexOf(m_scene)) + by;
    if (at >= 0 && at < l.size())
        showScene(l.at(at));
}

bool TimePage::showScene(const QString &id)
{
    bool there = false;
    for (const Row &r : m_who->rows())
        there = there || (r.id == id && r.number > 0);
    if (!there)
        return false;
    commit();
    m_scene = id;
    const QScopedValueRollback<bool> f(m_filling, true);
    const int c = m_model->columnOf(id);
    m_table->setCurrentIndex(c >= 0 ? m_model->index(qMax(0, m_table->currentIndex().row()), c) : QModelIndex());
    if (c >= 0)
        m_table->scrollTo(m_table->currentIndex());
    m_undated->setCurrentRow(-1);
    for (int i = 0; c < 0 && i < m_undated->count(); ++i)
        if (m_undated->item(i)->data(Qt::UserRole).toString() == id) {
            m_undated->setCurrentRow(i);
            m_undated->scrollToItem(m_undated->item(i));
        }
    fillPanel();
    m_table->viewport()->update();
    return true;
}

void TimePage::dropped(const QString &scene, int column)
{
    const Placed *p = m_model->placedAt(column);
    if (!p && column > 0)
        p = m_model->placedAt(column - 1); // (onto a pause: the scene before it)
    if (!p || !m_project->item(scene) || p->scene == scene)
        return;
    const When w = m_board->time(p->scene).when;
    m_scene = scene;
    setWhen(w);
}

void TimePage::nextClash()
{
    QList<Clash> open;
    for (const Clash &c : m_model->clashList())
        if (!c.fine)
            open << c;
    if (open.isEmpty())
        return;
    m_checkAt = (m_checkAt + 1) % int(open.size());
    const Clash &c = open.at(m_checkAt);
    showScene(c.b);
    for (int r = 0; r < m_model->rowCount(); ++r)
        if (m_model->headerData(r, Qt::Vertical, IdRole).toString() == c.object) {
            const QScopedValueRollback<bool> f(m_filling, true);
            m_table->setCurrentIndex(m_model->index(r, m_model->columnOf(c.b)));
            m_table->scrollTo(m_table->currentIndex());
        }
}

void TimePage::fillClashes()
{
    while (QLayoutItem *it = m_clashLayout->takeAt(0)) {
        if (it->widget()) {
            it->widget()->hide();
            it->widget()->deleteLater(); // (one of them may just have been pressed)
        }
        delete it;
    }
    int n = 0;
    const bool change = canChange(m_scene);
    for (const Clash &c : m_model->clashList()) {
        if (c.a != m_scene && c.b != m_scene)
            continue;
        const QString other = c.a == m_scene ? c.b : c.a;
        const auto places = [this](const QStringList &l) {
            QStringList names;
            for (const QString &p : l)
                names << nameOf(p);
            return names.join(QStringLiteral(", "));
        };
        const QString here = places(c.a == m_scene ? c.placesA : c.placesB), there = places(c.a == m_scene ? c.placesB : c.placesA);
        QString text = c.exact ? S::tr("%1 is also in \"%2\" at the same time.").arg(nameOf(c.object), titleOf(other))
                               : S::tr("%1 is also in \"%2\", on the same day and in the same part of it.").arg(nameOf(c.object), titleOf(other));
        if (!here.isEmpty() && !there.isEmpty())
            text += QLatin1Char(' ') + S::tr("Here: %1. There: %2.").arg(here, there);
        if (c.fine)
            text += QLatin1Char(' ') + S::tr("You said that this is right.");
        QLabel *l = words(m_clashBox, c.fine);
        l->setObjectName(QStringLiteral("timeClash%1").arg(n));
        l->setText(text);
        m_clashLayout->addWidget(l);
        auto *row = new QWidget(m_clashBox);
        auto *rl = new QHBoxLayout(row);
        rl->setContentsMargins(0, 0, 0, 4);
        auto *right = new QPushButton(c.fine ? S::tr("Check Again") : S::tr("This Is Right"), row);
        right->setObjectName(QStringLiteral("timeFine%1").arg(n));
        right->setEnabled(change);
        auto *go = new QPushButton(S::tr("Show the Other Scene"), row);
        go->setObjectName(QStringLiteral("timeOther%1").arg(n));
        rl->addWidget(right);
        rl->addWidget(go);
        rl->addStretch(1);
        m_clashLayout->addWidget(row);
        connect(go, &QPushButton::clicked, this, [this, other] { showScene(other); });
        connect(right, &QPushButton::clicked, this, [this, c, other] {
            // (kept with the scene that is shown; taken out of both)
            const QString mine = m_scene;
            SceneTime t = m_board->time(mine);
            if (!c.fine) {
                t.fine << other + QLatin1Char(' ') + c.object;
                m_board->setTime(mine, t);
            } else {
                t.fine.removeAll(other + QLatin1Char(' ') + c.object);
                m_board->setTime(mine, t);
                SceneTime o = m_board->time(other);
                o.fine.removeAll(mine + QLatin1Char(' ') + c.object);
                m_board->setTime(other, o);
            }
            reload();
        });
        ++n;
    }
    forFingers(m_clashBox);
    m_clashBox->setVisible(n > 0);
}

void TimePage::fillPanel()
{
    const Row *row = nullptr;
    for (const Row &r : m_who->rows())
        if (r.id == m_scene && r.number > 0)
            row = &r;
    if (!row) {
        setHead(QString(), QString(), QString());
        return;
    }
    const QScopedValueRollback<bool> f(m_filling, true);
    setHead(row->title, row->chapter != row->id && !titleOf(row->chapter).isEmpty() ? S::tr("Scene %1, in \"%2\"").arg(row->number).arg(titleOf(row->chapter))
                                                                                  : S::tr("Scene %1").arg(row->number),
            S::tr("Open"));
    const SceneTime t = m_board->time(m_scene);
    const bool set = t.when.set, change = canChange(m_scene);
    m_set->setVisible(!set);
    m_set->setEnabled(change);
    m_when->setVisible(set);
    m_when->setEnabled(change);
    m_lastsBox->setVisible(set);
    m_lastsBox->setEnabled(change);
    if (set) {
        m_when->setCalendar(m_board->calendar());
        m_when->setWhen(t.when);
        if (!m_lasts->hasFocus() || m_lasts->value() != t.lasts)
            m_lasts->setValue(t.lasts);
        if (t.lasts > 0)
            m_unit->setCurrentIndex(int(t.unit));
    }
    QString told;
    for (const Placed &p : m_model->order())
        if (p.scene == m_scene)
            told = p.told == Told::Back ? S::tr("A look back: the book tells it later than it happens.")
                : p.told == Told::Ahead ? S::tr("A look ahead: the book tells it before its time.")
                                        : QString();
    m_order->setText(told);
    m_order->setVisible(!told.isEmpty());
    fillClashes();
    const bool before = m_board->time(sceneBefore(true)).when.set;
    m_like->setEnabled(change && before);
    m_later->setEnabled(change && before);
    m_remove->setEnabled(change && set);
    bool first = true, last = true;
    for (const Row &r : m_who->rows())
        if (r.number > 0) {
            first = first && r.number >= row->number;
            last = last && r.number <= row->number;
        }
    m_previous->setEnabled(!first);
    m_next->setEnabled(!last);
    const QStringList people = m_who->present(m_scene, Kind::Person) + m_who->present(m_scene, Kind::Place);
    fillChips(m_people, people, false);
    m_people->setVisible(!people.isEmpty());
    m_peopleLabel->setVisible(!people.isEmpty());
    QStringList notes;
    for (const PlotLine &l : m_board->lines())
        if (const QString n = m_board->note(m_scene, l.id); !n.isEmpty())
            notes << S::tr("%1: %2", "a plot line, its note").arg(l.name, n);
    m_notes->setText(notes.join(QLatin1Char('\n')));
    m_notes->setVisible(!notes.isEmpty());
}

void TimePage::cellMenu(const QPoint &pos)
{
    const QModelIndex i = m_table->indexAt(pos);
    const Placed *p = i.isValid() ? m_model->placedAt(i.column()) : nullptr;
    if (!p)
        return;
    const QString scene = p->scene;
    m_table->setCurrentIndex(i);
    QMenu m;
    m.addAction(S::tr("Open the Scene"), this, [this, scene] { emit openDocumentRequested(scene); });
    m.addSeparator();
    m.addAction(S::tr("Remove the Date"), this, [this] { setWhen(When()); })->setEnabled(canChange(scene));
    qb::execGuarded(m, m_table->viewport()->mapToGlobal(pos), this);
}

QVariantMap TimePage::saveState() const
{
    QVariantMap m = StoryPage::saveState();
    m.insert(QStringLiteral("rows"), m_rowsBox->currentIndex());
    return m;
}

void TimePage::restoreState(const QVariantMap &m)
{
    StoryPage::restoreState(m);
    const QScopedValueRollback<bool> f(m_filling, true);
    m_rowsBox->setCurrentIndex(qBound(0, m.value(QStringLiteral("rows")).toInt(), 2));
}

} // namespace story
} // namespace qb
