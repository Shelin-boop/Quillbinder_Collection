#pragma once
// 0.116.0 (the revision pass): the to-do list made of the marks, in the order of the book, and what belongs to the chosen item: its note,
// the words as they were when the mark was made, and a few lines written by hand. The same list stands beside the pages
// (RevisionWindow) and beside the editor (a tab of the inspector, MainWindowRevision.cpp).
#include "core/RevisionMarks.h"

#include <QFrame>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <functional>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QTabletEvent;
class QToolButton;

namespace qb {
class Project;

// A few lines written by hand with pen, finger or mouse. Nothing is read from them: they stay as they were written
class InkNote : public QWidget
{
    Q_OBJECT
public:
    explicit InkNote(QWidget *parent = nullptr);
    void setInk(const QJsonObject &ink);
    QJsonObject ink() const;           // empty without a stroke
    bool isEmpty() const { return m_strokes.isEmpty(); }
    bool isFull() const;
    void setColor(const QColor &c);
    void setReadOnly(bool on);
    void clear();
    void undoStroke();
    QSize sizeHint() const override;
    static void paint(QPainter *p, const QRectF &in, const QJsonObject &ink, const QColor &color);
    static constexpr int kMostPoints = 6000; // (the file of a mark stays small enough for Live Sync)

signals:
    void changed();

protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    struct Point {
        QPointF at;
        double pressure;
    };
    void down(const QPointF &p, double pressure);
    void move(const QPointF &p, double pressure);
    void up();
    int points() const;
    QList<QVector<Point>> m_strokes;
    QColor m_color;
    QSizeF m_size; // that the strokes were written in
    bool m_writing = false, m_readOnly = false;
};

class RevisionList : public QWidget
{
    Q_OBJECT
public:
    explicit RevisionList(QWidget *parent = nullptr);
    void setMarks(Project *project, revision::Marks *marks);
    // the page a mark is on ("" when no pages are there), for the line of an item
    void setPageOf(std::function<QString(const QString &id)> f);
    void refresh();
    // beside the pages: the note and the older words stand at the mark itself (RevisionBubble), here only the buttons
    void setCompact(bool on);

    revision::Marks *marks() const { return m_marks; }
    QString current() const { return m_current; }
    void setCurrent(const QString &id); // without going there
    QStringList shown() const;          // the ids in the list, in their order
    bool showDone() const { return m_showDone; }
    void setShowDone(bool on);
    void setKinds(const QSet<int> &kinds); // empty: all
    void step(bool back);               // to the next, the previous item
    void doneAndNext();
    void commitNote();                  // what stands in the note's field

signals:
    void goTo(const QString &id);       // the writer chose this item
    void toText(const QString &id);     // a double click or Enter: to work on it
    void showDoneChanged(bool on);
    void currentChanged();              // another item is the chosen one, by whatever way
    void shownChanged(bool on);         // the list itself came to the front, went away

protected:
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void changeEvent(QEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void showDetail();
    void choose(const QString &id);
    void updateItem(QListWidgetItem *it, const revision::Mark &m);
    void updateCount();
    bool wanted(const revision::Mark &m) const;
    QPointer<Project> m_project;
    QPointer<revision::Marks> m_marks;
    std::function<QString(const QString &)> m_pageOf;
    QString m_current;
    bool m_showDone = false, m_filling = false, m_compact = false;
    QSet<int> m_kinds;

    QLabel *m_count, *m_empty, *m_was;
    QToolButton *m_filter;
    QListWidget *m_list;
    QWidget *m_detail;
    QPlainTextEdit *m_note;
    InkNote *m_ink;
    QPushButton *m_prev, *m_next, *m_done;
    QTimer m_noteTimer;
};

} // namespace qb
