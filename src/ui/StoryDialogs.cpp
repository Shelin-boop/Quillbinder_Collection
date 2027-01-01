#include "ui/StoryDialogs.h"

#include "core/BinderModel.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "ui/HintLabel.h"
#include "ui/StoryPages.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {
namespace story {

namespace {

struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};

QIcon dot(const QColor &c, int size)
{
    QPixmap pm(QSize(size, size) * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c.darker(150), 1));
    p.setBrush(c);
    p.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), 3, 3);
    return QIcon(pm);
}

QDialogButtonBox *okCancel(QDialog *d)
{
    auto *b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, d);
    QObject::connect(b, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return b;
}

} // namespace

// ---------------------------------------------------------------- names

NamesDialog::NamesDialog(Project *project, Appearances *who, const QString &object, QWidget *parent)
    : QDialog(parent), m_project(project), m_board(Board::of(project)), m_all(namesOf(project->objects(), *m_board))
{
    Q_UNUSED(who)
    setObjectName(QStringLiteral("storyNamesDialog"));
    setWindowTitle(S::tr("Names to Look For"));
    auto *outer = new QVBoxLayout(this);
    auto *intro = new QLabel(S::tr("These names count when the texts are searched. Take the check mark off a name that means somebody or something else in your text, and add the names that are missing: nicknames, \"the captain\", \"Mother\"."), this);
    intro->setWordWrap(true);
    outer->addWidget(intro);
    auto *main = new QHBoxLayout;
    outer->addLayout(main, 1);
    m_objects = new QListWidget(this);
    m_objects->setObjectName(QStringLiteral("namesObjects"));
    main->addWidget(m_objects, 2);
    auto *right = new QVBoxLayout;
    main->addLayout(right, 3);
    m_about = new QLabel(this);
    m_about->setTextFormat(Qt::PlainText);
    m_about->setWordWrap(true);
    right->addWidget(m_about);
    m_names = new QListWidget(this);
    m_names->setObjectName(QStringLiteral("namesNames"));
    m_names->setWordWrap(true);
    right->addWidget(m_names, 1);
    auto *row = new QHBoxLayout;
    m_new = new QLineEdit(this);
    m_new->setObjectName(QStringLiteral("namesNew"));
    m_new->setPlaceholderText(S::tr("One more name"));
    row->addWidget(m_new, 1);
    m_add = new QPushButton(S::tr("Add"), this);
    m_add->setObjectName(QStringLiteral("namesAdd"));
    m_add->setAutoDefault(false);
    row->addWidget(m_add);
    m_remove = new QPushButton(S::tr("Remove"), this);
    m_remove->setObjectName(QStringLiteral("namesRemove"));
    m_remove->setAutoDefault(false);
    row->addWidget(m_remove);
    right->addLayout(row);
    m_small = new QCheckBox(S::tr("Also in small letters (\"the harbor\")"), this);
    m_small->setObjectName(QStringLiteral("namesSmall"));
    right->addWidget(m_small);
    m_hide = new QCheckBox(S::tr("Leave this one out of the table"), this);
    m_hide->setObjectName(QStringLiteral("namesHide"));
    right->addWidget(m_hide);
    QDialogButtonBox *buttons = okCancel(this);
    outer->addWidget(buttons);
    const bool change = m_board->canChange(Part::Appears);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(change);

    const objects::Store *store = project->objects();
    for (const objects::Category &c : store->schema().categories)
        for (const objects::Object *o : store->objects(c.id)) {
            auto *it = new QListWidgetItem(dot(store->colorOf(*o), 14), o->name, m_objects);
            it->setData(Qt::UserRole, o->id);
            it->setToolTip(c.name);
            m_rules.insert(o->id, m_board->rules(o->id));
            if (o->id == object)
                m_objects->setCurrentItem(it);
        }
    if (!m_objects->currentItem() && m_objects->count() > 0)
        m_objects->setCurrentRow(0);
    connect(m_objects, &QListWidget::currentItemChanged, this, [this] {
        keep();
        showObject();
    });
    connect(m_add, &QPushButton::clicked, this, &NamesDialog::addName);
    connect(m_new, &QLineEdit::textChanged, this, [this] { m_add->setEnabled(!m_new->text().trimmed().isEmpty() && !m_object.isEmpty()); });
    connect(m_new, &QLineEdit::returnPressed, this, &NamesDialog::addName);
    connect(m_remove, &QPushButton::clicked, this, &NamesDialog::removeName);
    connect(m_names, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *it) { m_remove->setEnabled(it && it->data(Qt::UserRole + 1).toBool()); });
    connect(m_hide, &QCheckBox::toggled, this, [this](bool on) { m_names->setEnabled(!on); });
    showObject();
    forFingers(this);
    resize(QFontMetrics(font()).height() * 38, QFontMetrics(font()).height() * 27);
}

