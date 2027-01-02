#pragma once
#include "core/FailureKind.h"
#include "core/Project.h"
#include "ui/EditorPane.h"
#include "text/DirectFormat.h"
#include "tools/ToolApi.h"

#include <QJsonObject>
#include <QDateTime>
#include <QMainWindow>
#include "ui/SmallInterface.h"
#include <QHash>
#include <QSet>
#include <QPointer>
#include <QVariantMap>
#include <functional>
#include <memory>

class QAbstractButton;
class QAction;
class QMessageBox;
class QLabel;
class QActionGroup;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QMenu;
class QTimer;
class QSplitter;
class QSettings;
class QResizeEvent;
class QToolBar;
class QToolButton;
class QTextDocument;
class QTextEdit;
class QCompleter;
class QStandardItemModel;

namespace qb {

class FontBox;
namespace livesync {
class LiveSyncUi;
struct DraftAction;
}
namespace collab {
class Service;
}
namespace script {
struct Format;
}


class BarDock;
class GripBar;
class PaneFrame;
class SideBar;
class BinderPanel;
class MessageLine;
class BatteryWarning;
class UpdateChecker;
class StylesPanel;
class FormatFindWindow;
class Inspector;
class FocusLine;
class LiveSyncGlue;
class ProjectFonts;
class ProjectQuestions;
namespace handwriting { class HandwritingController; }
namespace readaloud { class Controller; }
class TextEditor;
struct BarState;
class CompositionWindow;
class RevisionList;
class RevisionWindow;
class QuickRefWindow;
class TargetLineEdit;
class FontScopeBar;
class ObjectTextEdit;
struct PrintSettings;
class ColorPickButton;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    // 0.94.0: the section of the user manual for what is on the screen now (F1): the view of the active pane, the
    // binder, the inspector's tab; empty: the start of the manual
    QString manualSection() const;
    // 0.99.0 (handwriting, item 112): the parts the writing layer lies over
    QWidget *editorAreaWidget() const { return m_editorArea; }
    handwriting::HandwritingController *handwriting() const { return m_handwriting; }
    readaloud::Controller *readAloud() const { return m_readAloud; }   // 0.99.0 (item 114)
    QToolBar *readAloudBar() const { return m_readAloudBar; }
    TextEditor *handwritingEditor() const;   // the text editor of the active pane (null when none)
    MainWindow();
    ~MainWindow() override;

    // Live Sync shares the project, also while Live Sync is turned off (0.103.1, item 222: whether this device hosts it, and the name
    // of the device that does)
    QString liveSyncListDir() const;
    // 0.115.0: a project could not be opened: says why, and for a copy of another device's project also how it is left and joined once more
    void cannotOpen(const QString &folder, const QString &why);
    bool liveSyncShared(const QString &projectFile, bool *hostedHere = nullptr, QString *hostName = nullptr) const;
    bool openProject(const QString &path);
    // a .scriv folder or its .scrivx (MainWindowFormat.cpp)
    bool openScrivenerProject(const QString &path);
    static QString projectFileFilter();
    // isNew: a project just made (new, imported, the welcome project): it gets the look for
    // new projects; an existing project keeps the look it has (0.40.2, ui/ProjectLook.h)
    bool adoptProject(std::unique_ptr<Project> p, bool isNew = false);
    // The project gets these styles; all text follows (MainWindowStyles.cpp; also used by the
    // settings import and the tests). renamed: old name -> new name.
    bool commitStyles(const StyleSheet &sheet, const QHash<QString, QString> &renamed = {});
    // Project > Save / Load Project Settings (0.40.2, MainWindowSettings.cpp). An empty file name
    // asks for one. importProjectSettings shows what differs and asks per section.
    bool exportProjectSettings(const QString &file = QString());
    bool importProjectSettings(const QString &file = QString());
    QJsonObject currentProjectSettings();
    // takes the sections over (key -> value as in a settings file); notes: what was kept
    void applyProjectSettings(const QJsonObject &sections, QStringList *notes);
    QStringList lastSettingsNotes() const { return m_lastSettingsNotes; }
    // File > Compare and Transfer with this file (0.18; also for the tests): false if not compared
    bool compareWithFile(const QString &path);
    bool closeProject();
    // (0.111.0) it runs just now: it may wait for the Live Sync service or for an answer, and a second one gives false at once
    bool isClosingProject() const { return m_closingProject; }
    // an automatic backup that failed or is incomplete (0.65.0, audit F03); the last text for the tests
    void tellBackupProblem(bool made, const QString &why, const QString &when);
    // 0.92.0: the backup with a manual save (a notice that does not take the keyboard, once per cause)
    void tellManualBackupProblem(bool made, bool waits, const QString &why);
    QString lastBackupProblem() const { return m_lastBackupProblem; }
    // 0.93.0: older backups that the clean-up could not delete (the last text, for the checks)
    QString lastBackupCleanupNote() const { return m_lastBackupCleanupNote; }
    int backupDriveFullTold() const { return m_backupDriveFullTold; } // (the suites: how often)
    void tellBackupCleanup(const QStringList &notes, bool modal = false);
    // 0.111.0: the one warning that the drive of the backups is nearly full (backup::FullDrive)
    void tellBackupDriveFull(const QString &text, bool modal = false);
    // 0.93.0: the last message of Restore From Backup, in its form (restored, restored incompletely, not restored)
    QString lastRestoreText() const { return m_lastRestoreText; }
    // 0.93.0: the message about an emergency copy (the three places that make one)
    void tellEmergencyCopy(const EmergencyReport &rep, const QString &title, const QString &tail);
    // the lock file that could not be written last (0.65.0, audit F13; for the tests)
    QString lastLockProblem() const { return m_lastLockProblem; }
    Project *project() const { return m_project.get(); }
    void updateFormatBar();   // the format bar and the format commands follow the cursor (public for the tests, 0.62)
    // File > Options > Corrections, Convert Quotes (0.61.1): the dialog over `parent` (the Options window)
    void convertQuotes(bool typographic, const QString &style, QWidget *parent = nullptr);
    // Project > Delete Old Snapshots (0.61.1); ask: confirm first. Returns the snapshots deleted.
    int deleteOldSnapshots(bool ask = true);
    void showStartDialog(bool recentFirst, bool check = false);
    // Install a .qbpkg file (program update, add-on or bundle).
    void installPackage(const QString &file);
    // Message from the start-up loader (an update was switched off).
    void showStartNotice();
    // Saves the project, mind maps and tool notes without questions (termination signal; 0.19).
    void saveForTermination();
    // (Android 0.111.0) what a shared project has saved is on the drive when its Live Sync service has it: true when it has, or when the
    // project is not shared. It waits without timers, so that it works while Android puts the program away (android/MobileStart.cpp)
    bool handOverToLiveSync(QString *why, int timeoutMs);
    void keepRevisionNotes(); // (Android 0.116.0) a note of the revision pass that is just being typed goes into its mark
    // 0.65.0 (audit F07): a notice for the next start (notice.txt in the emergency folder), shown then once
    static void writeEmergencyNotice(const QString &what, const EmergencyReport &rep);
    // the words of the last message about an emergency copy (for the checks)
    QString lastEmergencyCopyText() const { return m_lastEmergencyCopyText; }
    void showEmergencyNotice();
    QString lastEmergencyNotice() const { return m_lastEmergencyNotice; }
    // 0.65.0 (audit F19): what the opening found of an interrupted save (shown once; the last text for the tests)
    QString lastSaveRecoveryNotice() const { return m_lastSaveRecovery; }
    // 0.81.1 (audit of 0.81.0, F-01): the last notice about a change kept aside (a document whose file cannot be read)
    QString lastChangeKeptAside() const { return m_lastChangeKeptAside; }
    // 0.70.0 (audit A U-05): File > Back Up > Restore From Backup (a list of this project's backups); the file
    // restored and opened (the checks call restoreBackupFile; lastRestoredProject() names what was opened)
    // 0.113.0: without a project, or with "Another Backup File...", a backup from anywhere (restoreOtherBackup asks for the file)
    void restoreBackup();
    void restoreOtherBackup();
    bool restoreBackupFile(const QString &zip);
    // 0.113.0: Help > Encryption of Projects > Decrypt a Project... (ui/DecryptCopyDialog.h), with the project that is open chosen already
    void decryptProject();
    // 0.99.0 (item 113): why an encrypted project gets no copy in Scrivener format
    static QString encryptedScrivenerText();
    // 0.93.0: File > Back Up > Move Old Backups Into the Backup Folder (the backups of the project's own folder of
    // 0.70.0 to 0.90.4); lastMoveOldText() is the report (the checks)
    void moveOldBackups();
    QString lastMoveOldText() const { return m_lastMoveOldText; }
    QString lastRestoredProject() const { return m_lastRestored; }
    // the backup made at the opening because the last session was ended by a signal (0.81.0; tests)
    QString lastDueBackup() const { return m_lastDueBackup; }
    // 0.70.0 (audit A S-01, B U-2, S-1): the state shown in the status bar ("Saved", "Not saved yet", "Not saved:
    // the last save failed at ..."); the time the saves began to fail (invalid: they work)
    QString saveStateText() const;
    // 0.99.0 (UR-04): the line around the part that has the keyboard
    FocusLine *focusLine() const { return m_focusLine; }
    EditorPane *editorPane(int i) const { return m_panes[i ? 1 : 0]; } // 0.93.0: the first (left or upper) editor, or the second
    QDateTime saveFailedSince() const { return m_saveFailedSince; }
    // 0.81.0 (audit of 0.80.0, S-08): the reason of a failed save in plain words
    static QString plainSaveReason(const QString &err);
    static QString plainSaveReason(const QString &err, failure::Kind kind);   // 0.92.0: by the failure's kind
    bool isClosing() const { return m_closing; }
    // Help > Welcome Project, About, List of All Placeholders (MainWindowHelp.cpp; 0.40)
    void openWelcomeProject(bool firstStart = false);
    // At the very first start (and the first start of 0.40): makes and opens the welcome
    // project; false when it was shown before (or QB_NO_WELCOME is set).
    bool openWelcomeOnFirstStart();
    void showAbout();
    // Help > About at the tab "AI models", at a part of it (an add-on's "Details..." link calls it by name: Q_INVOKABLE)
    Q_INVOKABLE void showAboutPart(const QString &part);
    void showPlaceholders();
    static QString welcomeName();        // "Welcome to Quillbinder"
    static QString welcomeFolder();      // where the welcome project is (or would be) made

