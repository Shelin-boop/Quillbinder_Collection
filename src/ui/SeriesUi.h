#pragma once
// The world of a series in the windows (0.116.0; core/Series.h): the box at the top of an object's sheet (who shares it, what each book
// adds), the small mark beside each field, the window that shows the versions of a field, and Project > Series....
#include "core/Series.h"

#include <QDialog>
#include <QFrame>
#include <QIcon>
#include <QPointer>
#include <QToolButton>

#include <functional>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

namespace qb {
class Project;
namespace series {
class Exchange;
}

namespace seriesui {
enum class Sign { Linked, Alone, Two };
// drawn in the colors of the widget, so that it can be read in every look
QIcon icon(Sign sign, const QWidget *on, bool plain = false); // plain: the text color only (on a colored ground)
series::World *worldOf(Project *project);
series::Exchange *exchangeOf(Project *project); // (made with the project's window)
// "Mara Venn, Tarn, and 3 more"
QString someNames(const QStringList &names, int most = 3);
// what came from other books, in a sentence or two ("" = nothing to tell)
QString newsText(const series::News &news);
// the writer's yes before a sheet of this book is taken out or deleted; the tests answer without a window
struct Hooks {
    std::function<int(const QString &title, const QString &text, const QStringList &buttons)> ask; // the button's number, -1: Cancel
    std::function<QString(const QString &title)> folder;
};
Hooks &hooks();
int askWriter(QWidget *parent, const QString &title, const QString &text, const QStringList &buttons, int dangerous = -1);
// a link leads to a sheet that this book does not have: offers to bring it in
void askBringIn(QWidget *parent, Project *project, const QString &id);
} // namespace seriesui

// Beside a field of an object that the books share: linked, only in this book, or two versions. Its menu changes that.
class SeriesMark : public QToolButton
{
    Q_OBJECT
public:
    SeriesMark(const QString &key, QWidget *parent);
    QString key() const { return m_key; }
    void showFor(Project *project, const QString &objectId); // the state now
    void setPlain(bool on) { m_plain = on; }              // (on the colored head of the sheet)
    series::FieldState state() const { return m_state; }
signals:
    void versionsWanted(const QString &key);

private:
    void fill();
    QString stateText() const;
    QString m_key, m_object;
    QPointer<Project> m_project;
    bool m_plain = false;
    series::FieldState m_state = series::FieldState::None;
};

// At the top of an object's sheet: in which series it is, and what each book adds
class SeriesBox : public QFrame
{
    Q_OBJECT
public:
    explicit SeriesBox(bool wide, QWidget *parent = nullptr);
    void showFor(Project *project, const QString &objectId); // hidden when the project belongs to no series
    void refresh();
    QPlainTextEdit *stateField() const { return m_state; }
    QToolButton *menuButton() const { return m_menu; }
signals:
    void versionsWanted(const QString &key);
    void removeWanted(); // "delete it here, too"

private:
    void rebuildBooks();
    bool m_wide;
    QPointer<Project> m_project;
    QString m_object, m_builtFor;
    bool m_loading = false;
    QLabel *m_sign = nullptr, *m_line = nullptr, *m_note = nullptr;
    QToolButton *m_menu = nullptr;
    QPushButton *m_noteButton = nullptr, *m_noteSecond = nullptr;
    QWidget *m_books = nullptr;
    QPlainTextEdit *m_state = nullptr;
    struct Other {
        QString book;
        QLabel *name, *adds;
    };
    QList<Other> m_others;
};

// The versions of one field: what stands here, what another book wrote, earlier ones
class SeriesVersionsDialog : public QDialog
{
    Q_OBJECT
public:
    SeriesVersionsDialog(Project *project, const QString &objectId, const QString &key, QWidget *parent = nullptr);
    QTreeWidget *list() const { return m_list; }
    QPushButton *useButton() const { return m_use; }
    QPushButton *bothButton() const { return m_both; }

private:
    void fill();
    void showCurrent();
    QPointer<Project> m_project;
    QString m_object, m_key;
    QList<series::Shown> m_values;
    QLabel *m_top = nullptr;
    QTreeWidget *m_list = nullptr;
    QTextBrowser *m_text = nullptr;
    QPushButton *m_use = nullptr, *m_both = nullptr;
};

// Joining a series: which sheets are the same, which come, which go
class SeriesJoinDialog : public QDialog
{
    Q_OBJECT
public:
    SeriesJoinDialog(Project *project, const series::Peer &peer, QWidget *parent = nullptr);
    QTreeWidget *list() const { return m_list; }
    QLineEdit *bookTitle() const { return m_title; }
    QSpinBox *number() const { return m_number; }
    series::News join(); // does it

private:
    Project *m_project;
    series::Peer m_peer;
    series::JoinPlan m_plan;
    QLineEdit *m_title = nullptr;
    QSpinBox *m_number = nullptr;
    QTreeWidget *m_list = nullptr;
};

// Project > Series...
class SeriesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SeriesDialog(Project *project, QWidget *parent = nullptr);
    void refresh();
    QTreeWidget *bookList() const { return m_books; }
    QTreeWidget *sheetList() const { return m_sheets; }
    bool joinFrom(const QString &folder); // (Join...: the chosen book)
    bool repairFrom(const QString &folder);

private:
    QWidget *makeStart();
    QWidget *makeSeries();
    QWidget *makeSpecial();
    void fillKnown();
    void fillBooks();
    void fillSheets();
    void updateButtons();
    void act();
    series::World *world() const { return seriesui::worldOf(m_project); }
    series::Exchange *exchange() const { return seriesui::exchangeOf(m_project); }
    QPointer<Project> m_project;
    bool m_loading = false;
    QStackedWidget *m_stack = nullptr;
    // no series
    QLineEdit *m_newTitle = nullptr, *m_newBook = nullptr;
    QSpinBox *m_newNumber = nullptr;
    QCheckBox *m_shareAll = nullptr;
    QPushButton *m_start = nullptr, *m_join = nullptr, *m_joinOther = nullptr, *m_back = nullptr;
    QComboBox *m_known = nullptr;
    QLabel *m_left = nullptr;
    // a series
    QLineEdit *m_title = nullptr;
    QTreeWidget *m_books = nullptr, *m_sheets = nullptr;
    QPushButton *m_up = nullptr, *m_edit = nullptr, *m_down = nullptr, *m_find = nullptr, *m_allow = nullptr, *m_remove = nullptr, *m_compare = nullptr, *m_act = nullptr, *m_act2 = nullptr, *m_leave = nullptr;
    QCheckBox *m_newOnes = nullptr;
    QLabel *m_count = nullptr;
    // a copy, or a file that cannot be read
    QLabel *m_special = nullptr;
    QPushButton *m_repair = nullptr;
    QPushButton *m_thisOne = nullptr, *m_further = nullptr, *m_neither = nullptr;
};

} // namespace qb