void NamesDialog::run(Project *project, Appearances *who, const QString &object, QWidget *parent)
{
    if (!project)
        return;
    NamesDialog d(project, who, object, parent);
    d.exec();
}

void NamesDialog::showObject()
{
    const QScopedValueRollback<bool> f(m_filling, true);
    m_object = m_objects->currentItem() ? m_objects->currentItem()->data(Qt::UserRole).toString() : QString();
    m_names->clear();
    m_new->clear();
    const ObjectNames n = m_all.value(m_object);
    const NameRules r = m_rules.value(m_object);
    m_about->setText(m_objects->currentItem() ? S::tr("Names of \"%1\":").arg(m_objects->currentItem()->text()) : S::tr("The project has no objects yet."));
    QStringList listed;
    const auto add = [&](const Name &x, bool on) {
        if (listed.contains(x.text, Qt::CaseInsensitive))
            return;
        listed << x.text;
        auto *it = new QListWidgetItem(x.alsoOf.isEmpty() ? x.text : S::tr("%1 (also a name of %2)").arg(x.text, x.alsoOf.join(QStringLiteral(", "))), m_names);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        it->setData(Qt::UserRole, x.text);
        it->setData(Qt::UserRole + 1, x.added);
        it->setData(Qt::UserRole + 2, x.on); // as it was
    };
    for (const Name &x : n.names) {
        if (x.added && !r.more.contains(x.text, Qt::CaseInsensitive))
            continue; // (removed here)
        add(x, r.off.contains(x.text, Qt::CaseInsensitive) ? false : r.more.contains(x.text, Qt::CaseInsensitive) ? true : x.on);
    }
    for (const QString &t : r.more) {
        Name x;
        x.text = t;
        x.added = true;
        add(x, !r.off.contains(t, Qt::CaseInsensitive));
    }
    m_small->setVisible(n.kind != Kind::Person && !m_object.isEmpty());
    m_small->setChecked(!r.exact);
    m_hide->setChecked(r.hidden);
    m_hide->setEnabled(!m_object.isEmpty());
    m_names->setEnabled(!r.hidden);
    m_add->setEnabled(false);
    m_remove->setEnabled(false);
}

void NamesDialog::keep()
{
    if (m_object.isEmpty())
        return;
    NameRules r;
    r.hidden = m_hide->isChecked();
    r.exact = m_all.value(m_object).kind != Kind::Person && !m_small->isChecked();
    const NameRules was = m_rules.value(m_object);
    for (int i = 0; i < m_names->count(); ++i) {
        const QListWidgetItem *it = m_names->item(i);
        const QString t = it->data(Qt::UserRole).toString();
        const bool added = it->data(Qt::UserRole + 1).toBool(), on = it->checkState() == Qt::Checked, before = it->data(Qt::UserRole + 2).toBool();
        // a name that the program leaves out at first (a title, a family name of two) and that is switched on is an added one
        if (added || was.more.contains(t, Qt::CaseInsensitive) || (on && !before && !was.off.contains(t, Qt::CaseInsensitive)))
            r.more << t;
        if (!on && (before || added || was.off.contains(t, Qt::CaseInsensitive) || was.more.contains(t, Qt::CaseInsensitive)))
            r.off << t;
    }
    m_rules.insert(m_object, r);
}

void NamesDialog::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && focusWidget() == m_new) {
        e->accept(); // (it has added the name; the window stays for the next one)
        return;
    }
    QDialog::keyPressEvent(e);
}