    // Window layouts (View > Layout); the state is described in Layouts.h.
    QVariantMap captureLayout(bool withWindowSize = false) const;
    void applyLayout(const QVariantMap &state);
    bool applyLayoutById(const QString &id);
    // Which editor a click in the binder loads: current | first | second | other
    QString binderAffects() const { return m_binderAffects; }
    void setBinderAffects(const QString &mode);

    // ---- the panes placed by the window's shape (MainWindowPanes.cpp, 0.93.0; kept per device in the settings)
    // Wide window (not taller than wide): three columns in a chosen order ("BEI" = binder, editor, inspector; the six
    // orders). Upright window: the editor's row and a row with the binder and the inspector beside each other.
    bool isUpright() const { return m_upright; }
    // 0.95.0 (item 95): switches to a profile at once (saves the profile in use first); false when it cannot
    bool switchProfile(const QString &name);
    void manageProfiles();
    void refreshProfileUi();                 // the Profiles toolbar's button after the list or the profile in use changed
    void setLabelFor(int id);                // the label of the selected documents (-1: none), as Documents > Label
    void fitWindowToScreen();                // the window within the screen's usable area
    void fitPanesToScreen();                 // the columns' widths as the window has room now (a smaller screen, a tablet)
    QToolBar *profileBar() const { return m_profileBar; }
    QToolBar *labelBar() const { return m_labelBar; }
    QToolBar *statusesBar() const { return m_statusesBar; } // (0.106.0: the checks)
    BarDock *barDock() const { return m_barDock; }
    // the toolbars' right-click menu as it shows on `bar` (0.106.0: the bar named, not found under the mouse)
    void fillBarsMenuFor(QMenu *menu, GripBar *bar)
    {
        m_barsMenuFor = bar;
        fillBarsMenu(menu, -1);
        m_barsMenuFor = nullptr;
    }
    QString wideOrder() const { return m_wideOrder; }
    bool uprightEditorFirst() const { return m_uprightEditorFirst; }
    bool uprightBinderLeft() const { return m_uprightBinderLeft; }
    void setWideOrder(const QString &order);
    void setUprightEditorFirst(bool first);
    void setUprightBinderLeft(bool left);
    void resetPaneLayout();                       // View > Layout > Reset Layout: the shown shape's start values
    void followWindowShape();                     // arranges the panes for the window's shape now
    // ---- the small interface (MainWindowSmall.cpp, 0.99.0, item 122): a few round buttons, the binder and the notes as
    // slide-in panels; off at first on Linux and Windows. Leaving it brings the full interface back as it was.
    bool smallInterface() const { return m_small; }
    void setSmallInterface(bool on);
    void setSmallChoice(smallui::Choice choice);   // Android: Full, Small or Automatic (the others: Full or Small)
    smallui::Choice smallChoice() const;
    void applySmallRule(const QSize &physicalPixels);   // the rule for a screen of this size (Android: at start and at a change of the choice)
    int smallTargetPx() const { return m_smallTargetPx; }   // the side of a round button in pixels
    QToolBar *smallBar() const { return m_smallBar; }
    QWidget *smallButton(const QString &name) const;   // "new", "bold", "italic", "style", "binder", "labels", "record", "notes", "menu"
    smallui::SlidePanel *smallPanel(bool notes) const { return notes ? m_smallNotes : m_smallBinder; }
    void showSmallPanel(bool notes, bool on, bool keepTab = false);
    QSplitter *paneSplitter() const { return m_mainSplit; }
    QSplitter *sideSplitter() const { return m_sideSplit; }
    QList<int> paneSizes() const;                 // {binder, editor, inspector} of the wide shape (stored or shown)
    void savePaneSettings();

