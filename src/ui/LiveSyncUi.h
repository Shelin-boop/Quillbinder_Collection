#pragma once
// Live Sync's part of a main window (0.99.0, work package 7): the button with its menu and the status icons (since 0.102.0
// in the binder's footer, items 177 and 178), the inspector tab, the binder's marks and the bars above the editor, all
// driven by the program's StatusModel (through liveSyncControl()).
// With Live Sync off, none of them shows: the button and the tab are hidden, the bars are empty, no mark is painted.
//
// How the main window uses it (work package 5):
//   auto *ls = new livesync::LiveSyncUi(this);            // once, in the constructor
//   ls->attachFooter(m_binder, m_panes[0]);               // the button and the icons (hidden while Live Sync is off)
//   ls->installInspectorTab(m_inspector);                 // the tab (hidden while off)
//   ls->attachBinder(m_binder);                           // the marks of the rows
//   layout->insertWidget(..., ls->bars());                // above the editor area; hidden when it has nothing to say
//   ls->setProject(project);  (null when closed)          // every time the window's project changes
//   ls->setSelectedDocument(id);                          // every time the selected or shown document changes
//   connect(ls, &LiveSyncUi::openProjectRequested, this, <open the folder>);   // after Join a Project
#include "ui/LiveSyncControl.h"

#include <QIcon>
#include <QObject>
#include <QAction>
#include <QPointer>
#include <QToolButton>
#include <QWidget>

class QMenu;

namespace qb {

class BinderPanel;
class EditorPane;
class Inspector;
class NetStatusIcons;
class Project;
class ProjectFonts;
class ProjectQuestions;

namespace livesync {

class LiveSyncBars;
class LiveSyncTab;

// the button's icon for a state: a shape and a color (never the color alone)
QIcon stateIcon(collab::ShareState state, const QColor &ink, int side = 24);

// The Live Sync button and the status icons side by side, for a footer. Where there is too little room (a narrow binder)
// the button shows its icon without the word.
class LiveSyncPlace : public QWidget
{
    Q_OBJECT
public:
    explicit LiveSyncPlace(QWidget *parent);
    QToolButton *button() const { return m_button; }
    NetStatusIcons *icons() const { return m_icons; }
    // The button's word or the icons changed: the room is measured again. (0.114.0) The room for the word is that of the longest of the words a
    // state can have, whichever stands there now, so that the icons behind it and the rest of the bar keep their place while it changes.
    void measure();
    QString shownWord() const; // the word as it is painted: whole, cut with "...", or none (only the icon)
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *e) override;
    void changeEvent(QEvent *e) override; // (another font or language: other widths)

private:
    void arrange();
    int iconsWidth() const;
    QToolButton *m_button;
    NetStatusIcons *m_icons;
    QSize m_full, m_small; // the button's sizes with the longest word and without one
    int m_least = 0;       // the least width of the button with a word: a longer word than "Everything sent" is cut there
};

class LiveSyncUi : public QObject
{
    Q_OBJECT
public:
    explicit LiveSyncUi(QWidget *window);
    ~LiveSyncUi() override;

    // the button with its menu and the status icons: in the binder's footer, and while the binder is hidden at the left
    // end of the editor's footer
    void attachFooter(BinderPanel *binder, EditorPane *pane);
    LiveSyncPlace *place() const { return m_place; }
    NetStatusIcons *netIcons() const;
    void installInspectorTab(Inspector *inspector);
    // 0.115.0: Join a Project..., with this project chosen in its list ("" = none)
    void openJoin(const QString &uuid = QString());
    void attachBinder(BinderPanel *binder);
    QWidget *bars() const;

    void setProject(Project *project);
    void setFonts(ProjectFonts *fonts); // 0.111.0: the fonts of the window's project (null: none)
    void setQuestions(ProjectQuestions *questions); // 0.111.0: what was changed on two devices in the window's project
    void setSelectedDocument(const QString &docId);
    // the text of a document for the status model's resources
    QString documentTitle(const QString &docId) const;

    // Live Sync is on (the button, the tab and the marks show)
    bool active() const;

    QToolButton *button() const;
    QMenu *menu() const { return m_menu; }
    LiveSyncTab *tab() const;
    LiveSyncBars *barsWidget() const;
    // the project's uuid as the model knows it ("" when not shared)
    QString projectUuid() const;

signals:
    void openProjectRequested(const QString &folder);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void lookAtFolder();
    bool m_folderWaits = false; // (Android) what lookAtFolder() has to say waits until the app is in front
    void updatePlace();
    void refreshButton();
    void refreshMenu();
    void refreshMarks();
    void refreshQuestionMarks();
    void share();
    void watchAccess(); // 0.113.0: the questions about the keys of encrypted projects
    void showAccess();
    void showWait(const QString &uuid);
    QWidget *m_window;
    QPointer<Project> m_project;
    QString m_docId;
    bool m_marked = false;   // the binder shows our marks
    QSet<QString> m_askSeen;        // 0.113.0, Android: "project|device" of the questions that have come up by themselves
    QHash<QString, int> m_waitSeen; // 0.113.0: what the window of a device that waits has said already
    QPointer<LiveSyncPlace> m_place; // (the window may delete it first)
    QPointer<BinderPanel> m_footerBinder;
    QPointer<EditorPane> m_footerPane;
    QMenu *m_menu = nullptr;
    QAction *m_share = nullptr;
    QAction *m_join = nullptr;
    QAction *m_invite = nullptr; // (1.0, card N4)
    QAction *m_server = nullptr; // 0.111.0: Put on the Server...
    QAction *m_access = nullptr; // 0.113.0: Access to Projects..., while there is a question or this device waits
    QAction *m_backup = nullptr;
    QAction *m_transfer = nullptr;
    QAction *m_hosted = nullptr;
    QAction *m_drafts = nullptr;
    QAction *m_fontList = nullptr; // 0.111.0
    QPointer<ProjectFonts> m_fonts;
    QAction *m_questionList = nullptr; // 0.111.0
    QPointer<ProjectQuestions> m_questions;
    QAction *m_follow = nullptr; // 0.105.0 (item 250)
    QAction *m_stop = nullptr;
    QPointer<LiveSyncTab> m_tab;     // (the window may delete them first)
    QPointer<LiveSyncBars> m_bars;
    QPointer<Inspector> m_inspector;
    QPointer<BinderPanel> m_binder;
};

} // namespace livesync
} // namespace qb