void NamesDialog::addName()
{
    const QString t = m_new->text().simplified();
    if (t.isEmpty() || m_object.isEmpty())
        return;
    for (int i = 0; i < m_names->count(); ++i)
        if (m_names->item(i)->data(Qt::UserRole).toString().compare(t, Qt::CaseInsensitive) == 0) {
            m_names->item(i)->setCheckState(Qt::Checked);
            m_names->setCurrentRow(i);
            m_new->clear();
            return;
        }
    auto *it = new QListWidgetItem(t, m_names);
    it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
    it->setCheckState(Qt::Checked);
    it->setData(Qt::UserRole, t);
    it->setData(Qt::UserRole + 1, true);
    it->setData(Qt::UserRole + 2, true);
    m_names->setCurrentItem(it);
    m_new->clear();
    m_new->setFocus();
}

void NamesDialog::removeName()
{
    QListWidgetItem *it = m_names->currentItem();
    if (it && it->data(Qt::UserRole + 1).toBool()) {
        delete it;
        keep();
    }
}

void NamesDialog::accept()
{
    if (!m_new->text().trimmed().isEmpty())
        addName(); // (typed, and the button not pressed)
    keep();
    QHash<QString, NameRules> changed;
    for (auto it = m_rules.constBegin(); it != m_rules.constEnd(); ++it)
        if (!(it.value() == m_board->rules(it.key())))
            changed.insert(it.key(), it.value());
    for (auto it = changed.constBegin(); it != changed.constEnd(); ++it)
        m_board->setRules(it.key(), it.value());
    QDialog::accept();
}

// ---------------------------------------------------------------- a plot line

LineDialog::LineDialog(const PlotLine &line, bool isNew, QWidget *parent) : QDialog(parent), m_line(line)
{
    setObjectName(QStringLiteral("plotLineDialog"));
    setWindowTitle(isNew ? S::tr("New Plot Line") : S::tr("Plot Line"));
    auto *outer = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    outer->addLayout(form, 1);
    m_name = new QLineEdit(line.name, this);
    m_name->setObjectName(QStringLiteral("plotLineName"));
    m_name->setMaxLength(200);
    m_name->setPlaceholderText(S::tr("The stolen map, The two sisters, ..."));
    form->addRow(S::tr("Name:"), m_name);
    m_color = new QToolButton(this);
    m_color->setObjectName(QStringLiteral("plotLineColor"));
    m_color->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_color->setText(S::tr("Change..."));
    form->addRow(S::tr("Color:"), m_color);
    m_about = new QPlainTextEdit(line.about, this);
    m_about->setObjectName(QStringLiteral("plotLineAbout"));
    m_about->setTabChangesFocus(true);
    m_about->setPlaceholderText(S::tr("What it is about, how it begins and ends (not needed)"));
    form->addRow(S::tr("About:"), m_about);
    m_buttons = okCancel(this);
    outer->addWidget(m_buttons);
    showColor();
    connect(m_color, &QToolButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_line.color, this, S::tr("Color of the Plot Line"));
        if (c.isValid()) {
            m_line.color = c;
            showColor();
        }
    });
    const auto check = [this] { m_buttons->button(QDialogButtonBox::Ok)->setEnabled(!m_name->text().trimmed().isEmpty()); };
    connect(m_name, &QLineEdit::textChanged, this, check);
    check();
    m_name->setFocus();
    m_name->selectAll();
    forFingers(this);
    resize(QFontMetrics(font()).height() * 26, QFontMetrics(font()).height() * 15);
}

void LineDialog::showColor() { m_color->setIcon(dot(m_line.color, 16)); }

PlotLine LineDialog::line() const
{
    PlotLine l = m_line;
    l.name = m_name->text().trimmed();
    l.about = m_about->toPlainText().trimmed();
    return l;
}

// ---------------------------------------------------------------- the calendar