    // ---- writing tools (MainWindowTools.cpp): what toolhost::Host asks of the window
    QString toolProjectTitle() const;
    bool toolCanInsert() const;
    bool toolInsertText(const QString &text);
    QString toolSelectedText() const;
    QList<tools::TextDocument> toolDocuments(tools::Scope scope) const;
    tools::TextDocument toolDocument(const QString &id) const;   // 1.6: one document (an empty id: none)
    void toolShowDocument(const QString &id);
    // 0.116.0: who appears where (0), the plot grid (1), the story timeline (2)
    void openStoryWindow(int view);
    // the document in the editor, with the nth (0 ...) place of these words selected
    void showPassage(const QString &id, const QString &words, int nth);
    void toolSearch(const QString &text);
    QJsonObject toolProjectInfo() const;     // title, file, binder (instance link "info")
    // 0.64.2: a second start with the project this window shows: the window comes to the front
    // and the second start ends (instance link "showProject")
    bool showIfOpen(const QString &path);
    // A note of the scratch pad (or another tool): new document or added to a text.
    bool receiveFromTool(const tools::SendRequest &request, QString *error);
    // tool interface 1.1 (0.61)
    void toolShowInspectorTab(const QString &key);
    void toolSetCommandState(const QString &commandKey, bool checked, const QString &icon, const QString &toolTip);
    void toolShowOptions(const QString &toolId);
    // 0.94.0 (item 59): the notice for a writing tool that is switched off or missing (with a button to the Add-on Manager)
    void explainMissingAddon(const QString &addonId);
    static QIcon toolIcon(const QString &icon);   // a theme name or a file (tools' icons)
    // tool interface 1.5 (item 170): the editor as the tools see it, the tools' buttons in the editors' headers
    tools::EditorView toolEditorView() const;
    void placeEditorButtons();

    // ---- import (MainWindowImport.cpp)
    // File > Import > Web Page (address may be empty: the add-on's window asks);
    // interactive false: no questions (web links dropped on the binder). Without
    // a parent: the selected folder, beneath the selected document, else Research.
    BinderItem *importWebPage(const QString &address = QString(), bool interactive = true, BinderItem *parent = nullptr,
                              int row = -1, bool select = true);
    // Files and web links dropped on binder, corkboard or outliner; returns the files' documents
    // (web pages are fetched right after the drop has finished).
    QList<BinderItem *> importDropped(BinderItem *parent, int row, const QList<QUrl> &urls, bool select = true);

    // ---- options of File > Options that the window carries out (0.21)
    // File > Save: the project, then the snapshots and the backup the options ask for
    bool manualSave();
    // Automatic Quit: the time of the last key or mouse input (the tests set an earlier one)
    void noteInput(const QDateTime &when);
    bool autoQuitDue() const;
    // the documents edited since the last File > Save (for the snapshots of a manual save)
    QStringList editedSinceManualSave() const;

    // Help > About: version, credits, license (0.21.1: the credits)
    static QString aboutText();

