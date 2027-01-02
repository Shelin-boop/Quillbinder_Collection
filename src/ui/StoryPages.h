#pragma once
// The three pages of the story window (0.116.0, ui/StoryWindow.h): who appears where, the plot grid, and the story timeline. Each has a bar,
// a table, and a panel for what is chosen in it; in a narrow window (a tablet held upright) the panel is below the table.
#include "core/NameFinder.h"
#include "core/StoryBoard.h"
#include "ui/StoryTables.h"

#include <QPointer>
#include <QVariantMap>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QScrollArea;
class QSpinBox;
class QSplitter;
class QToolButton;
class QVBoxLayout;

namespace qb {

class ChipList;
class FlowLayout;
class Project;

namespace story {

class StoryPage : public QWidget
{
    Q_OBJECT
public:
    StoryPage(TopHeader::Look look, Part part, Project *project, Appearances *who, QWidget *parent);
    StoryTable *table() const { return m_table; }
    QScrollArea *panelArea() const { return m_area; }
    QLabel *legend() const { return m_legend; }
    QLabel *titleLabel() const { return m_title; }
    QToolButton *openButton() const { return m_open; }
    QString scene() const { return m_scene; }

    // shows what the project says now (not while something is being typed in the table: then right after it)
    void reload();
    virtual void commit() {}                     // what is being typed goes into the project
    virtual void keep() { commit(); }            // the same, without ending the typing
    virtual bool isTyping() const { return false; }
    virtual bool showScene(const QString &id) = 0; // false: it is not in the table
    virtual QVariantMap saveState() const;
    virtual void restoreState(const QVariantMap &m);

signals:
    void openDocumentRequested(const QString &id);
    void openPassageRequested(const QString &id, const QString &words, int nth);
    void openObjectRequested(const QString &id);

protected:
    virtual void refresh() = 0;
    virtual void fillPanel() = 0;
    void resizeEvent(QResizeEvent *e) override;
    void changeEvent(QEvent *e) override;
    void setHead(const QString &title, const QString &below, const QString &open); // the panel's first lines
    bool canChange(const QString &scene = QString()) const;
    QString titleOf(const QString &id) const;
    QString nameOf(const QString &object) const;
    QLabel *barLabel(const QString &text, QWidget *buddy);
    QWidget *barPair(const QString &text, QWidget *field); // a label and its field, which stay together in a narrow window
    static QLabel *words(QWidget *parent, bool hint = false);
    void fillChips(ChipList *list, const QStringList &objects, bool hand) const;