CalendarDialog::CalendarDialog(Board *board, const QString &firstScene, const QString &firstTitle, QWidget *parent)
    : QDialog(parent), m_board(board), m_firstScene(firstScene), m_was(board->calendar())
{
    setObjectName(QStringLiteral("storyCalendarDialog"));
    setWindowTitle(S::tr("Calendar of the Story"));
    auto *outer = new QVBoxLayout(this);
    m_days = new QRadioButton(S::tr("The days are counted: day 1, day 2, ..."), this);
    m_days->setObjectName(QStringLiteral("calendarDays"));
    m_real = new QRadioButton(S::tr("Real dates: 4 March 1923"), this);
    m_real->setObjectName(QStringLiteral("calendarReal"));
    m_own = new QRadioButton(S::tr("A calendar of its own, for an invented world"), this);
    m_own->setObjectName(QStringLiteral("calendarOwn"));
    for (QRadioButton *b : {m_days, m_real, m_own})
        outer->addWidget(b);

    m_ownBox = new QWidget(this);
    auto *own = new QHBoxLayout(m_ownBox);
    own->setContentsMargins(20, 0, 0, 0);
    auto *left = new QVBoxLayout;
    own->addLayout(left, 1);
    left->addWidget(new QLabel(S::tr("Months of the year:"), m_ownBox));
    m_months = new QTableWidget(0, 2, m_ownBox);
    m_months->setObjectName(QStringLiteral("calendarMonths"));
    m_months->setHorizontalHeaderLabels({S::tr("Name"), S::tr("Days")});
    m_months->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_months->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_months->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_months->setSelectionMode(QAbstractItemView::SingleSelection);
    left->addWidget(m_months, 1);
    auto *mb = new QHBoxLayout;
    const auto button = [&](const QString &text, const char *name) {
        auto *b = new QPushButton(text, m_ownBox);
        b->setObjectName(QLatin1String(name));
        b->setAutoDefault(false);
        mb->addWidget(b);
        return b;
    };
    m_addMonth = button(S::tr("Add"), "calendarAddMonth");
    m_removeMonth = button(S::tr("Remove"), "calendarRemoveMonth");
    m_up = button(S::tr("Up"), "calendarUp");
    m_down = button(S::tr("Down"), "calendarDown");
    left->addLayout(mb);
    m_yearLength = new QLabel(m_ownBox);
    m_yearLength->setObjectName(QStringLiteral("calendarYearLength"));
    hintlabel::style(m_yearLength);
    left->addWidget(m_yearLength);
    auto *form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapAllRows); // (names of weekdays are long)
    form->setVerticalSpacing(3);
    own->addLayout(form, 1);
    m_weekdays = new QLineEdit(m_ownBox);
    m_weekdays->setObjectName(QStringLiteral("calendarWeekdays"));
    m_weekdays->setPlaceholderText(S::tr("Names with commas between them"));
    form->addRow(S::tr("Days of the week:"), m_weekdays);
    m_firstWeekday = new QComboBox(m_ownBox);
    m_firstWeekday->setObjectName(QStringLiteral("calendarFirstWeekday"));
    form->addRow(S::tr("Year 1 begins with:"), m_firstWeekday);
    m_hours = new QSpinBox(m_ownBox);
    m_hours->setObjectName(QStringLiteral("calendarHours"));
    m_hours->setRange(1, 200);
    m_hours->setSuffix(S::tr(" hours"));
    form->addRow(S::tr("Length of a day:"), m_hours);
    m_era = new QLineEdit(m_ownBox);
    m_era->setObjectName(QStringLiteral("calendarEra"));
    m_era->setPlaceholderText(S::tr("after the Flood"));
    form->addRow(S::tr("After the year:"), m_era);
    m_leap = new QSpinBox(m_ownBox);
    m_leap->setObjectName(QStringLiteral("calendarLeap"));
    m_leap->setRange(0, 1000);
    m_leap->setSpecialValueText(S::tr("never"));
    m_leap->setPrefix(S::tr("every ", "leap year: every 4 years"));
    m_leap->setSuffix(S::tr(" years"));
    form->addRow(S::tr("Leap year:"), m_leap);
    m_leapMonth = new QComboBox(m_ownBox);
    m_leapMonth->setObjectName(QStringLiteral("calendarLeapMonth"));
    form->addRow(S::tr("One day more in:"), m_leapMonth);
    outer->addWidget(m_ownBox, 1);

    m_firstBox = new QWidget(this);
    auto *fl = new QVBoxLayout(m_firstBox);
    fl->setContentsMargins(0, 6, 0, 0);
    m_firstLabel = new QLabel(m_firstBox);
    m_firstLabel->setTextFormat(Qt::PlainText);
    m_firstLabel->setWordWrap(true);
    m_firstLabel->setText(S::tr("The scenes have dates already. The first one is \"%1\" (%2). Its date in the other calendar is this; all others keep their distance to it:")
                              .arg(firstTitle, m_was.dateText(board->time(firstScene).when, true)));
    fl->addWidget(m_firstLabel);
    m_first = new WhenFields(false, m_firstBox);
    m_first->setObjectName(QStringLiteral("calendarFirst"));
    fl->addWidget(m_first);
    outer->addWidget(m_firstBox);
    outer->addWidget(okCancel(this));

    fillOwn(m_was.kind == Calendar::Own ? m_was : Calendar::ownStandard());
    (m_was.kind == Calendar::Days ? m_days : m_was.kind == Calendar::Real ? m_real : m_own)->setChecked(true);
    for (QRadioButton *b : {m_days, m_real, m_own})
        connect(b, &QRadioButton::toggled, this, [this](bool on) {
            if (on)
                changed();
        });
    connect(m_months, &QTableWidget::cellChanged, this, &CalendarDialog::changed);
    connect(m_weekdays, &QLineEdit::textChanged, this, &CalendarDialog::changed);
    connect(m_leap, &QSpinBox::valueChanged, this, &CalendarDialog::changed);
    connect(m_addMonth, &QPushButton::clicked, this, [this] {
        addMonth(S::tr("Month %1").arg(m_months->rowCount() + 1), 30);
        m_months->setCurrentCell(m_months->rowCount() - 1, 0);
        changed();
    });
    connect(m_removeMonth, &QPushButton::clicked, this, [this] {
        if (m_months->rowCount() > 1 && m_months->currentRow() >= 0)
            m_months->removeRow(m_months->currentRow());
        changed();
    });
    const auto move = [this](int by) {
        const int a = m_months->currentRow(), b = a + by;
        if (a < 0 || b < 0 || b >= m_months->rowCount())
            return;
        {
            const QSignalBlocker block(m_months);
            for (int c = 0; c < 2; ++c) {
                QTableWidgetItem *x = m_months->takeItem(a, c), *y = m_months->takeItem(b, c);
                m_months->setItem(a, c, y);
                m_months->setItem(b, c, x);
            }
        }
        m_months->setCurrentCell(b, 0);
        changed();
    };
    connect(m_up, &QPushButton::clicked, this, [move] { move(-1); });
    connect(m_down, &QPushButton::clicked, this, [move] { move(1); });
    changed();
    forFingers(this);
    resize(QFontMetrics(font()).height() * 38, sizeHint().height());
}

