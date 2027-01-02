#pragma once
// The story window (0.116.0; Project > Who Appears Where, Plot Grid, Story Timeline): three views of the same book, one of a project. What they
// know beyond the texts is in core/StoryBoard.h. No text of the author is changed from here.
#include "ui/StoryPages.h"

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

class QAction;
class QTabWidget;

namespace qb {

class Project;

namespace story {

class StoryWindow : public QMainWindow
{
    Q_OBJECT
public:
    enum Tab { AppearsTab, PlotTab, TimeTab };
    // scene: the document that is in the editor, chosen in the window when it is one of the draft
    static StoryWindow *open(Project *project, Tab tab, const QString &scene, QWidget *parent);
    static StoryWindow *existing(Project *project);
    // before the project closes: what is being typed is kept, the window goes
    static void closeFor(Project *project);
    // what is being typed is kept, and the writer can go on with it (Android puts the program away)
    static void keepTyped(Project *project);

    void showTab(Tab tab);
    Tab tab() const;
    StoryPage *page(Tab tab) const;
    StoryPage *page() const { return page(tab()); }
    AppearsPage *appears() const { return m_appears; }
    PlotPage *plot() const { return m_plot; }
    TimePage *time() const { return m_time; }
    Appearances *who() const { return m_who; }
    Board *board() const { return m_board; }
    QTabWidget *tabs() const { return m_tabs; }
    QAction *undoAction() const { return m_undo; }
    QAction *redoAction() const { return m_redo; }
    void reloadNow(); // what waits is shown at once (tests)

signals:
    void openDocumentRequested(const QString &id);
    void openPassageRequested(const QString &id, const QString &words, int nth);
    void openObjectRequested(const QString &id);

protected:
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    StoryWindow(Project *project, QWidget *parent);
    void later();
    void commitAll();
    void saveState();
    void showUndo();
    QPointer<Project> m_project;
    Board *m_board;
    Appearances *m_who;
    QTabWidget *m_tabs;
    AppearsPage *m_appears;
    PlotPage *m_plot;
    TimePage *m_time;
    QAction *m_undo, *m_redo;
    QTimer m_reload;
    bool m_old[3] = {true, true, true};
};

} // namespace story
} // namespace qb