    // ---- 0.21.1: the text field the format bar and the Format menu act on
    TextEditor *formatTarget() const { return editor(); }
    ObjectTextEdit *formatObjectTarget() const { return objectTextTarget(); }

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override; // Alt letters (0.99.0, AU-03): MainWindowSmall.cpp
    void changeEvent(QEvent *e) override;
    void showEvent(QShowEvent *e) override; // Windows 0.106.0: full screen at the start, once the window is shown
    void resizeEvent(QResizeEvent *e) override;
    void moveEvent(QMoveEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override; // 0.106.0 (item 258): Escape leaves full screen when nothing else took it

private:
    // File > Project Format (MainWindowFormat.cpp)
    void saveProjectAs();
    void saveCopyAsScrivener();
    void saveCopyAsQuillbinder();
    bool confirmNotOpenElsewhere(const QString &projectFolder);
    // A project in a synced folder (0.64, MainWindowSync.cpp): the lock names this computer and
    // is renewed; another computer's lock is shown before opening; versions kept on conflicts.
    QStringList lockFilesFor(const Project *p) const;
    bool confirmLock(const QString &lockFile);   // false: the writer chose not to open
    void takeLocks();
    void renewLocks(bool write);
    void lockNotWritten(const QString &file); // 0.65.0 (audit F13)
    void releaseLocks();
    void connectSyncSafety(Project *p);
    void showWithoutTakingKeys(QMessageBox *box, QAbstractButton *safe);
    // 0.70.0 (audit A S-01): a failed save: the sign in the status bar and the title, a new attempt by timer, the
    // notice (not taking the keyboard; again after 5 min of failing); a save that works clears it
    void noteSaveFailed(const QString &err, bool notice = true);
    // 0.81.0 (audit of 0.80.0, S-08): a notice put beside the text
    void placeBesideText(QWidget *notice);
    void noteSaved();
    void updateSaveState();
    void retrySave();
    void saveTextsElsewhere();
    void showConflictNotice();
public:
    // 0.92.0: the fixed mind map (one item of the project whose board the inspector's Mind Map tab keeps showing)
    void fixMindMap(BinderItem *item);
    void releaseMindMap();
    QString fixedMindMapId() const { return m_fixedMindMapId; }
    // 0.92.0 (the shown lock): reads what other devices say they work on and marks those rows (also by a timer)
    void readWorkMarks();
    // 0.92.0: the check for updates (Help > Add-ons and Updates > Check for Updates at Startup, Check for Updates Now)
    UpdateChecker *updateChecker() const { return m_updates; }
    // 0.92.0: a small text in the status bar that fades in and out twice and is gone (no window, no sound)
    void showFadingNote(const QString &text);
    // 0.93.0: a short message of the program in the first editor's footer bar (it was the status bar's)
    void showStatusNote(const QString &text, int ms = 0);
    void showStatusNote(const QString &text, int ms, const QString &actionText, std::function<void()> action);
    void clearStatusNote();
    QString statusNote() const;
    // 0.103.1 (item 227): the right part of the bottom line (the inspector's foot) while the inspector shows, else nullptr
    MessageLine *statusLine() const;
    // 0.103.1 (item 225): Read Aloud's lasting status in the bottom line ("" ends it)
    void setReadAloudStatus(const QString &text);
    QString readAloudStatus() const;
    // 0.94.0: a message in the line under the binder (MessageLine): one at a time, 5 seconds (10 with a link), the rest wait
    void showMessage(const QString &text, int ms = 0, const QString &linkText = QString(), std::function<void()> action = nullptr,
                     const QString &tip = QString());
    MessageLine *messageLine() const;
    BatteryWarning *batteryWarning() const { return m_batteryWarning; }   // 0.104.0 (item 233)
    // 0.99.0: the line for "Model change in progress" and a refused model: the one under the inspector while it is shown,
    // else the one under the binder
    MessageLine *modelLine() const;
    void showModelMessage(const QString &text, int ms = 0);
    // 0.94.0 (items 76, 67): commands of the binder with an undo step of their own (Edit > Undo with the keyboard in the binder)
    // Documents > Group: the selected items into a new folder at the place of the first one; the folder's title is ready to type
    BinderItem *groupItems(const QList<BinderItem *> &items);
    // Documents > Convert > Sheet to Object: an Object for each sheet document (its title as the name, its text in "Other", its
    // picture); the binder item then shows the Object. `category` empty: from the folder's name, else asked. Returns the ids.
    QStringList sheetsToObjects(const QList<BinderItem *> &items, const QString &category = QString());
    int binderUndoSteps() const { return m_binderDone; }
    int binderRedoSteps() const { return int(m_binderSteps.size()) - m_binderDone; }
    bool binderUndo();
    bool binderRedo();
    bool binderHasKeyboard() const;
    // the Object a binder item stands for ("" = none)
    QString sheetObjectOf(const BinderItem *item) const;
    // 0.92.0: the notice "Other Versions Kept" turned off until the program quits (its button; the tests set it back)
    static bool conflictNoticeOff();
    static void setConflictNoticeOff(bool off);
private:
    QTimer *m_lockTimer = nullptr;
    QDateTime m_lockOpened;
    bool m_lockLost = false;
    QStringList m_conflictNotes;

    // construction
    void createActions();
    void createMenus();
    // additions of 0.17 (MainWindowExtras.cpp)
    void createExtraActions();
    void createFontMenu(QMenu *nav);
    void installFonts();
    void fillIconMenu(QMenu *menu);
    void rememberIcon(const QString &icon);
    QStringList iconBarIcons() const;
    void createIconBar();
    void rebuildIconBar();
    // 0.95.0 (items 95 and 97, MainWindowProfiles.cpp): profiles, the Profiles toolbar and the Labels toolbar
    void createProfileActions();
    void createProfileBars();
    void createReadAloudActions();   // 0.99.0 (item 114)
    void createReadAloudBar();
    void rebuildLabelBar();
    void fillProfilesMenu(QMenu *menu);
    void saveWindowSettings();
    void reloadFromProfile(bool languageChanged);
    void chooseIconBar();
    void createColorButtons();
    // 0.115.0: the two color buttons show what is at the cursor, like the rest of the format bar (st: the editor's state)
    void updateColorButtons(const BarState *st = nullptr);
    void showDeveloperGuide();
    // additions of 0.18 (MainWindowExtras.cpp)
    void chooseCompareFile();
    void showSeries();  // 0.116.0: Project > Series...
    void beginSeries(); // ... the project is open: its series compares itself with the other books
    void checkProject(bool cleanups = false); // 0.114.0: Project > Check and Clean Up... (cleanups: the page with those that were made)
    QString bringBackCutOffCleanup();    // 0.114.0: a cleanup that a crash cut off: its files come back; what the writer is told
    void askAboutOldCleanup();           // ... and one that is older than 30 days
    // writing tools (MainWindowTools.cpp)
    void createToolActions();                     // "tool:<key>" for every command of the loaded tools
    QList<QAction *> toolActionsAt(const QString &place) const;
    void fillWritingToolsMenu(QMenu *menu);
    void updateToolActions();
    void placeToolButtons();                      // the arrows (menus) beside tool buttons of the toolbars (0.61)
    void createToolBars();
    void createFormatBar();
    // menus, toolbars, layouts, shortcut lists (MainWindowBars.cpp)
    void rebuildToolBars();
    // 0.91.0: the bars in their standard places (two rows at the top), and which of them are shown: a bar shows when
    // its row's switch (Show Toolbar, Show Format Bar) and its own switch are on
    void placeToolBars();
    void applyBarVisibility();
    void resetToolbarPlaces();
    void fillBarsMenu(QMenu *menu, int bar);
    void addBarPlaceMenu(QMenu *menu, GripBar *bar); // Place This Toolbar (0.106.0)
    // 0.99.0: one size (Small, Normal, Large) for all bars and the font of their boxes
    void applyToolbarSize();
    void setToolbarSize(int side);

public:
    QMenu *createPopupMenu() override;

private:
    BatteryWarning *m_batteryWarning = nullptr;   // 0.104.0 (item 233)
    QAction *barItem(const QString &id) const;
    // Entry with a short text for a submenu ("Files…" under Import); acts as the command itself.
    QAction *menuAlias(QMenu *menu, const QString &key, const QString &text);
    void customizeToolbars(int bar);
    void rebuildStyleActions();
    void rebuildLayoutActions();
    void fillLayoutMenu(QMenu *menu);
    void saveLayoutAs();
    void manageLayouts();
    void applyQuickRefFloating();
    EditorPane *binderTarget() const;
    void updateActions();
    void updateViewButtons();
    void updateWindowTitle();
    void showFontDialog(TextEditor *e);
    void showParagraphDialog(TextEditor *e);
    void convertToDefaultFormatting();
    // Font list and size field of the format bar: the selection (or the whole
    // paragraph) gets the font at once, then the bar above the editors offers
    // the same for the paragraph's style or for all text of the project.
    void applyFontFromBar(const direct::CharSpec &spec, int members);
    void acceptFontOffer();

    // styles (MainWindowStyles.cpp)
    // target: the editor the entries act on (null = the active editor);
    // full: with the commands to create, redefine, edit and delete styles
    void fillStyleMenu(QMenu *menu, TextEditor *target, bool full);
    // the chosen style list with the style commands fixed below it: the format bar's list and
    // the right-click menus (0.40.3)
    void fillStyleList(QMenu *menu, TextEditor *target);
    void customizeStyleList();
    void rebuildStyleCombo();
    void refreshStyleUi();
    void newStyleFromSelection();
    void redefineStyleFromSelection(const QString &name = QString());
    void editStyle(const QString &name);
    void deleteStyle(const QString &name);
    void resetStyle(const QString &name);
    void moveStyle(const QString &name, int delta);
    void importStyles();
    void saveStylesAsDefault();
    void showStylesPanel();
    // "No Style" redefined from the selection: the project's main text style (0.40.3)
    void redefineNoStyleFromSelection();
    // the main text style as the paragraph at the cursor shows it ("Use Current" buttons)
    bool formattingAtCursor(TextEditor *e, Formatting *f) const;
    // the window that style dialogs and messages belong to: the Styles panel when the
    // command came from it (so they open above it, 0.40.3), else the main window
    QWidget *styleUiParent() { return m_styleUiParent ? m_styleUiParent.data() : static_cast<QWidget *>(this); }
    // audio and video (MainWindowMedia.cpp): Navigate > Media
    void createMediaActions();
    void createMediaMenu(QMenu *nav);
    void updateMediaActions();
    void insertMediaTimestamp();
    void goToMediaTimestamp();
    // scriptwriting (MainWindowScript.cpp)
    void createScriptActions();
    void createScriptMenu(QMenu *formatMenu);
    void fillScriptFormatMenu();
    void rebuildScriptActions();   // "script:<element>", one per element of the script format
    void updateScriptActions();
    void setScriptMode(bool on);   // the document with the cursor (or the selected documents)
    void chooseScriptFormat(const script::Format &format);
    bool commitScriptFormat(const script::Format &format, const QHash<QString, QString> &renamedElements = {});
    void showScriptSettings();
    // search tools (MainWindowSearch.cpp)
    void projectReplace();
    void afterProjectWideChange(int changes);   // refresh and save after Project Replace, Convert Quotes
    void updateSnapshotAction();                // Delete Old Snapshots: enabled while there are snapshots
    void showFormatFind();
    // Select the next (previous) text with the formatting asked for in the
    // Find by Formatting window; goes on into the following documents.
    bool findFormatting(bool backward);
    void applySearchHighlights();     // the matches of the project search in both editors
    // 0.108.0 (item 363): the next (or previous) hit of the project search: in the documents shown first, then the next result
    // (or the one before), opened at its first (or last) hit; at the end of the list it goes on from the other end
    void stepSearchHit(bool backward);
    // the quick search's list made anew from the text in the field; dropDown: the list is shown (not for an arrow's step)
    void fillQuickSearch(bool dropDown = true);
    // 0.109.2: an entry of the quick search opened in the active pane, at its first match (last: at its last one)
    // note: shown in the status bar (with where the match is, for a finding by title or synopsis)
    void openQuickFinding(BinderItem *it, bool last, const QString &note = QString());
    // 0.109.2: the quick search's arrows: to the next (previous) match in the document opened from it, then on to the next
    // (previous) document of its list at its first (last) match, around from the end to the start
    void stepQuickSearch(bool backward);
    // 0.109.2: the quick search's findings, arrows and marks gone (the field emptied, the project closed)
    void clearQuickFindings(bool marks);
    void updateTargetsDisplay();
    void applySettings();
    void rebuildRecentMenu();

    // panes
    EditorPane *activePane() const { return m_active; }
    EditorPane *otherPane(EditorPane *p) const;
    void setActivePane(EditorPane *p);
    void setSplit(Qt::Orientation o, bool on);
    bool isSplit() const;
    EditorPane *ensureOtherPane();
    void loadInPane(EditorPane *pane, const QList<BinderItem *> &items);
    void connectPane(EditorPane *p);

    // item helpers
    QList<BinderItem *> actionItems() const; // selection in the focused place
    BinderItem *insertionPoint(int *row) const;
    BinderItem *newItem(ItemType type, const QString &templateId = QString());
    void moveSelection(int dx, int dy);
    void duplicateItems();
    void splitDocument(bool selectionAsTitle);
    void mergeDocuments();
    void setIconFor(const QString &icon);
    void openLink(EditorPane *from, const QString &href);
    // the object in the Objects tab of the inspector (0.20)
    void showObject(const QString &objectId);
    QuickRefWindow *openQuickReference(BinderItem *item);
    QList<QuickRefWindow *> quickRefWindows() const;
    // Format and Insert commands (and Save) also answer to their shortcuts in this window.
    void shareShortcuts(QWidget *window);
    void addToProjectBookmarks(const QList<BinderItem *> &items);
    void installToolbarDropTargets();
    void fillGoToMenu(QMenu *menu);
    void fillItemMenu(QMenu *menu);
    // lookPart: lookmenu::Part of what was clicked (binder, corkboard, outliner), -1: none
    void showItemContextMenu(const QPoint &globalPos, int lookPart = -1);
    void showBinderBackgroundMenu(const QPoint &globalPos);
    // 0.90.1 (the usability review of 0.90.0, UR-12): Undo and Redo name their step and act only where they can;
    // the toolbar's Undo and Redo have a list of the steps (MainWindowUndo.cpp)
    void setupUndoNames();
    void watchUndoTarget();
    void updateUndoNames();
    void fillUndoList(QMenu *menu, bool undo);
    void showHeaderMenu(EditorPane *pane, const QPoint &globalPos);
    void enterComposition();
    void showPageSetup();
    void importFiles();
    void explainWebImportAddon();
    void backupNow(bool chooseLocation);
    // W4b: the portable program (Windows) has no standard backup folder. Whether a backup may run now: true when a
    // folder is set (elsewhere always); else, when `ask` allows, the writer is asked for one (Once: once per session,
    // Always: an explicit Back Up Now); without a folder the status bar says that no backup was made (`tell`).
    enum class AskFolder { Never, Once, Always };
    bool backupFolderReady(AskFolder ask, bool tell = true);
    void updateBackupState();
    void convertFileTool();
    void printDocument();
    // File > Print Preview (with the given settings instead of the project's: the
    // Preview button of the print settings)
    void printPreview(const PrintSettings *settings = nullptr);
    void showPrintSettings();
    bool canPrint() const;
    void restartApplication();
    void showAddonManager();
    void refreshInspector();
    void saveUiState();
    void keepOpenDocuments();   // 0.109.0 (item 380)
    // (item 380) the project's window state is restored and not yet being closed: only then does keepOpenDocuments() write
    // into it (while a project opens or closes, the panes take up and let go of their documents)
    bool m_uiReady = false;
    bool m_closingProject = false;
    void restoreUiState();

    TextEditor *editor() const;
    // The text field the keyboard was in last (0.21.1): the format bar, the Format menu
    // and their shortcuts act on it while the keyboard is on the format bar itself (the
    // size field takes the keyboard when clicked) or in a menu.
    QPointer<QTextEdit> m_lastTextField;
    QMenu *m_undoMenu = nullptr;
    QMenu *m_redoMenu = nullptr;
    QPointer<QTimer> m_undoNamesTimer; // 0.93.0: a pointer that knows when the timer is gone
    QList<QMetaObject::Connection> m_undoWatch;
    // 0.93.0: the window's connections to the application's focus signal; ~MainWindow cuts them first, as the focus
    // changes while the window's own widgets are deleted, and a window half gone must not answer
    QList<QMetaObject::Connection> m_focusLinks;
    FocusLine *m_focusLine = nullptr; // 0.99.0 (UR-04)
    bool m_ending = false;
    // a long text field of the Objects sheet with the cursor (0.21.1): bold, italic,
    // underline, strikethrough, text color and highlight act on it
    ObjectTextEdit *objectTextTarget() const;
    bool objectFormat(const QString &key, ObjectTextEdit *o);

    std::shared_ptr<collab::Follower> m_offFollower; // 0.99.0 (AU-15): a shared project opened with Live Sync off (read-only, no service); before m_project: it outlives it
    std::unique_ptr<Project> m_project;
    // 0.99.0 (Live Sync, MainWindowLiveSync.cpp): this window's project is shared; the window is a follower of the service
    friend class LiveSyncGlue;
    LiveSyncGlue *m_liveSync = nullptr;
    ProjectQuestions *m_projectQuestions = nullptr; // 0.111.0: what was changed on two devices (null: not shared, and no question left)
    ProjectFonts *m_projectFonts = nullptr; // 0.111.0: the fonts of the open project (null: not shared, and it brings none)
    QStringList m_fontsLeft;                // font files of the project that openProject did not make known in time
    livesync::LiveSyncUi *m_liveSyncUi = nullptr; // the button, the tab, the bars and the marks (0.99.0)
    bool m_liveSyncReopening = false;
    // 0.103.1 (item 222): the project was opened as a plain project although this device hosts it (Live Sync was off); when Live Sync
    // starts it is closed first and opened again as a follower of the service (m_reopenAfterStart; rc8: also when Live Sync is
    // switched off while the window holds a project of the service, which is then opened again as any project or as a copy)
    bool m_hostedOffline = false;
    QStringList m_timedNotes; // (0.103.1) the window's own timed notes in the bottom line, which clearStatusNote takes back
    QString m_reopenAfterStart;
    QPointer<QObject> m_liveSyncService; // the in-process service this window belongs to (a program has one; the tests have several)
    collab::Service *liveSyncService() const;
    bool liveSyncRunning() const; // rc8 (item 274)
    void liveSyncInstallUi();
    void liveSyncSelected(const QString &docId);
    // 0.111.0: the kept version of a text that was changed on two devices, beside the present one: change by change
    void mergeQuestion(const QString &question);
    void compareWithText(BinderItem *item, QTextDocument *other, const QString &name); // the compare window for a document and another version of it
    bool liveSyncBegin(const QString &projectFile);
    // (AU-15) the switch is off (0.103.0: or it could not start): a copy of another device's project opens read-only, nothing is started
    // (0.103.1, item 222: the note names the device that hosts it; a project this device hosts opens as any project)
    void liveSyncOpenWithoutService(bool notStarted = false, const QString &hostName = QString());
    bool liveSyncWakeFor(const QString &projectFile); // 0.103.0 (item 212)
    collab::Follower *liveSyncFollower() const;
    void liveSyncAdopted();
    bool liveSyncConfirmClose(); // the last window of a hosted project, hosting not kept: a server takes over, or it asks first
    bool liveSyncHandToServer(QString *notTaken); // 0.115.0
    bool m_handingToServer = false;
    void liveSyncDraftAction(livesync::DraftAction *action); // Compare, Keep as Copy, Take Over of a recovery draft
    void liveSyncEnd();
    std::unique_ptr<QObject> liveSyncDetach();
    void liveSyncNetIcons(); // (1.0, card N4) the first editor's status icons follow this window's project
    BinderPanel *m_binder = nullptr;
    Inspector *m_inspector = nullptr;
    readaloud::Controller *m_readAloud = nullptr;   // 0.99.0 (item 114): the Read Aloud toolbar and its reading
    QToolBar *m_readAloudBar = nullptr;
    handwriting::HandwritingController *m_handwriting = nullptr;   // 0.99.0: the button, the modes, the writing area
    QSplitter *m_mainSplit = nullptr;
    QSplitter *m_editorSplit = nullptr;
    // the panes placed by the window's shape (MainWindowPanes.cpp)
    QSplitter *m_sideSplit = nullptr;               // upright: the binder and the inspector beside each other
    QWidget *m_editorArea = nullptr;
    PaneFrame *m_paneFrames[3] = {nullptr, nullptr, nullptr}; // 0.106.0 (item 254)
    // rc8 (item 266): the width of the toolbars beside each pane when it was last looked at; a toolbar the writer puts beside the
    // binder or the inspector widens that pane by its width (keepPaneBars(true)); otherwise only the widths are noted
    int m_paneBarsWidth[3] = {-1, -1, -1};
    bool m_barsMovedByWriter = false;
    bool m_handwritingOnBar = false;   // 0.108.0 (item 329): Handwriting stands on a bar (as last built)
    bool m_handwritingBarKnown = false;
    void keepPaneBars(bool writerMoved);
    SideBar *m_edgeBars[2] = {nullptr, nullptr};               // the window's left and right edges
    QWidget *m_middle = nullptr;                               // the central widget: the edge bars and the panes
    bool m_upright = false;                         // the arrangement shown now
    // the small interface (MainWindowSmall.cpp)
    bool m_small = false;
    QToolBar *m_smallBar = nullptr;
    smallui::SlidePanel *m_smallBinder = nullptr;
    smallui::SlidePanel *m_smallNotes = nullptr;
    QHash<QString, QPointer<QWidget>> m_smallButtons;
    QAction *m_smallRecordAction = nullptr;
    QMenu *m_smallMenu = nullptr;
    QMenu *m_smallLabelsMenu = nullptr;
    QMenu *m_barsMenuBar = nullptr;                 // View > Toolbars
    bool m_smallIconBarShown = false, m_smallMenuBarShown = true;
    bool m_smallBinderChecked = true, m_smallInspectorChecked = true;
    smallui::Choice m_smallChoice = smallui::Choice::Automatic;
    int m_smallTargetPx = 0;
    bool m_smallQuiet = false;                      // a profile switch sets the switches of the panes: no panel opens for it
    void createSmallActions();
    void createSmallInterface();
    void restyleSmallButtons();
    void buildSmallButtons();
    void fillSmallMenu();
    void openSmallMenu(QAction *top);               // the round button's menu, with the submenu of a menu bar menu opened
    bool m_altAlone = false;                        // Alt pressed and nothing since
    void placeSmallBar();
    void refitSmallPanels();
    void updateSmallRecord();
    QRect smallArea() const;
    smallui::SlidePanel::Edge smallEdge(bool notes) const;
    // 0.109.2: the window's shape is its shape without the on-screen keyboard (MainWindowPanes.cpp)
    bool m_shapeCheckQueued = false;
    QTimer *m_shapeSettle = nullptr;                // the window and the keyboard have stood still for a moment
    QSize m_sizeNoKeyboard;                         // the window's size when it last stood still without the keyboard
    void shapeMayHaveChanged(int afterMs);
    int keyboardHeight() const;                     // in the window's units; 0 when none shows
    QString m_wideOrder = QStringLiteral("BEI");
    bool m_uprightEditorFirst = true;               // "Editor in the Middle": the editor's row is the upper one
    bool m_uprightBinderLeft = true;
    int m_wideSizes[3] = {260, 800, 300};           // by pane: binder, editor, inspector
    double m_uprightEditorShare = 0.62;             // the editor's row of the height
    double m_uprightBinderShare = 0.46;             // the binder's part of the side row
    // F1 (S-S01 on the tablet): the side row's own height and the window's size when it was taken; in a window of that
    // size the row gets that height back (it does not stretch, so toolbar rows that come later take the editor's height)
    int m_uprightSideHeight = 0;
    QSize m_uprightSizeAt;
    QActionGroup *m_paneGroups[3] = {nullptr, nullptr, nullptr};
    void initPaneSplitters();
    void createPaneActions();
    void loadPaneSettings(QSettings &s);
    void arrangePanes();
    void applyPaneSizes();
    void capturePaneSizes();
    void updatePaneRow();
    void updatePaneActions();
    bool wantsUpright() const;
    QWidget *paneWidget(int pane) const;
    // 0.106.0 (item 254): each pane in its frame with its two side bars; the frames stand in the splitters
    QWidget *paneFrame(int pane) const;
    void followPaneFrames();
    EditorPane *m_panes[2] = {nullptr, nullptr};
    EditorPane *m_active = nullptr;
    QPointer<CompositionWindow> m_composition;
    // 0.116.0: the revision pass (MainWindowRevision.cpp)
    void createRevisionTab();
    void revisionProjectOpened();
    void takeRevisionMarks();
    void updateRevisionTab();
    void lookForRevisionMarks();
    void useRevision();
    void openRevisionPass();
    void showRevisionList();
    bool closeRevision();
    void goToRevisionMark(const QString &id, bool takeKeys);
    void showRevisionMarks();
    QPointer<RevisionWindow> m_revisionWindow;
    RevisionList *m_revisionList = nullptr;
    QTimer *m_revisionShow = nullptr;
    bool m_revisionUsed = false;   // in this session: its tab stays
    bool m_revisionLooked = false; // the passages that are gone were looked for in the whole project
    QStringList m_lastSettingsNotes;
    QString m_lastBackupProblem;
    QString m_lastBackupCleanupNote;
    int m_backupDriveFullTold = 0;
    QString m_lastRestoreText;
    QString m_lastMoveOldText;
    QSet<QString> m_backupCausesTold;                       // 0.92.0: the notice of a manual save's backup, per cause
    failure::Kind m_lastSaveKind = failure::Kind::None;     // 0.92.0: the kind of the last failed save
    UpdateChecker *m_updates = nullptr;                     // 0.92.0
    friend class UpdateChecker;
    QString m_fixedMindMapId;                               // 0.92.0
    void applyFixedMindMap();
    void updateMindMapActions();
    // 0.92.0: the shown lock (MainWindowSync.cpp)
    void startWorkMarks();
    void noteWorkChange();
    void writeWorkMarks(bool renew = false);
    QStringList workDocs() const;
    QSet<QString> m_changedSinceOpen;
    QTimer *m_workDebounce = nullptr;
    QTimer *m_workPoll = nullptr;
    QStringList m_workWritten;
    bool m_workWrittenOnce = false;
    QDateTime m_workAlive;
    bool m_lockWriteTold = false;
    QString m_lastLockProblem;
    QString m_lastEmergencyNotice;
    QString m_lastEmergencyCopyText;
    QString m_lastSaveRecovery;
    QString m_lastChangeKeptAside;
    bool m_backupFolderAsked = false;
    QTimer *m_saveStateTimer = nullptr;
    QTimer *m_windowPlaceTimer = nullptr; // saves the window's place and state a moment after it changed (0.94.0)
    void saveWindowPlace();
    void windowPlaceChanged();
    QTimer *m_saveRetry = nullptr;
    QDateTime m_saveFailedSince;
    QDateTime m_saveNoticeShown;
    QString m_lastSaveError;
    QPointer<QMessageBox> m_saveNotice;
    QString m_lastRestored;
    QString m_lastDueBackup;
    QList<QAction *> m_toolActions;
    struct BinderStep {
        QString name;
        std::function<void()> undo, redo;
    };
    QList<BinderStep> m_binderSteps;
    int m_binderDone = 0;   // the steps before this one are done (the others can be redone)
    void pushBinderStep(const QString &name, std::function<void()> undo, std::function<void()> redo);
    void clearBinderSteps();
    // 0.109.0 (the audit of 2026-12-18, item 376): New Text, New Folder, Duplicate, Split and the binder's moves can be undone
    struct Place {
        QString id, parentId;
        int row = 0;
        bool operator==(const Place &o) const { return id == o.id && parentId == o.parentId && row == o.row; }
    };
    QList<Place> placesOf(const QList<BinderItem *> &items) const;
    void putAt(const QList<Place> &places);
    // undo puts the new items into the Trash (what was written into them stays there), redo brings them back
    void pushMadeStep(const QString &name, const QList<BinderItem *> &made, std::function<void()> undoExtra = {},
                      std::function<void()> redoExtra = {});
    void pushMoveStep(const QString &name, const QList<Place> &before, const QList<BinderItem *> &moved);
    QList<Place> m_dragBefore;
    QString sheetToObject(BinderItem *item, const QString &categoryId);
    QHash<QString, QPointer<QMenu>> m_toolMenus;   // menus beside tool buttons, by command key (0.61)

    // toolbars
    // 0.91.0: seven toolbars (the index is toolbars::Bar) and the icon bar, each to be switched off and moved by its
    // grip; m_toolbar and m_formatBar are the bars Main and Format (the first of each row)
    QToolBar *m_bars[7] = {};
    QToolBar *m_toolbar = nullptr;
    QToolBar *m_formatBar = nullptr;
    QToolBar *m_iconBar = nullptr;
    QToolBar *m_profileBar = nullptr;   // 0.95.0: Profiles (after Themes), off at first
    QToolBar *m_labelBar = nullptr;     // 0.95.0: Labels (after the icon bar), off at first
    QToolButton *m_profileButton = nullptr;
    bool m_applyingBars = false;
    // 0.103.1 (items 225, 227): the standing texts of the bottom line (key, text; the last one shows) and where they show
    QList<QPair<QString, QString>> m_standing;
    bool m_footerStanding = false;
    void setStanding(const QString &key, const QString &text);
    void placeStanding();
    // 0.103.1 (item 227): the Status toolbar (beside Labels): a list of the project's statuses for the selected documents
    QToolBar *m_statusesBar = nullptr;
    QComboBox *m_statusBox = nullptr;
    void rebuildStatusBar();
    void refreshStatusBox();
    void setStatusFor(int id);
    GripBar *m_barsMenuFor = nullptr; // (0.106.0)
    BarDock *m_barDock = nullptr; // 0.91.1: the toolbars' places and the drag by their grips (ui/BarDock.*)
    ColorPickButton *m_textColorBtn = nullptr;
    ColorPickButton *m_highlightBtn = nullptr;
    QComboBox *m_styleCombo = nullptr;
    QMenu *m_styleMenu = nullptr;
    QPointer<StylesPanel> m_stylesPanel;
    QPointer<QWidget> m_styleUiParent;
    QPointer<FormatFindWindow> m_formatFind;
    FontBox *m_fontCombo = nullptr;
    QDoubleSpinBox *m_sizeSpin = nullptr;
    QComboBox *m_lineCombo = nullptr;
    // space before, space after, first line indent, indent of the whole paragraph (0.60.4)
    QToolButton *m_paraButtons[4] = {};
    void fillParagraphMenu(QMenu *menu, int which);
    QList<QAction *> m_rtfOnly;
    QList<QAction *> m_markdownOnly;
    QHash<QString, QAction *> m_barItems;   // controls of the bars (id -> widget action)
    QString m_builtBars;                    // what the bars were built from
    QList<QToolButton *> m_barButtons;      // buttons among the controls (icon size, text)
    QMenu *m_toolbarSizeMenu = nullptr;     // View > Toolbars > Toolbar Size (0.99.0); also in the bars' right-click menu
    QActionGroup *m_toolbarSizeGroup = nullptr;
    int m_appliedBarSize = 0;               // the size the bars show now
    QList<QAction *> m_barOwned;            // separators and spaces of the bars
    QList<QAction *> m_scriptActions;       // "script:<element>", one per element of the script format
    QMenu *m_scriptMenu = nullptr, *m_scriptElementMenu = nullptr, *m_scriptFormatMenu = nullptr;
    QList<QAction *> m_styleActions;        // "style:<name>", one per style of the project
    QList<QAction *> m_layoutActions;       // "layout:<id>"
    QString m_binderAffects = QStringLiteral("current");
    QActionGroup *m_affectsGroup = nullptr;
    QMenu *m_layoutMenu = nullptr;
    TargetLineEdit *m_quickSearch = nullptr;
    QCompleter *m_completer = nullptr;
    QStandardItemModel *m_completerModel = nullptr;

    // actions
    QHash<QString, QAction *> a;
    QList<QAction *> m_mediaActions;
    QAction *m_mediaMissing = nullptr;
    double m_mediaVolumeBeforeMute = 1.0;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_templateMenu = nullptr;
    QMenu *m_labelMenu = nullptr;
    QMenu *m_statusMenu = nullptr;
    QMenu *m_iconMenu = nullptr;
    QMenu *m_defaultTemplateMenu = nullptr;
    QMenu *m_addMenu = nullptr;
    QMenu *m_binderGearMenu = nullptr;
    QMenu *m_bookmarkMenu = nullptr;
    QActionGroup *m_viewGroup = nullptr;
    QActionGroup *m_revisionGroup = nullptr;
    bool m_updatingUi = false;
    QSet<QString> m_editedSinceSave;        // texts edited since the last File > Save (0.21)
    // documents without a name take the first line of their text (0.40.3, MainWindowTitles.cpp)
    void queueAutoTitle(const QString &id);
    void queueUntitledDocuments();
    void updateAutoTitles();
    QSet<QString> m_autoTitlePending;
    QTimer *m_autoTitleTimer = nullptr;
    QDateTime m_lastInput;                  // Automatic Quit (0.21)
    QTimer *m_autoQuitTimer = nullptr;
    void notifySnapshots(int count);        // File > Options > Behaviors > Snapshots (0.21)
    bool m_quickSearchMark = false; // the matches of a quick search are marked in the editor
    // 0.109.2: the quick search's list as the arrows go through it (the documents' IDs and the kind of each finding, in the
    // order of the list), the document opened from it last, its arrows and the timer that makes the list after a key
    QStringList m_quickIds;
    QList<int> m_quickKinds;
    QString m_quickAt;
    QAction *m_quickPrev = nullptr;
    QAction *m_quickNext = nullptr;
    QTimer *m_quickTimer = nullptr;
    FontScopeBar *m_fontScope = nullptr;
    struct FontOffer {
        QPointer<TextEditor> editor;
        QPointer<QTextDocument> doc;
        int from = 0, to = 0;      // the text that got the font
        int members = 0;           // direct::Family, direct::Size
        direct::CharSpec spec;
        QString style;             // empty: the offer is for all text of the project
        bool character = false;    // style is a character style
    } m_fontOffer;
    void checkFontOffer();
    bool m_closing = false;
    bool m_maximizedBeforeFullScreen = false;
    bool m_fullScreenAtShow = false; // (Windows 0.106.0: closed in full screen; made sure of when the window first shows)
    // 0.106.0 (item 258): full screen without the menu bar; the button at the bottom left opens all menus
public:
    QToolButton *fullScreenMenuButton() const { return m_fullScreenButton; }
    void leaveFullScreen();
private:
    void followFullScreen();
    void placeFullScreenButton();
    QToolButton *m_fullScreenButton = nullptr;
    bool m_fullScreenMenuHidden = false;   // the menu bar was hidden for full screen
    bool m_menuBarBeforeFullScreen = true; // and showed before it
};

} // namespace qb