void CalendarDialog::run(Project *project, Board *board, const QList<Placed> &order, QWidget *parent)
{
    if (!project || !board)
        return;
    const QString first = order.isEmpty() ? QString() : order.first().scene;
    const BinderItem *it = project->item(first);
    CalendarDialog d(board, first, it ? it->title : QString(), parent);
    if (d.exec() == QDialog::Accepted)
        board->setCalendar(d.calendar(), d.dates());
}

QRadioButton *CalendarDialog::kindButton(Calendar::Kind k) const { return k == Calendar::Days ? m_days : k == Calendar::Real ? m_real : m_own; }

Calendar::Kind CalendarDialog::kind() const { return m_days->isChecked() ? Calendar::Days : m_real->isChecked() ? Calendar::Real : Calendar::Own; }

void CalendarDialog::addMonth(const QString &name, int days)
{
    const QSignalBlocker block(m_months);
    const int r = m_months->rowCount();
    m_months->insertRow(r);
    m_months->setItem(r, 0, new QTableWidgetItem(name));
    m_months->setItem(r, 1, new QTableWidgetItem);
    m_months->item(r, 1)->setData(Qt::EditRole, days); // (a number: the field is a spin box)
}

void CalendarDialog::fillOwn(const Calendar &c)
{
    const QScopedValueRollback<bool> f(m_filling, true);
    for (const Calendar::Month &m : c.months)
        addMonth(m.name, m.days);
    m_weekdays->setText(c.weekdays.join(QStringLiteral(", ")));
    for (const QString &d : c.weekdays)
        m_firstWeekday->addItem(d);
    m_firstWeekday->setCurrentIndex(c.firstWeekday);
    m_hours->setValue(c.hours);
    m_era->setText(c.era);
    m_leap->setValue(c.leapEvery);
    for (const Calendar::Month &m : c.months)
        m_leapMonth->addItem(m.name);
    m_leapMonth->setCurrentIndex(c.leapMonth - 1);
}

