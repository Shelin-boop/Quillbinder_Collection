#pragma once
// The windows of the story window (0.116.0): the names that are looked for, a plot line, and the calendar.
#include "core/NameFinder.h"
#include "core/StoryBoard.h"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTableWidget;
class QToolButton;

namespace qb {

class Project;

namespace story {

class WhenFields;

class NamesDialog : public QDialog
{
    Q_OBJECT
public:
    NamesDialog(Project *project, Appearances *who, const QString &object, QWidget *parent = nullptr);
    static void run(Project *project, Appearances *who, const QString &object, QWidget *parent);
    void accept() override;
    QListWidget *objectList() const { return m_objects; }
    QListWidget *nameList() const { return m_names; }
    QLineEdit *newName() const { return m_new; }
    QPushButton *addButton() const { return m_add; }
    QCheckBox *hideBox() const { return m_hide; }
    QCheckBox *smallBox() const { return m_small; }

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    void showObject();
    void keep(); // what the list says goes into m_rules
    void addName();
    void removeName();
    QPointer<Project> m_project;
    Board *m_board;
    QHash<QString, ObjectNames> m_all;
    QHash<QString, NameRules> m_rules;
    QString m_object;
    QListWidget *m_objects, *m_names;
    QLabel *m_about;
    QLineEdit *m_new;
    QPushButton *m_add, *m_remove;
    QCheckBox *m_hide, *m_small;
    bool m_filling = false;
};

class LineDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LineDialog(const PlotLine &line, bool isNew, QWidget *parent = nullptr);
    PlotLine line() const;
    QLineEdit *nameField() const { return m_name; }
    QPlainTextEdit *aboutField() const { return m_about; }
    QToolButton *colorButton() const { return m_color; }

private:
    void showColor();
    PlotLine m_line;
    QLineEdit *m_name;
    QPlainTextEdit *m_about;
    QToolButton *m_color;
    QDialogButtonBox *m_buttons;
};

class CalendarDialog : public QDialog
{
    Q_OBJECT
public:
    // scenes: with a date, in the order of the story; the first one is the one whose date is given when the kind changes
    CalendarDialog(Board *board, const QString &firstScene, const QString &firstTitle, QWidget *parent = nullptr);
    static void run(Project *project, Board *board, const QList<Placed> &order, QWidget *parent);
    Calendar calendar() const;
    // what each scene's date becomes (empty: they stay)
    QHash<QString, When> dates() const;
    void accept() override;
    void keyPressEvent(QKeyEvent *e) override;
    QRadioButton *kindButton(Calendar::Kind k) const;
    QTableWidget *monthTable() const { return m_months; }
    QLineEdit *weekdayField() const { return m_weekdays; }
    QSpinBox *hoursField() const { return m_hours; }
    QLineEdit *eraField() const { return m_era; }
    QSpinBox *leapField() const { return m_leap; }
    WhenFields *firstField() const { return m_first; }

private:
    void changed();
    void addMonth(const QString &name, int days);
    void fillOwn(const Calendar &c);
    Calendar::Kind kind() const;
    Board *m_board;
    QString m_firstScene;
    Calendar m_was;
    Calendar m_shown; // the calendar of the date below
    bool m_filling = false;
    QRadioButton *m_days, *m_real, *m_own;
    QWidget *m_ownBox;
    QTableWidget *m_months;
    QPushButton *m_addMonth, *m_removeMonth, *m_up, *m_down;
    QLineEdit *m_weekdays, *m_era;
    QComboBox *m_firstWeekday, *m_leapMonth;
    QSpinBox *m_hours, *m_leap;
    QLabel *m_yearLength, *m_firstLabel;
    WhenFields *m_first;
    QWidget *m_firstBox;
};

} // namespace story
} // namespace qb