    QPointer<Project> m_project;
    Board *m_board;
    Appearances *m_who;
    Part m_part;
    QString m_scene;
    QWidget *m_barBox;
    FlowLayout *m_bar;
    QSplitter *m_split;
    StoryTable *m_table;
    QScrollArea *m_area;
    QWidget *m_panel;
    QVBoxLayout *m_panelLayout;
    QLabel *m_title, *m_below, *m_empty;
    QToolButton *m_open;
    QWidget *m_body;              // hidden while nothing is chosen
    QVBoxLayout *m_bodyLayout;
    QLabel *m_legend;
    bool m_filling = false;
};

class AppearsPage : public StoryPage
{
    Q_OBJECT
public:
    AppearsPage(Project *project, Appearances *who, QWidget *parent);
    bool showScene(const QString &id) override;
    void showObject(const QString &id);
    QVariantMap saveState() const override;
    void restoreState(const QVariantMap &m) override;
    AppearsModel *model() const { return m_model; }
    QString object() const { return m_object; }

protected:
    void refresh() override;
    void fillPanel() override;

private:
    void chosen(const QModelIndex &i);
    void applyView();
    void setHere(Presence p);
    void addByHand();
    void cellMenu(const QPoint &pos);
    void columnMenu(int column, const QPoint &globalPos);
    void sayProgress();
    AppearsModel *m_model;
    QString m_object;      // the chosen column
    bool m_wholeColumn = false, m_wholeRow = false;
    QComboBox *m_show, *m_rowsBox, *m_order;
    QSpinBox *m_gap;
    QToolButton *m_namesButton;
    QLabel *m_progress;
    QWidget *m_cellBox;
    QLabel *m_who_;
    QRadioButton *m_isHere, *m_isMentioned, *m_isNot;
    QLabel *m_found, *m_passages;
    QLabel *m_summary;
    QWidget *m_objectBox;
    QPushButton *m_sheet, *m_objectNames;
    QWidget *m_sceneBox;
    QLabel *m_alsoLabel;
    ChipList *m_also;
};

class PlotPage : public StoryPage
{
    Q_OBJECT
public:
    PlotPage(Project *project, Appearances *who, QWidget *parent);
    bool showScene(const QString &id) override;
    void commit() override;
    void keep() override;
    bool isTyping() const override;
    QVariantMap saveState() const override;
    void restoreState(const QVariantMap &m) override;
    PlotModel *model() const { return m_model; }
    QPlainTextEdit *noteField(const QString &line) const { return m_fields.value(line); }
    QPlainTextEdit *cellEditor() const; // the one that is open in the table
    void newLine();

protected:
    void refresh() override;
    void fillPanel() override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void applyView();
    void lineMenu(int column, const QPoint &globalPos);
    void cellMenu(const QPoint &pos);
    void commitFields();
    PlotModel *m_model;
    QToolButton *m_new;
    QCheckBox *m_onlyNoted;
    QSpinBox *m_gap;
    QWidget *m_lineBox;
    QVBoxLayout *m_lineLayout;
    QStringList m_fieldLines;
    QHash<QString, QPlainTextEdit *> m_fields;
    QHash<QString, QLabel *> m_fieldNames;
    QString m_fieldScene;             // the scene that the fields belong to
    QTimer m_typed;
    QLabel *m_peopleLabel, *m_synopsisLabel, *m_synopsis;
    ChipList *m_people;
};

class WhenFields;

// The scenes without a date; they can be dragged onto the timeline with the mouse or the pen
class UndatedList;

class TimePage : public StoryPage
{
    Q_OBJECT
public:
    TimePage(Project *project, Appearances *who, QWidget *parent);
    bool showScene(const QString &id) override;
    void commit() override;
    QVariantMap saveState() const override;
    void restoreState(const QVariantMap &m) override;
    TimeModel *model() const { return m_model; }
    QListWidget *undated() const;
    WhenFields *fields() const { return m_when; }

protected:
    void refresh() override;
    void fillPanel() override;

private:
    void applyView();
    void setWhen(const When &w);
    void setLasts();
    void like(int daysLater);
    QString sceneBefore(bool dated) const; // in the book
    void step(int by);
    void dropped(const QString &scene, int column);
    void nextClash();
    void fillClashes();
    void cellMenu(const QPoint &pos);
    TimeModel *m_model;
    QComboBox *m_rowsBox;
    QToolButton *m_calendar, *m_check;
    int m_checkAt = -1;
    UndatedList *m_undated;
    QLabel *m_undatedLabel;
    QWidget *m_undatedBox;
    QSplitter *m_tall;
    bool m_sized = false;
    WhenFields *m_when;
    QPushButton *m_set, *m_like, *m_later, *m_remove, *m_previous, *m_next;
    QWidget *m_lastsBox;
    QSpinBox *m_lasts;
    QComboBox *m_unit;
    QLabel *m_order;
    QWidget *m_clashBox;
    QVBoxLayout *m_clashLayout;
    QLabel *m_peopleLabel, *m_notes;
    ChipList *m_people;
};

// A date in the calendar of the story, and the time of the day
class WhenFields : public QWidget
{
    Q_OBJECT
public:
    explicit WhenFields(bool withTime, QWidget *parent = nullptr);
    void setCalendar(const Calendar &c);
    void setWhen(const When &w);
    When when() const;
    QSpinBox *dayField() const { return m_day; }
    QComboBox *monthField() const { return m_month; }
    QSpinBox *yearField() const { return m_year; }
    QComboBox *timeField() const { return m_time; }
    bool commitTime(); // what was typed as a time; false = it is none (the field says so)

signals:
    void edited();

private:
    void showDaysOfMonth();
    Calendar m_calendar;
    When m_last;
    QSpinBox *m_day, *m_year;
    QComboBox *m_month, *m_time = nullptr;
    QLabel *m_weekday, *m_wrong = nullptr;
    bool m_filling = false;
};

} // namespace story
} // namespace qb
