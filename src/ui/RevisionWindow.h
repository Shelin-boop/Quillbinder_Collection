#pragma once
// 0.116.0 (the revision pass): the window in which the writer reads the book as finished pages and marks what is to be done. The pages
// are those of a compiled PDF with the chosen compile format (compile/PageBook.h); the text cannot be changed here. What was marked
// stands in the to-do list at the side and in the inspector of the main window (RevisionList.h).
#include "core/RevisionMarks.h"
#include "ui/RevisionPages.h"

#include <QFrame>
#include <QPointer>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSplitter;
class QToolButton;

namespace qb {
class InkNote;
class Project;
class RevisionList;

// What belongs to one mark, beside it on the page: its kind, its note, a few lines by hand
class RevisionBubble : public QFrame
{
    Q_OBJECT
public:
    explicit RevisionBubble(QWidget *parent);
    void open(revision::Marks *marks, const QString &id);
    QString id() const { return m_id; }
    void commit(); // what stands in the fields
    void done();   // closes it
    void focusNote();
    void refresh();
    void setOnPages(bool on); // false: the look chosen for the pages leaves this passage out

signals:
    void toText(const QString &id); // "Go to Text"
    void closed();
    void sizeChanged();

protected:
    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QPointer<revision::Marks> m_marks;
    QString m_id;
    QButtonGroup *m_kinds;
    QPlainTextEdit *m_note;
    InkNote *m_ink;
    QToolButton *m_byHand, *m_clearInk;
    QLabel *m_passage;
    QPushButton *m_done;
    QTimer m_noteTimer; // a note is kept a moment after the typing stops, not only when the field is left
    bool m_filling = false, m_onPages = true;
};

class RevisionWindow : public QWidget
{
    Q_OBJECT
public:
    explicit RevisionWindow(Project *project);
    ~RevisionWindow() override;

    RevisionPages *pages() const { return m_pages; }
    RevisionList *list() const { return m_list; }
    RevisionBubble *bubble() const { return m_bubble; }
    // Opens at this place of the text, when the writer has not read here before (`always`: in any case)
    void startAt(const QString &document, int position, bool always = false);
    bool makePages();      // from the text as it is now; false: nothing to show (the reason stands in the window)
    bool isMaking() const { return m_making; }
    bool isStale() const { return m_changed; } // the text has changed since the pages were made
    void showMark(const QString &id);
    void chooseKind(revision::Kind k);

signals:
    void toText(const QString &id);  // shows the passage in the editor of the main window

protected:
    void showEvent(QShowEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void buildBar();
    void fitBar(); // the words of the lower row's buttons, as many as there is room for
    void mark(int from, int to, RevisionPages::Source source);
    void openBubble(const QString &id, bool typing);
    void placeBubble();
    QRect roomForBubble() const; // what is to be seen of the pages
    void updateBar();
    void updateStale();
    void rememberPlace();
    void restorePlace();
    void say(const QString &text); // a line that goes by itself
    QString formatName() const;

    QPointer<Project> m_project;
    QPointer<revision::Marks> m_marks;
    RevisionPages *m_pages;
    RevisionList *m_list;
    RevisionBubble *m_bubble;
    QWidget *m_bar;
    QHBoxLayout *m_below;
    QList<int> m_rowNeeds; // how wide the lower row is with all words, without the list's, without the finger's too (empty: to be measured)
    QSplitter *m_split;
    QToolButton *m_prev, *m_next, *m_undo, *m_redo, *m_finger, *m_smaller, *m_larger, *m_whole, *m_listButton;
    QLineEdit *m_pageField;
    QLabel *m_pageCount;
    QComboBox *m_chapters, *m_look;
    QButtonGroup *m_kinds;
    QFrame *m_stale;
    QLabel *m_staleText;
    QLabel *m_message;
    QProgressBar *m_progress;
    QTimer m_sayTimer, m_staleTimer;
    QTimer m_keysTimer;                 // (Android) the on-screen keyboard has opened, closed or moved
    revision::Kind m_kind = revision::Kind::Mark;
    QString m_startDocument;
    int m_startPosition = 0;
    bool m_startAlways = false;
    bool m_making = false, m_made = false, m_filling = false;
    qint64 m_lastTook = 0;              // milliseconds the pages needed
    // the last mark of the pen: a second stroke that goes on where it ends belongs to it
    QString m_lastPen;
    int m_lastFrom = -1, m_lastTo = -1;
    qint64 m_lastPenAt = 0;
    bool m_changed = false;             // the text or the binder changed since the pages were made
};

} // namespace qb