Calendar CalendarDialog::calendar() const
{
    Calendar c;
    c.kind = kind();
    if (c.kind != Calendar::Own)
        return c;
    for (int r = 0; r < m_months->rowCount(); ++r) {
        Calendar::Month m;
        m.name = m_months->item(r, 0) ? m_months->item(r, 0)->text().simplified() : QString();
        if (m.name.isEmpty())
            m.name = S::tr("Month %1").arg(r + 1);
        m.days = qBound(1, m_months->item(r, 1) ? m_months->item(r, 1)->data(Qt::EditRole).toInt() : 30, 2000);
        c.months << m;
    }
    for (const QString &d : m_weekdays->text().split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (!d.simplified().isEmpty())
            c.weekdays << d.simplified();
    c.firstWeekday = qBound(0, m_firstWeekday->currentIndex(), qMax(0, int(c.weekdays.size()) - 1));
    c.hours = m_hours->value();
    c.era = m_era->text().simplified();
    c.leapEvery = m_leap->value();
    c.leapMonth = qBound(1, m_leapMonth->currentIndex() + 1, qMax(1, int(c.months.size())));
    return c;
}

void CalendarDialog::changed()
{
    if (m_filling)
        return;
    const QScopedValueRollback<bool> f(m_filling, true);
    const bool own = kind() == Calendar::Own;
    m_ownBox->setVisible(own);
    // the lists that follow the months and the weekdays
    const Calendar c = calendar();
    if (own) {
        const auto fill = [](QComboBox *box, const QStringList &names) {
            QStringList had;
            for (int i = 0; i < box->count(); ++i)
                had << box->itemText(i);
            if (had == names)
                return;
            const int at = box->currentIndex();
            box->clear();
            box->addItems(names);
            box->setCurrentIndex(qBound(0, at, qMax(0, int(names.size()) - 1)));
        };
        QStringList months;
        int days = 0;
        for (const Calendar::Month &m : c.months) {
            months << m.name;
            days += m.days;
        }
        fill(m_leapMonth, months);
        fill(m_firstWeekday, c.weekdays);
        m_firstWeekday->setEnabled(!c.weekdays.isEmpty());
        m_leapMonth->setEnabled(m_leap->value() > 0);
        m_yearLength->setText(S::tr("A year has %n day(s).", nullptr, days));
        m_removeMonth->setEnabled(m_months->rowCount() > 1);
    }
    // the first scene's date in the other calendar
    const bool other = !m_firstScene.isEmpty() && c.kind != m_was.kind;
    m_firstBox->setVisible(other);
    if (other) {
        When w = m_first->when();
        const bool begin = m_shown.kind != c.kind || !w.set;
        m_shown = c;
        m_first->setCalendar(c);
        if (begin) {
            w = When();
            w.set = true;
            w.day = 1;
            if (c.kind != Calendar::Days) {
                w.month = 1;
                w.year = c.kind == Calendar::Real ? QDate::currentDate().year() : 1;
            }
            m_first->setWhen(w);
        }
    } else {
        m_shown = m_was;
    }
    if (QLayout *l = layout())
        l->activate();
}

QHash<QString, When> CalendarDialog::dates() const
{
    QHash<QString, When> out;
    const Calendar c = calendar();
    if (m_firstScene.isEmpty() || c.kind == m_was.kind)
        return out;
    const qint64 from = m_was.toDay(m_board->time(m_firstScene).when), to = c.toDay(m_first->when());
    for (const QString &s : m_board->timedScenes()) {
        When w = m_board->time(s).when;
        c.fromDay(m_was.toDay(w) - from + to, &w);
        out.insert(s, w);
    }
    return out;
}

// Enter in one of the fields goes on to the next one; only on OK it ends the dialog
void CalendarDialog::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && focusWidget() && !qobject_cast<QPushButton *>(focusWidget())) {
        focusNextChild();
        return;
    }
    QDialog::keyPressEvent(e);
}

void CalendarDialog::accept()
{
    // (a cell that is being typed in)
    if (QWidget *f = focusWidget(); f && m_months->isAncestorOf(f))
        m_months->setFocus();
    QDialog::accept();
}

} // namespace story
} // namespace qb
